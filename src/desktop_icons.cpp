#include "desktop_icons.h"
#include "tracy_helper.h"
#include "client/raw_windowing.h"
#include "client/windowing.h"
#include "container.h"
#include "dock/dock.h"
#include "dock/dock_ui.h"
#include "edit_pin.h"
#include "events.h"
#include "heart.h"
#include "hypriso.h"
#include "icons.h"
#include "overview.h"
#include "pango_font_cache.h"
#include "popup.h"
#include "settings.h"
#include "smooth_scroll.h"
#include "text_editor.h"
#include "wallpaper_layout.h"

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gio/gio.h>
#include <xkbcommon/xkbcommon-keysyms.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <cctype>
#include <filesystem>
#include <fcntl.h>
#include <fstream>
#include <hyprutils/path/Path.hpp>
#include <linux/input-event-codes.h>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <sys/wait.h>
#include <unistd.h>
#include <unordered_map>
#include <unordered_set>

static RGBA color_sel_color() {
    static RGBA default_color("99eeff25");
    return hypriso->get_varcolor("plugin:mylardesktop:sel_color", default_color);
}

static RGBA color_sel_border_color() {
    static RGBA default_color("99eeffff");
    return hypriso->get_varcolor("plugin:mylardesktop:sel_border_color", default_color);
}

static float conf_font_size() {
    return hypriso->get_varfloat("plugin:mylardesktop:desktop_font_size", 14);
}

static float conf_icon_size() {
    return hypriso->get_varfloat("plugin:mylardesktop:desktop_icon_size", 48);
}

static float conf_pad() {
    return hypriso->get_varfloat("plugin:mylardesktop:desktop_pad", 12);
}

static bool conf_vertical() {
    if (set->desktop_vertical_override == 0 || set->desktop_vertical_override == 1)
        return set->desktop_vertical_override == 1;
    return hypriso->get_varint("plugin:mylardesktop:desktop_vertical", 1) != 0;
}

static std::string conf_sort_by() {
    TRACY_ZONE;
    const auto& mode = set->desktop_sort_by;
    if (mode == "size" || mode == "type" || mode == "date_modified")
        return mode;
    return "name";
}

static std::string conf_desktop_folder() {
    return set->desktop_folder;
}

static float conf_total_w() {
    return 74;
}

static float conf_total_h() {
    return 84;
}

static float horiz_pad() {
    return 3;
}

static float vert_pad() {
    return 16;
}

// Label height in logical pixels; scale only when rendering.
static int two_line_height = 24;
 
struct DesktopItem {
    std::string full_filepath;
    std::string name;
    std::string extension;
    std::string icon;
    std::string exec;
    bool is_folder = false;
    std::vector<std::string> icons_for_mime;
    std::string name_sort_key;
    std::string type_sort_key;
    std::optional<goffset> sort_size;
    std::optional<std::pair<guint64, guint32>> sort_modified;
};

static std::vector<DesktopItem*> desktop_items;

static void detach_desktop_item_containers(const DesktopItem* target) {
    if (!actual_root)
        return;
    for (auto* desktop : actual_root->children) {
        if (desktop->custom_type != (int)TYPE::DESKTOP_ICONS)
            continue;
        for (int i = static_cast<int>(desktop->children.size()) - 1; i >= 0; --i) {
            auto* child = desktop->children[i];
            if (!target || *datum<DesktopItem*>(child, "DesktopItem") == target) {
                delete child;
                desktop->children.erase(desktop->children.begin() + i);
            }
        }
    }
}

static void clear_desktop_items() {
    detach_desktop_item_containers(nullptr);
    for (auto* item : desktop_items)
        delete item;
    desktop_items.clear();
}

static std::string lowercase(std::string value) {
    TRACY_ZONE;
    std::ranges::transform(value, value.begin(), [](const unsigned char character) {
        return std::tolower(character);
    });
    return value;
}

static std::string natural_sort_key(const std::string& value) {
    TRACY_ZONE;
    auto *valid = g_utf8_make_valid(value.data(), value.size());
    auto *folded = g_utf8_casefold(valid, -1);
    auto *key = g_utf8_collate_key_for_filename(folded, -1);
    std::string result(key);
    g_free(key);
    g_free(folded);
    g_free(valid);
    return result;
}

static void refresh_sort_metadata(DesktopItem& item) {
    TRACY_ZONE;
    item.name_sort_key = natural_sort_key(item.name);
    item.type_sort_key.clear();
    item.sort_size.reset();
    item.sort_modified.reset();

    auto *file = g_file_new_for_path(item.full_filepath.c_str());
    auto *info = g_file_query_info(file,
        G_FILE_ATTRIBUTE_STANDARD_SIZE "," G_FILE_ATTRIBUTE_STANDARD_CONTENT_TYPE ","
        G_FILE_ATTRIBUTE_TIME_MODIFIED "," G_FILE_ATTRIBUTE_TIME_MODIFIED_USEC,
        G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
    g_object_unref(file);
    if (!info)
        return;

    if (!item.is_folder && g_file_info_has_attribute(info, G_FILE_ATTRIBUTE_STANDARD_SIZE))
        item.sort_size = g_file_info_get_size(info);
    if (g_file_info_has_attribute(info, G_FILE_ATTRIBUTE_TIME_MODIFIED)) {
        item.sort_modified = std::pair{
            g_file_info_get_attribute_uint64(info, G_FILE_ATTRIBUTE_TIME_MODIFIED),
            g_file_info_get_attribute_uint32(info, G_FILE_ATTRIBUTE_TIME_MODIFIED_USEC)};
    }
    if (const auto *type = g_file_info_get_content_type(info)) {
        auto *description = g_content_type_get_description(type);
        if (description) {
            item.type_sort_key = natural_sort_key(description);
            g_free(description);
        }
    }
    g_object_unref(info);
}

static void sort_desktop_items() {
    TRACY_ZONE;
    const auto mode = conf_sort_by();
    const bool ascending = set->desktop_sort_ascending;
    std::ranges::sort(desktop_items, [&mode, ascending](const DesktopItem* lhs, const DesktopItem* rhs) {
        if (lhs->is_folder != rhs->is_folder)
            return lhs->is_folder;

        const auto ordered_before = [ascending](const auto& left, const auto& right) {
            return ascending ? left < right : right < left;
        };

        if (mode == "size" && !lhs->is_folder) {
            if (lhs->sort_size.has_value() != rhs->sort_size.has_value())
                return lhs->sort_size.has_value();
            if (lhs->sort_size != rhs->sort_size)
                return ordered_before(lhs->sort_size, rhs->sort_size);
        } else if (mode == "type") {
            if (lhs->type_sort_key.empty() != rhs->type_sort_key.empty())
                return !lhs->type_sort_key.empty();
            if (lhs->type_sort_key != rhs->type_sort_key)
                return ordered_before(lhs->type_sort_key, rhs->type_sort_key);
        } else if (mode == "date_modified") {
            if (lhs->sort_modified.has_value() != rhs->sort_modified.has_value())
                return lhs->sort_modified.has_value();
            if (lhs->sort_modified != rhs->sort_modified)
                return ordered_before(lhs->sort_modified, rhs->sort_modified);
        }

        if (lhs->name_sort_key != rhs->name_sort_key)
            return ordered_before(lhs->name_sort_key, rhs->name_sort_key);
        return ordered_before(lhs->full_filepath, rhs->full_filepath);
    });
}

static std::string trim_copy(std::string value);

static std::string remove_desktop_exec_field_codes(const std::string& exec) {
    TRACY_ZONE;
    std::string result;
    result.reserve(exec.size());

    for (size_t i = 0; i < exec.size(); ++i) {
        if (exec[i] != '%') {
            result += exec[i];
            continue;
        }

        if (i + 1 < exec.size()) {
            ++i;
            // "%%" is a literal percent sign.
            if (exec[i] == '%')
                result += '%';
        }
    }

    return trim_copy(std::move(result));
}

std::string desktop_file::exec_without_field_codes(const std::string& exec) {
    return remove_desktop_exec_field_codes(exec);
}

std::unordered_map<std::string, std::string> desktop_file::read_entry(const std::filesystem::path& path,
                                                                      std::vector<Action>* actions) {
    TRACY_ZONE;
    std::unordered_map<std::string, std::string> entry;
    if (actions)
        actions->clear();
    std::ifstream file(path);
    if (!file)
        return entry;

    std::unordered_map<std::string, std::unordered_map<std::string, std::string>> action_groups;
    static constexpr std::string_view kActionPrefix = "[Desktop Action ";

    std::string line;
    bool inDesktopEntry = false;
    bool sawDesktopEntry = false;
    std::string current_action_id;
    auto trim_sv = [](std::string_view sv) -> std::string_view {
        size_t s = 0;
        while (s < sv.size() && std::isspace(static_cast<unsigned char>(sv[s])))
            ++s;
        size_t e = sv.size();
        while (e > s && std::isspace(static_cast<unsigned char>(sv[e - 1])))
            --e;
        return sv.substr(s, e - s);
    };
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty() || line[0] == '#')
            continue;
        if (line.starts_with('[') && line.ends_with(']')) {
            if (inDesktopEntry && !actions)
                break;
            inDesktopEntry = (line == "[Desktop Entry]");
            if (inDesktopEntry)
                sawDesktopEntry = true;
            if (actions && line.starts_with(kActionPrefix) && line.size() > kActionPrefix.size() + 1)
                current_action_id = line.substr(kActionPrefix.size(), line.size() - kActionPrefix.size() - 1);
            else
                current_action_id.clear();
            continue;
        }
        if (!inDesktopEntry && current_action_id.empty())
            continue;

        const auto separator = line.find('=');
        if (separator == std::string::npos)
            continue;

        // Spaces around the '=' are not part of the key or the value.
        std::string_view sv(line);
        auto key = trim_sv(sv.substr(0, separator));
        if (key.empty())
            continue;
        auto value = trim_sv(sv.substr(separator + 1));

        if (inDesktopEntry)
            entry[std::string(key)] = std::string(value);
        else
            action_groups[current_action_id][std::string(key)] = std::string(value);
    }
    (void) sawDesktopEntry;

    if (actions) {
        if (auto it = entry.find("Actions"); it != entry.end() && !it->second.empty()) {
            const auto& actions_list = it->second;
            size_t start = 0;
            while (start < actions_list.size()) {
                size_t end = actions_list.find(';', start);
                if (end == std::string::npos)
                    end = actions_list.size();
                auto id = trim_copy(actions_list.substr(start, end - start));
                start = end + 1;
                if (id.empty())
                    continue;

                auto group_it = action_groups.find(id);
                if (group_it == action_groups.end())
                    continue;
                const auto& group = group_it->second;
                auto name_it = group.find("Name");
                auto exec_it = group.find("Exec");
                if (name_it == group.end() || name_it->second.empty() || exec_it == group.end())
                    continue;
                auto exec = remove_desktop_exec_field_codes(exec_it->second);
                if (exec.empty())
                    continue;

                Action action;
                action.name = name_it->second;
                action.exec = std::move(exec);
                if (auto icon_it = group.find("Icon"); icon_it != group.end())
                    action.icon = icon_it->second;
                actions->push_back(std::move(action));
            }
        }
    }
    return entry;
}

static void read_desktop_file(DesktopItem& item, const std::filesystem::path& path) {
    TRACY_ZONE;
    auto entry = desktop_file::read_entry(path);
    if (auto it = entry.find("Name"); it != entry.end())
        item.name = it->second;
    if (auto it = entry.find("Icon"); it != entry.end())
        item.icon = it->second;
    if (auto it = entry.find("Exec"); it != entry.end())
        item.exec = remove_desktop_exec_field_codes(it->second);
}

static void refresh_desktop_item(DesktopItem& item, const std::filesystem::path& path, bool isFolder) {
    TRACY_ZONE;
    item.full_filepath = path.string();
    item.name = isFolder ? path.filename().string() : path.stem().string();
    item.extension = isFolder ? std::string{} : lowercase(path.extension().string());
    item.icon.clear();
    item.exec.clear();
    item.is_folder = isFolder;

    if (item.extension == ".desktop")
        read_desktop_file(item, path);
    refresh_sort_metadata(item);
}

static void add_icon_candidate(std::vector<std::string>& candidates, const std::string& candidate) {
    if (!candidate.empty())
        candidates.push_back(candidate);
}

static void add_desktop_file_icon_candidates(DesktopItem& item) {
    TRACY_ZONE;
    if (item.extension != ".desktop")
        return;

    const std::filesystem::path path(item.full_filepath);
    std::vector<std::string> candidates;
    add_icon_candidate(candidates, item.icon);
    add_icon_candidate(candidates, lowercase(item.icon));
    add_icon_candidate(candidates, item.name);
    add_icon_candidate(candidates, lowercase(item.name));
    add_icon_candidate(candidates, item.exec);
    add_icon_candidate(candidates, path.stem().string());
    add_icon_candidate(candidates, lowercase(path.stem().string()));
    item.icons_for_mime.insert(item.icons_for_mime.begin(), candidates.begin(), candidates.end());
}

static void add_mime_icon_candidates(DesktopItem& item) {
    TRACY_ZONE;
    auto file = g_file_new_for_path(item.full_filepath.c_str());
    GFileInfo *info = g_file_query_info(file, G_FILE_ATTRIBUTE_STANDARD_ICON, G_FILE_QUERY_INFO_NONE, NULL, nullptr);

    if (!info) {
        g_object_unref(file);
        return;
    }

    gchar **attrs = g_file_info_list_attributes(info, nullptr);

    for (int i = 0; attrs[i] != nullptr; ++i) {
        const char *name = attrs[i];
        GFileAttributeType type = g_file_info_get_attribute_type(info, name);

        if (type != G_FILE_ATTRIBUTE_TYPE_OBJECT)
            continue;

        GObject *obj = g_file_info_get_attribute_object(info, name);
        if (!G_IS_THEMED_ICON(obj))
            continue;

        const gchar * const *names = g_themed_icon_get_names(G_THEMED_ICON(obj));
        for (int j = 0; names[j] != nullptr; ++j)
            item.icons_for_mime.push_back(names[j]);
    }

    g_strfreev(attrs);
    g_object_unref(info);
    g_object_unref(file);
}

static int latest_desktop_watch = -1;

void on_change_in_desktop_folder() {
    TRACY_ZONE;
    //notify("change in desktop foldler");
    auto folder = Hyprutils::Path::resolvePath(conf_desktop_folder());
    if (!folder.has_value()) {
        clear_desktop_items();
        return;
    }

    std::error_code ec;
    if (!std::filesystem::is_directory(folder.value(), ec)) {
        clear_desktop_items();
        return;
    }

    std::vector<DesktopItem> scanned;
    std::unordered_set<std::string> seenPaths;
    std::filesystem::directory_iterator iterator(folder.value(), std::filesystem::directory_options::skip_permission_denied, ec);
    const std::filesystem::directory_iterator end;

    while (!ec && iterator != end) {
        const auto& entry = *iterator;
        const auto path = entry.path();
        if (path.filename().string().starts_with('.')) {
            iterator.increment(ec);
            continue;
        }

        const bool isFolder = entry.is_directory(ec);
        if (ec) {
            ec.clear();
            iterator.increment(ec);
            continue;
        }

        const auto fullPath = path.string();
        seenPaths.insert(fullPath);
        scanned.emplace_back();
        refresh_desktop_item(scanned.back(), path, isFolder);
        add_mime_icon_candidates(scanned.back());
        add_desktop_file_icon_candidates(scanned.back());

        iterator.increment(ec);
    }

    for (size_t i = 0; i < desktop_items.size();) {
        if (!seenPaths.contains(desktop_items[i]->full_filepath)) {
            detach_desktop_item_containers(desktop_items[i]);
            delete desktop_items[i];
            desktop_items.erase(desktop_items.begin() + i);
            continue;
        }
        ++i;
    }

    std::unordered_map<std::string, DesktopItem*> existing;
    existing.reserve(desktop_items.size());
    for (auto* item : desktop_items)
        existing.emplace(item->full_filepath, item);

    for (const auto& scannedItem : scanned) {
        auto it = existing.find(scannedItem.full_filepath);
        if (it != existing.end()) {
            auto* item = it->second;
            *item = scannedItem;
            continue;
        }

        auto item = new DesktopItem(scannedItem);
        desktop_items.push_back(item);
    }

    sort_desktop_items();
}

void watch_desktop_folder() {
    TRACY_ZONE;
    auto folder = Hyprutils::Path::resolvePath(conf_desktop_folder());
    if (!folder.has_value()) {
        clear_desktop_items();
        return;
    }
    if (!std::filesystem::exists(folder.value()))
        return;
    static Timer *t = nullptr;
    static long time_made = 0;
    
    latest_desktop_watch = watch_file(folder.value(), [](FileWatchUpdate update, int fd) {
        if (t) {
            auto current = get_current_time_in_ms();
            if ((current - time_made) > 1200) { // allow a reset if timer still exists after a second
                t = nullptr;
            } else {
                return;
            }
        }
            
        t = later(1000, [](Timer *) {
            on_change_in_desktop_folder();
            
            damage_all();
            t = nullptr;
        });
        time_made = get_current_time_in_ms();
    });
}

enum PinResizeEdge {
    PIN_EDGE_NONE   = 0,
    PIN_EDGE_LEFT   = 1 << 0,
    PIN_EDGE_RIGHT  = 1 << 1,
    PIN_EDGE_TOP    = 1 << 2,
    PIN_EDGE_BOTTOM = 1 << 3,
};

static constexpr float PINNED_BORDER_PX = 10.0f;
static constexpr float PINNED_RESIZE_MARGIN = 8.0f;
static constexpr float PINNED_MIN_INNER = 64.0f;
static constexpr float PINNED_DEFAULT_MAX_INNER = 280.0f;
static constexpr float PINNED_DEFAULT_MIN_LONG_EDGE = 120.0f;
static constexpr float PINNED_TACK_SIZE = 22.0f;
static constexpr float PINNED_TACK_HIT_SIZE = 26.0f;
static constexpr float PINNED_TACK_Y_OFFSET = 5.0f;

static bool is_image_file(const std::string& path);
static bool is_pinnable_image_file(const std::string& path);

struct IcoContainerData : UserData {
    std::string name;
    Container *c;
    long last_time_pressed = 0;
    bool is_selected = false;
    bool is_renaming = false;
    // Grid slot; (0,0) is top-left, (0,1) is the slot below. (-1,-1) = unset.
    int x_pos = -1;
    int y_pos = -1;
    float drag_offset_x = 0;
    float drag_offset_y = 0;
    bool is_dragging = false;
    bool is_settling = false;
    float settle_from_x = 0;
    float settle_from_y = 0;
    long settle_start_ms = 0;
    // Open feedback: icon and label punch in and spring back (see punch_scale).
    bool is_punching = false;
    long punch_start_ms = 0;
    TextureInfo icon_shadow;
    TextureInfo label_shadow;
    int icon_shadow_source = -1;
    
    float texture_scale = 0;

    // Pinned desktop photo mode (free-positioned, resizable, white border + tack).
    bool is_pinned_image = false;
    bool pinned_state_checked = false;
    float pinned_x = 0.0f;
    float pinned_y = 0.0f;
    float pinned_w = 0.0f;
    float pinned_h = 0.0f;
    float pinned_aspect = 1.0f;
    int pinned_z = 0;
    TextureInfo pinned_texture;
    bool pinned_texture_attempted = false;
    std::string pinned_texture_path;
    int pinned_resize_edges = PIN_EDGE_NONE;
    bool is_resizing_pinned = false;
    bool tack_hovered = false;
    bool tack_pressing = false;
    Bounds resize_initial_bounds;

    void clear_pinned_texture() {
        free_text_texture(pinned_texture.id);
        pinned_texture = TextureInfo();
        pinned_texture_attempted = false;
        pinned_texture_path.clear();
    }

    void clear_textures(bool reset_datum = true) {
    TRACY_ZONE;
        if (reset_datum) {
            for (const auto *key : {"label", "icon", "folder", "text-plain"}) {
                auto *texture = datum<TextureInfo>(c, key);
                free_text_texture(texture->id);
                *texture = TextureInfo();
            }
            *datum<bool>(c, "icon_attempted") = false;
            *datum<bool>(c, "fallbacks_attempted") = false;
        }
        free_text_texture(icon_shadow.id);
        free_text_texture(label_shadow.id);
        icon_shadow = TextureInfo();
        label_shadow = TextureInfo();
        icon_shadow_source = -1;
    }

    ~IcoContainerData() {
        clear_textures(false);
        clear_pinned_texture();
    }
};

static constexpr float ICON_SETTLE_MS = 90.f;

static long long grid_key(int x, int y) {
    return (static_cast<long long>(x) << 32) ^ static_cast<unsigned int>(y);
}

static void damage_icon(Container *icon) {
    auto b = icon->real_bounds;
    b.grow(20);
    hypriso->damage_box(b);
}

// Taken from calibre's cover grid (gui2/library/alternate_views.py, CoverDelegate):
// a 500ms QPropertyAnimation with key values 1.0 -> 0.5 (at 0.5) -> 1.0 and
// QEasingCurve::OutInCirc applied to the whole progress before keyframe lookup.
static constexpr float ICON_PUNCH_MS = 500.f;
static constexpr float ICON_PUNCH_DEPTH = 0.5f;
// When false only the icon punches; the label stays put.
static constexpr bool include_label = true;

static float punch_scale(float t) {
    TRACY_ZONE;
    t = std::clamp(t, 0.f, 1.f);
    const float u = 2.f * t - 1.f;
    const float root = std::sqrt(std::max(0.f, 1.f - u * u));
    // Qt easeOutInCirc: easeOutCirc(2t)/2, then easeInCirc(2t-1)/2 + 0.5.
    const float e = t < .5f ? root * .5f : (1.f - root) * .5f + .5f;
    if (e < .5f)
        return 1.f + (ICON_PUNCH_DEPTH - 1.f) * (e / .5f);
    return ICON_PUNCH_DEPTH + (1.f - ICON_PUNCH_DEPTH) * ((e - .5f) / .5f);
}

static void begin_icon_punch(Container *icon) {
    TRACY_ZONE;
    auto *ico = (IcoContainerData *)icon->user_data;
    ico->is_punching = true;
    ico->punch_start_ms = get_current_time_in_ms();
    damage_icon(icon);
    request_refresh_only();
}

static void punch_icons_for_paths(const std::vector<std::string> &paths) {
    TRACY_ZONE;
    for (auto *desktop : actual_root->children) {
        if (desktop->custom_type != (int) TYPE::DESKTOP_ICONS)
            continue;
        for (auto *icon : desktop->children) {
            auto *item = *datum<DesktopItem *>(icon, "DesktopItem");
            if (item && std::find(paths.begin(), paths.end(), item->full_filepath) != paths.end())
                begin_icon_punch(icon);
        }
    }
}

static void begin_icon_settle(Container *icon) {
    TRACY_ZONE;
    auto *ico = (IcoContainerData *)icon->user_data;
    ico->is_settling = true;
    ico->settle_from_x = icon->real_bounds.x;
    ico->settle_from_y = icon->real_bounds.y;
    ico->settle_start_ms = get_current_time_in_ms();
    damage_icon(icon);
    request_refresh_only();
}

static std::string trim_copy(std::string value) {
    TRACY_ZONE;
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front())))
        value.erase(value.begin());
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back())))
        value.pop_back();
    return value;
}

static std::filesystem::path icon_positions_conf_path() {
    TRACY_ZONE;
    const char *home = std::getenv("HOME");
    if (!home)
        return {};
    return std::filesystem::path(home) / ".config/mylar/desktop_icons.conf";
}

static std::string current_desktop_section_key() {
    TRACY_ZONE;
    auto folder = Hyprutils::Path::resolvePath(conf_desktop_folder());
    if (folder.has_value())
        return folder.value();
    return conf_desktop_folder();
}

static std::string icon_entry_name(DesktopItem *item) {
    return std::filesystem::path(item->full_filepath).filename().string();
}

// section path -> entry name -> (x, y)
using IconPosMap = std::unordered_map<std::string, std::pair<int, int>>;
using IconPosSections = std::map<std::string, IconPosMap>;

