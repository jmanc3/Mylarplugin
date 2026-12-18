#ifndef hypriso_h_INCLUDED
#define hypriso_h_INCLUDED

#ifdef AS_SHARED_OBJECT
struct Bounds {
    double x = 0;
    double y = 0;
    double w = 0;
    double h = 0;
    
    Bounds scale(double amount) {
        this->x *= amount;
        this->y *= amount;
        this->w *= amount;
        this->h *= amount;
        return *this;
    }
};
#else
#include "container.h"
#endif

#include "spring.h"
#include "polling_thread.h"

#include <ranges>
#include <string>
#include <vector>
#include <chrono>
#include <functional>
#include <regex>
#include <thread>
#include <mutex>
#include <atomic>
#include <hyprutils/signal/Signal.hpp>

#include <cairo/cairo.h>
#include <cmath>

#ifdef TRACY_ENABLE
#include "tracy/Tracy.hpp"
#endif

struct lua_State;
using PLUGIN_LUA_FN    = int (*)(lua_State* L);

static int titlebar_h = 28;
//static std::string mylar_font = "Noto Sans";
//static std::string mylar_font = "SF Pro Rounded";
//static std::string mylar_font = "Segoe UI Variable";
//static std::string icon_font = "Segoe MDL2 Assets Mod";
static std::string icon_font = "Mylar Icons";
static long minimize_anim_time = 100;

struct wl_event_source;

struct MylarMonitorRule {
    std::string from;
    std::string to;
    bool disabled = false;
    bool mirrors = false;
};

struct MylarMonitor {
    // Mirrors the Hyprland Lua monitor rule fields.
    std::string output;
    bool        disabled  = false;
    std::string mode      = "preferred";
    std::string scale     = "auto";
    int         transform = 0;
    std::string position  = "auto";
    std::string mirror;
    int         bitdepth = 8;
    std::string cm       = "srgb";
    std::string sdr_eotf = "default";
    int         vrr      = 0;
    std::string icc;
    int         reserved_area       = 0;
    int         supports_wide_color = 0;
    int         supports_hdr        = 0;
    float       sdrbrightness       = 1.0f;
    float       sdrsaturation       = 1.0f;
    float       sdr_min_luminance   = 0.2f;
    int         sdr_max_luminance   = 80;
    float       min_luminance       = -1.0f;
    int         max_luminance       = -1;
    int         max_avg_luminance   = -1;

    bool operator==(const MylarMonitor&) const = default;
};

// Outputs of Hyprland running nested in another compositor (wayland or x11
// backend). Their number suffix changes between runs.
inline bool is_nested_output(const std::string &name) {
    return name.starts_with("WAYLAND-") || name.starts_with("X11-");
}

struct SWorkspaceTiling {
    // Hyprland config selector, never the plugin's session-local unique_id.
    std::string workspace;
    bool is_tiling = false;
};

// A shortcut the user changed away from its default. Empty keys means unbound.
struct SShortcutOverride {
    std::string id;
    std::string keys;
};

// A user made shortcut that runs a command.
struct SCustomShortcut {
    std::string name;
    std::string command;
    std::string keys; // Empty means unbound
};

// A command run when the plugin starts, or only when a new Hyprland session starts.
struct SAutostart {
    std::string when = "Session start"; // "Session start" or "Plugin start"
    std::string command;
};

// One xkb layout, the first one in the list is the default.
struct SKeyboardLayout {
    std::string layout;
    std::string variant;
};

