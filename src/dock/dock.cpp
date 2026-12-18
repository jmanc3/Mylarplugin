#include "plugin_lifetime.h"
#include "tracy_helper.h"
#include <ranges>
#include "dock/dock.h"

#include "dock/dock_applications.h"
#include "dock/dock_battery.h"
#include "dock/dock_bluetooth.h"
#include "dock/dock_brightness.h"
#include "dock/dock_extra.h"
#include "dock/dock_notifications.h"
#include "dock/dock_tiling.h"
#include "dock/dock_ui.h"
#include "dock/dock_volume.h"
#include "dock/dock_wifi.h"

#include "pango_font_cache.h"

#include "container.h"
#include "events.h"
#include "heart.h"
#include "dock_thumbnails.h"

#include "client/raw_windowing.h"
#include "client/windowing.h"
#include "overview.h"
#include "process.hpp"
#include "hypriso.h"
#include "icons.h"
#include "popup.h"
#include "titlebar.h"
#include "edit_pin.h"
#include "audio.h"
#include "components.h"
#include "hsluv.h"
#include "settings.h"
#include "text_editor.h"
#include "simple_dbus.h"

#include "process.hpp"
#include "show_desktop.h"
#include "datetime.h"
#include <algorithm>
#include <cairo.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <ctime>
#include <iomanip>
#include <cmath>
#include <condition_variable>
#include <dirent.h>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <pango/pango-layout.h>
#include <pango/pango-types.h>
#include <pango/pangocairo.h>
#include <random>
#include <sstream>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unordered_map>
#include <unordered_map>
#include <unordered_set>
#include <xkbcommon/xkbcommon-keysyms.h>

#define BTN_LEFT		0x110
#define BTN_RIGHT		0x111
#define BTN_MIDDLE		0x112
#define ICON(str) [](){ return str; }

// Persisted in ConfigSettings::dock_merge_windows. The dock thread reads this
// while the compositor/settings threads write it.
static std::atomic<bool> merge_windows{true};
static bool labels = true;
// How long a dock icon takes to slide to (or from) its label position.
static constexpr double kLabelAnimMs = 120.0;
static int pixel_spacing = 1;

// Persisted in ConfigSettings::dock_style. Bubbly and Bubbly flat are ports of
// winbar's "win7" and "win7flat" pinned icon styles.
enum class DockStyle { Default, Bubbly, BubblyFlat };
static std::atomic<DockStyle> dock_style{DockStyle::Bubbly};
// Window open animations are skipped for windows that already existed when the
// dock started (winbar checks the same against its creation time).
static long dock_start_time = 0;

static DockStyle parse_dock_style(const std::string &style) {
    TRACY_ZONE;
    if (style == "Default")
        return DockStyle::Default;
    if (style == "Bubbly flat")
        return DockStyle::BubblyFlat;
    return DockStyle::Bubbly;
}

static bool dock_is_bubbly() {
    return dock_style.load() != DockStyle::Default;
}
static float max_width = 200;
// Drawn for a dock item when neither the icon theme nor the window has an icon.
static const char *kFallbackIconPath = "/usr/share/mylardesktop/icons/application-default-icon.svg";

static container_alignment icon_alignment = container_alignment::ALIGN_LEFT;

struct DockThread {
    std::string monitor;
    std::jthread thread;
};

static std::vector<DockThread> dock_threads;

struct DockWorker {
    std::atomic<bool> done = false;
    std::thread thread;
};

static std::mutex dock_workers_mutex;
static std::vector<std::shared_ptr<DockWorker>> dock_workers;

static void spawn_dock_worker(std::function<void()> fn) {
    TRACY_ZONE;
    std::lock_guard<std::mutex> lock(dock_workers_mutex);
    for (int i = (int) dock_workers.size() - 1; i >= 0; i--) {
        if (dock_workers[i]->done.load()) {
            if (dock_workers[i]->thread.joinable())
                dock_workers[i]->thread.join();
            dock_workers.erase(dock_workers.begin() + i);
        }
    }
    if (finished)
        return;
    auto worker = std::make_shared<DockWorker>();
    worker->thread = std::thread([worker, fn = std::move(fn)]() {
        fn();
        worker->done = true;
    });
    dock_workers.push_back(std::move(worker));
}

static void stop_dock_workers() {
    TRACY_ZONE;
    std::vector<std::shared_ptr<DockWorker>> workers;
    {
        std::lock_guard<std::mutex> lock(dock_workers_mutex);
        workers.swap(dock_workers);
    }
    for (auto &worker : workers) {
        if (worker->thread.joinable())
            worker->thread.join();
    }
}

static void write_saved_pins_to_file(Container *icons);

class Window {
public:
    int cid; // unique id
    bool on_workspace = false;

    std::string window_icon;
    std::string command;
    std::string title;
    std::string stack_rule; // Should be regex later, or multiple

    //cairo_surface_t* icon_surf = nullptr;

    ~Window() {
        //if (icon_surf)
            //cairo_surface_destroy(icon_surf);
    }

    Window() {}

    Window(const Window& w) {
        cid = w.cid;
        on_workspace = w.on_workspace;
        window_icon = w.window_icon;
        command = w.command;
        title = w.title;
        stack_rule = w.stack_rule;
        //icon_surf = nullptr;
    };
};

struct SpringAnimation {
    // Parameters for the spring motion
    float position;
    float velocity = 0.0;
    float target;
    float damping;
    float stiffness;
    float mass;

    // Create a spring animation with initial position 0, target position 100
    // SpringAnimation spring(0.0f, 100.0f, 0.1f, 10.0f, 1.0f); // Adjusted for bounce

    // Simulate the spring animation
    float dt = 0.016f; // Assuming 60 updates per second

    // Constructor to initialize the parameters
    SpringAnimation(float pos = 0.0f, float tar = 0.0f, float damp = 29.5f, float stiff = 350.0f, float m = 1.0f)
            : position(pos), velocity(0.0f), target(tar), damping(damp), stiffness(stiff), mass(m) {}

    // Method to update the animation state
    void update(float deltaTime);

    // Method to set a new target position
    void setTarget(float newTarget);
};

void SpringAnimation::update(float deltaTime) {
    TRACY_ZONE;
    // Calculate the force based on Hooke's Law: F = -kx
    float force = -stiffness * (position - target);
    // Calculate the damping force: Fd = -bv
    float dampingForce = -damping * velocity;
    // Sum the forces
    float acceleration = (force + dampingForce) / mass;
    // Integrate to get the velocity and position
    velocity += acceleration * deltaTime;
    position += velocity * deltaTime;
}

void SpringAnimation::setTarget(float newTarget) {
    target = newTarget;
}

// How long a drag-and-drop must rest on a pinned icon before it raises the
// window (or opens the preview when the app has several).
static constexpr int kDndHoverMs = 450;
// How long the pointer must rest on a dock icon before the thumbnail preview opens.
static constexpr int kHoverPreviewMs = 495;

struct HoverTimerData {
    RawApp *app = nullptr;
    std::string uuid;
};

struct Pin : UserData {
    std::vector<Window> windows;

    std::string icon;
    std::string command;
    std::string stacking_rule;

    std::string full_icon;

    cairo_surface_t* icon_surf = nullptr;
    cairo_surface_t* icon_shadow_surf = nullptr;
    bool attempted_load = false;
    bool scale_change = false;
    bool is_drag_preview = false;
    bool drag_preview_existing = false;
    int drag_preview_original_index = -1;
    double drag_preview_x = 0;
    // The icon is the generic fallback; swap it for the window's own icon
    // once a window shows up.
    bool using_fallback_icon = false;
    size_t fallback_window_count = 0;

    long creation_time = get_current_time_in_ms();

    bool animating = false;
    SpringAnimation spring;
    double hover_amount = 0;
    double active_amount = 0;
    long background_animation_time = 0;
    double actual_w = 0;
    long animation_start_time = 0;

    int hover_timer_fd = -1;
    void *hover_timer_data = nullptr;
    bool suppress_hover_preview = false;

    // Set when a pin with no windows is clicked to launch its app. Until a
    // window shows up (or kLaunchPretendMs passes), the icon is drawn as if
    // the window already exists, and further clicks don't launch again.
    // Ported from winbar's attempting_to_launch_first_window.
    long launch_attempt_time = 0;

    // The press zoom and the first-window pulse can run at the same time.
    long zoom_start = 0;
    long zoom_duration = 100;
    long zoom_auto_release_duration = 0;
    double zoom_from = 0;
    bool zoom_pressed = false;
    bool pulse_on_launch = false;

    // winbar's minimize / restore bounce. 0 while not bouncing.
    long bounce_start = 0;
    bool bounce_up = false;

    // Bubbly style state (winbar's win7 style).
    cairo_surface_t *bubbly_surf = nullptr;
    struct BubblyPinKey {
        int surf_w = 0, surf_h = 0;
        int btn_dx = 0, btn_dy = 0, btn_w = 0, btn_h = 0;
        int windows_bucket = -1;
        int dpi_q = 0;
        int hover_q = 0, active_q = 0, launch_q = 0, opened_q = 0;
        int bloom_q = -1;
        int spotlight_x = -1;
        uint32_t avg_col = 0;
        bool pressed = false;
        bool flat = false;
        bool valid = false;
        bool operator==(const BubblyPinKey &) const = default;
    } bubbly_key;
    size_t last_frame_window_count = 0;
    // Gloss fades in when the first window opens and out when the last closes.
    double opened_from = 0;
    double opened_to = 0;
    long opened_start = 0;
    long opened_len = 0;
    // Colored flash when a window opens.
    long bloom_start = 0;
    bool average_color_set = false;
    RGBA average_color = RGBA(1, 1, 1, 1);

    ~Pin() {
    TRACY_ZONE;
        if (icon_surf)
            cairo_surface_destroy(icon_surf);
        if (icon_shadow_surf)
            cairo_surface_destroy(icon_shadow_surf);
        if (bubbly_surf)
            cairo_surface_destroy(bubbly_surf);
    }


    bool pinned = false;
    int natural_position_x = INT_MAX;
    bool wants_reposition_animation = true;
    float init_repo_vel = 0;
    // 0 = icon centered with no label, 1 = icon at the left with its label.
    // Animates when the pin gains its first window or loses its last one.
    // -1 until the first layout, which snaps it to its target.
    double label_amount = -1;
    int initial_mouse_click_before_drag_offset_x = 0;
};

struct Windows {
    std::mutex mut;

    //std::vector<Pin *> pins;
    std::vector<Window *> list;

    std::vector<Window *> to_be_added;
    std::vector<int> to_be_removed;

    ~Windows() {
    TRACY_ZONE;
        for (auto w : list)
            delete w;
        for (auto w : to_be_added)
            delete w;
    }
};

static std::mutex docks_mutex;
static std::vector<std::shared_ptr<Dock>> docks;

// Pin each dock, including its app and window, until the reader finishes.
static auto active_docks() {
    std::lock_guard lock(docks_mutex);
    auto snapshot = docks;
    return std::move(snapshot) | std::views::transform([](const auto &dock) { return dock.get(); });
}

static std::mutex pending_notifications_mutex;
static std::vector<NotificationInfo> pending_notifications;

// Read compositor state on the main thread, before the dock thread groups windows.
static bool window_on_dock_workspace(Dock *dock, int cid) {
    TRACY_ZONE;
    if (!set->dock_current_workspace_only)
        return true;
    const int monitor = get_monitor(cid);
    if (monitor == -1)
        return false;
    if (hypriso->monitor_name(monitor) != dock->creation_settings.monitor_name)
        return false;
    const int workspace = hypriso->get_active_workspace_id(monitor);
    return workspace != -1 && hypriso->get_active_workspace_id_client(cid) == workspace;
}

static int active_cid = -1;

// {"anchors":[{"x":0,"y":1},{"x":2,"y":1}],"controls":[{"x":0.9860918958926828,"y":-0.9725501058797109}]}
std::vector<float> throb = { 0.000, 0.066, 0.129, 0.190, 0.248, 0.305, 0.359, 0.411, 0.461, 0.508, 0.553, 0.596, 0.637, 0.675, 0.711, 0.745, 0.776, 0.806, 0.833, 0.858, 0.881, 0.901, 0.920, 0.936, 0.949, 0.961, 0.970, 0.978, 0.983, 0.986, 0.986, 0.985, 0.981, 0.975, 0.967, 0.957, 0.944, 0.930, 0.913, 0.894, 0.873, 0.849, 0.824, 0.796, 0.766, 0.735, 0.701, 0.664, 0.626, 0.585, 0.543, 0.498, 0.451, 0.402, 0.351, 0.298, 0.243, 0.185, 0.125, 0.064, 0.000 };

std::atomic<bool> finished = false;

struct BrightnessData : UserData {
    float value = 50;
};

static void make_vert_space(Container *parent, int wanted_h, std::function<MylarWindow * (Dock *)> get_window) {
    TRACY_ZONE;
    auto pad = parent->child(8, 8);
    pad->pre_layout = [wanted_h, get_window](Container *root, Container *c, const Bounds &b) {
        auto dock = (Dock *) root->user_data;
        auto window = get_window(dock);
        auto dpi = window->raw_window->dpi;
        c->wanted_bounds.h = wanted_h * dpi;
    };
}

static RGBA color_dock_color() {
    static RGBA default_color("00000088");
    return hypriso->get_varcolor("plugin:mylardesktop:dock_color", default_color);
}

static RGBA color_dock_sel_active_color() {
    static RGBA default_color("ffffff44");
    return hypriso->get_varcolor("plugin:mylardesktop:dock_sel_active_color", default_color);
}

static RGBA color_dock_sel_hover_color() {
    static RGBA default_color("ffffff44");
    return hypriso->get_varcolor("plugin:mylardesktop:dock_sel_hover_color", default_color);
}

static RGBA color_dock_sel_press_color() {
    static RGBA default_color("ffffff44");
    return hypriso->get_varcolor("plugin:mylardesktop:dock_sel_press_color", default_color);
}

static RGBA color_dock_sel_accent_color() {
    static RGBA default_color("ffffff88");
    return hypriso->get_varcolor("plugin:mylardesktop:dock_sel_accent_color", default_color);
}

// Brightness shift used to build the subtle left-to-right shading of the
// pinned icon background and highlight bar (ported from winbar's darken()).
static RGBA darken_dock_color(RGBA color, double amount) {
    TRACY_ZONE;
    double h; // hue
    double s; // saturation
    double p; // perceived brightness
    rgb2hsluv(color.r, color.g, color.b, &h, &s, &p);
    p = std::clamp(p - amount, 0.0, 100.0);
    hsluv2rgb(h, s, p, &color.r, &color.g, &color.b);
    return color;
}

// Paints a rectangle as three horizontal bands, leaving a slightly darker
// strip on the right side. This mirrors winbar's paint_double_bg /
// paint_double_bar helpers. The bands are composited in a group so their
// semi-transparent colors replace each other instead of double-blending.
static void paint_dock_horizontal_bands(drawing::Context *cr, const Bounds &bounds, double dpi,
                                        const RGBA &left, const RGBA &middle, const RGBA &right) {
    TRACY_ZONE;
    if (bounds.w <= 0 || bounds.h <= 0)
        return;

    auto fill = [&](const Bounds &b, const RGBA &color) {
        if (b.w <= 0 || b.h <= 0)
            return;
        cr->set_source_rgba(color.r, color.g, color.b, color.a);
        cr->rectangle(b.x, b.y, b.w, b.h);
        cr->fill();
    };

    cr->save();
    // Keep the temporary group from being the size of the entire dock.
    cr->rectangle(bounds.x, bounds.y, bounds.w, bounds.h);
    cr->clip_path();
    cr->push_group();
    cr->set_operator(CAIRO_OPERATOR_SOURCE);

    Bounds b = bounds;
    fill(b, right);

    b.w -= std::round(3 * dpi);
    if (b.w > 0) {
        fill(b, middle);

        b.w -= std::round(1 * dpi);
        if (b.w > 0)
            fill(b, left);
    }

    cr->pop_group_to_source();
    cr->set_operator(CAIRO_OPERATOR_OVER);
    cr->paint_source();
    cr->restore();
}

static void paint_dock_icon_pane(drawing::Context *cr, const Bounds &bounds, double dpi,
                                 const RGBA &left, const RGBA &middle, const RGBA &right) {
    paint_dock_horizontal_bands(cr, bounds, dpi, left, middle, right);
}

static void paint_dock_highlight_bar(drawing::Context *cr, const Bounds &bounds, double dpi, double bar_amount,
                                     const RGBA &left, const RGBA &middle, const RGBA &right) {
    TRACY_ZONE;
    bar_amount = std::clamp(bar_amount, 0.0, 1.0);

    Bounds bar = bounds;
    bar.h = std::round(2 * dpi);
    bar.y = bounds.y + bounds.h - bar.h;

    const double bar_inset = std::round(4 * dpi) * (1 - bar_amount);
    bar.x += bar_inset;
    bar.w -= bar_inset * 2;

    paint_dock_horizontal_bands(cr, bar, dpi, left, middle, right);
}

// ---- Bubbly style: a port of winbar's "win7" / "win7flat" pinned icons ----
//
// It needs radial gradients and curves, which drawing::Context doesn't have,
// so each icon's background is drawn with Cairo into its own surface and then
// composited into the dock.

static constexpr long kBubblyBloomMs = 1820;

// winbar's window opened flash: quick rise, then a long fade.
static std::vector<float> bubbly_bloom_curve = { 0, 0.18300000000000005, 0.32299999999999995, 0.43700000000000006, 0.534, 0.618, 0.692, 0.757, 0.8160000000000001, 0.869, 0.917, 0.96, 1, 0.985, 0.971, 0.956, 0.942, 0.927, 0.913, 0.898, 0.883, 0.869, 0.854, 0.84, 0.825, 0.79, 0.758, 0.727, 0.6990000000000001, 0.671, 0.645, 0.621, 0.597, 0.5740000000000001, 0.5529999999999999, 0.532, 0.513, 0.494, 0.475, 0.45799999999999996, 0.44099999999999995, 0.42500000000000004, 0.40900000000000003, 0.394, 0.379, 0.365, 0.351, 0.33799999999999997, 0.32499999999999996, 0.31299999999999994, 0.30100000000000005, 0.29000000000000004, 0.279, 0.268, 0.257, 0.247, 0.237, 0.22799999999999998, 0.21899999999999997, 0.20999999999999996, 0.20099999999999996, 0.19299999999999995, 0.18400000000000005, 0.17700000000000005, 0.16900000000000004, 0.16200000000000003, 0.15400000000000003, 0.14700000000000002, 0.14100000000000001, 0.134, 0.128, 0.122, 0.11599999999999999, 0.10999999999999999, 0.10399999999999998, 0.09899999999999998, 0.09399999999999997, 0.08899999999999997, 0.08399999999999996, 0.07899999999999996, 0.07499999999999996, 0.06999999999999995, 0.06599999999999995, 0.062000000000000055, 0.05800000000000005, 0.05400000000000005, 0.051000000000000045, 0.04700000000000004, 0.04400000000000004, 0.041000000000000036, 0.038000000000000034, 0.03500000000000003, 0.03200000000000003, 0.029000000000000026, 0.026000000000000023, 0.02400000000000002, 0.02200000000000002, 0.019000000000000017, 0.017000000000000015, 0.015000000000000013, 0.013000000000000012, 0.01100000000000001, 0.010000000000000009, 0.008000000000000007, 0.006000000000000005, 0.0050000000000000044, 0.0040000000000000036, 0.0020000000000000018, 0.0010000000000000009, 0 };

static double pin_opened_scalar(Pin *pin, long now) {
    TRACY_ZONE;
    if (pin->opened_len <= 0)
        return pin->opened_to;
    double t = std::clamp((double) (now - pin->opened_start) / pin->opened_len, 0.0, 1.0);
    if (pin->opened_to > pin->opened_from)
        t = t * t; // EaseInQuad, like winbar
    return pin->opened_from + (pin->opened_to - pin->opened_from) * t;
}

static bool pin_bubbly_animating(Pin *pin, long now) {
    return (pin->opened_len > 0 && now - pin->opened_start < pin->opened_len) ||
           (pin->bloom_start != 0 && now - pin->bloom_start < kBubblyBloomMs);
}

// Tracked in every style so switching to Bubbly doesn't replay open animations.
static void pin_track_window_count(Pin *pin, long now) {
    TRACY_ZONE;
    const size_t count = pin->windows.size();
    if (count == pin->last_frame_window_count)
        return;
    if (count == 0) {
        pin->opened_from = pin_opened_scalar(pin, now);
        pin->opened_to = 0;
        pin->opened_start = now;
        pin->opened_len = 100;
    } else if (pin_opened_scalar(pin, now) != 1.0 || pin->opened_to != 1.0) {
        pin->opened_from = pin_opened_scalar(pin, now);
        pin->opened_to = 1;
        pin->opened_start = now;
        pin->opened_len = 200;
        if (pin->last_frame_window_count == 0 && now - dock_start_time > 1000)
            pin->bloom_start = now;
    }
    pin->last_frame_window_count = count;
}

static cairo_surface_t *generate_dropshadow_surface(cairo_surface_t *source, float size, float darken = 0.55f) {
    TRACY_ZONE;
    if (!source || cairo_surface_get_type(source) != CAIRO_SURFACE_TYPE_IMAGE || !std::isfinite(size) || size < 0)
        return nullptr;

    cairo_surface_flush(source);
    const int source_w = cairo_image_surface_get_width(source);
    const int source_h = cairo_image_surface_get_height(source);
    const int source_stride = cairo_image_surface_get_stride(source);
    const cairo_format_t format = cairo_image_surface_get_format(source);
    const unsigned char *source_data = cairo_image_surface_get_data(source);
    if (!source_data || source_w <= 0 || source_h <= 0)
        return nullptr;
    if (format != CAIRO_FORMAT_ARGB32 && format != CAIRO_FORMAT_RGB24 && format != CAIRO_FORMAT_A8)
        return nullptr;

    const int radius = static_cast<int>(std::ceil(size));
    const int w = source_w + 2 * radius;
    const int h = source_h + 2 * radius;

    cairo_surface_t *shadow = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    if (cairo_surface_status(shadow) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(shadow);
        return nullptr;
    }

    unsigned char *dst_data = cairo_image_surface_get_data(shadow);
    const int dst_stride = cairo_image_surface_get_stride(shadow);

    // Copy source alpha into a padded buffer; all non-transparent pixels become
    // black (RGB = 0) while preserving their original coverage alpha.
    std::vector<uint8_t> alpha_buf(static_cast<size_t>(w) * h, 0);
    for (int y = 0; y < source_h; ++y) {
        const unsigned char *src_row = source_data + static_cast<size_t>(y) * source_stride;
        uint8_t *dst_row = alpha_buf.data() + static_cast<size_t>(y + radius) * w + radius;
        if (format == CAIRO_FORMAT_ARGB32) {
            const auto *pixels = reinterpret_cast<const uint32_t *>(src_row);
            for (int x = 0; x < source_w; ++x)
                dst_row[x] = static_cast<uint8_t>((pixels[x] >> 24) & 0xFF);
        } else if (format == CAIRO_FORMAT_RGB24) {
            std::fill(dst_row, dst_row + source_w, static_cast<uint8_t>(255));
        } else {
            std::copy(src_row, src_row + source_w, dst_row);
        }
    }

    if (radius > 0) {
        // Truncate the Gaussian at three standard deviations, within the padding.
        const double sigma = static_cast<double>(size) / 3.0;
        std::vector<float> kernel(2 * radius + 1);
        float total = 0;
        for (int i = -radius; i <= radius; ++i) {
            const double distance = i / sigma;
            const float weight = static_cast<float>(std::exp(-0.5 * distance * distance));
            kernel[i + radius] = weight;
            total += weight;
        }
        for (auto &weight : kernel)
            weight /= total;

        std::vector<float> horizontal(static_cast<size_t>(w) * h, 0.0f);
        for (int y = radius; y < radius + source_h; ++y) {
            const uint8_t *src_row = alpha_buf.data() + static_cast<size_t>(y) * w;
            float *h_row = horizontal.data() + static_cast<size_t>(y) * w;
            for (int x = 0; x < w; ++x) {
                float alpha = 0.0f;
                const int i_min = std::max(-radius, -x);
                const int i_max = std::min(radius, w - 1 - x);
                for (int i = i_min; i <= i_max; ++i)
                    alpha += src_row[x + i] * kernel[i + radius];
                h_row[x] = alpha;
            }
        }
        for (int y = 0; y < h; ++y) {
            auto *out_row = reinterpret_cast<uint32_t *>(dst_data + static_cast<size_t>(y) * dst_stride);
            const int i_min = std::max(-radius, -y);
            const int i_max = std::min(radius, h - 1 - y);
            for (int x = 0; x < w; ++x) {
                float alpha = 0.0f;
                for (int i = i_min; i <= i_max; ++i)
                    alpha += horizontal[static_cast<size_t>(y + i) * w + x] * kernel[i + radius];
                const uint32_t a = static_cast<uint32_t>(std::clamp(std::lround(alpha * darken), 0L, 255L));
                out_row[x] = a << 24;
            }
        }
    } else {
        for (int y = 0; y < h; ++y) {
            auto *out_row = reinterpret_cast<uint32_t *>(dst_data + static_cast<size_t>(y) * dst_stride);
            const uint8_t *src_row = alpha_buf.data() + static_cast<size_t>(y) * w;
            for (int x = 0; x < w; ++x) {
                const uint32_t a = static_cast<uint32_t>(std::clamp(std::lround(src_row[x] * darken), 0L, 255L));
                out_row[x] = a << 24;
            }
        }
    }

    cairo_surface_mark_dirty(shadow);
    return shadow;
}

static void rebuild_pin_icon_shadow(Pin *pin, float dpi) {
    TRACY_ZONE;
    if (pin->icon_shadow_surf) {
        cairo_surface_destroy(pin->icon_shadow_surf);
        pin->icon_shadow_surf = nullptr;
    }
    if (pin->icon_surf)
        pin->icon_shadow_surf = generate_dropshadow_surface(pin->icon_surf, 6.0f * dpi, 0.2f);
}

// Windows 7 Color Hot-Tracking (GetHotTrackColor / 3x3x3 RGB histogram).
// Unpremultiplies Cairo ARGB32 pixels, skips transparent/neutral/dark pixels,
// picks the most populated chromatic bucket, and falls back to Aero sky-blue.
static const RGBA kDefaultBubblyHotTrack(55.0 / 255.0, 194.0 / 255.0, 255.0 / 255.0, 1.0);

static void bubbly_average_color(Pin *pin) {
    TRACY_ZONE;
    if (pin->average_color_set || !pin->icon_surf)
        return;
    pin->average_color_set = true;
    pin->average_color = kDefaultBubblyHotTrack;

    auto surface = pin->icon_surf;
    cairo_surface_flush(surface);
    unsigned char *data = cairo_image_surface_get_data(surface);
    if (!data)
        return;
    const int width = cairo_image_surface_get_width(surface);
    const int height = cairo_image_surface_get_height(surface);
    const int stride = cairo_image_surface_get_stride(surface);

    struct Bucket {
        int count = 0;
        int min_r = 255, min_g = 255, min_b = 255;
        int max_r = 0, max_g = 0, max_b = 0;
    };
    Bucket hist[3][3][3]{};
    auto map_channel = [](int c) -> int {
        if (c < 60)
            return 0;
        if (c < 200)
            return 1;
        return 2;
    };

    for (int y = 0; y < height; y++) {
        auto row = (uint32_t *) (data + y * stride);
        for (int x = 0; x < width; x++) {
            uint32_t px = row[x];
            int a = (px >> 24) & 0xFF;
            if (a < 64)
                continue;
            // Cairo ARGB32 is premultiplied; unpremultiply before bucketing.
            int r = std::min(255, (int) ((((px >> 16) & 0xFF) * 255 + a / 2) / a));
            int g = std::min(255, (int) ((((px >> 8) & 0xFF) * 255 + a / 2) / a));
            int b = std::min(255, (int) (((px & 0xFF) * 255 + a / 2) / a));

            int bx = map_channel(r);
            int by = map_channel(g);
            int bz = map_channel(b);
            if (bx == by && by == bz)
                continue;

            int cmax = std::max({r, g, b});
            int cmin = std::min({r, g, b});
            if (cmax < 32)
                continue;
            int sat = ((cmax - cmin) * 255) / cmax;
            if (sat < 32)
                continue;

            auto &bk = hist[bx][by][bz];
            bk.count++;
            bk.min_r = std::min(bk.min_r, r);
            bk.min_g = std::min(bk.min_g, g);
            bk.min_b = std::min(bk.min_b, b);
            bk.max_r = std::max(bk.max_r, r);
            bk.max_g = std::max(bk.max_g, g);
            bk.max_b = std::max(bk.max_b, b);
        }
    }

    int best_count = 0;
    int best_x = 0, best_y = 0, best_z = 0;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            for (int k = 0; k < 3; k++) {
                if (i == j && j == k)
                    continue;
                if (hist[i][j][k].count > best_count) {
                    best_count = hist[i][j][k].count;
                    best_x = i;
                    best_y = j;
                    best_z = k;
                }
            }
        }
    }
    if (best_count == 0)
        return;

    const auto &bk = hist[best_x][best_y][best_z];
    int fr = (bk.min_r + bk.max_r) / 2;
    int fg = (bk.min_g + bk.max_g) / 2;
    int fb = (bk.min_b + bk.max_b) / 2;
    int cmax = std::max({fr, fg, fb});
    int cmin = std::min({fr, fg, fb});
    int sat = cmax > 0 ? ((cmax - cmin) * 255) / cmax : 0;
    if (sat < 32 || cmax < 85)
        return;

    pin->average_color = RGBA(fr / 255.0, fg / 255.0, fb / 255.0, 1.0);
}