static IconPosSections read_icon_position_sections() {
    TRACY_ZONE;
    IconPosSections sections;
    const auto path = icon_positions_conf_path();
    if (path.empty() || !std::filesystem::exists(path))
        return sections;

    std::ifstream in(path);
    if (!in)
        return sections;

    std::string line;
    std::string current;
    while (std::getline(in, line)) {
        line = trim_copy(std::move(line));
        if (line.empty() || line[0] == '#')
            continue;

        if (line.front() == '[' && line.back() == ']') {
            current = line.substr(1, line.size() - 2);
            sections.try_emplace(current);
            continue;
        }

        if (current.empty())
            continue;

        const auto eq = line.find('=');
        if (eq == std::string::npos)
            continue;

        const std::string name = trim_copy(line.substr(0, eq));
        const std::string rest = trim_copy(line.substr(eq + 1));
        if (name.empty())
            continue;

        const auto comma = rest.find(',');
        if (comma == std::string::npos)
            continue;

        try {
            const int x = std::stoi(trim_copy(rest.substr(0, comma)));
            const int y = std::stoi(trim_copy(rest.substr(comma + 1)));
            sections[current][name] = {x, y};
        } catch (...) {
            continue;
        }
    }

    return sections;
}

static void write_icon_position_sections(const IconPosSections &sections) {
    TRACY_ZONE;
    const auto path = icon_positions_conf_path();
    if (path.empty())
        return;

    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::trunc);
    if (!out)
        return;

    out << "# mylar desktop icon positions (x,y grid slots per desktop folder)\n";
    for (const auto &[section, entries] : sections) {
        out << '\n' << '[' << section << "]\n";
        for (const auto &[name, pos] : entries)
            out << name << '=' << pos.first << ',' << pos.second << '\n';
    }
}

static void save_icon_positions(Container *desktop) {
    TRACY_ZONE;
    if (!desktop)
        return;

    const auto section = current_desktop_section_key();
    if (section.empty())
        return;

    auto sections = read_icon_position_sections();
    IconPosMap current;
    current.reserve(desktop->children.size());
    for (auto *child : desktop->children) {
        auto *ico = (IcoContainerData *)child->user_data;
        if (ico->is_pinned_image || ico->x_pos < 0 || ico->y_pos < 0)
            continue;
        DesktopItem *item = *datum<DesktopItem *>(child, "DesktopItem");
        if (!item)
            continue;
        current[icon_entry_name(item)] = {ico->x_pos, ico->y_pos};
    }
    sections[section] = std::move(current);
    write_icon_position_sections(sections);
}

// Loads persisted grid positions into icons (keyed by entry name within the desktop folder section).
static void load_icon_positions_from_save(Container *desktop) {
    TRACY_ZONE;
    if (!desktop)
        return;

    const auto section = current_desktop_section_key();
    if (section.empty())
        return;

    const auto sections = read_icon_position_sections();
    const auto it = sections.find(section);
    if (it == sections.end())
        return;

    std::unordered_set<long long> occupied;
    occupied.reserve(desktop->children.size());
    for (auto *child : desktop->children) {
        auto *ico = (IcoContainerData *)child->user_data;
        if (ico->is_pinned_image || ico->x_pos < 0 || ico->y_pos < 0)
            continue;
        occupied.insert(grid_key(ico->x_pos, ico->y_pos));
    }

    for (auto *child : desktop->children) {
        auto *ico = (IcoContainerData *)child->user_data;
        if (ico->is_pinned_image || (ico->x_pos >= 0 && ico->y_pos >= 0))
            continue;

        DesktopItem *item = *datum<DesktopItem *>(child, "DesktopItem");
        if (!item)
            continue;

        const auto pit = it->second.find(icon_entry_name(item));
        if (pit == it->second.end())
            continue;

        const int x = pit->second.first;
        const int y = pit->second.second;
        if (x < 0 || y < 0)
            continue;
        if (occupied.contains(grid_key(x, y)))
            continue;

        ico->x_pos = x;
        ico->y_pos = y;
        occupied.insert(grid_key(x, y));
    }
}

struct PinnedImageRecord {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
    int z = 0;
};

using PinnedImageMap = std::unordered_map<std::string, PinnedImageRecord>;
using PinnedImageSections = std::map<std::string, PinnedImageMap>;

static std::unordered_map<std::string, std::pair<float, float>> pending_pin_drops;

static std::filesystem::path pinned_images_conf_path() {
    TRACY_ZONE;
    const char *home = std::getenv("HOME");
    if (!home)
        return {};
    return std::filesystem::path(home) / ".config/mylar/desktop_pinned.conf";
}

static PinnedImageSections read_pinned_image_sections() {
    TRACY_ZONE;
    PinnedImageSections sections;
    const auto path = pinned_images_conf_path();
    if (path.empty() || !std::filesystem::exists(path))
        return sections;

    std::ifstream in(path);
    if (!in)
        return sections;

    std::string line;
    std::string current;
    while (std::getline(in, line)) {
        line = trim_copy(std::move(line));
        if (line.empty() || line[0] == '#')
            continue;
        if (line.front() == '[' && line.back() == ']') {
            current = line.substr(1, line.size() - 2);
            sections.try_emplace(current);
            continue;
        }
        if (current.empty())
            continue;

        const auto eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        const std::string name = trim_copy(line.substr(0, eq));
        const std::string rest = trim_copy(line.substr(eq + 1));
        if (name.empty())
            continue;

        std::vector<std::string> parts;
        size_t start = 0;
        while (start <= rest.size()) {
            const size_t comma = rest.find(',', start);
            if (comma == std::string::npos) {
                parts.push_back(trim_copy(rest.substr(start)));
                break;
            }
            parts.push_back(trim_copy(rest.substr(start, comma - start)));
            start = comma + 1;
        }
        if (parts.size() < 4)
            continue;
        try {
            PinnedImageRecord rec;
            rec.x = std::stof(parts[0]);
            rec.y = std::stof(parts[1]);
            rec.w = std::stof(parts[2]);
            rec.h = std::stof(parts[3]);
            rec.z = parts.size() >= 5 ? std::stoi(parts[4]) : 0;
            sections[current][name] = rec;
        } catch (...) {
            continue;
        }
    }
    return sections;
}

static void write_pinned_image_sections(const PinnedImageSections &sections) {
    TRACY_ZONE;
    const auto path = pinned_images_conf_path();
    if (path.empty())
        return;

    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::trunc);
    if (!out)
        return;

    out << "# mylar pinned desktop images (x,y,w,h,z per desktop folder)\n";
    for (const auto &[section, entries] : sections) {
        if (entries.empty())
            continue;
        out << '\n' << '[' << section << "]\n";
        for (const auto &[name, rec] : entries)
            out << name << '=' << rec.x << ',' << rec.y << ',' << rec.w << ',' << rec.h << ',' << rec.z << '\n';
    }
}

static void save_pinned_images(Container *desktop) {
    TRACY_ZONE;
    if (!desktop)
        return;

    const auto section = current_desktop_section_key();
    if (section.empty())
        return;

    auto sections = read_pinned_image_sections();
    PinnedImageMap current;
    for (auto *child : desktop->children) {
        auto *ico = (IcoContainerData *)child->user_data;
        if (!ico || !ico->is_pinned_image)
            continue;
        DesktopItem *item = *datum<DesktopItem *>(child, "DesktopItem");
        if (!item)
            continue;
        current[icon_entry_name(item)] = PinnedImageRecord{
            ico->pinned_x, ico->pinned_y, ico->pinned_w, ico->pinned_h, ico->pinned_z
        };
    }
    if (current.empty())
        sections.erase(section);
    else
        sections[section] = std::move(current);
    write_pinned_image_sections(sections);
}

static TextureInfo load_pinned_image_texture(const std::string &path) {
    TRACY_ZONE;
    cairo_surface_t *surface = nullptr;
    load_icon_full_path(&surface, path);

    if (!surface) {
        GdkPixbuf *pixbuf = gdk_pixbuf_new_from_file(path.c_str(), nullptr);
        if (pixbuf) {
            const int w = gdk_pixbuf_get_width(pixbuf);
            const int h = gdk_pixbuf_get_height(pixbuf);
            const int n_channels = gdk_pixbuf_get_n_channels(pixbuf);
            const int rowstride = gdk_pixbuf_get_rowstride(pixbuf);
            const guchar *pixels = gdk_pixbuf_get_pixels(pixbuf);
            if (w > 0 && h > 0 && (n_channels == 3 || n_channels == 4) && pixels) {
                cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
                if (cairo_surface_status(s) == CAIRO_STATUS_SUCCESS) {
                    unsigned char *dst_data = cairo_image_surface_get_data(s);
                    const int dst_stride = cairo_image_surface_get_stride(s);
                    for (int y = 0; y < h; ++y) {
                        const guchar *src = pixels + y * rowstride;
                        unsigned char *dst = dst_data + y * dst_stride;
                        for (int x = 0; x < w; ++x) {
                            const unsigned char r = src[0];
                            const unsigned char g = src[1];
                            const unsigned char b = src[2];
                            const unsigned char a = n_channels == 4 ? src[3] : 255;
                            dst[0] = (unsigned char)((b * a + 127) / 255);
                            dst[1] = (unsigned char)((g * a + 127) / 255);
                            dst[2] = (unsigned char)((r * a + 127) / 255);
                            dst[3] = a;
                            src += n_channels;
                            dst += 4;
                        }
                    }
                    cairo_surface_mark_dirty(s);
                    surface = s;
                } else {
                    cairo_surface_destroy(s);
                }
            }
            g_object_unref(pixbuf);
        }
    }

    if (!surface)
        return {};

    const int w = cairo_image_surface_get_width(surface);
    const int h = cairo_image_surface_get_height(surface);
    static constexpr int MAX_PINNED_TEX_DIM = 2048;
    if (w > MAX_PINNED_TEX_DIM || h > MAX_PINNED_TEX_DIM) {
        const double ratio = static_cast<double>(MAX_PINNED_TEX_DIM) / std::max(w, h);
        const int nw = std::max(1, static_cast<int>(std::lround(w * ratio)));
        const int nh = std::max(1, static_cast<int>(std::lround(h * ratio)));
        cairo_surface_t *scaled = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, nw, nh);
        if (cairo_surface_status(scaled) == CAIRO_STATUS_SUCCESS) {
            cairo_t *cr = cairo_create(scaled);
            cairo_scale(cr, static_cast<double>(nw) / w, static_cast<double>(nh) / h);
            cairo_set_source_surface(cr, surface, 0, 0);
            cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BEST);
            cairo_paint(cr);
            cairo_destroy(cr);
            cairo_surface_destroy(surface);
            surface = scaled;
        } else {
            cairo_surface_destroy(scaled);
        }
    }

    TextureInfo info = gen_texture(surface);
    cairo_surface_destroy(surface);
    return info;
}

static void ensure_pinned_texture(IcoContainerData *ico, const std::string &path) {
    TRACY_ZONE;
    if (!ico)
        return;
    if (ico->pinned_texture_attempted && ico->pinned_texture_path == path)
        return;
    ico->clear_pinned_texture();
    ico->pinned_texture_attempted = true;
    ico->pinned_texture_path = path;
    ico->pinned_texture = load_pinned_image_texture(path);
    if (ico->pinned_texture.id != -1 && ico->pinned_texture.w > 0 && ico->pinned_texture.h > 0) {
        ico->pinned_aspect = static_cast<float>(ico->pinned_texture.w) / static_cast<float>(ico->pinned_texture.h);
    }
}

static TextureInfo pinned_tack_tex;
static TextureInfo pinned_tack_hover_tex;
static float pinned_tack_tex_scale = 0.0f;

static void clear_pinned_tack_textures() {
    free_text_texture(pinned_tack_tex.id);
    free_text_texture(pinned_tack_hover_tex.id);
    pinned_tack_tex = TextureInfo();
    pinned_tack_hover_tex = TextureInfo();
    pinned_tack_tex_scale = 0.0f;
}

static TextureInfo render_tack_texture(float s, bool hovered) {
    TRACY_ZONE;
    const int size = std::max(16, static_cast<int>(std::ceil(PINNED_TACK_SIZE * s)));
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(surface);
        return {};
    }
    cairo_t *cr = cairo_create(surface);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    const double cx = size * 0.5;
    const double cy = size * 0.5;
    const double r = (hovered ? 7.2 : 6.5) * s;

    // Subtle hover ring
    if (hovered) {
        cairo_arc(cr, cx, cy, r + 2.4 * s, 0, 2.0 * M_PI);
        cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.45);
        cairo_fill(cr);
    }

    // Soft cast shadow on the photo border (offset down-right)
    {
        const double sx = cx + 1.8 * s;
        const double sy = cy + 2.5 * s;
        cairo_pattern_t *sh = cairo_pattern_create_radial(sx, sy, r * 0.2, sx, sy, r * 1.15);
        cairo_pattern_add_color_stop_rgba(sh, 0.0, 0.0, 0.0, 0.0, 0.42);
        cairo_pattern_add_color_stop_rgba(sh, 0.65, 0.0, 0.0, 0.0, 0.18);
        cairo_pattern_add_color_stop_rgba(sh, 1.0, 0.0, 0.0, 0.0, 0.0);
        cairo_set_source(cr, sh);
        cairo_arc(cr, sx, sy, r * 1.15, 0, 2.0 * M_PI);
        cairo_fill(cr);
        cairo_pattern_destroy(sh);
    }

    // Pushpin outer rim / shadow edge
    cairo_arc(cr, cx, cy, r, 0, 2.0 * M_PI);
    {
        cairo_pattern_t *head = cairo_pattern_create_radial(
            cx - r * 0.30, cy - r * 0.30, r * 0.08,
            cx, cy, r);
        if (hovered) {
            cairo_pattern_add_color_stop_rgba(head, 0.0, 0.99, 0.45, 0.43, 1.0);
            cairo_pattern_add_color_stop_rgba(head, 0.55, 0.90, 0.22, 0.22, 1.0);
            cairo_pattern_add_color_stop_rgba(head, 1.0, 0.62, 0.10, 0.11, 1.0);
        } else {
            cairo_pattern_add_color_stop_rgba(head, 0.0, 0.95, 0.38, 0.36, 1.0);
            cairo_pattern_add_color_stop_rgba(head, 0.55, 0.82, 0.18, 0.19, 1.0);
            cairo_pattern_add_color_stop_rgba(head, 1.0, 0.54, 0.09, 0.10, 1.0);
        }
        cairo_set_source(cr, head);
        cairo_fill_preserve(cr);
        cairo_pattern_destroy(head);
    }
    cairo_set_source_rgba(cr, 0.30, 0.04, 0.05, 0.55);
    cairo_set_line_width(cr, std::max(0.75, 0.9 * s));
    cairo_stroke(cr);

    // Subtle recessed inner cap ring (classic flat thumbtack / pushpin detail)
    cairo_arc(cr, cx, cy, r * 0.62, 0, 2.0 * M_PI);
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.18);
    cairo_set_line_width(cr, std::max(0.6, 0.75 * s));
    cairo_stroke(cr);

    // Specular highlight dot
    cairo_arc(cr, cx - r * 0.32, cy - r * 0.32, r * 0.22, 0, 2.0 * M_PI);
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.52);
    cairo_fill(cr);

    cairo_destroy(cr);
    TextureInfo info = gen_texture(surface);
    cairo_surface_destroy(surface);
    return info;
}

static void ensure_pinned_tack_textures(float s) {
    if (pinned_tack_tex_scale == s && pinned_tack_tex.id != -1 && pinned_tack_hover_tex.id != -1)
        return;
    clear_pinned_tack_textures();
    pinned_tack_tex_scale = s;
    pinned_tack_tex = render_tack_texture(s, false);
    pinned_tack_hover_tex = render_tack_texture(s, true);
}

static void damage_pinned_image(Container *c) {
    if (!c)
        return;
    auto b = c->real_bounds;
    b.grow(32);
    hypriso->damage_box(b);
}

static Bounds pinned_tack_bounds(const Bounds &photo_bounds) {
    const double cx = photo_bounds.x + photo_bounds.w * 0.5;
    const double cy = photo_bounds.y + PINNED_TACK_Y_OFFSET;
    return Bounds(cx - PINNED_TACK_HIT_SIZE * 0.5,
                  cy - PINNED_TACK_HIT_SIZE * 0.5,
                  PINNED_TACK_HIT_SIZE,
                  PINNED_TACK_HIT_SIZE);
}

static int pinned_resize_hit(const Bounds &photo_bounds, double mx, double my) {
    if (bounds_contains(pinned_tack_bounds(photo_bounds), mx, my))
        return PIN_EDGE_NONE;
    if (!bounds_contains(photo_bounds, mx, my))
        return PIN_EDGE_NONE;

    int edges = PIN_EDGE_NONE;
    if (mx - photo_bounds.x <= PINNED_RESIZE_MARGIN)
        edges |= PIN_EDGE_LEFT;
    else if (photo_bounds.right() - mx <= PINNED_RESIZE_MARGIN)
        edges |= PIN_EDGE_RIGHT;
    if (my - photo_bounds.y <= PINNED_RESIZE_MARGIN)
        edges |= PIN_EDGE_TOP;
    else if (photo_bounds.bottom() - my <= PINNED_RESIZE_MARGIN)
        edges |= PIN_EDGE_BOTTOM;
    return edges;
}

static const char *cursor_for_pinned_edges(int edges) {
    const bool l = (edges & PIN_EDGE_LEFT) != 0;
    const bool r = (edges & PIN_EDGE_RIGHT) != 0;
    const bool t = (edges & PIN_EDGE_TOP) != 0;
    const bool b = (edges & PIN_EDGE_BOTTOM) != 0;
    if (l && t) return "nw-resize";
    if (r && t) return "ne-resize";
    if (l && b) return "sw-resize";
    if (r && b) return "se-resize";
    if (t) return "n-resize";
    if (b) return "s-resize";
    if (l) return "w-resize";
    if (r) return "e-resize";
    return "";
}

static void clamp_pinned_bounds(Container *desktop, IcoContainerData *ico) {
    if (!desktop || !ico)
        return;
    const auto db = desktop->real_bounds;
    if (db.w <= 0 || db.h <= 0)
        return;
    const float max_w = std::max(PINNED_MIN_INNER + 2.0f * PINNED_BORDER_PX, static_cast<float>(db.w) * 0.92f);
    const float max_h = std::max(PINNED_MIN_INNER + 2.0f * PINNED_BORDER_PX, static_cast<float>(db.h) * 0.92f);
    if (ico->pinned_w > max_w || ico->pinned_h > max_h) {
        const float aspect = std::max(0.05f, ico->pinned_aspect);
        float iw = std::max(PINNED_MIN_INNER, ico->pinned_w - 2.0f * PINNED_BORDER_PX);
        float ih = iw / aspect;
        const float max_iw = std::max(PINNED_MIN_INNER, max_w - 2.0f * PINNED_BORDER_PX);
        const float max_ih = std::max(PINNED_MIN_INNER, max_h - 2.0f * PINNED_BORDER_PX);
        if (iw > max_iw) {
            iw = max_iw;
            ih = iw / aspect;
        }
        if (ih > max_ih) {
            ih = max_ih;
            iw = ih * aspect;
        }
        ico->pinned_w = std::round(iw + 2.0f * PINNED_BORDER_PX);
        ico->pinned_h = std::round(ih + 2.0f * PINNED_BORDER_PX);
    }
    const float top_margin = 10.0f;
    const float min_x = static_cast<float>(db.x);
    const float max_x = std::max(min_x, static_cast<float>(db.right()) - ico->pinned_w);
    const float min_y = static_cast<float>(db.y) + top_margin;
    const float max_y = std::max(min_y, static_cast<float>(db.bottom()) - ico->pinned_h);
    ico->pinned_x = std::clamp(ico->pinned_x, min_x, max_x);
    ico->pinned_y = std::clamp(ico->pinned_y, min_y, max_y);
}

static int next_pinned_z(Container *desktop) {
    int max_z = 0;
    if (!desktop)
        return 1;
    for (auto *child : desktop->children) {
        auto *ico = (IcoContainerData *)child->user_data;
        if (ico && ico->is_pinned_image)
            max_z = std::max(max_z, ico->pinned_z);
    }
    return max_z + 1;
}

static void sync_pinned_z_order(Container *desktop) {
    if (!desktop)
        return;
    for (auto *child : desktop->children) {
        auto *ico = (IcoContainerData *)child->user_data;
        if (!ico)
            continue;
        if (ico->is_pinned_image)
            child->z_index = 10 + std::max(0, ico->pinned_z);
        else
            child->z_index = ico->is_dragging ? 1 : 0;
    }
    // Hit testing (fill_list_with_pierced) checks children in order 0..n-1, so
    // pinned images must sit before normal icons, ordered by pinned_z descending.
    std::stable_sort(desktop->children.begin(), desktop->children.end(), [](Container *a, Container *b) {
        auto *ia = (IcoContainerData *)a->user_data;
        auto *ib = (IcoContainerData *)b->user_data;
        const bool pa = ia && ia->is_pinned_image;
        const bool pb = ib && ib->is_pinned_image;
        if (pa != pb)
            return pa;
        if (pa && pb)
            return ia->pinned_z > ib->pinned_z;
        return false;
    });
}

static void bring_pinned_to_front(Container *desktop, Container *c) {
    if (!desktop || !c)
        return;
    auto *ico = (IcoContainerData *)c->user_data;
    if (!ico || !ico->is_pinned_image)
        return;
    int max_z = 0;
    bool already_top = true;
    for (auto *child : desktop->children) {
        if (child == c)
            continue;
        auto *o = (IcoContainerData *)child->user_data;
        if (o && o->is_pinned_image) {
            max_z = std::max(max_z, o->pinned_z);
            if (o->pinned_z >= ico->pinned_z)
                already_top = false;
        }
    }
    if (!already_top) {
        ico->pinned_z = max_z + 1;
        sync_pinned_z_order(desktop);
        damage_pinned_image(c);
    }
}

static void init_default_pinned_geometry(Container *desktop, IcoContainerData *ico, float center_x, float center_y) {
    if (!ico)
        return;
    const float aspect = std::max(0.05f, ico->pinned_aspect);
    float iw = 220.0f;
    float ih = iw / aspect;
    if (ico->pinned_texture.id != -1 && ico->pinned_texture.w > 0 && ico->pinned_texture.h > 0) {
        iw = static_cast<float>(ico->pinned_texture.w);
        ih = static_cast<float>(ico->pinned_texture.h);
        const float long_edge = std::max(iw, ih);
        if (long_edge > PINNED_DEFAULT_MAX_INNER) {
            const float ratio = PINNED_DEFAULT_MAX_INNER / long_edge;
            iw *= ratio;
            ih *= ratio;
        } else if (long_edge < PINNED_DEFAULT_MIN_LONG_EDGE) {
            const float ratio = PINNED_DEFAULT_MIN_LONG_EDGE / long_edge;
            iw *= ratio;
            ih *= ratio;
        }
    }
    if (std::min(iw, ih) < PINNED_MIN_INNER) {
        const float ratio = PINNED_MIN_INNER / std::min(iw, ih);
        iw *= ratio;
        ih *= ratio;
    }
    ico->pinned_w = std::round(iw + 2.0f * PINNED_BORDER_PX);
    ico->pinned_h = std::round(ih + 2.0f * PINNED_BORDER_PX);
    ico->pinned_x = std::round(center_x - ico->pinned_w * 0.5f);
    ico->pinned_y = std::round(center_y - ico->pinned_h * 0.5f);
    clamp_pinned_bounds(desktop, ico);
}

