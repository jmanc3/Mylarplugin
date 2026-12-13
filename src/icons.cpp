//
// Created by jmanc3 on 2/10/22.
//

#include "icons.h"
#include "tracy_helper.h"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <malloc.h>
#include <map>
#include <memory>
#include <mutex>
#include <math.h>
#include <optional>
#include <pango/pangocairo.h>
#include <sstream>
#include <string>
#include <string_view>
#include <stdexcept>
#include <sys/inotify.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <unordered_map>
#include <vector>
#include <zconf.h>

#ifdef TRACY_ENABLE
#include "tracy/Tracy.hpp"
#endif

static uint32_t cache_version = 3;
std::atomic<bool> icons_loaded = false;

int getExtension(unsigned short int i) {
    // return the top two bits
    return i >> 14;
}

int getParentIndex(unsigned short int i) {
    TRACY_ZONE;
    unsigned short int temp = i;
    // turn off the top two bits
    temp &= ~(1UL << (15));
    temp &= ~(1UL << (14));
    return temp;
}

struct Option {
    unsigned short int parentIndexAndExtension;
    unsigned char      themeIndex;
};

static long get_current_time_in_ms() {
    using namespace std::chrono;
    milliseconds currentTime = duration_cast<milliseconds>(system_clock::now().time_since_epoch());
    return currentTime.count();
}

// Should be serializable.
struct OptionsData {
    // full path
    std::vector<std::string> parentPaths;

    std::vector<std::string> themes;

    // key is the name
    // we don't use an unordered map because we need to search by key when user is
    // looking for icons
    std::map<std::string, std::vector<Option>> options;

    unsigned short int parentIndexOf(const std::string& path) {
    TRACY_ZONE;
        for (int i = parentPaths.size() - 1; i >= 0; --i) {
            if (parentPaths[i] == path) {
                return i;
            }
        }
        parentPaths.emplace_back(path);
        return parentPaths.size() - 1;
    }

    unsigned short int themeIndexOf(const std::string& path) {
    TRACY_ZONE;
        for (int i = themes.size() - 1; i >= 0; --i) {
            if (themes[i] == path) {
                return i;
            }
        }
        themes.emplace_back(path);
        return themes.size() - 1;
    }
};

// A background rescan must not change the live lookup thread's search paths.
static std::vector<std::string> icon_search_paths;
struct IconEntry {
    uint32_t name_start = 0;
    uint32_t name_length = 0;
    uint32_t option_start = 0;
    uint32_t option_length = 0;
};
struct IconCache {
    OptionsData data;
    std::vector<char> name_buffer;
    std::vector<char> option_buffer;
    std::vector<IconEntry> entries;

    std::string_view name_of(const IconEntry &e) const {
        return std::string_view(name_buffer.data() + e.name_start, e.name_length);
    }

    const IconEntry *find(std::string_view target) const {
    TRACY_ZONE;
        auto it = std::lower_bound(entries.begin(), entries.end(), target,
                                   [this](const IconEntry &e, std::string_view key) {
                                       return name_of(e) < key;
                                   });
        if (it != entries.end() && name_of(*it) == target)
            return &(*it);
        return nullptr;
    }
};

static std::atomic<std::shared_ptr<const IconCache>> active_cache{std::make_shared<IconCache>()};
static std::mutex cache_update_mutex;

// 'ancestors' holds the (device, inode) of every directory on the current
// recursion path, so a symlink pointing back up the tree can't recurse forever.
static void traverse_dir(const char* path, OptionsData *data, const std::vector<std::string>& icon_search_paths,
                         std::vector<std::pair<dev_t, ino_t>> &ancestors) {
    TRACY_ZONE;
    DIR* dir = opendir(path);
    if (dir == nullptr) {
        return;
    }
    auto close_directory = [](DIR *directory) { closedir(directory); };
    std::unique_ptr<DIR, decltype(close_directory)> directory(dir, close_directory);

    struct stat dirStat{};
    if (fstat(dirfd(dir), &dirStat) != 0)
        return;
    const std::pair<dev_t, ino_t> dir_id = {dirStat.st_dev, dirStat.st_ino};
    if (std::find(ancestors.begin(), ancestors.end(), dir_id) != ancestors.end())
        return;
    ancestors.push_back(dir_id);
    struct AncestorPop {
        std::vector<std::pair<dev_t, ino_t>> &v;
        ~AncestorPop() { v.pop_back(); }
    } ancestor_pop{ancestors};

    std::string path_as_string(path);
    std::string theme;
    for (const auto& item : icon_search_paths) {
        if (path_as_string.find(item) == 0) {
            theme = path_as_string.substr(item.size());
            if (theme.empty()) {
                theme = path;
            } else {
                // Remove the first slash
                theme = theme.substr(1);
                // Remove everything after slash
                theme = theme.substr(0, theme.find('/'));
            }
            break;
        }
    }
    unsigned short int current_theme_index  = data->themeIndexOf(theme);
    unsigned short int current_parent_index = data->parentIndexOf(path);

    struct dirent*     entry;
    struct stat        entryStat;
    while ((entry = readdir(dir)) != nullptr) {
        size_t name_len = strlen(entry->d_name);
        if (name_len > 5) {
            if (entry->d_name[name_len - 4] == '.') {
                size_t first  = name_len - 3;
                size_t second = name_len - 2;
                size_t third  = name_len - 1;

                int    svgs   = entry->d_name[first] == 's';
                int    svgv   = entry->d_name[second] == 'v';
                int    svgg   = entry->d_name[third] == 'g';
                int    svgsvg = svgs + svgv + svgg;

                if (svgsvg == 3) {
                    Option option                  = {};
                    option.parentIndexAndExtension = (current_parent_index & 0x3FFF) | (0 << 14);
                    option.themeIndex              = current_theme_index;
                    entry->d_name[name_len - 4]    = '\0';
                    (&data->options[entry->d_name])->push_back(option);
                    continue;
                }

                int pngp   = entry->d_name[first] == 'p';
                int pngv   = entry->d_name[second] == 'n';
                int pngg   = entry->d_name[third] == 'g';
                int pngpng = pngg + pngv + pngp;

                if (pngpng == 3) {
                    Option option                  = {};
                    option.parentIndexAndExtension = (current_parent_index & 0x3FFF) | (1 << 14);
                    option.themeIndex              = current_theme_index;
                    entry->d_name[name_len - 4]    = '\0';
                    (&data->options[entry->d_name])->push_back(option);
                    continue;
                }
            }
        }
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;

        char file[PATH_MAX];
        snprintf(file, PATH_MAX, "%s/%s", path, entry->d_name);
        if (stat(file, &entryStat) == -1)
            continue;
        // stat() follows symlinks, so symlinked directories are handled here too
        if (S_ISDIR(entryStat.st_mode))
            traverse_dir(file, data, icon_search_paths, ancestors);
    }
}