static void bubbly_rounded_rect(cairo_t *cr, double x, double y, double width, double height, double radius, double stroke_width) {
    TRACY_ZONE;
    double half_stroke = stroke_width / 2.0;
    double inner_width = width - stroke_width;
    double inner_height = height - stroke_width;
    if (inner_width <= 0 || inner_height <= 0)
        return;
    double adjusted_radius = std::fmin(radius, std::fmin(inner_width, inner_height) / 2.0);
    double ax = x + half_stroke;
    double ay = y + half_stroke;
    cairo_new_path(cr);
    cairo_move_to(cr, ax + adjusted_radius, ay);
    cairo_line_to(cr, ax + inner_width - adjusted_radius, ay);
    cairo_arc(cr, ax + inner_width - adjusted_radius, ay + adjusted_radius, adjusted_radius, -M_PI / 2, 0);
    cairo_line_to(cr, ax + inner_width, ay + inner_height - adjusted_radius);
    cairo_arc(cr, ax + inner_width - adjusted_radius, ay + inner_height - adjusted_radius, adjusted_radius, 0, M_PI / 2);
    cairo_line_to(cr, ax + adjusted_radius, ay + inner_height);
    cairo_arc(cr, ax + adjusted_radius, ay + inner_height - adjusted_radius, adjusted_radius, M_PI / 2, M_PI);
    cairo_line_to(cr, ax, ay + adjusted_radius);
    cairo_arc(cr, ax + adjusted_radius, ay + adjusted_radius, adjusted_radius, M_PI, 3 * M_PI / 2);
    cairo_close_path(cr);
    cairo_set_line_width(cr, stroke_width);
}

static double bubbly_lerp(double a, double b, double t) {
    return a + (b - a) * t;
}

static RGBA bubbly_hot_core(const RGBA &color) {
    TRACY_ZONE;
    // Windows 7 luminous white-tinted core right under the cursor (mix(#f0f0f0, glow, 0.22)).
    return RGBA(
        bubbly_lerp(0.94, color.r, 0.22),
        bubbly_lerp(0.94, color.g, 0.22),
        bubbly_lerp(0.94, color.b, 0.22),
        1.0
    );
}

// Draws a single Windows 7 Aero Glass taskbar button pane (body gradient,
// crisp gradient inner highlight border, and outer dark hairline border).
static void bubbly_pane(cairo_t *cr, double dpi, const Bounds &real_bounds, double active_t, bool pressed,
                        double alpha, bool clip, const Bounds &clip_bounds) {
    TRACY_ZONE;
    if (real_bounds.w <= 2 || real_bounds.h <= 2 || alpha <= 0.001)
        return;

    const double line_w = std::max(1.0, std::floor(1.0 * dpi));
    const double px = std::round(real_bounds.x);
    const double py = std::round(real_bounds.y);
    const double pw = std::round(real_bounds.w);
    const double ph = std::round(real_bounds.h);
    const double outer_r = 3.0 * dpi;
    const double inner_r = 2.0 * dpi;

    cairo_save(cr);
    if (clip) {
        cairo_rectangle(cr, clip_bounds.x, clip_bounds.y, clip_bounds.w, clip_bounds.h);
        cairo_clip(cr);
    }

    // Clip interior to the inner rounded rect.
    cairo_save(cr);
    bubbly_rounded_rect(cr, px + line_w, py + line_w, pw - line_w * 2, ph - line_w * 2, inner_r, line_w);
    cairo_clip(cr);

    // Windows 7 vertical glass fill gradient (interpolated between normal and active).
    // Active buttons are brighter frosted glass with a signature backlit bottom bounce.
    const double top_a = bubbly_lerp(0.24, 0.46, active_t) * (pressed ? 0.72 : 1.0);
    const double upper_a = bubbly_lerp(0.16, 0.30, active_t) * (pressed ? 0.72 : 1.0);
    const double mid_a = bubbly_lerp(0.07, 0.20, active_t) * (pressed ? 0.75 : 1.0);
    const double bot_a = bubbly_lerp(0.05, 0.36, active_t) * (pressed ? 0.78 : 1.0);

    cairo_pattern_t *fill_grad = cairo_pattern_create_linear(px, py + line_w, px, py + ph - line_w);
    cairo_pattern_add_color_stop_rgba(fill_grad, 0.0, 1.0, 1.0, 1.0, top_a * alpha);
    cairo_pattern_add_color_stop_rgba(fill_grad, 0.28, 1.0, 1.0, 1.0, upper_a * alpha);
    cairo_pattern_add_color_stop_rgba(fill_grad, 0.54, 1.0, 1.0, 1.0, mid_a * alpha);
    cairo_pattern_add_color_stop_rgba(fill_grad, 1.0, 1.0, 1.0, 1.0, bot_a * alpha);
    cairo_set_source(cr, fill_grad);
    cairo_rectangle(cr, px, py, pw, ph);
    cairo_fill(cr);
    cairo_pattern_destroy(fill_grad);

    if (pressed) {
        cairo_pattern_t *press_grad = cairo_pattern_create_linear(px, py + line_w, px, py + ph - line_w);
        cairo_pattern_add_color_stop_rgba(press_grad, 0.0, 0.0, 0.0, 0.0, 0.24 * alpha);
        cairo_pattern_add_color_stop_rgba(press_grad, 0.45, 0.0, 0.0, 0.0, 0.10 * alpha);
        cairo_pattern_add_color_stop_rgba(press_grad, 1.0, 0.0, 0.0, 0.0, 0.04 * alpha);
        cairo_set_source(cr, press_grad);
        cairo_rectangle(cr, px, py, pw, ph);
        cairo_fill(cr);
        cairo_pattern_destroy(press_grad);
    }
    cairo_restore(cr);

    // Crisp inner glass highlight border (1px inset, vertical gradient).
    cairo_pattern_t *inner_border = cairo_pattern_create_linear(px, py + line_w, px, py + ph - line_w);
    cairo_pattern_add_color_stop_rgba(inner_border, 0.0, 1.0, 1.0, 1.0, bubbly_lerp(0.74, 0.96, active_t) * alpha);
    cairo_pattern_add_color_stop_rgba(inner_border, 0.52, 1.0, 1.0, 1.0, bubbly_lerp(0.36, 0.78, active_t) * alpha);
    cairo_pattern_add_color_stop_rgba(inner_border, 1.0, 1.0, 1.0, 1.0, bubbly_lerp(0.48, 0.88, active_t) * alpha);
    cairo_set_source(cr, inner_border);
    bubbly_rounded_rect(cr, px + line_w, py + line_w, pw - line_w * 2, ph - line_w * 2, inner_r, line_w);
    cairo_stroke(cr);
    cairo_pattern_destroy(inner_border);

    // Outer dark hairline border (vertical gradient: deeper at top, softer at bottom).
    cairo_pattern_t *outer_border = cairo_pattern_create_linear(px, py, px, py + ph);
    cairo_pattern_add_color_stop_rgba(outer_border, 0.0, 0.0, 0.0, 0.0, 0.80 * alpha);
    cairo_pattern_add_color_stop_rgba(outer_border, 1.0, 0.0, 0.0, 0.0, 0.56 * alpha);
    cairo_set_source(cr, outer_border);
    bubbly_rounded_rect(cr, px, py, pw, ph, outer_r, line_w);
    cairo_stroke(cr);
    cairo_pattern_destroy(outer_border);

    cairo_restore(cr);
}

// Draws Windows 7 bottom-up elliptical Color Hot-Tracking radial glow + glowing inner border.
static void bubbly_paint_hottrack_glow(cairo_t *cr, double dpi, const Bounds &pane,
                                       double cx, const RGBA &color, double intensity,
                                       double radius_scale = 1.0) {
    TRACY_ZONE;
    if (intensity <= 0.001 || pane.w <= 4 || pane.h <= 4)
        return;

    const double line_w = std::max(1.0, std::floor(1.0 * dpi));
    const double px = std::round(pane.x);
    const double py = std::round(pane.y);
    const double pw = std::round(pane.w);
    const double ph = std::round(pane.h);
    const double inner_r = 2.0 * dpi;
    const double cy = py + ph;
    const RGBA core = bubbly_hot_core(color);

    // 1. Elliptical bottom-up body glow clipped to the pane interior.
    const double rx = std::max(1.0, pw * 1.15 * radius_scale);
    const double ry = std::max(1.0, ph * 1.10 * radius_scale);
    cairo_save(cr);
    bubbly_rounded_rect(cr, px + line_w, py + line_w, pw - line_w * 2, ph - line_w * 2, inner_r, line_w);
    cairo_clip(cr);

    cairo_pattern_t *radial = cairo_pattern_create_radial(0, 0, 0, 0, 0, 1.0);
    cairo_matrix_t mat;
    cairo_matrix_init_scale(&mat, 1.0 / rx, 1.0 / ry);
    cairo_matrix_translate(&mat, -cx, -cy);
    cairo_pattern_set_matrix(radial, &mat);
    cairo_pattern_add_color_stop_rgba(radial, 0.0, core.r, core.g, core.b, 0.90 * intensity);
    cairo_pattern_add_color_stop_rgba(radial, 0.45, color.r, color.g, color.b, 0.72 * intensity);
    cairo_pattern_add_color_stop_rgba(radial, 0.75, color.r, color.g, color.b, 0.36 * intensity);
    cairo_pattern_add_color_stop_rgba(radial, 1.0, color.r, color.g, color.b, 0.0);
    cairo_set_source(cr, radial);
    cairo_rectangle(cr, px, py, pw, ph);
    cairo_fill(cr);
    cairo_pattern_destroy(radial);
    cairo_restore(cr);

    // 2. Luminous color-tracked inner border highlight (Task.qml borderGradientRender).
    const double brx = std::max(1.0, pw * 1.45 * radius_scale);
    const double bry = std::max(1.0, ph * 1.45 * radius_scale);
    cairo_save(cr);
    cairo_pattern_t *border_rad = cairo_pattern_create_radial(0, 0, 0, 0, 0, 1.0);
    cairo_matrix_t bmat;
    cairo_matrix_init_scale(&bmat, 1.0 / brx, 1.0 / bry);
    cairo_matrix_translate(&bmat, -cx, -cy);
    cairo_pattern_set_matrix(border_rad, &bmat);
    cairo_pattern_add_color_stop_rgba(border_rad, 0.0, core.r, core.g, core.b, 0.95 * intensity);
    cairo_pattern_add_color_stop_rgba(border_rad, 0.50, color.r, color.g, color.b, 0.82 * intensity);
    cairo_pattern_add_color_stop_rgba(border_rad, 1.0, color.r, color.g, color.b, 0.12 * intensity);
    cairo_set_source(cr, border_rad);
    bubbly_rounded_rect(cr, px + line_w, py + line_w, pw - line_w * 2, ph - line_w * 2, inner_r, 1.5 * dpi);
    cairo_stroke(cr);
    cairo_pattern_destroy(border_rad);
    cairo_restore(cr);
}

// Top-half curved Aero Glass specular reflection (drawn over the glow so the glass
// surface gleams above the internal light, matching Windows 7 aero.msstyles).
static void bubbly_paint_gloss(cairo_t *cr, double dpi, const Bounds &pane,
                               double active_t, bool pressed, double alpha) {
    TRACY_ZONE;
    if (alpha <= 0.001 || pane.w <= 4 || pane.h <= 4)
        return;

    const double line_w = std::max(1.0, std::floor(1.0 * dpi));
    const double px = std::round(pane.x) + line_w;
    const double py = std::round(pane.y) + line_w;
    const double pw = std::round(pane.w) - line_w * 2;
    const double ph = std::round(pane.h) - line_w * 2;
    const double inner_r = 2.0 * dpi;

    cairo_save(cr);
    bubbly_rounded_rect(cr, px, py, pw, ph, inner_r, line_w);
    cairo_clip(cr);

    // Curved upper-half glass sheen (classic Win7 curved glossy horizon).
    cairo_new_path(cr);
    cairo_move_to(cr, px, py);
    cairo_line_to(cr, px + pw, py);
    cairo_line_to(cr, px + pw, py + ph * 0.36);
    cairo_curve_to(cr,
                   px + pw * 0.65, py + ph * 0.48,
                   px + pw * 0.35, py + ph * 0.48,
                   px, py + ph * 0.36);
    cairo_close_path(cr);

    const double gloss_boost = bubbly_lerp(1.0, 1.25, active_t) * (pressed ? 0.65 : 1.0);
    cairo_pattern_t *gloss = cairo_pattern_create_linear(px, py, px, py + ph * 0.48);
    cairo_pattern_add_color_stop_rgba(gloss, 0.0, 1.0, 1.0, 1.0, 0.34 * alpha * gloss_boost);
    cairo_pattern_add_color_stop_rgba(gloss, 0.65, 1.0, 1.0, 1.0, 0.14 * alpha * gloss_boost);
    cairo_pattern_add_color_stop_rgba(gloss, 1.0, 1.0, 1.0, 1.0, 0.02 * alpha * gloss_boost);
    cairo_set_source(cr, gloss);
    cairo_fill(cr);
    cairo_pattern_destroy(gloss);

    // Subtle top-left corner specular glint.
    const double glint_r = std::max(1.0, ph * 0.72);
    cairo_pattern_t *glint = cairo_pattern_create_radial(px + pw * 0.15, py, 0, px + pw * 0.15, py, glint_r);
    cairo_pattern_add_color_stop_rgba(glint, 0.0, 1.0, 1.0, 1.0, 0.22 * alpha * gloss_boost);
    cairo_pattern_add_color_stop_rgba(glint, 1.0, 1.0, 1.0, 1.0, 0.0);
    cairo_set_source(cr, glint);
    cairo_rectangle(cr, px, py, pw, ph);
    cairo_fill(cr);
    cairo_pattern_destroy(glint);

    cairo_restore(cr);
}

// Windows 7 Aero taskbar button renderer, drawn into pin->bubbly_surf.
static void paint_bubbly_icon_background(Container *root, Container *c, Pin *pin, drawing::Context *ctx, double dpi,
                                         bool active, double launch_amount) {
    TRACY_ZONE;
    const Bounds bounds = c->real_bounds;
    const double origin_x = std::floor(bounds.x);
    const double origin_y = std::floor(bounds.y);
    const int surf_w = (int) std::ceil(bounds.x + bounds.w - origin_x);
    const int surf_h = (int) std::ceil(bounds.y + bounds.h - origin_y);
    if (surf_w <= 0 || surf_h <= 0)
        return;

    const long now = get_current_time_in_ms();
    const int windows_count = (int) pin->windows.size();
    const bool pressed = c->state.mouse_pressing;
    const double hover_amount = pin->hover_amount;
    const double active_t = std::clamp(pin->active_amount, 0.0, 1.0);
    const bool flat = dock_style.load() == DockStyle::BubblyFlat;
    const double line_w = std::max(1.0, std::floor(1.0 * dpi));
    const bool pinned_hover = (windows_count == 0 && launch_amount <= 0 && hover_amount > 0.001 && !c->state.mouse_dragging);

    if (windows_count == 0 && launch_amount <= 0 && !pinned_hover) {
        (void) active;
        return;
    }

    // Span full height of the bar, with 1px horizontal inset between items.
    Bounds btn = bounds;
    btn.x += line_w;
    btn.w = std::max(0.0, btn.w - line_w * 2);

    const bool show_hover_spotlight = windows_count >= 1;
    const bool blooming = windows_count >= 1 && pin->bloom_start != 0 && now - pin->bloom_start < kBubblyBloomMs;
    const float bloom_progress = blooming ? (float) (now - pin->bloom_start) / kBubblyBloomMs : -1.0f;
    const double opened = pin_opened_scalar(pin, now);

    Bounds front_bounds = btn;
    if (windows_count >= 3) {
        const double diff = std::round(4.0 * dpi);
        front_bounds.w -= diff * 2;
    } else if (windows_count == 2) {
        const double diff = std::round(4.0 * dpi);
        front_bounds.w -= diff;
    }

    if (pinned_hover || blooming || (show_hover_spotlight && hover_amount > 0.001))
        bubbly_average_color(pin);

    const double spotlight_cx = (show_hover_spotlight && hover_amount > 0.001)
        ? std::clamp((double) root->mouse_current_x, front_bounds.x, front_bounds.x + front_bounds.w)
        : -1.0;

    Pin::BubblyPinKey key;
    key.surf_w = surf_w;
    key.surf_h = surf_h;
    key.btn_dx = (int) std::lround((bounds.x - origin_x) * 100.0);
    key.btn_dy = (int) std::lround((bounds.y - origin_y) * 100.0);
    key.btn_w = (int) std::lround(bounds.w * 100.0);
    key.btn_h = (int) std::lround(bounds.h * 100.0);
    key.windows_bucket = std::min(windows_count, 3);
    key.dpi_q = (int) std::lround(dpi * 100.0);
    key.hover_q = (int) std::lround(hover_amount * 255.0);
    key.active_q = (int) std::lround(active_t * 255.0);
    key.launch_q = (int) std::lround(launch_amount * 255.0);
    key.opened_q = (int) std::lround(opened * 255.0);
    key.bloom_q = blooming ? (int) std::lround(bloom_progress * 255.0) : -1;
    key.spotlight_x = spotlight_cx >= 0.0 ? (int) std::lround(spotlight_cx - origin_x) : -1;
    key.avg_col = pin->average_color_set
        ? ((uint32_t(std::clamp(int(pin->average_color.r * 255), 0, 255)) << 16) |
           (uint32_t(std::clamp(int(pin->average_color.g * 255), 0, 255)) << 8) |
           uint32_t(std::clamp(int(pin->average_color.b * 255), 0, 255)))
        : 0;
    key.pressed = pressed;
    key.flat = flat;
    key.valid = true;

    bool size_changed = !pin->bubbly_surf || cairo_image_surface_get_width(pin->bubbly_surf) != surf_w ||
                        cairo_image_surface_get_height(pin->bubbly_surf) != surf_h;
    if (size_changed || !(pin->bubbly_key == key)) {
        if (size_changed) {
            if (pin->bubbly_surf)
                cairo_surface_destroy(pin->bubbly_surf);
            pin->bubbly_surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, surf_w, surf_h);
        }

        cairo_t *cr = cairo_create(pin->bubbly_surf);
        cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
        cairo_paint(cr);
        cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
        cairo_translate(cr, -origin_x, -origin_y);

        if (windows_count >= 3) {
            const double diff = std::round(4.0 * dpi);
            Bounds clip_b = btn;
            clip_b.x += btn.w - diff;
            clip_b.w = diff + line_w;
            bubbly_pane(cr, dpi, btn, active_t, pressed, 0.42, true, clip_b);

            Bounds mid_b = btn;
            mid_b.w -= diff;
            clip_b.x -= diff;
            bubbly_pane(cr, dpi, mid_b, active_t, pressed, 0.72, true, clip_b);

            bubbly_pane(cr, dpi, front_bounds, active_t, pressed, 1.0, false, front_bounds);
        } else if (windows_count == 2) {
            const double diff = std::round(4.0 * dpi);
            Bounds clip_b = btn;
            clip_b.x += btn.w - diff;
            clip_b.w = diff + line_w;
            bubbly_pane(cr, dpi, btn, active_t, pressed, bubbly_lerp(0.72, 0.84, active_t), true, clip_b);

            bubbly_pane(cr, dpi, front_bounds, active_t, pressed, 1.0, false, front_bounds);
        } else if (windows_count == 1) {
            bubbly_pane(cr, dpi, front_bounds, active_t, pressed, 1.0, false, Bounds());
        } else if (launch_amount > 0) {
            // Pretend the window being launched already exists.
            bubbly_pane(cr, dpi, front_bounds, 1.0, false, 0.55 * launch_amount, false, Bounds());
        } else if (pinned_hover) {
            // Pinned (not running) icon: soft bottom-up elliptical Aero glow, no glass frame.
            const double cx = btn.x + btn.w * 0.5;
            const double cy = btn.y + btn.h;
            const double rx = std::max(1.0, btn.w * 0.65);
            const double ry = std::max(1.0, btn.h * 0.75);
            const RGBA &col = pin->average_color;
            cairo_save(cr);
            cairo_rectangle(cr, btn.x, btn.y, btn.w, btn.h);
            cairo_clip(cr);
            cairo_pattern_t *radial = cairo_pattern_create_radial(0, 0, 0, 0, 0, 1.0);
            cairo_matrix_t mat;
            cairo_matrix_init_scale(&mat, 1.0 / rx, 1.0 / ry);
            cairo_matrix_translate(&mat, -cx, -cy);
            cairo_pattern_set_matrix(radial, &mat);
            cairo_pattern_add_color_stop_rgba(radial, 0.0, 1.0, 1.0, 1.0, 0.42 * hover_amount);
            cairo_pattern_add_color_stop_rgba(radial, 0.5, col.r, col.g, col.b, 0.22 * hover_amount);
            cairo_pattern_add_color_stop_rgba(radial, 1.0, col.r, col.g, col.b, 0.0);
            cairo_set_source(cr, radial);
            cairo_rectangle(cr, btn.x, btn.y, btn.w, btn.h);
            cairo_fill(cr);
            cairo_pattern_destroy(radial);
            cairo_restore(cr);
        }

        // Window-open color bloom animation.
        if (blooming) {
            const double bg_fade = pull(bubbly_bloom_curve, bloom_progress);
            const double cx = front_bounds.x + front_bounds.w * 0.5;
            bubbly_paint_hottrack_glow(cr, dpi, front_bounds, cx, pin->average_color, 0.85 * bg_fade, 0.75 + 0.45 * bg_fade);
        }

        // Color Hot-Tracking hover spotlight (tracks mouse X, anchored to bottom of button).
        if (show_hover_spotlight && hover_amount > 0.001) {
            bubbly_paint_hottrack_glow(cr, dpi, front_bounds, spotlight_cx, pin->average_color, hover_amount);
        }

        // Top-half curved Aero Glass specular reflection (drawn over the glow so the glass
        // surface gleams above the internal light, matching Windows 7 aero.msstyles).
        if (windows_count >= 1 && !flat)
            bubbly_paint_gloss(cr, dpi, front_bounds, active_t, pressed, opened);

        cairo_destroy(cr);
        cairo_surface_mark_dirty(pin->bubbly_surf);
        drawing::invalidate_surface(pin->bubbly_surf);
        pin->bubbly_key = key;
    }
    (void) active;

    ctx->save();
    ctx->rectangle(origin_x, origin_y, surf_w, surf_h);
    ctx->clip_path();
    ctx->set_source_surface(pin->bubbly_surf, origin_x, origin_y);
    ctx->paint_source();
    ctx->restore();
}

struct BubblyBarCache {
    cairo_surface_t *surf = nullptr;
    int w = 0;
    int h = 0;
    double dpi = 0;
    RGBA color;
    DockStyle style = DockStyle::Default;
};

static std::mutex bubbly_bar_cache_mutex;
static std::unordered_map<Dock *, BubblyBarCache> bubbly_bar_caches;

struct BubblyButtonState {
    cairo_surface_t *surf = nullptr;
    double hover_amount = 0.0;
    double active_amount = 0.0;
    long last_anim_time = 0;
    struct Key {
        int surf_w = 0, surf_h = 0;
        int btn_dx = 0, btn_dy = 0, btn_w = 0, btn_h = 0;
        int dpi_q = 0;
        int hover_q = 0, active_q = 0, pane_alpha_q = 0;
        int spotlight_x = -1;
        bool pressed = false;
        bool flat = false;
        bool valid = false;
        bool operator==(const Key &) const = default;
    } key;
};

static std::mutex bubbly_button_cache_mutex;
static std::unordered_map<Dock *, std::unordered_map<Container *, BubblyButtonState>> bubbly_button_caches;

static void destroy_bubbly_bar_cache(Dock *dock) {
    TRACY_ZONE;
    {
        std::lock_guard<std::mutex> lock(bubbly_bar_cache_mutex);
        auto it = bubbly_bar_caches.find(dock);
        if (it != bubbly_bar_caches.end()) {
            if (it->second.surf)
                cairo_surface_destroy(it->second.surf);
            bubbly_bar_caches.erase(it);
        }
    }
    {
        std::lock_guard<std::mutex> lock(bubbly_button_cache_mutex);
        auto it = bubbly_button_caches.find(dock);
        if (it != bubbly_button_caches.end()) {
            for (auto &[_, state] : it->second) {
                if (state.surf)
                    cairo_surface_destroy(state.surf);
            }
            bubbly_button_caches.erase(it);
        }
    }
}

// Renders the Windows 7 Aero Glass taskbar surface (base tint, vertical glass sheen,
// subtle horizontal edge vignette, diagonal DWM reflection streaks, and 2px top bevel).
static cairo_surface_t *get_bubbly_bar_surface(Dock *dock, int w, int h, double dpi, const RGBA &color, DockStyle style) {
    TRACY_ZONE;
    if (w <= 0 || h <= 0)
        return nullptr;

    std::lock_guard<std::mutex> lock(bubbly_bar_cache_mutex);
    auto &cache = bubbly_bar_caches[dock];
    const bool same = cache.surf && cache.w == w && cache.h == h && cache.dpi == dpi &&
                      cache.style == style &&
                      cache.color.r == color.r && cache.color.g == color.g &&
                      cache.color.b == color.b && cache.color.a == color.a;
    if (same)
        return cache.surf;

    if (cache.surf)
        cairo_surface_destroy(cache.surf);
    cache.surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cache.w = w;
    cache.h = h;
    cache.dpi = dpi;
    cache.color = color;
    cache.style = style;

    cairo_t *cr = cairo_create(cache.surf);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    // 1. Base colorization tint (composites over Hyprland's blurred Dock backdrop).
    cairo_set_source_rgba(cr, color.r, color.g, color.b, color.a);
    cairo_rectangle(cr, 0, 0, w, h);
    cairo_fill(cr);

    const double line_h = std::max(1.0, std::floor(1.0 * dpi));
    const bool glossy = (style == DockStyle::Bubbly);

    // 2. Vertical Windows 7 Aero Glass sheen (upper light catch -> deeper glass body -> subtle bottom rim).
    if (glossy) {
        cairo_pattern_t *vert = cairo_pattern_create_linear(0, line_h * 2, 0, h);
        cairo_pattern_add_color_stop_rgba(vert, 0.0, 1.0, 1.0, 1.0, 0.22);
        cairo_pattern_add_color_stop_rgba(vert, 0.08, 1.0, 1.0, 1.0, 0.14);
        cairo_pattern_add_color_stop_rgba(vert, 0.45, 1.0, 1.0, 1.0, 0.04);
        cairo_pattern_add_color_stop_rgba(vert, 0.50, 0.0, 0.0, 0.0, 0.06);
        cairo_pattern_add_color_stop_rgba(vert, 0.90, 0.0, 0.0, 0.0, 0.14);
        cairo_pattern_add_color_stop_rgba(vert, 1.0, 1.0, 1.0, 1.0, 0.06);
        cairo_set_source(cr, vert);
        cairo_rectangle(cr, 0, line_h * 2, w, std::max(0.0, h - line_h * 2));
        cairo_fill(cr);
        cairo_pattern_destroy(vert);

        // 3. Subtle diagonal Aero Glass reflection streaks (54-deg bands like DWM Reflection / 7.css).
        // Spans the full taskbar width so streaks look like polished continuous glass.
        const double angle = 54.0 * M_PI / 180.0;
        const double dx = std::cos(angle) * w;
        const double dy = std::sin(angle) * w;
        cairo_pattern_t *streaks = cairo_pattern_create_linear(0, 0, dx, dy);
        cairo_pattern_add_color_stop_rgba(streaks, 0.00, 1, 1, 1, 0.00);
        cairo_pattern_add_color_stop_rgba(streaks, 0.05, 1, 1, 1, 0.06);
        cairo_pattern_add_color_stop_rgba(streaks, 0.09, 1, 1, 1, 0.00);
        cairo_pattern_add_color_stop_rgba(streaks, 0.18, 1, 1, 1, 0.00);
        cairo_pattern_add_color_stop_rgba(streaks, 0.23, 1, 1, 1, 0.09);
        cairo_pattern_add_color_stop_rgba(streaks, 0.28, 1, 1, 1, 0.02);
        cairo_pattern_add_color_stop_rgba(streaks, 0.31, 1, 1, 1, 0.00);
        cairo_pattern_add_color_stop_rgba(streaks, 0.44, 1, 1, 1, 0.00);
        cairo_pattern_add_color_stop_rgba(streaks, 0.50, 1, 1, 1, 0.08);
        cairo_pattern_add_color_stop_rgba(streaks, 0.56, 1, 1, 1, 0.00);
        cairo_pattern_add_color_stop_rgba(streaks, 0.68, 1, 1, 1, 0.00);
        cairo_pattern_add_color_stop_rgba(streaks, 0.74, 1, 1, 1, 0.07);
        cairo_pattern_add_color_stop_rgba(streaks, 0.80, 1, 1, 1, 0.00);
        cairo_pattern_add_color_stop_rgba(streaks, 0.90, 1, 1, 1, 0.05);
        cairo_pattern_add_color_stop_rgba(streaks, 1.00, 1, 1, 1, 0.00);
        cairo_set_source(cr, streaks);
        cairo_rectangle(cr, 0, line_h * 2, w, std::max(0.0, h - line_h * 2));
        cairo_fill(cr);
        cairo_pattern_destroy(streaks);
    }

    // 4. Subtle left & right horizontal vignette (matches Win7 panel-background).
    cairo_pattern_t *vignette = cairo_pattern_create_linear(0, 0, w, 0);
    cairo_pattern_add_color_stop_rgba(vignette, 0.0, 0.0, 0.0, 0.0, 0.22);
    cairo_pattern_add_color_stop_rgba(vignette, 0.14, 0.0, 0.0, 0.0, 0.0);
    cairo_pattern_add_color_stop_rgba(vignette, 0.86, 0.0, 0.0, 0.0, 0.0);
    cairo_pattern_add_color_stop_rgba(vignette, 1.0, 0.0, 0.0, 0.0, 0.22);
    cairo_set_source(cr, vignette);
    cairo_rectangle(cr, 0, line_h * 2, w, std::max(0.0, h - line_h * 2));
    cairo_fill(cr);
    cairo_pattern_destroy(vignette);

    // 5. Windows 7 signature 2px top glass bevel: crisp dark hairline over bright white highlight.
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.72);
    cairo_rectangle(cr, 0, 0, w, line_h);
    cairo_fill(cr);
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.48);
    cairo_rectangle(cr, 0, line_h, w, line_h);
    cairo_fill(cr);

    cairo_destroy(cr);
    cairo_surface_mark_dirty(cache.surf);
    drawing::invalidate_surface(cache.surf);
    return cache.surf;
}