static void load_pinned_images_from_save(Container *desktop) {
    TRACY_ZONE;
    if (!desktop)
        return;

    const auto section = current_desktop_section_key();
    if (section.empty())
        return;

    const auto sections = read_pinned_image_sections();
    const auto it = sections.find(section);

    for (auto *child : desktop->children) {
        auto *ico = (IcoContainerData *)child->user_data;
        if (!ico || ico->pinned_state_checked)
            continue;
        ico->pinned_state_checked = true;

        DesktopItem *item = *datum<DesktopItem *>(child, "DesktopItem");
        if (!item)
            continue;

        // Check if this item was just dropped with "Pin to desktop".
        if (auto pit = pending_pin_drops.find(item->full_filepath); pit != pending_pin_drops.end()) {
            const auto [dx, dy] = pit->second;
            pending_pin_drops.erase(pit);
            if (is_pinnable_image_file(item->full_filepath)) {
                ensure_pinned_texture(ico, item->full_filepath);
                if (ico->pinned_texture.id == -1)
                    continue;
                ico->is_pinned_image = true;
                ico->is_selected = false;
                ico->x_pos = -1;
                ico->y_pos = -1;
                ico->pinned_z = next_pinned_z(desktop);
                init_default_pinned_geometry(desktop, ico, dx, dy);
                child->real_bounds = Bounds(ico->pinned_x, ico->pinned_y, ico->pinned_w, ico->pinned_h);
                sync_pinned_z_order(desktop);
                save_pinned_images(desktop);
                save_icon_positions(desktop);
                damage_pinned_image(child);
                continue;
            }
        }

        if (it == sections.end())
            continue;

        const auto rit = it->second.find(icon_entry_name(item));
        if (rit == it->second.end())
            continue;
        if (!is_pinnable_image_file(item->full_filepath))
            continue;

        ensure_pinned_texture(ico, item->full_filepath);
        if (ico->pinned_texture.id == -1)
            continue;
        ico->is_pinned_image = true;
        ico->is_selected = false;
        ico->x_pos = -1;
        ico->y_pos = -1;
        ico->pinned_x = rit->second.x;
        ico->pinned_y = rit->second.y;
        ico->pinned_w = rit->second.w;
        ico->pinned_h = rit->second.h;
        ico->pinned_z = rit->second.z;
        if (ico->pinned_w <= 2.0f * PINNED_BORDER_PX || ico->pinned_h <= 2.0f * PINNED_BORDER_PX) {
            const auto db = desktop->real_bounds;
            init_default_pinned_geometry(desktop, ico,
                                         static_cast<float>(db.x + db.w * 0.5),
                                         static_cast<float>(db.y + db.h * 0.5));
        } else {
            clamp_pinned_bounds(desktop, ico);
        }
        child->real_bounds = Bounds(ico->pinned_x, ico->pinned_y, ico->pinned_w, ico->pinned_h);
    }
}

static std::pair<int, int> next_available_slot(const std::unordered_set<long long> &occupied, int cols, int rows, bool vertical) {
    TRACY_ZONE;
    cols = std::max(1, cols);
    rows = std::max(1, rows);
    if (vertical) {
        for (int x = 0;; ++x) {
            for (int y = 0; y < rows; ++y) {
                if (!occupied.contains(grid_key(x, y)))
                    return {x, y};
            }
        }
    }
    for (int y = 0;; ++y) {
        for (int x = 0; x < cols; ++x) {
            if (!occupied.contains(grid_key(x, y)))
                return {x, y};
        }
    }
}

// Desktop scrollbars in the style of settings.cpp: thin while scrolling or after
// entering the desktop, thicker with a subtle track while hovered or dragged,
// fading out after a moment without interaction.
static constexpr float dbar_thin       = 3.0f;
static constexpr float dbar_thick      = 6.0f;
static constexpr float dbar_hit_w      = 14.0f;
static constexpr float dbar_margin     = 4.0f;
static constexpr float dbar_min_thumb  = 30.0f;
static constexpr float dbar_min_compress_thumb = 14.0f;
static constexpr long  dbar_hold_ms    = 1000;
static constexpr long  dbar_fade_ms    = 350;
static constexpr float dbar_overscroll_max = 96.0f;
static constexpr float dbar_overscroll_resistance = 72.0f;
static constexpr float dbar_snapback_delay_ms = 90.0f;
static constexpr float dbar_drag_edge_zone = 56.0f;
static constexpr float dbar_drag_scroll_min_speed = 140.0f;
static constexpr float dbar_drag_scroll_max_speed = 560.0f;

static float apply_overscroll_delta(float current, float delta, float min_val, float max_val) {
    double pos = current;
    if (pos > max_val) {
        const double ex = pos - max_val;
        pos = max_val + ex + ex * ex / (2.0 * dbar_overscroll_resistance);
    } else if (pos < min_val) {
        const double ex = min_val - pos;
        pos = min_val - (ex + ex * ex / (2.0 * dbar_overscroll_resistance));
    }
    pos += delta;
    auto rubber_band = [](double excess) {
        return 2.0 * excess / (std::sqrt(1.0 + 2.0 * excess / dbar_overscroll_resistance) + 1.0);
    };
    if (pos > max_val)
        pos = max_val + rubber_band(pos - max_val);
    else if (pos < min_val)
        pos = min_val - rubber_band(min_val - pos);
    return static_cast<float>(std::clamp<double>(pos, min_val - dbar_overscroll_max, max_val + dbar_overscroll_max));
}

struct DesktopScrollData : UserData {
    float scroll_x = 0.0f;
    float scroll_y = 0.0f;
    float applied_scroll_x = 0.0f;
    float applied_scroll_y = 0.0f;
    float overflow_x = 0.0f;
    float overflow_y = 0.0f;
    float content_w = 0.0f;
    float content_h = 0.0f;

    SmoothScroll smooth_x;
    SmoothScroll smooth_y;

    bool mouse_in_desktop = false;
    bool vbar_hovered = false;
    bool hbar_hovered = false;
    bool vbar_dragging = false;
    bool hbar_dragging = false;
    bool bar_consumed_press = false;
    double bar_grab = 0.0;

    long last_interaction = -100000;
    long drag_autoscroll_ms = 0;
    Timer *fade_timer = nullptr;
    Timer *snapback_timer = nullptr;

    ~DesktopScrollData() override {
        if (fade_timer) {
            cancel_timer(fade_timer);
            fade_timer = nullptr;
        }
        if (snapback_timer) {
            cancel_timer(snapback_timer);
            snapback_timer = nullptr;
        }
    }
};

struct DesktopBarGeometry {
    double track_start = 0.0;
    double track_len = 0.0;
    double thumb_pos = 0.0;
    double thumb_len = 0.0;
};

static DesktopScrollData *desktop_scroll_data(Container *desktop) {
    return desktop ? static_cast<DesktopScrollData *>(desktop->user_data) : nullptr;
}

static bool desktop_vbar_geometry(Container *desktop, DesktopBarGeometry &g) {
    auto *d = desktop_scroll_data(desktop);
    if (!d || d->overflow_y <= 0.0f || d->content_h <= 0.0f)
        return false;
    const auto b = desktop->real_bounds;
    const double end_pad = d->overflow_x > 0.0f ? (dbar_margin * 2.0 + dbar_thick) : dbar_margin;
    g.track_start = b.y + dbar_margin;
    g.track_len = std::max(1.0, b.h - dbar_margin - end_pad);
    const double base_thumb = std::min(g.track_len, std::max<double>(dbar_min_thumb, g.track_len * (b.h / d->content_h)));
    const double over_start = std::max(0.0, static_cast<double>(d->applied_scroll_y));
    const double over_end = std::max(0.0, static_cast<double>(-d->applied_scroll_y - d->overflow_y));
    const double excess = over_start + over_end;
    g.thumb_len = std::min(g.track_len, std::max<double>(std::min(base_thumb, (double) dbar_min_compress_thumb), base_thumb - excess * 0.45));
    if (over_start > 0.0) {
        g.thumb_pos = g.track_start;
    } else if (over_end > 0.0) {
        g.thumb_pos = g.track_start + g.track_len - g.thumb_len;
    } else {
        const double t = std::clamp<double>(-d->applied_scroll_y / d->overflow_y, 0.0, 1.0);
        g.thumb_pos = g.track_start + t * (g.track_len - g.thumb_len);
    }
    return true;
}

static bool desktop_hbar_geometry(Container *desktop, DesktopBarGeometry &g) {
    auto *d = desktop_scroll_data(desktop);
    if (!d || d->overflow_x <= 0.0f || d->content_w <= 0.0f)
        return false;
    const auto b = desktop->real_bounds;
    const double end_pad = d->overflow_y > 0.0f ? (dbar_margin * 2.0 + dbar_thick) : dbar_margin;
    g.track_start = b.x + dbar_margin;
    g.track_len = std::max(1.0, b.w - dbar_margin - end_pad);
    const double base_thumb = std::min(g.track_len, std::max<double>(dbar_min_thumb, g.track_len * (b.w / d->content_w)));
    const double over_start = std::max(0.0, static_cast<double>(d->applied_scroll_x));
    const double over_end = std::max(0.0, static_cast<double>(-d->applied_scroll_x - d->overflow_x));
    const double excess = over_start + over_end;
    g.thumb_len = std::min(g.track_len, std::max<double>(std::min(base_thumb, (double) dbar_min_compress_thumb), base_thumb - excess * 0.45));
    if (over_start > 0.0) {
        g.thumb_pos = g.track_start;
    } else if (over_end > 0.0) {
        g.thumb_pos = g.track_start + g.track_len - g.thumb_len;
    } else {
        const double t = std::clamp<double>(-d->applied_scroll_x / d->overflow_x, 0.0, 1.0);
        g.thumb_pos = g.track_start + t * (g.track_len - g.thumb_len);
    }
    return true;
}

static bool desktop_vbar_hit(Container *desktop, double x, double y) {
    auto *d = desktop_scroll_data(desktop);
    if (!d || d->overflow_y <= 0.0f)
        return false;
    const auto b = desktop->real_bounds;
    const double max_y = b.y + b.h - (d->overflow_x > 0.0f ? dbar_hit_w : 0.0);
    return x >= b.x + b.w - dbar_hit_w && x <= b.x + b.w && y >= b.y && y <= max_y;
}

static bool desktop_hbar_hit(Container *desktop, double x, double y) {
    auto *d = desktop_scroll_data(desktop);
    if (!d || d->overflow_x <= 0.0f)
        return false;
    const auto b = desktop->real_bounds;
    const double max_x = b.x + b.w - (d->overflow_y > 0.0f ? dbar_hit_w : 0.0);
    return y >= b.y + b.h - dbar_hit_w && y <= b.y + b.h && x >= b.x && x <= max_x;
}

static bool desktop_bar_hit_any(Container *desktop, double x, double y) {
    return desktop_vbar_hit(desktop, x, y) || desktop_hbar_hit(desktop, x, y);
}

static void damage_desktop_bars(Container *desktop) {
    auto *d = desktop_scroll_data(desktop);
    if (!desktop || !d)
        return;
    const auto b = desktop->real_bounds;
    if (d->overflow_y > 0.0f) {
        Bounds vb(b.x + b.w - dbar_hit_w - 6.0, b.y, dbar_hit_w + 6.0, b.h);
        hypriso->damage_box(vb);
    }
    if (d->overflow_x > 0.0f) {
        Bounds hb(b.x, b.y + b.h - dbar_hit_w - 6.0, b.w, dbar_hit_w + 6.0);
        hypriso->damage_box(hb);
    }
}

static void desktop_bar_touch(Container *desktop) {
    auto *d = desktop_scroll_data(desktop);
    if (!d || (d->overflow_x <= 0.0f && d->overflow_y <= 0.0f))
        return;
    d->last_interaction = get_current_time_in_ms();
    if (d->fade_timer) {
        cancel_timer(d->fade_timer);
        d->fade_timer = nullptr;
    }
    damage_desktop_bars(desktop);
    request_refresh_only();
}

static void desktop_start_overscroll_snapback(Container *desktop) {
    auto *d = desktop_scroll_data(desktop);
    if (!d)
        return;
    if (d->snapback_timer) {
        cancel_timer(d->snapback_timer);
        d->snapback_timer = nullptr;
    }
    const float clamped_x = std::clamp(d->scroll_x, -d->overflow_x, 0.0f);
    const float clamped_y = std::clamp(d->scroll_y, -d->overflow_y, 0.0f);
    bool started = false;
    if (std::abs(d->scroll_x - clamped_x) > 0.25f) {
        d->smooth_x.start(d->scroll_x, clamped_x);
        started = true;
    } else {
        d->scroll_x = clamped_x;
    }
    if (std::abs(d->scroll_y - clamped_y) > 0.25f) {
        d->smooth_y.start(d->scroll_y, clamped_y);
        started = true;
    } else {
        d->scroll_y = clamped_y;
    }
    if (started) {
        hypriso->damage_box(desktop->real_bounds);
        request_refresh_only();
    }
}

static void desktop_schedule_overscroll_snapback(Container *desktop) {
    auto *d = desktop_scroll_data(desktop);
    if (!d)
        return;
    if (d->snapback_timer) {
        cancel_timer(d->snapback_timer);
        d->snapback_timer = nullptr;
    }
    const bool over_x = d->scroll_x > 0.25f || d->scroll_x < -d->overflow_x - 0.25f;
    const bool over_y = d->scroll_y > 0.25f || d->scroll_y < -d->overflow_y - 0.25f;
    if (!over_x && !over_y)
        return;
    std::weak_ptr<bool> life = desktop->lifetime;
    d->snapback_timer = later(dbar_snapback_delay_ms, [desktop, life](Timer *) {
        if (!life.lock())
            return;
        if (auto *sd = desktop_scroll_data(desktop))
            sd->snapback_timer = nullptr;
        desktop_start_overscroll_snapback(desktop);
    });
}

static void desktop_vbar_scroll_to(Container *desktop, double thumb_y) {
    auto *d = desktop_scroll_data(desktop);
    DesktopBarGeometry g;
    if (!d || !desktop_vbar_geometry(desktop, g))
        return;
    if (d->snapback_timer) {
        cancel_timer(d->snapback_timer);
        d->snapback_timer = nullptr;
    }
    const double room = g.track_len - g.thumb_len;
    const double t = room > 0.0 ? std::clamp((thumb_y - g.track_start) / room, 0.0, 1.0) : 0.0;
    d->smooth_y.stop();
    d->scroll_y = static_cast<float>(-t * d->overflow_y);
    hypriso->damage_box(desktop->real_bounds);
    request_refresh_only();
}

static void desktop_hbar_scroll_to(Container *desktop, double thumb_x) {
    auto *d = desktop_scroll_data(desktop);
    DesktopBarGeometry g;
    if (!d || !desktop_hbar_geometry(desktop, g))
        return;
    if (d->snapback_timer) {
        cancel_timer(d->snapback_timer);
        d->snapback_timer = nullptr;
    }
    const double room = g.track_len - g.thumb_len;
    const double t = room > 0.0 ? std::clamp((thumb_x - g.track_start) / room, 0.0, 1.0) : 0.0;
    d->smooth_x.stop();
    d->scroll_x = static_cast<float>(-t * d->overflow_x);
    hypriso->damage_box(desktop->real_bounds);
    request_refresh_only();
}

static bool is_cursor_in_desktop_area(Container *root, Container *desktop) {
    if (!root || !desktop)
        return false;
    if (!bounds_contains(desktop->real_bounds, root->mouse_current_x, root->mouse_current_y))
        return false;
    if (hypriso->has_top_or_overlay_layer_at_cursor())
        return false;
    auto pierced = pierced_containers(root, root->mouse_current_x, root->mouse_current_y);
    if (pierced.empty())
        return false;
    return pierced[0] == desktop || pierced[0]->parent == desktop;
}

static void desktop_handle_pointer_presence(Container *root, Container *desktop) {
    auto *d = desktop_scroll_data(desktop);
    if (!d)
        return;
    const bool in_desktop = is_cursor_in_desktop_area(root, desktop);
    if (in_desktop && !d->mouse_in_desktop) {
        d->mouse_in_desktop = true;
        desktop_bar_touch(desktop);
    } else if (!in_desktop && d->mouse_in_desktop) {
        d->mouse_in_desktop = false;
    }

    const bool vh = in_desktop && desktop_vbar_hit(desktop, root->mouse_current_x, root->mouse_current_y);
    const bool hh = in_desktop && !vh && desktop_hbar_hit(desktop, root->mouse_current_x, root->mouse_current_y);
    if (vh != d->vbar_hovered || hh != d->hbar_hovered) {
        d->vbar_hovered = vh;
        d->hbar_hovered = hh;
        desktop_bar_touch(desktop);
    }
}

static void desktop_handle_pointer_leave_check(Container *root, Container *desktop) {
    auto *d = desktop_scroll_data(desktop);
    if (!d)
        return;
    const bool in_desktop = is_cursor_in_desktop_area(root, desktop);
    if (!in_desktop)
        d->mouse_in_desktop = false;
    const bool vh = in_desktop && desktop_vbar_hit(desktop, root->mouse_current_x, root->mouse_current_y);
    const bool hh = in_desktop && !vh && desktop_hbar_hit(desktop, root->mouse_current_x, root->mouse_current_y);
    if (vh != d->vbar_hovered || hh != d->hbar_hovered) {
        d->vbar_hovered = vh;
        d->hbar_hovered = hh;
        desktop_bar_touch(desktop);
    }
}

static void desktop_handle_scroll(Container *root, Container *desktop, double scroll_x, double scroll_y, bool came_from_touchpad) {
    TRACY_ZONE;
    auto *d = desktop_scroll_data(desktop);
    if (!d || !set->desktop_icons)
        return;
    if (overview::suppresses_desktop_icons() || hypriso->has_top_or_overlay_layer_at_cursor() || heart::meta_pressed())
        return;
    if (d->overflow_x <= 0.0f && d->overflow_y <= 0.0f)
        return;

    // Touchpad axis_stop frames carry zero delta: release any rubber-band overscroll.
    if (came_from_touchpad && scroll_x == 0.0 && scroll_y == 0.0) {
        const bool over_x = d->scroll_x > 0.25f || d->scroll_x < -d->overflow_x - 0.25f;
        const bool over_y = d->scroll_y > 0.25f || d->scroll_y < -d->overflow_y - 0.25f;
        if (over_x || over_y) {
            desktop_start_overscroll_snapback(desktop);
            root->consumed_event = true;
        }
        return;
    }

    // When using a mouse wheel and only horizontal overflow exists, let the
    // vertical wheel scroll horizontally.
    if (!came_from_touchpad && scroll_x == 0.0 && scroll_y != 0.0 && d->overflow_y <= 0.0f && d->overflow_x > 0.0f) {
        scroll_x = scroll_y;
        scroll_y = 0.0;
    }

    bool scrolled = false;
    bool overscrolled = false;
    if (scroll_x != 0.0 && d->overflow_x > 0.0f) {
        const float dx = static_cast<float>(scroll_x * 3.0);
        if (came_from_touchpad) {
            d->smooth_x.stop();
            d->scroll_x = apply_overscroll_delta(d->applied_scroll_x, dx, -d->overflow_x, 0.0f);
            if (d->scroll_x > 0.25f || d->scroll_x < -d->overflow_x - 0.25f)
                overscrolled = true;
        } else {
            const float target = d->smooth_x.active ? static_cast<float>(d->smooth_x.to) : d->applied_scroll_x;
            const float next = target + dx;
            if (next > 0.0f || next < -d->overflow_x) {
                d->smooth_x.stop();
                d->scroll_x = apply_overscroll_delta(d->applied_scroll_x, dx * 0.55f, -d->overflow_x, 0.0f);
                overscrolled = true;
            } else {
                d->scroll_x = d->applied_scroll_x;
                d->smooth_x.scroll_by(d->applied_scroll_x, dx, -d->overflow_x, 0.0f);
            }
        }
        scrolled = true;
    }
    if (scroll_y != 0.0 && d->overflow_y > 0.0f) {
        const float dy = static_cast<float>(scroll_y * 3.0);
        if (came_from_touchpad) {
            d->smooth_y.stop();
            d->scroll_y = apply_overscroll_delta(d->applied_scroll_y, dy, -d->overflow_y, 0.0f);
            if (d->scroll_y > 0.25f || d->scroll_y < -d->overflow_y - 0.25f)
                overscrolled = true;
        } else {
            const float target = d->smooth_y.active ? static_cast<float>(d->smooth_y.to) : d->applied_scroll_y;
            const float next = target + dy;
            if (next > 0.0f || next < -d->overflow_y) {
                d->smooth_y.stop();
                d->scroll_y = apply_overscroll_delta(d->applied_scroll_y, dy * 0.55f, -d->overflow_y, 0.0f);
                overscrolled = true;
            } else {
                d->scroll_y = d->applied_scroll_y;
                d->smooth_y.scroll_by(d->applied_scroll_y, dy, -d->overflow_y, 0.0f);
            }
        }
        scrolled = true;
    }

    if (!scrolled)
        return;

    if (overscrolled)
        desktop_schedule_overscroll_snapback(desktop);
    else if (d->snapback_timer) {
        cancel_timer(d->snapback_timer);
        d->snapback_timer = nullptr;
    }

    if (desktop_icons::is_renaming())
        desktop_icons::finish_rename(true);

    root->consumed_event = true;
    desktop_bar_touch(desktop);
    hypriso->damage_box(desktop->real_bounds);
    request_refresh_only();
}

static void paint_desktop_scrollbars(Container *desktop, int rid, float s) {
    TRACY_ZONE;
    auto *d = desktop_scroll_data(desktop);
    if (!d || (d->overflow_x <= 0.0f && d->overflow_y <= 0.0f))
        return;

    DesktopBarGeometry vg, hg;
    const bool has_v = desktop_vbar_geometry(desktop, vg);
    const bool has_h = desktop_hbar_geometry(desktop, hg);
    if (!has_v && !has_h)
        return;

    const bool active = d->vbar_hovered || d->hbar_hovered || d->vbar_dragging || d->hbar_dragging;
    const long idle = get_current_time_in_ms() - d->last_interaction;
    double alpha = 1.0;
    if (!active) {
        if (idle >= dbar_hold_ms + dbar_fade_ms)
            alpha = 0.0;
        else if (idle > dbar_hold_ms)
            alpha = 1.0 - static_cast<double>(idle - dbar_hold_ms) / dbar_fade_ms;
    }

    if (!active && alpha > 0.0 && !d->fade_timer) {
        const float delay = idle < dbar_hold_ms ? static_cast<float>((dbar_hold_ms - idle) + 1) : 16.0f;
        std::weak_ptr<bool> life = desktop->lifetime;
        d->fade_timer = later(delay, [desktop, life](Timer *) {
            if (!life.lock())
                return;
            if (auto *sd = desktop_scroll_data(desktop))
                sd->fade_timer = nullptr;
            damage_desktop_bars(desktop);
            request_refresh_only();
        });
    }
    if (alpha <= 0.0)
        return;

    const Bounds b = desktop->real_bounds;
    const Bounds mb = bounds_monitor(rid);
    auto to_render = [&](double lx, double ly, double lw, double lh) {
        Bounds box(lx - mb.x, ly - mb.y, lw, lh);
        box.scale(s);
        box.round();
        return box;
    };

    const RGBA base_col(0xA9 / 255.0f, 0xB4 / 255.0f, 0xC3 / 255.0f, 1.0f);

    if (has_v) {
        const bool v_active = d->vbar_hovered || d->vbar_dragging;
        const double w = v_active ? dbar_thick : dbar_thin;
        const double x = b.x + b.w - w - dbar_margin;
        if (v_active) {
            Bounds track = to_render(x, vg.track_start, w, vg.track_len);
            RGBA tc = base_col;
            tc.a *= static_cast<float>(0.16 * alpha);
            rect(track, tc, 0, static_cast<float>(track.w * 0.5), 2.0f);
        }
        Bounds thumb = to_render(x, vg.thumb_pos, w, vg.thumb_len);
        render_drop_shadow(rid, 1.0, {0, 0, 0, static_cast<float>(0.25 * alpha)}, static_cast<float>(thumb.w * 0.5), 2.0, thumb, std::round(3 * s));
        RGBA col = base_col;
        col.a *= static_cast<float>((d->vbar_dragging ? 0.85 : v_active ? 0.72 : 0.55) * alpha);
        rect(thumb, col, 0, static_cast<float>(thumb.w * 0.5), 2.0f);
    }

    if (has_h) {
        const bool h_active = d->hbar_hovered || d->hbar_dragging;
        const double h = h_active ? dbar_thick : dbar_thin;
        const double y = b.y + b.h - h - dbar_margin;
        if (h_active) {
            Bounds track = to_render(hg.track_start, y, hg.track_len, h);
            RGBA tc = base_col;
            tc.a *= static_cast<float>(0.16 * alpha);
            rect(track, tc, 0, static_cast<float>(track.h * 0.5), 2.0f);
        }
        Bounds thumb = to_render(hg.thumb_pos, y, hg.thumb_len, h);
        render_drop_shadow(rid, 1.0, {0, 0, 0, static_cast<float>(0.25 * alpha)}, static_cast<float>(thumb.h * 0.5), 2.0, thumb, std::round(3 * s));
        RGBA col = base_col;
        col.a *= static_cast<float>((d->hbar_dragging ? 0.85 : h_active ? 0.72 : 0.55) * alpha);
        rect(thumb, col, 0, static_cast<float>(thumb.h * 0.5), 2.0f);
    }
}

struct IconGridMetrics {
    float width = 0;
    float height = 0;
    float hpad = 0;
    float vpad = 0;
    float start_x = 0;
    float start_y = 0;
    int cols = 1;
    int rows = 1;
};