struct ConfigSettings {
    int version = 2;
    std::string touchpad_acceleration_curve = "Adaptive";
    std::string primary_mouse_button = "Left";
    float touchpad_speed = .5; // saved as "cursor_speed" for older configs
    float mouse_speed = .5;
    bool natural_scrolling_mouse = false;
    bool natural_scrolling_touchpad = false;
    bool touchpad_disable_while_typing = true;
    int repeat_rate = 50;
    int repeat_delay = 200;
    bool meter_animations = false;
    bool prefer_pipewire_audio_backend = false;
    bool show_docks = true;
    bool battery_history_enabled = true;
    bool dock_current_workspace_only = true;
    bool dock_merge_windows = true;
    // Bubbly (Windows 7), Bubbly flat, or Default.
    std::string dock_style = "Default";
    // Dock icons bounce down when their window minimizes and up when it restores.
    bool dock_bounce_animation = true;
    // With labels showing, every dock button gets the same width instead of
    // fitting its title (winbar's label_uniform_size).
    bool dock_label_same_width = true;
    bool draw_wallpaper = true;
    // Fill, Fit, Stretch, Center, Tile or Custom (see wallpaper_layout.h).
    std::string wallpaper_scaling = "Fill";
    float wallpaper_zoom = 1.0;
    float wallpaper_center_x = .5;
    float wallpaper_center_y = .5;
    // Lay the shared wallpaper out once across all monitors that use it.
    bool wallpaper_span = false;
    // Monitors with their own wallpaper settings (see wallpaper_layout.h).
    std::string wallpaper_monitors = "";
    // SDDM login screen settings.
    std::string sddm_wallpaper_mode = "Display"; // "Display", "Custom", or "Theme default"
    std::string sddm_wallpaper_monitor = "";     // monitor name when mode is "Display" (empty = primary)
    std::string sddm_scale = "auto";             // "auto" (from Display) or scale factor like "1.0", "1.5"
    bool dark_theme = false;
    std::string cursor_theme = "rose-pine-hyprcursor";
    bool xwayland_force_zero_scaling = true;
    bool clock_24h = false;
    bool hotcorners = true;
    bool app_switcher_current_workspace_only = false;
    bool dynamic_workspaces = true;
    int fixed_workspace_count = 4;
    bool workspaces_span_monitors = false;
    bool resize_at_screen_edges = true;
    // Skip our titlebar on windows that asked (xdg-decoration / KDE server-decoration) to draw their own.
    bool respect_csd_requests = false;
    bool desktop_icons = true;
    int desktop_vertical_override = 1; // -1: Hyprland config, 0: horizontal, 1: vertical
    std::string desktop_sort_by = "name";
    bool desktop_sort_ascending = true;
    std::string desktop_folder = "~/Desktop";
    std::string overview_layout_type = "Grid";
    std::string font = "Segoe UI Variable, Cantarell, Adwaita Sans, Ubuntu, Roboto, Liberation Sans, Noto Sans";
    // Draw each font suggestion in the font it names (off: use the UI font, which is faster).
    bool font_suggestions_in_own_font = true;
    // List applications in the applications menu whose .desktop file keeps
    // them to other desktops (OnlyShowIn / NotShowIn), such as GNOME's or KDE's.
    bool applications_show_other_desktops = false;

    bool is_tiling = false;
    // Scope of explicit toggle changes; new workspaces use their own default.
    bool tile_all_workspaces = false;
    bool new_workspace_is_tiling = false;
    bool active_window_border_hint = true;
    int tiling_window_gap = 8;
    // Master or Scrolling.
    std::string tiling_layout = "Master";
    // Night light colour temperature and schedule settings.
    std::string nightlight_mode = "Always off";
    int nightlight_day_temperature = 6500;
    int nightlight_temperature = 5000;
    int nightlight_morning_start = 6 * 60;
    int nightlight_evening_start = 18 * 60;
    int nightlight_transition_minutes = 30;
    // Hyprland decoration:blur settings.
    bool blur_enabled = true;
    std::string blur_variant = "kawase";
    int blur_size = 4;
    int blur_passes = 2;
    float blur_noise = 0.0117f;
    float blur_contrast = 0.8916f;
    float blur_brightness = 1.0f;
    float blur_vibrancy = 0.1696f;
    float blur_vibrancy_darkness = 0.0f;
    bool blur_ignore_opacity = true;
    bool blur_xray = false;
    bool blur_popups = false;
    bool blur_special = false;
    std::vector<SWorkspaceTiling> workspace_tiling;
    std::vector<SShortcutOverride> shortcuts;
    std::vector<SCustomShortcut> custom_shortcuts;
    std::vector<SAutostart> autostart;
    std::vector<SKeyboardLayout> keyboard_layouts;

    std::vector<MylarMonitor> monitors;
};

extern ConfigSettings *set;

// How far a window's decorations (titlebar, border, shadow, ...) stick out of its main surface.
struct Extents {
    double left = 0;
    double top = 0;
    double right = 0;
    double bottom = 0;
};

struct SurfacePassInfo {
    double pos_x;
    double pos_y;
    double local_pos_x;
    double local_pos_y;
    double w;
    double h;
    double cbx;
    double cby;
    double cbw;
    double cbh;
};