static void paint_root_func(Container *root, Container *c) {
    TRACY_ZONE;
    auto dock = (Dock *) root->user_data;
    auto mylar = dock->window;
    auto cr = mylar->raw_window->drawing_context;
    cr->save();
    cr->set_operator(CAIRO_OPERATOR_CLEAR);
    cr->paint_source();
    cr->restore();

    auto color = color_dock_color();
    if (dock_is_bubbly()) {
        const int w = (int) std::ceil(root->real_bounds.w);
        const int h = (int) std::ceil(root->real_bounds.h);
        if (auto *surf = get_bubbly_bar_surface(dock, w, h, mylar->raw_window->dpi, color, dock_style.load())) {
            cr->save();
            cr->rectangle(root->real_bounds.x, root->real_bounds.y, root->real_bounds.w, root->real_bounds.h);
            cr->clip_path();
            cr->set_source_surface(surf, root->real_bounds.x, root->real_bounds.y);
            cr->paint_source();
            cr->restore();
            return;
        }
    }

    cr->rectangle(root->real_bounds.x, root->real_bounds.y, root->real_bounds.w, root->real_bounds.h);
    cr->set_source_rgba(color.r, color.g, color.b, color.a);
    cr->fill();
}

static void paint_label(Container *root, Container *c, std::string text) {
    TRACY_ZONE;
    auto mylar = (MylarWindow*)root->user_data;
    auto cr = mylar->raw_window->drawing_context;
    auto dpi = mylar->raw_window->dpi;
    auto size = 12 * dpi;

    auto b = draw_text(cr, 0, 0, text, size, false, set->font, -1, 0, {0, 0, 0, 1}, false);
    draw_text(cr,
        c->real_bounds.x + 12 * dpi,
        c->real_bounds.y + c->real_bounds.h * .5 - b.h * .5, text, size, true, set->font, -1, 0, {0, 0, 0, 1},  false);
}

static bool dock_button_is_active(Dock *dock, Container *c) {
    TRACY_ZONE;
    if (!dock || !c || c->name.empty())
        return false;
    if (c->name == "super")
        return dock->applications != nullptr;
    if (c->name == "tiling_info")
        return dock->tiling_info != nullptr;
    if (c->name == "extra")
        return dock->extra != nullptr;
    if (c->name == "tiling")
        return dock->tiling != nullptr;
    if (c->name == "bluetooth")
        return dock->bluetooth != nullptr;
    if (c->name == "wifi")
        return dock->wifi != nullptr;
    if (c->name == "brightness")
        return dock->brightness != nullptr;
    if (c->name == "volume")
        return dock->volume != nullptr;
    if (c->name == "battery")
        return dock->battery != nullptr;
    if (c->name == "date")
        return dock->date_menu != nullptr;
    return false;
}

static void paint_bubbly_button_bg(Container *root, Container *c) {
    TRACY_ZONE;
    auto dock = (Dock *) root->user_data;
    auto mylar = dock->window;
    auto ctx = mylar->raw_window->drawing_context;
    const double dpi = mylar->raw_window->dpi;
    const Bounds bounds = c->real_bounds;
    const double origin_x = std::floor(bounds.x);
    const double origin_y = std::floor(bounds.y);
    const int surf_w = (int) std::ceil(bounds.x + bounds.w - origin_x);
    const int surf_h = (int) std::ceil(bounds.y + bounds.h - origin_y);
    if (surf_w <= 0 || surf_h <= 0)
        return;

    const bool pressed = c->state.mouse_pressing;
    const bool hovered = c->state.mouse_hovering;
    const bool active = dock_button_is_active(dock, c);
    const long now = get_current_time_in_ms();

    double hover_amount = 0.0;
    double active_amount = 0.0;
    bool still_animating = false;
    cairo_surface_t *surf = nullptr;
    {
        std::lock_guard<std::mutex> lock(bubbly_button_cache_mutex);
        auto &state = bubbly_button_caches[dock][c];
        const double dt = state.last_anim_time == 0
            ? 0.016
            : std::clamp((now - state.last_anim_time) / 1000.0, 0.0, 0.05);
        state.last_anim_time = now;
        const double step = dt * 12.0;
        const double hover_target = hovered ? 1.0 : 0.0;
        const double active_target = active ? 1.0 : 0.0;
        state.hover_amount += std::clamp(hover_target - state.hover_amount, -step, step);
        state.active_amount += std::clamp(active_target - state.active_amount, -step, step);
        hover_amount = state.hover_amount;
        active_amount = state.active_amount;
        still_animating = std::abs(hover_amount - hover_target) > 0.001 ||
                          std::abs(active_amount - active_target) > 0.001;

        const double pane_alpha = pressed ? 1.0 : std::max(hover_amount, active_amount);
        if (pane_alpha <= 0.001) {
            if (still_animating)
                windowing::redraw(mylar->raw_window);
            return;
        }

        const bool flat = dock_style.load() == DockStyle::BubblyFlat;
        const double line_w = std::max(1.0, std::floor(1.0 * dpi));
        Bounds btn = bounds;
        btn.x += line_w;
        btn.w = std::max(0.0, btn.w - line_w * 2);

        const double spotlight_cx = hover_amount > 0.001
            ? std::clamp((double) root->mouse_current_x, btn.x, btn.x + btn.w)
            : -1.0;

        BubblyButtonState::Key key;
        key.surf_w = surf_w;
        key.surf_h = surf_h;
        key.btn_dx = (int) std::lround((bounds.x - origin_x) * 100.0);
        key.btn_dy = (int) std::lround((bounds.y - origin_y) * 100.0);
        key.btn_w = (int) std::lround(bounds.w * 100.0);
        key.btn_h = (int) std::lround(bounds.h * 100.0);
        key.dpi_q = (int) std::lround(dpi * 100.0);
        key.hover_q = (int) std::lround(hover_amount * 255.0);
        key.active_q = (int) std::lround(active_amount * 255.0);
        key.pane_alpha_q = (int) std::lround(pane_alpha * 255.0);
        key.spotlight_x = spotlight_cx >= 0.0 ? (int) std::lround(spotlight_cx - origin_x) : -1;
        key.pressed = pressed;
        key.flat = flat;
        key.valid = true;

        bool size_changed = !state.surf || cairo_image_surface_get_width(state.surf) != surf_w ||
                            cairo_image_surface_get_height(state.surf) != surf_h;
        if (size_changed || !(state.key == key)) {
            if (size_changed) {
                if (state.surf)
                    cairo_surface_destroy(state.surf);
                state.surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, surf_w, surf_h);
            }
            cairo_t *cr = cairo_create(state.surf);
            cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
            cairo_paint(cr);
            cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
            cairo_translate(cr, -origin_x, -origin_y);

            bubbly_pane(cr, dpi, btn, active_amount, pressed, pane_alpha, false, Bounds());
            if (hover_amount > 0.001) {
                bubbly_paint_hottrack_glow(cr, dpi, btn, spotlight_cx, kDefaultBubblyHotTrack,
                                           hover_amount * (pressed ? 0.65 : 1.0));
            }
            if (!flat)
                bubbly_paint_gloss(cr, dpi, btn, active_amount, pressed, pane_alpha);

            cairo_destroy(cr);
            cairo_surface_mark_dirty(state.surf);
            drawing::invalidate_surface(state.surf);
            state.key = key;
        }
        surf = state.surf;

        ctx->save();
        ctx->rectangle(origin_x, origin_y, surf_w, surf_h);
        ctx->clip_path();
        ctx->set_source_surface(surf, origin_x, origin_y);
        ctx->paint_source();
        ctx->restore();
    }

    if (still_animating)
        windowing::redraw(mylar->raw_window);
}

static void paint_button_bg(Container *root, Container *c) {
    TRACY_ZONE;
    if (dock_is_bubbly()) {
        paint_bubbly_button_bg(root, c);
        return;
    }
    auto dock = (Dock *) root->user_data;
    auto mylar = dock->window;
    auto cr = mylar->raw_window->drawing_context;
    if (c->state.mouse_pressing) {
        cr->rectangle(c->real_bounds.x, c->real_bounds.y, c->real_bounds.w, c->real_bounds.h);
        cr->set_source_rgba(1, 1, 1, .2);
        cr->fill();
    } else if (c->state.mouse_hovering) {
        cr->rectangle(c->real_bounds.x, c->real_bounds.y, c->real_bounds.w, c->real_bounds.h);
        cr->set_source_rgba(1, 1, 1, .3);
        cr->fill();
    }
}

static std::string get_date() {
    TRACY_ZONE;
    auto local = datetime::now_tm();
    char weekday[32], date[64];
    std::strftime(weekday, sizeof(weekday), "%A", &local);
    std::strftime(date, sizeof(date), "%B %m/%d/%Y", &local);
    return datetime::clock_text(local) + " — " + weekday + "\n" + date;
}

static constexpr int brightness_osd_w = 220;
static constexpr int brightness_osd_h = 44;

// Called with the dock app's mutex held (container events).
static void brightness_osd_show(Dock *dock, Container *anchor) {
    TRACY_ZONE;
    if (dock->brightness_osd) {
        windowing::redraw(dock->brightness_osd->raw_window);
        return;
    }
    auto mylar = dock->window;
    // Another menu is open (its grab owns the pointer); don't stack on top of it.
    if (mylar->popup_window)
        return;
    auto dpi = mylar->raw_window->dpi;
    RawWindowSettings settings = make_icon_anchored_popup_settings(anchor, dpi, brightness_osd_w, brightness_osd_h);
    settings.passive = true;
    dock->brightness_osd = open_mylar_popup(mylar, settings);
    if (!dock->brightness_osd)
        return;
    auto root = dock->brightness_osd->root;
    root->skip_delete = true;
    root->user_data = dock;
    root->wanted_bounds.w = FILL_SPACE;
    root->wanted_bounds.h = FILL_SPACE;
    root->on_closed = [](Container *root) {
        auto dock = (Dock *) root->user_data;
        dock->brightness_osd = nullptr;
    };
    root->when_paint = [](Container *root, Container *c) {
        auto dock = (Dock *) root->user_data;
        auto rw = dock->brightness_osd->raw_window;
        auto cr = rw->drawing_context;
        auto dpi = rw->dpi;

        auto b = c->real_bounds;
        paint_popup_background(cr, b, dpi);
        RGBA ink = {.12, .17, .24, 1};
        int level = (int) std::round(std::clamp(cached_brightness(dock->creation_settings.monitor_name), 0.0f, 100.0f));

        auto ico = draw_text(cr, 0, 0, "", 12 * dpi, false, icon_font);
        draw_text(cr, b.x + 14 * dpi, b.y + b.h * .5 - ico.h * .5, "", 12 * dpi, true, icon_font, -1, -1, ink);

        std::string text = std::to_string(level) + "%";
        auto widest = draw_text(cr, 0, 0, "100%", 10 * dpi, false, set->font);
        auto tb = draw_text(cr, 0, 0, text, 10 * dpi, false, set->font);
        double text_right = b.right() - 14 * dpi;
        draw_text(cr, text_right - tb.w, b.y + b.h * .5 - tb.h * .5, text, 10 * dpi, true, set->font, -1, -1, ink);

        double track_x = b.x + 14 * dpi + ico.w + 12 * dpi;
        double track_w = text_right - widest.w - 12 * dpi - track_x;
        double track_h = std::round(6 * dpi);
        double track_y = b.y + b.h * .5 - track_h * .5;
        if (track_w > 0) {
            drawRoundedRect(cr, track_x, track_y, track_w, track_h, track_h * .5, 1.0);
            set_argb(cr, {0, 0, 0, .1});
            cr->fill();
            double fill_w = track_w * level / 100.0;
            if (fill_w >= track_h) {
                drawRoundedRect(cr, track_x, track_y, fill_w, track_h, track_h * .5, 1.0);
                set_argb(cr, accent);
                cr->fill();
            }
        }
    };
    windowing::redraw(dock->brightness_osd->raw_window);
}

// Called with the dock app's mutex held (container events).
// Closing the popup lets Hyprland drive the fade-out snapshot so the drop shadow fades with it.
static void brightness_osd_fade_out(Dock *dock) {
    TRACY_ZONE;
    auto osd = dock->brightness_osd;
    if (!osd)
        return;
    dock->brightness_osd = nullptr;
    if (dock->window->popup_window == osd)
        dock->window->popup_window = nullptr;
    windowing::close_window(osd->raw_window);
}

static void set_master_volume(float amount) {
    TRACY_ZONE;
    //notify("set master");
    audio([amount]() {
        for (auto client : audio_clients) {
            if (client->is_master_volume()) {
            //notify(fz("{}", amount / 100.0f));
                client->set_volume(amount / 100.0f);
            }
        }
    });
}

Container *simple_dock_item(Container *root, std::function<std::string()> ico, std::function<std::string()> text = nullptr,
                            std::function<std::string()> layout_text = nullptr) {
    TRACY_ZONE;
    if (!layout_text)
        layout_text = text;
    auto c = root->child(40, FILL_SPACE);
    /*if (dock->vertical) {
        c->type = ::vbox;
        c->wanted_bounds = Bounds(0, 0, FILL_SPACE, 40);
    } else {
        c->type = ::hbox;
        c->wanted_bounds = Bounds(0, 0, 40, FILL_SPACE);
    }*/
    static int tex_size = 8;
    c->when_paint = [ico, text, layout_text](Container *root, Container *c) {
        auto dock = (Dock *) root->user_data;
        auto mylar = dock->window;
        auto cr = mylar->raw_window->drawing_context;
        const double dpi = mylar->raw_window->dpi;
        paint_button_bg(root, c);

        auto ico_bounds = draw_text(cr, c, ico(), 12 * dpi, false, icon_font);
        auto b = draw_text(cr,
            c->real_bounds.x + 10, c->real_bounds.y + c->real_bounds.h * .5 - ico_bounds.h * .5,
            ico(), 12 * dpi, true, icon_font);
        if (text) {
            auto visual_text = text();
            auto tb = draw_text(cr, c, visual_text, tex_size * dpi, false);
            auto layout_bounds = draw_text(cr, c, layout_text(), tex_size * dpi, false);
            draw_text(cr,
                c->real_bounds.x + 20 + b.w + (layout_bounds.w - tb.w) * .5,
                c->real_bounds.y + c->real_bounds.h * .5 - tb.h * .5,
                visual_text, tex_size * dpi, true);
        }
    };
    c->when_mouse_motion = [](Container *root, Container *c) {
        if (!dock_is_bubbly())
            return;
        auto dock = (Dock *) root->user_data;
        if (dock && dock->window && dock->window->raw_window)
            windowing::redraw(dock->window->raw_window);
    };
    c->pre_layout = [ico, layout_text](Container *root, Container *c, const Bounds &b) {
        auto dock = (Dock *) root->user_data;
        auto mylar = dock->window;
        auto cr = mylar->raw_window->drawing_context;
        auto bounds = draw_text(cr, c, ico(), 12 * mylar->raw_window->dpi, false, icon_font);
        if (layout_text)
            bounds.w += draw_text(cr, c, layout_text(), tex_size * mylar->raw_window->dpi, false).w + 10;

        c->wanted_bounds.w = bounds.w + 20;
    };

    return c;
}

// Right click menu on a dock status item: one entry that opens its Settings page.
static void settings_page_right_click(Container *root, std::string label, std::string page) {
    TRACY_ZONE;
    auto dock = (Dock *) root->user_data;
    float dpi = dock->window->raw_window->dpi;
    float yoff = root->mouse_current_y;
    main_thread([label, page, dpi, yoff] {
        auto m = mouse();
        std::vector<PopOption> options;
        PopOption pop;
        pop.text = label;
        pop.icon_left = "\uE713";
        pop.is_text_icon = true;
        pop.on_clicked = [page]() {
            settings::start(page, false);
        };
        options.push_back(pop);
        popup::open(options,
            m.x - (277 * .5) + 1.4,
            m.y - (yoff / dpi) - 5 - popup::menu_height(options));
    });
}

static void icons_right_click(int startoff, int cw, std::string uuid, float dpi, float yoff) {
    TRACY_ZONE;
    main_thread([startoff, cw, uuid, dpi, yoff] {
        auto m = mouse();
        std::vector<PopOption> root;
        {
            PopOption pop;
            pop.text = "Add a pin";
            pop.icon_left = "\ue70f";
            pop.is_text_icon = true;
            pop.on_clicked = []() {
                edit_pin::open("", "", "");
            };
            root.push_back(pop);
        }
        {
            PopOption pop;
            pop.text = "Settings";
            pop.icon_left = "\uE713";
            pop.is_text_icon = true;
            pop.on_clicked = []() {
                settings::start("Dock");
            };
            root.push_back(pop);
        }
        popup::open(root,
            m.x - (277 * .5) + 1.4,
            m.y - (yoff / dpi) - 5 - popup::menu_height(root));
    });
}

static void launch_pin(Pin *pin, bool pulse = true);