static IconGridMetrics icon_grid_metrics(Container *desktop, float s) {
    TRACY_ZONE;
    IconGridMetrics m;
    m.hpad = horiz_pad();
    m.vpad = vert_pad();
    auto ico_width = conf_icon_size();
    m.width = ico_width + (13 * 2);
    m.height = ico_width + two_line_height + 13;
    auto *sd = desktop_scroll_data(desktop);
    m.start_x = desktop->real_bounds.x + m.hpad + (sd ? sd->applied_scroll_x : 0.0f);
    m.start_y = desktop->real_bounds.y + m.vpad * .3f + (sd ? sd->applied_scroll_y : 0.0f);
    const float cell_w = m.width + m.hpad;
    const float cell_h = m.height + m.vpad;
    m.cols = std::max(1, static_cast<int>((desktop->real_bounds.w - m.hpad) / cell_w));
    m.rows = std::max(1, static_cast<int>((desktop->real_bounds.h - m.vpad * .3f) / cell_h));
    return m;
}

static Bounds bounds_for_grid_slot(const IconGridMetrics &m, int x_pos, int y_pos) {
    TRACY_ZONE;
    return Bounds(m.start_x + x_pos * (m.width + m.hpad),
                  m.start_y + y_pos * (m.height + m.vpad),
                  m.width,
                  m.height);
}

static void clear_desktop_selection(Container *desktop);

static std::pair<int, int> nearest_free_slot(const std::unordered_set<long long> &occupied, int prefer_x, int prefer_y) {
    TRACY_ZONE;
    prefer_x = std::max(0, prefer_x);
    prefer_y = std::max(0, prefer_y);
    if (!occupied.contains(grid_key(prefer_x, prefer_y)))
        return {prefer_x, prefer_y};

    for (int radius = 1; radius < 256; ++radius) {
        for (int dy = -radius; dy <= radius; ++dy) {
            for (int dx = -radius; dx <= radius; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != radius)
                    continue;
                const int x = prefer_x + dx;
                const int y = prefer_y + dy;
                if (x < 0 || y < 0)
                    continue;
                if (!occupied.contains(grid_key(x, y)))
                    return {x, y};
            }
        }
    }
    return {prefer_x, prefer_y};
}

// Updates grid slots only; visual position is animated via begin_icon_settle.
static void snap_icons_to_grid(Container *desktop, const std::vector<Container *> &icons) {
    TRACY_ZONE;
    if (icons.empty())
        return;

    auto monitor = *datum<int>(desktop, "monitor");
    auto m = icon_grid_metrics(desktop, scale(monitor));
    std::unordered_set<Container *> dragged(icons.begin(), icons.end());

    std::unordered_set<long long> occupied;
    occupied.reserve(desktop->children.size());
    for (auto *child : desktop->children) {
        if (dragged.contains(child))
            continue;
        auto *oico = (IcoContainerData *)child->user_data;
        if (oico->is_pinned_image || oico->x_pos < 0 || oico->y_pos < 0)
            continue;
        occupied.insert(grid_key(oico->x_pos, oico->y_pos));
    }

    if (icons.size() == 1) {
        auto *icon = icons[0];
        auto *ico = (IcoContainerData *)icon->user_data;
        int gx = static_cast<int>(std::lround((icon->real_bounds.x - m.start_x) / (m.width + m.hpad)));
        int gy = static_cast<int>(std::lround((icon->real_bounds.y - m.start_y) / (m.height + m.vpad)));
        gx = std::max(0, gx);
        gy = std::max(0, gy);

        const int old_x = ico->x_pos;
        const int old_y = ico->y_pos;

        for (auto *other : desktop->children) {
            if (other == icon)
                continue;
            auto *oico = (IcoContainerData *)other->user_data;
            if (oico->is_pinned_image)
                continue;
            if (oico->x_pos == gx && oico->y_pos == gy) {
                damage_icon(other);
                oico->x_pos = old_x;
                oico->y_pos = old_y;
                begin_icon_settle(other);
                break;
            }
        }

        ico->x_pos = gx;
        ico->y_pos = gy;
        return;
    }

    for (auto *icon : icons) {
        auto *ico = (IcoContainerData *)icon->user_data;
        int gx = static_cast<int>(std::lround((icon->real_bounds.x - m.start_x) / (m.width + m.hpad)));
        int gy = static_cast<int>(std::lround((icon->real_bounds.y - m.start_y) / (m.height + m.vpad)));
        auto [nx, ny] = nearest_free_slot(occupied, gx, gy);
        ico->x_pos = nx;
        ico->y_pos = ny;
        occupied.insert(grid_key(nx, ny));
    }
}

static std::vector<Container *> icons_for_action(Container *desktop, Container *primary) {
    TRACY_ZONE;
    auto *pico = (IcoContainerData *)primary->user_data;
    std::vector<Container *> result;
    if (!pico->is_selected) {
        clear_desktop_selection(desktop);
        pico->is_selected = true;
        damage_icon(primary);
        result.push_back(primary);
        return result;
    }
    for (auto *child : desktop->children) {
        auto *ico = (IcoContainerData *)child->user_data;
        if (ico->is_selected)
            result.push_back(child);
    }
    if (result.empty())
        result.push_back(primary);
    return result;
}

static void clear_desktop_selection(Container* desktop) {
    TRACY_ZONE;
    for (auto* child : desktop->children) {
        auto* ico = (IcoContainerData*)(child->user_data);
        if (!ico->is_selected)
            continue;

        ico->is_selected = false;
        auto damage = child->real_bounds;
        damage.grow(2);
        hypriso->damage_box(damage);
    }
}

static void delete_selected_desktop_icons(Container *desktop) {
    TRACY_ZONE;
    std::vector<Container *> selected;
    selected.reserve(desktop->children.size());
    for (auto *child : desktop->children) {
        auto *ico = (IcoContainerData *)child->user_data;
        if (ico->is_selected)
            selected.push_back(child);
    }
    if (selected.empty())
        return;

    for (auto *icon : selected) {
        DesktopItem *item = *datum<DesktopItem *>(icon, "DesktopItem");
        if (!item)
            continue;

        GFile *file = g_file_new_for_path(item->full_filepath.c_str());
        gboolean trashed = g_file_trash(file, nullptr, nullptr);
        g_object_unref(file);

        if (trashed)
            continue;

        std::error_code ec;
        if (std::filesystem::is_symlink(item->full_filepath, ec))
            std::filesystem::remove(item->full_filepath, ec);
        else
            std::filesystem::remove_all(item->full_filepath, ec);
    }

    for (auto *icon : selected) {
        auto it = std::ranges::find(desktop->children, icon);
        if (it == desktop->children.end())
            continue;
        desktop->children.erase(it);
        delete icon;
    }

    on_change_in_desktop_folder();
    save_icon_positions(desktop);
    damage_all();
}

static void open_desktop_path(const std::string& path) {
    auto *quoted = g_shell_quote(path.c_str());
    launch_command(std::string("xdg-open ") + quoted);
    g_free(quoted);
}

static std::string parent_directories_command(const std::vector<std::string> &paths) {
    TRACY_ZONE;
    std::unordered_set<std::string> opened;
    std::string command;
    for (const auto &raw : paths) {
        std::filesystem::path p(raw);
        std::error_code ec;
        const bool is_dir = std::filesystem::is_directory(p, ec) && !ec;
        const std::string dir = is_dir ? p.string() : p.parent_path().string();
        if (!dir.empty() && opened.insert(dir).second) {
            auto *quoted = g_shell_quote(dir.c_str());
            if (!command.empty())
                command += " ";
            command += std::string("xdg-open ") + quoted + " >/dev/null 2>&1 &";
            g_free(quoted);
        }
    }
    return command;
}

void desktop_icons::reveal_in_file_manager(const std::vector<std::string> &paths) {
    TRACY_ZONE;
    if (paths.empty())
        return;

    const std::string fallback = parent_directories_command(paths);

    std::vector<std::string> uris;
    uris.reserve(paths.size());
    for (const auto &raw : paths) {
        std::error_code ec;
        auto abs = std::filesystem::absolute(raw, ec);
        const std::string abs_str = ec ? raw : abs.string();
        if (gchar *uri = g_filename_to_uri(abs_str.c_str(), nullptr, nullptr)) {
            uris.emplace_back(uri);
            g_free(uri);
        }
    }
    if (uris.empty()) {
        if (!fallback.empty())
            launch_command(fallback);
        return;
    }

    GVariantBuilder builder;
    g_variant_builder_init(&builder, G_VARIANT_TYPE("as"));
    for (const auto &uri : uris)
        g_variant_builder_add(&builder, "s", uri.c_str());
    GVariant *uri_array = g_variant_builder_end(&builder);
    gchar *uri_arg = g_variant_print(uri_array, FALSE);
    g_variant_unref(uri_array);
    gchar *quoted_uri_arg = g_shell_quote(uri_arg);
    g_free(uri_arg);

    // Run outside the compositor process because Hyprland does not pump a GLib
    // GMainContext (so async g_dbus_connection_call callbacks never run) and
    // synchronous activation would block the compositor.
    std::string cmd = std::string("gdbus call --session --timeout 5 "
                                  "--dest org.freedesktop.FileManager1 "
                                  "--object-path /org/freedesktop/FileManager1 "
                                  "--method org.freedesktop.FileManager1.ShowItems ") +
                      quoted_uri_arg + " '' >/dev/null 2>&1";
    g_free(quoted_uri_arg);
    if (!fallback.empty())
        cmd += " || { " + fallback + " }";
    launch_command(cmd);
}

static void open_desktop_item(const DesktopItem& item) {
    TRACY_ZONE;
    if (item.extension == ".desktop" && !item.exec.empty())
        launch_command(item.exec);
    else
        open_desktop_path(item.full_filepath);
}