enum struct STAGE : uint8_t {
    RENDER_PRE = 0,        /* Before binding the gl context */
    RENDER_BEGIN,          /* Just when the rendering begins, nothing has been rendered yet. Damage, current render data in opengl valid. */
    RENDER_POST_WALLPAPER, /* After background layer, but before bottom and overlay layers */
    RENDER_PRE_WINDOWS,    /* Pre windows, post bottom and overlay layers */
    RENDER_POST_WINDOWS,   /* Post windows, pre top/overlay layers, etc */
    RENDER_LAST_MOMENT,    /* Last moment to render with the gl context */
    RENDER_POST,           /* After rendering is finished, gl context not available anymore */
    RENDER_POST_MIRROR,    /* After rendering a mirror */
    RENDER_PRE_WINDOW,     /* Before rendering a window (any pass) Note some windows (e.g. tiled) may have 2 passes (main & popup) */
    RENDER_POST_WINDOW,    /* After rendering a window (any pass) */
    RENDER_PRE_CURSOR,
    RENDER_POST_CURSOR,
};

enum class SnapPosition {
  NONE,
  MAX,
  LEFT,
  RIGHT,
  TOP_LEFT,
  TOP_RIGHT,
  BOTTOM_RIGHT,
  BOTTOM_LEFT
};

enum class RESIZE_TYPE {
  NONE,
  TOP,
  RIGHT,
  BOTTOM,
  LEFT,
  TOP_RIGHT,
  TOP_LEFT,
  BOTTOM_LEFT,
  BOTTOM_RIGHT,
};

static bool parse_hex(std::string hex, double *a, double *r, double *g, double *b) {
    while (hex[0] == '#') { // remove leading pound sign
        hex.erase(0, 1);
    }
    std::regex pattern("([0-9a-fA-F]{2})([0-9a-fA-F]{2})([0-9a-fA-F]{2})([0-9a-fA-F]{2})");
    
    std::smatch match;
    if (std::regex_match(hex, match, pattern)) {
        double t_a = std::stoul(match[4].str(), nullptr, 16);
        double t_r = std::stoul(match[1].str(), nullptr, 16);
        double t_g = std::stoul(match[2].str(), nullptr, 16);
        double t_b = std::stoul(match[3].str(), nullptr, 16);
        
        *a = t_a / 255;
        *r = t_r / 255;
        *g = t_g / 255;
        *b = t_b / 255;
        return true;
    }
    
    return false;
}

struct RGBA {
    double r, g, b, a;
    
    RGBA(float r, float g, float b, float a) : r(r), g(g), b(b), a(a) {
        
    }

    RGBA(std::string hex) {
        parse_hex(hex, &this->a, &this->r, &this->g, &this->b);
    }

    RGBA () {
        
    }

    bool operator==(const RGBA& other) const {
        constexpr double eps = 1e-9;
        return std::fabs(r - other.r) < eps &&
               std::fabs(g - other.g) < eps &&
               std::fabs(b - other.b) < eps &&
               std::fabs(a - other.a) < eps;
    }

    bool operator!=(const RGBA& other) const {
        return !(*this == other);
    }
};

struct Timer {
    wl_event_source *source = nullptr;
    std::function<void(Timer *)> func = nullptr;
    void *data = nullptr;
    bool keep_running = false;
    float delay = 0;
};

struct TextureInfo {
    int id = -1;
    int w = 0;
    int h = 0;

    std::string cached_text;
    RGBA cached_color;
    
    long last_reattempt_time = 0;
    int reattempts_count = 0;
    int cached_h = 0;
};

struct ThinClient {
    int id; // unique id which maps to a hyprland window

    int initial_x = 0; // before drag start
    int initial_y = 0; // before drag start

    bool snapped = false;
    SnapPosition snap_type = SnapPosition::NONE;
    Bounds pre_snap_bounds;
    float drag_initial_mouse_percentage = 0;

    bool resizing = false;
    int resize_type = 0;
    Bounds initial_win_box;

    std::string uuid;

    ThinClient(int _id) : id(_id) {}
};

struct ThinMonitor {
    int id; // unique id which maps to a hyprland monitor

    ThinMonitor(int _id) : id(_id) {}
};

struct SleptWindow {
    int cid;
    int pid;
    long time_slept;
    int monitor_id;
    bool is_fullscreen = false;
    bool is_fake_fullscreen = false;