static void pinned_right_click(int cid, int startoff, int cw, std::string uuid, Pin *pin, float dpi, float yoff, std::string full_icon_path) {
    TRACY_ZONE;
    main_thread([cid, startoff, cw, uuid, pin, dpi, yoff, full_icon_path] {
        auto m = mouse();
        std::vector<PopOption> root;
        auto stacking_rule = pin->stacking_rule;
        {
            PopOption pop;
            pop.text = stacking_rule;
            pop.icon_left = full_icon_path;
            pop.on_clicked = [uuid]() {
                for (auto d : active_docks()) {
                    if (auto icons = container_by_name("icons", d->window->root)) {
                        for (auto p : icons->children) {
                            auto pin = (Pin*)p->user_data;
                            if (p->uuid == uuid) {
                                {
                                    std::lock_guard<std::mutex> lock(d->app->mutex);
                                    launch_pin(pin);
                                }
                                windowing::redraw(d->window->raw_window);
                            }
                        }
                    }
                }
            };
            root.push_back(pop);
        }
        if (pin->pinned) {
            PopOption pop;
            pop.text = "Edit pin";
            pop.icon_left = "\uE713";
            pop.is_text_icon = true;
            pop.on_clicked = [stacking_rule]() {
                // go through the dock and find the first pin to match the stacking rule and copy over the data then, when edit done
                // call docK::edit_pin(original_stacking_rule, new_stacking_rule, new_command, new_icon);
                for (auto d : active_docks()) {
                    if (auto icons = container_by_name("icons", d->window->root)) {
                        for (auto p : icons->children) {
                            auto pin = (Pin*)p->user_data;
                            if (pin->stacking_rule == stacking_rule) {
                                edit_pin::open(pin->stacking_rule, pin->icon, pin->command);
                                break;
                            }
                        }
                    }
                }
            };
            root.push_back(pop);
        }
        const bool allow_pin = !stacking_rule.empty() && stacking_rule != edit_pin::kAppId;
        if (pin->pinned || allow_pin) {
            PopOption pop;
#ifdef PROBLEMS
            assert(false && "Pin could've been destroyed");
#endif
            std::string pin_text;
            if (pin->pinned) {
                pop.text = "Unpin";
                pop.icon_left = "\uE77A";
            } else {
                pop.text = "Pin";
                pop.icon_left = "\uE718";
                pin_text = pop.text;
            }
            pop.is_text_icon = true;
            auto text = pop.text;
            pop.on_clicked = [text, stacking_rule, pin_text]() {
                for (auto d : active_docks()) {
                    if (auto icons = container_by_name("icons", d->window->root)) {
                        for (auto p : icons->children) {
                            auto pin = (Pin*)p->user_data;
                            if (pin->stacking_rule == stacking_rule) {
                                pin->pinned = text == pin_text;
                            }
                        }
                    }
                }
                for (auto d : active_docks()) {
                    if (auto icons = container_by_name("icons", d->window->root)) {
                        write_saved_pins_to_file(icons);
                        break;
                    }
                }
                dock::redraw();
            };
            root.push_back(pop);
        }
        if (!pin->windows.empty()) {
            {
                PopOption pop;
                if (pin->windows.size() == 1) {
                    pop.text = "End task";
                } else {
                    pop.text = "End tasks";
                }
                pop.icon_left = "\uF140";
                pop.is_text_icon = true;
                auto text = pop.text;
                pop.on_clicked = [text, stacking_rule, uuid]() {
                    for (auto d : active_docks()) {
                        if (auto icons = container_by_name("icons", d->window->root)) {
                            for (auto p : icons->children) {
                                auto pin = (Pin*)p->user_data;
                                if (text == "End task") {
                                    if (p->uuid == uuid) {
                                        for (auto client : pin->windows) {
                                            auto pid = hypriso->get_pid(client.cid);
                                            if (pid != -1) {
                                                kill(pid, SIGKILL);
                                            }
                                        }
                                    }
                                } else {
                                    if (pin->stacking_rule == stacking_rule) {
                                        for (auto client : pin->windows) {
                                            auto pid = hypriso->get_pid(client.cid);
                                            if (pid != -1) {
                                                kill(pid, SIGKILL);
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                };
                root.push_back(pop);
            }
            {
                PopOption pop;
                if (pin->windows.size() == 1) {
                    pop.text = "Close window";
                } else {
                    pop.text = "Close windows";
                }
                pop.is_text_icon = true;
                pop.icon_left = "\uE10A";
                auto text = pop.text;
                pop.on_clicked = [text, stacking_rule, uuid]() {
                    for (auto d : active_docks()) {
                        if (auto icons = container_by_name("icons", d->window->root)) {
                            for (auto p : icons->children) {
                                auto pin = (Pin*)p->user_data;
                                if (text == "Close window") {
                                    if (p->uuid == uuid) {
                                        for (auto client : pin->windows) {
                                            close_window(client.cid);
                                        }
                                    }
                                } else {
                                    if (pin->stacking_rule == stacking_rule) {
                                        for (auto client : pin->windows) {
                                            close_window(client.cid);
                                        }
                                    }
                                }
                            }
                        }
                    }
                };
                root.push_back(pop);
            }
        }

        std::vector<PopOption> tasks;
        for (const auto &action : desktop_actions_for_wm_class(stacking_rule)) {
            PopOption pop;
            pop.text = action.name;
            pop.icon_left = action.icon;
            auto exec = action.exec;
            pop.on_clicked = [exec]() {
                launch_command(exec);
            };
            tasks.push_back(std::move(pop));
        }

        const int menu_x = m.x - startoff + cw * .5 - (277 * .5) + 1.4;
        if (!tasks.empty()) {
            popup::open_tasks_menu("Tasks", tasks, root, menu_x,
                                   m.y - (yoff / dpi) - 5 - popup::tasks_menu_height(tasks, root));
        } else {
            popup::open(root, menu_x, m.y - (yoff / dpi) - 5 - popup::menu_height(root));
        }
    });
}

static void draw_clip_begin(drawing::Context *cr, const Bounds &b) {
    cr->save();
    set_rect(cr, b);
    cr->clip_path();
}

void draw_clip_end(drawing::Context *cr) {
    cr->reset_clip();
    cr->restore();
}

static Bounds pin_thumbnail_bounds(Container *pin_container, Dock *dock, bool use_layout_target = false) {
    TRACY_ZONE;
    Bounds b = pin_container->real_bounds;
    auto *pin = (Pin *) pin_container->user_data;
    // While the dock animates a reflow, anchor to the position the icon is
    // moving to so the preview ends up on the icon instead of its old spot.
    if (use_layout_target && pin && pin->natural_position_x != INT_MAX)
        b.x = pin->natural_position_x;
    if (dock && dock->window && dock->window->raw_window && dock->window->raw_window->dpi > 0)
        b.scale(1.0f / dock->window->raw_window->dpi);
    return b;
}

static std::vector<int> pin_window_ids(Pin *pin) {
    TRACY_ZONE;
    std::vector<int> ids;
    ids.reserve(pin->windows.size());
    for (const auto &window : pin->windows)
        ids.push_back(window.cid);
    // Previews keep a stable creation-time order. pin->windows is reordered by
    // focus (see dock::on_activated) for title/activation purposes, but the
    // thumbnail strip should not jump around when the active window changes.
    std::sort(ids.begin(), ids.end());
    return ids;
}

static constexpr long kLaunchPretendMs = 10000;

// How strongly the pretend "window exists" indicator should show, 0 when the
// pin isn't launching. Clears the launch once a real window has arrived.
static double pin_launch_amount(Pin *pin) {
    TRACY_ZONE;
    if (pin->launch_attempt_time == 0)
        return 0;
    if (!pin->windows.empty()) {
        pin->launch_attempt_time = 0;
        return 0;
    }
    const long elapsed = get_current_time_in_ms() - pin->launch_attempt_time;
    if (elapsed >= kLaunchPretendMs) {
        pin->launch_attempt_time = 0;
        return 0;
    }
    if (dock_is_bubbly() || elapsed <= 2000)
        return 1.0;
    const double phase = std::abs((elapsed % 1000) - 500L) / 500.0;
    return 0.3 + 0.7 * phase;
}

static long pin_zoom_end(const Pin *pin) {
    if (!pin->zoom_start)
        return 0;
    if (pin->zoom_auto_release_duration > 0)
        return pin->zoom_start + pin->zoom_duration + 100 + pin->zoom_auto_release_duration;
    return pin->zoom_start + pin->zoom_duration;
}

static double pin_press_amount(const Pin *pin, long now) {
    TRACY_ZONE;
    if (!pin->zoom_start)
        return 0;
    if (pin->zoom_pressed && pin->zoom_auto_release_duration > 0) {
        const long press_end = pin->zoom_start + pin->zoom_duration;
        if (now < press_end) {
            const double t = std::clamp((now - pin->zoom_start) / (double) pin->zoom_duration, 0.0, 1.0);
            return 1.0 - (1.0 - pin->zoom_from) * (1.0 - t) * (1.0 - t);
        }
        const long release_start = press_end + 100;
        if (now < release_start)
            return 1.0;
        const double t = std::clamp((now - release_start) / (double) pin->zoom_auto_release_duration, 0.0, 1.0);
        return 1.0 - t;
    }
    const double t = std::clamp((now - pin->zoom_start) / (double) pin->zoom_duration, 0.0, 1.0);
    if (pin->zoom_pressed)
        return 1.0 - (1.0 - pin->zoom_from) * (1.0 - t) * (1.0 - t);
    return pin->zoom_from * (1.0 - t);
}

static void press_pin(Pin *pin) {
    TRACY_ZONE;
    const long now = get_current_time_in_ms();
    pin->zoom_from = pin_press_amount(pin, now);
    pin->zoom_start = now;
    pin->zoom_duration = 100;
    pin->zoom_auto_release_duration = 0;
    pin->zoom_pressed = true;
}

static void release_pin(Pin *pin, long duration) {
    TRACY_ZONE;
    if (!pin->zoom_pressed || pin->zoom_auto_release_duration > 0)
        return;
    const long now = get_current_time_in_ms();
    pin->zoom_from = pin_press_amount(pin, now);
    // Winbar freezes the current press depth for the remaining press time
    // plus 100 ms before starting the linear release.
    pin->zoom_start = std::max(now, pin->zoom_start + pin->zoom_duration) + 100;
    pin->zoom_duration = duration;
    pin->zoom_pressed = false;
}

static bool click_pin(Pin *pin, long release_duration = 85) {
    TRACY_ZONE;
    const long now = get_current_time_in_ms();
    // Keep an active physical press or its release animation uninterrupted.
    if (pin->zoom_auto_release_duration == 0 && (pin->zoom_pressed || (pin->zoom_start && now < pin->zoom_start + pin->zoom_duration)))
        return false;
    pin->zoom_from = pin_press_amount(pin, now);
    pin->zoom_start = now;
    pin->zoom_duration = 100;
    pin->zoom_auto_release_duration = release_duration;
    pin->zoom_pressed = true;
    return true;
}

static double pin_icon_scale(const Pin *pin, long now) {
    TRACY_ZONE;
    const double scale = 1.0 - 0.19 * pin_press_amount(pin, now);
    if (!pin->launch_attempt_time || !pin->pulse_on_launch)
        return scale;
    const long elapsed = now - pin->launch_attempt_time;
    const double phase = std::abs((elapsed % 500) - 250L) / 250.0;
    return (scale + 0.61 + 0.22 * phase) * 0.5;
}

// winbar's bounce_slam_animation: a quick dip (or hop) and a slower return,
// played over the first quarter of kBounceMs.
static constexpr float kBounceMs = 2000.2f;
// How far the icon moves, in logical pixels.
static constexpr float kBounceDistance = 2.f;
static std::vector<float> bounce_curve = { 0, 0, 0, 0, 0.121, 0.256, 0.40800000000000003, 0.579, 0.779, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0.952, 0.847, 0.732, 0.605, 0.469, 0.32199999999999995, 0.16600000000000004, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };

// Vertical icon offset in pixels (positive is down). Ends the bounce once done.
static double pin_bounce_offset(Pin *pin, double dpi) {
    TRACY_ZONE;
    if (pin->bounce_start == 0)
        return 0;
    const long elapsed = get_current_time_in_ms() - pin->bounce_start;
    if (elapsed < 0)
        return 0;
    if (elapsed >= kBounceMs || pin->windows.empty()) {
        pin->bounce_start = 0;
        return 0;
    }
    double offset = pull(bounce_curve, elapsed / kBounceMs) * kBounceDistance * dpi;
    return pin->bounce_up ? -offset : offset;
}

static void launch_pin(Pin *pin, bool pulse) {
    TRACY_ZONE;
    if (pin->windows.empty()) {
        pin->pulse_on_launch = pulse || (pin->launch_attempt_time && pin->pulse_on_launch);
        pin->launch_attempt_time = get_current_time_in_ms();
    }
    launch_command(pin->command);
}

static void cancel_hover_timer(Dock *dock, Pin *pin) {
    TRACY_ZONE;
    if (pin->hover_timer_fd != -1 && dock) {
        windowing::timer_stop(dock->app, pin->hover_timer_fd);
        pin->hover_timer_fd = -1;
    }
    delete (HoverTimerData *) pin->hover_timer_data;
    pin->hover_timer_data = nullptr;
}

static void sync_thumbnails(Dock *dock, Container *icons) {
    TRACY_ZONE;
    for (auto pin_container : icons->children) {
        auto *pin = (Pin *) pin_container->user_data;
        if (!pin)
            continue;
        auto ids = pin_window_ids(pin);
        auto icon = pin_thumbnail_bounds(pin_container, dock, true);
        const auto source = pin_container->uuid;
        main_thread([source, ids = std::move(ids), icon]() {
            dock_thumbnails::refresh_if_open(source, ids, icon);
        });
    }
}

static std::string cache_xwayland_window_icon(int cid, const std::string &key);
static void set_resolved_window_icon(int cid, const std::string &icon);

static void create_pinned_icon(Container *icons, std::string stack_rule, std::string command, std::string icon, Window *window = nullptr) {
    TRACY_ZONE;
    auto ch = icons->child(::absolute, FILL_SPACE, FILL_SPACE);
    auto pin = new Pin;
    for (auto icon : icons->children) {
        auto icon_data = (Pin *) icon->user_data;
        if (icon != ch && icon_data->pinned && stack_rule == icon_data->stacking_rule) {
            pin->pinned = true;
        }
    }
    pin->stacking_rule = stack_rule;
    pin->command = command;
    pin->icon = icon;
    if (window) {
        pin->windows.push_back(*window);
        // ch should be moved to right behind the last matching stacking rule
        for (int i = 0; i < (int) icons->children.size(); i++) {
            if (ch == icons->children[i]) {
                icons->children.erase(icons->children.begin() + i);
            }
        }
        bool readded = false;
        for (int i = icons->children.size() - 1; i >= 0; i--) {
            auto ch_pin = (Pin*)icons->children[i]->user_data;
            if (ch_pin->stacking_rule == stack_rule) {
                readded = true;
                icons->children.insert(icons->children.begin() + i + 1, ch);
                break;
            }
        }
        if (!readded) {
            icons->children.push_back(ch);
        }
    } else
        pin->pinned = true;
    ch->user_data = pin;
    ch->when_drag_end_is_click = false;
    ch->minimum_x_distance_to_move_before_drag_begins = 3;
    ch->minimum_y_distance_to_move_before_drag_begins = 10;
    ch->when_paint = paint {
        auto dock = (Dock*)root->user_data;
        if (!dock || !dock->window || !dock->window->raw_window || !dock->window->raw_window->drawing_context)
            return;

        Pin* pin = (Pin*)c->user_data;
        auto mylar = dock->window;
        auto cr = mylar->raw_window->drawing_context;

        auto backup = c->real_bounds;
        {
            auto b = backup;
            c->real_bounds = b.intersection(c->parent->real_bounds);
        }
        defer(c->real_bounds = backup);

        bool is_active = false;
        for (auto window : pin->windows)
            if (window.cid == active_cid)
                is_active = true;

        const int windows_count = (int) pin->windows.size();
        const bool pressed = c->state.mouse_pressing;
        const bool hovered = c->state.mouse_hovering;
        const double animation_seconds = std::clamp((get_current_time_in_ms() - pin->background_animation_time) / 1000.0, 0.0, 0.05);
        pin->background_animation_time = get_current_time_in_ms();
        const double animation_step = animation_seconds * 12.0;
        pin->hover_amount += std::clamp((hovered ? 1.0 : 0.0) - pin->hover_amount, -animation_step, animation_step);
        pin->active_amount += std::clamp((is_active ? 1.0 : 0.0) - pin->active_amount, -animation_step, animation_step);
        const double eased_active = pin->active_amount * pin->active_amount * (3.0 - 2.0 * pin->active_amount);
        const double launch_amount = pin_launch_amount(pin);
        pin_track_window_count(pin, get_current_time_in_ms());
        const bool bubbly = dock_is_bubbly();

        if (bubbly && !c->state.mouse_dragging)
            paint_bubbly_icon_background(root, c, pin, cr, mylar->raw_window->dpi, is_active, launch_amount);

        // Ported from winbar's paint_icon_background: the background pane is
        // only shown while pressed/hovered, or while one of the pinned windows
        // is active. It gets a subtle left-to-right shading compared to the
        // flat rectangle the dock used to draw.
        if (!bubbly && (pressed || pin->hover_amount > 0.001 || pin->active_amount > 0.001)) {
            RGBA pane_left, pane_middle, pane_right;
            if (pressed) {
                auto base = color_dock_sel_press_color();
                pane_left = darken_dock_color(base, 20);
                pane_middle = windows_count > 1 ? darken_dock_color(base, 36) : pane_left;
                pane_right = windows_count > 1 ? darken_dock_color(base, 31) : pane_left;
            } else if (hovered) {
                auto base = color_dock_sel_hover_color();
                pane_left = darken_dock_color(base, 15);
                pane_middle = windows_count > 1 ? darken_dock_color(base, 34) : pane_left;
                pane_right = windows_count > 1 ? darken_dock_color(base, 28) : pane_left;
            } else if (pin->hover_amount > pin->active_amount) {
                auto base = color_dock_sel_active_color();
                auto target_left = darken_dock_color(color_dock_sel_hover_color(), 15);
                auto target_middle = windows_count > 1 ? darken_dock_color(color_dock_sel_hover_color(), 34) : target_left;
                auto target_right = windows_count > 1 ? darken_dock_color(color_dock_sel_hover_color(), 28) : target_left;
                pane_left = target_left; pane_middle = target_middle; pane_right = target_right;
                (void)base;
            } else {
                auto base = color_dock_sel_active_color();
                pane_left = darken_dock_color(base, 10);
                pane_middle = windows_count > 1 ? darken_dock_color(pane_left, 20) : pane_left;
                pane_right = windows_count > 1 ? darken_dock_color(pane_left, 15) : pane_left;
            }
            paint_dock_icon_pane(cr, c->real_bounds, mylar->raw_window->dpi,
                                 pane_left, pane_middle, pane_right);
        }
        const double label_t = std::clamp(pin->label_amount, 0.0, 1.0);
        // Ease in-out so the icon glides instead of moving linearly.
        const double label_eased = label_t * label_t * (3.0 - 2.0 * label_t);
        // The label only fades in. While closing, the pin has already shrunk
        // and the title would wrap, so it is hidden as the icon slides back.
        const bool label_wanted = !pin->windows.empty() && labels && !merge_windows.load();
        const bool none = label_t <= 0.0 || !label_wanted;

        int offx = 0;
        if (icons_loaded) {
            auto ico_surf = pin->icon_surf;
            if (ico_surf) {
                auto h = cairo_image_surface_get_height(ico_surf);
                auto w = cairo_image_surface_get_width(ico_surf);
                // Center within the icon-only width (the pin may already have
                // grown for its label), then slide toward the label position.
                const double dpi = mylar->raw_window->dpi;
                double icon_cell_w = std::min((double) c->real_bounds.w, (double) (bubbly ? 60 : 50) * dpi);
                if (bubbly && windows_count >= 2) {
                    // Center inside the front glass pane (excluding stacked right tabs).
                    const double diff = std::round(4.0 * dpi);
                    icon_cell_w = std::max((double) w, icon_cell_w - diff * (windows_count >= 3 ? 2.0 : 1.0));
                }
                const double centered_x = c->real_bounds.x + icon_cell_w * .5 - w * .5;
                const double labeled_x = c->real_bounds.x + 10;
                double ix = std::round(centered_x + (labeled_x - centered_x) * label_eased);
                double iy = std::round(c->real_bounds.y + c->real_bounds.h * .5 - h * .5);
                iy += pin_bounce_offset(pin, mylar->raw_window->dpi);
                const double scale = pin_icon_scale(pin, get_current_time_in_ms());
                auto shadow_surf = pin->icon_shadow_surf;
                auto paint_icon = [&]() {
                    if (shadow_surf) {
                        const double pad_x = (cairo_image_surface_get_width(shadow_surf) - w) * .5;
                        const double pad_y = (cairo_image_surface_get_height(shadow_surf) - h) * .5;
                        cr->set_source_surface(shadow_surf, ix - pad_x, iy - pad_y);
                        cr->paint_source();
                    }
                    cr->set_source_surface(ico_surf, ix, iy);
                    cr->paint_source();
                };
                if (scale != 1.0) {
                    // Shrink toward the icon's own center.
                    const double cx = ix + w * .5;
                    const double cy = iy + h * .5;
                    cr->save();
                    cr->translate(cx, cy);
                    cr->scale(scale, scale);
                    cr->translate(-cx, -cy);
                    paint_icon();
                    cr->restore();
                } else {
                    paint_icon();
                }
                auto wi = cairo_image_surface_get_height(ico_surf);
                offx = wi;
            }
        }

        if (!none) {
            const RGBA label_color(1, 1, 1, label_eased);
            std::string title = pin->stacking_rule;
            if (!pin->windows.empty())
                title = pin->windows[0].title;
            auto bc = c->real_bounds;
            if (offx == 0) { // No Icon
                auto text_w = (pin->actual_w - 20) * PANGO_SCALE;
                auto b = draw_text(cr, c, title, 9 * mylar->raw_window->dpi, false, set->font, text_w, c->real_bounds.h * PANGO_SCALE);
                draw_clip_begin(cr, bc);
                draw_text(cr, c->real_bounds.x + 10, c->real_bounds.y + c->real_bounds.h * .5 - b.h * .5, title, 9 * mylar->raw_window->dpi, true, set->font, text_w,
                          c->real_bounds.h * PANGO_SCALE, label_color);
                draw_clip_end(cr);
            } else {
                auto text_w = (pin->actual_w - offx - 30) * PANGO_SCALE;
                auto b = draw_text(cr, c, title, 9 * mylar->raw_window->dpi, false, set->font, text_w, c->real_bounds.h * PANGO_SCALE);
                draw_clip_begin(cr, bc);
                draw_text(cr, c->real_bounds.x + offx + 20, c->real_bounds.y + c->real_bounds.h * .5 - b.h * .5, title, 9 * mylar->raw_window->dpi, true, set->font, text_w, c->real_bounds.h * PANGO_SCALE, label_color);
                draw_clip_end(cr);
            }
        }

        if (bubbly) {
            // Bubbly has no highlight bar; its panes show the windows.
        } else if (windows_count > 0) {
            auto accent_color = color_dock_sel_accent_color();
            auto bar_left = accent_color;
            auto bar_middle = windows_count > 1 ? darken_dock_color(accent_color, 20) : accent_color;
            auto bar_right = windows_count > 1 ? darken_dock_color(accent_color, 15) : accent_color;
            paint_dock_highlight_bar(cr, c->real_bounds, mylar->raw_window->dpi, std::max(pin->hover_amount, eased_active),
                                     bar_left, bar_middle, bar_right);
        } else if (launch_amount > 0) {
            // Pretend the window being launched already exists.
            auto accent_color = color_dock_sel_accent_color();
            accent_color.a *= launch_amount;
            paint_dock_highlight_bar(cr, c->real_bounds, mylar->raw_window->dpi, pin->hover_amount,
                                     accent_color, accent_color, accent_color);
        }
    };
    ch->when_mouse_motion = paint {
        // Bubbly's hover spotlight follows the pointer.
        if (!dock_is_bubbly())
            return;
        auto dock = (Dock *) root->user_data;
        if (dock && dock->window && dock->window->raw_window)
            windowing::redraw(dock->window->raw_window);
    };
    ch->when_mouse_enters_container = paint {
        Pin *pin = (Pin *) c->user_data;
        auto dock = (Dock *) root->user_data;
        if (!dock)
            return;

        // A drag-and-drop is passing over the icon. After a short hover,
        // raise its window so the drop can land there, or show the preview
        // so the user can pick which of its windows to raise.
        if (dock->window && dock->window->raw_window && dock->window->raw_window->dnd_hovering) {
            if (pin->windows.empty() || pin->hover_timer_fd != -1)
                return;
            auto *hover = new HoverTimerData{dock->app, c->uuid};
            pin->hover_timer_data = hover;
            pin->hover_timer_fd = windowing::timer(dock->app, kDndHoverMs, [](void *data) {
                auto *hover = (HoverTimerData *) data;
                std::vector<int> ids;
                Bounds icon;
                std::string source;
                bool still_dragging = false;
                for (auto d : active_docks()) {
                    if (d->app != hover->app)
                        continue;
                    if (auto icons = container_by_name("icons", d->window->root)) {
                        for (auto p : icons->children) {
                            if (p->uuid != hover->uuid)
                                continue;
                            auto *pin = (Pin *) p->user_data;
                            ids = pin_window_ids(pin);
                            icon = pin_thumbnail_bounds(p, d);
                            source = p->uuid;
                            still_dragging = p->state.mouse_hovering && d->window->raw_window->dnd_hovering;
                            pin->hover_timer_fd = -1;
                            pin->hover_timer_data = nullptr;
                            break;
                        }
                    }
                    break;
                }
                delete hover;
                if (ids.empty() || !still_dragging)
                    return;
                if (ids.size() == 1) {
                    const int cid = ids[0];
                    main_thread([cid]() {
                        if (overview::is_showing())
                            return;
                        if (show_desktop::is_opened())
                            show_desktop::stop_animation();
                        if (hypriso->is_hidden(cid))
                            hypriso->set_hidden(cid, false, true);
                        hypriso->bring_to_front(cid);
                        hypriso->hold_focus_during_dnd(cid);
                        dock_thumbnails::open({});
                    });
                } else {
                    main_thread([ids = std::move(ids), icon, source = std::move(source)]() {
                        dock_thumbnails::open(ids, icon, source);
                    });
                }
            }, hover);
            return;
        }

        if (pin->suppress_hover_preview)
            return;

        if (pin->windows.empty()) {
            // Nothing to preview; let any visible preview from a previous icon
            // close after the normal grace timeout instead of immediately.
            main_thread([]() {
                dock_thumbnails::end_dock_peek();
                dock_thumbnails::close();
            });
            return;
        }

        // The cursor returned to the icon, so keep any visible preview alive.
        // If a preview is already showing, switch it to this icon immediately
        // instead of waiting for the hover timer.
        auto ids = pin_window_ids(pin);
        auto icon = pin_thumbnail_bounds(c, dock);
        const auto source = c->uuid;
        main_thread([source, ids, icon]() {
            dock_thumbnails::keep_open();
            dock_thumbnails::refresh_if_open(source, ids, icon, true);
            if (ids.size() == 1 && dock_thumbnails::is_open())
                dock_thumbnails::begin_dock_peek(ids[0]);
            else
                dock_thumbnails::end_dock_peek();
        });

        if (pin->hover_timer_fd != -1)
            return;

        auto *hover = new HoverTimerData{dock->app, c->uuid};
        pin->hover_timer_data = hover;
        pin->hover_timer_fd = windowing::timer(dock->app, kHoverPreviewMs, [](void *data) {
            auto *hover = (HoverTimerData *) data;
            std::vector<int> ids;
            Bounds icon;
            std::string source;
            for (auto d : active_docks()) {
                if (d->app != hover->app)
                    continue;
                if (auto icons = container_by_name("icons", d->window->root)) {
                    for (auto p : icons->children) {
                        if (p->uuid != hover->uuid)
                            continue;
                        auto *pin = (Pin *) p->user_data;
                        ids = pin_window_ids(pin);
                        icon = pin_thumbnail_bounds(p, d);
                        source = p->uuid;
                        pin->hover_timer_fd = -1;
                        pin->hover_timer_data = nullptr;
                        break;
                    }
                }
                break;
            }
            delete hover;
            if (ids.empty())
                return;
            main_thread([ids = std::move(ids), icon, source = std::move(source)]() {
                dock_thumbnails::open(ids, icon, source);
                if (ids.size() == 1 && dock_thumbnails::is_open())
                    dock_thumbnails::begin_dock_peek(ids[0]);
            });
        }, hover);
    };
    ch->when_mouse_leaves_container = paint {
        Pin *pin = (Pin *) c->user_data;
        auto dock = (Dock *) root->user_data;
        cancel_hover_timer(dock, pin);
        pin->suppress_hover_preview = false;
        auto ids = pin_window_ids(pin);
        const int peek_cid = ids.size() == 1 ? ids[0] : -1;
        main_thread([peek_cid]() {
            if (peek_cid != -1)
                dock_thumbnails::end_dock_peek(peek_cid);
            dock_thumbnails::close();
        });
    };
    ch->when_mouse_down = paint {
        press_pin((Pin *) c->user_data);
        windowing::redraw(((Dock *) root->user_data)->window->raw_window);
    };
    ch->when_clicked = paint {
        Pin* pin = (Pin*)c->user_data;
        auto dock = (Dock*)root->user_data;
        auto mylar = dock->window;

        release_pin(pin, 85);
        windowing::redraw(mylar->raw_window);
        const auto windows_count = pin->windows.size();
        bool close_thumbnails_after_focus = false;
        std::vector<int> ids;
        if (c->state.mouse_button_pressed == BTN_LEFT) {
            cancel_hover_timer(dock, pin);
            if (windows_count > 1) {
                ids = pin_window_ids(pin);
                auto icon = pin_thumbnail_bounds(c, dock);
                auto source = c->uuid;
                main_thread([ids, icon, source = std::move(source)]() {
                    dock_thumbnails::open(ids, icon, source);
                });
            } else {
                // Suppress hover scheduling until the pointer leaves and
                // re-enters, including when this click dismisses an open preview.
                pin->suppress_hover_preview = true;
                if (windows_count == 1)
                    close_thumbnails_after_focus = true;
                else
                    main_thread([]() { dock_thumbnails::open({}); });
            }
        } else {
            main_thread([]() { dock_thumbnails::open({}); });
        }

        if (pin->windows.empty() && c->state.mouse_button_pressed == BTN_LEFT) {
            // Already launching: wait for that window instead of opening another.
            if (pin_launch_amount(pin) > 0)
                return;
            launch_pin(pin);
            return;
        }

        int cid = -1;
        if (!pin->windows.empty())
            cid = pin->windows[0].cid;

        if (c->state.mouse_button_pressed == BTN_LEFT) {
            main_thread([cid, ids = std::move(ids), close_thumbnails_after_focus] {
                defer(if (close_thumbnails_after_focus) dock_thumbnails::open({}););
                if (overview::is_showing())
                    return;
                if (show_desktop::is_opened()) {
                    show_desktop::stop_animation();
                    hypriso->set_hidden(cid, false, false);
                    hypriso->bring_to_front(cid);
                    return;
                }

                if (ids.size() > 1) {
                    int target_cid = cid;
                    auto it = std::find(ids.begin(), ids.end(), active_cid);
                    if (it != ids.end() && !hypriso->is_hidden(*it)) {
                        const size_t next_index = (std::distance(ids.begin(), it) + 1) % ids.size();
                        target_cid = ids[next_index];
                    }
                    if (hypriso->is_hidden(target_cid))
                        hypriso->set_hidden(target_cid, false, true);
                    hypriso->bring_to_front(target_cid);
                    return;
                }

                bool is_hidden = hypriso->is_hidden(cid);
                if (is_hidden) {
                    hypriso->set_hidden(cid, false, true);
                    hypriso->bring_to_front(cid);
                } else {
                    if (active_cid == cid) {
                        hypriso->set_hidden(cid, true, true);

                        auto order = get_window_stacking_order();
                        std::reverse(order.begin(), order.end());
                        bool focused_next = false;
                        for (auto candidate : order) {
                            if (candidate == cid || hypriso->is_hidden(candidate) || !hypriso->alt_tabbable(candidate))
                                continue;

                            hypriso->bring_to_front(candidate);
                            focused_next = true;
                            break;
                        }

                        if (!focused_next)
                            hypriso->all_lose_focus();
                    } else {
                        hypriso->bring_to_front(cid);
                    }
                }
            });
        } else if (c->state.mouse_button_pressed == BTN_MIDDLE) {
            launch_pin(pin, false);
        } else if (c->state.mouse_button_pressed == BTN_RIGHT) {
            int startoff = (root->mouse_current_x - c->real_bounds.x) / mylar->raw_window->dpi;
            int cw = c->real_bounds.w / mylar->raw_window->dpi;
            auto uuid = c->uuid;

            pinned_right_click(cid, startoff, cw, uuid, pin, dock->window->raw_window->dpi, dock->window->root->mouse_current_y, pin->full_icon);
        }
    };
    ch->pre_layout = [](Container* root, Container* c, const Bounds& b) {
        Pin* pin = (Pin*)c->user_data;
        auto dock = (Dock*)root->user_data;
        auto mylar = dock->window;

        std::string title = pin->stacking_rule;
        if (!pin->windows.empty())
            title = pin->windows[0].title;
        if (icons_loaded) {
            auto size = get_icon_size(mylar->raw_window->dpi);
            auto take_window_icon = [pin, size]() {
                for (auto w : pin->windows) {
                    // Take the icon from the window
                    cairo_surface_t *surface = hypriso->get_icon_on_window(w.cid, size);
                    if (!surface)
                        continue;
                    if (pin->icon_surf)
                        cairo_surface_destroy(pin->icon_surf);
                    pin->icon_surf = surface;
                    std::string cache_key = pin->stacking_rule + "|" + pin->command;
                    if (std::string cached = cache_xwayland_window_icon(w.cid, cache_key); !cached.empty()) {
                        pin->full_icon = cached;
                        pin->icon = cached;
                        set_resolved_window_icon(w.cid, cached);
                    }
                    return true;
                }
                return false;
            };
            if (!pin->attempted_load || pin->scale_change) {
                pin->scale_change = false;
                pin->attempted_load = true;
                pin->using_fallback_icon = false;
                pin->full_icon.clear();
                if (pin->icon_surf) {
                    cairo_surface_destroy(pin->icon_surf);
                    pin->icon_surf = nullptr;
                }
                if (pin->icon_shadow_surf) {
                    cairo_surface_destroy(pin->icon_shadow_surf);
                    pin->icon_shadow_surf = nullptr;
                }
                auto full = one_shot_icon(size, {pin->icon, to_lower(pin->icon), c3ic_fix_wm_class(pin->icon), to_lower(c3ic_fix_wm_class(pin->icon))});
                if (!full.empty()) {
                    pin->full_icon = full;
                    load_icon_full_path(&pin->icon_surf, full, size);
                }
                if (!pin->icon_surf) {
                    pin->full_icon.clear();
                    if (!take_window_icon()) {
                        pin->full_icon = kFallbackIconPath;
                        load_icon_full_path(&pin->icon_surf, kFallbackIconPath, size);
                        pin->using_fallback_icon = true;
                        pin->fallback_window_count = pin->windows.size();
                    }
                }
                rebuild_pin_icon_shadow(pin, mylar->raw_window->dpi);
            } else if (pin->using_fallback_icon && pin->windows.size() != pin->fallback_window_count) {
                pin->fallback_window_count = pin->windows.size();
                pin->full_icon.clear();
                if (take_window_icon()) {
                    pin->using_fallback_icon = false;
                    rebuild_pin_icon_shadow(pin, mylar->raw_window->dpi);
                } else {
                    pin->full_icon = kFallbackIconPath;
                }
            }
        }
    };
    ch->when_drag_start = paint {
        auto data = (Pin *) c->user_data;
        release_pin(data, 55);
        data->initial_mouse_click_before_drag_offset_x = c->real_bounds.x - root->mouse_initial_x;
        c->z_index = 1;

        // Dragging replaces hovering: cancel a preview that is still queued to
        // open, and dismiss one that is already visible so it does not stay
        // anchored to the icon as it moves across the dock.
        auto dock = (Dock *) root->user_data;
        cancel_hover_timer(dock, data);
        main_thread([]() { dock_thumbnails::open({}); });
    };
    ch->when_drag_end = paint {
        auto data = (Pin *) c->user_data;
        data->initial_mouse_click_before_drag_offset_x = c->real_bounds.x - root->mouse_initial_x;
        c->z_index = 0;
        data->wants_reposition_animation = true;
        data->init_repo_vel = 4500;
    };
}

static void merge_list_into_icons(Dock *dock, Container *icons) {
    TRACY_ZONE;
    // merging: dock->collection->list -> icons->children
    const bool merging = merge_windows.load();

    // also title needs to be updated or scale change
    for (auto pin_container : icons->children) {
        auto pin = (Pin *) pin_container->user_data;
        for (auto &win : pin->windows) {
            for (auto l : dock->collection->list) {
                if (l->cid == win.cid) {
                    win.title = l->title;
                }
            }
        }
    }

    // Remove closed windows and windows outside this dock's active workspace.
    for (int pin_index = icons->children.size() - 1; pin_index >= 0; pin_index--) {
        auto pin_container = icons->children[pin_index];
        auto pin = (Pin *) pin_container->user_data;

        // Keep other workspaces in the collection so they return when switching back.
        for (int window_index = pin->windows.size() -1; window_index >= 0; window_index--) {
            auto window = pin->windows[window_index];
            bool window_still_exists = false;
            for (auto existing_window : dock->collection->list) {
                if (existing_window->cid == window.cid && existing_window->on_workspace) {
                    window_still_exists = true;
                }
            }

            if (!window_still_exists) {
                pin->windows.erase(pin->windows.begin() + window_index);
                dock->thumbnails_dirty = true;
            }
        }
    }
    for (int pin_index = icons->children.size() - 1; pin_index >= 0; pin_index--) {
        auto pin_container = icons->children[pin_index];
        auto pin = (Pin *) pin_container->user_data;

        // If pin is empty remove it if not pinned
        if (pin->windows.empty()) {
            if (!pin->pinned) {
                delete pin_container;
                icons->children.erase(icons->children.begin() + pin_index);
            } else if (!merging) {
                // in the case where we are not merging windows, and the stacking rule is pinned, we need to remove it, unless it's the last
                int count = 0;
                for (auto pc : icons->children) {
                    auto pcdata = (Pin *) pc->user_data;
                    if (pcdata->stacking_rule == pin->stacking_rule) {
                        count++;
                    }
                }
                if (count > 1) {
                    delete pin_container;
                    icons->children.erase(icons->children.begin() + pin_index);
                }
            } else {
                int count = 0;
                for (auto pc : icons->children) {
                    auto pcdata = (Pin *) pc->user_data;
                    if (pcdata->stacking_rule == pin->stacking_rule) {
                        count++;
                    }
                }
                if (count > 1) {
                    delete pin_container;
                    icons->children.erase(icons->children.begin() + pin_index);
                }
            }
        }
    }

    // merging: dock->collection->list -> icons->children
    //

    // based on list, add to groups already existing (and merge true), or create the pin container
    for (auto window : dock->collection->list) {
        if (!window->on_workspace)
            continue;
        bool window_needs_to_be_added = true;
        for (auto pin_container : icons->children) {
            auto pin = (Pin *) pin_container->user_data;
            for (auto pin_window : pin->windows) {
                if (pin_window.cid == window->cid) {
                    window_needs_to_be_added = false; // already added
                }
            }
        }

        if (window_needs_to_be_added) {
            bool needs_to_create_its_own_pin = true;
            for (auto pin_container : icons->children) {
                auto pin = (Pin *) pin_container->user_data;
                if (pin->stacking_rule == window->stack_rule) {
                    if (merging) {
                        needs_to_create_its_own_pin = false;
                        pin->windows.push_back(*window);
                        dock->thumbnails_dirty = true;
                        break;
                    } else if (pin->windows.empty() && pin->pinned) {
                        // If we are not merging windows, we still need to group up with pinned no windows item
                        needs_to_create_its_own_pin = false;
                        pin->windows.push_back(*window);
                        dock->thumbnails_dirty = true;
                        break;
                    }
                }
            }

            if (needs_to_create_its_own_pin) {
                create_pinned_icon(icons, window->stack_rule, window->command, window->window_icon, window);
                dock->thumbnails_dirty = true;
            }
        }
    }
}

static void merge_to_be_into_list(Dock *dock, Container *c) {
    TRACY_ZONE;
    std::lock_guard<std::mutex> guard(dock->collection->mut);
    bool no_modification = dock->collection->to_be_removed.empty() && dock->collection->to_be_added.empty();
    if (!dock->collection->to_be_removed.empty()) {
        for (auto t : dock->collection->to_be_removed) {
            for (int i = dock->collection->list.size() - 1; i >= 0; i--) {
                auto win = dock->collection->list[i];
                if (win->cid == t) {
                    delete win;
                    dock->collection->list.erase(dock->collection->list.begin() + i);
                }
            }
        }

        dock->collection->to_be_removed.clear();
    }

    if (!dock->collection->to_be_added.empty()) {
        for (auto w : dock->collection->to_be_added) {
            bool added = false;
            for (auto window : dock->collection->list) {
                if (window->cid == w->cid) {
                    added = true;
                }
            }
            if (!added) {
                dock->collection->list.push_back(w);
            } else {
                delete w;
            }
        }
        dock->collection->to_be_added.clear();
    }
    if (!no_modification) {
        dock->thumbnails_dirty = true;
        if (auto icons = container_by_name("icons", dock->window->root)) {
            for (auto p : icons->children) {
                auto pin = (Pin *) p->user_data;
                pin->wants_reposition_animation = true;
            }
        }
    }
}

int
would_be_x(Container *icons, Container *target, int pos_x) {
    TRACY_ZONE;
    for (int i = 0; i < (int) icons->children.size(); i++) {
        if (icons->children[i] == target) {
            return pos_x;
        }
        pos_x += icons->children[i]->real_bounds.w;
    }
    return pos_x;
}

static int
calc_largest(Container *icons) {
    TRACY_ZONE;
    int largest = 0;
    for (auto c: icons->children)
        if (c->real_bounds.w > largest)
            largest = c->real_bounds.w;
    return largest;
}

static int
size_icons(Dock *dock, Container *icons) {
    TRACY_ZONE;
    int total_width = 0;
    // Bubbly panes have their own black border, which can butt up against the
    // next icon (same as winbar's win7 style on a dark taskbar).
    pixel_spacing = dock_is_bubbly() ? 0 : 1;
    const int icon_width = dock_is_bubbly() ? 60 : 50;
    for (auto c: icons->children) {
        //auto w = get_label_width(client, c);
        auto pin = (Pin *) c->user_data;
        const double dpi = dock->window->raw_window->dpi;
        if (pin->windows.empty() || !labels || merge_windows.load()) {
            c->real_bounds.w = icon_width * dpi;
        } else if (!set || set->dock_label_same_width || !dock->window->raw_window->drawing_context) {
            c->real_bounds.w = max_width * dpi;
        } else {
            // Fit the title, up to the same-width size (winbar's
            // get_label_width without label_uniform_size). Matches the
            // icon and text placement in the pin's when_paint.
            auto cr = dock->window->raw_window->drawing_context;
            auto text = draw_text(cr, 0, 0, pin->windows[0].title, 9 * dpi, false, set->font);
            int icon_w = pin->icon_surf && icons_loaded ? cairo_image_surface_get_height(pin->icon_surf) : 0;
            double fit = (icon_w ? text.w + icon_w + 30 : text.w + 20) + 5 * dpi;
            c->real_bounds.w = std::round(std::clamp(fit, icon_width * dpi, (double) max_width * dpi));
        }
        c->real_bounds.h = icons->real_bounds.h;
        c->real_bounds.y = 0;
    }

    for (auto c: icons->children) {
        total_width += c->real_bounds.w;
    }

    // For pixel spacing between pinned icons
    int count = icons->children.size();
    if (count != 0)
        count--;
    total_width += count * pixel_spacing;

    if (total_width > icons->real_bounds.w) {
        auto overflow = total_width - icons->real_bounds.w;

        for (int i = 0; i < overflow; i++) {
            int largest = calc_largest(icons);

            for (auto c: icons->children) {
                if ((int) c->real_bounds.w == largest) {
                    c->real_bounds.w -= 1;
                    break;
                }
            }
        }
        total_width = icons->real_bounds.w;
    }

    return total_width;
}

void calc_natural_positions(Container *icons, float total_width, Container *root) {
    TRACY_ZONE;
    auto align = icon_alignment; // todo: pull from setting

    int off = icons->real_bounds.x;
    if (align == container_alignment::ALIGN_RIGHT) {
        off += icons->real_bounds.w - total_width;
    } else if (align == container_alignment::ALIGN_GLOBAL_CENTER_HORIZONTALLY) {
        auto mid_point = root->real_bounds.w / 2;
        auto left_x = mid_point - (total_width / 2);
        auto right_x = left_x + total_width;
        auto min = icons->real_bounds.x;
        auto max = icons->real_bounds.x + icons->real_bounds.w;
        if (right_x > max) {
            left_x -= right_x - max;
            right_x = left_x + total_width;
        }
        if (left_x < min) {
            left_x += min - left_x;
            right_x = left_x + total_width;
        }
        off = left_x;
    } else if (align == container_alignment::ALIGN_CENTER_HORIZONTALLY) {
        off += (icons->real_bounds.w - total_width) / 2;
    }

    for (auto c : icons->children) {
        auto data = (Pin *) c->user_data;
        if (data->natural_position_x != off)
            data->wants_reposition_animation = true;
        data->natural_position_x = off;
        off += c->real_bounds.w + pixel_spacing;
    }
}

static void debounce(std::string id, long time_ms, std::function<void()> func) {
    TRACY_ZONE;
    struct DebounceData {
        bool started = false;
        long start_time = get_current_time_in_ms();
        std::function<void()> func = nullptr;
    };
    static std::unordered_map<std::string, DebounceData> datas;
    if (datas.find(id) == datas.end())
        datas[id] = DebounceData();
    auto data = &datas[id];

    if (!data->started) {
        data->started = true;
        data->start_time = get_current_time_in_ms();
        data->func = func;
    } else {
        if ((get_current_time_in_ms() - data->start_time) > time_ms) {
            data->started = false;
            data->func();
            data->func = nullptr;
        }
    }
}

static void layout_icons(Container *root, Container *icons, Dock *dock) {
    TRACY_ZONE;
    float total_width = size_icons(dock, icons);

    calc_natural_positions(icons, total_width, root);

    Container *dragging = nullptr;
    int drag_index = 0;

    // Position dragged icon based on current mouse position, and prevent it from leaving icons container
    for (auto c: icons->children) {
        auto data = (Pin *) c->user_data;
        if (c->state.mouse_dragging || data->is_drag_preview) {
            dragging = c;
            auto x = data->is_drag_preview
                ? (data->drag_preview_x - c->real_bounds.w * 0.5)
                : (root->mouse_current_x + data->initial_mouse_click_before_drag_offset_x);
            c->real_bounds.x = x;
            if (c->real_bounds.x < icons->real_bounds.x) {
                c->real_bounds.x = icons->real_bounds.x;
            }
            if (c->real_bounds.x + c->real_bounds.w > icons->real_bounds.x + icons->real_bounds.w) {
                c->real_bounds.x = icons->real_bounds.x + icons->real_bounds.w - c->real_bounds.w;
            }
            break;
        }
        drag_index++;
    }

    if (dragging) {
        // swap icons on taskbar
        int distance = 100000;
        int index = 0;
        auto natural_x = ((Pin *) icons->children[0]->user_data)->natural_position_x;
        static std::vector<Container *> before;
        before.clear();
        for (auto ch : icons->children)
            before.push_back(ch);

        icons->children.erase(icons->children.begin() + drag_index);
        for (int i = 0; i < (int) icons->children.size() + 1; i++) {
            icons->children.insert(icons->children.begin() + i, dragging);
            auto would_be = would_be_x(icons, dragging, natural_x);
            auto dist = std::abs(dragging->real_bounds.x - would_be);
            if (dist < distance) {
                distance = dist;
                index = i;
            }
            icons->children.erase(icons->children.begin() + i);
        }
        icons->children.insert(icons->children.begin() + index, dragging);

        bool any_change = false;
        for (int i = 0; i < (int) before.size(); i++) {
            if (before[i] != icons->children[i]) {
                auto ch_pin_data = (Pin*)before[i]->user_data;
                ch_pin_data->wants_reposition_animation = true;
                any_change = true;
            }
        }

        if (any_change) {
            calc_natural_positions(icons, total_width, root);
            if (!((Pin *) dragging->user_data)->is_drag_preview) {
                debounce("icon reorder", 400, []() {
                    for (auto d : active_docks()) {
                        if (auto icons = container_by_name("icons", d->window->root)) {
                            write_saved_pins_to_file(icons);
                            break;
                        }
                    }
                });
            }
        }
    }

    auto current = get_current_time_in_ms();
    static long previous = current;
    auto delta = current - previous;
    if (delta > 16)
        delta = 16;
    previous = current;

    // Slide icons toward/away from their label position and fade the label.
    for (auto c: icons->children) {
        auto *data = (Pin *) c->user_data;
        const double target = (!data->windows.empty() && labels && !merge_windows.load()) ? 1.0 : 0.0;
        // Pins that exist when the dock starts appear in place.
        if (data->label_amount < 0 || current - dock_start_time < 1000) {
            data->label_amount = target;
            continue;
        }
        const double step = (double) delta / kLabelAnimMs;
        if (data->label_amount < target)
            data->label_amount = std::min(target, data->label_amount + step);
        else if (data->label_amount > target)
            data->label_amount = std::max(target, data->label_amount - step);
    }

    // Queue spring animations
    for (auto c: icons->children) {
        auto *data = (Pin *) c->user_data;
        if (c->state.mouse_dragging || data->is_drag_preview) continue;
        if (current - data->creation_time < 1000) {
            c->real_bounds.x = data->natural_position_x;
            continue;
        }

        if (data->animating && !data->wants_reposition_animation) {
            data->spring.update((((float) delta) / 1000.0f) * 1.5);
            c->real_bounds.x = data->spring.position;
            if ((current - data->animation_start_time) > 1500.0f) {
                data->animating = false;
                c->real_bounds.x = data->natural_position_x;
            }
        } else if (data->wants_reposition_animation) {
            data->wants_reposition_animation = false;
            data->spring = SpringAnimation(c->real_bounds.x, data->natural_position_x);
            if (data->init_repo_vel != 0.0) {
                auto scalar = data->init_repo_vel / 10000.0f;
                data->spring.stiffness *= .3 + 0.7 * (1.0 - scalar);
                data->spring.damping *= 0.7 + 0.3 * (1.0 - scalar);
            }
            //data->spring.velocity = data->init_repo_vel;
            data->animating = true;
            data->animation_start_time = current;
            data->init_repo_vel = 0;
        }
    }

    for (auto c: icons->children) {
        if (c->pre_layout) {
            c->pre_layout(root, c, c->real_bounds);
        }
    }

    // Start animating, if not already
    bool needs_refresh = false;
    for (auto c: icons->children) {
        auto *data = (Pin *) c->user_data;
        // A window arrived, so the launch is over. Clearing it here (not only
        // in paint) keeps it from coming back if that window closes quickly.
        if (!data->windows.empty())
            data->launch_attempt_time = 0;
        const double label_target = (!data->windows.empty() && labels && !merge_windows.load()) ? 1.0 : 0.0;
        if (data->animating || std::abs(data->label_amount - label_target) > 0.001 || data->launch_attempt_time != 0 || current < pin_zoom_end(data) || data->bounce_start != 0 || pin_bubbly_animating(data, current) || std::abs(data->hover_amount - (c->state.mouse_hovering ? 1.0 : 0.0)) > 0.001 ||
            std::abs(data->active_amount - ([&] {
                for (const auto &window : data->windows)
                    if (window.cid == active_cid)
                        return 1.0;
                return 0.0;
            })()) > 0.001) {
            needs_refresh = true;
            break;
        }
    }

    if (needs_refresh) {
        windowing::redraw(dock->window->raw_window);
    }
}

struct DockDateCell : UserData {
    int day = 1;
    int month = 0;
    int year = 0;
};

static void update_dock_calendar(Dock *dock) {
    TRACY_ZONE;
    if (!dock || !dock->date_menu)
        return;
    auto *calendar = container_by_name("date_calendar", dock->date_menu->root);
    if (!calendar)
        return;

    std::tm first{};
    first.tm_year = dock->date_view_year - 1900;
    first.tm_mon = dock->date_view_month;
    first.tm_mday = 1;
    std::mktime(&first);
    const int leading_days = first.tm_wday;

    for (int i = 0; i < 42; ++i) {
        auto *cell = calendar->children[i / 7]->children[i % 7];
        auto *data = static_cast<DockDateCell *>(cell->user_data);
        const int date_number = i - leading_days + 1;
        std::tm date{};
        date.tm_year = dock->date_view_year - 1900;
        date.tm_mon = dock->date_view_month;
        date.tm_mday = date_number;
        std::mktime(&date);
        data->day = date.tm_mday;
        data->month = date.tm_mon;
        data->year = date.tm_year + 1900;
    }
    windowing::redraw(dock->date_menu->raw_window);
}

static void fill_date_menu(Dock *dock, int notif_panel_h) {
    TRACY_ZONE;
    auto root = dock->date_menu->root;
    const auto dpi = dock->date_menu->raw_window->dpi;
    root->type = ::vbox;
    root->spacing = 10 * dpi;
    root->pre_layout = [](Container *root, Container *c, const Bounds &) {
        auto dock = static_cast<Dock *>(root->user_data);
        if (dock && dock->date_menu)
            c->spacing = 10 * dock->date_menu->raw_window->dpi;
    };

    auto notif_panel = root->child(::vbox, FILL_SPACE, notif_panel_h * dpi);
    notif_panel->name = "date_notifications_panel";
    notif_panel->pre_layout = [notif_panel_h](Container *root, Container *c, const Bounds &) {
        auto dock = static_cast<Dock *>(root->user_data);
        if (dock && dock->date_menu)
            c->wanted_bounds.h = notif_panel_h * dock->date_menu->raw_window->dpi;
    };
    fill_date_notifications_panel(dock, notif_panel);

    auto calendar_card = root->child(::vbox, FILL_SPACE, FILL_SPACE);
    calendar_card->when_paint = [](Container *root, Container *c) {
        auto dock = static_cast<Dock *>(root->user_data);
        paint_popup_background(dock->date_menu->raw_window->drawing_context, c->real_bounds, dock->date_menu->raw_window->dpi);
    };
    auto content = calendar_card->child(::vbox, FILL_SPACE, FILL_SPACE);
    content->pre_layout = [](Container *root, Container *c, const Bounds &) {
        auto dock = static_cast<Dock *>(root->user_data);
        const auto dpi = dock->date_menu->raw_window->dpi;
        c->wanted_pad = Bounds(20 * dpi, 16 * dpi, 20 * dpi, 16 * dpi);
    };
    auto row = [content, dpi](double height) {
        auto c = content->child(FILL_SPACE, height * dpi);
        c->pre_layout = [height](Container *root, Container *c, const Bounds &) {
            auto dock = static_cast<Dock *>(root->user_data);
            c->wanted_bounds.h = height * dock->date_menu->raw_window->dpi;
        };
        return c;
    };

    auto title = row(88);
    title->when_paint = [](Container *root, Container *c) {
        auto dock = static_cast<Dock *>(root->user_data);
        auto cr = dock->date_menu->raw_window->drawing_context;
        const auto dpi = dock->date_menu->raw_window->dpi;
        const auto local = datetime::now_tm();
        char date_text[96];
        std::string clock_text = datetime::clock_text(local);
        std::strftime(date_text, sizeof(date_text), "%A, %B %d, %Y", &local);
        draw_text(cr, c->real_bounds.x, c->real_bounds.y + 2 * dpi, clock_text, 27 * dpi, true,
            set->font, -1, -1, {.14, .18, .24, 1});
        draw_text(cr, c->real_bounds.x, c->real_bounds.y + 47 * dpi, date_text, 11 * dpi, true,
            set->font, -1, -1, {.43, .48, .55, 1});
        auto border_c = border_color;
        border_c.a *= .2;
        set_argb(cr, border_c);
        cr->rectangle(c->real_bounds.x, c->real_bounds.bottom() - dpi, c->real_bounds.w, dpi);
        cr->fill();
    };

    auto navigation = row(38);
    navigation->type = ::hbox;
    auto month = navigation->child(FILL_SPACE, FILL_SPACE);
    month->when_paint = [](Container *root, Container *c) {
        auto dock = static_cast<Dock *>(root->user_data);
        static const char *months[] = {"January", "February", "March", "April", "May", "June",
            "July", "August", "September", "October", "November", "December"};
        const auto label = std::format("{} {}", months[dock->date_view_month], dock->date_view_year);
        auto dpi = dock->date_menu->raw_window->dpi;
        auto bounds = draw_text(dock->date_menu->raw_window->drawing_context, 0, 0, label, 13 * dpi, false);
        draw_text(dock->date_menu->raw_window->drawing_context, c->real_bounds.x,
            c->real_bounds.y + (c->real_bounds.h - bounds.h) / 2, label, 13 * dpi, true,
            set->font, -1, -1, {.14, .18, .24, 1});
    };
    auto arrow = [navigation, dock, dpi](const char *glyph, int direction) {
        auto button = navigation->child(48 * dpi, FILL_SPACE);
        button->when_paint = [glyph](Container *root, Container *c) {
            auto dock = static_cast<Dock *>(root->user_data);
            auto cr = dock->date_menu->raw_window->drawing_context;
            const auto dpi = dock->date_menu->raw_window->dpi;
            if (c->state.mouse_hovering || c->state.mouse_pressing) {
                set_argb(cr, c->state.mouse_pressing ? RGBA(.72, .83, .95, 1) : RGBA(.83, .90, .98, 1));
                cr->rectangle(c->real_bounds.x, c->real_bounds.y, c->real_bounds.w, c->real_bounds.h);
                cr->fill();
            }
            auto b = draw_text(cr, 0, 0, glyph, 12 * dpi, false, icon_font);
            draw_text(cr, c->real_bounds.x + (c->real_bounds.w - b.w) / 2,
                c->real_bounds.y + (c->real_bounds.h - b.h) / 2, glyph, 12 * dpi, true,
                icon_font, -1, -1, {.14, .18, .24, 1});
        };
        button->when_clicked = [direction](Container *root, Container *) {
            auto dock = static_cast<Dock *>(root->user_data);
            dock->date_view_month += direction;
            if (dock->date_view_month < 0) {
                dock->date_view_month = 11;
                --dock->date_view_year;
            } else if (dock->date_view_month > 11) {
                dock->date_view_month = 0;
                ++dock->date_view_year;
            }
            update_dock_calendar(dock);
        };
    };
    arrow("\uE971", -1);
    arrow("\uE972", 1);

    auto weekdays = row(28);
    weekdays->type = ::hbox;
    static const char *weekday_names[] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
    for (const auto *name : weekday_names) {
        auto day = weekdays->child(FILL_SPACE, FILL_SPACE);
        day->when_paint = [name](Container *root, Container *c) {
            auto dock = static_cast<Dock *>(root->user_data);
            auto cr = dock->date_menu->raw_window->drawing_context;
            auto dpi = dock->date_menu->raw_window->dpi;
            auto b = draw_text(cr, 0, 0, name, 10 * dpi, false);
            draw_text(cr, c->real_bounds.x + (c->real_bounds.w - b.w) / 2,
                c->real_bounds.y + (c->real_bounds.h - b.h) / 2, name, 10 * dpi, true,
                set->font, -1, -1, {.43, .48, .55, 1});
        };
    }

    auto calendar = content->child(::vbox, FILL_SPACE, FILL_SPACE);
    calendar->name = "date_calendar";
    calendar->spacing = 2 * dpi;
    for (int week = 0; week < 6; ++week) {
        auto week_row = calendar->child(::hbox, FILL_SPACE, FILL_SPACE);
        week_row->spacing = 2 * dpi;
        for (int weekday = 0; weekday < 7; ++weekday) {
            auto cell = week_row->child(FILL_SPACE, FILL_SPACE);
            cell->when_paint = [](Container *root, Container *c) {
                auto dock = static_cast<Dock *>(root->user_data);
                auto data = static_cast<DockDateCell *>(c->user_data);
                auto cr = dock->date_menu->raw_window->drawing_context;
                const auto dpi = dock->date_menu->raw_window->dpi;
                const auto now = std::time(nullptr);
                std::tm today{};
                localtime_r(&now, &today);
                const bool is_today = data->year == today.tm_year + 1900 && data->month == today.tm_mon && data->day == today.tm_mday;
                const bool in_month = data->year == dock->date_view_year && data->month == dock->date_view_month;
                const bool is_selected = data->year == dock->selected_date_year && data->month == dock->selected_date_month && data->day == dock->selected_date_day;
                if (is_today) {
                    set_argb(cr, accent);
                    cr->rectangle(c->real_bounds.x + dpi, c->real_bounds.y + dpi,
                        c->real_bounds.w - 2 * dpi, c->real_bounds.h - 2 * dpi);
                    cr->fill();
                } else if (c->state.mouse_pressing || c->state.mouse_hovering) {
                    set_argb(cr, c->state.mouse_pressing ? RGBA(.72, .83, .95, 1) : RGBA(.83, .90, .98, 1));
                    cr->rectangle(c->real_bounds.x + dpi, c->real_bounds.y + dpi,
                        c->real_bounds.w - 2 * dpi, c->real_bounds.h - 2 * dpi);
                    cr->fill();
                }
                if (is_selected && !is_today) {
                    set_argb(cr, accent);
                    cr->set_line_width(dpi);
                    cr->rectangle(c->real_bounds.x + dpi, c->real_bounds.y + dpi,
                        c->real_bounds.w - 2 * dpi, c->real_bounds.h - 2 * dpi);
                    cr->stroke();
                }
                const auto text = std::to_string(data->day);
                auto b = draw_text(cr, 0, 0, text, 11 * dpi, false);
                RGBA color = in_month ? RGBA(.14, .18, .24, 1) : RGBA(.53, .57, .62, 1);
                if (is_today)
                    color = {1, 1, 1, 1};
                draw_text(cr, c->real_bounds.x + (c->real_bounds.w - b.w) / 2,
                    c->real_bounds.y + (c->real_bounds.h - b.h) / 2, text, 11 * dpi, true,
                    set->font, -1, -1, color);
            };
            cell->when_clicked = [](Container *root, Container *c) {
                auto dock = static_cast<Dock *>(root->user_data);
                auto data = static_cast<DockDateCell *>(c->user_data);
                dock->date_view_month = data->month;
                dock->date_view_year = data->year;
                dock->selected_date_day = data->day;
                dock->selected_date_month = data->month;
                dock->selected_date_year = data->year;
                update_dock_calendar(dock);
            };
            cell->user_data = new DockDateCell;
        }
    }

    const auto now = std::time(nullptr);
    std::tm today{};
    localtime_r(&now, &today);
    dock->date_view_month = today.tm_mon;
    dock->date_view_year = today.tm_year + 1900;
    dock->selected_date_day = today.tm_mday;
    dock->selected_date_month = today.tm_mon;
    dock->selected_date_year = today.tm_year + 1900;
    update_dock_calendar(dock);
}


static void fill_root(Container *root) {
    TRACY_ZONE;
    root->when_paint = paint_root_func;
    root->type = ::hbox;
    root->receive_events_even_if_obstructed = true;
    root->when_mouse_enters_container = paint {
        //windowing::set_size(dock->window->raw_window, 0, 100);
    };
    root->when_mouse_leaves_container = paint {
        //windowing::set_size(dock->window->raw_window, 0, 40);
    };

    {
        auto super = simple_dock_item(root, ICON("\uF4A5"), ICON("Applications"));
        super->name = "super";
        super->when_clicked = paint {
            auto dock = (Dock *) root->user_data;
            auto mylar = dock->window;
            auto dpi = mylar->raw_window->dpi;

            RawWindowSettings settings = make_icon_anchored_popup_settings(
                c, dpi, volume_popup_w * 2.4, volume_popup_w * 1.9);
            settings.popup.constraint_adjustment |= RawWindowSettings::POPUP_CONSTRAINT_RESIZE_X |
                                                    RawWindowSettings::POPUP_CONSTRAINT_RESIZE_Y;
            settings.keyboard_focus_on_click = true;

            dock->applications = open_mylar_popup(mylar, settings);
            if (!dock->applications)
                return;
            auto applications = dock->applications;
            applications->root->on_closed = [applications](Container *root) {
                auto dock = (Dock *) root->user_data;
                if (dock->applications == applications)
                    dock->applications = nullptr;
            };
            dock->applications->root->skip_delete = true;
            dock->applications->root->user_data = dock;
            dock->applications->root->wanted_bounds.w = FILL_SPACE;
            dock->applications->root->wanted_bounds.h = FILL_SPACE;
            fill_applications_container(dock->applications->root);

            windowing::timer(dock->app, 30, [dock, applications](void *) {
                if (dock->applications == applications)
                    windowing::request_keyboard_focus(applications->raw_window);
            }, nullptr);
            windowing::redraw(dock->applications->raw_window);
        };
        super->after_paint = paint {
            return;
            auto dock = (Dock *) root->user_data;
            auto cr = dock->window->raw_window->drawing_context;
            set_rect(cr, c->real_bounds);
            static int off = 0;
            off++;
            if (off % 2 == 0) {
                set_argb(cr, {1, 1, 0, 1});
            } else {
                set_argb(cr, {1, 0, 0, 1});
            }
            cr->fill();
        };
    }

    {
        auto workspace = simple_dock_item(root, ICON("\uE7C4"));
        workspace->name = "workspace";
        workspace->when_clicked = paint {
            auto dock = (Dock *) root->user_data;
            auto monitor_name = dock->creation_settings.monitor_name;
            main_thread([monitor_name]() {
                if (overview::is_showing() && !overview::is_closing()) {
                    overview::close();
                } else {
                    int monitor_id = hypriso->monitor_from_cursor();
                    for (auto m : actual_monitors) {
                        const int id = *datum<int>(m, "cid");
                        if (hypriso->monitor_name(id) == monitor_name) {
                            monitor_id = id;
                            break;
                        }
                    }
                    overview::open(monitor_id);
                }
            });
        };
    }

    {
        auto icons = root->child(FILL_SPACE, FILL_SPACE);
        icons->type = ::hbox;
        icons->should_layout_children = false;

        //icons->distribute_overflow_to_children = true;
        icons->name = "icons";
        // todo it's not prelayout because that gets called by parent, we just staright up want to layout
        icons->pre_layout = [](Container *root, Container *c, const Bounds &b) {
            auto dock = (Dock *) root->user_data;
            if (dock->first_fill) {
                dock->first_fill = false;
                main_thread([dock]() {
                    for (auto w : get_window_stacking_order())
                        dock::add_window(w);
                });
            }

            merge_to_be_into_list(dock, c);

            merge_list_into_icons(dock, c);
        };
        icons->when_clicked = [](Container *root, Container *c) {
            auto dock = (Dock *) root->user_data;
            auto mylar = dock->window;
            if (c->state.mouse_button_pressed == BTN_RIGHT) {
                int startoff = (root->mouse_current_x - c->real_bounds.x) / mylar->raw_window->dpi;
                int cw = c->real_bounds.w / mylar->raw_window->dpi;
                auto uuid = c->uuid;

                icons_right_click(startoff, cw, uuid, dock->window->raw_window->dpi, dock->window->root->mouse_current_y);
            }
        };

        icons->when_paint = paint {
            auto dock = (Dock *) root->user_data;
            layout_icons(root, c, dock);

            for (int i = 0; i < (int) c->children.size() - 1; i++) {
                if (c->children.empty())
                    break;
                auto *active = c->children[i];
                auto *active_data = (Pin *) active->user_data;
                active_data->actual_w = active->real_bounds.w;
                auto *next = c->children[i + 1];
                auto *next_data = (Pin *) next->user_data;
                next_data->actual_w = next->real_bounds.w;
                if ((active->real_bounds.w + active->real_bounds.x) > next->real_bounds.x) {
                    if (!active->state.mouse_dragging && !next->state.mouse_dragging &&
                        !active_data->is_drag_preview && !next_data->is_drag_preview) {
                        if (!active_data->windows.empty()) {
                            active->real_bounds.w = (next->real_bounds.x - active->real_bounds.x);
                        }
                    }
                }
            }
        };
        icons->after_paint = paint {
            for (int i = 0; i < (int) c->children.size(); i++) {
                if (c->children.empty())
                    break;
                auto *active = c->children[i];
                auto *active_data = (Pin *) active->user_data;
                active->real_bounds.w = active_data->actual_w;
            }

            // Keep an open hover preview in sync when windows are added,
            // removed, or the icon moves because the dock reflowed.
            auto dock = (Dock *) root->user_data;
            if (dock && dock->thumbnails_dirty) {
                dock->thumbnails_dirty = false;
                sync_thumbnails(dock, c);
            }
        };
    }
    if (false) {
        auto align = simple_dock_item(root, []() {
            if (icon_alignment == container_alignment::ALIGN_RIGHT) {
                return "\uE8E2";
            } else if (icon_alignment == container_alignment::ALIGN_CENTER || icon_alignment == container_alignment::ALIGN_GLOBAL_CENTER_HORIZONTALLY) {
                return "\uE8E3";
            }
            return "\uE8E4";
        });
        align->when_clicked = paint {
            if (icon_alignment == ALIGN_LEFT) {
                icon_alignment = ALIGN_GLOBAL_CENTER_HORIZONTALLY;
            } else if (icon_alignment == ALIGN_GLOBAL_CENTER_HORIZONTALLY) {
                icon_alignment = ALIGN_RIGHT;
            } else {
                icon_alignment = ALIGN_LEFT;
            }
            for (auto d : active_docks()) {
                if (auto icons = container_by_name("icons", d->window->root)) {
                    for (auto p : icons->children) {
                        auto data = (Pin *) p->user_data;
                        data->wants_reposition_animation = true;
                        data->init_repo_vel = 10000;
                    }
                }
            }
        };
    }

    {
        // Only shown while the dock's workspace is tiling, see update_tiling_menu.
        auto info = simple_dock_item(root, ICON("\uE946"));
        info->name = "tiling_info";
        info->exists = false;
        info->when_clicked = [](Container *root, Container *c) {
            auto dock = (Dock *) root->user_data;
            auto mylar = dock->window;
            auto dpi = mylar->raw_window->dpi;

            RawWindowSettings settings = make_icon_anchored_popup_settings(c, dpi, 380, tiling_info_height(dock));

            dock->tiling_info = open_mylar_popup(mylar, settings);
            if (!dock->tiling_info)
                return;
            dock->tiling_info->root->on_closed = [](Container *root) {
                auto dock = (Dock *) root->user_data;
                dock->tiling_info = nullptr;
            };
            dock->tiling_info->root->skip_delete = true;
            dock->tiling_info->root->user_data = dock;
            dock->tiling_info->root->wanted_bounds.w = FILL_SPACE;
            dock->tiling_info->root->wanted_bounds.h = FILL_SPACE;
            fill_tiling_info_container(dock);
            windowing::redraw(dock->tiling_info->raw_window);
        };
    }

    if (true) {
        auto active_settings = simple_dock_item(root, ICON("\uE9E9"));
        active_settings->when_clicked = paint {
            auto dock = (Dock *) root->user_data;
            float dpi = dock->window->raw_window->dpi;
            float yoff = root->mouse_current_y;
            main_thread([dpi, yoff] {
                for (auto ch : actual_root->children) {
                    if (ch->custom_type != (int) TYPE::CLIENT)
                        continue;
                    auto cid = *datum<int>(ch, "cid");
                    if (!hypriso->has_focus(cid))
                        continue;
                    // Same gap above the dock as pinned_right_click
                    auto m = mouse();
                    titlebar::titlebar_right_click(cid, true, m.y - (yoff / dpi) - 5);
                    return;
                }
            });
        };
    }

    if (false) {
        auto toggle = simple_dock_item(root, ICON("\uF0E2"));
        toggle->when_clicked = paint {
            system("hyprctl dispatch \"hl.plugin.mylar.toggle_layout()\"");
        };
    }

    {
        auto extra = simple_dock_item(root, ICON("\ue70e"));
        extra->name = "extra";
        extra->when_clicked = [](Container *root, Container *c) {
            open_extra_popup((Dock *) root->user_data);
        };
    }

    if (false) {
        auto night = simple_dock_item(root, ICON("\uE708"));
        night->when_clicked = paint {
           toggle_nightlight();
        };
    }

    if (false) {
        auto change = simple_dock_item(root, ICON("\uE705"));

        change->when_clicked = paint {
            auto dock = (Dock *) root->user_data;
            static bool first = true;
            if (first) {
                first = false;
                windowing::set_size(dock->window->raw_window, 0, 100);
            } else {
                first = true;
                windowing::set_size(dock->window->raw_window, 0, 40);
            }
        };
    }

    if (true) {
        auto tiling = simple_dock_item(root, ICON("\uECA5"));
        tiling->name = "tiling";
        tiling->when_clicked = [](Container *root, Container *c) {
            auto dock = (Dock *) root->user_data;
            auto mylar = dock->window;
            auto dpi = mylar->raw_window->dpi;

            RawWindowSettings settings = make_icon_anchored_popup_settings(
                c, dpi, 360, 320);

            dock->tiling = open_mylar_popup(mylar, settings);
            if (!dock->tiling)
                return;
            dock->tiling->root->on_closed = [](Container *root) {
                auto dock = (Dock *) root->user_data;
                dock->tiling = nullptr;
            };
            dock->tiling->root->skip_delete = true;
            dock->tiling->root->user_data = dock;
            dock->tiling->root->wanted_bounds.w = FILL_SPACE;
            dock->tiling->root->wanted_bounds.h = FILL_SPACE;
            fill_tiling_container(dock);
            main_thread(dock::redraw);
            windowing::redraw(dock->tiling->raw_window);
        };
    }

    if (true) {
        auto bluetooth = simple_dock_item(root, ICON("\uE702"));
        bluetooth->name = "bluetooth";
        bluetooth->exists = bluetooth_available.load();
        bluetooth->when_clicked = [](Container *root, Container *c) {
            auto dock = (Dock *) root->user_data;
            auto settings = make_icon_anchored_popup_settings(c, dock->window->raw_window->dpi, 376, 448);
            dock->bluetooth = open_mylar_popup(dock->window, settings);
            if (!dock->bluetooth) return;
            dock->bluetooth->root->user_data = dock;
            fill_bluetooth_container(dock);
            windowing::redraw(dock->bluetooth->raw_window);
        };
    }

    {
        // winbar's tray icon: Wi-Fi or Ethernet depending on the default route.
        auto wifi = simple_dock_item(root, []() {
            auto state = network_icon_state();
            if (state.wired) return std::string(state.up ? "\uE839" : "\uEB55");
            return std::string(state.up ? "\uE701" : "\uEB5E");
        });
        wifi->name = "wifi";
        wifi->when_clicked = [](Container *root, Container *c) {
            if (c->state.mouse_button_pressed == BTN_RIGHT) {
                settings_page_right_click(root, "Wifi settings", "Wifi");
                return;
            }
            auto dock = (Dock *) root->user_data;
            auto settings = make_icon_anchored_popup_settings(c, dock->window->raw_window->dpi, 376, 520);
            // The password field needs keyboard input.
            settings.keyboard_focus_on_click = true;
            dock->wifi = open_mylar_popup(dock->window, settings);
            if (!dock->wifi) return;
            dock->wifi->root->user_data = dock;
            fill_wifi_container(dock);
            windowing::redraw(dock->wifi->raw_window);
        };
    }

    // On laptops brightness lives in the battery menu.
    if (!has_internal_battery()) {
        auto dock_ptr = (Dock *) root->user_data;
        std::string monitor_name = dock_ptr ? dock_ptr->creation_settings.monitor_name : "";
        auto brightness = simple_dock_item(root, ICON("\uE706"), [monitor_name]() {
           return fz("{}%", (int) std::round(cached_brightness(monitor_name)));
        }, []() {
           return std::string("100%");
        });
        brightness->name = "brightness";
        brightness->exists = brightness_supported(monitor_name);
        auto brightness_data = new BrightnessData;
        if (brightness->exists) {
            spawn_dock_worker([monitor_name]() {
                get_brightness(monitor_name);
            });
        }

        brightness->when_fine_scrolled = [](Container* root, Container* c, double scroll_x, double scroll_y, bool came_from_touchpad) {
            auto dock = (Dock *) root->user_data;
            const auto &mon = dock->creation_settings.monitor_name;
            if (!brightness_supported(mon))
                return;
            auto brightness_data = (BrightnessData *) c->user_data;
            brightness_data->value = cached_brightness(mon) + scroll_y * .4;
            if (brightness_data->value > 100) {
               brightness_data->value = 100;
            }
            if (brightness_data->value < 0) {
               brightness_data->value = 0;
            }
            set_brightness(mon, brightness_data->value);
        };
        brightness->when_clicked = [](Container *root, Container *c) {
            if (c->state.mouse_button_pressed == BTN_RIGHT) {
                settings_page_right_click(root, "Display settings", "Display");
                return;
            }
            auto dock = (Dock *) root->user_data;
            if (!brightness_supported(dock->creation_settings.monitor_name))
                return;
            auto mylar = dock->window;
            auto dpi = mylar->raw_window->dpi;

            RawWindowSettings settings = make_icon_anchored_popup_settings(c, dpi, volume_popup_w, 32 * dpi);

            dock->brightness = open_mylar_popup(mylar, settings);
            if (!dock->brightness)
                return;
            dock->brightness->root->on_closed = [](Container *root) {
                auto dock = (Dock *) root->user_data;
                dock->brightness = nullptr;
            };
            dock->brightness->root->skip_delete = true;
            dock->brightness->root->user_data = dock;
            dock->brightness->root->wanted_bounds.w = FILL_SPACE;
            dock->brightness->root->wanted_bounds.h = FILL_SPACE;
            fill_brightness_container(dock);
            windowing::redraw(dock->brightness->raw_window);
        };
        brightness->user_data = brightness_data;
    }

    {
        auto volume = simple_dock_item(root, []() {
            std::string text = "";
            auto val = volume_level;
            bool mute_state = is_master_muted;
            if (mute_state) {
                text = "\uE74F";
            } else if (val == 0) {
                text = "\uE992";
            } else if (val < 33) {
                text = "\uE993";
            } else if (val < 66) {
                text = "\uE994";
            } else {
                text = "\uE995";
            }
           return text;
        }, []() {
           return std::format("{}%", (int) volume_level);
        }, []() {
            return "100%";
        });
        volume->name = "volume";
        volume_level = 100;
        volume->when_clicked = paint {
            if (c->state.mouse_button_pressed == BTN_RIGHT) {
                settings_page_right_click(root, "Sound settings", "Audio");
                return;
            }
            if (!audio_running)
                audio_start();
            auto dock = (Dock *) root->user_data;
            auto mylar = dock->window;
            auto dpi = mylar->raw_window->dpi;

            auto clients = snapshot_audio_clients();
            RawWindowSettings settings = make_icon_anchored_popup_settings(
                c, dpi, volume_popup_w, volume_popup_height_for_clients(clients));

            dock->volume = open_mylar_popup(mylar, settings);
            if (!dock->volume)
                return;
            dock->volume->root->on_closed = [](Container *root) {
                auto dock = (Dock *) root->user_data;
                dock->volume = nullptr;
            };
            dock->volume->root->skip_delete = true;
            dock->volume->root->user_data = dock;
            dock->volume->root->wanted_bounds.w = FILL_SPACE;
            dock->volume->root->wanted_bounds.h = FILL_SPACE;
            build_volume_popup(dock);
            dock->volume->root->when_paint = [](Container *root, Container *c) {
                auto dock = (Dock *) root->user_data;
                auto cr = dock->volume->raw_window->drawing_context;
                paint_popup_background(cr, c->real_bounds, dock->volume->raw_window->dpi);
            };
            // Because we need to fill items on first frame
            audio_read([]() {
                dock::change_in_audio();
            });
            windowing::redraw(dock->volume->raw_window);
        };
        volume->when_fine_scrolled = [](Container* root, Container* c, double scroll_x, double scroll_y, bool came_from_touchpad) {
            static long last_time_checked_ms = 0;
            auto current = get_current_time_in_ms();
            if (!audio_running && (current - last_time_checked_ms) > 300) {
                audio_start();
                last_time_checked_ms = current;
            }
            if (came_from_touchpad) {
                volume_level += scroll_y * .25;
            } else {
                // When changing volume with mouse, round to next, 0, 5, 3, or 7
                int full = std::round(volume_level);
                int last_digit;
                do {
                    if (scroll_y > 0) {
                        full++;
                    } else if (scroll_y < 0) {
                        full--;
                    }
                    last_digit = full % 10;
                } while (!(last_digit == 0 || last_digit == 3 || last_digit == 5 || last_digit == 7));

                volume_level = ((double) full);
            }
            if (volume_level > 100) {
               volume_level = 100;
            }
            if (volume_level < 0) {
               volume_level = 0;
            }
            last_time_volume_adjusted = get_current_time_in_ms();
            set_master_volume(volume_level);
        };
        volume->when_mouse_enters_container = [](Container *root, Container *c) {
            dock::change_in_audio();
        };
    }

    if (has_internal_battery()) {
        watch_battery_level();
        auto battery = simple_dock_item(root, []() {
            static std::string regular[] = {"\uEBA0", "\uEBA1", "\uEBA2", "\uEBA3", "\uEBA4", "\uEBA5", "\uEBA6", "\uEBA7", "\uEBA8", "\uEBA9", "\uEBAA"};
            static std::string plugged[] = {"\uEBAB", "\uEBAC", "\uEBAD", "\uEBAE", "\uEBAF", "\uEBB0", "\uEBB1", "\uEBB2", "\uEBB3", "\uEBB4", "\uEBB5"};
            auto status = battery_status_snapshot();
            int index = status.valid ? std::clamp(int(status.percentage / 10), 0, 10) : 0;
            return status.valid && (status.state == 1 || status.state == 4 || status.state == 5) ? plugged[index] : regular[index];
        }, []() {
            auto status = battery_status_snapshot();
            if (!status.valid) return std::string("—");
            return std::format("{}{}%", status.state == 1 ? "+" : "", (int) std::round(status.percentage));
        }, []() {
            return std::string("+100%");
        });
        battery->name = "battery";
        auto dock_ptr = (Dock *) root->user_data;
        std::string monitor_name = dock_ptr ? dock_ptr->creation_settings.monitor_name : "";
        if (brightness_supported(monitor_name)) {
            spawn_dock_worker([monitor_name]() {
                get_brightness(monitor_name);
            });
        }
        battery->when_fine_scrolled = [](Container* root, Container* c, double scroll_x, double scroll_y, bool came_from_touchpad) {
            auto dock = (Dock *) root->user_data;
            const auto &mon = dock->creation_settings.monitor_name;
            if (!brightness_supported(mon))
                return;
            float level = cached_brightness(mon);
            if (came_from_touchpad) {
                level += scroll_y * .25;
            } else {
                // Same steps as the volume item: round to the next 0, 3, 5, or 7
                int full = std::round(level);
                int last_digit;
                do {
                    if (scroll_y > 0) {
                        full++;
                    } else if (scroll_y < 0) {
                        full--;
                    }
                    last_digit = full % 10;
                } while (!(last_digit == 0 || last_digit == 3 || last_digit == 5 || last_digit == 7));
                level = (float) full;
            }
            level = std::clamp(level, 0.0f, 100.0f);
            set_brightness(mon, level);
            brightness_osd_show(dock, c);
            if (dock->battery)
                windowing::redraw(dock->battery->raw_window);
        };
        battery->when_mouse_leaves_container = [](Container *root, Container *c) {
            brightness_osd_fade_out((Dock *) root->user_data);
        };
        battery->when_clicked = [](Container *root, Container *c) {
            if (c->state.mouse_button_pressed == BTN_RIGHT) {
                settings_page_right_click(root, "Battery settings", "Battery");
                return;
            }
            auto dock = (Dock *) root->user_data;
            const auto mon = dock->creation_settings.monitor_name;
            auto mylar = dock->window;
            auto dpi = mylar->raw_window->dpi;
            const bool has_br = brightness_supported(mon);
            RawWindowSettings settings = make_icon_anchored_popup_settings(c, dpi, 420, has_br ? 468 : 406);
            dock->battery = open_mylar_popup(mylar, settings);
            if (!dock->battery)
                return;
            dock->battery->root->on_closed = [](Container *root) {
                auto dock = (Dock *) root->user_data;
                dock->battery = nullptr;
            };
            dock->battery->root->skip_delete = true;
            dock->battery->root->user_data = dock;
            dock->battery->root->wanted_bounds.w = FILL_SPACE;
            dock->battery->root->wanted_bounds.h = FILL_SPACE;
            fill_battery_container(dock);
            request_battery_refresh();
            if (has_br) {
                spawn_dock_worker([mon]() {
                    get_brightness(mon);
                    if (!finished)
                        dock::change_in_battery();
                });
            }
            windowing::redraw(dock->battery->raw_window);
        };
    }

    {
        auto date = root->child(40, FILL_SPACE);
        date->name = "date";
        date->when_paint = paint {
            auto dock = (Dock *) root->user_data;
            auto mylar = dock->window;
            auto cr = mylar->raw_window->drawing_context;
            paint_button_bg(root, c);
            draw_text(cr, c, get_date(), 9 * mylar->raw_window->dpi);
        };
        date->when_mouse_motion = [](Container *root, Container *c) {
            if (!dock_is_bubbly())
                return;
            auto dock = (Dock *) root->user_data;
            if (dock && dock->window && dock->window->raw_window)
                windowing::redraw(dock->window->raw_window);
        };
        date->pre_layout = [](Container *root, Container *c, const Bounds &b) {
            auto dock = (Dock *) root->user_data;
            auto mylar = dock->window;
            auto cr = mylar->raw_window->drawing_context;
            auto bounds = draw_text(cr, c, get_date(), 9 * mylar->raw_window->dpi, false);
            c->wanted_bounds.w = bounds.w + 20;
        };
        date->when_clicked = [](Container *root, Container *c) {
            if (c->state.mouse_button_pressed == BTN_RIGHT) {
                settings_page_right_click(root, "Date & time settings", "Time & Date");
                return;
            }
            auto dock = static_cast<Dock *>(root->user_data);
            if (dock->date_menu)
                return;
            const auto dpi = dock->window->raw_window->dpi;
            const int dock_logical_w = (int) std::round(dock->window->root->real_bounds.w / std::max(dpi, 0.5f));
            const int notif_panel_h = dock_logical_w <= 1366 ? 180 : 280;
            const int total_h = notif_panel_h + 10 + 470;
            auto settings = make_icon_anchored_popup_settings(c, dpi, 360, total_h);
            dock->date_menu = open_mylar_popup(dock->window, settings);
            if (!dock->date_menu)
                return;
            dock->date_menu->root->user_data = dock;
            dock->date_menu->root->skip_delete = true;
            dock->date_menu->root->wanted_bounds.w = FILL_SPACE;
            dock->date_menu->root->wanted_bounds.h = FILL_SPACE;
            dock->date_menu->root->on_closed = [](Container *root) {
                auto dock = static_cast<Dock *>(root->user_data);
                dock->date_menu = nullptr;
            };
            fill_date_menu(dock, notif_panel_h);
            windowing::redraw(dock->date_menu->raw_window);
        };
    }

    {
        auto show_desktop = root->child(6, FILL_SPACE);
        show_desktop->pre_layout = [](Container *root, Container *c, const Bounds &b) {
            auto dock = (Dock *) root->user_data;
            auto dpi = dock && dock->window && dock->window->raw_window ? dock->window->raw_window->dpi : 1.0;
            c->wanted_bounds.w = std::round((dock_is_bubbly() ? 14.0 : 6.0) * dpi);
        };
        show_desktop->when_paint = paint {
            auto dock = (Dock *) root->user_data;
            auto mylar = dock->window;
            auto cr = mylar->raw_window->drawing_context;
            if (dock_is_bubbly()) {
                const double dpi = mylar->raw_window->dpi;
                const double lw = std::max(1.0, std::floor(1.0 * dpi));
                const Bounds b = c->real_bounds;
                const bool hovered = c->state.mouse_hovering;
                const bool pressed = c->state.mouse_pressing;

                // Windows 7 Aero Peek "Show Desktop" glass button.
                const double top_a = pressed ? 0.14 : (hovered ? 0.56 : 0.24);
                const double bot_a = pressed ? 0.08 : (hovered ? 0.34 : 0.10);
                cr->set_linear_gradient(b.x, b.y + lw * 2, b.x, b.y + b.h,
                                        RGBA(1.0, 1.0, 1.0, top_a), RGBA(1.0, 1.0, 1.0, bot_a));
                cr->rectangle(b.x + lw, b.y + lw * 2, std::max(0.0, b.w - lw), std::max(0.0, b.h - lw * 2));
                cr->fill();

                if (pressed) {
                    cr->set_source_rgba(0.0, 0.0, 0.0, 0.22);
                    cr->rectangle(b.x + lw, b.y + lw * 2, std::max(0.0, b.w - lw), std::max(0.0, b.h - lw * 2));
                    cr->fill();
                }

                // Crisp dark outer left separator + bright white inner left/top bevel.
                cr->set_source_rgba(0.0, 0.0, 0.0, hovered ? 0.65 : 0.48);
                cr->rectangle(b.x, b.y + lw, lw, std::max(0.0, b.h - lw));
                cr->fill();

                const double bevel_a = pressed ? 0.30 : (hovered ? 0.85 : 0.45);
                cr->set_source_rgba(1.0, 1.0, 1.0, bevel_a);
                cr->rectangle(b.x + lw, b.y + lw * 2, lw, std::max(0.0, b.h - lw * 2));
                cr->fill();
                cr->rectangle(b.x + lw, b.y + lw * 2, std::max(0.0, b.w - lw), lw);
                cr->fill();
                return;
            }
            paint_button_bg(root, c);
            set_argb(cr, {1, 1, 1, .3});
            set_rect(cr, {c->real_bounds.x, c->real_bounds.y, 1, c->real_bounds.h});
            cr->fill();
        };
        static auto toggle_show_desktop = []() {
            main_thread([]() {
                if (show_desktop::is_opened() && !show_desktop::is_closing()) {
                    show_desktop::stop_animation();
                } else {
                    show_desktop::start_animation();
                }
                damage_all();
            });
        };
        show_desktop->when_clicked = [](Container *root, Container *c) {
            toggle_show_desktop();
        };
        // A drag-and-drop resting on the button toggles it like a click, once
        // per visit: hide the windows to reach the desktop, leave and come
        // back to return them.
        auto dnd_hover_timer = std::make_shared<int>(-1);
        show_desktop->when_mouse_enters_container = [dnd_hover_timer](Container *root, Container *c) {
            auto dock = (Dock *) root->user_data;
            if (!dock || !dock->window || !dock->window->raw_window || !dock->window->raw_window->dnd_hovering)
                return;
            if (*dnd_hover_timer != -1)
                return;
            auto app = dock->app;
            std::weak_ptr<bool> lifetime = c->lifetime;
            *dnd_hover_timer = windowing::timer(app, kDndHoverMs, [dnd_hover_timer, app, root, c, lifetime](void *) {
                {
                    std::lock_guard<std::mutex> lock(app->mutex);
                    *dnd_hover_timer = -1;
                    if (lifetime.expired())
                        return;
                    auto dock = (Dock *) root->user_data;
                    if (!dock || !dock->window || !dock->window->raw_window)
                        return;
                    if (!c->state.mouse_hovering || !dock->window->raw_window->dnd_hovering)
                        return;
                }
                toggle_show_desktop();
            }, nullptr);
        };
        show_desktop->when_mouse_leaves_container = [dnd_hover_timer](Container *root, Container *c) {
            auto dock = (Dock *) root->user_data;
            if (*dnd_hover_timer == -1 || !dock)
                return;
            windowing::timer_stop(dock->app, *dnd_hover_timer);
            *dnd_hover_timer = -1;
        };
        show_desktop->pre_layout = [](Container *root, Container *c, const Bounds &b) {
            auto dock = (Dock *) root->user_data;
            auto mylar = dock->window;
            c->wanted_bounds.w = 4 * mylar->raw_window->dpi;
        };
    }

};

static int current_alignment = 3;

static inline std::string trim(const std::string& s) {
    TRACY_ZONE;
    const char* ws = " \t\r\n";
    const auto b = s.find_first_not_of(ws);
    if (b == std::string::npos) return {};
    const auto e = s.find_last_not_of(ws);
    return s.substr(b, e - b + 1);
}

static std::mutex pinned_file_mutex;

static void load_saved_pins_from_file(Container *icons) {
    TRACY_ZONE;
    std::lock_guard<std::mutex> lock(pinned_file_mutex);
    const char *home = getenv("HOME");
    std::string itemsPath(home);
    itemsPath += "/.config/";

    if (mkdir(itemsPath.c_str(), S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH) == -1) {
        if (errno != EEXIST) {
            printf("Couldn't mkdir %s\n", itemsPath.c_str());
            return;
        }
    }

    itemsPath += "/mylar/";

    if (mkdir(itemsPath.c_str(), S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH) == -1) {
        if (errno != EEXIST) {
            printf("Couldn't mkdir %s\n", itemsPath.c_str());
            return;
        }
    }

    itemsPath += "pinned_items.ini";

    int loaded_count = 0;
    std::ifstream in(itemsPath);
    std::string line;
    std::string class_name;
    std::string icon_name;
    std::string command;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#')
            continue;

        if (line.front() == '[') {
            if (!class_name.empty()) {
                create_pinned_icon(icons, class_name, command, icon_name);
                ++loaded_count;
            }
            class_name = "";
            icon_name = "";
            command = "";
            continue;
        }

        // key=value
        const auto eq = line.find('=');
        if (eq == std::string::npos)
            continue;

        const std::string key = trim(line.substr(0, eq));
        const std::string value = trim(line.substr(eq + 1));

        if (key == "class_name")
            class_name = value;
        else if (key == "icon_name")
            icon_name = value;
        else if (key == "command")
            command = value;
    }
    if (!class_name.empty()) {
        create_pinned_icon(icons, class_name, command, icon_name);
        ++loaded_count;
    }

    if (loaded_count == 0) {
        auto defaults = default_dock_pins();
        for (const auto &pin : defaults)
            create_pinned_icon(icons, pin.class_name, pin.command, pin.icon_name);
        if (!defaults.empty())
            write_saved_pins_to_file(icons);
    }
}

static void write_saved_pins_to_file(Container *icons) {
    TRACY_ZONE;
    const char* home = std::getenv("HOME");
    if (!home)
        return;
    std::filesystem::path filepath = std::filesystem::path(home) / ".config/mylar/pinned_items.ini";
    std::error_code ec;
    std::filesystem::create_directories(filepath.parent_path(), ec);
    if (ec) return;
    std::ofstream out(filepath, std::ios::trunc);
    if (!out)
        return;

    std::map<std::string, bool> seen_before;
    int i = 0;
    for (auto icon: icons->children) {
        auto *data = static_cast<Pin *>(icon->user_data);

        if (!data)
            continue;
        if (!data->pinned || (data->is_drag_preview && !data->drag_preview_existing))
            continue;
        if (seen_before.find(data->stacking_rule) != seen_before.end())
            continue;
        seen_before[data->stacking_rule] = true;

        out << "[PinnedIcon" << i++ << "]" << std::endl;

        out << "#The class_name is a property that windows set on themselves so that they "
                     "can be stacked with windows of the same kind as them. If when you click this "
                     "pinned icon button, it launches a window that creates an icon button that "
                     "doesn't stack with this one then the this wm_class is wrong and you're going "
                     "to have to fix it by running xprop in your console and clicking the window "
                     "that opened to find the real WM_CLASS that should be set."
                  << std::endl;
        out << "class_name=" << data->stacking_rule << std::endl;
        out << "icon_name=" << data->icon << std::endl;
        out << "command=" << data->command << std::endl << std::endl;
        out << std::endl;
    }

    out.close();
}

void total_update();

// First local file path in a text/uri-list ("file:///a%20b" -> "/a b").
static std::string first_path_from_uri_list(const std::string &uri_list) {
    TRACY_ZONE;
    size_t pos = 0;
    while (pos < uri_list.size()) {
        size_t end = uri_list.find('\n', pos);
        if (end == std::string::npos)
            end = uri_list.size();
        std::string line = uri_list.substr(pos, end - pos);
        pos = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
            line.pop_back();
        if (line.empty() || line[0] == '#')
            continue;

        const std::string scheme = "file://";
        if (line.compare(0, scheme.size(), scheme) != 0)
            continue;
        // Skip an optional host ("file://localhost/path").
        size_t path_start = line.find('/', scheme.size());
        if (path_start == std::string::npos)
            continue;

        std::string path;
        for (size_t i = path_start; i < line.size(); i++) {
            if (line[i] == '%' && i + 2 < line.size() && std::isxdigit((unsigned char) line[i + 1]) &&
                std::isxdigit((unsigned char) line[i + 2])) {
                path += (char) std::stoi(line.substr(i + 1, 2), nullptr, 16);
                i += 2;
            } else {
                path += line[i];
            }
        }
        return path;
    }
    return {};
}

static std::string shell_quote_if_needed(const std::string &path) {
    TRACY_ZONE;
    // Commands run through "sh -c": quote paths the shell would split or expand.
    if (path.find_first_of(" \t'\"$`\\&;|<>()*?[]{}!#~") == std::string::npos)
        return path;
    std::string quoted = "'";
    for (char ch : path) {
        if (ch == '\'')
            quoted += "'\\''";
        else
            quoted += ch;
    }
    return quoted + "'";
}

// Files dropped onto the icons area of the dock open the pin editor with the
// file as the command, so it can be pinned.
static void setup_dock_file_drop(Dock *dock) {
    TRACY_ZONE;
    auto rw = dock->window->raw_window;
    rw->accepts_file_drop = [dock](RawWindow *rw, float x, float y) {
        std::lock_guard<std::mutex> lock(rw->creator->mutex);
        auto icons = container_by_name("icons", dock->window->root);
        if (!icons)
            return false;
        return bounds_contains(icons->real_bounds, (int) (x * rw->dpi), (int) (y * rw->dpi));
    };
    rw->on_file_drop = [](RawWindow *, float, float, std::string uri_list) {
        auto path = first_path_from_uri_list(uri_list);
        if (path.empty())
            return;
        edit_pin::open("", "", shell_quote_if_needed(path));
    };
}

static void schedule_startup_audio_update(Dock *dock) {
    TRACY_ZONE;
    windowing::timer(dock->app, 1000, [](void *data) {
        auto dock = static_cast<Dock *>(data);
        total_update();
        if (++dock->startup_audio_update_count < 30)
            schedule_startup_audio_update(dock);
    }, dock);
}

void dock_start(std::stop_token stop, std::string monitor_name) {
    TRACY_ZONE;
    // Docks can be recreated, so always pick up the persisted setting before
    // the first grouping pass.
    if (set) {
        merge_windows = set->dock_merge_windows;
        dock_style = parse_dock_style(set->dock_style);
    }
    dock_start_time = get_current_time_in_ms();

    if (!monitor_name.empty()) {
        for (auto d : active_docks()) {
            std::lock_guard<std::mutex> lock(d->app->mutex);

            // A dock that is still shutting down (monitor disabled then re-enabled) doesn't count.
            if (d->creation_settings.monitor_name == monitor_name && !d->closing) {
                return; // already created that dock
            }
        }
    }
    auto owner = std::shared_ptr<Dock>(new Dock, [](Dock *dock) {
        destroy_bubbly_bar_cache(dock);
        delete dock->app;
        if (dock->window) {
            delete dock->window->root;
            delete dock->window;
        }
        delete dock->collection;
        delete dock;
    });
    auto dock = owner.get();
    dock->app = windowing::open_app(stop);
    if (!dock->app)
        return;
    dock->collection = new Windows;
    RawWindowSettings settings;
    settings.pos.w = 0;
    settings.pos.h = 40;
    settings.name = "Dock";
    settings.alignment = current_alignment;
    settings.monitor_name = monitor_name;
    dock->creation_settings = settings;
    dock->window = open_mylar_window(dock->app, WindowType::DOCK, settings);
    if (!dock->window) {
        windowing::close_app(dock->app);
        windowing::main_loop(dock->app);
        return;
    }
    dock->window->raw_window->on_scale_change = [dock](RawWindow *rw, float dpi) {
        if (auto icons = container_by_name("icons", dock->window->root)) {
            for (auto p : icons->children) {
                auto pin = (Pin *) p->user_data;
                pin->scale_change = true;
            }
        }
        //notify("scale change");
    };
    dock->window->root->skip_delete = true;
    dock->window->root->user_data = dock;
    dock->window->root->on_closed = [dock](Container *root) {
        if (finished || plugin_lifetime.stop_requested()) {
            if (auto icons = container_by_name("icons", root))
                write_saved_pins_to_file(icons);
        }
        dock->window = nullptr;
    };
    fill_root(dock->window->root);
    setup_dock_file_drop(dock);
    if (auto icons = container_by_name("icons", dock->window->root))
        load_saved_pins_from_file(icons);
    dock->window->root->alignment = ALIGN_RIGHT;
    {
        std::lock_guard lock(docks_mutex);
        docks.push_back(owner);
    }
    {
        std::vector<NotificationInfo> queued;
        {
            std::lock_guard<std::mutex> qlock(pending_notifications_mutex);
            queued.swap(pending_notifications);
        }
        for (const auto &ni : queued) {
            windowing::run_on_app(dock->app, [dock, ni]() {
                show_notification_on_dock(dock, ni);
            });
        }
    }
    bluetooth_watch_dock(dock);
    wifi_watch_dock(dock);
    total_update();
    schedule_startup_audio_update(dock);
    windowing::main_loop(dock->app);
    cleanup_dock_notifications(dock);
    bool last;
    {
        std::lock_guard lock(docks_mutex);
        std::erase(docks, owner);
        last = docks.empty();
        if (last)
            finished = true;
    }
    if (last) {
        battery_stop();
        brightness_stop();
        wifi_stop();
    }
    if (finished && dock->window && dock->window->root) {
        if (auto icons = container_by_name("icons", dock->window->root))
            write_saved_pins_to_file(icons);
    }
    cleanup_popup_frames();
    cleanup_cached_pango_fonts();
    drawing::cleanup_thread_resources();
}

static int get_dock_alignment() {
    return hypriso->get_varint("plugin:mylardesktop:dock", 3);
}

void dock::start(std::string monitor_name) {
    TRACY_ZONE;
    if (plugin_lifetime.stop_requested())
        return;
    if (set) {
        merge_windows = set->dock_merge_windows;
        dock_style = parse_dock_style(set->dock_style);
    }

    if (monitor_name.empty())
        monitor_name = hypriso->monitor_name(hypriso->monitor_from_cursor());
    if (monitor_name == "FALLBACK")
        return;
    current_alignment = get_dock_alignment();

    finished = false;
    bluetooth_start();
    brightness_probe_async();

    dock_threads.push_back({monitor_name, std::jthread(dock_start, monitor_name)});

    preload_scripts();
}

void dock::stop(std::string monitor_name) {
    TRACY_ZONE;
    if (!monitor_name.empty()) {
        for (auto dock : active_docks())
            if (dock->creation_settings.monitor_name == monitor_name)
                dock->closing = true;
        for (auto &worker : dock_threads)
            if (worker.monitor == monitor_name)
                worker.thread.request_stop();
        std::erase_if(dock_threads, [&](const auto &worker) {
            return worker.monitor == monitor_name;
        });
        return;
    }

    finished = true;
    for (auto &worker : dock_threads)
        worker.thread.request_stop();
    bluetooth_stop();
    battery_stop();
    brightness_stop();
    wifi_stop();
    dock_threads.clear(); // jthread joins after every client has received its stop request.
    stop_dock_workers();
}

static bool path_is_under_dir(const std::string &path, const std::string &dir) {
    if (dir.empty() || path.size() <= dir.size())
        return false;
    return path.compare(0, dir.size(), dir) == 0 && path[dir.size()] == '/';
}

static bool path_matches_dir_or_canonical(const std::string &candidate, const std::string &dir, const std::string &canonical_dir) {
    return path_is_under_dir(candidate, dir) ||
           (!canonical_dir.empty() && path_is_under_dir(candidate, canonical_dir));
}

struct ProcEnv {
    std::string appimage;
    std::string appdir;
    std::string flatpak_id;
    std::string container;
    std::string snap;
    std::string snap_instance_name;
    std::string snap_name;
    std::string wineprefix;
    std::string wineloader;
    std::string steam_app_id;
    std::string steam_game_id;
    std::string gio_desktop_file;
    std::string gio_desktop_file_pid;
};

static ProcEnv read_proc_env(int pid) {
    TRACY_ZONE;
    ProcEnv env;
    std::ifstream environ_file("/proc/" + std::to_string(pid) + "/environ", std::ios::binary);
    if (!environ_file)
        return env;

    auto match_key = [](const std::string &entry, std::string_view key, std::string &out) -> bool {
        if (entry.size() > key.size() && entry.compare(0, key.size(), key) == 0 && entry[key.size()] == '=') {
            out = entry.substr(key.size() + 1);
            return true;
        }
        return false;
    };

    std::string entry;
    while (std::getline(environ_file, entry, '\0')) {
        match_key(entry, "APPIMAGE", env.appimage) ||
        match_key(entry, "APPDIR", env.appdir) ||
        match_key(entry, "FLATPAK_ID", env.flatpak_id) ||
        match_key(entry, "container", env.container) ||
        match_key(entry, "SNAP", env.snap) ||
        match_key(entry, "SNAP_INSTANCE_NAME", env.snap_instance_name) ||
        match_key(entry, "SNAP_NAME", env.snap_name) ||
        match_key(entry, "WINEPREFIX", env.wineprefix) ||
        match_key(entry, "WINELOADER", env.wineloader) ||
        match_key(entry, "SteamAppId", env.steam_app_id) ||
        match_key(entry, "SteamGameId", env.steam_game_id) ||
        match_key(entry, "GIO_LAUNCHED_DESKTOP_FILE", env.gio_desktop_file) ||
        match_key(entry, "GIO_LAUNCHED_DESKTOP_FILE_PID", env.gio_desktop_file_pid);
    }
    return env;
}

static bool is_wine_binary_name(std::string name) {
    TRACY_ZONE;
    constexpr std::string_view kDeleted = " (deleted)";
    if (name.size() > kDeleted.size() && name.compare(name.size() - kDeleted.size(), kDeleted.size(), kDeleted) == 0)
        name.resize(name.size() - kDeleted.size());
    size_t slash = name.rfind('/');
    if (slash != std::string::npos)
        name = name.substr(slash + 1);
    return name == "wine" || name == "wine64" || name == "wine-preloader" || name == "wine64-preloader";
}

static bool looks_like_windows_path(const std::string &s) {
    return s.size() >= 3 && std::isalpha((unsigned char) s[0]) && s[1] == ':' && (s[2] == '\\' || s[2] == '/');
}

static bool is_wine_process(const std::string &exe_path, const std::vector<std::string> &cmdline_args) {
    TRACY_ZONE;
    if (!exe_path.empty() && is_wine_binary_name(exe_path))
        return true;
    if (!cmdline_args.empty() && looks_like_windows_path(cmdline_args[0]))
        return true;
    return false;
}

static bool process_runs_under_dir(const std::string &exe_path,
                                   const std::vector<std::string> &cmdline_args,
                                   std::string dir) {
    TRACY_ZONE;
    if (dir.empty())
        return false;
    while (dir.size() > 1 && dir.back() == '/')
        dir.pop_back();

    std::error_code canon_ec;
    std::string canonical_dir = std::filesystem::canonical(dir, canon_ec).string();
    if (canon_ec)
        canonical_dir.clear();

    if (path_matches_dir_or_canonical(exe_path, dir, canonical_dir))
        return true;

    for (const auto &arg : cmdline_args) {
        if (path_matches_dir_or_canonical(arg, dir, canonical_dir))
            return true;
        size_t eq = arg.find('=');
        if (eq != std::string::npos && path_matches_dir_or_canonical(arg.substr(eq + 1), dir, canonical_dir))
            return true;
    }
    return false;
}

static std::string read_flatpak_id_from_info(int pid) {
    TRACY_ZONE;
    std::ifstream info("/proc/" + std::to_string(pid) + "/root/.flatpak-info");
    if (!info)
        return {};
    bool in_application = false;
    std::string line;
    while (std::getline(info, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty() || line[0] == '#')
            continue;
        if (line.front() == '[') {
            in_application = (line == "[Application]");
            continue;
        }
        if (in_application && line.rfind("name=", 0) == 0)
            return line.substr(5);
    }
    return {};
}

static int detect_steam_app_id_from_proc(const ProcEnv &env,
                                         const std::string &exe_path,
                                         const std::vector<std::string> &cmdline_args) {
    TRACY_ZONE;
    const std::string &raw = !env.steam_app_id.empty() ? env.steam_app_id : env.steam_game_id;
    if (raw.empty() || !std::all_of(raw.begin(), raw.end(), [](unsigned char c) { return std::isdigit(c); }))
        return -1;
    int id = -1;
    try {
        id = std::stoi(raw);
    } catch (...) {
        return -1;
    }
    if (id <= 0)
        return -1;

    // Guard against unrelated apps (e.g. a browser opened by a game) inheriting SteamAppId.
    bool looks_like_game = is_wine_process(exe_path, cmdline_args) ||
                           exe_path.find("/steamapps/") != std::string::npos;
    if (!looks_like_game) {
        for (const auto &arg : cmdline_args) {
            if (arg.find("/steamapps/") != std::string::npos) {
                looks_like_game = true;
                break;
            }
        }
    }
    return looks_like_game ? id : -1;
}

static std::mutex resolved_window_icons_mutex;
static std::unordered_map<int, std::string> resolved_window_icons;

static void set_resolved_window_icon(int cid, const std::string &icon) {
    TRACY_ZONE;
    if (icon.empty())
        return;
    std::lock_guard<std::mutex> lock(resolved_window_icons_mutex);
    resolved_window_icons[cid] = icon;
}

static void clear_resolved_window_icon(int cid) {
    std::lock_guard<std::mutex> lock(resolved_window_icons_mutex);
    resolved_window_icons.erase(cid);
}

static std::filesystem::path app_icon_cache_dir() {
    TRACY_ZONE;
    if (const char *xdg = getenv("XDG_CACHE_HOME"); xdg && *xdg)
        return std::filesystem::path(xdg) / "mylar" / "app-icons";
    if (const char *home = getenv("HOME"); home && *home)
        return std::filesystem::path(home) / ".cache" / "mylar" / "app-icons";
    return "/tmp/mylar-app-icons";
}

static std::string hash_icon_key(std::string_view key) {
    TRACY_ZONE;
    uint64_t h = 14695981039346656037ULL;
    for (unsigned char c : key) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    char buf[17];
    std::snprintf(buf, sizeof(buf), "%016llx", (unsigned long long) h);
    return buf;
}

static std::string detect_image_extension(const std::filesystem::path &src) {
    TRACY_ZONE;
    std::ifstream in(src, std::ios::binary);
    if (in) {
        char buf[64] = {};
        in.read(buf, sizeof(buf));
        std::streamsize n = in.gcount();
        if (n >= 8 && std::memcmp(buf, "\x89PNG\r\n\x1a\n", 8) == 0)
            return ".png";
        if (n >= 3 && (unsigned char) buf[0] == 0xFF && (unsigned char) buf[1] == 0xD8 && (unsigned char) buf[2] == 0xFF)
            return ".jpg";
        std::string_view head(buf, (size_t) n);
        if (head.find("/* XPM */") != std::string_view::npos)
            return ".xpm";
        size_t pos = 0;
        if (head.size() >= 3 && (unsigned char) head[0] == 0xEF && (unsigned char) head[1] == 0xBB && (unsigned char) head[2] == 0xBF)
            pos = 3;
        while (pos < head.size() && std::isspace((unsigned char) head[pos]))
            ++pos;
        if (head.substr(pos).starts_with("<svg") || head.substr(pos).starts_with("<?xml"))
            return ".svg";
    }
    std::string ext = to_lower(src.extension().string());
    if (ext == ".png" || ext == ".svg" || ext == ".xpm" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".webp")
        return ext;
    return {};
}

static std::string cache_icon_file(const std::filesystem::path &src, const std::string &prefix, const std::string &key) {
    TRACY_ZONE;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(src, ec) || access(src.c_str(), R_OK) != 0)
        return {};
    std::string ext = detect_image_extension(src);
    if (ext.empty())
        return {};

    std::filesystem::path dir = app_icon_cache_dir();
    std::filesystem::create_directories(dir, ec);
    if (ec)
        return {};

    std::filesystem::path dst = dir / (prefix + "-" + hash_icon_key(key) + ext);
    auto src_size = std::filesystem::file_size(src, ec);
    if (!ec && std::filesystem::is_regular_file(dst, ec)) {
        auto dst_size = std::filesystem::file_size(dst, ec);
        if (!ec && dst_size == src_size && dst_size > 0)
            return dst.string();
    }

    static std::atomic<uint64_t> tmp_seq{0};
    std::filesystem::path tmp = dst;
    tmp += ".tmp." + std::to_string(getpid()) + "." + std::to_string(tmp_seq.fetch_add(1));
    std::filesystem::copy_file(src, tmp, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return {};
    }
    std::filesystem::rename(tmp, dst, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return {};
    }
    return dst.string();
}

static std::string cache_xwayland_window_icon(int cid, const std::string &key) {
    TRACY_ZONE;
    if (key.empty())
        return {};
    cairo_surface_t *native = hypriso->get_icon_on_window(cid, 0);
    if (!native)
        return {};

    std::error_code ec;
    std::filesystem::path dir = app_icon_cache_dir();
    std::filesystem::create_directories(dir, ec);
    if (ec) {
        cairo_surface_destroy(native);
        return {};
    }

    std::filesystem::path dst = dir / ("xicon-" + hash_icon_key(key) + ".png");
    static std::atomic<uint64_t> tmp_seq{0};
    std::filesystem::path tmp = dst;
    tmp += ".tmp." + std::to_string(getpid()) + "." + std::to_string(tmp_seq.fetch_add(1));

    cairo_status_t st = cairo_surface_write_to_png(native, tmp.c_str());
    cairo_surface_destroy(native);
    if (st != CAIRO_STATUS_SUCCESS) {
        std::filesystem::remove(tmp, ec);
        return {};
    }
    std::filesystem::rename(tmp, dst, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return {};
    }
    return dst.string();
}

static std::string find_appimage_mount_dir(const ProcEnv &env,
                                           const std::string &exe_path,
                                           const std::vector<std::string> &cmdline_args) {
    TRACY_ZONE;
    if (!env.appdir.empty())
        return env.appdir;
    auto extract_mount = [](const std::string &p) -> std::string {
        for (std::string_view prefix : {"/tmp/.mount_", "/tmp/appimage_extracted_"}) {
            if (p.rfind(prefix, 0) == 0) {
                size_t slash = p.find('/', prefix.size());
                return slash == std::string::npos ? p : p.substr(0, slash);
            }
        }
        return {};
    };
    if (std::string d = extract_mount(exe_path); !d.empty())
        return d;
    if (!cmdline_args.empty())
        return extract_mount(cmdline_args[0]);
    return {};
}

static std::string find_appimage_icon(const ProcEnv &env,
                                      const std::string &exe_path,
                                      const std::vector<std::string> &cmdline_args) {
    TRACY_ZONE;
    std::string appdir = find_appimage_mount_dir(env, exe_path, cmdline_args);
    if (appdir.empty())
        return {};
    std::filesystem::path root(appdir);
    std::error_code ec;
    if (!std::filesystem::is_directory(root, ec))
        return {};

    auto try_cache = [&](const std::filesystem::path &candidate) -> std::string {
        std::error_code rec;
        auto resolved = std::filesystem::canonical(candidate, rec);
        if (rec)
            resolved = candidate;
        return cache_icon_file(resolved, "appimage", env.appimage);
    };

    // 1. Check root *.desktop inside APPDIR for Icon=
    for (const auto &entry : std::filesystem::directory_iterator(root, ec)) {
        if (ec)
            break;
        if (entry.path().extension() != ".desktop")
            continue;
        std::string icon_name = desktop_icon_for_file(entry.path());
        if (icon_name.empty())
            continue;
        if (icon_name[0] == '/') {
            if (auto cached = try_cache(icon_name); !cached.empty())
                return cached;
            continue;
        }
        for (const char *ext : {"", ".svg", ".png", ".xpm"}) {
            if (auto cached = try_cache(root / (icon_name + ext)); !cached.empty())
                return cached;
        }
        for (const char *rel : {
            "usr/share/icons/hicolor/scalable/apps",
            "usr/share/icons/hicolor/256x256/apps",
            "usr/share/icons/hicolor/128x128/apps",
            "usr/share/icons/hicolor/64x64/apps",
            "usr/share/icons/hicolor/48x48/apps",
        }) {
            for (const char *ext : {".svg", ".png", ""}) {
                if (auto cached = try_cache(root / rel / (icon_name + ext)); !cached.empty())
                    return cached;
            }
        }
    }

    // 2. Fallback to AppImage spec standard .DirIcon
    if (auto cached = try_cache(root / ".DirIcon"); !cached.empty())
        return cached;

    return {};
}

// AppImage runtimes expose the real .AppImage path in APPIMAGE and the mounted/
// extracted squashfs root in APPDIR. Verify the process actually runs out of
// APPDIR so child processes launched from an AppImage (e.g. a terminal or IDE)
// don't falsely inherit its APPIMAGE path.
static std::string get_appimage_launch_command(const ProcEnv &env,
                                               const std::string &exe_path,
                                               const std::vector<std::string> &cmdline_args) {
    TRACY_ZONE;
    if (env.appimage.empty())
        return {};

    bool matches = false;
    if (!env.appdir.empty()) {
        matches = process_runs_under_dir(exe_path, cmdline_args, env.appdir);
    } else {
        auto looks_like_appimage_mount = [](const std::string &p) {
            return p.rfind("/tmp/.mount_", 0) == 0 || p.rfind("/tmp/appimage_extracted_", 0) == 0;
        };
        if (looks_like_appimage_mount(exe_path) || (!cmdline_args.empty() && looks_like_appimage_mount(cmdline_args[0])))
            matches = true;
    }

    return matches ? shell_quote_if_needed(env.appimage) : std::string{};
}

static std::string get_flatpak_app_id(int pid,
                                      const ProcEnv &env,
                                      const std::string &exe_path,
                                      const std::vector<std::string> &cmdline_args) {
    TRACY_ZONE;
    std::string app_id = read_flatpak_id_from_info(pid);
    if (app_id.empty() && !env.flatpak_id.empty()) {
        bool in_sandbox = (env.container == "flatpak") ||
                          exe_path.rfind("/app/", 0) == 0 ||
                          (!cmdline_args.empty() && cmdline_args[0].rfind("/app/", 0) == 0);
        if (in_sandbox)
            app_id = env.flatpak_id;
    }
    return app_id;
}

static std::string find_flatpak_icon(const std::string &app_id) {
    TRACY_ZONE;
    if (app_id.empty())
        return {};
    std::vector<std::filesystem::path> dirs;
    if (const char *home = getenv("HOME"); home && *home)
        dirs.push_back(std::filesystem::path(home) / ".local/share/flatpak/exports/share/applications");
    dirs.emplace_back("/var/lib/flatpak/exports/share/applications");
    for (const auto &dir : dirs) {
        std::filesystem::path desktop = dir / (app_id + ".desktop");
        if (std::string icon = desktop_icon_for_file(desktop); !icon.empty())
            return icon;
    }
    return app_id;
}

static std::string normalize_snap_icon_path(std::string path, const std::string &snap_name, const std::string &snap_root) {
    TRACY_ZONE;
    if (path.empty())
        return {};
    constexpr std::string_view kSnapVar = "${SNAP}";
    if (path.rfind(kSnapVar, 0) == 0 && !snap_root.empty())
        path = snap_root + path.substr(kSnapVar.size());
    std::string prefix = "/snap/" + snap_name + "/";
    if (path.rfind(prefix, 0) == 0) {
        size_t rev_end = path.find('/', prefix.size());
        if (rev_end != std::string::npos) {
            std::string current_path = prefix + "current" + path.substr(rev_end);
            if (access(current_path.c_str(), R_OK) == 0)
                return current_path;
        }
    }
    return path;
}

static std::string find_snap_icon(const ProcEnv &env, const std::string &snap_name) {
    TRACY_ZONE;
    if (snap_name.empty())
        return {};
    std::string snap_root = "/snap/" + snap_name + "/current";
    if (access(snap_root.c_str(), R_OK) != 0)
        snap_root = env.snap;

    auto read_snap_desktop = [&](const std::filesystem::path &desktop) -> std::string {
        std::string icon = desktop_icon_for_file(desktop);
        if (icon.empty()) {
            // desktop_icon_for_file rejects unreadable absolute paths; handle ${SNAP} manually
            auto entry = desktop_file::read_entry(desktop);
            if (auto it = entry.find("Icon"); it != entry.end())
                icon = it->second;
        }
        icon = normalize_snap_icon_path(icon, snap_name, snap_root);
        if (!icon.empty() && icon[0] == '/' && access(icon.c_str(), R_OK) != 0)
            return {};
        return icon;
    };

    std::filesystem::path snapd_apps("/var/lib/snapd/desktop/applications");
    if (std::string icon = read_snap_desktop(snapd_apps / (snap_name + "_" + snap_name + ".desktop")); !icon.empty())
        return icon;
    if (std::string icon = read_snap_desktop(snapd_apps / (snap_name + ".desktop")); !icon.empty())
        return icon;

    std::error_code ec;
    if (std::filesystem::is_directory(snapd_apps, ec)) {
        std::string prefix = snap_name + "_";
        for (const auto &entry : std::filesystem::directory_iterator(snapd_apps, ec)) {
            if (ec)
                break;
            auto fname = entry.path().filename().string();
            if (fname.rfind(prefix, 0) == 0 && entry.path().extension() == ".desktop") {
                if (std::string icon = read_snap_desktop(entry.path()); !icon.empty())
                    return icon;
            }
        }
    }

    if (!snap_root.empty()) {
        std::filesystem::path gui_dir = std::filesystem::path(snap_root) / "meta" / "gui";
        if (std::filesystem::is_directory(gui_dir, ec)) {
            for (const auto &entry : std::filesystem::directory_iterator(gui_dir, ec)) {
                if (ec)
                    break;
                if (entry.path().extension() == ".desktop") {
                    if (std::string icon = read_snap_desktop(entry.path()); !icon.empty())
                        return icon;
                }
            }
            for (const char *name : {"icon.svg", "icon.png"}) {
                std::filesystem::path p = gui_dir / name;
                if (access(p.c_str(), R_OK) == 0)
                    return p.string();
            }
        }
    }

    return snap_name;
}

static std::string extract_wine_exe_name(const std::vector<std::string> &cmdline_args) {
    TRACY_ZONE;
    auto basename_win = [](const std::string &arg) -> std::string {
        size_t pos = arg.find_last_of("\\/");
        return pos == std::string::npos ? arg : arg.substr(pos + 1);
    };
    for (const auto &arg : cmdline_args) {
        if (arg.empty() || is_wine_binary_name(arg))
            continue;
        std::string base = basename_win(arg);
        if (to_lower(base).ends_with(".exe"))
            return base;
    }
    if (!cmdline_args.empty() && !is_wine_binary_name(cmdline_args[0]))
        return basename_win(cmdline_args[0]);
    return {};
}

static std::string find_steam_game_icon(int app_id) {
    TRACY_ZONE;
    std::string theme_name = fz("steam_icon_{}", app_id);
    if (icons_loaded && !one_shot_icon(48, {theme_name}).empty())
        return theme_name;

    if (const char *home = getenv("HOME"); home && *home) {
        std::filesystem::path h(home);
        for (const auto &base : {
            h / ".local/share/Steam/appcache/librarycache",
            h / ".steam/steam/appcache/librarycache",
        }) {
            for (const auto &candidate : {
                base / (std::to_string(app_id) + "_icon.png"),
                base / (std::to_string(app_id) + "_icon.jpg"),
                base / std::to_string(app_id) / (std::to_string(app_id) + "_icon.png"),
                base / std::to_string(app_id) / (std::to_string(app_id) + "_icon.jpg"),
            }) {
                if (access(candidate.c_str(), R_OK) == 0)
                    return candidate.string();
            }
        }
    }
    return theme_name;
}

static std::string get_wine_launch_command(const ProcEnv &env,
                                           const std::string &exe_path,
                                           const std::vector<std::string> &cmdline_args) {
    TRACY_ZONE;
    if (cmdline_args.empty() || !is_wine_process(exe_path, cmdline_args))
        return {};

    std::string cmd;
    if (!env.wineprefix.empty())
        cmd += "WINEPREFIX=" + shell_quote_if_needed(env.wineprefix) + " ";

    if (!is_wine_binary_name(cmdline_args[0])) {
        if (!env.wineloader.empty() && access(env.wineloader.c_str(), X_OK) == 0)
            cmd += shell_quote_if_needed(env.wineloader) + " ";
        else
            cmd += "wine ";
    }

    for (size_t i = 0; i < cmdline_args.size(); ++i) {
        if (cmdline_args[i].empty())
            continue;
        if (i > 0)
            cmd += ' ';
        cmd += shell_quote_if_needed(cmdline_args[i]);
    }
    return cmd;
}

struct LaunchCommandInfo {
    std::string command;
    std::string icon;
    bool specialized = false;
    bool from_gio_desktop_file = false;
    int steam_app_id = -1;
};

// This happens on the main thread, not the dock thread
static LaunchCommandInfo resolve_launch_command(int cid) {
    TRACY_ZONE;
    LaunchCommandInfo info;

    int pid = hypriso->get_pid(cid);
    if (pid == -1)
        return info;

    std::vector<std::string> cmdline_args;
    std::ifstream cmdline("/proc/" + std::to_string(pid) + "/cmdline", std::ios::binary);
    std::string arg;
    while (std::getline(cmdline, arg, '\0'))
        cmdline_args.push_back(std::move(arg));

    std::error_code exe_ec;
    std::string exe_path = std::filesystem::read_symlink("/proc/" + std::to_string(pid) + "/exe", exe_ec).string();
    if (exe_ec)
        exe_path.clear();

    ProcEnv env = read_proc_env(pid);

    info.steam_app_id = detect_steam_app_id_from_proc(env, exe_path, cmdline_args);

    if (std::string cmd = get_appimage_launch_command(env, exe_path, cmdline_args); !cmd.empty()) {
        info.command = std::move(cmd);
        info.icon = find_appimage_icon(env, exe_path, cmdline_args);
        info.specialized = true;
        return info;
    }

    if (std::string app_id = get_flatpak_app_id(pid, env, exe_path, cmdline_args); !app_id.empty()) {
        info.command = "flatpak run " + shell_quote_if_needed(app_id);
        info.icon = find_flatpak_icon(app_id);
        info.specialized = true;
        return info;
    }

    {
        const std::string &snap_name = !env.snap_instance_name.empty() ? env.snap_instance_name : env.snap_name;
        if (!snap_name.empty() && !env.snap.empty() && process_runs_under_dir(exe_path, cmdline_args, env.snap)) {
            info.command = "snap run " + shell_quote_if_needed(snap_name);
            info.icon = find_snap_icon(env, snap_name);
            info.specialized = true;
            return info;
        }
    }

    if (std::string cmd = get_wine_launch_command(env, exe_path, cmdline_args); !cmd.empty()) {
        info.command = std::move(cmd);
        if (std::string exe_name = extract_wine_exe_name(cmdline_args); !exe_name.empty())
            info.icon = desktop_icon_for_wine_exe(exe_name, env.wineprefix);
        info.specialized = true;
        return info;
    }

    if (!env.gio_desktop_file.empty() && env.gio_desktop_file_pid == std::to_string(pid)) {
        info.icon = desktop_icon_for_file(env.gio_desktop_file);
        if (std::string cmd = desktop_exec_for_file(env.gio_desktop_file); !cmd.empty()) {
            info.command = std::move(cmd);
            info.specialized = true;
            info.from_gio_desktop_file = true;
            return info;
        }
    }

    for (size_t i = 0; i < cmdline_args.size(); ++i) {
        if (cmdline_args[i].empty())
            continue;
        if (!info.command.empty())
            info.command += ' ';
        info.command += shell_quote_if_needed(cmdline_args[i]);
    }
    return info;
}

std::string get_launch_command(int cid) {
    return resolve_launch_command(cid).command;
}

std::string get_steam_launch_command(const std::string& app_name) {
    TRACY_ZONE;
    const std::string prefix = "steam_icon_";
    if (app_name.rfind(prefix, 0) == 0 && app_name.size() > prefix.size())
        return "steam steam://rungameid/" + app_name.substr(prefix.size());
    return "";
}

static bool icon_candidate_is_usable(const std::string &candidate) {
    TRACY_ZONE;
    if (candidate.empty())
        return false;
    if (candidate[0] == '/')
        return access(candidate.c_str(), R_OK) == 0;
    if (!icons_loaded)
        return true;
    return !one_shot_icon(48, {candidate, to_lower(candidate), c3ic_fix_wm_class(candidate), to_lower(c3ic_fix_wm_class(candidate))}).empty();
}

static std::string resolve_best_icon_for_window(int cid, const LaunchCommandInfo &launch, const std::string &stack_rule, bool &is_steam_game, std::string *steam_command_out = nullptr) {
    TRACY_ZONE;
    std::string icon = stack_rule;
    is_steam_game = false;

    // Steam games (X11 property, or SteamAppId/SteamGameId env for Wayland/Proton)
    if (stack_rule != "steam") {
        int id = hypriso->is_x11(cid) ? hypriso->steam_id(cid) : -1;
        if (id == -1)
            id = launch.steam_app_id;
        if (id != -1) {
            icon = find_steam_game_icon(id);
            if (steam_command_out)
                *steam_command_out = get_steam_launch_command(fz("steam_icon_{}", id));
            is_steam_game = true;
            return icon;
        }
    }

    if (icon_candidate_is_usable(launch.icon))
        return launch.icon;

    std::string desktop_icon = desktop_icon_for_wm_class(stack_rule);
    if (icon_candidate_is_usable(desktop_icon))
        return desktop_icon;

    return icon;
}

std::string dock::find_window_icon_path(int cid, int size) {
    TRACY_ZONE;
    if (!icons_loaded)
        return {};

    std::string icon;
    {
        std::lock_guard<std::mutex> lock(resolved_window_icons_mutex);
        if (auto it = resolved_window_icons.find(cid); it != resolved_window_icons.end())
            icon = it->second;
    }

    std::string raw_class = hypriso->class_name(cid);
    std::string stack_rule = c3ic_fix_wm_class(raw_class);
    if (icon.empty()) {
        LaunchCommandInfo launch = resolve_launch_command(cid);
        bool is_steam_game = false;
        icon = resolve_best_icon_for_window(cid, launch, stack_rule, is_steam_game);
        set_resolved_window_icon(cid, icon);
    }

    return one_shot_icon(size, {
        icon,
        to_lower(icon),
        c3ic_fix_wm_class(icon),
        to_lower(c3ic_fix_wm_class(icon)),
        raw_class,
        to_lower(raw_class),
        stack_rule,
        to_lower(stack_rule),
    });
}

// This happens on the main thread, not the dock thread
void dock::add_window(int cid) {
    TRACY_ZONE;
    LaunchCommandInfo launch = resolve_launch_command(cid);
    std::string command = launch.command;
    std::string stack_rule = c3ic_fix_wm_class(hypriso->class_name(cid));
    bool is_steam_game = false;
    std::string steam_command;
    std::string icon = resolve_best_icon_for_window(cid, launch, stack_rule, is_steam_game, &steam_command);
    if (is_steam_game && !steam_command.empty())
        command = steam_command;

    bool matched_existing = false;
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        if (auto c = container_by_name("icons", d->window->root)) {
            for (auto ch : c->children) {
                auto pin = (Pin *) ch->user_data;
                if (pin->stacking_rule == stack_rule) {
                    command = pin->command;
                    icon = pin->icon;
                    matched_existing = true;
                    break;
                }
            }
        }
        if (matched_existing)
            break;
    }

    if (!matched_existing && !is_steam_game && !launch.from_gio_desktop_file) {
        std::string desktop_exec = desktop_exec_for_wm_class(stack_rule);
        if (!desktop_exec.empty())
            command = desktop_exec;
    }

    set_resolved_window_icon(cid, icon);

    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);

        // Check if cid should even be displayed in dock
        if (!hypriso->alt_tabbable(cid))
            return;

        Window *window = new Window;
        window->cid = cid;
        window->on_workspace = window_on_dock_workspace(d, cid);
        window->stack_rule = stack_rule;
        window->title = hypriso->title_name(cid);
        window->window_icon = icon;
        window->command = command;

        if (hypriso->has_focus(cid))
            active_cid = cid;

        // Synchronize
        std::lock_guard<std::mutex> guard(d->collection->mut);
        d->collection->to_be_added.push_back(window);
        windowing::redraw(d->window->raw_window);
    }
}

// Called on the main thread when the icon cache finishes loading (or rescanning).
void dock::on_icons_loaded() {
    TRACY_ZONE;
    if (!icons_loaded)
        return;

    std::unordered_map<int, std::string> re_resolved;
    for (int cid : get_window_stacking_order()) {
        LaunchCommandInfo launch = resolve_launch_command(cid);
        std::string stack_rule = c3ic_fix_wm_class(hypriso->class_name(cid));
        bool is_steam_game = false;
        std::string icon = resolve_best_icon_for_window(cid, launch, stack_rule, is_steam_game);

        bool matched_pinned = false;
        for (auto d : active_docks()) {
            std::lock_guard<std::mutex> lock(d->app->mutex);
            if (auto c = container_by_name("icons", d->window->root)) {
                for (auto ch : c->children) {
                    auto pin = (Pin *) ch->user_data;
                    if (pin->pinned && pin->stacking_rule == stack_rule) {
                        icon = pin->icon;
                        matched_pinned = true;
                        break;
                    }
                }
            }
            if (matched_pinned)
                break;
        }

        set_resolved_window_icon(cid, icon);
        re_resolved.emplace(cid, std::move(icon));
    }

    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        {
            std::lock_guard<std::mutex> guard(d->collection->mut);
            for (auto *w : d->collection->list) {
                if (auto it = re_resolved.find(w->cid); it != re_resolved.end())
                    w->window_icon = it->second;
            }
            for (auto *w : d->collection->to_be_added) {
                if (auto it = re_resolved.find(w->cid); it != re_resolved.end())
                    w->window_icon = it->second;
            }
        }
        if (auto c = container_by_name("icons", d->window->root)) {
            for (auto ch : c->children) {
                auto *pin = (Pin *) ch->user_data;
                if (!pin->pinned) {
                    for (const auto &w : pin->windows) {
                        if (auto it = re_resolved.find(w.cid); it != re_resolved.end()) {
                            if (pin->icon != it->second) {
                                pin->icon = it->second;
                                pin->attempted_load = false;
                            }
                            break;
                        }
                    }
                }
                if (!pin->icon_surf || pin->using_fallback_icon)
                    pin->attempted_load = false;
            }
        }
        windowing::redraw(d->window->raw_window);
    }
}

// This happens on the main thread, not the dock thread
void dock::remove_window(int cid) {
    TRACY_ZONE;
    clear_resolved_window_icon(cid);
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        std::lock_guard<std::mutex> guard(d->collection->mut);
        // merge_to_be_into_list applies removals before additions. If this
        // window's add is still pending (opened and closed before the dock
        // thread laid out), the removal would be a no-op and the add would
        // then insert a dead window that never goes away. Cancel the add.
        auto &pending = d->collection->to_be_added;
        for (int i = pending.size() - 1; i >= 0; i--) {
            if (pending[i]->cid == cid) {
                delete pending[i];
                pending.erase(pending.begin() + i);
            }
        }
        d->collection->to_be_removed.push_back(cid);
        windowing::redraw(d->window->raw_window);
    }
}