static bool is_editable_desktop_item(const DesktopItem& item) {
    TRACY_ZONE;
    if (item.is_folder)
        return false;
    auto *file = g_file_new_for_path(item.full_filepath.c_str());
    auto *info = g_file_query_info(file,
        G_FILE_ATTRIBUTE_STANDARD_CONTENT_TYPE "," G_FILE_ATTRIBUTE_ACCESS_CAN_WRITE,
        G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
    bool editable = false;
    if (info) {
        const auto *type = g_file_info_get_content_type(info);
        editable = type && g_content_type_is_a(type, "text/plain") &&
                   g_file_info_get_attribute_boolean(info, G_FILE_ATTRIBUTE_ACCESS_CAN_WRITE);
        g_object_unref(info);
    }
    g_object_unref(file);
    return editable;
}

struct DesktopRenameSession {
    std::string original_filepath;
    std::string original_extension;
    std::string initial_text;
    bool is_folder = false;
    bool is_desktop_file = false;
    int grid_x = -1;
    int grid_y = -1;
    Bounds box_bounds;

    RawApp *app = nullptr;
    MylarWindow *window = nullptr;
    Container *editor = nullptr;
    bool had_keyboard_focus = false;

    std::atomic<bool> finishing = false;
    std::atomic<bool> exited = false;
    std::thread thread;
};

static std::mutex desktop_rename_mutex;
static std::shared_ptr<DesktopRenameSession> active_desktop_rename;
static std::vector<std::shared_ptr<DesktopRenameSession>> finished_desktop_renames;
static std::string pending_select_filepath;

static void reap_desktop_renames_locked() {
    TRACY_ZONE;
    for (int i = (int) finished_desktop_renames.size() - 1; i >= 0; --i) {
        if (finished_desktop_renames[i]->exited.load()) {
            if (finished_desktop_renames[i]->thread.joinable())
                finished_desktop_renames[i]->thread.join();
            finished_desktop_renames.erase(finished_desktop_renames.begin() + i);
        }
    }
}

static void update_desktop_entry_name(const std::filesystem::path &path, const std::string &new_name) {
    TRACY_ZONE;
    std::ifstream in(path);
    if (!in)
        return;

    std::vector<std::string> lines;
    std::string line;
    bool in_desktop_entry = false;
    bool replaced = false;
    int desktop_entry_line = -1;

    while (std::getline(in, line)) {
        std::string clean = line;
        if (!clean.empty() && clean.back() == '\r')
            clean.pop_back();
        if (clean.starts_with('[') && clean.ends_with(']')) {
            in_desktop_entry = (clean == "[Desktop Entry]");
            if (in_desktop_entry)
                desktop_entry_line = static_cast<int>(lines.size());
        } else if (in_desktop_entry && !replaced) {
            const auto eq = clean.find('=');
            if (eq != std::string::npos && trim_copy(clean.substr(0, eq)) == "Name") {
                line = "Name=" + new_name;
                replaced = true;
            }
        }
        lines.push_back(std::move(line));
    }
    in.close();

    if (!replaced && desktop_entry_line >= 0)
        lines.insert(lines.begin() + desktop_entry_line + 1, "Name=" + new_name);
    else if (!replaced)
        return;

    std::ofstream out(path, std::ios::trunc);
    if (!out)
        return;
    for (const auto &l : lines)
        out << l << '\n';
}

static void clear_icon_renaming_flag(const std::string &filepath) {
    TRACY_ZONE;
    for (auto *desktop : actual_root->children) {
        if (desktop->custom_type != (int) TYPE::DESKTOP_ICONS)
            continue;
        for (auto *icon : desktop->children) {
            auto *ico = (IcoContainerData *) icon->user_data;
            auto *item = *datum<DesktopItem *>(icon, "DesktopItem");
            if (ico && ico->is_renaming && (!item || item->full_filepath == filepath)) {
                ico->is_renaming = false;
                damage_icon(icon);
            }
        }
    }
}

static void apply_desktop_icon_rename(const std::shared_ptr<DesktopRenameSession> &session, const std::string &raw_input) {
    TRACY_ZONE;
    if (raw_input == session->initial_text)
        return;
    const std::string new_base = trim_copy(raw_input);
    if (new_base.empty())
        return;

    if (new_base == "." || new_base == ".." ||
        new_base.find('/') != std::string::npos ||
        new_base.find('\0') != std::string::npos) {
        notify("Invalid file name.");
        return;
    }

    const std::filesystem::path old_path(session->original_filepath);
    const std::string new_filename = new_base + session->original_extension;
    const std::filesystem::path new_path = old_path.parent_path() / new_filename;

    if (new_path == old_path && !session->is_desktop_file)
        return;

    std::error_code ec;
    if (new_path != old_path) {
        const auto existing_status = std::filesystem::symlink_status(new_path, ec);
        if (!ec && std::filesystem::exists(existing_status)) {
            notify(fz("A file named \"{}\" already exists.", new_filename));
            return;
        }
        ec.clear();
        std::filesystem::rename(old_path, new_path, ec);
        if (ec) {
            notify(fz("Unable to rename: {}", ec.message()));
            return;
        }
    }

    if (session->is_desktop_file) {
        std::error_code sym_ec;
        if (!std::filesystem::is_symlink(new_path, sym_ec) && !sym_ec &&
            std::filesystem::is_regular_file(new_path, sym_ec) && !sym_ec) {
            update_desktop_entry_name(new_path, new_base);
        }
    }

    if (session->grid_x >= 0 && session->grid_y >= 0) {
        const auto section = current_desktop_section_key();
        if (!section.empty()) {
            auto sections = read_icon_position_sections();
            auto &saved = sections[section];
            saved.erase(old_path.filename().string());
            saved[new_path.filename().string()] = {session->grid_x, session->grid_y};
            write_icon_position_sections(sections);
        }
    }

    pending_select_filepath = new_path.string();
    on_change_in_desktop_folder();
    heart::layout_containers();
    damage_all();
    request_refresh();
}

static void finish_rename_from_client(const std::shared_ptr<DesktopRenameSession> &session, bool commit, std::string new_text) {
    TRACY_ZONE;
    if (session->finishing.exchange(true))
        return;

    if (session->window && session->window->raw_window)
        windowing::close_window(session->window->raw_window);
    if (session->app)
        windowing::close_app(session->app);

    main_thread([session, commit, new_text = std::move(new_text)]() {
        {
            std::lock_guard<std::mutex> lock(desktop_rename_mutex);
            if (active_desktop_rename == session) {
                finished_desktop_renames.push_back(std::move(active_desktop_rename));
                active_desktop_rename.reset();
            }
            reap_desktop_renames_locked();
        }
        clear_icon_renaming_flag(session->original_filepath);
        if (commit)
            apply_desktop_icon_rename(session, new_text);
        damage_all();
        request_refresh();
    });
}

static void run_desktop_rename_session(std::shared_ptr<DesktopRenameSession> session,
                                       int width, int height,
                                       int margin_left, int margin_top,
                                       float scale_hint,
                                       std::string monitor_name,
                                       int font_size,
                                       RGBA border_color) {
    TRACY_ZONE;
    auto *app = windowing::open_app();
    if (!app) {
        session->exited = true;
        finish_rename_from_client(session, false, {});
        return;
    }

    RawWindowSettings settings;
    settings.pos.w = width;
    settings.pos.h = height;
    settings.name = "DesktopRename";
    settings.monitor_name = std::move(monitor_name);
    settings.scale_hint = scale_hint;
    settings.layer_margins.left = margin_left;
    settings.layer_margins.top = margin_top;
    settings.keyboard_focus_on_click = true;

    auto *mylar = open_mylar_window(app, WindowType::OVERLAY, settings);
    if (!mylar || !mylar->raw_window) {
        windowing::close_app(app);
        windowing::main_loop(app);
        delete app;
        session->exited = true;
        finish_rename_from_client(session, false, {});
        return;
    }

    {
        std::lock_guard<std::mutex> lock(desktop_rename_mutex);
        session->app = app;
        session->window = mylar;
    }

    {
        std::lock_guard<std::mutex> lock(app->mutex);
        Container *root = mylar->root;
        root->type = ::hbox;

        Container *editor = root->child(FILL_SPACE, FILL_SPACE);
        session->editor = editor;

        STextEditorOptions options;
        options.multiline = false;
        options.editable = true;
        options.blink_caret = true;
        options.clear_button = false;
        options.font_size = font_size;
        options.window = [mylar](Container *) { return mylar->raw_window; };
        options.viewport = [mylar](Container *, Container *c) {
            const double dpi = mylar->raw_window->dpi;
            auto b = c->real_bounds;
            b.x += 6 * dpi;
            b.w = std::max(0.0, b.w - 12 * dpi);
            return b;
        };
        setup_text_editor(editor, session->initial_text, std::move(options));

        bool scrolled_initial = false;
        editor->when_paint = [mylar, border_color, scrolled_initial](Container *root, Container *c) mutable {
            auto *rw = mylar->raw_window;
            auto *cr = rw->drawing_context;
            const double dpi = rw->dpi;
            const auto b = c->real_bounds;
            if (b.w <= 0 || b.h <= 0)
                return;
            if (!scrolled_initial) {
                scrolled_initial = true;
                scroll_text_editor_to_cursor(root, c);
            }
            const double inset = std::max(1.0, std::round(dpi));
            const double radius = 4.0 * dpi;
            set_argb(cr, RGBA(0.11, 0.12, 0.14, 0.94));
            drawRoundedRect(cr, b.x + inset * 0.5, b.y + inset * 0.5,
                            std::max(0.0, b.w - inset), std::max(0.0, b.h - inset),
                            radius, 1);
            cr->fill_preserve();
            set_argb(cr, border_color);
            cr->set_line_width(inset);
            cr->stroke();
            paint_text_editor(root, c, RGBA(1, 1, 1, 1), RGBA(0.25, 0.55, 0.90, 0.65));
        };

        auto edit_key = std::move(editor->when_key_event);
        editor->when_key_event = [edit_key, session, mylar](Container *root, Container *c,
                                                            int key, bool pressed,
                                                            xkb_keysym_t sym, int mods,
                                                            bool is_text, std::string text) {
            if (pressed && (sym == XKB_KEY_Return || sym == XKB_KEY_KP_Enter)) {
                auto value = static_cast<STextEditorData *>(c->user_data)->text;
                finish_rename_from_client(session, true, std::move(value));
                return;
            }
            if (pressed && sym == XKB_KEY_Escape) {
                finish_rename_from_client(session, false, {});
                return;
            }
            edit_key(root, c, key, pressed, sym, mods, is_text, text);
            windowing::redraw(mylar->raw_window);
        };

        auto prev_focus = mylar->raw_window->on_keyboard_focus;
        mylar->raw_window->on_keyboard_focus = [prev_focus, session](RawWindow *rw, bool gained) {
            if (prev_focus)
                prev_focus(rw, gained);
            if (gained) {
                session->had_keyboard_focus = true;
                windowing::redraw(rw);
            } else if (session->had_keyboard_focus && !session->finishing.load()) {
                std::string value;
                {
                    std::lock_guard<std::mutex> lock(rw->creator->mutex);
                    if (session->editor && session->editor->user_data)
                        value = static_cast<STextEditorData *>(session->editor->user_data)->text;
                }
                finish_rename_from_client(session, true, std::move(value));
            }
            return false;
        };

        root->on_closed = [session](Container *) {
            finish_rename_from_client(session, false, {});
        };

        set_active(root, {editor}, root, true, false);
        auto *editor_data = static_cast<STextEditorData *>(editor->user_data);
        editor_data->selection = 0;
        editor_data->cursor = editor_data->text.size();
        editor_data->selecting = !editor_data->text.empty();
    }

    windowing::request_keyboard_focus(mylar->raw_window);
    windowing::redraw(mylar->raw_window);
    windowing::main_loop(app);

    {
        std::lock_guard<std::mutex> lock(desktop_rename_mutex);
        session->app = nullptr;
        session->window = nullptr;
        session->editor = nullptr;
    }

    delete app;
    cleanup_cached_pango_fonts();
    drawing::cleanup_thread_resources();
    session->exited = true;
}

static void start_desktop_icon_rename(Container *desktop, Container *icon) {
    TRACY_ZONE;
    if (!desktop || !icon)
        return;
    auto *item = *datum<DesktopItem *>(icon, "DesktopItem");
    auto *ico = (IcoContainerData *) icon->user_data;
    if (!item || !ico)
        return;

    desktop_icons::finish_rename(false);

    clear_desktop_selection(desktop);
    ico->is_selected = true;
    ico->is_renaming = true;
    ico->last_time_pressed = 0;
    damage_icon(icon);

    const int monitor = *datum<int>(desktop, "monitor");
    const Bounds mon = bounds_monitor(monitor);
    const float s = scale(monitor);
    const std::string monitor_name = hypriso->monitor_name(monitor);

    const double box_w = std::max(icon->real_bounds.w + 24.0, 128.0);
    const double box_h = std::max<double>(two_line_height + 4.0, 28.0);
    double box_x = std::round(icon->real_bounds.x + (icon->real_bounds.w - box_w) * 0.5);
    double box_y = std::round(icon->real_bounds.y + 2.0 + conf_icon_size() + 3.0);
    if (mon.w > box_w + 8.0)
        box_x = std::clamp(box_x, mon.x + 4.0, mon.x + mon.w - box_w - 4.0);
    if (mon.h > box_h + 8.0)
        box_y = std::clamp(box_y, mon.y + 4.0, mon.y + mon.h - box_h - 4.0);

    const int margin_left = static_cast<int>(std::lround(box_x - mon.x));
    const int margin_top = static_cast<int>(std::lround(box_y - mon.y));
    const int font_size = std::max(8, static_cast<int>(std::lround(conf_font_size() * 0.75f)));
    const RGBA border_color = color_sel_border_color();

    const std::filesystem::path orig_path(item->full_filepath);
    std::string raw_ext;
    if (!item->is_folder) {
        const std::string stem = orig_path.stem().string();
        const std::string ext = orig_path.extension().string();
        if (!stem.empty() && !ext.empty())
            raw_ext = ext;
    }

    std::string initial_text = item->name;
    if (initial_text.empty()) {
        initial_text = item->is_folder
                           ? orig_path.filename().string()
                           : (raw_ext.empty() ? orig_path.filename().string() : orig_path.stem().string());
    }

    auto session = std::make_shared<DesktopRenameSession>();
    session->original_filepath = item->full_filepath;
    session->original_extension = raw_ext;
    session->initial_text = std::move(initial_text);
    session->is_folder = item->is_folder;
    session->is_desktop_file = !item->is_folder && lowercase(raw_ext) == ".desktop";
    session->grid_x = ico->x_pos;
    session->grid_y = ico->y_pos;
    session->box_bounds = Bounds(box_x, box_y, box_w, box_h);

    {
        std::lock_guard<std::mutex> lock(desktop_rename_mutex);
        reap_desktop_renames_locked();
        active_desktop_rename = session;
    }

    session->thread = std::thread(run_desktop_rename_session,
                                  session,
                                  static_cast<int>(std::lround(box_w)),
                                  static_cast<int>(std::lround(box_h)),
                                  margin_left,
                                  margin_top,
                                  s,
                                  monitor_name,
                                  font_size,
                                  border_color);
}

static void start_rename_for_path(const std::string &filepath) {
    TRACY_ZONE;
    for (auto *desktop : actual_root->children) {
        if (desktop->custom_type != (int) TYPE::DESKTOP_ICONS)
            continue;
        for (auto *icon : desktop->children) {
            auto *item = *datum<DesktopItem *>(icon, "DesktopItem");
            if (item && item->full_filepath == filepath) {
                start_desktop_icon_rename(desktop, icon);
                return;
            }
        }
    }
}

static void stop_desktop_rename_sessions() {
    TRACY_ZONE;
    desktop_icons::finish_rename(false);
    std::vector<std::shared_ptr<DesktopRenameSession>> sessions;
    {
        std::lock_guard<std::mutex> lock(desktop_rename_mutex);
        if (active_desktop_rename) {
            sessions.push_back(std::move(active_desktop_rename));
            active_desktop_rename.reset();
        }
        for (auto &s : finished_desktop_renames)
            sessions.push_back(std::move(s));
        finished_desktop_renames.clear();
    }
    for (auto &s : sessions) {
        if (s->app)
            windowing::close_app(s->app);
        if (s->thread.joinable())
            s->thread.join();
    }
}

bool desktop_icons::is_renaming() {
    std::lock_guard<std::mutex> lock(desktop_rename_mutex);
    return active_desktop_rename && !active_desktop_rename->finishing.load();
}

bool desktop_icons::rename_bounds_contains(float x, float y) {
    TRACY_ZONE;
    std::lock_guard<std::mutex> lock(desktop_rename_mutex);
    if (!active_desktop_rename || active_desktop_rename->finishing.load())
        return false;
    return bounds_contains(active_desktop_rename->box_bounds, x, y);
}

void desktop_icons::finish_rename(bool commit) {
    TRACY_ZONE;
    std::shared_ptr<DesktopRenameSession> session;
    RawApp *app = nullptr;
    {
        std::lock_guard<std::mutex> lock(desktop_rename_mutex);
        session = active_desktop_rename;
        if (!session || session->finishing.load())
            return;
        app = session->app;
    }
    if (app) {
        windowing::run_on_app(app, [session, commit]() {
            std::string value;
            if (commit && session->app && session->editor && session->editor->user_data) {
                std::lock_guard<std::mutex> lock(session->app->mutex);
                if (session->editor && session->editor->user_data)
                    value = static_cast<STextEditorData *>(session->editor->user_data)->text;
            }
            finish_rename_from_client(session, commit, std::move(value));
        });
    } else {
        finish_rename_from_client(session, false, {});
    }
}

static bool dragging_over_dock = false;

static void desktop_item_pin_info(const DesktopItem &target_item, std::string &wm_class, std::string &icon_name, std::string &command) {
    TRACY_ZONE;
    wm_class.clear();
    icon_name = target_item.icon;
    command = target_item.exec;

    if (target_item.extension == ".desktop") {
        auto entry = desktop_file::read_entry(target_item.full_filepath);
        if (auto it = entry.find("StartupWMClass"); it != entry.end())
            wm_class = trim_copy(it->second);
        if (icon_name.empty()) {
            if (auto it = entry.find("Icon"); it != entry.end())
                icon_name = it->second;
        }
        if (command.empty()) {
            auto *quoted = g_shell_quote(target_item.full_filepath.c_str());
            command = std::string("gio launch ") + quoted;
            g_free(quoted);
        }
    } else {
        if (icon_name.empty()) {
            if (!target_item.icons_for_mime.empty())
                icon_name = target_item.icons_for_mime.front();
            else
                icon_name = target_item.is_folder ? "folder" : "text-plain";
        }
        auto *quoted = g_shell_quote(target_item.full_filepath.c_str());
        std::error_code ec;
        const auto perms = std::filesystem::status(target_item.full_filepath, ec).permissions();
        const bool executable = !target_item.is_folder && !ec &&
            ((perms & (std::filesystem::perms::owner_exec |
                       std::filesystem::perms::group_exec |
                       std::filesystem::perms::others_exec)) != std::filesystem::perms::none);
        command = executable ? std::string(quoted) : (std::string("xdg-open ") + quoted);
        g_free(quoted);
    }
}

static bool pin_desktop_item_to_dock(const DesktopItem &target_item, bool open_editor_if_missing = true) {
    TRACY_ZONE;
    std::string wm_class;
    std::string icon_name;
    std::string command;
    desktop_item_pin_info(target_item, wm_class, icon_name, command);

    if (!wm_class.empty()) {
        dock::edit_pin("", wm_class, icon_name, command);
        return true;
    }
    if (open_editor_if_missing)
        edit_pin::open("", icon_name, command, true);
    return false;
}

static void pin_desktop_icon(Container *desktop, Container *icon, float center_x, float center_y) {
    TRACY_ZONE;
    if (!desktop || !icon)
        return;
    auto *item = *datum<DesktopItem *>(icon, "DesktopItem");
    auto *ico = (IcoContainerData *)icon->user_data;
    if (!item || !ico || !is_pinnable_image_file(item->full_filepath))
        return;

    damage_icon(icon);
    ensure_pinned_texture(ico, item->full_filepath);
    if (ico->pinned_texture.id == -1)
        return;
    ico->is_pinned_image = true;
    ico->pinned_state_checked = true;
    ico->is_selected = false;
    ico->is_settling = false;
    ico->is_dragging = false;
    ico->is_resizing_pinned = false;
    ico->x_pos = -1;
    ico->y_pos = -1;
    ico->pinned_z = next_pinned_z(desktop);
    init_default_pinned_geometry(desktop, ico, center_x, center_y);
    icon->real_bounds = Bounds(ico->pinned_x, ico->pinned_y, ico->pinned_w, ico->pinned_h);

    sync_pinned_z_order(desktop);
    save_pinned_images(desktop);
    save_icon_positions(desktop);
    damage_pinned_image(icon);
    damage_all();
    request_refresh();
}

static void pin_desktop_path(const std::string &filepath) {
    TRACY_ZONE;
    for (auto *desktop : actual_root->children) {
        if (desktop->custom_type != (int)TYPE::DESKTOP_ICONS)
            continue;
        for (auto *icon : desktop->children) {
            auto *item = *datum<DesktopItem *>(icon, "DesktopItem");
            if (item && item->full_filepath == filepath) {
                const float cx = static_cast<float>(icon->real_bounds.x + icon->real_bounds.w * 0.5);
                const float cy = static_cast<float>(icon->real_bounds.y + icon->real_bounds.h * 0.5);
                pin_desktop_icon(desktop, icon, cx, cy);
                return;
            }
        }
    }
}

static void unpin_desktop_icon(Container *desktop, Container *icon) {
    TRACY_ZONE;
    if (!desktop || !icon)
        return;
    auto *ico = (IcoContainerData *)icon->user_data;
    if (!ico || !ico->is_pinned_image)
        return;

    damage_pinned_image(icon);
    const float cx = static_cast<float>(icon->real_bounds.x + icon->real_bounds.w * 0.5);
    const float cy = static_cast<float>(icon->real_bounds.y + icon->real_bounds.h * 0.5);

    ico->is_pinned_image = false;
    ico->is_dragging = false;
    ico->is_resizing_pinned = false;
    ico->tack_hovered = false;
    ico->tack_pressing = false;
    ico->pinned_resize_edges = PIN_EDGE_NONE;
    ico->pinned_z = 0;
    ico->clear_pinned_texture();
    icon->z_index = 0;

    unsetCursorImage();

    const int monitor = *datum<int>(desktop, "monitor");
    const auto m = icon_grid_metrics(desktop, scale(monitor));
    std::unordered_set<long long> occupied;
    occupied.reserve(desktop->children.size());
    for (auto *child : desktop->children) {
        if (child == icon)
            continue;
        auto *oico = (IcoContainerData *)child->user_data;
        if (oico->is_pinned_image || oico->x_pos < 0 || oico->y_pos < 0)
            continue;
        occupied.insert(grid_key(oico->x_pos, oico->y_pos));
    }

    const int prefer_x = std::max(0, static_cast<int>(std::lround((cx - m.width * 0.5f - m.start_x) / (m.width + m.hpad))));
    const int prefer_y = std::max(0, static_cast<int>(std::lround((cy - m.height * 0.5f - m.start_y) / (m.height + m.vpad))));
    const auto [nx, ny] = nearest_free_slot(occupied, prefer_x, prefer_y);
    ico->x_pos = nx;
    ico->y_pos = ny;
    ico->is_settling = false;
    icon->real_bounds = Bounds(
        m.start_x + nx * (m.width + m.hpad),
        m.start_y + ny * (m.height + m.vpad),
        m.width,
        m.height);

    sync_pinned_z_order(desktop);
    save_pinned_images(desktop);
    save_icon_positions(desktop);
    heart::layout_containers();
    damage_all();
    request_refresh();
}

static void unpin_desktop_path(const std::string &filepath) {
    TRACY_ZONE;
    for (auto *desktop : actual_root->children) {
        if (desktop->custom_type != (int)TYPE::DESKTOP_ICONS)
            continue;
        for (auto *icon : desktop->children) {
            auto *item = *datum<DesktopItem *>(icon, "DesktopItem");
            if (item && item->full_filepath == filepath) {
                unpin_desktop_icon(desktop, icon);
                return;
            }
        }
    }
}

static void create_pinned_popup(Container *icon) {
    TRACY_ZONE;
    auto *item_ptr = *datum<DesktopItem *>(icon, "DesktopItem");
    if (!item_ptr)
        return;
    const DesktopItem item = *item_ptr;
    const auto m = mouse();

    std::vector<PopOption> options;
    {
        PopOption open;
        open.text = "Open";
        open.icon_left = "\uE8A7";
        open.is_text_icon = true;
        open.on_clicked = [item]() {
            open_desktop_item(item);
        };
        options.push_back(open);
    }
    {
        PopOption manager;
        manager.text = "Open file location";
        manager.icon_left = "\uED43";
        manager.is_text_icon = true;
        manager.on_clicked = [path = item.full_filepath]() {
            desktop_icons::reveal_in_file_manager({path});
        };
        options.push_back(manager);
    }
    {
        PopOption unpin;
        unpin.text = "Unpin from desktop";
        unpin.icon_left = "\uE77A";
        unpin.is_text_icon = true;
        unpin.on_clicked = [path = item.full_filepath]() {
            unpin_desktop_path(path);
        };
        options.push_back(unpin);
    }
    {
        PopOption sep;
        sep.seperator = true;
        options.push_back(sep);
    }
    {
        PopOption remove;
        remove.text = "Remove";
        remove.icon_left = "\uE74D";
        remove.is_text_icon = true;
        remove.on_clicked = [item]() {
            auto *file = g_file_new_for_path(item.full_filepath.c_str());
            GError *error = nullptr;
            if (!g_file_trash(file, nullptr, &error)) {
                notify(fz("Unable to remove {}: {}", item.name, error ? error->message : "Unknown error"));
                g_clear_error(&error);
            }
            g_object_unref(file);
            on_change_in_desktop_folder();
            heart::layout_containers();
            for (auto *desktop : actual_root->children) {
                if (desktop->custom_type == (int)TYPE::DESKTOP_ICONS)
                    save_pinned_images(desktop);
            }
            damage_all();
        };
        options.push_back(remove);
    }
    popup::open(options, m.x - 1, m.y + 1);
}

static void create_icon_popup(Container *icon, std::optional<std::pair<float, float>> popup_pos = std::nullopt) {
    TRACY_ZONE;
    // Folder watches can replace items while the popup is open; capture values.
    std::vector<DesktopItem> items;
    std::vector<std::string> editable_paths;
    for (auto *selected : icons_for_action(icon->parent, icon)) {
        auto *item = *datum<DesktopItem *>(selected, "DesktopItem");
        if (!item)
            continue;
        items.push_back(*item);
        if (is_editable_desktop_item(*item))
            editable_paths.push_back(item->full_filepath);
        ((IcoContainerData *)selected->user_data)->last_time_pressed = 0;
    }
    if (items.empty())
        return;

    std::vector<PopOption> options;
    PopOption open;
    open.text = items.size() == 1 ? "Open" : fz("Open {} Items", items.size());
    open.icon_left = "\uE8A7";
    open.is_text_icon = true;
    open.on_clicked = [items]() {
        std::vector<std::string> paths;
        for (const auto& item : items)
            paths.push_back(item.full_filepath);
        punch_icons_for_paths(paths);
        for (const auto& item : items)
            open_desktop_item(item);
    };
    options.push_back(open);

    if (!editable_paths.empty()) {
        PopOption edit;
        edit.text = items.size() == 1 ? "Edit" :
            (editable_paths.size() == 1 ? "Edit 1 Text File" : fz("Edit {} Text Files", editable_paths.size()));
        edit.icon_left = "\uE70F";
        edit.is_text_icon = true;
        edit.on_clicked = [editable_paths]() {
            auto *editor = g_app_info_get_default_for_type("text/plain", FALSE);
            if (!editor) {
                notify("No default text editor is configured.");
                return;
            }
            GList *files = nullptr;
            for (const auto& path : editable_paths)
                files = g_list_prepend(files, g_file_new_for_path(path.c_str()));
            files = g_list_reverse(files);
            GError *error = nullptr;
            if (!g_app_info_launch(editor, files, nullptr, &error)) {
                notify(fz("Unable to edit desktop files: {}", error ? error->message : "Unknown error"));
                g_clear_error(&error);
            }
            g_list_free_full(files, g_object_unref);
            g_object_unref(editor);
        };
        options.push_back(edit);
    }

    PopOption manager;
    manager.text = items.size() == 1 ? "Open file location" : "Open file locations";
    manager.icon_left = "\uED43";
    manager.is_text_icon = true;
    manager.on_clicked = [items]() {
        std::vector<std::string> paths;
        paths.reserve(items.size());
        for (const auto& item : items)
            paths.push_back(item.full_filepath);
        desktop_icons::reveal_in_file_manager(paths);
    };
    options.push_back(manager);

    if (items.size() == 1) {
        const DesktopItem target_item = items[0];
        if (is_pinnable_image_file(target_item.full_filepath)) {
            PopOption pin_desktop;
            pin_desktop.text = "Pin to desktop";
            pin_desktop.icon_left = "\uE718";
            pin_desktop.is_text_icon = true;
            const std::string target_path = target_item.full_filepath;
            pin_desktop.on_clicked = [target_path]() {
                pin_desktop_path(target_path);
            };
            options.push_back(pin_desktop);
        }

        PopOption pin;
        std::string wm_class, icon_name, command;
        desktop_item_pin_info(target_item, wm_class, icon_name, command);
        const bool pinned = dock::is_pinned(wm_class, command);
        pin.text = pinned ? "Unpin from dock" : "Pin to dock";
        pin.icon_left = pinned ? "\uE77A" : "\uE718";
        pin.is_text_icon = true;
        pin.on_clicked = [target_item, pinned, wm_class, command]() {
            if (pinned)
                dock::unpin(wm_class, command);
            else
                pin_desktop_item_to_dock(target_item, true);
        };
        options.push_back(pin);
    }

    PopOption separator;
    separator.seperator = true;
    options.push_back(separator);
    if (items.size() == 1) {
        PopOption rename;
        rename.text = "Rename";
        rename.icon_left = "\uE8AC";
        rename.is_text_icon = true;
        const std::string target_path = items[0].full_filepath;
        rename.on_clicked = [target_path]() {
            start_rename_for_path(target_path);
        };
        options.push_back(rename);
    }
    PopOption remove;
    remove.text = items.size() == 1 ? "Remove" : fz("Remove {} Items", items.size());
    remove.icon_left = "\uE74D";
    remove.is_text_icon = true;
    remove.on_clicked = [items]() {
        for (const auto& item : items) {
            auto *file = g_file_new_for_path(item.full_filepath.c_str());
            GError *error = nullptr;
            if (!g_file_trash(file, nullptr, &error)) {
                notify(fz("Unable to remove {}: {}", item.name, error ? error->message : "Unknown error"));
                g_clear_error(&error);
            }
            g_object_unref(file);
        }
        on_change_in_desktop_folder();
        damage_all();
    };
    options.push_back(remove);
    const auto m = mouse();
    const float px = popup_pos ? popup_pos->first : m.x;
    const float py = popup_pos ? popup_pos->second : m.y;
    popup::open(options, px - 1, py + 1);
}

static void open_icon_popup_for_path(const std::string& filepath, float drop_x, float drop_y) {
    TRACY_ZONE;
    Container* target_desktop = nullptr;
    for (auto* child : actual_root->children) {
        if (child->custom_type != (int)TYPE::DESKTOP_ICONS)
            continue;
        if (bounds_contains(child->real_bounds, drop_x, drop_y)) {
            target_desktop = child;
            break;
        }
        if (!target_desktop)
            target_desktop = child;
    }
    if (!target_desktop)
        return;
    Container* target_icon = nullptr;
    for (auto* child : target_desktop->children) {
        auto* item = *datum<DesktopItem*>(child, "DesktopItem");
        if (item && item->full_filepath == filepath) {
            target_icon = child;
            break;
        }
    }
    if (!target_icon)
        return;
    for (auto* child : target_desktop->children) {
        if (auto* ico = (IcoContainerData*)child->user_data)
            ico->is_selected = (child == target_icon);
    }
    create_icon_popup(target_icon, std::make_pair(drop_x, drop_y));
    damage_all();
    request_refresh();
}

static void update_desktop_selection(Container* desktop, const Bounds& selection) {
    TRACY_ZONE;
    for (auto* child : desktop->children) {
        auto* ico          = (IcoContainerData*)(child->user_data);
        if (ico->is_pinned_image)
            continue;
        const bool selected = overlaps(child->real_bounds, selection);
        if (ico->is_selected == selected)
            continue;

        ico->is_selected = selected;
        auto damage      = child->real_bounds;
        damage.grow(2);
        hypriso->damage_box(damage);
    }
}

static void paint_pinned_image(Container *c, int monitor, const Bounds &bounds, float overview_alpha) {
    TRACY_ZONE;
    auto root = get_rendering_root();
    if (!root)
        return;
    const auto s = scale(monitor);
    renderfix
    const auto monitor_bounds = bounds_monitor(monitor);
    const double factor = bounds.w / (monitor_bounds.w * s);
    auto transform = [&](Bounds b) {
        return Bounds(bounds.x + b.x * factor, bounds.y + b.y * factor, b.w * factor, b.h * factor);
    };
    DesktopItem *item = *datum<DesktopItem *>(c, "DesktopItem");
    auto *ico = (IcoContainerData *)c->user_data;
    if (!item || !ico)
        return;

    ensure_pinned_texture(ico, item->full_filepath);

    const bool old_clip = hypriso->clip;
    const Bounds old_clipbox = hypriso->clipbox;
    defer(hypriso->clip = old_clip; hypriso->clipbox = old_clipbox;);
    if (!ico->is_dragging && !ico->is_resizing_pinned && c->parent) {
        Bounds clip_local = c->parent->real_bounds;
        clip_local.x -= monitor_bounds.x;
        clip_local.y -= monitor_bounds.y;
        clip_local.scale(s);
        clip_local.round();
        Bounds clip_box = transform(clip_local);
        hypriso->clip = true;
        hypriso->clipbox = old_clip ? clip_box.intersection(old_clipbox) : clip_box;
        if (hypriso->clipbox.empty())
            return;
    }

    const Bounds photo = transform(c->real_bounds);
    const float rounding = static_cast<float>(std::round(1.5 * s * factor));
    const double border_px = std::round(PINNED_BORDER_PX * s * factor);

    // Subtle photograph drop shadow
    {
        Bounds shadow_box = photo;
        shadow_box.y += std::round(2.5 * s * factor);
        render_drop_shadow(monitor, 1.0, {0, 0, 0, 0.045f * overview_alpha},
                           rounding, 2.0f, shadow_box,
                           static_cast<float>(std::round(18.0 * s * factor)));
    }

    // Crisp white photograph border backing
    rect(photo, RGBA(0.985f, 0.985f, 0.985f, overview_alpha), 0, rounding, 2.0f);
    border(photo, RGBA(0.0f, 0.0f, 0.0f, 0.14f * overview_alpha),
           static_cast<float>(std::max(1.0, std::round(1.0 * s * factor))), 0, rounding, 2.0f);

    // Photograph image inside the 10px * dpi white border
    Bounds inner = photo;
    inner.shrink(border_px);
    if (!inner.empty() && ico->pinned_texture.id != -1) {
        draw_texture(ico->pinned_texture, inner, overview_alpha);
        border(inner, RGBA(0.0f, 0.0f, 0.0f, 0.07f * overview_alpha),
               static_cast<float>(std::max(1.0, std::round(1.0 * s * factor))), 0, 0.0f, 2.0f);
    }

    // Pushpin / tack at top-center
    ensure_pinned_tack_textures(s);
    const TextureInfo &tack = ico->tack_hovered ? pinned_tack_hover_tex : pinned_tack_tex;
    if (tack.id != -1) {
        const double tack_cx = c->real_bounds.x + c->real_bounds.w * 0.5;
        const double tack_cy = c->real_bounds.y + PINNED_TACK_Y_OFFSET * s;
        Bounds tack_box(tack_cx - tack.w * 0.5, tack_cy - tack.h * 0.5, tack.w, tack.h);
        draw_texture(tack, transform(tack_box), overview_alpha);
    }
}

static void paint_desktop_icon(Container *c, int monitor, const Bounds &bounds, float overview_alpha) {
    TRACY_ZONE;
    auto* ico = (IcoContainerData*)(c->user_data);
    if (ico && ico->is_pinned_image) {
        paint_pinned_image(c, monitor, bounds, overview_alpha);
        return;
    }
    auto root = get_rendering_root();
    if (!root)
        return;
    const auto s = scale(monitor);
    renderfix
    const auto monitor_bounds = bounds_monitor(monitor);
    const double factor = bounds.w / (monitor_bounds.w * s);
    auto transform = [&](Bounds b) {
        return Bounds(bounds.x + b.x * factor, bounds.y + b.y * factor, b.w * factor, b.h * factor);
    };
    DesktopItem *item = *datum<DesktopItem *>(c, "DesktopItem");

    if (ico->is_dragging && dragging_over_dock)
        return;

    const bool old_clip = hypriso->clip;
    const Bounds old_clipbox = hypriso->clipbox;
    defer(hypriso->clip = old_clip; hypriso->clipbox = old_clipbox;);
    if (!ico->is_dragging && c->parent) {
        Bounds clip_local = c->parent->real_bounds;
        clip_local.x -= monitor_bounds.x;
        clip_local.y -= monitor_bounds.y;
        clip_local.scale(s);
        clip_local.round();
        Bounds clip_box = transform(clip_local);
        hypriso->clip = true;
        hypriso->clipbox = old_clip ? clip_box.intersection(old_clipbox) : clip_box;
        if (hypriso->clipbox.empty())
            return;
    }

    // Icon and label shrink toward the icon cell's center while punching.
    float punch = 1.f;
    if (ico->is_punching)
        punch = punch_scale((get_current_time_in_ms() - ico->punch_start_ms) / ICON_PUNCH_MS);
    const double punch_cx = c->real_bounds.x + c->real_bounds.w * .5;
    // Without the label, punch toward the icon's own center so it doesn't drift down.
    const double punch_cy = include_label ? c->real_bounds.y + c->real_bounds.h * .5
                                          : c->real_bounds.y + 2 * s + conf_icon_size() * s * .5;
    auto paint_texture = [&](TextureInfo info, double x, double y, float alpha, bool punchable = true) {
        Bounds b(x, y, info.w, info.h);
        if (punch != 1.f && punchable)
            b = Bounds(punch_cx + (x - punch_cx) * punch, punch_cy + (y - punch_cy) * punch, info.w * punch, info.h * punch);
        draw_texture(info, transform(b), alpha);
    };
    if (ico->texture_scale != s) {
        ico->clear_textures();
        ico->texture_scale = s;
    }

    if (icons_loaded && !*datum<bool>(c, "fallbacks_attempted")) {
        *datum<bool>(c, "fallbacks_attempted") = true;
        for (const auto *key : {"folder", "text-plain"}) {
            const auto path = one_shot_icon(conf_icon_size() * s, {key});
            *datum<TextureInfo>(c, key) = gen_texture(path, conf_icon_size() * s);
        }
    }

    {
        TextureInfo info;

        if (icons_loaded && !*datum<bool>(c, "icon_attempted")) {
            *datum<bool>(c, "icon_attempted") = true;
            auto path = one_shot_icon(conf_icon_size() * s, item->icons_for_mime);
            auto generated = gen_texture(path, conf_icon_size() * s);
            *datum<TextureInfo>(c, "icon") = generated;
        }

        info = *datum<TextureInfo>(c, "icon");

        if (info.id == -1) {
            if (item->is_folder) {
                info = *datum<TextureInfo>(c, "folder");
            } else {
                info = *datum<TextureInfo>(c, "text-plain");
            }
        }

        if (info.id != -1) {
            if (ico->icon_shadow_source != info.id) {
                free_text_texture(ico->icon_shadow.id);
                ico->icon_shadow = generate_dropshadow_texture(info.id, 8 * s, .5);
                ico->icon_shadow_source = info.id;
            }
            const int x = c->real_bounds.x + c->real_bounds.w * .5 - info.w * .5;
            const int y = c->real_bounds.y + 2 * s;
            if (ico->icon_shadow.id != -1) {
                const int padding = (ico->icon_shadow.w - info.w) / 2;
                paint_texture(ico->icon_shadow, x - padding, y - padding + 2 * s, overview_alpha * 0.6f);
            }
            paint_texture(info, x, y, overview_alpha);
        }
    }

    auto border_bounds = c->real_bounds;
    auto border_thickness = std::round(1 * s);
    border_bounds.shrink(border_thickness);
    auto sel_color = color_sel_color();
    auto sel_border_color = color_sel_border_color();
    sel_color.a *= overview_alpha;
    sel_border_color.a *= overview_alpha;

    if (c->state.mouse_pressing) {
        rect(transform(c->real_bounds), sel_color);
        border(transform(border_bounds), sel_border_color, border_thickness * factor);
    } else if (c->state.mouse_hovering) {
        rect(transform(c->real_bounds), sel_color);
        border(transform(border_bounds), sel_border_color, border_thickness * factor);
    } else if (ico->is_selected || ico->is_renaming) {
        rect(transform(c->real_bounds), sel_color);
        border(transform(border_bounds), sel_border_color, border_thickness * factor);
    }

    if (ico->is_renaming)
        return;

    if (ico->name != item->name) {
        ico->name = item->name;
        auto *label = datum<TextureInfo>(c, "label");
        free_text_texture(label->id);
        *label = TextureInfo();
        free_text_texture(ico->label_shadow.id);
        ico->label_shadow = TextureInfo();
    }

    TextureInfo text_img = *datum<TextureInfo>(c, "label");
    if (text_img.id == -1) {
        text_img = gen_text_texture(set->font, item->name, conf_font_size() * s, RGBA(1, 1, 1, 1), c->real_bounds.w, std::ceil(two_line_height * s), 1);
        *datum<TextureInfo>(c, "label") = text_img;
        free_text_texture(ico->label_shadow.id);
        ico->label_shadow = generate_dropshadow_texture(text_img.id, 3 * s, 2.0);
    }
    const int text_x = c->real_bounds.x;
    const int text_y = c->real_bounds.y + c->real_bounds.h - text_img.h - 6 * s;
    if (ico->label_shadow.id != -1) {
        const int padding = (ico->label_shadow.w - text_img.w) / 2;
        paint_texture(ico->label_shadow, text_x - padding + s, text_y - padding, overview_alpha * 0.7f, include_label);
    }
    paint_texture(text_img, text_x, text_y, overview_alpha, include_label);
}

void desktop_icons::paint_overview(int monitor, const Bounds &bounds, float alpha) {
    TRACY_ZONE;
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    if (alpha == 0.0f)
        return;
    for (auto desktop : actual_root->children) {
        if (desktop->custom_type != (int) TYPE::DESKTOP_ICONS || *datum<int>(desktop, "monitor") != monitor)
            continue;
        std::vector<Container *> pinned;
        for (auto icon : desktop->children) {
            auto *ico = (IcoContainerData *)icon->user_data;
            if (ico && ico->is_pinned_image) {
                pinned.push_back(icon);
                continue;
            }
            paint_desktop_icon(icon, monitor, bounds, alpha);
        }
        std::stable_sort(pinned.begin(), pinned.end(), [](Container *a, Container *b) {
            return ((IcoContainerData *)a->user_data)->pinned_z < ((IcoContainerData *)b->user_data)->pinned_z;
        });
        for (auto icon : pinned)
            paint_desktop_icon(icon, monitor, bounds, alpha);
    }
}

void create_desktop_icon(Container *parent, DesktopItem *item) {
    TRACY_ZONE;
    auto c = parent->child(FILL_SPACE, FILL_SPACE);
    c->custom_type = (int) TYPE::DESKTOP_ICON;
    auto ico = new IcoContainerData;
    ico->name = item->name;
    ico->c = c;
    c->user_data = ico;
    c->on_closed = [](Container *c) {
        if (auto *ico = static_cast<IcoContainerData *>(c->user_data)) {
            ico->clear_textures(true);
            ico->clear_pinned_texture();
        }
    };
    *datum<DesktopItem *>(c, "DesktopItem") = item;
    for (const auto *key : {"label", "icon", "folder", "text-plain"})
        *datum<TextureInfo>(c, key) = TextureInfo();
    *datum<bool>(c, "icon_attempted") = false;
    *datum<bool>(c, "fallbacks_attempted") = false;

    c->handles_pierced = [](Container *c, int x, int y) {
        if (!c->parent || !bounds_contains(c->parent->real_bounds, x, y))
            return false;
        if (desktop_bar_hit_any(c->parent, x, y))
            return false;
        auto *ico = (IcoContainerData *)c->user_data;
        if (ico && ico->is_pinned_image)
            return bounds_contains(c->real_bounds, x, y) || bounds_contains(pinned_tack_bounds(c->real_bounds), x, y);
        return bounds_contains(c->real_bounds, x, y);
    };
    c->when_mouse_motion = [](Container* actual_root, Container* c) {
        desktop_handle_pointer_presence(actual_root, c->parent);
        auto *ico = (IcoContainerData *)c->user_data;
        if (ico && ico->is_pinned_image) {
            if (!ico->is_dragging && !ico->is_resizing_pinned) {
                const bool on_tack = bounds_contains(pinned_tack_bounds(c->real_bounds),
                                                     actual_root->mouse_current_x,
                                                     actual_root->mouse_current_y);
                if (on_tack != ico->tack_hovered) {
                    ico->tack_hovered = on_tack;
                    damage_pinned_image(c);
                }
                if (on_tack) {
                    setCursorImageUntilUnset("pointer");
                } else {
                    const int edges = pinned_resize_hit(c->real_bounds,
                                                        actual_root->mouse_current_x,
                                                        actual_root->mouse_current_y);
                    if (edges != PIN_EDGE_NONE)
                        setCursorImageUntilUnset(cursor_for_pinned_edges(edges));
                    else
                        unsetCursorImage();
                }
            }
            return;
        }
        damage_icon(c);
    };
    // Entry does not dispatch motion, so both hover transitions must damage the icon.
    c->when_mouse_enters_container = c->when_mouse_motion;
    c->when_mouse_leaves_container = [](Container* actual_root, Container* c) {
        desktop_handle_pointer_leave_check(actual_root, c->parent);
        auto *ico = (IcoContainerData *)c->user_data;
        if (ico && ico->is_pinned_image) {
            if (ico->tack_hovered) {
                ico->tack_hovered = false;
                damage_pinned_image(c);
            }
            if (!ico->is_dragging && !ico->is_resizing_pinned)
                unsetCursorImage();
            return;
        }
        damage_icon(c);
    };
    c->when_fine_scrolled = [](Container* actual_root, Container* c, double scroll_x, double scroll_y, bool came_from_touchpad) {
        desktop_handle_scroll(actual_root, c->parent, scroll_x, scroll_y, came_from_touchpad);
    };
    c->when_drag_end_is_click = false;
    c->when_drag_start = [](Container* actual_root, Container* c) {
        if (c->state.mouse_button_pressed != BTN_LEFT || hypriso->has_top_or_overlay_layer_at_cursor())
            return;
        auto *self_ico = (IcoContainerData *)c->user_data;
        if (self_ico && self_ico->is_pinned_image) {
            if (self_ico->tack_pressing)
                return;
            bring_pinned_to_front(c->parent, c);
            if (self_ico->pinned_resize_edges != PIN_EDGE_NONE) {
                self_ico->is_resizing_pinned = true;
                self_ico->resize_initial_bounds = c->real_bounds;
                setCursorImageUntilUnset(cursor_for_pinned_edges(self_ico->pinned_resize_edges));
            } else {
                self_ico->is_dragging = true;
                self_ico->drag_offset_x = static_cast<float>(c->real_bounds.x - actual_root->mouse_initial_x);
                self_ico->drag_offset_y = static_cast<float>(c->real_bounds.y - actual_root->mouse_initial_y);
                setCursorImageUntilUnset("grabbing");
            }
            damage_pinned_image(c);
            return;
        }
        auto icons = icons_for_action(c->parent, c);
        for (auto *icon : icons) {
            auto *ico = (IcoContainerData *)icon->user_data;
            ico->is_settling = false;
            ico->is_dragging = true;
            ico->drag_offset_x = icon->real_bounds.x - actual_root->mouse_initial_x;
            ico->drag_offset_y = icon->real_bounds.y - actual_root->mouse_initial_y;
            icon->z_index = 1;
            damage_icon(icon);
        }
    };
    c->when_drag = [](Container* actual_root, Container* c) {
        auto *self_ico = (IcoContainerData *)c->user_data;
        if (self_ico && self_ico->is_pinned_image) {
            if (self_ico->is_resizing_pinned) {
                actual_root->consumed_event = true;
                damage_pinned_image(c);

                const Bounds &init = self_ico->resize_initial_bounds;
                const int edges = self_ico->pinned_resize_edges;
                const float aspect = std::max(0.05f, self_ico->pinned_aspect);
                const float init_iw = std::max(PINNED_MIN_INNER, static_cast<float>(init.w) - 2.0f * PINNED_BORDER_PX);
                const float init_ih = std::max(PINNED_MIN_INNER, static_cast<float>(init.h) - 2.0f * PINNED_BORDER_PX);
                const float dx = static_cast<float>(actual_root->mouse_current_x - actual_root->mouse_initial_x);
                const float dy = static_cast<float>(actual_root->mouse_current_y - actual_root->mouse_initial_y);
                const bool has_h = (edges & (PIN_EDGE_LEFT | PIN_EDGE_RIGHT)) != 0;
                const bool has_v = (edges & (PIN_EDGE_TOP | PIN_EDGE_BOTTOM)) != 0;

                float target_iw = init_iw;
                float target_ih = init_ih;
                if (has_h && !has_v) {
                    target_iw = init_iw + ((edges & PIN_EDGE_RIGHT) ? dx : -dx);
                    target_ih = target_iw / aspect;
                } else if (!has_h && has_v) {
                    target_ih = init_ih + ((edges & PIN_EDGE_BOTTOM) ? dy : -dy);
                    target_iw = target_ih * aspect;
                } else if (has_h && has_v) {
                    const float diag = std::hypot(init_iw, init_ih);
                    const float ux = init_iw / diag;
                    const float uy = init_ih / diag;
                    const float sdx = (edges & PIN_EDGE_RIGHT) ? dx : -dx;
                    const float sdy = (edges & PIN_EDGE_BOTTOM) ? dy : -dy;
                    const float sc = (diag + sdx * ux + sdy * uy) / diag;
                    target_iw = init_iw * sc;
                    target_ih = init_ih * sc;
                }

                const auto db = c->parent->real_bounds;
                const float max_iw = std::max(PINNED_MIN_INNER, static_cast<float>(db.w) * 0.92f - 2.0f * PINNED_BORDER_PX);
                const float max_ih = std::max(PINNED_MIN_INNER, static_cast<float>(db.h) * 0.92f - 2.0f * PINNED_BORDER_PX);
                if (target_iw < PINNED_MIN_INNER) {
                    target_iw = PINNED_MIN_INNER;
                    target_ih = target_iw / aspect;
                }
                if (target_ih < PINNED_MIN_INNER) {
                    target_ih = PINNED_MIN_INNER;
                    target_iw = target_ih * aspect;
                }
                if (target_iw > max_iw) {
                    target_iw = max_iw;
                    target_ih = target_iw / aspect;
                }
                if (target_ih > max_ih) {
                    target_ih = max_ih;
                    target_iw = target_ih * aspect;
                }

                const float new_w = std::round(target_iw + 2.0f * PINNED_BORDER_PX);
                const float new_h = std::round(target_ih + 2.0f * PINNED_BORDER_PX);
                float new_x = static_cast<float>(init.x);
                float new_y = static_cast<float>(init.y);
                if (edges & PIN_EDGE_LEFT)
                    new_x = static_cast<float>(init.right()) - new_w;
                else if (!(edges & PIN_EDGE_RIGHT))
                    new_x = static_cast<float>(init.x + (init.w - new_w) * 0.5);

                if (edges & PIN_EDGE_TOP)
                    new_y = static_cast<float>(init.bottom()) - new_h;
                else if (!(edges & PIN_EDGE_BOTTOM))
                    new_y = static_cast<float>(init.y + (init.h - new_h) * 0.5);

                self_ico->pinned_x = std::round(new_x);
                self_ico->pinned_y = std::round(new_y);
                self_ico->pinned_w = new_w;
                self_ico->pinned_h = new_h;
                c->real_bounds = Bounds(self_ico->pinned_x, self_ico->pinned_y, self_ico->pinned_w, self_ico->pinned_h);
                damage_pinned_image(c);
                return;
            }
            if (self_ico->is_dragging) {
                actual_root->consumed_event = true;
                damage_pinned_image(c);
                self_ico->pinned_x = std::round(static_cast<float>(actual_root->mouse_current_x + self_ico->drag_offset_x));
                self_ico->pinned_y = std::round(static_cast<float>(actual_root->mouse_current_y + self_ico->drag_offset_y));
                clamp_pinned_bounds(c->parent, self_ico);
                c->real_bounds = Bounds(self_ico->pinned_x, self_ico->pinned_y, self_ico->pinned_w, self_ico->pinned_h);
                damage_pinned_image(c);
                return;
            }
            return;
        }
        if (!self_ico->is_dragging)
            return;
        actual_root->consumed_event = true;
        const bool over_dock = dock::contains_point(actual_root->mouse_current_x, actual_root->mouse_current_y);
        const bool state_changed = (over_dock != dragging_over_dock);
        dragging_over_dock = over_dock;

        if (over_dock) {
            auto *item = *datum<DesktopItem *>(c, "DesktopItem");
            if (item) {
                std::string wm_class, icon_name, command;
                desktop_item_pin_info(*item, wm_class, icon_name, command);
                dock::set_desktop_drag_preview(actual_root->mouse_current_x, actual_root->mouse_current_y,
                                               icon_name, wm_class, command);
            }
        } else if (state_changed) {
            dock::clear_desktop_drag_preview();
        }

        auto monitor = *datum<int>(c->parent, "monitor");
        auto m = icon_grid_metrics(c->parent, scale(monitor));
        for (auto *icon : c->parent->children) {
            auto *ico = (IcoContainerData *)icon->user_data;
            if (!ico->is_dragging || ico->is_pinned_image)
                continue;
            damage_icon(icon);
            if (over_dock) {
                if (state_changed) {
                    Bounds orig = bounds_for_grid_slot(m, ico->x_pos, ico->y_pos);
                    orig.grow(20);
                    hypriso->damage_box(orig);
                }
            } else {
                Bounds next(actual_root->mouse_current_x + ico->drag_offset_x,
                            actual_root->mouse_current_y + ico->drag_offset_y,
                            icon->real_bounds.w,
                            icon->real_bounds.h);
                next.grow(20);
                hypriso->damage_box(next);
            }
        }
    };
    c->when_drag_end = [](Container* actual_root, Container* c) {
        auto *self_ico = (IcoContainerData *)c->user_data;
        if (self_ico && self_ico->is_pinned_image) {
            if (self_ico->tack_pressing) {
                self_ico->tack_pressing = false;
                if (bounds_contains(pinned_tack_bounds(c->real_bounds),
                                    actual_root->mouse_current_x,
                                    actual_root->mouse_current_y)) {
                    unpin_desktop_icon(c->parent, c);
                }
                return;
            }
            if (self_ico->is_resizing_pinned || self_ico->is_dragging) {
                actual_root->consumed_event = true;
                self_ico->is_resizing_pinned = false;
                self_ico->is_dragging = false;
                self_ico->pinned_resize_edges = PIN_EDGE_NONE;
                clamp_pinned_bounds(c->parent, self_ico);
                c->real_bounds = Bounds(self_ico->pinned_x, self_ico->pinned_y, self_ico->pinned_w, self_ico->pinned_h);
                save_pinned_images(c->parent);
                damage_pinned_image(c);

                const bool on_tack = bounds_contains(pinned_tack_bounds(c->real_bounds),
                                                     actual_root->mouse_current_x,
                                                     actual_root->mouse_current_y);
                if (on_tack) {
                    setCursorImageUntilUnset("pointer");
                } else {
                    const int edges = pinned_resize_hit(c->real_bounds,
                                                        actual_root->mouse_current_x,
                                                        actual_root->mouse_current_y);
                    if (edges != PIN_EDGE_NONE)
                        setCursorImageUntilUnset(cursor_for_pinned_edges(edges));
                    else
                        unsetCursorImage();
                }
            }
            return;
        }
        bool any_dragging = false;
        for (auto *icon : c->parent->children) {
            auto *ico = (IcoContainerData *)icon->user_data;
            if (!ico->is_pinned_image && ico->is_dragging) {
                any_dragging = true;
                break;
            }
        }
        if (!any_dragging)
            return;
        const bool over_dock = dock::contains_point(actual_root->mouse_current_x, actual_root->mouse_current_y);
        dragging_over_dock = false;

        auto monitor = *datum<int>(c->parent, "monitor");
        auto m = icon_grid_metrics(c->parent, scale(monitor));
        std::vector<Container *> dragged;
        for (auto *icon : c->parent->children) {
            auto *ico = (IcoContainerData *)icon->user_data;
            if (ico->is_pinned_image || !ico->is_dragging)
                continue;
            damage_icon(icon);
            ico->is_dragging = false;
            icon->z_index = 0;
            if (over_dock) {
                icon->real_bounds = bounds_for_grid_slot(m, ico->x_pos, ico->y_pos);
                damage_icon(icon);
            } else {
                icon->real_bounds = Bounds(actual_root->mouse_current_x + ico->drag_offset_x,
                                           actual_root->mouse_current_y + ico->drag_offset_y,
                                           icon->real_bounds.w,
                                           icon->real_bounds.h);
            }
            dragged.push_back(icon);
        }
        if (over_dock) {
            actual_root->consumed_event = true;
            bool committed_preview = false;
            int preview_index = -1;
            bool opened_editor = false;
            for (auto *icon : dragged) {
                auto *item = *datum<DesktopItem *>(icon, "DesktopItem");
                if (!item)
                    continue;
                std::string wm_class, icon_name, command;
                desktop_item_pin_info(*item, wm_class, icon_name, command);
                if (!wm_class.empty()) {
                    if (!committed_preview && dock::commit_desktop_drag_preview(wm_class, icon_name, command)) {
                        committed_preview = true;
                    } else {
                        dock::edit_pin("", wm_class, icon_name, command);
                    }
                } else {
                    if (!committed_preview && preview_index == -1)
                        preview_index = dock::clear_desktop_drag_preview();
                    if (!opened_editor) {
                        edit_pin::open("", icon_name, command, true, preview_index);
                        opened_editor = true;
                    }
                }
            }
            if (!committed_preview && preview_index == -1)
                dock::clear_desktop_drag_preview();
            return;
        }
        dock::clear_desktop_drag_preview();
        snap_icons_to_grid(c->parent, dragged);
        for (auto *icon : dragged) {
            begin_icon_settle(icon);
        }
        save_icon_positions(c->parent);
    };
    c->when_mouse_down = [](Container* actual_root, Container* c) {
        if (hypriso->has_top_or_overlay_layer_at_cursor())
            return;
        actual_root->consumed_event = true;
        auto *ico = (IcoContainerData *)c->user_data;
        if (ico && ico->is_pinned_image && c->state.mouse_button_pressed == BTN_LEFT) {
            bring_pinned_to_front(c->parent, c);
            save_pinned_images(c->parent);
            ico->tack_pressing = bounds_contains(pinned_tack_bounds(c->real_bounds),
                                                 actual_root->mouse_current_x,
                                                 actual_root->mouse_current_y);
            ico->pinned_resize_edges = ico->tack_pressing
                ? PIN_EDGE_NONE
                : pinned_resize_hit(c->real_bounds,
                                    actual_root->mouse_current_x,
                                    actual_root->mouse_current_y);
        }
    };
    c->when_mouse_up = [](Container* actual_root, Container* c) {
        auto *ico = (IcoContainerData *)c->user_data;
        if (ico && ico->is_pinned_image) {
            ico->pinned_resize_edges = PIN_EDGE_NONE;
        }
    };
    c->when_clicked = [](Container* actual_root, Container* c) {
        if (hypriso->has_top_or_overlay_layer_at_cursor())
            return;
        actual_root->consumed_event = true;
        auto *ico = (IcoContainerData *)c->user_data;
        if (ico && ico->is_pinned_image) {
            if (c->state.mouse_button_pressed == BTN_RIGHT) {
                create_pinned_popup(c);
                return;
            }
            if (c->state.mouse_button_pressed != BTN_LEFT)
                return;
            const bool on_tack = ico->tack_pressing ||
                bounds_contains(pinned_tack_bounds(c->real_bounds),
                                actual_root->mouse_current_x,
                                actual_root->mouse_current_y);
            ico->tack_pressing = false;
            if (on_tack) {
                unpin_desktop_icon(c->parent, c);
                return;
            }
            auto current = get_current_time_in_ms();
            if ((current - ico->last_time_pressed) < 700) {
                DesktopItem *item = *datum<DesktopItem *>(c, "DesktopItem");
                if (item)
                    open_desktop_item(*item);
            }
            ico->last_time_pressed = current;
            return;
        }
        if (c->state.mouse_button_pressed == BTN_RIGHT) {
            create_icon_popup(c);
            return;
        }
        if (c->state.mouse_button_pressed != BTN_LEFT)
            return;
        bool shift_down = *datum<bool>(c->parent, "shift_held");
        if (!shift_down)
            clear_desktop_selection(c->parent);
        auto current = get_current_time_in_ms();
        if ((current - ico->last_time_pressed) < 700) {
            DesktopItem *item = *datum<DesktopItem *>(c, "DesktopItem");
            begin_icon_punch(c);
            open_desktop_item(*item);
        } else {
            ico->is_selected = true;
        }
        ico->last_time_pressed = current;
    };
   
    c->when_paint = [](Container* actual_root, Container* c) {
        // Overview paints icons over its wallpaper cards with a per-frame fade.
        // Wallpaper captures must stay free of icons throughout the transition.
        if (overview::suppresses_desktop_icons())
            return;
        auto root = get_rendering_root();
        if (!root)
            return;
        auto [rid, s, stage, active_id] = roots_info(actual_root, root);
        if (stage != (int) STAGE::RENDER_POST_WALLPAPER || *datum<int>(c->parent, "monitor") != rid)
            return;
        const auto mb = bounds_monitor(rid);
        paint_desktop_icon(c, rid, Bounds(0, 0, mb.w * s, mb.h * s), 1.0f);
    };

}

static void arrange_desktop_icons() {
    TRACY_ZONE;
    const bool vertical = conf_vertical();
    for (auto *item : desktop_items)
        refresh_sort_metadata(*item);
    sort_desktop_items();

    for (auto *desktop : actual_root->children) {
        if (desktop->custom_type != (int)TYPE::DESKTOP_ICONS)
            continue;

        const auto metrics = icon_grid_metrics(desktop, scale(*datum<int>(desktop, "monitor")));
        std::unordered_set<long long> occupied;
        // Apply the chosen order without changing selection or relying on saved grid slots.
        for (auto *item : desktop_items) {
            for (auto *icon : desktop->children) {
                if (*datum<DesktopItem *>(icon, "DesktopItem") != item)
                    continue;
                auto *ico = (IcoContainerData *)icon->user_data;
                if (ico->is_pinned_image)
                    break;
                const auto [x, y] = next_available_slot(occupied, metrics.cols, metrics.rows, vertical);
                occupied.insert(grid_key(x, y));
                damage_icon(icon);
                ico->is_dragging = false;
                icon->z_index = 0;
                ico->x_pos = x;
                ico->y_pos = y;
                begin_icon_settle(icon);
                break;
            }
        }
        save_icon_positions(desktop);
    }
    damage_all();
    request_refresh();
}

static void create_root_popup(int monitor) {
    TRACY_ZONE;
    auto m = mouse();
    std::vector<PopOption> root;
    {
        PopOption view;
        view.text = "View";
        view.icon_left = "\uF0E2";
        view.is_text_icon = true;
        for (const bool vertical : {true, false}) {
            PopOption orientation;
            orientation.text = vertical ? "Vertical" : "Horizontal";
            orientation.checked = conf_vertical() == vertical;
            orientation.on_clicked = [vertical]() {
                set->desktop_vertical_override = vertical ? 1 : 0;
                settings::load_save_settings(true, set);
                arrange_desktop_icons();
            };
            view.submenu.push_back(orientation);
        }
        root.push_back(view);
    }
    {
        PopOption sort;
        sort.text = "Sort by";
        sort.icon_left = "\uE8CB";
        sort.is_text_icon = true;
        const std::pair<const char *, const char *> modes[] = {
            {"Name", "name"},
            {"Size", "size"},
            {"Item type", "type"},
            {"Date modified", "date_modified"},
        };
        for (const auto& [label, mode] : modes) {
            PopOption option;
            option.text = label;
            option.checked = conf_sort_by() == mode;
            option.on_clicked = [mode = std::string(mode)]() {
                set->desktop_sort_by = mode;
                settings::load_save_settings(true, set);
                arrange_desktop_icons();
            };
            sort.submenu.push_back(option);
        }
        PopOption separator;
        separator.seperator = true;
        sort.submenu.push_back(separator);
        for (const bool ascending : {true, false}) {
            PopOption direction;
            direction.text = ascending ? "Ascending" : "Descending";
            direction.checked = set->desktop_sort_ascending == ascending;
            direction.on_clicked = [ascending]() {
                set->desktop_sort_ascending = ascending;
                settings::load_save_settings(true, set);
                arrange_desktop_icons();
            };
            sort.submenu.push_back(direction);
        }
        root.push_back(sort);
    }
    {
        PopOption pop;
        pop.text = "Configure Display Settings...";   
        pop.icon_left = "\uE7F4";
        pop.is_text_icon = true;
        pop.on_clicked = []() {
            settings::start("Display");
        };
        root.push_back(pop);
    }
    {
        PopOption pop;
        pop.text = "Refresh Compositor...";   
        pop.icon_left = "\uE72C";
        pop.is_text_icon = true;
        pop.on_clicked = []() {
            hypriso->dispatch("forcerendererreload", "");
        };
        root.push_back(pop);
    }

    PopOption magic_workspace;
    magic_workspace.icon_left = "\uE7C4";
    magic_workspace.is_text_icon = true;
    if (hypriso->is_magic_workspace_active(monitor)) {
        magic_workspace.text = "Exit magic workspace";
        magic_workspace.on_clicked = [monitor]() {
            hypriso->exit_magic_workspace(monitor);
        };
    } else {
        magic_workspace.text = "Enter magic workspace";
        magic_workspace.on_clicked = [monitor]() {
            hypriso->enter_magic_workspace(monitor);
        };
    }
    root.push_back(magic_workspace);
  
    PopOption pop;
    pop.seperator = true;
    root.push_back(pop);        

    {
        PopOption pop;
        pop.text = "Log out";   
        pop.icon_left = "\uF3B1";
        pop.is_text_icon = true;
        pop.on_clicked = []() {
            hypriso->logout();
        };
        root.push_back(pop);
    }

    popup::open(root, m.x - 1, m.y + 1);
}

enum class DesktopDropAction {
    Shortcut,
    Copy,
    Move,
    PinToDesktop,
};

static std::filesystem::path unique_destination_path(const std::filesystem::path& dest_dir,
                                                     const std::filesystem::path& src_path) {
    TRACY_ZONE;
    const auto filename = src_path.filename();
    auto candidate = dest_dir / filename;
    std::error_code ec;
    auto entry_exists = [&ec](const std::filesystem::path& p) {
        ec.clear();
        const auto status = std::filesystem::symlink_status(p, ec);
        return !ec && std::filesystem::exists(status);
    };
    if (!entry_exists(candidate))
        return candidate;

    ec.clear();
    const bool is_dir = std::filesystem::is_directory(src_path, ec);
    const std::string stem = is_dir ? filename.string() : filename.stem().string();
    const std::string ext = is_dir ? std::string{} : filename.extension().string();
    const std::string base = stem.empty() ? filename.string() : stem;
    const std::string suffix = stem.empty() ? std::string{} : ext;

    for (int i = 2; i < 10000; ++i) {
        candidate = dest_dir / (base + " (" + std::to_string(i) + ")" + suffix);
        if (!entry_exists(candidate))
            return candidate;
    }
    return dest_dir / filename;
}

static void place_new_desktop_entries_near(const std::vector<std::filesystem::path>& created_paths,
                                           float drop_x,
                                           float drop_y) {
    TRACY_ZONE;
    if (created_paths.empty())
        return;

    Container* target_desktop = nullptr;
    for (auto* child : actual_root->children) {
        if (child->custom_type != (int)TYPE::DESKTOP_ICONS)
            continue;
        if (bounds_contains(child->real_bounds, drop_x, drop_y)) {
            target_desktop = child;
            break;
        }
        if (!target_desktop)
            target_desktop = child;
    }

    if (target_desktop) {
        const auto section = current_desktop_section_key();
        if (!section.empty()) {
            const int monitor = *datum<int>(target_desktop, "monitor");
            const auto m = icon_grid_metrics(target_desktop, scale(monitor));
            auto sections = read_icon_position_sections();
            auto& saved = sections[section];

            std::unordered_set<std::string> created_names;
            for (const auto& created : created_paths)
                created_names.insert(created.filename().string());

            std::unordered_set<long long> occupied;
            occupied.reserve(target_desktop->children.size() + created_paths.size());
            for (auto* child : target_desktop->children) {
                auto* ico = (IcoContainerData*)child->user_data;
                if (ico->is_pinned_image || ico->x_pos < 0 || ico->y_pos < 0)
                    continue;
                DesktopItem* item = *datum<DesktopItem*>(child, "DesktopItem");
                if (item && created_names.contains(icon_entry_name(item)))
                    continue;
                occupied.insert(grid_key(ico->x_pos, ico->y_pos));
            }

            const int prefer_x = std::max(0, static_cast<int>(std::lround((drop_x - m.width * 0.5f - m.start_x) / (m.width + m.hpad))));
            const int prefer_y = std::max(0, static_cast<int>(std::lround((drop_y - m.height * 0.5f - m.start_y) / (m.height + m.vpad))));

            for (const auto& created : created_paths) {
                const auto [nx, ny] = nearest_free_slot(occupied, prefer_x, prefer_y);
                occupied.insert(grid_key(nx, ny));
                const auto name = created.filename().string();
                saved[name] = {nx, ny};
                for (auto* child : target_desktop->children) {
                    DesktopItem* item = *datum<DesktopItem*>(child, "DesktopItem");
                    if (!item || icon_entry_name(item) != name)
                        continue;
                    auto* ico = (IcoContainerData*)child->user_data;
                    ico->x_pos = nx;
                    ico->y_pos = ny;
                    begin_icon_settle(child);
                    break;
                }
            }
            write_icon_position_sections(sections);
        }
    }

    on_change_in_desktop_folder();
    damage_all();
    request_refresh();
}

static void spawn_desktop_icons_worker(std::function<void()> fn);

static void perform_desktop_drop(std::vector<std::string> source_paths,
                                 DesktopDropAction action,
                                 float drop_x,
                                 float drop_y) {
    TRACY_ZONE;
    auto folder = Hyprutils::Path::resolvePath(conf_desktop_folder());
    if (!folder.has_value()) {
        notify("Desktop folder is not configured.");
        return;
    }

    const std::filesystem::path dest_dir(folder.value());
    std::error_code dir_ec;
    if (!std::filesystem::is_directory(dest_dir, dir_ec)) {
        notify("Desktop folder does not exist.");
        return;
    }

    spawn_desktop_icons_worker([source_paths = std::move(source_paths), dest_dir, action, drop_x, drop_y]() {
        std::vector<std::filesystem::path> created;
        std::vector<std::string> errors;

        for (const auto& raw_path : source_paths) {
            std::filesystem::path src(raw_path);
            std::error_code ec;
            const auto status = std::filesystem::symlink_status(src, ec);
            if (ec || !std::filesystem::exists(status))
                continue;

            if (action == DesktopDropAction::Move) {
                std::error_code eq_ec;
                if (std::filesystem::equivalent(src.parent_path(), dest_dir, eq_ec) && !eq_ec)
                    continue;
            }

            const auto dest = unique_destination_path(dest_dir, src);

            if (action == DesktopDropAction::Shortcut) {
                std::error_code abs_ec;
                auto target = std::filesystem::absolute(src, abs_ec);
                if (abs_ec)
                    target = src;
                std::error_code is_dir_ec;
                const bool is_dir = std::filesystem::is_directory(src, is_dir_ec);
                if (is_dir)
                    std::filesystem::create_directory_symlink(target, dest, ec);
                else
                    std::filesystem::create_symlink(target, dest, ec);
                if (ec) {
                    errors.push_back(fz("Shortcut {}: {}", src.filename().string(), ec.message()));
                    continue;
                }
                created.push_back(dest);
            } else if (action == DesktopDropAction::Copy || action == DesktopDropAction::PinToDesktop) {
                std::filesystem::copy(
                    src,
                    dest,
                    std::filesystem::copy_options::recursive | std::filesystem::copy_options::copy_symlinks,
                    ec);
                if (ec) {
                    errors.push_back(fz("Copy {}: {}", src.filename().string(), ec.message()));
                    continue;
                }
                created.push_back(dest);
            } else if (action == DesktopDropAction::Move) {
                std::filesystem::rename(src, dest, ec);
                if (ec == std::errc::cross_device_link) {
                    ec.clear();
                    std::filesystem::copy(
                        src,
                        dest,
                        std::filesystem::copy_options::recursive | std::filesystem::copy_options::copy_symlinks,
                        ec);
                    if (!ec) {
                        std::error_code rm_ec;
                        if (std::filesystem::is_symlink(src, rm_ec))
                            std::filesystem::remove(src, rm_ec);
                        else
                            std::filesystem::remove_all(src, rm_ec);
                        if (rm_ec)
                            errors.push_back(fz("Remove original {}: {}", src.filename().string(), rm_ec.message()));
                    }
                }
                if (ec) {
                    errors.push_back(fz("Move {}: {}", src.filename().string(), ec.message()));
                    continue;
                }
                created.push_back(dest);
            }
        }

        main_thread([created = std::move(created), errors = std::move(errors), action, drop_x, drop_y]() {
            if (!created.empty()) {
                if (action == DesktopDropAction::PinToDesktop) {
                    for (size_t i = 0; i < created.size(); ++i) {
                        pending_pin_drops[created[i].string()] = {
                            drop_x + static_cast<float>(i) * 24.0f,
                            drop_y + static_cast<float>(i) * 24.0f
                        };
                    }
                    on_change_in_desktop_folder();
                    heart::layout_containers();
                    damage_all();
                    request_refresh();
                } else {
                    place_new_desktop_entries_near(created, drop_x, drop_y);
                }
            }
            if (!errors.empty())
                notify(errors.front());
        });
    });
}

struct DesktopIconsWorker {
    std::atomic<bool> done = false;
    std::thread thread;
};

static std::atomic<bool> desktop_icons_workers_stopping = false;
static std::mutex desktop_icons_workers_mutex;
static std::vector<std::shared_ptr<DesktopIconsWorker>> desktop_icons_workers;

static void spawn_desktop_icons_worker(std::function<void()> fn) {
    TRACY_ZONE;
    std::lock_guard<std::mutex> lock(desktop_icons_workers_mutex);
    for (int i = (int) desktop_icons_workers.size() - 1; i >= 0; i--) {
        if (desktop_icons_workers[i]->done.load()) {
            if (desktop_icons_workers[i]->thread.joinable())
                desktop_icons_workers[i]->thread.join();
            desktop_icons_workers.erase(desktop_icons_workers.begin() + i);
        }
    }
    if (desktop_icons_workers_stopping.load())
        return;
    auto worker = std::make_shared<DesktopIconsWorker>();
    worker->thread = std::thread([worker, fn = std::move(fn)]() {
        fn();
        worker->done = true;
    });
    desktop_icons_workers.push_back(std::move(worker));
}

static void stop_desktop_icons_workers() {
    TRACY_ZONE;
    std::vector<std::shared_ptr<DesktopIconsWorker>> workers;
    {
        std::lock_guard<std::mutex> lock(desktop_icons_workers_mutex);
        desktop_icons_workers_stopping = true;
        workers.swap(desktop_icons_workers);
    }
    for (auto &worker : workers) {
        if (worker->thread.joinable())
            worker->thread.join();
    }
    desktop_icons_workers_stopping = false;
}

static bool is_image_file(const std::string& path) {
    TRACY_ZONE;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec) || ec)
        return false;
    auto *file = g_file_new_for_path(path.c_str());
    auto *info = g_file_query_info(file,
        G_FILE_ATTRIBUTE_STANDARD_CONTENT_TYPE,
        G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
    bool is_image = false;
    if (info) {
        if (const auto *type = g_file_info_get_content_type(info)) {
            if (g_content_type_is_a(type, "image/*")) {
                is_image = true;
            } else if (auto *mime = g_content_type_get_mime_type(type)) {
                is_image = std::string_view(mime).starts_with("image/");
                g_free(mime);
            }
        }
        g_object_unref(info);
    }
    g_object_unref(file);
    return is_image;
}