static void generate_data(OptionsData *data, const std::vector<std::string>& icon_search_paths) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto &item : data->options)
        item.second.clear();
    data->options.clear();
    data->parentPaths.clear();
    data->themes.clear();

    struct stat st{};
    for (const auto& search_path : icon_search_paths) {
        if (stat(search_path.c_str(), &st) != 0)
            continue;

        std::vector<std::pair<dev_t, ino_t>> ancestors;
        traverse_dir(search_path.data(), data, icon_search_paths, ancestors);
    }
}

//
//
// IF WM_NAME OR NAME SET ON WINDOW, CHECK THROUGH ALL .DESKTOP FILES FOR MATCH,
// AND USE ICON SPECIFIED or _KDE_NET_WM_DESKTOP_FILE property set or
// _GTK_APPLICATION_ID property set
//
//

static std::string icon_cache_file_path() {
    auto cache_under = [](const std::string &base) {
        std::filesystem::path dir = std::filesystem::path(base) / "mylardesktop";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        return (dir / "icon.cache").string();
    };
    if (const char *xdg = getenv("XDG_CACHE_HOME"); xdg && xdg[0] == '/')
        return cache_under(xdg);
    if (const char *home = getenv("HOME"); home && home[0] == '/')
        return cache_under(std::string(home) + "/.cache");
    return "/var/tmp/winbar_icon.cache";
}

static void save_data(const OptionsData *data) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    std::string icon_cache_path = icon_cache_file_path();
    std::string icon_cache_temp_path = icon_cache_path + ".tmp." + std::to_string(getpid());
    
    std::ofstream cache_file;
    cache_file.open(icon_cache_temp_path, std::ios_base::out | std::ios_base::binary);
    if (!cache_file.is_open())
        throw std::runtime_error("Cannot open temporary icon cache");

    // version (string)
    cache_file << std::to_string(cache_version) << '\0';

#define WRITE_NUM(num) reinterpret_cast<const char*>(&num), sizeof(num)

    // We will use this number when loading, so we can pre-allocate a buffer that
    // will contain every option name We won't need to zero terminate the strings
    // in the buffer since we're going make a string view of the names when we
    // load them.
    unsigned long option_names_buffer_size = 0;
    for (const auto& item : data->options)
        option_names_buffer_size += item.first.size();
    cache_file.write(WRITE_NUM(option_names_buffer_size));

    // We will use this number to pre-allocate a buffer which will store the
    // parentIndexAndExtension and, themeIndex contiguously. We'll access the data
    // via a hash_table (std::unordered_map) which will take a string view and
    // return a Range{int index, int count}, into the pre-allocated buffer.
    unsigned long option_data_buffer_size = 0;
    for (const auto& item : data->options)
        option_data_buffer_size += item.second.size() * (sizeof(Option::parentIndexAndExtension) + sizeof(Option::themeIndex));
    cache_file.write(WRITE_NUM(option_data_buffer_size));

    // parent paths size (int)
    cache_file << std::to_string(data->parentPaths.size()) << '\0';
    for (const auto& item : data->parentPaths) {
        // parent paths (string)
        cache_file << item << '\0';
    }

    // themes paths size (int)
    cache_file << std::to_string(data->themes.size()) << '\0';
    for (const auto& item : data->themes) {
        // parent paths (string)
        cache_file << item << '\0';
    }

    // options size (int)
    cache_file << std::to_string(data->options.size()) << '\0';
    for (const auto& item : data->options) {
        // option name (string)
        cache_file << item.first << '\0';

        // option size (unsigned short int)
        unsigned short int optionsVectorSize = item.second.size();
        cache_file.write(WRITE_NUM(optionsVectorSize));

        for (const auto& option : item.second) {
            // (unsigned short int)
            cache_file.write(WRITE_NUM(option.parentIndexAndExtension));
            //            cache_file << std::to_string(option.parentIndexAndExtension)
            //            << '\0';
            // (char)
            cache_file.write(WRITE_NUM(option.themeIndex));
            //            cache_file << std::to_string(option.themeIndex) << '\0';
        }
    }

    cache_file.close();
    rename(icon_cache_temp_path.data(), icon_cache_path.data());
}