void dock::title_change(int cid, std::string title) {
    TRACY_ZONE;
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        for (auto window : d->collection->list) {
            if (window->cid == cid) {
                window->title = title;
            }
        }
        windowing::redraw(d->window->raw_window);
    }
}

void dock::on_activated(int cid) {
    TRACY_ZONE;
    active_cid = cid;
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        if (auto icons = container_by_name("icons", d->window->root)) {
            for (auto p : icons->children) {
                auto pin = (Pin *) p->user_data;
                for (int i = 0; i < (int) pin->windows.size(); i++) {
                    if (pin->windows[i].cid == cid) {
                        auto copy = pin->windows[i];
                        pin->windows.erase(pin->windows.begin() + i);
                        pin->windows.insert(pin->windows.begin(), copy);
                        break;
                    }
                }
            }
        }
    }
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        windowing::redraw(d->window->raw_window);
    }
}

void dock::on_hidden(int cid, bool hidden) {
    TRACY_ZONE;
    if (set && !set->dock_bounce_animation)
        return;
    const long now = get_current_time_in_ms();
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        bool bounced = false;
        if (auto icons = container_by_name("icons", d->window->root)) {
            for (auto p : icons->children) {
                auto pin = (Pin *) p->user_data;
                for (const auto &window : pin->windows) {
                    if (window.cid == cid) {
                        const bool auto_clicked = click_pin(pin);
                        pin->bounce_start = auto_clicked ? now + pin->zoom_duration : now;
                        pin->bounce_up = !hidden; // down when minimizing, up when restoring
                        bounced = true;
                        break;
                    }
                }
            }
        }
        if (bounced)
            windowing::redraw(d->window->raw_window);
    }
}