    SleptWindow(int cid, int pid);
};

extern std::vector<SleptWindow> slept_windows;

struct HyprIso {
    bool no_render = false;

    bool dragging = false;
    int dragging_id = -1;
    long drag_stop_time = 0;
    Bounds drag_initial_mouse_pos;
    Bounds drag_initial_window_pos;

    std::string last_cursor_set = "";
    
    bool resizing = false;
    int resizing_id = false;

    bool whitelist_on = false;
    bool input_bypass_whitelist = false;
    std::vector<int> render_whitelist;
    std::vector<Hyprutils::Signal::CHyprSignalListener> eventListeners;

    float get_varfloat(std::string target, float default_float = 1.0);    
    RGBA get_varcolor(std::string target, RGBA default_color = {1.0, 0.0, 1.0, 1.0});
    int get_varint(std::string target, int default_int = 0);
    std::string get_varstring(std::string target, std::string default_string);

    Bounds getTexBox(int id);

    void create_config_variables();
    void overwrite_animation_speed(float speed);    
    
    // The main workhorse of the program which pumps events from hyprland to mylar
    bool early_render_initialized = false;
    void init_early_render();
    void create_hooks();
    void create_callbacks();

    uint32_t keycode_to_keysym(int keycode);
    std::string keycode_to_key_name(int keycode);
    // Index into the kb_layout list of the layout in use, -1 when unknown.
    int active_keyboard_layout_index();
    
    bool session_active();

    // So things can be cleaned
    void end(); 
    
    std::function<void(int id)> on_workspace_change = nullptr;
    std::function<void()> on_workspace_windows_change = nullptr;
    
    std::function<bool(int id, float x, float y)> on_mouse_move = nullptr;

    std::function<bool(int id, int button, int state, float x, float y)> on_mouse_press = nullptr;

    std::function<bool(int id, int source, int axis, int direction, double delta, int discrete, bool mouse)> on_scrolled = nullptr;

    std::function<bool(int id, int key, int state, bool update_mods)> on_key_press = nullptr;
    
    std::function<void(int id)> on_window_open = nullptr;
    
    std::function<void(int id)> on_window_closed = nullptr;

    // An X11 window's hints changed after it opened so that it now wants (or no longer wants) a titlebar.
    std::function<void(int id)> on_x11_hints_changed = nullptr;
    
    std::function<void(int id)> on_title_change = nullptr;

    std::function<void()> on_layer_change = nullptr;

    // Monitor geometry changed (scale, mode, position, enable/disable)
    std::function<void()> on_monitor_layout_change = nullptr;

    std::function<void(int id)> on_monitor_open = nullptr;
    
    std::function<void(int id)> on_monitor_closed = nullptr;

    std::function<void(int id)> on_layer_open = nullptr;
    
    std::function<void(int id)> on_layer_closed = nullptr;
    
    std::function<void(int id, int parent_id, bool owner_is_window)> on_popup_open = nullptr;
    
    std::function<void(int id)> on_popup_closed = nullptr;
     
    std::function<void(int id)> on_activated = nullptr;

    std::function<void()> on_config_generated = nullptr;

    std::function<void(std::string name, int monitor, int w, float a, int deco_offset_x, int deco_offset_y)> on_draw_decos = nullptr;
    
    std::function<void(int id, int stage)> on_render = nullptr;

    std::function<bool(int id)> is_snapped = nullptr;

    std::function<void(int id)> on_drag_start_requested = nullptr;
    std::function<void(int id, RESIZE_TYPE type)> on_resize_start_requested = nullptr;
    std::function<void(int id)> on_resize_ended = nullptr;
    std::function<void(int id)> on_tiled_drag_started = nullptr;
    std::function<void()> on_tiled_drag_motion = nullptr;
    std::function<void(int id, bool dropped)> on_tiled_drag_ended = nullptr;
    std::function<void()> on_drag_or_resize_cancel_requested = nullptr;
    std::function<bool()> can_accept_desktop_drop = nullptr;
    std::function<void(const std::vector<std::string>& paths, float x, float y)> on_desktop_files_dropped = nullptr;
    std::function<void(const std::string& mime, const std::string& data, const std::string& suggested_name, float x, float y)> on_desktop_image_dropped = nullptr;
    std::function<void(const std::vector<std::string>& uris, float x, float y)> on_desktop_uris_dropped = nullptr;