static void load_data() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    std::ifstream cache_file(icon_cache_file_path(), std::ios::binary | std::ios::ate);
    if (!cache_file)
        throw std::runtime_error("Cannot open icon cache");

    auto file_size = cache_file.tellg();
    if (file_size <= 0)
        throw std::runtime_error("Empty icon cache");
    std::vector<char> bytes(static_cast<size_t>(file_size));
    cache_file.seekg(0);
    if (!cache_file.read(bytes.data(), bytes.size()))
        throw std::runtime_error("Cannot read icon cache");

    size_t index = 0;
    auto read_string = [&]() {
        auto begin = bytes.data() + index;
        auto end = static_cast<const char *>(std::memchr(begin, '\0', bytes.size() - index));
        if (!end)
            throw std::runtime_error("Truncated icon cache string");
        index += end - begin + 1;
        return std::string(begin, end - begin);
    };
    auto read_number = [&](auto &number) {
        if (sizeof(number) > bytes.size() - index)
            throw std::runtime_error("Truncated icon cache number");
        std::memcpy(&number, bytes.data() + index, sizeof(number));
        index += sizeof(number);
    };
    auto read_count = [&]() {
        auto text = read_string();
        size_t consumed = 0;
        auto count = std::stoull(text, &consumed);
        if (consumed != text.size() || count > bytes.size())
            throw std::runtime_error("Invalid icon cache count");
        return static_cast<size_t>(count);
    };

    if (read_count() != cache_version)
        throw std::runtime_error("Unsupported icon cache version");

    auto next = std::make_shared<IconCache>();
    unsigned long names_size = 0;
    unsigned long options_size = 0;
    read_number(names_size);
    read_number(options_size);
    if (names_size > bytes.size() || options_size > bytes.size())
        throw std::runtime_error("Invalid icon cache buffer size");
    next->name_buffer.resize(names_size);
    next->option_buffer.resize(options_size);

    auto parents_count = read_count();
    for (size_t i = 0; i < parents_count; ++i)
        next->data.parentPaths.push_back(read_string());
    auto themes_count = read_count();
    for (size_t i = 0; i < themes_count; ++i)
        next->data.themes.push_back(read_string());

    auto entries_count = read_count();
    next->entries.reserve(entries_count);
    size_t name_index = 0;
    size_t option_index = 0;
    bool sorted = true;
    for (size_t i = 0; i < entries_count; ++i) {
        auto name = read_string();
        unsigned short option_count = 0;
        read_number(option_count);
        size_t option_bytes = static_cast<size_t>(option_count) * 3;
        if (name.empty() || name.size() > names_size - name_index ||
            option_bytes > options_size - option_index || option_bytes > bytes.size() - index)
            throw std::runtime_error("Invalid icon cache entry");
        std::memcpy(next->name_buffer.data() + name_index, name.data(), name.size());
        IconEntry entry{
            static_cast<uint32_t>(name_index),
            static_cast<uint32_t>(name.size()),
            static_cast<uint32_t>(option_index),
            static_cast<uint32_t>(option_bytes),
        };
        if (!next->entries.empty()) {
            const auto prev = next->name_of(next->entries.back());
            const auto cur = next->name_of(entry);
            if (cur == prev)
                throw std::runtime_error("Duplicate icon cache entry");
            if (cur < prev)
                sorted = false;
        }
        next->entries.push_back(entry);
        name_index += name.size();

        for (size_t j = 0; j < option_count; ++j) {
            unsigned short parent = 0;
            unsigned char theme = 0;
            read_number(parent);
            read_number(theme);
            if ((size_t) getParentIndex(parent) >= next->data.parentPaths.size() || theme >= next->data.themes.size())
                throw std::runtime_error("Invalid icon cache path index");
            std::memcpy(next->option_buffer.data() + option_index, &parent, sizeof(parent));
            std::memcpy(next->option_buffer.data() + option_index + sizeof(parent), &theme, sizeof(theme));
            option_index += 3;
        }
    }
    if (name_index != names_size || option_index != options_size || index != bytes.size())
        throw std::runtime_error("Invalid icon cache size");
    if (!sorted) {
        std::sort(next->entries.begin(), next->entries.end(),
                  [&](const IconEntry &a, const IconEntry &b) {
                      return next->name_of(a) < next->name_of(b);
                  });
        for (size_t i = 1; i < next->entries.size(); ++i) {
            if (next->name_of(next->entries[i - 1]) == next->name_of(next->entries[i]))
                throw std::runtime_error("Duplicate icon cache entry");
        }
    }

    // Readers retain their snapshot until the lookup finishes.
    std::shared_ptr<const IconCache> ready = std::move(next);
    active_cache.store(std::move(ready));
    icons_loaded = true;
    bytes.clear();
    bytes.shrink_to_fit();
    malloc_trim(0);
}

void update_paths() {
    TRACY_ZONE;
    static std::once_flag paths_initialized;
    std::call_once(paths_initialized, []() {

    auto add_unique = [](std::string dir) {
        while (dir.size() > 1 && dir.back() == '/')
            dir.pop_back();
        if (dir.empty())
            return;
        for (const auto& search_path : icon_search_paths) {
            if (dir == search_path)
                return;
        }
        icon_search_paths.emplace_back(std::move(dir));
    };

    // Setup search paths for icons
    //
    const char* h = getenv("HOME");
    std::string home;
    if (h)
        home = std::string(h);
    add_unique("/usr/share/icons");
    add_unique("/usr/local/share/icons");
    if (!home.empty()) {
        add_unique(home + "/.icons");
        add_unique(home + "/.local/share/icons");
        add_unique(home + "/.local/share/flatpak/exports/share/icons");
        add_unique(home + "/.nix-profile/share/icons");
    }
    add_unique("/var/lib/flatpak/exports/share/icons");
    add_unique("/var/lib/snapd/desktop/icons");
    add_unique("/run/current-system/sw/share/icons");
    const char* d = getenv("XDG_DATA_DIRS");
    std::string dirs;
    if (d)
        dirs = std::string(d);
    if (!dirs.empty()) {
        auto header_stream = std::stringstream{dirs};
        for (std::string dir; std::getline(header_stream, dir, ':');) {
            while (dir.size() > 1 && dir.back() == '/')
                dir.pop_back();
            if (dir.empty() || dir[0] != '/')
                continue;
            if (dir.ends_with("/icons"))
                add_unique(dir);
            else
                add_unique(dir + "/icons");
        }
    }
    add_unique("/usr/share/pixmaps");
    });
}

void generate_cache() {
    TRACY_ZONE;
    std::lock_guard<std::mutex> lock(cache_update_mutex);
    update_paths();
    {
        OptionsData generated;
        generate_data(&generated, icon_search_paths);
        save_data(&generated);
    }
    malloc_trim(0);
}