void dock::change_in_systray() {
    TRACY_ZONE;
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        if (d->extra && windowing::has_window(d->extra->raw_window))
            windowing::redraw(d->extra->raw_window);
    }
}

void dock::redraw() {
    TRACY_ZONE;
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        update_tiling_menu(d);
        windowing::redraw(d->window->raw_window);
    }
}

// Called on the main thread after workspace and monitor assignments settle.
void dock::update_workspaces() {
    TRACY_ZONE;
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        update_tiling_menu(d);
        for (auto window : d->collection->list)
            window->on_workspace = window_on_dock_workspace(d, window->cid);
        for (auto window : d->collection->to_be_added)
            window->on_workspace = window_on_dock_workspace(d, window->cid);
        windowing::redraw(d->window->raw_window);
    }
}

void dock::set_dock_merge(bool enabled) {
    TRACY_ZONE;
    merge_windows = enabled;
    // Rebuild every pin's window list from the collection instead of removing
    // and re-adding windows. Removing and re-adding created separate pins for
    // windows that should have been grouped under an existing pinned icon.
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        if (auto icons = container_by_name("icons", d->window->root)) {
            for (auto pin_container : icons->children) {
                auto *pin = (Pin *) pin_container->user_data;
                if (!pin)
                    continue;
                pin->windows.clear();
                pin->wants_reposition_animation = true;
            }
            d->thumbnails_dirty = true;
        }
    }
    dock::redraw();
}