static bool is_pinnable_image_file(const std::string& path) {
    TRACY_ZONE;
    if (!is_image_file(path))
        return false;
    if (can_load_image_file(path))
        return true;
    int w = 0, h = 0;
    return gdk_pixbuf_get_file_info(path.c_str(), &w, &h) != nullptr && w > 0 && h > 0;
}

static std::string extension_for_image_mime(const std::string& mime) {
    std::string m = mime;
    const auto semi = m.find(';');
    if (semi != std::string::npos)
        m.resize(semi);
    std::transform(m.begin(), m.end(), m.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (m == "image/png") return ".png";
    if (m == "image/jpeg" || m == "image/jpg") return ".jpg";
    if (m == "image/webp") return ".webp";
    if (m == "image/gif") return ".gif";
    if (m == "image/bmp" || m == "image/x-ms-bmp") return ".bmp";
    if (m == "image/svg+xml") return ".svg";
    if (m == "image/avif") return ".avif";
    if (m == "image/tiff") return ".tiff";
    if (m == "image/x-icon" || m == "image/vnd.microsoft.icon") return ".ico";
    if (m.starts_with("image/")) {
        std::string sub = m.substr(6);
        std::string clean;
        for (char c : sub) {
            if (std::isalnum(static_cast<unsigned char>(c)))
                clean.push_back(c);
            else
                break;
        }
        if (!clean.empty() && clean.size() <= 8)
            return "." + clean;
    }
    return ".png";
}

static std::string sanitize_dropped_filename(const std::string& suggested, const std::string& mime) {
    std::string base = suggested;
    const auto slash = base.find_last_of("/\\");
    if (slash != std::string::npos)
        base = base.substr(slash + 1);
    std::string clean;
    for (unsigned char c : base) {
        if (c >= 32 && c != '/' && c != '\\' && c != '\0')
            clean.push_back(static_cast<char>(c));
    }
    while (!clean.empty() && (clean.front() == '.' || std::isspace(static_cast<unsigned char>(clean.front()))))
        clean.erase(clean.begin());
    while (!clean.empty() && std::isspace(static_cast<unsigned char>(clean.back())))
        clean.pop_back();
    if (clean.empty())
        clean = "image";

    const std::string want_ext = extension_for_image_mime(mime);
    std::filesystem::path p(clean);
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const bool ext_matches_mime =
        ext == want_ext || (want_ext == ".jpg" && ext == ".jpeg") || (want_ext == ".tiff" && ext == ".tif");
    if (!ext_matches_mime) {
        static const std::unordered_set<std::string> kKnownImageExts = {
            ".png", ".jpg", ".jpeg", ".webp", ".gif", ".bmp", ".svg", ".avif", ".tiff", ".tif", ".ico"
        };
        if (kKnownImageExts.contains(ext) && !p.stem().empty())
            clean = p.stem().string() + want_ext;
        else
            clean += want_ext;
    }
    return clean;
}

static bool write_bytes_to_file(const std::filesystem::path& dest, const char* data, size_t size) {
    std::ofstream out(dest, std::ios::binary | std::ios::trunc);
    if (!out)
        return false;
    out.write(data, static_cast<std::streamsize>(size));
    out.flush();
    return static_cast<bool>(out);
}

static void handle_desktop_image_drop(const std::string& mime,
                                      const std::string& data,
                                      const std::string& suggested_name,
                                      float drop_x,
                                      float drop_y) {
    TRACY_ZONE;
    if (data.empty())
        return;
    auto folder = Hyprutils::Path::resolvePath(conf_desktop_folder());
    if (!folder.has_value())
        return;
    const std::filesystem::path dest_dir(folder.value());
    std::error_code dir_ec;
    if (!std::filesystem::is_directory(dest_dir, dir_ec))
        return;

    const std::string filename = sanitize_dropped_filename(suggested_name, mime);
    spawn_desktop_icons_worker([dest_dir, filename, data, drop_x, drop_y]() {
        const auto dest = unique_destination_path(dest_dir, std::filesystem::path(filename));
        if (!write_bytes_to_file(dest, data.data(), data.size())) {
            main_thread([]() {
                notify("Unable to save dropped image to desktop.");
            });
            return;
        }
        std::vector<std::filesystem::path> created{dest};
        main_thread([created = std::move(created), drop_x, drop_y]() {
            place_new_desktop_entries_near(created, drop_x, drop_y);
            heart::layout_containers();
            if (!created.empty())
                open_icon_popup_for_path(created[0].string(), drop_x, drop_y);
        });
    });
}

static bool download_url_bytes(const std::string& url, std::string& out_data) {
    int fds[2] = {-1, -1};
    if (pipe2(fds, O_CLOEXEC) != 0)
        return false;
    const pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return false;
    }
    if (pid == 0) {
        dup2(fds[1], STDOUT_FILENO);
        const int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        close(fds[0]);
        close(fds[1]);
        execlp("curl", "curl", "-fsSL", "--max-filesize", "67108864", "--max-time", "15", "--", url.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }
    close(fds[1]);
    static constexpr size_t kMaxDownloadBytes = 64 * 1024 * 1024;
    out_data.clear();
    char buf[8192];
    bool overflow = false;
    while (true) {
        const ssize_t n = read(fds[0], buf, sizeof(buf));
        if (n > 0) {
            if (out_data.size() + static_cast<size_t>(n) > kMaxDownloadBytes) {
                overflow = true;
                break;
            }
            out_data.append(buf, static_cast<size_t>(n));
            continue;
        }
        if (n < 0 && errno == EINTR)
            continue;
        break;
    }
    close(fds[0]);
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return !overflow && WIFEXITED(status) && WEXITSTATUS(status) == 0 && !out_data.empty();
}

static void handle_desktop_uri_drop(const std::vector<std::string>& uris, float drop_x, float drop_y) {
    TRACY_ZONE;
    if (uris.empty())
        return;
    auto folder = Hyprutils::Path::resolvePath(conf_desktop_folder());
    if (!folder.has_value())
        return;
    const std::filesystem::path dest_dir(folder.value());
    std::error_code dir_ec;
    if (!std::filesystem::is_directory(dest_dir, dir_ec))
        return;

    spawn_desktop_icons_worker([dest_dir, uris, drop_x, drop_y]() {
        std::vector<std::filesystem::path> created;
        for (const auto& uri : uris) {
            if (uri.starts_with("data:image/")) {
                const auto comma = uri.find(',');
                if (comma == std::string::npos)
                    continue;
                const std::string header = uri.substr(5, comma - 5);
                if (header.find(";base64") == std::string::npos)
                    continue;
                const std::string mime = header.substr(0, header.find(';'));
                gsize out_len = 0;
                guchar* decoded = g_base64_decode(uri.c_str() + comma + 1, &out_len);
                if (!decoded || out_len == 0) {
                    g_free(decoded);
                    continue;
                }
                const std::string filename = sanitize_dropped_filename("image", mime);
                const auto dest = unique_destination_path(dest_dir, std::filesystem::path(filename));
                const bool ok = write_bytes_to_file(dest, reinterpret_cast<const char*>(decoded), out_len);
                g_free(decoded);
                if (ok)
                    created.push_back(dest);
                continue;
            }
            if (uri.starts_with("http://") || uri.starts_with("https://")) {
                std::string bytes;
                if (!download_url_bytes(uri, bytes))
                    continue;
                std::string url_leaf;
                {
                    std::string clean = uri;
                    const auto qpos = clean.find_first_of("?#");
                    if (qpos != std::string::npos)
                        clean.resize(qpos);
                    const auto slash = clean.find_last_of('/');
                    if (slash != std::string::npos && slash + 1 < clean.size()) {
                        url_leaf = clean.substr(slash + 1);
                        if (gchar* unescaped = g_uri_unescape_string(url_leaf.c_str(), nullptr)) {
                            url_leaf = unescaped;
                            g_free(unescaped);
                        }
                    }
                }
                gboolean uncertain = FALSE;
                gchar* ctype = g_content_type_guess(
                    url_leaf.empty() ? nullptr : url_leaf.c_str(),
                    reinterpret_cast<const guchar*>(bytes.data()),
                    std::min<size_t>(bytes.size(), 4096),
                    &uncertain);
                std::string mime;
                if (ctype) {
                    if (gchar* m = g_content_type_get_mime_type(ctype)) {
                        mime = m;
                        g_free(m);
                    }
                    g_free(ctype);
                }
                if (!mime.starts_with("image/"))
                    continue;
                const std::string filename = sanitize_dropped_filename(url_leaf, mime);
                const auto dest = unique_destination_path(dest_dir, std::filesystem::path(filename));
                if (write_bytes_to_file(dest, bytes.data(), bytes.size()))
                    created.push_back(dest);
            }
        }
        if (!created.empty()) {
            main_thread([created = std::move(created), drop_x, drop_y]() {
                place_new_desktop_entries_near(created, drop_x, drop_y);
                heart::layout_containers();
                if (created.size() == 1)
                    open_icon_popup_for_path(created[0].string(), drop_x, drop_y);
            });
        }
    });
}

static std::string wallpaper_target_for_drop(float drop_x, float drop_y) {
    TRACY_ZONE;
    auto overrides = wallpaper_parse_overrides(set->wallpaper_monitors);
    if (overrides.empty())
        return "";
    for (const auto& m : wallpaper_monitors_copy()) {
        if (drop_x >= m.x && drop_x < m.x + m.w && drop_y >= m.y && drop_y < m.y + m.h) {
            if (wallpaper_find_override(overrides, m.name))
                return m.name;
            break;
        }
    }
    return "";
}

static void open_drop_context_menu(const std::vector<std::string>& paths, float drop_x, float drop_y) {
    TRACY_ZONE;
    std::vector<std::string> valid_paths;
    valid_paths.reserve(paths.size());
    for (const auto& p : paths) {
        std::error_code ec;
        const auto status = std::filesystem::symlink_status(p, ec);
        if (!ec && std::filesystem::exists(status))
            valid_paths.push_back(p);
    }
    if (valid_paths.empty())
        return;

    std::vector<PopOption> options;
    {
        PopOption shortcut;
        shortcut.text = valid_paths.size() == 1 ? "Create Shortcut Here" : "Create Shortcuts Here";
        shortcut.icon_left = "\uE71B";
        shortcut.is_text_icon = true;
        shortcut.on_clicked = [valid_paths, drop_x, drop_y]() {
            perform_desktop_drop(valid_paths, DesktopDropAction::Shortcut, drop_x, drop_y);
        };
        options.push_back(shortcut);
    }
    {
        PopOption copy;
        copy.text = "Copy Here";
        copy.icon_left = "\uE8C8";
        copy.is_text_icon = true;
        copy.on_clicked = [valid_paths, drop_x, drop_y]() {
            perform_desktop_drop(valid_paths, DesktopDropAction::Copy, drop_x, drop_y);
        };
        options.push_back(copy);
    }
    {
        PopOption move;
        move.text = "Move Here";
        move.icon_left = "\uE8DE";
        move.is_text_icon = true;
        move.on_clicked = [valid_paths, drop_x, drop_y]() {
            perform_desktop_drop(valid_paths, DesktopDropAction::Move, drop_x, drop_y);
        };
        options.push_back(move);
    }
    const bool all_images = !valid_paths.empty() &&
        std::all_of(valid_paths.begin(), valid_paths.end(), is_pinnable_image_file);
    if (all_images) {
        PopOption pin_desktop;
        pin_desktop.text = "Pin to desktop";
        pin_desktop.icon_left = "\uE718";
        pin_desktop.is_text_icon = true;
        pin_desktop.on_clicked = [valid_paths, drop_x, drop_y]() {
            perform_desktop_drop(valid_paths, DesktopDropAction::PinToDesktop, drop_x, drop_y);
        };
        options.push_back(pin_desktop);
    }
    if (valid_paths.size() == 1 && is_image_file(valid_paths[0])) {
        PopOption wallpaper;
        wallpaper.text = "Set as wallpaper";
        wallpaper.icon_left = "\uEB9F";
        wallpaper.is_text_icon = true;
        const std::string image_path = valid_paths[0];
        wallpaper.on_clicked = [image_path, drop_x, drop_y]() {
            wallpaper_working_indicator_start();
            const std::string target = wallpaper_target_for_drop(drop_x, drop_y);
            spawn_desktop_icons_worker([image_path, target]() {
                if (settings::set_wallpaper_from_file(image_path, target)) {
                    main_thread([target]() {
                        settings::open_wallpaper_crop(target);
                    });
                } else {
                    main_thread([]() {
                        notify("Unable to set wallpaper.");
                    });
                }
            });
        };
        options.push_back(wallpaper);
    }
    {
        PopOption sep;
        sep.seperator = true;
        options.push_back(sep);
    }
    {
        PopOption cancel;
        cancel.text = "Cancel";
        cancel.icon_left = "\uE711";
        cancel.is_text_icon = true;
        options.push_back(cancel);
    }

    popup::open(options, static_cast<int>(std::lround(drop_x)) - 1, static_cast<int>(std::lround(drop_y)) + 1);
    damage_all();
}

void desktop_icons::start() {
    TRACY_ZONE;
    desktop_icons::stop();
    auto in = gen_text_texture(set->font, "W\n", conf_font_size(), RGBA(1, 1, 1, 1));
    two_line_height = in.h;
    free_text_texture(in.id);
    // each monitor needs its own desktop pane possibly every workspace
    // assign each desktop pane a monitor id
    auto c = actual_root->child(FILL_SPACE, FILL_SPACE);
    c->custom_type = (int) TYPE::DESKTOP_ICONS;
    c->user_data = new DesktopScrollData;
    int monitor = hypriso->monitor_from_cursor();
    *datum<int>(c, "monitor") = monitor;

    c->pre_layout = [](Container *root, Container *c, const Bounds &b) {
        auto monitor = *datum<int>(c, "monitor");
        c->wanted_bounds = bounds_reserved_monitor(monitor);
        c->real_bounds = c->wanted_bounds;
        auto s = scale(monitor);

        if (overview::suppresses_desktop_icons() && desktop_icons::is_renaming())
            desktop_icons::finish_rename(false);

        if (set->desktop_icons) {
            merge_create<DesktopItem *>(c, desktop_items, [](Container *c) {
                return *datum<DesktopItem *>(c, "DesktopItem");
            }, [](Container *parent, DesktopItem *data) {
                create_desktop_icon(parent, data);
            });
        }

        if (!pending_select_filepath.empty()) {
            for (auto *child : c->children) {
                auto *item = *datum<DesktopItem *>(child, "DesktopItem");
                if (item && item->full_filepath == pending_select_filepath) {
                    clear_desktop_selection(c);
                    ((IcoContainerData *) child->user_data)->is_selected = true;
                    pending_select_filepath.clear();
                    break;
                }
            }
        }

        load_pinned_images_from_save(c);
        sync_pinned_z_order(c);

        for (auto *child : c->children) {
            auto *ico = (IcoContainerData *)child->user_data;
            if (!ico->is_pinned_image && (ico->x_pos < 0 || ico->y_pos < 0)) {
                load_icon_positions_from_save(c);
                break;
            }
        }

        auto m = icon_grid_metrics(c, s);
        std::unordered_set<long long> occupied;
        occupied.reserve(c->children.size());

        for (auto *child : c->children) {
            auto *ico = (IcoContainerData *)child->user_data;
            if (ico->is_pinned_image || ico->x_pos < 0 || ico->y_pos < 0)
                continue;
            occupied.insert(grid_key(ico->x_pos, ico->y_pos));
        }

        const bool vertical = conf_vertical();
        bool assigned_new = false;
        for (auto *child : c->children) {
            auto *ico = (IcoContainerData *)child->user_data;
            if (ico->is_pinned_image || (ico->x_pos >= 0 && ico->y_pos >= 0))
                continue;
            auto [sx, sy] = next_available_slot(occupied, m.cols, m.rows, vertical);
            ico->x_pos = sx;
            ico->y_pos = sy;
            occupied.insert(grid_key(sx, sy));
            assigned_new = true;
        }
        if (assigned_new)
            save_icon_positions(c);

        if (auto *sd = desktop_scroll_data(c)) {
            float raw_w = 0.0f;
            float raw_h = 0.0f;
            if (set->desktop_icons) {
                for (auto *child : c->children) {
                    auto *ico = (IcoContainerData *) child->user_data;
                    if (ico->is_pinned_image || ico->x_pos < 0 || ico->y_pos < 0)
                        continue;
                    raw_w = std::max(raw_w, m.hpad + ico->x_pos * (m.width + m.hpad) + m.width + m.hpad);
                    raw_h = std::max(raw_h, m.vpad * .3f + ico->y_pos * (m.height + m.vpad) + m.height + m.vpad * .5f);
                }
            }
            const float raw_overflow_x = std::max(0.0f, raw_w - (float) c->real_bounds.w);
            const float raw_overflow_y = std::max(0.0f, raw_h - (float) c->real_bounds.h);
            const float extra_x = raw_overflow_x > 0.5f ? (dbar_thick + dbar_margin * 2.0f) : 0.0f;
            const float extra_y = raw_overflow_y > 0.5f ? (dbar_thick + dbar_margin * 2.0f) : 0.0f;
            sd->content_w = std::max((float) c->real_bounds.w, raw_w + extra_x);
            sd->content_h = std::max((float) c->real_bounds.h, raw_h + extra_y);
            sd->overflow_x = std::max(0.0f, sd->content_w - (float) c->real_bounds.w);
            sd->overflow_y = std::max(0.0f, sd->content_h - (float) c->real_bounds.h);

            bool any_icon_dragging = false;
            if (!dragging_over_dock) {
                for (auto *child : c->children) {
                    auto *ico = (IcoContainerData *) child->user_data;
                    if (!ico->is_pinned_image && ico->is_dragging) {
                        any_icon_dragging = true;
                        break;
                    }
                }
            }

            bool drag_autoscrolling = false;
            if (any_icon_dragging && (sd->overflow_x > 0.0f || sd->overflow_y > 0.0f)) {
                const float mx = static_cast<float>(root->mouse_current_x);
                const float my = static_cast<float>(root->mouse_current_y);
                const auto db = c->real_bounds;
                auto edge_speed = [](float penetration) {
                    const float t = std::clamp(penetration / dbar_drag_edge_zone, 0.0f, 1.0f);
                    return dbar_drag_scroll_min_speed + (dbar_drag_scroll_max_speed - dbar_drag_scroll_min_speed) * t * t;
                };

                float vx = 0.0f;
                float vy = 0.0f;
                if (sd->overflow_x > 0.0f) {
                    if (mx < db.x + dbar_drag_edge_zone && sd->scroll_x < 0.0f)
                        vx = edge_speed((float) db.x + dbar_drag_edge_zone - mx);
                    else if (mx > db.x + db.w - dbar_drag_edge_zone && sd->scroll_x > -sd->overflow_x)
                        vx = -edge_speed(mx - ((float) (db.x + db.w) - dbar_drag_edge_zone));
                }
                if (sd->overflow_y > 0.0f) {
                    if (my < db.y + dbar_drag_edge_zone && sd->scroll_y < 0.0f)
                        vy = edge_speed((float) db.y + dbar_drag_edge_zone - my);
                    else if (my > db.y + db.h - dbar_drag_edge_zone && sd->scroll_y > -sd->overflow_y)
                        vy = -edge_speed(my - ((float) (db.y + db.h) - dbar_drag_edge_zone));
                }

                if (vx != 0.0f || vy != 0.0f) {
                    drag_autoscrolling = true;
                    const long now = get_current_time_in_ms();
                    if (sd->drag_autoscroll_ms != 0) {
                        const float dt = std::clamp((now - sd->drag_autoscroll_ms) / 1000.0f, 0.0f, 0.05f);
                        if (sd->snapback_timer) {
                            cancel_timer(sd->snapback_timer);
                            sd->snapback_timer = nullptr;
                        }
                        if (vx != 0.0f) {
                            sd->smooth_x.stop();
                            sd->scroll_x = std::clamp(sd->scroll_x + vx * dt, -sd->overflow_x, 0.0f);
                        }
                        if (vy != 0.0f) {
                            sd->smooth_y.stop();
                            sd->scroll_y = std::clamp(sd->scroll_y + vy * dt, -sd->overflow_y, 0.0f);
                        }
                    }
                    sd->drag_autoscroll_ms = now;
                    desktop_bar_touch(c);
                } else {
                    sd->drag_autoscroll_ms = 0;
                }
            } else {
                sd->drag_autoscroll_ms = 0;
            }

            const bool anim_x = sd->smooth_x.step(sd->scroll_x);
            const bool anim_y = sd->smooth_y.step(sd->scroll_y);
            if (sd->overflow_x <= 0.0f) {
                sd->smooth_x.stop();
                sd->scroll_x = 0.0f;
            } else {
                sd->scroll_x = std::clamp(sd->scroll_x, -sd->overflow_x - dbar_overscroll_max, dbar_overscroll_max);
            }
            if (sd->overflow_y <= 0.0f) {
                sd->smooth_y.stop();
                sd->scroll_y = 0.0f;
            } else {
                sd->scroll_y = std::clamp(sd->scroll_y, -sd->overflow_y - dbar_overscroll_max, dbar_overscroll_max);
            }
            const bool scroll_changed = (sd->applied_scroll_x != sd->scroll_x) || (sd->applied_scroll_y != sd->scroll_y);
            sd->applied_scroll_x = sd->scroll_x;
            sd->applied_scroll_y = sd->scroll_y;
            if (anim_x || anim_y || scroll_changed || drag_autoscrolling) {
                hypriso->damage_box(c->real_bounds);
                if (anim_x || anim_y || drag_autoscrolling)
                    request_refresh_only();
            }
            m = icon_grid_metrics(c, s);
        }

        for (auto *child : c->children) {
            auto *ico = (IcoContainerData *)child->user_data;
            if (ico->is_pinned_image) {
                if (!ico->is_dragging && !ico->is_resizing_pinned)
                    clamp_pinned_bounds(c, ico);
                child->real_bounds = Bounds(ico->pinned_x, ico->pinned_y, ico->pinned_w, ico->pinned_h);
                continue;
            }
            if (ico->is_dragging) {
                if (dragging_over_dock) {
                    child->real_bounds = bounds_for_grid_slot(m, ico->x_pos, ico->y_pos);
                } else {
                    child->real_bounds = Bounds(root->mouse_current_x + ico->drag_offset_x,
                                                root->mouse_current_y + ico->drag_offset_y,
                                                m.width,
                                                m.height);
                }
                continue;
            }

            if (ico->is_punching) {
                damage_icon(child);
                if (get_current_time_in_ms() - ico->punch_start_ms >= ICON_PUNCH_MS)
                    ico->is_punching = false;
                else
                    request_refresh_only();
            }

            const auto target = bounds_for_grid_slot(m, ico->x_pos, ico->y_pos);
            if (ico->is_settling) {
                const float t = (get_current_time_in_ms() - ico->settle_start_ms) / ICON_SETTLE_MS;
                if (t >= 1.f) {
                    ico->is_settling = false;
                    child->real_bounds = target;
                    damage_icon(child);
                } else {
                    damage_icon(child);
                    Bounds from(ico->settle_from_x, ico->settle_from_y, m.width, m.height);
                    child->real_bounds = lerp(from, target, t);
                    damage_icon(child);
                    request_refresh_only();
                }
                continue;
            }

            child->real_bounds = target;
        }
    };
    static bool dragging = false;
    dragging = false;
    c->when_drag_end_is_click = false;
    c->when_fine_scrolled = [](Container* actual_root, Container* c, double scroll_x, double scroll_y, bool came_from_touchpad) {
        desktop_handle_scroll(actual_root, c, scroll_x, scroll_y, came_from_touchpad);
    };
    c->when_mouse_enters_container = [](Container* actual_root, Container* c) {
        desktop_handle_pointer_presence(actual_root, c);
    };
    c->when_mouse_motion = [](Container* actual_root, Container* c) {
        desktop_handle_pointer_presence(actual_root, c);
    };
    c->when_mouse_leaves_container = [](Container* actual_root, Container* c) {
        desktop_handle_pointer_leave_check(actual_root, c);
    };
    c->when_mouse_down = [](Container* actual_root, Container* c) {
        auto *d = desktop_scroll_data(c);
        if (!d)
            return;
        d->bar_consumed_press = false;
        if (hypriso->has_top_or_overlay_layer_at_cursor() || c->state.mouse_button_pressed != BTN_LEFT)
            return;
        const double mx = actual_root->mouse_current_x;
        const double my = actual_root->mouse_current_y;
        if (desktop_vbar_hit(c, mx, my)) {
            DesktopBarGeometry g;
            if (!desktop_vbar_geometry(c, g))
                return;
            d->vbar_dragging = true;
            d->vbar_hovered = true;
            d->bar_consumed_press = true;
            actual_root->consumed_event = true;
            if (my >= g.thumb_pos && my <= g.thumb_pos + g.thumb_len) {
                d->bar_grab = my - g.thumb_pos;
            } else {
                d->bar_grab = g.thumb_len * 0.5;
                desktop_vbar_scroll_to(c, my - d->bar_grab);
            }
            desktop_bar_touch(c);
            return;
        }
        if (desktop_hbar_hit(c, mx, my)) {
            DesktopBarGeometry g;
            if (!desktop_hbar_geometry(c, g))
                return;
            d->hbar_dragging = true;
            d->hbar_hovered = true;
            d->bar_consumed_press = true;
            actual_root->consumed_event = true;
            if (mx >= g.thumb_pos && mx <= g.thumb_pos + g.thumb_len) {
                d->bar_grab = mx - g.thumb_pos;
            } else {
                d->bar_grab = g.thumb_len * 0.5;
                desktop_hbar_scroll_to(c, mx - d->bar_grab);
            }
            desktop_bar_touch(c);
            return;
        }
    };
    c->when_clicked = [](Container* actual_root, Container* c) {
        if (auto *d = desktop_scroll_data(c); d && d->bar_consumed_press) {
            d->bar_consumed_press = false;
            actual_root->consumed_event = true;
            return;
        }
        if (hypriso->has_top_or_overlay_layer_at_cursor())
            return;
        if (c->state.mouse_button_pressed == BTN_RIGHT) {
           create_root_popup(*datum<int>(c, "monitor"));
        } else {
            clear_desktop_selection(c);
        }
    };
    c->when_drag_start = [](Container* actual_root, Container* c) {
        if (auto *d = desktop_scroll_data(c)) {
            if (d->vbar_dragging) {
                actual_root->consumed_event = true;
                desktop_vbar_scroll_to(c, actual_root->mouse_current_y - d->bar_grab);
                desktop_bar_touch(c);
                return;
            }
            if (d->hbar_dragging) {
                actual_root->consumed_event = true;
                desktop_hbar_scroll_to(c, actual_root->mouse_current_x - d->bar_grab);
                desktop_bar_touch(c);
                return;
            }
        }
        if (hypriso->has_top_or_overlay_layer_at_cursor())
            return;
        dragging = true;
        const auto selection = fixed_box(actual_root->mouse_initial_x, actual_root->mouse_initial_y, actual_root->mouse_current_x, actual_root->mouse_current_y);
        update_desktop_selection(c, selection);
    };
    c->when_drag = [](Container *actual_root, Container *c) {
        if (auto *d = desktop_scroll_data(c)) {
            if (d->vbar_dragging) {
                actual_root->consumed_event = true;
                desktop_vbar_scroll_to(c, actual_root->mouse_current_y - d->bar_grab);
                desktop_bar_touch(c);
                return;
            }
            if (d->hbar_dragging) {
                actual_root->consumed_event = true;
                desktop_hbar_scroll_to(c, actual_root->mouse_current_x - d->bar_grab);
                desktop_bar_touch(c);
                return;
            }
        }
        if (!dragging)
            return;
        actual_root->consumed_event = true;
        auto b = fixed_box(actual_root->mouse_initial_x, actual_root->mouse_initial_y, actual_root->mouse_current_x, actual_root->mouse_current_y);
        update_desktop_selection(c, b);
        static Bounds previousB = b;
        b.grow(20);
        hypriso->damage_box(b);
        hypriso->damage_box(previousB);
        previousB = b;
    };
    auto release_bar = [](Container* actual_root, Container* c) -> bool {
        auto *d = desktop_scroll_data(c);
        if (!d || (!d->vbar_dragging && !d->hbar_dragging))
            return false;
        d->vbar_dragging = false;
        d->hbar_dragging = false;
        const bool in_desktop = is_cursor_in_desktop_area(actual_root, c);
        d->vbar_hovered = in_desktop && desktop_vbar_hit(c, actual_root->mouse_current_x, actual_root->mouse_current_y);
        d->hbar_hovered = in_desktop && !d->vbar_hovered && desktop_hbar_hit(c, actual_root->mouse_current_x, actual_root->mouse_current_y);
        desktop_bar_touch(c);
        actual_root->consumed_event = true;
        return true;
    };
    c->when_mouse_up = [release_bar](Container* actual_root, Container* c) {
        release_bar(actual_root, c);
    };
    c->when_drag_end = [release_bar](Container* actual_root, Container* c) {
        if (release_bar(actual_root, c))
            return;
        if (!dragging)
            return;
        dragging = false;
        auto damage = fixed_box(actual_root->mouse_initial_x, actual_root->mouse_initial_y, actual_root->mouse_current_x, actual_root->mouse_current_y);
        damage.grow(20);
        hypriso->damage_box(damage);
    };
    c->when_key_event = [](Container *root, Container *c, int key, bool pressed, xkb_keysym_t sym, int mods, bool is_text, std::string text) {
        (void)sym;
        (void)mods;
        (void)is_text;
        (void)text;
        if (desktop_icons::is_renaming())
            return;
        if (key == KEY_ESC && pressed) {
            bool any_dragging = false;
            for (auto *child : c->children) {
                auto *ico = (IcoContainerData *) child->user_data;
                if (!ico->is_pinned_image && ico->is_dragging) {
                    any_dragging = true;
                    break;
                }
            }
            if (any_dragging) {
                const bool was_over_dock = dragging_over_dock;
                dragging_over_dock = false;
                dock::clear_desktop_drag_preview();
                auto monitor = *datum<int>(c, "monitor");
                auto m = icon_grid_metrics(c, scale(monitor));
                for (auto *child : c->children) {
                    auto *ico = (IcoContainerData *) child->user_data;
                    if (ico->is_pinned_image || !ico->is_dragging)
                        continue;
                    damage_icon(child);
                    ico->is_dragging = false;
                    child->z_index = 0;
                    child->state.mouse_dragging = false;
                    child->state.mouse_pressing = false;
                    if (was_over_dock) {
                        child->real_bounds = bounds_for_grid_slot(m, ico->x_pos, ico->y_pos);
                        damage_icon(child);
                    } else {
                        begin_icon_settle(child);
                    }
                }
                root->consumed_event = true;
                return;
            }
        }
        if (key == KEY_LEFTSHIFT)
            *datum<bool>(c, "shift_held") = pressed;

        if (key == KEY_F2 && pressed) {
            Container *only_selected = nullptr;
            int selected_count = 0;
            for (auto *child : c->children) {
                auto *ico = (IcoContainerData *) child->user_data;
                if (ico->is_selected) {
                    only_selected = child;
                    ++selected_count;
                }
            }
            if (selected_count == 1 && only_selected) {
                root->consumed_event = true;
                start_desktop_icon_rename(c, only_selected);
            }
        }

        if (key == KEY_DELETE && pressed)
            delete_selected_desktop_icons(c);
    };
    c->after_paint = [](Container* actual_root, Container* c) {
        if (overview::suppresses_desktop_icons())
            return;
        
        auto root = get_rendering_root();
        auto [rid, s, stage, active_id] = roots_info(actual_root, root);
        if (stage == (int)STAGE::RENDER_POST_WALLPAPER && dragging && c->state.mouse_button_pressed == BTN_LEFT) {
            auto b = fixed_box(actual_root->mouse_initial_x, actual_root->mouse_initial_y, actual_root->mouse_current_x, actual_root->mouse_current_y);

            // renderfix euivalent
            auto mb = bounds_monitor(rid);
            b.x -= mb.x;
            b.y -= mb.y;
            b.scale(s);
            b.round();

            auto col = color_sel_color();
            float rounding = 0.0f;
            auto shadow = b;
            shadow.grow(std::round(1.0f * s));
            render_drop_shadow(rid, 1.0, {0, 0, 0, .01f}, std::round(rounding * s), 2.0, shadow, std::round(6 * s));
            rect(b, RGBA(col.r, col.g, col.b, col.a), 0, std::round(rounding * s), 2.0f, true, 0.1);
            col = color_sel_border_color();
            border(b, RGBA(col.r, col.g, col.b, col.a), std::round(1.0f * s), 0, std::round(rounding * s), 2.0f, false, 1.0);


            // TEXT is center aligned label with trailing ... and max height of 2 ilnes
        }
        if (stage == (int)STAGE::RENDER_POST_WALLPAPER && *datum<int>(c, "monitor") == rid)
            paint_desktop_scrollbars(c, rid, s);
    };

    hypriso->can_accept_desktop_drop = []() {
        if (!set->desktop_icons)
            return false;
        auto folder = Hyprutils::Path::resolvePath(conf_desktop_folder());
        if (!folder.has_value())
            return false;
        std::error_code ec;
        return std::filesystem::is_directory(folder.value(), ec);
    };
    hypriso->on_desktop_files_dropped = [](const std::vector<std::string>& paths, float x, float y) {
        open_drop_context_menu(paths, x, y);
    };
    hypriso->on_desktop_image_dropped = [](const std::string& mime, const std::string& data, const std::string& suggested_name, float x, float y) {
        handle_desktop_image_drop(mime, data, suggested_name, x, y);
    };
    hypriso->on_desktop_uris_dropped = [](const std::vector<std::string>& uris, float x, float y) {
        handle_desktop_uri_drop(uris, x, y);
    };

    on_change_in_desktop_folder();

    watch_desktop_folder();
}

void desktop_icons::stop() {
    TRACY_ZONE;
    dragging_over_dock = false;
    dock::clear_desktop_drag_preview();
    stop_desktop_rename_sessions();
    hypriso->can_accept_desktop_drop = nullptr;
    hypriso->on_desktop_files_dropped = nullptr;
    hypriso->on_desktop_image_dropped = nullptr;
    hypriso->on_desktop_uris_dropped = nullptr;
    for (int i = actual_root->children.size() - 1; i >= 0; i--) {
        auto c = actual_root->children[i];
        if (c->custom_type == (int) TYPE::DESKTOP_ICONS) {
            delete c;
            actual_root->children.erase(actual_root->children.begin() + i);
        }
    }
    clear_desktop_items();
    clear_pinned_tack_textures();
    pending_pin_drops.clear();
    damage_all();
    if (latest_desktop_watch != -1) {
        remove_watch(latest_desktop_watch);
        latest_desktop_watch = -1;
    }
    stop_desktop_icons_workers();
}

void desktop_icons::deselect() {
    TRACY_ZONE;
    for (int i = actual_root->children.size() - 1; i >= 0; i--) {
        auto child = actual_root->children[i];
        if (child->custom_type == (int) TYPE::DESKTOP_ICONS) {
            clear_desktop_selection(child);
        }
    }
}