bool icon_cache_needs_update() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    update_paths();
    std::string path = icon_cache_file_path();

    if (std::filesystem::exists(path)) {
        // If cache version is not the same as modern cache version, icon cache needs update
        std::ifstream cache_file(path, std::ios::binary);
        std::string version;
        if (!std::getline(cache_file, version, '\0') || version != std::to_string(cache_version))
            return true;

        auto cache_time = std::filesystem::last_write_time(path);
        // If any icon folders are newer than cache
        for (auto p : icon_search_paths) {
            if (!std::filesystem::exists(p))
               continue; 
            auto icon_folder_time = std::filesystem::last_write_time(p);
            if (icon_folder_time > cache_time) {
                return true;
            }
        }

        return false;
    }
    
    return true;
}

bool icon_cache_generate() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    try {
        generate_cache();
        return true;
    } catch (const std::exception &error) {
        fprintf(stderr, "Icon cache generation failed: %s\n", error.what());
        return false;
    }
}

bool icon_cache_load() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    std::lock_guard<std::mutex> lock(cache_update_mutex);
    try {
        load_data();
        return true;
    } catch (const std::exception &error) {
        fprintf(stderr, "Icon cache loading failed: %s\n", error.what());
        return false;
    }
}

bool equals_case_insensitive(std::string_view a, std::string_view b) {
    TRACY_ZONE;
    if (a.size() != b.size())
        return false;

    for (size_t i = 0; i < a.size(); ++i) {
        unsigned char ca = static_cast<unsigned char>(a[i]);
        unsigned char cb = static_cast<unsigned char>(b[i]);

        if (std::tolower(ca) != std::tolower(cb))
            return false;
    }

    return true;
}

void search_icons(std::vector<IconTarget>& targets) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto cache = active_cache.load();
    const auto &entries = cache->entries;
    const auto *data = &cache->data;
    const auto *option_buffer = cache->option_buffer.data();
    for (int i = 0; i < (int) targets.size(); ++i) {
        auto             &target = targets[i];
        target.was_searched = true;

        std::string_view target_name = target.name.c_str();
        if (target.name.size() > 2 && target.name[0] == ':' && target.name.find(':', 1) != std::string::npos) {
            int start   = target.name.find(':', 1);
            target_name = std::string_view(target.name.data() + start + 1, target.name.size() - start - 1);
        }

        const IconEntry *matched = cache->find(target_name);
        std::string entry_name = std::string(target_name);

        if (!matched) {
            for (const auto &entry : entries) {
                const auto name = cache->name_of(entry);
                if (equals_case_insensitive(name, target_name)) {
                    matched = &entry;
                    entry_name = std::string(name);
                    break;
                }
            }
        }

        if (!matched) {
            // Could be a path
            if (!target_name.empty() && target_name[0] == '/') {
                std::string path_str(target_name);
                struct stat st{};
                if (stat(path_str.c_str(), &st) == 0 && S_ISREG(st.st_mode) && access(path_str.c_str(), R_OK) == 0) {
                    Candidate candidate;
                    candidate.exact_path = path_str;

                    size_t last_slash = target_name.find_last_of("/");
                    if (last_slash != std::string::npos) {
                        candidate.parent_path = target_name.substr(0, last_slash);
                        size_t last_dot = target_name.find_last_of(".");
                        if (last_dot != std::string::npos && last_dot > last_slash) {
                            candidate.filename = target_name.substr(last_slash + 1, last_dot - last_slash - 1);
                            std::string extension_str = std::string(target_name.substr(last_dot));
                            std::transform(extension_str.begin(), extension_str.end(), extension_str.begin(), ::tolower);
                            if (extension_str == ".svg") {
                                candidate.extension = 0;
                            } else if (extension_str == ".png") {
                                candidate.extension = 1;
                            } else if (extension_str == ".xpm") {
                                candidate.extension = 2;
                            } else {
                                candidate.extension = 1;
                            }
                        } else {
                            candidate.filename = target_name.substr(last_slash + 1);
                            candidate.extension = 1;
                        }
                    }

                    // Set default values for other fields
                    candidate.theme   = "hardcoded";
                    candidate.size    = 48; // Default size
                    candidate.scale   = 1;  // Default scale
                    candidate.context = IconContext::Apps;

                    targets[i].candidates.push_back(candidate);
                }
            }

            continue;
        }
        std::vector<Candidate> candidates;
        for (int j = 0; j < (int) (matched->option_length / 3); ++j) {
            unsigned long      actual_index            = matched->option_start + j * 3;
            unsigned short int parentIndexAndExtension = 0;
            std::memcpy(&parentIndexAndExtension, option_buffer + actual_index, sizeof(unsigned short int));
            unsigned char themeIndex = 0;
            std::memcpy(&themeIndex, option_buffer + actual_index + sizeof(unsigned short int), sizeof(unsigned char));

            Candidate candidate;
            candidate.parent_path = data->parentPaths[getParentIndex(parentIndexAndExtension)];
            candidate.filename    = entry_name;
            candidate.theme       = data->themes[themeIndex];
            candidate.extension   = getExtension(parentIndexAndExtension);
            candidate.context     = IconContext::NotSet;
            // The following is to set the icon 'context' based on the parent_path
            struct ICMap {
                std::string name;
                IconContext context;
            };
            static const std::vector<ICMap> ics = {
                {"/actions", IconContext::Actions},     {"/animations", IconContext::Animations}, {"/apps", IconContext::Apps},       {"/categories", IconContext::Categories},
                {"/devices", IconContext::Devices},     {"/emblems", IconContext::Emblems},       {"/emotes", IconContext::Emotes},   {"/intl", IconContext::Intl},
                {"/mimetypes", IconContext::Mimetypes}, {"/places", IconContext::Places},         {"/status", IconContext::Statuses}, {"/panel", IconContext::Panel}};
            std::string path_copy = candidate.parent_path;
            for (char& t : path_copy)
                t = std::tolower(t);
            for (const auto& item : ics)
                if (path_copy.find(item.name) != std::string::npos)
                    candidate.context = item.context;

            // The following is to determine the size and scale of the icon based on
            // the parent path
            unsigned long startIndex = candidate.parent_path.find(candidate.theme);
            if (startIndex == std::string::npos)
                startIndex = 0;
            startIndex += candidate.theme.size() + 1;

            char buffer[64];
            int  buffer_len = 0;
            bool found_at   = false;
            int  scale      = 0;
            int  size       = 0;

            // Iterate through the characters in the path string
            for (int i = startIndex; i < (int) candidate.parent_path.length(); i++) {
                if (scale != 0 && size != 0)
                    break;

                char c = candidate.parent_path[i];
                if (isdigit(c)) {
                    // Save the digit character to the buffer
                    buffer[buffer_len] = c;
                    buffer_len++;
                } else if (c == '@') {
                    if (buffer_len != 0) {
                        buffer[buffer_len] = '\0';
                        size               = atoi(buffer);
                    }
                    found_at   = true;
                    buffer_len = 0;
                } else if (c == '/' || c == 'x' || c == 'X' || i == (int) candidate.parent_path.length() - 1) {
                    if (found_at && buffer_len != 0) {
                        // Convert the buffer to an integer and save it to the scale
                        // variable
                        buffer[buffer_len] = '\0';
                        scale              = atoi(buffer);
                    } else if (buffer_len != 0) {
                        // Convert the buffer to an integer and save it to the size variable
                        buffer[buffer_len] = '\0';
                        size               = atoi(buffer);
                    }
                    // Reset the buffer and the found_at flag
                    buffer_len = 0;
                    found_at   = false;
                }
            }
            if (found_at && buffer_len != 0) {
                // Convert the buffer to an integer and save it to the scale variable
                buffer[buffer_len] = '\0';
                scale              = atoi(buffer);
            } else if (buffer_len != 0) {
                // Convert the buffer to an integer and save it to the size variable
                buffer[buffer_len] = '\0';
                size               = atoi(buffer);
            }
            candidate.size  = size;
            candidate.scale = scale;
            candidates.push_back(candidate);
        }

        for (const auto& item : candidates)
            targets[i].candidates.push_back(item);
    }
}