    std::function<void()> on_config_reload = nullptr;
    void reload();

    std::function<void(int cid, int want)> on_requests_max_or_min = nullptr;

    void add_hyprctl_dispatcher(const std::string& command, PLUGIN_LUA_FN func);

    //std::vector<ThinClient *> windows;
    //std::vector<ThinMonitor *> monitors;

    void save_position_info(int cid);
    
    bool wants_titlebar(int id);
    void reserve_titlebar(int id, int size);

    float get_rounding(int id);
    RGBA get_shadow_color(int id);

    int get_pid(int client);

    std::string class_name(int id);
    // Returns an owned surface, or nullptr when no X11 window icon is available.
    cairo_surface_t* get_icon_on_window(int id, int size);
    std::string title_name(int id);
    std::string monitor_name(int id);

    std::vector<MylarMonitorRule> all_monitors();
    
    void set_corner_rendering_mask_for_window(int id, int mask);
    
    void move(int id, int x, int y);
    // Geometry changes preserve workspace ownership. Only interactive drags
    // opt into following the destination monitor's active workspace.
    // notify_effects feeds the previous/current geometry to the window effects
    // controller so effects like wobble see plugin-driven moves.
    void move_resize(int id, int x, int y, int w, int h, bool instant = true, bool follow_monitor = false, bool notify_effects = false);
    void move_resize(int id, Bounds b, bool instant = true, bool follow_monitor = false, bool notify_effects = false);
    // Sends the client a configure for its target size even if Hyprland thinks it already has it.
    void force_send_window_size(int id);

    float fps(int monitor_id);
    
    int monitor_from_cursor();
    
    bool requested_client_side_decorations(int cid);

    void send_key(uint32_t key);

    bool being_animated(int cid);

    Bounds floating_offset(int id);
    Bounds workspace_offset(int id);
    Bounds workspace_offset_space_id(int id);
    
    Bounds min_size(int id);
    bool is_x11(int cid);
    int steam_id(int cid);
    bool is_fullscreen(int id);
    void set_fullscreen(int id, bool state);
    bool is_opaque(int id);
    bool has_decorations(int id);
    void remove_decorations(int id);
    
    void bring_to_front(int id, bool focus = true);
    void set_hidden(int id, bool state, bool animate_to_dock = false);
    
    int active_window();
    bool has_focus(int client);
    bool is_cursor_showing();
    bool has_top_or_overlay_layer_at_cursor();
    void all_lose_focus();
    void all_gain_focus();

    bool is_mapped(int id);
    bool is_hidden(int id);
    // A Wayland drag-and-drop (e.g. a file being dragged) is in progress.
    bool dnd_active();
    // Keep this window focused (and on top) until the current drag-and-drop
    // ends, instead of focus following the cursor over other windows.
    void hold_focus_during_dnd(int id);
    bool resizable(int id);
    // False for X11 windows that can't move or resize (fixed size hints, Motif, splash/dock types).
    bool can_maximize(int id);
    
    void set_float_state(int id, bool should_float);

    bool alt_tabbable(int id);

    void should_round(int id, bool state);

    void damage_entire(int monitor);
    void damage_box(Bounds b);
    bool damage_intersects(int monitor, Bounds render_box);
    bool damage_contained_in(int monitor, Bounds render_box);
    double last_render_ms(int monitor);

    void screenshot_all();
    void screenshot(int id);
    bool has_thumbnail(int id);
    bool is_thumb_dirty(int id);
    bool screenshot_deco(int id);
    bool has_deco_thumbnail(int id);
    bool is_deco_dirty(int id);
    void settle_focus_decorations(int id);
    bool rendering_snapshot();
    bool is_session_locked();
    // True while a window is rendered with its decorations into a snapshot
    // framebuffer at its resting position (no workspace/floating offsets).
    bool capturing_decos();
    bool capturing_wallpaper();
    void set_animate_to_dock(int id, bool state);
    void screenshot_min(int id);
    bool has_min_thumbnail(int id);
    bool is_min_dirty(int id);
    void screenshot_space(int mon, int id);
    void screenshot_wallpaper(int mon);
    bool has_wallpaper_thumbnail(int mon);
    