void dock::set_dock_style(const std::string &style) {
    dock_style = parse_dock_style(style);
    dock::relayout();
}

void dock::relayout() {
    TRACY_ZONE;
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        if (auto icons = container_by_name("icons", d->window->root)) {
            for (auto pin_container : icons->children) {
                if (auto *pin = (Pin *) pin_container->user_data)
                    pin->wants_reposition_animation = true;
            }
        }
    }
    dock::redraw();
}

void dock::toggle_dock_merge() {
    TRACY_ZONE;
    const bool next = set ? !set->dock_merge_windows : !merge_windows.load();
    if (set)
        set->dock_merge_windows = next;
    set_dock_merge(next);
    if (set)
        settings::load_save_settings(true, set);
}

void dock::edit_pin(std::string original_stacking_rule, std::string new_stacking_rule, std::string new_icon, std::string new_command, int insert_index) {
    TRACY_ZONE;
    bool saved = false;
    if (!original_stacking_rule.empty()) {
        for (auto d : active_docks()) {
            std::lock_guard<std::mutex> lock(d->app->mutex);
            if (auto icons = container_by_name("icons", d->window->root)) {
                for (auto p : icons->children) {
                    auto pin = (Pin*)p->user_data;
                    if (pin->stacking_rule == original_stacking_rule) {
                        pin->stacking_rule = new_stacking_rule;
                        pin->command = new_command;
                        pin->icon = new_icon;
                        pin->scale_change = true;
                    }
                }
                if (!saved) {
                    write_saved_pins_to_file(icons);
                    saved = true;
                }
            }
        }
    } else {
        for (auto d : active_docks()) {
            std::lock_guard<std::mutex> lock(d->app->mutex);
            if (auto icons = container_by_name("icons", d->window->root)) {
                bool found = false;
                if (!new_stacking_rule.empty()) {
                    for (auto p : icons->children) {
                        auto pin = (Pin*)p->user_data;
                        if (pin->is_drag_preview)
                            continue;
                        if (pin->stacking_rule == new_stacking_rule) {
                            pin->pinned = true;
                            if (!new_command.empty())
                                pin->command = new_command;
                            if (!new_icon.empty())
                                pin->icon = new_icon;
                            pin->scale_change = true;
                            found = true;
                        }
                    }
                }
                if (!found) {
                    create_pinned_icon(icons, new_stacking_rule, new_command, new_icon);
                    if (insert_index >= 0 && !icons->children.empty()) {
                        auto *created = icons->children.back();
                        icons->children.pop_back();
                        int target = std::clamp(insert_index, 0, static_cast<int>(icons->children.size()));
                        icons->children.insert(icons->children.begin() + target, created);
                        for (auto *ch : icons->children)
                            static_cast<Pin *>(ch->user_data)->wants_reposition_animation = true;
                    }
                }
                if (!saved) {
                    write_saved_pins_to_file(icons);
                    saved = true;
                }
            }
        }
    }
    dock::redraw();
}