static std::string get_current_theme_name() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    struct ThemeWatcher {
        std::mutex  mutex;
        std::string current_theme;
        int         inotify_fd = -1;
        int         wd_config  = -1;
        int         wd_gtk3    = -1;
        bool        initialized = false;

        ~ThemeWatcher() {
            if (inotify_fd != -1)
                close(inotify_fd);
        }

        void ensure_watches(const std::string &home) {
            if (inotify_fd == -1)
                inotify_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
            if (inotify_fd == -1)
                return;
            constexpr uint32_t mask = IN_CLOSE_WRITE | IN_MOVED_TO | IN_CREATE | IN_DELETE | IN_MODIFY;
            if (wd_config == -1)
                wd_config = inotify_add_watch(inotify_fd, (home + "/.config").c_str(), mask);
            if (wd_gtk3 == -1)
                wd_gtk3 = inotify_add_watch(inotify_fd, (home + "/.config/gtk-3.0").c_str(), mask);
        }

        bool poll_changed(const std::string &home) {
            if (inotify_fd == -1)
                return false;
            alignas(inotify_event) char buf[4096];
            bool changed = false;
            for (;;) {
                ssize_t len = read(inotify_fd, buf, sizeof(buf));
                if (len <= 0)
                    break;
                ssize_t offset = 0;
                while (offset < len) {
                    const auto *ev = reinterpret_cast<const inotify_event *>(buf + offset);
                    offset += static_cast<ssize_t>(sizeof(inotify_event) + ev->len);
                    if (ev->mask & IN_Q_OVERFLOW) {
                        changed = true;
                        continue;
                    }
                    if (ev->mask & IN_IGNORED) {
                        if (ev->wd == wd_config) wd_config = -1;
                        if (ev->wd == wd_gtk3)   wd_gtk3 = -1;
                        changed = true;
                        continue;
                    }
                    if (ev->len == 0)
                        continue;
                    std::string_view name(ev->name);
                    if (ev->wd == wd_config) {
                        if (name == "kdeglobals")
                            changed = true;
                        else if (name == "gtk-3.0") {
                            ensure_watches(home);
                            changed = true;
                        }
                    } else if (ev->wd == wd_gtk3 && name == "settings.ini") {
                        changed = true;
                    }
                }
            }
            if (changed)
                ensure_watches(home);
            return changed;
        }
    };
    static ThemeWatcher watcher;

    std::lock_guard<std::mutex> lock(watcher.mutex);
    const char *home_c = getenv("HOME");
    std::string home = home_c ? home_c : "";

    if (watcher.initialized) {
        if (!watcher.poll_changed(home))
            return watcher.current_theme;
    } else {
        if (!home.empty())
            watcher.ensure_watches(home);
        watcher.initialized = true;
    }

    if (home.empty()) {
        watcher.current_theme = "hicolor";
        return watcher.current_theme;
    }

    auto current_desktop = std::getenv("XDG_CURRENT_DESKTOP");
    if (current_desktop != nullptr && strcmp(current_desktop, "KDE") == 0) {
        std::string kde_settings = home + "/.config/kdeglobals";
        std::ifstream in(kde_settings);
        std::string   line;
        const char*   target_title     = "[Icons]";
        const char*   target_child     = "Theme=";
        bool          foundFirstTarget = false;
        while (std::getline(in, line)) {
            if (!foundFirstTarget) {
                if (line.find(target_title) != std::string::npos) {
                    foundFirstTarget = true;
                }
            } else {
                if (line.find(target_child) != std::string::npos) {
                    watcher.current_theme = line.substr(strlen(target_child));
                    return watcher.current_theme;
                }
            }
        }
    }

    std::string gtk_settings_file_path = home + "/.config/gtk-3.0/settings.ini";
    std::ifstream in(gtk_settings_file_path);

    std::string   line;
    const char*   target = "gtk-icon-theme-name=";
    while (std::getline(in, line)) {
        if (line.find(target) != std::string::npos) {
            watcher.current_theme = line.substr(strlen(target));
            return watcher.current_theme;
        }
    }
    watcher.current_theme = "hicolor";
    return watcher.current_theme;
}