    void screenshot_monitor(int mon);
    // The PNG is written on a worker thread; on_saved (if any) runs on that thread once it is on disk.
    void save_monitor_to_png(int mon, std::string output_path, Bounds region = Bounds(), std::function<void()> on_saved = nullptr);
    RGBA colorpick_monitor(int mon, Bounds mouse);
    
    void save_window_to_png(int cid, bool decorations, std::string output_path);

    Bounds thumbnail_size(int id);
    Bounds deco_thumbnail_desktop_bounds(int id, const Bounds &fallback);
    Bounds thumbnail_size_deco(int id);

    void draw_thumbnail(int id, Bounds b, int rounding = 0, float roundingPower = 2.0f, int cornermask = 0, float alpha = 1.0);
    void draw_deco_thumbnail(int id, Bounds b, int rounding = 0, float roundingPower = 2.0f, int cornermask = 0, float alpha = 1.0f);
    void draw_raw_deco_thumbnail(int id, Bounds b, int rounding = 0, float roundingPower = 2.0f, int cornermask = 0);
    void draw_raw_min_thumbnail(int id, Bounds b, float scalar);
    void draw_workspace(int mon, int id, Bounds b, int rounding = 0, float alpha = 1.0);
    void draw_wallpaper(int mon, Bounds b, int rounding = 0, float alpha = 1.0);
    void draw_monitor(int mon, Bounds b, Bounds uvBounds = Bounds());

    void send_false_position(int x, int y);
    void send_false_click();

    void set_zoom_factor(float amount, bool instant = false);
    int parent(int id);

    void logout();
    void dispatch(std::string command, std::string args);

    void show_desktop();
    void hide_desktop();
    void restore_focus_after_show_desktop();
    // Conversion failure returns -1, never a valid plugin handle.
    int space_id_to_raw(int space_id);
    int space_raw_to_id(int space_raw);
    void move_to_workspace(int id, int workspace, bool follow = true);
    void move_to_workspace(int workspace, bool follow = true);
    void move_to_workspace_id(int workspace_id);
    void finish_workspace_animations();

    bool is_pinned(int id);
    void pin(int id, bool state);
    
    bool is_fake_fullscreen(int id);
    void fake_fullscreen(int id, bool state);

    SurfacePassInfo pass_info(int cid);

    int window_from_mouse();

    std::vector<int> get_workspace_ids(int monitor);
    std::vector<int> get_workspaces(int monitor);
    
    // Without _id: raw Hyprland workspace number. With _id: plugin handle.
    // Active-workspace queries refer to the normal workspace. Missing = -1.
    int get_active_workspace(int monitor);
    int get_active_workspace_id(int monitor);
    // Compatibility alias for get_client_workspace_id; not the active workspace.
    int get_active_workspace_id_client(int client);
    int get_client_workspace(int client);
    int get_client_workspace_id(int client);
    // True when the client's workspace is currently shown on a monitor. This
    // includes the toggled-on special workspace, unlike get_active_workspace.
    bool is_window_workspace_visible(int client);
    bool is_window_in_magic_workspace(int client);
    bool is_magic_workspace_active(int monitor);
    void enter_magic_workspace(int monitor);
    void send_to_magic_workspace(int client);
    void remove_from_magic_workspace(int client);
    void exit_magic_workspace(int monitor);

    float zoom_progress(int monitor);

    // These take plugin workspace handles, never raw workspace numbers.
    bool is_space_tiling_id(int space);
    void set_space_tiling_id(int space, bool state);
    void apply_tiling_settings();
    void set_new_workspace_tiling(bool state);
    std::function<void(int space, bool state)> on_workspace_tiling_change = nullptr;
    std::function<void(int id)> on_window_workspace_change = nullptr;

    void add_float_rule();
    void overwrite_defaults();

    void simulateMouseMovement();
    bool has_popup_at(int cid, Bounds b);

    void login_animation();
    
    void do_default_drag(int cid);
    void do_default_resize(int cid, RESIZE_TYPE type = RESIZE_TYPE::NONE);
    bool is_floating(int cid);

    bool clip = false;
    Bounds clipbox;