static bool pin_matches_identity(const Pin *pin, const std::string &stacking_rule, const std::string &command) {
    TRACY_ZONE;
    if (!pin || !pin->pinned || pin->is_drag_preview)
        return false;
    if (!stacking_rule.empty() && pin->stacking_rule == stacking_rule)
        return true;
    if (!command.empty() && pin->command == command)
        return true;
    return false;
}

bool dock::is_pinned(const std::string &stacking_rule, const std::string &command) {
    TRACY_ZONE;
    if (stacking_rule.empty() && command.empty())
        return false;
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        auto icons = container_by_name("icons", d->window->root);
        if (!icons)
            continue;
        for (auto *p : icons->children) {
            if (pin_matches_identity(static_cast<Pin *>(p->user_data), stacking_rule, command))
                return true;
        }
    }
    return false;
}

void dock::unpin(const std::string &stacking_rule, const std::string &command) {
    TRACY_ZONE;
    if (stacking_rule.empty() && command.empty())
        return;
    bool changed = false;
    bool saved = false;
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        auto icons = container_by_name("icons", d->window->root);
        if (!icons)
            continue;
        bool removed_here = false;
        for (int i = static_cast<int>(icons->children.size()) - 1; i >= 0; --i) {
            auto *p = icons->children[i];
            auto *pin = static_cast<Pin *>(p->user_data);
            if (!pin_matches_identity(pin, stacking_rule, command))
                continue;
            pin->pinned = false;
            changed = true;
            if (pin->windows.empty()) {
                icons->children.erase(icons->children.begin() + i);
                delete p;
                removed_here = true;
            }
        }
        if (removed_here) {
            for (auto *ch : icons->children)
                static_cast<Pin *>(ch->user_data)->wants_reposition_animation = true;
        }
        if (changed && !saved) {
            write_saved_pins_to_file(icons);
            saved = true;
        }
    }
    if (changed)
        dock::redraw();
}

Bounds dock::get_item_location(std::string monitor_name, std::string item_name) {
    TRACY_ZONE;
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        if (d->creation_settings.monitor_name == monitor_name) {
            for (auto c : d->window->root->children) {
                if (c->name == item_name) {
                    Bounds b = c->real_bounds;
                    b.scale(1.0f / d->window->raw_window->dpi);
                    return b;
                }
            }
        }
    }

    return {0, 0, 100, 100};
}

static bool dock_global_bounds(Dock *d, Bounds &out) {
    TRACY_ZONE;
    if (!d || !d->window || !d->window->raw_window || !d->window->root)
        return false;
    int mid = -1;
    for (auto m : actual_monitors) {
        const int id = *datum<int>(m, "cid");
        if (hypriso->monitor_name(id) == d->creation_settings.monitor_name) {
            mid = id;
            break;
        }
    }
    if (mid == -1)
        return false;
    const Bounds mb = bounds_monitor(mid);
    const float dpi = std::max(0.01f, d->window->raw_window->dpi);
    const double w = d->window->root->real_bounds.w / dpi;
    const double h = d->window->root->real_bounds.h / dpi;
    switch (d->creation_settings.alignment) {
        case 1: out = Bounds(mb.x, mb.y, mb.w, h); break;
        case 2: out = Bounds(mb.x + mb.w - w, mb.y, w, mb.h); break;
        case 4: out = Bounds(mb.x, mb.y, w, mb.h); break;
        default: out = Bounds(mb.x, mb.y + mb.h - h, mb.w, h); break;
    }
    return true;
}

bool dock::contains_point(float x, float y) {
    TRACY_ZONE;
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        Bounds dock_box;
        if (dock_global_bounds(d, dock_box) && bounds_contains(dock_box, x, y))
            return true;
    }
    return false;
}

static void restore_or_remove_drag_preview(Container *icons, Container *preview, bool &changed, int *last_index = nullptr) {
    TRACY_ZONE;
    auto it = std::find(icons->children.begin(), icons->children.end(), preview);
    if (it == icons->children.end())
        return;
    const int cur_idx = static_cast<int>(it - icons->children.begin());
    if (last_index && *last_index == -1)
        *last_index = cur_idx;
    auto *pin = static_cast<Pin *>(preview->user_data);
    if (pin->drag_preview_existing) {
        const int orig = pin->drag_preview_original_index;
        pin->is_drag_preview = false;
        pin->drag_preview_existing = false;
        pin->drag_preview_original_index = -1;
        preview->z_index = 0;
        icons->children.erase(it);
        const int target = orig >= 0 ? std::clamp(orig, 0, static_cast<int>(icons->children.size())) : cur_idx;
        icons->children.insert(icons->children.begin() + target, preview);
        pin->init_repo_vel = 4500;
    } else {
        icons->children.erase(it);
        delete preview;
    }
    for (auto *ch : icons->children)
        static_cast<Pin *>(ch->user_data)->wants_reposition_animation = true;
    changed = true;
}

void dock::set_desktop_drag_preview(float x, float y, const std::string &icon_name, const std::string &stacking_rule, const std::string &command) {
    TRACY_ZONE;
    bool changed = false;
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        auto icons = container_by_name("icons", d->window->root);
        if (!icons)
            continue;
        Bounds dock_box;
        const bool on_this_dock = dock_global_bounds(d, dock_box) && bounds_contains(dock_box, x, y);

        Container *existing_match = nullptr;
        int existing_match_index = -1;
        Container *existing_preview = nullptr;
        for (int i = 0; i < static_cast<int>(icons->children.size()); ++i) {
            auto *p = icons->children[i];
            auto *pin = static_cast<Pin *>(p->user_data);
            if (!pin)
                continue;
            if (pin->is_drag_preview) {
                existing_preview = p;
                continue;
            }
            if (!stacking_rule.empty() && pin->stacking_rule == stacking_rule && !existing_match) {
                existing_match = p;
                existing_match_index = i;
            }
        }

        if (!on_this_dock) {
            if (existing_preview)
                restore_or_remove_drag_preview(icons, existing_preview, changed);
            continue;
        }

        const float dpi = std::max(0.01f, d->window->raw_window->dpi);
        const double local_x = (x - dock_box.x) * dpi;

        if (existing_preview) {
            auto *pin = static_cast<Pin *>(existing_preview->user_data);
            if (!pin->drag_preview_existing &&
                (pin->icon != icon_name || pin->stacking_rule != stacking_rule || pin->command != command)) {
                pin->icon = icon_name;
                pin->stacking_rule = stacking_rule;
                pin->command = command;
                pin->scale_change = true;
                changed = true;
            }
            if (std::abs(pin->drag_preview_x - local_x) > 0.5) {
                pin->drag_preview_x = local_x;
                changed = true;
            }
            continue;
        }

        if (existing_match) {
            auto *pin = static_cast<Pin *>(existing_match->user_data);
            pin->is_drag_preview = true;
            pin->drag_preview_existing = true;
            pin->drag_preview_original_index = existing_match_index;
            pin->drag_preview_x = local_x;
            existing_match->z_index = 1;
            changed = true;
            continue;
        }

        create_pinned_icon(icons, stacking_rule, command, icon_name);
        if (!icons->children.empty()) {
            auto *created = icons->children.back();
            auto *pin = static_cast<Pin *>(created->user_data);
            pin->is_drag_preview = true;
            pin->drag_preview_existing = false;
            pin->drag_preview_original_index = -1;
            pin->pinned = true;
            pin->drag_preview_x = local_x;
            created->z_index = 1;
        }
        changed = true;
    }
    if (changed)
        dock::redraw();
}

int dock::clear_desktop_drag_preview() {
    TRACY_ZONE;
    bool changed = false;
    int last_index = -1;
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        auto icons = container_by_name("icons", d->window->root);
        if (!icons)
            continue;
        std::vector<Container *> previews;
        for (auto *p : icons->children) {
            auto *pin = static_cast<Pin *>(p->user_data);
            if (pin && pin->is_drag_preview)
                previews.push_back(p);
        }
        for (auto *p : previews)
            restore_or_remove_drag_preview(icons, p, changed, &last_index);
    }
    if (changed)
        dock::redraw();
    return last_index;
}

bool dock::commit_desktop_drag_preview(const std::string &stacking_rule, const std::string &icon_name, const std::string &command) {
    TRACY_ZONE;
    if (stacking_rule.empty())
        return false;
    int promoted_index = -1;
    bool saved = false;
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        auto icons = container_by_name("icons", d->window->root);
        if (!icons)
            continue;
        for (int i = 0; i < static_cast<int>(icons->children.size()); ++i) {
            auto *p = icons->children[i];
            auto *pin = static_cast<Pin *>(p->user_data);
            if (pin && pin->is_drag_preview) {
                const bool was_existing = pin->drag_preview_existing;
                pin->is_drag_preview = false;
                pin->drag_preview_existing = false;
                pin->drag_preview_original_index = -1;
                pin->pinned = true;
                if (!was_existing) {
                    pin->stacking_rule = stacking_rule;
                    pin->icon = icon_name;
                    pin->command = command;
                } else {
                    if (pin->command.empty())
                        pin->command = command;
                    if (pin->icon.empty()) {
                        pin->icon = icon_name;
                        pin->scale_change = true;
                    }
                }
                pin->creation_time = 0;
                p->z_index = 0;
                pin->wants_reposition_animation = true;
                pin->init_repo_vel = 4500;
                promoted_index = i;
                if (!saved) {
                    write_saved_pins_to_file(icons);
                    saved = true;
                }
                break;
            }
        }
    }
    if (promoted_index >= 0) {
        // Mirror onto any other docks that didn't hold the drag preview.
        for (auto d : active_docks()) {
            std::lock_guard<std::mutex> lock(d->app->mutex);
            auto icons = container_by_name("icons", d->window->root);
            if (!icons)
                continue;
            Container *existing = nullptr;
            for (auto *p : icons->children) {
                auto *pin = static_cast<Pin *>(p->user_data);
                if (pin && pin->stacking_rule == stacking_rule) {
                    existing = p;
                    break;
                }
            }
            if (existing) {
                auto it = std::find(icons->children.begin(), icons->children.end(), existing);
                if (it != icons->children.end() && static_cast<int>(it - icons->children.begin()) != promoted_index) {
                    icons->children.erase(it);
                    int target = std::clamp(promoted_index, 0, static_cast<int>(icons->children.size()));
                    icons->children.insert(icons->children.begin() + target, existing);
                    for (auto *ch : icons->children)
                        static_cast<Pin *>(ch->user_data)->wants_reposition_animation = true;
                }
            } else {
                create_pinned_icon(icons, stacking_rule, command, icon_name);
                if (!icons->children.empty()) {
                    auto *created = icons->children.back();
                    icons->children.pop_back();
                    int target = std::clamp(promoted_index, 0, static_cast<int>(icons->children.size()));
                    icons->children.insert(icons->children.begin() + target, created);
                }
            }
        }
        dock::redraw();
        return true;
    }
    return false;
}

bool dock::try_get_date_menu_cards(const std::string &monitor_name, std::vector<Bounds> &out) {
    TRACY_ZONE;
    out.clear();
    for (auto d : active_docks()) {
        if (d->creation_settings.monitor_name != monitor_name)
            continue;
        // The compositor must not wait for the dock's rendering thread.
        std::unique_lock<std::mutex> lock(d->app->mutex, std::try_to_lock);
        if (!lock.owns_lock())
            return false;
        if (!d->date_menu || !d->date_menu->root || !d->date_menu->raw_window)
            return true;
        const float dpi = d->date_menu->raw_window->dpi > 0.0f ? d->date_menu->raw_window->dpi : 1.0f;
        for (auto *ch : d->date_menu->root->children) {
            if (!ch || !ch->exists || ch->real_bounds.w <= 0 || ch->real_bounds.h <= 0)
                continue;
            Bounds b = ch->real_bounds;
            b.scale(1.0 / dpi);
            out.push_back(b);
        }
        return true;
    }
    return true;
}

std::map<int, Bounds> dock::try_get_locations(const std::string &name) {
    TRACY_ZONE;
    std::map<int, Bounds> locations;
    for (auto d : active_docks()) {
        if (d->creation_settings.monitor_name != name)
            continue;
        // The compositor must not wait for the dock's rendering thread.
        std::unique_lock<std::mutex> lock(d->app->mutex, std::try_to_lock);
        if (!lock.owns_lock())
            continue;
        if (auto icons = container_by_name("icons", d->window->root)) {
            for (auto p : icons->children) {
                const auto pin = (Pin *) p->user_data;
                auto bounds = p->real_bounds;
                bounds.scale(1.0f / d->window->raw_window->dpi);
                for (const auto &window : pin->windows)
                    locations.emplace(window.cid, bounds);
            }
        }
    }
    return locations;
}

Bounds dock::get_location(std::string name, int cid) {
    TRACY_ZONE;
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        if (d->creation_settings.monitor_name == name) {
            if (auto icons = container_by_name("icons", d->window->root)) {
                for (auto p : icons->children) {
                    auto pin = (Pin*)p->user_data;
                    for (auto w : pin->windows) {
                        if (w.cid == cid) {
                            Bounds b = p->real_bounds;
                            b.scale(1.0f / d->window->raw_window->dpi);
                            return b;
                        }
                    }
                }
            }
        }
    }

    return {0, 0, 100, 100};
}

void run_on_every_dock(std::function<void(Dock *)> func) {
    for (auto d : active_docks())
        windowing::run_on_app(d->app, [d, func]() { func(d); });
}

void total_update() {
    TRACY_ZONE;
    main_thread([]() {
        if (finished) return;
        auto clients = snapshot_audio_clients();
        for (auto client : clients) {
            if (client.is_master_volume()) {
                volume_level = std::round(client.get_volume() * 100);
                is_master_muted = client.is_muted();
            }
        }
        for (auto d : active_docks()) {
            std::lock_guard<std::mutex> lock(d->app->mutex);

            if (d->volume) {
                if (auto volume_root = container_by_name("volume_root", d->volume->root)) {
                    auto scroll = (ScrollContainer *) volume_root;
                    fill_volume_root(clients, scroll->content);
                    windowing::redraw(d->volume->raw_window);
                }
            }

            windowing::redraw(d->window->raw_window);
        }
    });
}

void dock::change_in_audio() {
    total_update();
}

void dock::change_in_battery() {
    TRACY_ZONE;
    main_thread([]() {
        if (finished) return;
        for (auto d : active_docks()) {
            std::lock_guard<std::mutex> lock(d->app->mutex);
            if (auto br = container_by_name("brightness", d->window->root))
                br->exists = brightness_supported(d->creation_settings.monitor_name);
            windowing::redraw(d->window->raw_window);
            if (d->battery)
                windowing::redraw(d->battery->raw_window);
        }
    });
}

static long slept_creation_time;

void dock::throb_slept_button() {
    slept_creation_time = get_current_time_in_ms();
    dock::redraw();
}

void dock::create_slept_button() {
    TRACY_ZONE;
    if (slept_windows.empty())
        return;
    // look for c 'icons' and insert after
    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        auto root = d->window->root;
        auto sleep_button = simple_dock_item(root, []() {
            return "\uF738";
        });
        sleep_button->when_paint = [](Container *root, Container *c) {
            auto dock = (Dock *) root->user_data;
            auto mylar = dock->window;
            auto cr = mylar->raw_window->drawing_context;
            paint_button_bg(root, c);

            auto current = get_current_time_in_ms();
            float delta = ((float)(current - slept_creation_time));
            static float throb_time = 700.0f;
            if (delta < throb_time) {
                windowing::redraw(mylar->raw_window);

                set_rect(cr, c->real_bounds);
                set_argb(cr, {.15, .52, .9, 0.7f * pull(throb, delta / throb_time)});
                cr->fill();
            }

            auto ico_bounds = draw_text(cr, c, "\uF738", 12 * mylar->raw_window->dpi, false, icon_font);
            draw_text(cr,
                c->real_bounds.x + 10, c->real_bounds.y + c->real_bounds.h * .5 - ico_bounds.h * .5,
                "\uF738", 12 * mylar->raw_window->dpi, true, icon_font);
        };
        sleep_button->name = "sleep_button";
        sleep_button->when_clicked = [d](Container *root, Container *c) {
            main_thread([]() {
                dock::remove_slept_button();
            });
        };
        for (int i = root->children.size() - 1; i >= 0; i--)
            if (root->children[i]->name == "sleep_button") {
                root->children.erase(root->children.begin() + i);
                break;
            }
        for (int i = 0; i < (int) root->children.size(); i++)
            if (root->children[i]->name == "icons") {
                root->children.insert(root->children.begin() + i + 1, sleep_button);
                break;
            }
    }
}

void actual_remove_slept_button(Dock *d) {
    TRACY_ZONE;
   windowing::timer(d->app, 10, [](void *data) {
        auto d = (Dock *) data;
        std::lock_guard<std::mutex> lock(d->app->mutex);
        auto root = d->window->root;
        for (int i = root->children.size() - 1; i >= 0; i--) {
            auto c = root->children[i];
            if (c->name == "sleep_button") {
                delete c;
                root->children.erase(root->children.begin() + i);
                break;
            }
        }
    }, d);
}

static void send_signal(pid_t pid, int signal) {
    if (kill(pid, signal) == 0) {
        //std::cout << "Signal " << signal << " sent to process " << pid << std::endl;
    }
}

void dock::remove_slept_button() {
    TRACY_ZONE;
    auto waking = slept_windows;
    slept_windows.clear();

    std::vector<int> to_raise;
    for (int cid : get_window_stacking_order()) {
        for (const auto &zed : waking) {
            if (zed.cid == cid) {
                to_raise.push_back(cid);
                break;
            }
        }
    }

    for (auto zed : waking) {
        send_signal(zed.pid, SIGCONT);
        dock::add_window(zed.cid);
        hypriso->set_hidden(zed.cid, false, false);
        if (zed.is_fullscreen) {
            hypriso->set_fullscreen(zed.cid, zed.is_fullscreen);
        } else if (zed.is_fake_fullscreen) {
            hypriso->fake_fullscreen(zed.cid, zed.is_fake_fullscreen);
        }
    }

    int focus_cid = -1;
    for (int cid : to_raise) {
        if (hypriso->is_window_workspace_visible(cid))
            focus_cid = cid;
    }
    for (int cid : to_raise) {
        hypriso->bring_to_front(cid, cid == focus_cid);
    }

    for (auto d : active_docks()) {
        std::lock_guard<std::mutex> lock(d->app->mutex);
        actual_remove_slept_button(d);
    }
}

void dock::open_projection() {
    TRACY_ZONE;
    auto monitor_id = hypriso->monitor_from_cursor();
    auto monitor_name = hypriso->monitor_name(monitor_id);
    for (auto d : active_docks()) {
        if (d->creation_settings.monitor_name != monitor_name)
            continue;
        windowing::run_on_app(d->app, [d] {
            std::lock_guard lock(d->app->mutex);
            auto mylar = d->window;
            if (auto open = mylar->popup_window) {
                windowing::close_window(open->raw_window);
                mylar->popup_window = nullptr;
                if (open == d->extra)
                    return;
                windowing::timer(d->app, 40, [d](void *) {
                    std::lock_guard lock(d->app->mutex);
                    if (!finished && !d->window->popup_window)
                        open_extra_popup(d, "project", true);
                }, nullptr);
                return;
            }
            open_extra_popup(d, "project", true);
        });
        return;
    }
}

void dock::open_applications() {
    TRACY_ZONE;
    auto monitor_id = hypriso->monitor_from_cursor();
    auto monitor_name = hypriso->monitor_name(monitor_id);
    for (auto d : active_docks()) {
        if (d->creation_settings.monitor_name != monitor_name)
            continue;
        windowing::run_on_app(d->app, [d] {
            std::lock_guard lock(d->app->mutex);
            if (d->applications && windowing::close_window(d->applications->raw_window))
                return;
            if (auto s = container_by_name("super", d->window->root))
                if (s->when_clicked)
                    s->when_clicked(d->window->root, s);
        });
        return;
    }
}

void dock::show_notification(const NotificationInfo &ni) {
    TRACY_ZONE;
    save_notification(ni);
    main_thread([ni]() {
        if (finished)
            return;
        for (auto d : active_docks()) {
            if (!d || d->closing)
                continue;
            windowing::run_on_app(d->app, [d]() {
                refresh_date_notifications_panel(d);
            });
        }
        std::string monitor_name = hypriso->monitor_name(hypriso->monitor_from_cursor());
        auto snapshot = active_docks();
        Dock *target = nullptr;
        for (auto d : snapshot) {
            if (!d || d->closing)
                continue;
            if (!target)
                target = d;
            if (d->creation_settings.monitor_name == monitor_name) {
                target = d;
                break;
            }
        }
        if (!target) {
            std::lock_guard<std::mutex> qlock(pending_notifications_mutex);
            if (pending_notifications.size() < 16)
                pending_notifications.push_back(ni);
            return;
        }
        windowing::run_on_app(target->app, [target, ni]() {
            show_notification_on_dock(target, ni);
        });
    });
}

void dock::close_notification(uint32_t id) {
    TRACY_ZONE;
    if (id == 0)
        return;
    main_thread([id]() {
        if (finished)
            return;
        for (auto d : active_docks()) {
            if (!d || d->closing)
                continue;
            windowing::run_on_app(d->app, [d, id]() {
                close_notification_on_dock(d, id, true);
            });
        }
    });
}