static void c3ic_generate_sizes(int target_size, std::vector<int>& target_sizes) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    target_sizes.push_back(8);
    target_sizes.push_back(12);
    target_sizes.push_back(16);
    target_sizes.push_back(18);
    target_sizes.push_back(24);
    target_sizes.push_back(32);
    target_sizes.push_back(42);
    target_sizes.push_back(48);
    target_sizes.push_back(64);
    target_sizes.push_back(84);
    target_sizes.push_back(96);
    target_sizes.push_back(128);
    target_sizes.push_back(192);
    target_sizes.push_back(256);
    target_sizes.push_back(512);

    std::sort(target_sizes.begin(), target_sizes.end(), [target_size](int a, int b) {
        // Prefer higher pixel icons to lower ones
        long absolute_difference_between_a_and_the_target = std::abs(target_size - a);
        bool a_is_too_low                                 = a < target_size;
        long absolute_difference_between_b_and_the_target = std::abs(target_size - b);
        bool b_is_too_low                                 = b < target_size;

        if (a_is_too_low || b_is_too_low) {
            if (a_is_too_low && !b_is_too_low)
                return false;
            if (b_is_too_low && !a_is_too_low)
                return true;
            return absolute_difference_between_a_and_the_target < absolute_difference_between_b_and_the_target;
        }

        return absolute_difference_between_a_and_the_target < absolute_difference_between_b_and_the_target;
    });
}

// We should get rid of this function and be more specific at the calls sites
// with what they need
void pick_best(std::vector<IconTarget>& targets, int target_size) {
    pick_best(targets, target_size, IconContext::Apps);
}

void pick_best(std::vector<IconTarget>& targets, int target_size, IconContext target_context) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto             current_theme = get_current_theme_name();
    std::vector<int> strict_sizes;
    c3ic_generate_sizes(target_size, strict_sizes);
    std::vector<int> large_to_small;
    c3ic_generate_sizes(512, large_to_small);
    for (int ss = 0; ss < (int) targets.size(); ss++) {
        IconTarget*      target              = &targets[ss];
        bool             has_preferred_theme = false;
        std::string_view preferred_theme;
        if (target->name.size() > 2 && target->name[0] == ':' && target->name.find(':', 1) != std::string::npos) {
            has_preferred_theme = true;
            int start           = target->name.find(':', 1);
            preferred_theme     = std::string_view(target->name.data() + 1, start - 1);
        }

        if (!target->name.empty() && target->name[0] == '/') {
            // If the target is just a full path, then just return the full path
            target->best_full_path = target->name;
        } else {
            //assert(target->was_searched);
            for (int i = 0; i < (int) target->candidates.size(); i++) {
                Candidate* candidate                 = &target->candidates[i];
                candidate->is_part_of_current_theme  = current_theme == candidate->theme;
                candidate->is_part_of_target_context = candidate->context == target_context;
                if (has_preferred_theme) {
                    candidate->is_part_of_preferred_theme = candidate->theme == preferred_theme;
                }

                if (candidate->context == IconContext::NotSet)
                    candidate->is_part_of_target_context = false;
                candidate->size_index = strict_sizes.size() + 1;
                for (int size_index = 0; size_index < (int) strict_sizes.size(); size_index++) {
                    if (starts_with(target->name, "steam_icon_")) {
                        if (candidate->size == large_to_small[size_index]) {
                            candidate->size_index = size_index;
                            break;
                        }
                    } else {
                        if (candidate->size == strict_sizes[size_index]) {
                            candidate->size_index = size_index;
                            break;
                        }
                    }
                }
                if (candidate->size == 0 && candidate->extension == 1) {
                    candidate->size_index = strict_sizes.size() + 1;
                }
            }
            // Sort vector based on quality and size, and current theme
            // Set best_full_path equal to best top option
            std::sort(target->candidates.begin(), target->candidates.end(), [current_theme](Candidate lhs, Candidate rhs) {
                if (lhs.is_part_of_preferred_theme == rhs.is_part_of_preferred_theme) {
                    if (lhs.is_part_of_current_theme == rhs.is_part_of_current_theme) {
                        if (lhs.is_part_of_target_context == rhs.is_part_of_target_context) {
                            if (lhs.size_index == rhs.size_index) {
                                if (lhs.extension == rhs.extension) {
                                    return lhs.scale < rhs.scale;
                                } else {
                                    return lhs.extension < rhs.extension;
                                }
                            } else {
                                return lhs.size_index < rhs.size_index;
                            }
                        } else {
                            return lhs.is_part_of_target_context > rhs.is_part_of_target_context;
                        }
                    }
                    return lhs.is_part_of_current_theme > rhs.is_part_of_current_theme;
                }
                return lhs.is_part_of_preferred_theme > rhs.is_part_of_preferred_theme;
            });

            if (!target->candidates.empty())
                target->best_full_path = target->candidates[0].full_path();
        }
    }
}

static std::string strip_icon_image_ext(const std::string& name) {
    TRACY_ZONE;
    if (name.empty() || name.find('/') != std::string::npos)
        return {};
    size_t dot = name.rfind('.');
    if (dot == std::string::npos || dot == 0)
        return {};
    std::string ext = name.substr(dot);
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return std::tolower(c); });
    if (ext == ".png" || ext == ".svg" || ext == ".xpm" || ext == ".ico" ||
        ext == ".webp" || ext == ".jpg" || ext == ".jpeg")
        return name.substr(0, dot);
    return {};
}