    void generate_mylar_hyprland_config();
    void apply_workspace_settings();
    void apply_cursor_theme();
    // True once Xwayland has finished starting (its window manager is connected).
    bool xwayland_ready();
    // Cursor position in Xwayland's root coordinates.
    bool cursor_in_xwayland_coords(int *x, int *y);
    // Delivers a click (X button 1-3) or scroll (4-7) to a mapped X11 toplevel at a point local to it.
    // Leaves the pointer focus on that window: call refocus_pointer() once Xwayland had time to
    // process the input (it handles the leave right away but queues the buttons).
    bool send_pointer_to_x11_window(uint32_t xid, int local_x, int local_y, int button);
    // Gives the pointer focus back to whatever is under the cursor.
    void refocus_pointer();
};

extern HyprIso *hypriso;

void rect(Bounds box, RGBA color, int conrnermask = 0, float round = 0.0, float roundingPower = 2.0, bool blur = false, float blurA = 1.0);
void border(Bounds box, RGBA color, float size, int cornermask = 0, float round = 0.0, float roundingPower = 2.0, bool blur = false, float blurA = 1.0);
void shadow(Bounds box, RGBA color, float rounding, float roundingPower, float size);
// color is used as-is (rgb + opacity); size is the shadow extent in physical pixels (0 = 12 logical px)
void render_drop_shadow(int mon, float const& a, RGBA color, float ROUNDINGBASE, float ROUNDINGPOWER, Bounds fullBox, float size = 0);
void testDraw();

static long get_current_time_in_ms() {
    using namespace std::chrono;
    milliseconds currentTime = duration_cast<milliseconds>(system_clock::now().time_since_epoch());
    return currentTime.count();
}

// ThinClient props
Bounds bounds(ThinClient *w);
Bounds real_bounds(ThinClient *w);
Bounds bounds_full(ThinClient *w);
std::string class_name(ThinClient *w);
std::string title_name(ThinClient *w);

// ThinMonitor props
Bounds bounds(ThinMonitor *m);
Bounds bounds_reserved(ThinMonitor *m);

Bounds bounds_monitor(int id);
Bounds bounds_reserved_monitor(int id);

Bounds bounds_popup(int id);
// Opacity Hyprland draws the popup at (0..1): while mapped, the fade it renders it with; after it
// unmaps (even once destroyed), its fading snapshot's alpha. 0 when nothing of it is on screen.
float alpha_popup(int id);

Bounds bounds_client(int id);
Bounds bounds_client_final(int id);
Bounds bounds_layer(int id);
bool is_dock_layer(int id);
bool is_notification_layer(int id);
Bounds real_bounds_client(int id);
Bounds bounds_full_client(int id);

// Matches the extents the deco thumbnail (screenshot_deco) was captured with, so bounds_client can be
// offset onto the thumbnail's top left corner.
Extents extents_client(int id);

int current_rendering_monitor();
int current_rendering_window();

float scale(int id);

std::vector<int> get_window_stacking_order();

void notify(std::string text);

void set_window_corner_mask(int id, int cornermask);

void free_text_texture(int id);
TextureInfo gen_text_texture(std::string font, std::string text, float h, RGBA color);
TextureInfo gen_text_texture(std::string font, std::string text, float h, RGBA color, float max_w, float max_h, int alignment = 0);
// Adds ceil(size) transparent pixels on each side; draw at (x - padding, y - padding).
TextureInfo generate_dropshadow_texture(int id, float size, float darken = 1.0);
TextureInfo gen_texture(std::string path, float h, RGBA *dye = nullptr);
TextureInfo gen_texture(cairo_surface_t* surface);
TextureInfo gen_texture_png(std::string path);

void draw_texture(TextureInfo info, int x, int y, float a = 1.0, float clip_w = 0.0);
void draw_texture(TextureInfo info, Bounds b, float a = 1.0, float clip_w = 0.0, float rot = 0.0f);

void setCursorImageUntilUnset(std::string cursor);
void unsetCursorImage(bool force = false);
// While any owner is active, the cursor is shown, no window has pointer focus,
// and key presses not used by a keybind are kept from the focused client. It
// targets windows only; layer surfaces such as the dock keep their input.
void set_input_takeover(const std::string &owner, bool active);
// Re-enters the focused client so it stops repeating keys held right now.
void stop_client_key_repeat();
void set_cursor_hidden_for_desktop_fade(bool hidden);
void set_cursor_hidden_for_screenshot_draw(bool hidden);
void center_cursor_on_monitor(int monitor);

int get_monitor(int client);

void close_window(int id);

Bounds mouse();

void cancel_timer(Timer *timer);
Timer* later(void* data, float time_ms, const std::function<void(Timer*)>& fn);