std::string one_shot_icon(int size, const std::vector<std::string>& alt_names) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    std::vector<IconTarget> targets;
    auto push_unique = [&targets](const std::string& name) {
        if (name.empty())
            return;
        for (const auto& existing : targets)
            if (existing.name == name)
                return;
        targets.emplace_back(name);
    };
    for (const auto& n : alt_names) {
        push_unique(n);
        if (auto stem = strip_icon_image_ext(n); !stem.empty())
            push_unique(stem);
    }
    search_icons(targets);
    pick_best(targets, size);
    for (auto& t : targets) {
        if (!t.best_full_path.empty()) {
            return t.best_full_path;
        }
    }
    return "";
}

extern std::vector<std::string> all_dirs;

void unload_icons() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    std::lock_guard<std::mutex> lock(cache_update_mutex);
    std::shared_ptr<const IconCache> empty = std::make_shared<IconCache>();
    active_cache.store(std::move(empty));
    all_dirs.clear();
    all_dirs.shrink_to_fit();
    icons_loaded = false;
}

std::string c3ic_fix_desktop_file_icon(const std::string& given_name, const std::string& given_wm_class, const std::string& given_path, const std::string& given_icon) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    // tofix.csv: a header line, then "name,wm_class,path,icon" rows. A row
    // matches if any of name, wm_class or the file name of path match.
    struct TofixRow {
        std::string name;
        std::string wm_class;
        std::string file_name;
        std::string icon;
    };

    auto file_name_of = [](std::string_view path) -> std::string_view {
        auto slash = path.rfind('/');
        return slash == std::string_view::npos ? path : path.substr(slash + 1);
    };

    static const std::vector<TofixRow> rows = [&file_name_of]() {
        std::vector<TofixRow> loaded;
        const char* home_directory = getenv("HOME");
        if (!home_directory)
            return loaded;
        std::string to_fix_path(home_directory);
        to_fix_path += "/.config/winbar/tofix.csv";

        std::ifstream file(to_fix_path);
        if (!file)
            return loaded;

        std::string line;
        std::getline(file, line); // Eat the first line
        while (std::getline(file, line)) {
            std::vector<std::string> fields;
            size_t field_start = 0;
            while (true) {
                auto comma = line.find(',', field_start);
                fields.push_back(line.substr(field_start, comma == std::string::npos ? std::string::npos : comma - field_start));
                if (comma == std::string::npos)
                    break;
                field_start = comma + 1;
            }
            if (fields.size() < 4)
                continue;
            loaded.push_back({
                std::move(fields[0]),
                std::move(fields[1]),
                std::string(file_name_of(fields[2])),
                std::move(fields.back()),
            });
        }
        return loaded;
    }();

    if (rows.empty())
        return given_icon;

    const std::string_view given_file_name = file_name_of(given_path);
    for (const auto &row : rows) {
        if (row.name == given_name || row.wm_class == given_wm_class || row.file_name == given_file_name)
            return row.icon;
    }
    return given_icon;
}

std::string c3ic_fix_wm_class(const std::string& given_wm_class) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    
    if (given_wm_class == "steam")
        return given_wm_class;
    return c3ic_fix_desktop_file_icon(given_wm_class, given_wm_class, given_wm_class, given_wm_class);
}

bool has_options(const std::string& name) {
    TRACY_ZONE;
    auto cache = active_cache.load();
    // Ignore preferred theme tag
    if (name.size() > 2 && name[0] == ':' && name.find(':', 1) != std::string::npos) {
        int              start          = name.find(':', 1);
        std::string_view icon_name_only = std::string_view(name.data() + start + 1, name.size() - start - 1);

        return cache->find(icon_name_only) != nullptr;
    }
    return cache->find(name.c_str()) != nullptr;
}

bool is_case_insensitive_substring(const std::string_view& str_view, const std::string_view& target) {
    return std::search(str_view.begin(), str_view.end(), target.begin(), target.end(), [](char a, char b) { return std::tolower(a) == std::tolower(b); }) != str_view.end();
}

void get_options(std::vector<std::string>& names, const std::string& name, int max) {
    TRACY_ZONE;
    auto cache = active_cache.load();
    std::string_view icon_name_only = name.c_str();
    if (name.size() > 2 && name[0] == ':' && name.find(':', 1) != std::string::npos) {
        int start      = name.find(':', 1);
        icon_name_only = std::string_view(name.data() + start + 1, name.size() - start - 1);
    }
    for (const auto& entry : cache->entries) {
        const auto entry_name = cache->name_of(entry);
        if (is_case_insensitive_substring(entry_name, icon_name_only)) {
            bool only_print = true;
            for (auto c : entry_name) {
                if (!isprint(c))
                    only_print = false;
            }
            if (only_print) {
                names.emplace_back(entry_name);
                if (names.size() > (size_t) max && max != 0)
                    return;
            }
        }
    }
}


std::vector<std::string> all_dirs;

void gen_all_final_dirs() {
    TRACY_ZONE;
    namespace fs = std::filesystem;

    // go through each directory possible, enumerate every dir under it into a vector including root
    for (const auto& rootdir : icon_search_paths) {
        fs::path root(rootdir);

        if (!fs::exists(root))
            continue;

        if (fs::is_directory(root))
            all_dirs.push_back(root.string()); // include the root itself

        for (auto const& entry : fs::recursive_directory_iterator(root)) {
            if (entry.is_directory()) {
                all_dirs.push_back(entry.path().string());
            }
        }
    }
}

Candidate path_to_candidate(std::string path) {
    TRACY_ZONE;
    Candidate can;
    // Set default values for icons that are loose or in the root folder and not attached to a theme by default
    can.theme = "hardcoded";
    can.size = 48; // Default size
    can.scale = 1; // Default scale
    can.context = IconContext::Apps;

    std::string under = path;
    for (char &t: under)
        t = std::tolower(t);

    { // Context
        struct ICMap {
            std::string name;
            IconContext context;
        };
        std::vector<ICMap> ics = {{"/actions",    IconContext::Actions},
                                  {"/animations", IconContext::Animations},
                                  {"/apps",       IconContext::Apps},
                                  {"/categories", IconContext::Categories},
                                  {"/devices",    IconContext::Devices},
                                  {"/emblems",    IconContext::Emblems},
                                  {"/emotes",     IconContext::Emotes},
                                  {"/intl",       IconContext::Intl},
                                  {"/mimetypes",  IconContext::Mimetypes},
                                  {"/places",     IconContext::Places},
                                  {"/status",     IconContext::Statuses},
                                  {"/panel",      IconContext::Panel}};
        for (const auto &item: ics)
            if (under.find(item.name) != std::string::npos)
                can.context = item.context;
    }
    { // Extension
        if (under.find(".svg") != std::string::npos) {
            can.extension = 0;
        }
        if (under.find(".png") != std::string::npos) {
            can.extension = 1;
        }
        if (under.find(".xpm") != std::string::npos) {
            can.extension = 2;
        }
    }
    {
        size_t last_slash = path.find_last_of("/");
        if (last_slash != std::string::npos) {
            can.parent_path = path.substr(0, last_slash);

            // Extract filename
            size_t last_dot = path.find_last_of(".");
            if (last_dot != std::string::npos) {
                can.filename = path.substr(last_slash + 1, last_dot - last_slash - 1);
            }
        }
    }
    { // Theme
        for (auto f : icon_search_paths) {
            if (path.find(f) != std::string::npos) {
                auto s = path.substr(f.size() + 1);
                auto l = s.find("/");
                if (l != std::string::npos) {
                    can.theme = s.substr(0, l);

                    // extract size and scale from s if possible
                    char buffer[64];
                    int buffer_len = 0;
                    bool found_at = false;
                    int scale = 0;
                    int size = 0;

                    // Iterate through the characters in the path string
                    for (int i = 0; i < (int) can.parent_path.length(); i++) {
                        if (scale != 0 && size != 0)
                            break;

                        char c = can.parent_path[i];
                        if (isdigit(c)) {
                            // Save the digit character to the buffer
                            buffer[buffer_len] = c;
                            buffer_len++;
                        } else if (c == '@') {
                            if (buffer_len != 0) {
                                buffer[buffer_len] = '\0';
                                size = atoi(buffer);
                            }
                            found_at = true;
                            buffer_len = 0;
                        } else if (c == '/' || c == 'x' || c == 'X' || i == (int) can.parent_path.length() - 1) {
                            if (found_at && buffer_len != 0) {
                                // Convert the buffer to an integer and save it to the scale variable
                                buffer[buffer_len] = '\0';
                                scale = atoi(buffer);
                            } else if (buffer_len != 0) {
                                // Convert the buffer to an integer and save it to the size variable
                                buffer[buffer_len] = '\0';
                                size = atoi(buffer);
                            }
                            // Reset the buffer and the found_at flag
                            buffer_len = 0;
                            found_at = false;
                        }
                    }
                    if (found_at && buffer_len != 0) {
                        // Convert the buffer to an integer and save it to the scale variable
                        buffer[buffer_len] = '\0';
                        scale = atoi(buffer);
                    } else if (buffer_len != 0) {
                        // Convert the buffer to an integer and save it to the size variable
                        buffer[buffer_len] = '\0';
                        size = atoi(buffer);
                    }
                    can.size = size;
                    can.scale = scale;
                }

                // It's not visible here, but the case Where the icon is at the root path is being attended to here
                // as by default, We set the theme as hardcoded for that and sane defaults for the other aspects of the icon
            }
        }
    }

    return can;
}

std::string single_shot_icon_live(std::string icon, int size) {
    icon = c3ic_fix_wm_class(icon);
    static std::mutex live_cache_mutex;
    static std::unordered_map<std::string, std::string> live_cache;
    const std::string cache_key = icon + "#" + std::to_string(size);
    {
        std::lock_guard<std::mutex> lock(live_cache_mutex);
        if (auto it = live_cache.find(cache_key); it != live_cache.end())
            return it->second;
    }

    {
#ifdef TRACY_ENABLE
        ZoneScopedN("single_shot one time cost");
#endif
        if (icon_search_paths.empty())
            update_paths();

        // One time cost (heavy)
        if (all_dirs.empty())
            gen_all_final_dirs();
    }

    std::vector<std::string> possible_dirs;
    {
#ifdef TRACY_ENABLE
        ZoneScopedN("single_shot possible");
#endif
        for (const auto &s : all_dirs) {
            std::string base = s + "/" + icon;
            std::string svg = base + ".svg";
            if (access(svg.c_str(), F_OK) == 0) {
                possible_dirs.push_back(std::move(svg));
            }
            std::string png = base + ".png";
            if (access(png.c_str(), F_OK) == 0) {
                possible_dirs.push_back(std::move(png));
            }
            std::string xpm = base + ".xpm";
            if (access(xpm.c_str(), F_OK) == 0) {
                possible_dirs.push_back(std::move(xpm));
            }
        }
    }

    std::vector<IconTarget> targets;
    targets.push_back(IconTarget(icon));
    {
#ifdef TRACY_ENABLE
        ZoneScopedN("single_shot gen canidates");
#endif
        for (const auto &s : possible_dirs) {
            targets[0].candidates.push_back(path_to_candidate(s));
        }
        pick_best(targets, size);
    }
    {
        std::lock_guard<std::mutex> lock(live_cache_mutex);
        if (live_cache.size() >= 1024)
            live_cache.clear();
        live_cache.emplace(cache_key, targets[0].best_full_path);
    }
    return targets[0].best_full_path;
}