Timer* later(float time_ms, const std::function<void(Timer*)>& fn);

Timer* later_immediate(const std::function<void(Timer*)>& fn);

void request_refresh();
void request_refresh_only();

void main_thread(std::function<void()> func);

// Runs func on the main thread once calls with the same key stop arriving for
// delay_ms. Safe to call from any thread. Use it for sliders and other rapid
// changes that would otherwise rewrite and reload the Hyprland config per step.
void debounce_main(const std::string &key, float delay_ms, std::function<void()> func);

void load_icon_full_path(cairo_surface_t** surface, std::string path, int target_size);
// Full size, any format stb_image or libwebp reads.
void load_icon_full_path(cairo_surface_t** surface, std::string path);
bool can_load_image_file(const std::string& path);

Bounds lerp(Bounds start, Bounds end, float scalar);

float pull(std::vector<float>& fls, float scalar);

void animate(float *value, float target, float time_ms, std::shared_ptr<bool> lifetime, std::function<void(bool)> on_completion = nullptr, std::function<float(float)> lerp_func = nullptr, float delay = 0.0);
void spring_animate(float *value, float target, float time_ms, std::shared_ptr<bool> lifetime, std::function<void(bool)> on_completion = nullptr,
                    std::function<float(float)> on_update_lerp = nullptr);
void spring_animate(float *value, float target, SpringParams params, std::shared_ptr<bool> lifetime, std::function<void(bool)> on_completion = nullptr,
                    std::function<float(float)> on_update_lerp = nullptr);
bool is_being_animating(float *value);
bool is_being_animating_to(float *value, float target);

TextureInfo gen_gradient_texture(RGBA center, RGBA edge, float wh);

struct MatteCommands {
    int type = 0; // 1 border, 2 rect
    Bounds bounds;
    float roundness = 0.0;
    int thickness = 1.0;
    bool invert = false;
};

TextureInfo create_texture(int w, int h);
void draw_to_texture(TextureInfo info, std::function<void()> func);

void draw_texture_matted(TextureInfo info, int x, int y, const std::vector<MatteCommands>& commands, float alpha = 1.0);

void draw_colored_circ(float x, float y, float r, RGBA col, float edge, float fill = 1.0);

struct PF {
    int fd;
    int mask = 0;
    void *data = nullptr;
    std::function<void (PF *)> func = nullptr;
    bool remove = false;
    bool is_file_watcher = false;
    wl_event_source *source = nullptr;
    std::string name;
};

enum class FileWatchUpdate {
    UPDATED,
    REMOVED,
    OTHER
};

int watch_file(const std::string& path, const std::function<void(FileWatchUpdate, int)>& on_update);
void remove_watch(int watch_descriptor);

// On main thread loop
bool poll_descriptor(int fd, std::function<void (PF *)> func, void *data, std::string name);
// Stops polling `fd` (registered with poll_descriptor) without closing it.
void remove_polled_descriptor(int fd);

void make_gesture(int fingerCount, int direction, uint32_t modMask, float deltaScale, bool disableInhibit, std::function<void (Bounds delta)> start, std::function<void (Bounds delta)> update, std::function<void ()> end);

void gestures_reset();

void monitor_rule_mirror_from_to_toggle(std::string from, std::string to);
void monitor_rule_disable_toggle(std::string from, std::string to);

// How the output `to` is used next to `from` in the saved monitor rules.
// Main thread only.
enum MonitorProjectionMode {
    MONITOR_PROJECTION_EXTEND = 0, // Its own part of the desktop
    MONITOR_PROJECTION_MIRROR = 1, // Shows the same picture as `from`
    MONITOR_PROJECTION_OFF    = 2, // Disabled
};
int monitor_projection_mode(std::string from, std::string to);
void monitor_set_projection_mode(std::string from, std::string to, int mode);

// Applies (or resets) the night light colour transform matrix on all monitors.
// Main thread only.
void set_nightlight_ctm(bool enabled, int kelvin);
bool nightlight_ctm_active();

bool is_slept(int cid);

void set_api(void *api);

std::string hyprland_instance_name();
std::string last_hyprland_instance_name();

void draw_silk_waves(int monitor, Bounds box, float alpha, float glitter_amount, bool show_wave_spline);
void reset_silk_waves();
void cleanup_silk_waves();

#endif // hypriso_h_INCLUDED
