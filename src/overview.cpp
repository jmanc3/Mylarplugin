#include "overview.h"
#include "tracy_helper.h"
#include "container.h"
#include "dock/dock.h"
#include "drag.h"
#include "drag_workspace_switcher.h"
#include "first.h"
#include "heart.h"
#include "thumbnail_capture.h"
#include "hypriso.h"
#include "layout_thumbnails.h"
#include "titlebar.h"
#include "desktop_gesture.h"
#include "desktop_icons.h"
#include "screenshot.h"
#include "show_desktop.h"
#include "snap_assist.h"
#include "spring.h"

#include <linux/input-event-codes.h>
#include <map>
#include <memory>
#include <set>
#include <utility>

bool running = false;
float openess = 0.0f;
float overview_open_time_ms = 402.5f;
static constexpr double overview_close_response = 0.23;
static constexpr double overview_gesture_open_response = 0.31;
static constexpr double overview_gesture_close_response = 0.25;
static bool initialized = false;
static unsigned int lifecycle = 0;
static unsigned int animation_generation = 0;
static bool animating = false;
static float animation_target = 0.0f;
static float grid_openess = 0.0f;
static unsigned int grid_animation_generation = 0;
static bool grid_animating = false;
static float grid_animation_target = 0.0f;
static bool vertical_gesture_active = false;
static bool last_scene_moving = false;

struct OverviewSpringAnim {
    bool active = false;
    std::chrono::steady_clock::time_point start;
    float from = 0.0f;
    float from_grid = 0.0f;
    float from_origin_weight = 1.0f;
    float target = 0.0f;
    float velocity = 0.0f;
    SpringParams params = {overview_gesture_open_response, 1.0};
    bool gesture_release = false;
};
static OverviewSpringAnim openess_anim;
static OverviewSpringAnim grid_anim;
static int overview_monitor = -1;
static bool painting_workspace_snapshot = false;
static int snapshot_workspace = -1;
static constexpr int teaser_workspace = -1;
static constexpr double thumbnail_fade_ms = 200.0;
static constexpr double card_fade_ms = 220.0;
static constexpr double departure_ms = 300.0;
static constexpr long hover_zoom_delay_ms = 500;
static constexpr long hover_warm_ms = 250;
static constexpr SpringParams hover_zoom_spring = {0.28, 0.92};
// Timers use whole milliseconds: 42ms ~= 24 FPS for focused/below/hovered windows.
static constexpr long fast_capture_ms = 20;
static constexpr long wallpaper_capture_ms = 1000;
static constexpr long max_wallpaper_capture_ms = 4000;
static constexpr long idle_scene_update_ms = 50;
static constexpr long preload_interval_ms = 750;
static constexpr long preload_refresh_ms = 2000;
static constexpr double damage_pad_px = 4.0;
static bool preloader_started = false;
static std::map<int, long> preloaded_captures;
static std::set<int> dirty_wallpapers;
static std::map<int, long> wallpaper_fade_until;
static std::set<int> wallpaper_fade_active;
static size_t preload_cursor = 0;

// All geometry below is in global logical coordinates. Only painting converts
// to monitor-local pixels; hit testing and dragging use the same logical bounds.
struct OverviewSpring {
    double value = 0;
    double target = 0;
    double velocity = 0;

    void reset(double v) {
        value = target = v;
        velocity = 0;
    }

    bool advance(double dt, SpringParams params = {.38, .82}) {
    TRACY_ZONE;
        if (value == target && velocity == 0)
            return false;
        auto next = springEvaluate(dt, value, target, velocity, params);
        value = next.value;
        velocity = next.velocity;
        if (std::abs(value - target) < .0001 && std::abs(velocity) < .001) {
            reset(target);
            return false;
        }
        return true;
    }
};

struct OverviewBoundsSpring {
    OverviewSpring x, y, w, h;

    Bounds bounds() const { return {x.value, y.value, w.value, h.value}; }
    void reset(const Bounds &b) {
        x.reset(b.x); y.reset(b.y); w.reset(b.w); h.reset(b.h);
    }
    void retarget(const Bounds &b) {
        x.target = b.x; y.target = b.y; w.target = b.w; h.target = b.h;
    }
    bool advance(double dt) {
    TRACY_ZONE;
        bool moving = x.advance(dt);
        moving = y.advance(dt) || moving;
        moving = w.advance(dt) || moving;
        return h.advance(dt) || moving;
    }
};

struct OverviewThumbnail {
    Bounds natural;
    OverviewBoundsSpring slot;
    OverviewBoundsSpring peek_left_slot;
    OverviewBoundsSpring peek_right_slot;
    OverviewSpring drag_x, drag_y;
    OverviewSpring hover_zoom;
    bool placed = false;
    long fade_start = 0;
    float opacity = 1.0f;
    unsigned long long elevated_order = 0;
    unsigned long long hover_elevated_order = 0;
    Bounds last_drawn;
    bool has_last_drawn = false;
    float last_opacity = -1.0f;
    unsigned long long last_elevated_order = 0;
    unsigned long long last_hover_elevated_order = 0;
};

struct OverviewWorkspace {
    std::map<int, OverviewThumbnail> thumbnails;
    std::vector<int> stacking;
    OverviewSpring position;
    OverviewBoundsSpring grid_slot;
    OverviewSpring card_drag_x, card_drag_y;
    bool card_elevated = false;
    long fade_start = 0;
    float card_opacity = 1.0f;
    bool fading_out = false;
    bool grid_placed = false;
    Bounds area;
    std::string layout_type;
    bool initialized = false;
    bool retiring = false;
};

// A thumbnail whose window was put to sleep while overview was open. It flies
// from where it was last drawn into the dock's sleep button and fades out.
struct OverviewDeparture {
    int cid;
    Bounds from;
    long start;
    Bounds last_drawn;
    bool has_last_drawn = false;
};

struct WindowOption {
    int cid;
    int workspace;
    Bounds b;
};

struct WorkspaceOption {
    int workspace;
    Bounds b;
};

struct GridButtonOption {
    int workspace;
    int delta;
    Bounds b;
};

struct OverviewMonitor {
    std::map<int, OverviewWorkspace> workspaces;
    std::vector<int> order;
    std::vector<WindowOption> window_options;
    std::vector<WorkspaceOption> workspace_options;
    std::vector<GridButtonOption> grid_button_options;
    std::vector<OverviewDeparture> departures;
    std::map<int, Bounds> last_workspace_cards;
    bool needs_full_damage = true;
    int active = -1;
    int pending_workspace = 0;
    int dragged = -1;
    int dragged_workspace = -1;
    double drag_start_x = 0;
    double drag_start_y = 0;
    int dragged_card = -1;
    bool card_swap_pending = false;
    double card_drag_start_x = 0;
    double card_drag_start_y = 0;
    bool workspace_gesture = false;
    double workspace_gesture_velocity = 0;
    long workspace_gesture_update = 0;
    int hover_candidate_cid = -1;
    int hover_candidate_workspace = -1;
    long hover_candidate_since = 0;
    int hover_zoomed_cid = -1;
    int hover_zoomed_workspace = -1;
    unsigned int hover_timer_generation = 0;
};

struct OverviewScene {
    std::map<int, OverviewMonitor> monitors;
    std::map<int, Bounds> desktop_origins;
    std::map<std::tuple<std::string, std::string, int>, TextureInfo> workspace_labels;
    float desktop_origin_weight = 1.0f;
    bool taking_desktop = false;
    thumbnail_capture::History captures;
    std::map<int, long> wallpaper_captures;
    std::chrono::steady_clock::time_point last_update{};
    bool has_last_update = false;
    unsigned long long drag_order = 0;
    unsigned long long hover_order = 0;
    long hover_warm_until = 0;
    float last_openess = -1.0f;
    float last_grid_openess = -1.0f;
    float last_desktop_origin_weight = -1.0f;

    ~OverviewScene() {
    TRACY_ZONE;
        for (auto &[key, tex] : workspace_labels) {
            if (tex.id != -1)
                free_text_texture(tex.id);
        }
    }
};

static std::unique_ptr<OverviewScene> scene;

static bool same_bounds(const Bounds &a, const Bounds &b) {
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

static bool approx_same_bounds(const Bounds &a, const Bounds &b, double eps = 0.25) {
    return std::abs(a.x - b.x) <= eps && std::abs(a.y - b.y) <= eps &&
           std::abs(a.w - b.w) <= eps && std::abs(a.h - b.h) <= eps;
}

static void damage_logical_box(const Bounds &b, double pad = damage_pad_px) {
    TRACY_ZONE;
    if (b.w <= 0 || b.h <= 0)
        return;
    Bounds expanded = b;
    expanded.grow(pad);
    hypriso->damage_box(expanded);
}

static void damage_monitor_entire(int monitor_id) {
    hypriso->damage_entire(monitor_id);
}

static void damage_all_monitors() {
    for (auto m : actual_monitors)
        hypriso->damage_entire(*datum<int>(m, "cid"));
}

static double max_monitor_render_ms() {
    TRACY_ZONE;
    double worst = 0.0;
    for (auto m : actual_monitors)
        worst = std::max(worst, hypriso->last_render_ms(*datum<int>(m, "cid")));
    return worst;
}

static double min_monitor_frame_budget_ms() {
    TRACY_ZONE;
    double best_fps = 60.0;
    for (auto m : actual_monitors) {
        const double fps = hypriso->fps(*datum<int>(m, "cid"));
        if (fps > 0.0)
            best_fps = std::max(best_fps, fps);
    }
    return 1000.0 / best_fps;
}

static double smoothstep(double t) {
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

static Bounds map_rect(const Bounds &r, const Bounds &from, const Bounds &to) {
    TRACY_ZONE;
    const double sx = to.w / std::max(1.0, from.w);
    const double sy = to.h / std::max(1.0, from.h);
    return {
        to.x + (r.x - from.x) * sx,
        to.y + (r.y - from.y) * sy,
        r.w * sx,
        r.h * sy,
    };
}

static Bounds workspace_card_bounds(const Bounds &mb, double position, float progress, double pitch) {
    TRACY_ZONE;
    auto wallpaper = mb;
    wallpaper.scale_from_center(1.0 - .2 * progress);
    wallpaper.x += position * pitch;
    return wallpaper;
}

static Bounds effective_workspace_card_bounds(const Bounds &mb, const OverviewWorkspace &workspace,
                                              float progress, float grid_progress, double pitch, bool snapshot = false) {
    TRACY_ZONE;
    const auto strip_card = workspace_card_bounds(mb, snapshot ? 0.0 : workspace.position.value, progress, pitch);
    if (snapshot || grid_progress <= 0.0f || !workspace.grid_placed)
        return strip_card;
    auto card = lerp(strip_card, workspace.grid_slot.bounds(), grid_progress);
    card.x += workspace.card_drag_x.value * grid_progress;
    card.y += workspace.card_drag_y.value * grid_progress;
    return card;
}

static Bounds compute_thumbnail_bounds(int monitor_id, const Bounds &mb, const OverviewWorkspace &workspace,
                                       const OverviewThumbnail &thumbnail, float progress, float grid_progress,
                                       double pitch, bool snapshot, float &alpha_out, int cid,
                                       bool apply_transform = true) {
    TRACY_ZONE;
    auto natural = thumbnail.natural;
    if (!snapshot && progress < 1.0f)
        natural = hypriso->deco_thumbnail_desktop_bounds(cid, natural);
    const auto origin = scene->desktop_origins.find(cid);
    if (origin != scene->desktop_origins.end()) {
        natural = lerp(natural, origin->second, scene->desktop_origin_weight);
    } else if (hypriso->is_hidden(cid)) {
        auto dock_bounds = dock::get_location(hypriso->monitor_name(monitor_id), cid);
        dock_bounds.y += mb.h;
        natural = lerp(dock_bounds, natural, progress);
    }
    const double translation = snapshot ? 0.0 : workspace.position.value * pitch;
    const double peek_weight = snapshot ? 0.0 : smoothstep(std::abs(workspace.position.value)) * (1.0 - grid_progress);
    const auto base_slot = snapshot
        ? Bounds(thumbnail.slot.x.target, thumbnail.slot.y.target, thumbnail.slot.w.target, thumbnail.slot.h.target)
        : thumbnail.slot.bounds();
    const auto peek_slot = workspace.position.value >= 0.0
        ? thumbnail.peek_right_slot.bounds()
        : thumbnail.peek_left_slot.bounds();
    const auto overview_slot = peek_weight > 0.0 ? lerp(base_slot, peek_slot, peek_weight) : base_slot;

    Bounds b;
    if (!snapshot && grid_progress > 0.0f && workspace.grid_placed) {
        auto base_card = mb;
        base_card.scale_from_center(0.8);
        const auto card = effective_workspace_card_bounds(mb, workspace, progress, grid_progress, pitch, false);
        const auto mapped = map_rect(overview_slot, base_card, card);
        if (progress < 1.0f) {
            auto nat_shifted = natural;
            nat_shifted.x += translation;
            b = lerp(nat_shifted, mapped, progress);
        } else {
            b = mapped;
        }
    } else {
        b = snapshot ? overview_slot : lerp(natural, overview_slot, progress);
        b.x += translation;
    }
    b.x += snapshot ? 0 : thumbnail.drag_x.value;
    b.y += snapshot ? 0 : thumbnail.drag_y.value;
    alpha_out = snapshot ? 1.0f : thumbnail.opacity;
    if (!snapshot && apply_transform)
        drag_workspace_switcher::transform_thumbnail(cid, b, alpha_out);
    return b;
}

static Bounds compute_hover_zoom_target(const Bounds &mb, const Bounds &base_b, const OverviewThumbnail &thumbnail) {
    TRACY_ZONE;
    const double max_w = mb.w * 0.80;
    const double max_h = mb.h * 0.80;
    const double aspect = base_b.w / std::max(1.0, base_b.h);
    double target_w = max_w;
    double target_h = target_w / aspect;
    if (target_h > max_h) {
        target_h = max_h;
        target_w = target_h * aspect;
    }
    const double nat_cap_w = std::max(base_b.w * 1.25, thumbnail.natural.w * 1.15);
    if (target_w > nat_cap_w) {
        target_w = nat_cap_w;
        target_h = target_w / aspect;
    }
    if (target_w < base_b.w) {
        target_w = base_b.w;
        target_h = base_b.h;
    }
    return {
        mb.x + (mb.w - target_w) * 0.5,
        mb.y + (mb.h - target_h) * 0.5,
        target_w,
        target_h,
    };
}

static Bounds apply_hover_zoom_bounds(const Bounds &mb, const Bounds &base_b, const OverviewThumbnail &thumbnail) {
    const double t = thumbnail.hover_zoom.value;
    if (std::abs(t) <= 0.0001)
        return base_b;
    const auto target = compute_hover_zoom_target(mb, base_b, thumbnail);
    return lerp(base_b, target, static_cast<float>(t));
}

// Applies hover zoom while the overview is partially open. The zoom is measured
// against the fully open bounds and faded in with progress, so closing from a
// zoomed thumbnail travels straight to the window instead of first collapsing
// toward the smaller overview slot.
static Bounds apply_hover_zoom_bounds(int monitor_id, const Bounds &mb, const OverviewWorkspace &workspace,
                                      const OverviewThumbnail &thumbnail, const Bounds &base_b, float progress,
                                      float grid_progress, int cid) {
    if (std::abs(thumbnail.hover_zoom.value) <= 0.0001)
        return base_b;
    if (progress >= 1.0f)
        return apply_hover_zoom_bounds(mb, base_b, thumbnail);
    float alpha = 1.0f;
    const double open_pitch = mb.w * (1.0 - .16);
    const auto open_b = compute_thumbnail_bounds(monitor_id, mb, workspace, thumbnail, 1.0f, grid_progress,
                                                 open_pitch, false, alpha, cid, false);
    const auto zoomed = apply_hover_zoom_bounds(mb, open_b, thumbnail);
    const double p = std::clamp(progress, 0.0f, 1.0f);
    return {
        base_b.x + (zoomed.x - open_b.x) * p,
        base_b.y + (zoomed.y - open_b.y) * p,
        base_b.w + (zoomed.w - open_b.w) * p,
        base_b.h + (zoomed.h - open_b.h) * p,
    };
}

static bool pointer_over_workspace_switcher(double x, double y) {
    for (auto c : actual_root->children) {
        if (c->custom_type != (int) TYPE::WORKSPACE_SWITCHER || !c->exists)
            continue;
        if (bounds_contains(c->real_bounds, x, y))
            return true;
        for (auto ch : c->children) {
            if (ch->handles_pierced ? ch->handles_pierced(ch, x, y) : bounds_contains(ch->real_bounds, x, y))
                return true;
        }
    }
    return false;
}

static bool clear_monitor_hover(OverviewMonitor &monitor, bool reset_warm = true) {
    monitor.hover_candidate_cid = -1;
    monitor.hover_candidate_workspace = -1;
    monitor.hover_candidate_since = 0;
    monitor.hover_zoomed_cid = -1;
    monitor.hover_zoomed_workspace = -1;
    monitor.hover_timer_generation++;
    if (reset_warm && scene)
        scene->hover_warm_until = 0;
    bool changed = false;
    for (auto &[wid, workspace] : monitor.workspaces) {
        for (auto &[cid, thumbnail] : workspace.thumbnails) {
            if (thumbnail.hover_zoom.target != 0.0) {
                thumbnail.hover_zoom.target = 0.0;
                changed = true;
                if (thumbnail.has_last_drawn)
                    damage_logical_box(thumbnail.last_drawn);
            }
        }
    }
    return changed;
}

static bool update_hover_state(int mid, OverviewMonitor &monitor, long now);

static void wake_hover_animation(int mid) {
    if (!scene)
        return;
    if (!last_scene_moving && !animating && !grid_animating) {
        scene->last_update = std::chrono::steady_clock::now();
        scene->has_last_update = true;
    }
    last_scene_moving = true;
    request_refresh();
}

static bool update_hover_state(int mid, OverviewMonitor &monitor, long now) {
    TRACY_ZONE;
    if (!scene)
        return false;
    const bool was_zoomed = monitor.hover_zoomed_cid != -1;
    const bool globally_blocked = !running || !initialized || overview::is_closing() ||
        animating || grid_animating || vertical_gesture_active || openess < 0.99f ||
        monitor.dragged != -1 || monitor.dragged_card != -1 || monitor.workspace_gesture;
    if (globally_blocked)
        return clear_monitor_hover(monitor, true);

    const double mx = actual_root->mouse_current_x;
    const double my = actual_root->mouse_current_y;
    int hovered_cid = -1;
    int hovered_wid = -1;
    const bool on_this_monitor = hypriso->monitor_from_cursor() == mid;
    bool blocked_by_ui = !on_this_monitor || pointer_over_workspace_switcher(mx, my);
    if (!blocked_by_ui) {
        for (const auto &btn : monitor.grid_button_options) {
            if (bounds_contains(btn.b, mx, my)) {
                blocked_by_ui = true;
                break;
            }
        }
    }
    if (!blocked_by_ui) {
        const bool in_grid = grid_openess > 0.5f;
        for (auto it = monitor.window_options.rbegin(); it != monitor.window_options.rend(); ++it) {
            if (!in_grid && it->workspace != monitor.active)
                continue;
            if (bounds_contains(it->b, mx, my)) {
                auto ws_it = monitor.workspaces.find(it->workspace);
                if (ws_it != monitor.workspaces.end() && ws_it->second.thumbnails.contains(it->cid)) {
                    hovered_cid = it->cid;
                    hovered_wid = it->workspace;
                }
                break;
            }
        }
    }

    if (hovered_cid == -1) {
        if (was_zoomed)
            scene->hover_warm_until = now + hover_warm_ms;
        monitor.hover_candidate_cid = -1;
        monitor.hover_candidate_workspace = -1;
        monitor.hover_candidate_since = 0;
        monitor.hover_zoomed_cid = -1;
        monitor.hover_zoomed_workspace = -1;
        monitor.hover_timer_generation++;
        if (scene->hover_warm_until != 0 && now >= scene->hover_warm_until)
            scene->hover_warm_until = 0;
    } else if (hovered_cid == monitor.hover_zoomed_cid && hovered_wid == monitor.hover_zoomed_workspace) {
        // Still hovering the currently zoomed thumbnail's original bounds.
    } else {
        const bool warm = was_zoomed || (scene->hover_warm_until != 0 && now < scene->hover_warm_until);
        if (warm) {
            monitor.hover_candidate_cid = hovered_cid;
            monitor.hover_candidate_workspace = hovered_wid;
            monitor.hover_candidate_since = now;
            monitor.hover_zoomed_cid = hovered_cid;
            monitor.hover_zoomed_workspace = hovered_wid;
            monitor.hover_timer_generation++;
            scene->hover_warm_until = 0;
        } else if (hovered_cid != monitor.hover_candidate_cid || hovered_wid != monitor.hover_candidate_workspace) {
            monitor.hover_candidate_cid = hovered_cid;
            monitor.hover_candidate_workspace = hovered_wid;
            monitor.hover_candidate_since = now;
            monitor.hover_zoomed_cid = -1;
            monitor.hover_zoomed_workspace = -1;
            const auto generation = lifecycle;
            const auto hover_gen = ++monitor.hover_timer_generation;
            later(hover_zoom_delay_ms + 2, [mid, generation, hover_gen](Timer *) {
                if (!running || !initialized || generation != lifecycle || !scene)
                    return;
                auto it = scene->monitors.find(mid);
                if (it == scene->monitors.end() || it->second.hover_timer_generation != hover_gen)
                    return;
                if (update_hover_state(mid, it->second, get_current_time_in_ms()))
                    wake_hover_animation(mid);
            });
        } else if (now - monitor.hover_candidate_since >= hover_zoom_delay_ms) {
            monitor.hover_zoomed_cid = hovered_cid;
            monitor.hover_zoomed_workspace = hovered_wid;
            scene->hover_warm_until = 0;
        }
    }

    bool changed = false;
    for (auto &[wid, workspace] : monitor.workspaces) {
        for (auto &[cid, thumbnail] : workspace.thumbnails) {
            const bool want = wid == monitor.hover_zoomed_workspace && cid == monitor.hover_zoomed_cid && monitor.dragged != cid;
            const double target = want ? 1.0 : 0.0;
            if (thumbnail.hover_zoom.target != target) {
                thumbnail.hover_zoom.target = target;
                if (want)
                    thumbnail.hover_elevated_order = ++scene->hover_order;
                changed = true;
                if (thumbnail.has_last_drawn)
                    damage_logical_box(thumbnail.last_drawn);
            }
        }
    }
    return changed;
}

static Bounds compute_departure_bounds(int monitor_id, const Bounds &mb, const OverviewDeparture &departure, long now, double &t_out) {
    TRACY_ZONE;
    auto target = dock::get_item_location(hypriso->monitor_name(monitor_id), "sleep_button");
    target.x += mb.x;
    target.y = mb.bottom();
    t_out = std::clamp((now - departure.start) / departure_ms, 0.0, 1.0);
    const double eased = 1.0 - (1.0 - t_out) * (1.0 - t_out) * (1.0 - t_out);
    auto end = target;
    const auto aspect = departure.from.w / std::max(1.0, departure.from.h);
    if (aspect > end.w / std::max(1.0, end.h)) {
        const auto height = end.w / aspect;
        end.y += (end.h - height) * .5;
        end.h = height;
    } else {
        const auto width = end.h * aspect;
        end.x += (end.w - width) * .5;
        end.w = width;
    }
    return lerp(departure.from, end, eased);
}

static std::vector<int> visible_workspace_order(const OverviewMonitor &monitor) {
    TRACY_ZONE;
    auto order = monitor.order;
    const auto active = std::find(order.begin(), order.end(), monitor.active);
    const auto workspace = monitor.workspaces.find(monitor.active);
    if (active != order.end() && workspace != monitor.workspaces.end() && workspace->second.thumbnails.empty()) {
        const bool has_workspace_to_right = std::any_of(active + 1, order.end(), [](int wid) {
            return wid != teaser_workspace;
        });
        if (!has_workspace_to_right)
            std::erase(order, teaser_workspace);
    }
    return order;
}

static double workspace_overscroll_limit() {
    TRACY_ZONE;
    const double progress = std::clamp(openess, 0.0f, 1.0f);
    const double card_width = 1.0 - .2 * progress;
    const double pitch = 1.0 - .16 * progress;
    // From the centered card, allow the side margin plus 30% of its width
    // to leave the monitor. All dimensions are fractions of monitor width.
    return ((1.0 - card_width) * .5 + card_width * .3) / pitch;
}

static Bounds render_bounds(Bounds b, int monitor) {
    TRACY_ZONE;
    const auto mb = bounds_monitor(monitor);
    b.x -= mb.x;
    b.y -= mb.y;
    // Snap to physical pixels like the workspace switcher. Fractional
    // destinations make GL sample between texels even at a native-size draw.
    return b.scale(scale(monitor)).round();
}

static void layout_workspace(OverviewWorkspace &workspace, const Bounds &area, const Bounds &mb) {
    TRACY_ZONE;
    // The layout engine borrows cells only for this calculation. The scene owns
    // the resulting slots and their motion for the entire overview session.
    std::vector<DemoCell> storage;
    storage.reserve(workspace.thumbnails.size());
    for (auto &[cid, thumbnail] : workspace.thumbnails) {
        const auto &b = thumbnail.natural;
        storage.emplace_back(cid, b.x - area.x, b.y - area.y, b.w, b.h);
    }
    std::vector<ExpoCell *> cells;
    for (auto &cell : storage)
        cells.push_back(&cell);
    ExpoLayout layout;
    layout.setCells(cells);
    layout.setAreaSize(std::max(1, (int) area.w), std::max(1, (int) area.h));
    if (set->overview_layout_type == "Grid")
        layout.calculateGrid();
    else
        layout.calculate();

    Bounds content;
    bool first = true;
    for (auto &cell : storage) {
        const auto r = cell.result();
        if (first) {
            content = {double(r.x), double(r.y), double(r.w), double(r.h)};
            first = false;
        } else {
            const auto right = std::max(content.right(), double(r.x + r.w));
            const auto bottom = std::max(content.bottom(), double(r.y + r.h));
            content.x = std::min(content.x, double(r.x));
            content.y = std::min(content.y, double(r.y));
            content.w = right - content.x;
            content.h = bottom - content.y;
        }
    }
    for (auto &cell : storage) {
        const auto r = cell.result();
        Bounds target(area.x + (area.w - content.w) * .5 + r.x - content.x,
                      area.y + (area.h - content.h) * .5 + r.y - content.y, r.w, r.h);
        const int cid = cell.persistentKey();
        auto &thumbnail = workspace.thumbnails.at(cid);
        if (!thumbnail.placed)
            thumbnail.slot.reset(target);
        thumbnail.slot.retarget(target);
    }

    // Place only the top two windows in stacking order in a 50/50 vertical
    // split along the visible peek edge; all other windows stay in their normal slots.
    std::vector<int> top_two;
    for (auto it = workspace.stacking.rbegin(); it != workspace.stacking.rend() && top_two.size() < 2; ++it) {
        if (workspace.thumbnails.contains(*it))
            top_two.push_back(*it);
    }

    auto base_card = mb;
    base_card.scale_from_center(0.8);
    const double h_pad = std::clamp(base_card.w * 0.015, 8.0, 18.0);
    const double v_pad = std::clamp(base_card.h * 0.03, 12.0, 24.0);
    const double gap = std::clamp(base_card.h * 0.02, 8.0, 16.0);
    const double max_w = std::max(16.0, base_card.w - 2.0 * h_pad);
    const double avail_h = std::max(16.0, base_card.h - 2.0 * v_pad);

    std::map<int, std::pair<Bounds, Bounds>> peek_targets;
    const int n_top = (int) top_two.size();
    const double slot_h = n_top > 1 ? std::max(16.0, (avail_h - gap) * 0.5) : avail_h;
    double right_peek_clear_x = base_card.x;
    double left_peek_clear_x = base_card.right();
    for (int i = 0; i < n_top; i++) {
        const int cid = top_two[i];
        const auto &nat = workspace.thumbnails.at(cid).natural;
        const double aspect = std::max(0.2, nat.w / std::max(1.0, nat.h));
        double h = slot_h;
        double w = h * aspect;
        if (w > max_w) {
            w = max_w;
            h = w / aspect;
        }
        const double half_top = base_card.y + v_pad + i * (slot_h + gap);
        const double y = half_top + (slot_h - h) * 0.5;
        const Bounds right_target(base_card.x + h_pad, y, w, h);
        const Bounds left_target(base_card.right() - h_pad - w, y, w, h);
        right_peek_clear_x = std::max(right_peek_clear_x, right_target.right() + gap);
        left_peek_clear_x = std::min(left_peek_clear_x, left_target.x - gap);
        peek_targets.emplace(cid, std::make_pair(left_target, right_target));
    }

    for (auto &[cid, thumbnail] : workspace.thumbnails) {
        Bounds left_target(thumbnail.slot.x.target, thumbnail.slot.y.target,
                           thumbnail.slot.w.target, thumbnail.slot.h.target);
        Bounds right_target = left_target;
        auto pit = peek_targets.find(cid);
        if (pit != peek_targets.end()) {
            left_target = pit->second.first;
            right_target = pit->second.second;
        } else if (n_top > 0) {
            // Keep non-top-two windows clear of the top-two peek region so they never overlap.
            if (right_target.x < right_peek_clear_x)
                right_target.x = right_peek_clear_x;
            if (left_target.right() > left_peek_clear_x)
                left_target.x = left_peek_clear_x - left_target.w;
        }
        if (!thumbnail.placed) {
            thumbnail.peek_left_slot.reset(left_target);
            thumbnail.peek_right_slot.reset(right_target);
            thumbnail.placed = true;
        }
        thumbnail.peek_left_slot.retarget(left_target);
        thumbnail.peek_right_slot.retarget(right_target);
    }
    workspace.area = area;
    workspace.layout_type = set->overview_layout_type;
    workspace.initialized = true;
}

static void layout_workspace_grid(OverviewMonitor &monitor, const Bounds &mb, int mid) {
    TRACY_ZONE;
    const auto order = visible_workspace_order(monitor);
    if (order.empty())
        return;
    const auto reserved = bounds_reserved_monitor(mid);
    auto grid_area = (reserved.w > mb.w * 0.5 && reserved.h > mb.h * 0.5) ? reserved : mb;
    const double pad_x = std::max(24.0, mb.w * 0.04);
    const double pad_y = std::max(24.0, mb.h * 0.05);
    grid_area.x += pad_x;
    grid_area.y += pad_y;
    grid_area.w = std::max(1.0, grid_area.w - 2.0 * pad_x);
    grid_area.h = std::max(1.0, grid_area.h - 2.0 * pad_y);

    const int n = (int) order.size();
    const double gap = std::clamp(std::min(mb.w, mb.h) * 0.025, 16.0, 32.0);
    int best_cols = 1;
    int best_rows = n;
    double best_scale = -1.0;
    for (int cols = 1; cols <= n; cols++) {
        const int rows = (n + cols - 1) / cols;
        const double avail_w = grid_area.w - gap * (cols - 1);
        const double avail_h = grid_area.h - gap * (rows - 1);
        if (avail_w <= 0 || avail_h <= 0)
            continue;
        const double s = std::min(avail_w / (cols * mb.w), avail_h / (rows * mb.h));
        if (s > best_scale + 1e-6 || (std::abs(s - best_scale) <= 1e-6 && cols >= rows && best_cols < best_rows)) {
            best_scale = s;
            best_cols = cols;
            best_rows = rows;
        }
    }
    const double card_scale = std::min(best_scale, n == 1 ? 0.72 : 0.80);
    const double card_w = mb.w * card_scale;
    const double card_h = mb.h * card_scale;
    const double total_h = best_rows * card_h + (best_rows - 1) * gap;
    const double start_y = grid_area.y + (grid_area.h - total_h) * 0.5;

    for (int i = 0; i < n; i++) {
        const int wid = order[i];
        auto it = monitor.workspaces.find(wid);
        if (it == monitor.workspaces.end())
            continue;
        const int row = i / best_cols;
        const int col = i % best_cols;
        const int row_count = (row == best_rows - 1) ? (n - row * best_cols) : best_cols;
        const double row_w = row_count * card_w + (row_count - 1) * gap;
        const double row_start_x = grid_area.x + (grid_area.w - row_w) * 0.5;
        const Bounds target(row_start_x + col * (card_w + gap),
                            start_y + row * (card_h + gap),
                            card_w, card_h);
        auto &ws = it->second;
        if (!ws.grid_placed) {
            ws.grid_slot.reset(target);
            ws.grid_placed = true;
        }
        ws.grid_slot.retarget(target);
    }
}

void create_overview_for_monitor(int monitor);

static bool update_scene() {
    if (!scene)
        return false;
#ifdef TRACY_ENABLE
    ZoneScopedN("Overview scene update");
#endif
    const auto now = get_current_time_in_ms();
    const auto now_tp = std::chrono::steady_clock::now();
    const double dt = !scene->has_last_update ? 0.0 : std::max(0.0, std::chrono::duration<double>(now_tp - scene->last_update).count());
    scene->last_update = now_tp;
    scene->has_last_update = true;
    const float progress = std::clamp(openess, 0.0f, 1.0f);
    const float grid_progress = std::clamp(grid_openess, 0.0f, 1.0f);
    const bool global_visual_changed =
        scene->last_openess != openess || scene->last_grid_openess != grid_openess ||
        scene->last_desktop_origin_weight != scene->desktop_origin_weight;
    scene->last_openess = openess;
    scene->last_grid_openess = grid_openess;
    scene->last_desktop_origin_weight = scene->desktop_origin_weight;

    // Group active clients by (monitor, workspace) in true compositor stacking
    // order (bottom to top) so overview z-order matches live desktop stacking
    // with no pop when overview closes.
    std::map<std::pair<int, int>, std::vector<int>> clients_by_space;
    std::map<int, int> client_workspace_cache;
    for (int cid : get_window_stacking_order()) {
        if (!get_cid_container(cid))
            continue;
        const int wid = hypriso->get_active_workspace_id_client(cid);
        client_workspace_cache[cid] = wid;
        if (is_slept(cid))
            continue;
        const int mid = get_monitor(cid);
        clients_by_space[{mid, wid}].push_back(cid);
    }

    // Keep a copy before reconciling membership so a moved window carries its
    // exact visual bounds and springs to its new workspace, regardless of which
    // workspace updates first.
    struct PreviousThumbnail {
        OverviewThumbnail thumbnail;
        int monitor;
        int workspace;
        Bounds visual;
    };
    std::map<int, PreviousThumbnail> previous_thumbnails;
    for (const auto &[mid, monitor] : scene->monitors) {
        const auto mb = bounds_monitor(mid);
        const double pitch = mb.w * (1.0 - .16 * progress);
        for (const auto &[wid, workspace] : monitor.workspaces) {
            for (const auto &[cid, thumbnail] : workspace.thumbnails) {
                float alpha = 1.0f;
                const auto visual = compute_thumbnail_bounds(mid, mb, workspace, thumbnail, progress, grid_progress, pitch, false, alpha, cid);
                previous_thumbnails.emplace(cid, PreviousThumbnail{thumbnail, mid, wid, visual});
            }
        }
    }
    std::vector<int> monitor_ids;
    bool moving = false;
    for (auto m : actual_monitors) {
        const int mid = *datum<int>(m, "cid");
        monitor_ids.push_back(mid);
        auto [entry, added] = scene->monitors.try_emplace(mid);
        auto &monitor = entry->second;
        if (added) {
            create_overview_for_monitor(mid);
            monitor.needs_full_damage = true;
        }
        if (global_visual_changed)
            monitor.needs_full_damage = true;
        const int previous_active = monitor.active;
        auto previous_order = monitor.order;
        monitor.active = hypriso->get_active_workspace_id(mid);
        monitor.order = hypriso->get_workspace_ids(mid);
        if (std::find(monitor.order.begin(), monitor.order.end(), monitor.active) == monitor.order.end())
            monitor.order.push_back(monitor.active);
        // Materializing the teaser keeps the same card and spring, so clicking
        // or dropping into it does not replace the visible peek mid-animation.
        bool materialized_teaser = false;
        if (monitor.pending_workspace != 0) {
            for (auto wid : monitor.order) {
                if (hypriso->space_id_to_raw(wid) != monitor.pending_workspace)
                    continue;
                auto teaser = monitor.workspaces.extract(teaser_workspace);
                if (!teaser.empty()) {
                    teaser.key() = wid;
                    monitor.workspaces.insert(std::move(teaser));
                    std::replace(previous_order.begin(), previous_order.end(), teaser_workspace, wid);
                    materialized_teaser = true;
                }
                monitor.pending_workspace = 0;
                break;
            }
        }
        // This virtual desktop always follows the real desktops. It only
        // becomes a compositor workspace when clicked or used as a drop target.
        if (set->dynamic_workspaces)
            monitor.order.push_back(teaser_workspace);
        const auto active_index = std::find(monitor.order.begin(), monitor.order.end(), monitor.active) - monitor.order.begin();
        double workspace_shift = 0;
        if (previous_active != -1 && previous_active != monitor.active) {
            const auto previous = std::find(monitor.order.begin(), monitor.order.end(), previous_active);
            if (previous != monitor.order.end()) {
                workspace_shift = active_index - (previous - monitor.order.begin());
            } else {
                const auto old_index = std::find(previous_order.begin(), previous_order.end(), previous_active);
                const auto new_index = std::find(previous_order.begin(), previous_order.end(), monitor.active);
                if (old_index != previous_order.end() && new_index != previous_order.end())
                    workspace_shift = new_index - old_index;
            }
        }
        // Reverse teaser materialization when the trailing empty desktop is
        // removed in strip overview. Its moving card becomes the peek again,
        // replacing the hidden teaser instead of painting both during return.
        if (!materialized_teaser && grid_progress < 0.5f) {
            const auto previous_last = std::find_if(previous_order.rbegin(), previous_order.rend(), [](int wid) {
                return wid != teaser_workspace;
            });
            if (previous_last != previous_order.rend() &&
                std::find(monitor.order.begin(), monitor.order.end(), *previous_last) == monitor.order.end()) {
                const int removed = *previous_last;
                const bool removed_is_empty = std::none_of(client_workspace_cache.begin(), client_workspace_cache.end(), [removed](const auto &kv) {
                    return kv.second == removed;
                });
                auto last = monitor.workspaces.find(removed);
                if (last != monitor.workspaces.end() && removed_is_empty) {
                    last->second.thumbnails.clear();
                    last->second.stacking.clear();
                    auto teaser = monitor.workspaces.extract(last);
                    teaser.key() = teaser_workspace;
                    monitor.workspaces.erase(teaser_workspace);
                    monitor.workspaces.insert(std::move(teaser));
                }
            }
        }
        const auto mb = bounds_monitor(mid);
        const double pitch = mb.w * (1.0 - .16 * progress);
        auto area = mb;
        area.scale_from_center(.8);
        area = area.intersection(bounds_reserved_monitor(mid));
        area.shrink(std::min(20.0, std::min(area.w, area.h) * .05));

        std::vector<Bounds> removed_damage;
        for (size_t index = 0; index < monitor.order.size(); index++) {
            const int wid = monitor.order[index];
            auto [space_entry, new_space] = monitor.workspaces.try_emplace(wid);
            auto &workspace = space_entry->second;
            const double position = double(index) - active_index;
            if (new_space) {
                workspace.position.reset(position + workspace_shift);
                if (initialized && grid_progress > 0.01f) {
                    workspace.fade_start = now;
                    workspace.card_opacity = 0.0f;
                    workspace.fading_out = false;
                }
                monitor.needs_full_damage = true;
            }
            workspace.retiring = false;
            workspace.fading_out = false;
            if (workspace.fade_start != 0) {
                const double t = std::clamp((now - workspace.fade_start) / card_fade_ms, 0.0, 1.0);
                workspace.card_opacity = static_cast<float>(smoothstep(t));
                if (t >= 1.0)
                    workspace.fade_start = 0;
                else {
                    moving = true;
                    monitor.needs_full_damage = true;
                }
            } else {
                workspace.card_opacity = 1.0f;
            }
            workspace.position.target = position;
            if (!monitor.workspace_gesture)
                moving = workspace.position.advance(dt) || moving;
        }
        layout_workspace_grid(monitor, mb, mid);
        for (auto wid : monitor.order) {
            auto &workspace = monitor.workspaces.at(wid);
            moving = workspace.grid_slot.advance(dt) || moving;
            if (monitor.dragged_card == -1 || wid != monitor.dragged_card) {
                bool card_returning = workspace.card_drag_x.advance(dt);
                card_returning = workspace.card_drag_y.advance(dt) || card_returning;
                moving = card_returning || moving;
                const bool card_still_offset =
                    std::abs(workspace.card_drag_x.value - workspace.card_drag_x.target) > 0.01 ||
                    std::abs(workspace.card_drag_y.value - workspace.card_drag_y.target) > 0.01;
                if (!card_returning && !card_still_offset)
                    workspace.card_elevated = false;
            }
            bool dirty = !workspace.initialized || !same_bounds(workspace.area, area) || workspace.layout_type != set->overview_layout_type;
            const auto previous_stacking = workspace.stacking;
            workspace.stacking.clear();
            if (wid != teaser_workspace) {
                auto list_it = clients_by_space.find({mid, wid});
                if (list_it != clients_by_space.end()) {
                    auto base_card = mb;
                    base_card.scale_from_center(0.8);
                    const auto dest_card = effective_workspace_card_bounds(mb, workspace, progress, grid_progress, pitch, false);
                    for (int cid : list_it->second) {
                        workspace.stacking.push_back(cid);
                        auto [thumb_entry, new_thumbnail] = workspace.thumbnails.try_emplace(cid);
                        auto &thumbnail = thumb_entry->second;
                        if (new_thumbnail) {
                            auto previous = previous_thumbnails.find(cid);
                            if (previous != previous_thumbnails.end() && (previous->second.monitor != mid || previous->second.workspace != wid)) {
                                thumbnail = previous->second.thumbnail;
                                thumbnail.drag_x.reset(0);
                                thumbnail.drag_y.reset(0);
                                thumbnail.hover_zoom.reset(0);
                                thumbnail.hover_elevated_order = 0;
                                const auto local_visual = map_rect(previous->second.visual, dest_card, base_card);
                                thumbnail.slot.reset(local_visual);
                                thumbnail.peek_left_slot.reset(local_visual);
                                thumbnail.peek_right_slot.reset(local_visual);
                            } else if (initialized) {
                                thumbnail.fade_start = now;
                                thumbnail.opacity = 0.0f;
                            }
                        }
                        auto natural = bounds_client_final(cid);
                        const auto extents = extents_client(cid);
                        natural.x -= extents.left;
                        natural.y -= extents.top;
                        natural.w += extents.left + extents.right;
                        natural.h += extents.top + extents.bottom;
                        dirty = dirty || new_thumbnail || !same_bounds(thumbnail.natural, natural);
                        thumbnail.natural = natural;
                    }
                }
            }
            for (auto it = workspace.thumbnails.begin(); it != workspace.thumbnails.end();) {
                if (std::find(workspace.stacking.begin(), workspace.stacking.end(), it->first) == workspace.stacking.end()) {
                    if (it->second.has_last_drawn)
                        removed_damage.push_back(it->second.last_drawn);
                    if (is_slept(it->first) && get_cid_container(it->first)) {
                        float alpha = 1.0f;
                        const auto from_base = compute_thumbnail_bounds(mid, mb, workspace, it->second, progress, grid_progress, pitch, false, alpha, it->first);
                        const auto from = apply_hover_zoom_bounds(mid, mb, workspace, it->second, from_base, progress, grid_progress, it->first);
                        monitor.departures.push_back({it->first, from, now, from, true});
                    }
                    it = workspace.thumbnails.erase(it);
                    dirty = true;
                } else {
                    ++it;
                }
            }
            dirty = dirty || workspace.stacking != previous_stacking;
            if (dirty)
                layout_workspace(workspace, area, mb);
            for (auto &[cid, thumbnail] : workspace.thumbnails) {
                if (drag_workspace_switcher::is_landing(cid)) {
                    thumbnail.slot.reset({thumbnail.slot.x.target, thumbnail.slot.y.target,
                                          thumbnail.slot.w.target, thumbnail.slot.h.target});
                    thumbnail.peek_left_slot.reset({thumbnail.peek_left_slot.x.target, thumbnail.peek_left_slot.y.target,
                                                    thumbnail.peek_left_slot.w.target, thumbnail.peek_left_slot.h.target});
                    thumbnail.peek_right_slot.reset({thumbnail.peek_right_slot.x.target, thumbnail.peek_right_slot.y.target,
                                                     thumbnail.peek_right_slot.w.target, thumbnail.peek_right_slot.h.target});
                    thumbnail.drag_x.reset(0);
                    thumbnail.drag_y.reset(0);
                    thumbnail.elevated_order = 0;
                }
                if (thumbnail.fade_start != 0) {
                    const double fade_progress = std::clamp((now - thumbnail.fade_start) / thumbnail_fade_ms, 0.0, 1.0);
                    thumbnail.opacity = fade_progress * fade_progress * (3.0 - 2.0 * fade_progress);
                    if (fade_progress == 1.0)
                        thumbnail.fade_start = 0;
                    else
                        moving = true;
                }
                if (monitor.dragged != cid) {
                    bool returning = thumbnail.slot.advance(dt);
                    returning = thumbnail.peek_left_slot.advance(dt) || returning;
                    returning = thumbnail.peek_right_slot.advance(dt) || returning;
                    returning = thumbnail.drag_x.advance(dt) || returning;
                    returning = thumbnail.drag_y.advance(dt) || returning;
                    moving = returning || moving;
                    if (!returning)
                        thumbnail.elevated_order = 0;
                }
            }
        }
        update_hover_state(mid, monitor, now);
        // While closing, hold the zoom where it is; the close progress fades it
        // out (see apply_hover_zoom_bounds) so the thumbnail moves monotonically.
        const bool hold_zoom = overview::is_closing();
        for (auto &[wid, workspace] : monitor.workspaces) {
            for (auto &[cid, thumbnail] : workspace.thumbnails) {
                if (hold_zoom)
                    continue;
                const bool zoom_moving = thumbnail.hover_zoom.advance(dt, hover_zoom_spring);
                moving = zoom_moving || moving;
                if (!zoom_moving && thumbnail.hover_zoom.target == 0.0 && thumbnail.hover_zoom.value == 0.0)
                    thumbnail.hover_elevated_order = 0;
            }
        }
        for (auto it = monitor.departures.begin(); it != monitor.departures.end();) {
            if (now - it->start >= departure_ms || !get_cid_container(it->cid)) {
                if (it->has_last_drawn)
                    removed_damage.push_back(it->last_drawn);
                it = monitor.departures.erase(it);
            } else {
                ++it;
            }
        }
        if (!monitor.departures.empty())
            moving = true;
        // Enforce the visibility limit during spring settling too, translating
        // the whole strip together to preserve the spacing between cards.
        const auto visible_order = visible_workspace_order(monitor);
        if (!visible_order.empty()) {
            const double limit = workspace_overscroll_limit();
            const double first = monitor.workspaces.at(visible_order.front()).position.value;
            const double last = monitor.workspaces.at(visible_order.back()).position.value;
            const double correction = first > limit ? limit - first : last < -limit ? -limit - last : 0.0;
            if (correction != 0.0) {
                for (auto wid : monitor.order) {
                    auto &position = monitor.workspaces.at(wid).position;
                    position.value += correction;
                    if (position.velocity * correction < 0.0)
                        position.velocity = 0.0;
                }
            }
        }
        // Hyprland can remove an empty desktop as soon as it is left. Keep its
        // wallpaper until it has slid offscreen in strip mode, or smoothly fade
        // it out in grid mode.
        for (auto it = monitor.workspaces.begin(); it != monitor.workspaces.end();) {
            auto &workspace = it->second;
            if (std::find(monitor.order.begin(), monitor.order.end(), it->first) != monitor.order.end()) {
                ++it;
                continue;
            }
            if (grid_progress >= 0.5f) {
                if (!workspace.retiring) {
                    workspace.retiring = true;
                    workspace.fading_out = true;
                    workspace.fade_start = now;
                    workspace.thumbnails.clear();
                    workspace.stacking.clear();
                }
                const double t = std::clamp((now - workspace.fade_start) / card_fade_ms, 0.0, 1.0);
                workspace.card_opacity = static_cast<float>(1.0 - smoothstep(t));
                monitor.needs_full_damage = true;
                if (t >= 1.0) {
                    it = monitor.workspaces.erase(it);
                } else {
                    moving = true;
                    ++it;
                }
                continue;
            }
            if (!workspace.retiring) {
                workspace.retiring = true;
                const double direction = workspace.position.value - workspace_shift;
                workspace.position.target = direction < 0 ? -1.25 : 1.25;
                workspace.thumbnails.clear();
                workspace.stacking.clear();
                monitor.needs_full_damage = true;
            }
            moving = workspace.position.advance(dt) || moving;
            if (std::abs(workspace.position.value) >= 1.2) {
                monitor.needs_full_damage = true;
                it = monitor.workspaces.erase(it);
            } else {
                ++it;
            }
        }
        if (monitor.dragged != -1) {
            auto space = monitor.workspaces.find(monitor.dragged_workspace);
            if (space == monitor.workspaces.end() || !space->second.thumbnails.contains(monitor.dragged)) {
                drag_workspace_switcher::end_drag(monitor.dragged);
                monitor.dragged = -1;
                monitor.dragged_workspace = -1;
            }
        }
        if (monitor.dragged_card != -1 && !monitor.workspaces.contains(monitor.dragged_card))
            monitor.dragged_card = -1;

        // Check if any workspace card shifted or membership changed on this monitor.
        std::map<int, Bounds> current_cards;
        for (const auto &[wid, workspace] : monitor.workspaces)
            current_cards[wid] = effective_workspace_card_bounds(mb, workspace, progress, grid_progress, pitch, false);
        if (current_cards.size() != monitor.last_workspace_cards.size()) {
            monitor.needs_full_damage = true;
        } else {
            for (const auto &[wid, card] : current_cards) {
                auto prev = monitor.last_workspace_cards.find(wid);
                if (prev == monitor.last_workspace_cards.end() || !approx_same_bounds(prev->second, card, 0.05)) {
                    monitor.needs_full_damage = true;
                    break;
                }
            }
        }
        monitor.last_workspace_cards = std::move(current_cards);

        const bool full_damage = monitor.needs_full_damage;
        monitor.needs_full_damage = false;
        if (full_damage) {
            damage_monitor_entire(mid);
        } else {
            for (const auto &b : removed_damage)
                damage_logical_box(b);
        }

        // Track exact drawn bounds per thumbnail and departure so only moved or
        // changed elements damage the monitor.
        for (auto &[wid, workspace] : monitor.workspaces) {
            const auto card = effective_workspace_card_bounds(mb, workspace, progress, grid_progress, pitch, false);
            const auto visible = card.intersection(mb);
            for (auto &[cid, thumbnail] : workspace.thumbnails) {
                float alpha = 1.0f;
                const auto base_b = compute_thumbnail_bounds(mid, mb, workspace, thumbnail, progress, grid_progress, pitch, false, alpha, cid);
                const auto b = apply_hover_zoom_bounds(mid, mb, workspace, thumbnail, base_b, progress, grid_progress, cid);
                const bool unclipped = cid == monitor.dragged || thumbnail.elevated_order != 0 ||
                    thumbnail.hover_elevated_order != 0 || (wid == monitor.active && grid_progress <= 0.01f);
                const auto drawn = b.intersection(unclipped ? mb : visible);
                const bool changed = !thumbnail.has_last_drawn ||
                    !approx_same_bounds(thumbnail.last_drawn, drawn) ||
                    std::abs(thumbnail.last_opacity - alpha) > 1e-3f ||
                    thumbnail.last_elevated_order != thumbnail.elevated_order ||
                    thumbnail.last_hover_elevated_order != thumbnail.hover_elevated_order;
                if (!full_damage && changed) {
                    if (thumbnail.has_last_drawn)
                        damage_logical_box(thumbnail.last_drawn);
                    damage_logical_box(drawn);
                }
                thumbnail.last_drawn = drawn;
                thumbnail.has_last_drawn = true;
                thumbnail.last_opacity = alpha;
                thumbnail.last_elevated_order = thumbnail.elevated_order;
                thumbnail.last_hover_elevated_order = thumbnail.hover_elevated_order;
            }
        }
        for (auto &departure : monitor.departures) {
            double t = 0.0;
            const auto drawn = compute_departure_bounds(mid, mb, departure, now, t).intersection(mb);
            if (!full_damage) {
                if (departure.has_last_drawn)
                    damage_logical_box(departure.last_drawn);
                damage_logical_box(drawn);
            }
            departure.last_drawn = drawn;
            departure.has_last_drawn = true;
        }
    }
    std::erase_if(scene->monitors, [&monitor_ids](const auto &entry) {
        return std::find(monitor_ids.begin(), monitor_ids.end(), entry.first) == monitor_ids.end();
    });
    for (int i = (int) actual_root->children.size() - 1; i >= 0; i--) {
        auto c = actual_root->children[i];
        if (c->custom_type == (int) TYPE::OVERVIEW && !scene->monitors.contains(*datum<int>(c, "overview_monitor"))) {
            delete c;
            actual_root->children.erase(actual_root->children.begin() + i);
        }
    }
    return moving;
}

static void paint_monitor(int monitor_id) {
    if (!scene || !scene->monitors.contains(monitor_id))
        return;
#ifdef TRACY_ENABLE
    ZoneScopedN("Overview monitor paint");
#endif
    auto &monitor = scene->monitors.at(monitor_id);
    // screenshot_workspace temporarily replaces the compositor's active
    // workspace. Its preview must render that workspace, not our live selection.
    const bool snapshot = painting_workspace_snapshot || snapshot_workspace != -1;
    const int rendering_workspace = snapshot_workspace != -1 ? snapshot_workspace : hypriso->get_active_workspace_id(monitor_id);
    if (!snapshot) {
        monitor.window_options.clear();
        monitor.workspace_options.clear();
        monitor.grid_button_options.clear();
    }
    const auto mb = bounds_monitor(monitor_id);
    const auto s = scale(monitor_id);
    const auto progress = snapshot ? 1.0f : std::clamp(openess, 0.0f, 1.0f);
    const auto grid_progress = snapshot ? 0.0f : std::clamp(grid_openess, 0.0f, 1.0f);
    const auto old_clip = hypriso->clip;
    const auto old_clipbox = hypriso->clipbox;
    defer(hypriso->clip = old_clip; hypriso->clipbox = old_clipbox);
    hypriso->clip = true;
    hypriso->clipbox = render_bounds(mb, monitor_id);

    // At full openness, a card occupies 80% of the monitor and the pitch is
    // 84%, leaving a gap and a visible slice of each neighboring workspace.
    const double pitch = mb.w * (1.0 - .16 * progress);
    auto paint_order = snapshot ? std::vector<int>{rendering_workspace} : visible_workspace_order(monitor);
    if (!snapshot) {
        for (const auto &[wid, workspace] : monitor.workspaces) {
            if (workspace.retiring)
                paint_order.insert(paint_order.begin(), wid);
        }
        // Keep the active workspace above other non-elevated cards during grid transitions.
        if (grid_progress > 0.0f && grid_progress < 1.0f) {
            std::stable_partition(paint_order.begin(), paint_order.end(), [&](int wid) {
                return wid != monitor.active;
            });
        }
        std::stable_partition(paint_order.begin(), paint_order.end(), [&](int wid) {
            auto it = monitor.workspaces.find(wid);
            return it == monitor.workspaces.end() || (!it->second.card_elevated && (monitor.dragged_card == -1 || wid != monitor.dragged_card));
        });
    }

    // If the damaged region is completely covered by an opaque wallpaper card's
    // interior, skip the blurred backdrop pass entirely.
    bool backdrop_occluded = false;
    if (!snapshot) {
        const double corner_inset = std::ceil(14.0 * s * progress) + 2.0;
        for (auto wid : paint_order) {
            auto ws_it = monitor.workspaces.find(wid);
            if (ws_it == monitor.workspaces.end() || ws_it->second.card_opacity < 0.99f)
                continue;
            const auto wallpaper = effective_workspace_card_bounds(mb, ws_it->second, progress, grid_progress, pitch, false);
            const auto visible = wallpaper.intersection(mb);
            if (visible.empty())
                continue;
            auto b = render_bounds(wallpaper, monitor_id);
            Bounds opaque_inner(b.x + corner_inset, b.y + corner_inset,
                                b.w - 2.0 * corner_inset, b.h - 2.0 * corner_inset);
            if (opaque_inner.w > 0 && opaque_inner.h > 0 && hypriso->damage_contained_in(monitor_id, opaque_inner)) {
                backdrop_occluded = true;
                break;
            }
        }
    }
    if (!backdrop_occluded)
        rect(hypriso->clipbox, {0, 0, 0, .7f}, 0, 0, 2.0, true);

    auto record_window_option = [&](int wid, int cid, const Bounds &clip) {
        if (snapshot)
            return;
        auto &workspace = monitor.workspaces.at(wid);
        auto &thumbnail = workspace.thumbnails.at(cid);
        float alpha = 1.0f;
        const auto base_b = compute_thumbnail_bounds(monitor_id, mb, workspace, thumbnail, progress, grid_progress, pitch, false, alpha, cid);
        const auto hit = base_b.intersection(clip);
        if (!hit.empty())
            monitor.window_options.push_back({cid, wid, hit});
    };

    auto paint_thumbnail = [&](int wid, int cid, const Bounds &clip, bool record_option = true) {
        if (snapshot && drag_workspace_switcher::omit_from_workspace_snapshot(cid))
            return;
        auto &workspace = monitor.workspaces.at(wid);
        auto &thumbnail = workspace.thumbnails.at(cid);
        float alpha = 1.0f;
        const auto base_b = compute_thumbnail_bounds(monitor_id, mb, workspace, thumbnail, progress, grid_progress, pitch, snapshot, alpha, cid);
        if (!snapshot && record_option) {
            const auto hit = base_b.intersection(clip);
            if (!hit.empty())
                monitor.window_options.push_back({cid, wid, hit});
        }
        const auto b = snapshot ? base_b : apply_hover_zoom_bounds(monitor_id, mb, workspace, thumbnail, base_b, progress, grid_progress, cid);
        const auto draw_hit = b.intersection(clip);
        if (draw_hit.empty())
            return;
        if (!snapshot && !hypriso->damage_intersects(monitor_id, render_bounds(draw_hit, monitor_id)))
            return;
        const auto render_box = render_bounds(b, monitor_id);
        const auto render_clip = render_bounds(clip, monitor_id);
        if (!snapshot && thumbnail.elevated_order != 0 &&
            drag_workspace_switcher::defer_released_thumbnail(monitor_id, cid, render_box, render_clip, alpha))
            return;
        hypriso->clipbox = render_clip;
        hypriso->draw_deco_thumbnail(cid, render_box, 0, 2.0f, 0, alpha);
    };
    const double shadow_size = std::round(32 * s);
    auto is_card_elevated = [&](int wid) {
        if (snapshot)
            return false;
        auto it = monitor.workspaces.find(wid);
        return it != monitor.workspaces.end() && (it->second.card_elevated || (monitor.dragged_card != -1 && wid == monitor.dragged_card));
    };

    auto paint_card_base = [&](int wid, bool include_own_elevated) {
        if (!monitor.workspaces.contains(wid))
            return;
        auto &workspace = monitor.workspaces.at(wid);
        const auto wallpaper = effective_workspace_card_bounds(mb, workspace, progress, grid_progress, pitch, snapshot);
        const auto visible = wallpaper.intersection(mb);
        if (visible.empty())
            return;
        if (!snapshot && !workspace.retiring)
            monitor.workspace_options.push_back({wid, visible});
        auto b = render_bounds(wallpaper, monitor_id);
        Bounds shadow_bounds = b;
        shadow_bounds.grow(shadow_size);
        const float card_alpha = snapshot ? 1.0f : workspace.card_opacity;
        if (card_alpha <= 0.001f)
            return;
        const bool card_damaged = snapshot || progress < 1.0f || card_alpha < 1.0f || hypriso->damage_intersects(monitor_id, b);
        const bool shadow_damaged = snapshot || card_alpha < 1.0f || hypriso->damage_intersects(monitor_id, shadow_bounds);
        hypriso->clipbox = render_bounds(mb, monitor_id);
        if (shadow_damaged)
            render_drop_shadow(monitor_id, 1, {0, 0, 0, .05f * progress * card_alpha}, 14 * s * progress, 2.0, b, shadow_size);
        if (card_damaged) {
            hypriso->draw_wallpaper(monitor_id, b, 14 * s * progress, card_alpha);
            if (!snapshot && progress < 1.0f) {
                hypriso->clipbox = render_bounds(visible, monitor_id);
                desktop_icons::paint_overview(monitor_id, b, (1.0f - progress) * card_alpha);
                hypriso->clipbox = render_bounds(mb, monitor_id);
            }
            auto border_box = b;
            border_box.shrink(2);
            border(border_box, {1, 1, 1, .05f * progress * card_alpha}, 1, 0, 14 * s * progress);
        }
        for (auto cid : workspace.stacking) {
            if (!snapshot && (cid == monitor.dragged || (!include_own_elevated && workspace.thumbnails.at(cid).elevated_order != 0)))
                continue;
            const auto clip = (wid == monitor.active && grid_progress <= 0.01f) ? mb : visible;
            if (!snapshot && workspace.thumbnails.at(cid).hover_elevated_order != 0) {
                record_window_option(wid, cid, clip);
                continue;
            }
            paint_thumbnail(wid, cid, clip);
        }
    };

    auto get_label_tex = [&](const std::string &font, const std::string &text, int h) -> TextureInfo & {
        const auto key = std::make_tuple(font, text, h);
        auto &tex = scene->workspace_labels[key];
        if (tex.id == -1)
            tex = gen_text_texture(font, text, h, {1, 1, 1, 1});
        return tex;
    };
    const int label_h = std::max(1, (int) std::round(13.0 * s));
    const int icon_h = std::max(1, (int) std::round(11.0 * s));
    const double mx = actual_root->mouse_current_x;
    const double my = actual_root->mouse_current_y;

    auto paint_card_label = [&](int wid, bool record_buttons) {
        if (progress <= 0.01f || !monitor.workspaces.contains(wid))
            return;
        auto &workspace = monitor.workspaces.at(wid);
        if (workspace.retiring)
            return;
        const auto wallpaper = effective_workspace_card_bounds(mb, workspace, progress, grid_progress, pitch, false);
        const auto visible = wallpaper.intersection(mb);
        if (visible.empty())
            return;
        const auto b = render_bounds(wallpaper, monitor_id);
        const bool is_teaser = wid == teaser_workspace;
        const int raw_num = is_teaser ? 0 : hypriso->space_id_to_raw(wid);
        const std::string label_text = is_teaser ? "New Desktop" : fz("Desktop {}", raw_num);
        auto &tex = get_label_tex(set->font, label_text, label_h);
        if (tex.id == -1)
            return;
        auto &left_icon = get_label_tex(icon_font, "\uE76B", icon_h);
        auto &right_icon = get_label_tex(icon_font, "\uE76C", icon_h);

        const float label_alpha = progress * workspace.card_opacity;
        if (label_alpha <= 0.001f)
            return;
        const double pad_x = std::round(12.0 * s);
        const double pad_y = std::round(5.0 * s);
        const double pill_w = tex.w + pad_x * 2.0;
        const double pill_h = tex.h + pad_y * 2.0;
        const double btn_w = pill_h;
        const double btn_gap = std::round(6.0 * s);
        const double group_w = is_teaser ? pill_w : (btn_w + btn_gap + pill_w + btn_gap + btn_w);
        const double group_x = std::round(b.x + (b.w - group_w) * 0.5);
        const double pill_y = std::round(b.bottom() - pill_h - 10.0 * s);
        const double pill_x = is_teaser ? group_x : (group_x + btn_w + btn_gap);
        const Bounds pill_box(pill_x, pill_y, pill_w, pill_h);
        const Bounds left_btn_box(group_x, pill_y, btn_w, pill_h);
        const Bounds right_btn_box(pill_box.right() + btn_gap, pill_y, btn_w, pill_h);
        const double rounding = std::round(pill_h * 0.5);

        auto to_logical = [&](const Bounds &rb) {
            return Bounds(mb.x + rb.x / s, mb.y + rb.y / s, rb.w / s, rb.h / s);
        };
        const Bounds left_logical = to_logical(left_btn_box).intersection(visible);
        const Bounds right_logical = to_logical(right_btn_box).intersection(visible);
        const bool left_enabled = !is_teaser && raw_num > 1;
        if (record_buttons) {
            if (left_enabled && !left_logical.empty())
                monitor.grid_button_options.push_back({wid, -1, left_logical});
            if (!is_teaser && !right_logical.empty())
                monitor.grid_button_options.push_back({wid, 1, right_logical});
        }

        Bounds group_check(group_x, pill_y, group_w, pill_h);
        if (!hypriso->damage_intersects(monitor_id, group_check))
            return;

        hypriso->clipbox = render_bounds(visible, monitor_id);

        auto draw_pill = [&](const Bounds &box, float alpha, bool hovered) {
            rect(box, {0.08f, 0.08f, 0.08f, (hovered ? .72f : .55f) * alpha}, 0, rounding, 2.0, true);
            auto border_box = box;
            border_box.shrink(std::round(s));
            border(border_box, {1, 1, 1, (hovered ? .22f : .12f) * alpha}, 1.0f, 0, rounding, 2.0, false);
        };

        if (left_enabled) {
            const bool left_hovered = bounds_contains(left_logical, mx, my);
            draw_pill(left_btn_box, label_alpha, left_hovered);
            if (left_icon.id != -1) {
                const Bounds icon_box(std::round(left_btn_box.x + (left_btn_box.w - left_icon.w) * 0.5),
                                      std::round(left_btn_box.y + (left_btn_box.h - left_icon.h) * 0.5),
                                      left_icon.w, left_icon.h);
                draw_texture(left_icon, icon_box, label_alpha);
            }
        }

        draw_pill(pill_box, label_alpha, false);
        const Bounds text_box(std::round(pill_x + pad_x), std::round(pill_y + pad_y), tex.w, tex.h);
        draw_texture(tex, text_box, label_alpha);

        if (!is_teaser) {
            const bool right_hovered = bounds_contains(right_logical, mx, my);
            draw_pill(right_btn_box, label_alpha, right_hovered);
            if (right_icon.id != -1) {
                const Bounds icon_box(std::round(right_btn_box.x + (right_btn_box.w - right_icon.w) * 0.5),
                                      std::round(right_btn_box.y + (right_btn_box.h - right_icon.h) * 0.5),
                                      right_icon.w, right_icon.h);
                draw_texture(right_icon, icon_box, label_alpha);
            }
        }
    };

    // Layer 1: Non-elevated workspace cards, each drawn as a complete unit
    // (card + ordinary thumbnails + its own label) so higher cards cleanly
    // occlude lower cards' labels during transitions.
    for (auto wid : paint_order) {
        if (!is_card_elevated(wid)) {
            paint_card_base(wid, false);
            if (!snapshot)
                paint_card_label(wid, true);
        }
    }
    if (snapshot)
        return;

    // Layer 2: Returning thumbnails belonging to non-elevated workspaces,
    // sorted by drag order so newer releases sit above older ones.
    struct ElevatedThumbnail {
        unsigned long long order;
        int workspace;
        int cid;
    };
    std::vector<ElevatedThumbnail> elevated;
    std::set<int> elevated_thumb_workspaces;
    for (const auto &[wid, workspace] : monitor.workspaces) {
        if (is_card_elevated(wid))
            continue;
        for (const auto &[cid, thumbnail] : workspace.thumbnails) {
            if (thumbnail.elevated_order != 0 && cid != monitor.dragged) {
                if (thumbnail.hover_elevated_order != 0) {
                    record_window_option(wid, cid, mb);
                    continue;
                }
                elevated.push_back({thumbnail.elevated_order, wid, cid});
                elevated_thumb_workspaces.insert(wid);
            }
        }
    }
    std::sort(elevated.begin(), elevated.end(), [](const auto &a, const auto &b) { return a.order < b.order; });
    for (const auto &item : elevated)
        paint_thumbnail(item.workspace, item.cid, mb);
    // Keep the destination workspace's label above a returning thumbnail settling onto it.
    for (auto wid : paint_order) {
        if (!is_card_elevated(wid) && elevated_thumb_workspaces.contains(wid))
            paint_card_label(wid, false);
    }

    // Layer 3: Elevated / dragged workspace cards as complete units (card +
    // windows + label) so they always stay above all other cards, windows, and labels.
    for (auto wid : paint_order) {
        if (is_card_elevated(wid)) {
            paint_card_base(wid, true);
            paint_card_label(wid, true);
        }
    }
    if (!monitor.departures.empty()) {
        const auto now = get_current_time_in_ms();
        hypriso->clipbox = render_bounds(mb, monitor_id);
        for (const auto &departure : monitor.departures) {
            double t = 0.0;
            const auto b = compute_departure_bounds(monitor_id, mb, departure, now, t);
            const auto rb = render_bounds(b, monitor_id);
            if (hypriso->damage_intersects(monitor_id, rb))
                hypriso->draw_deco_thumbnail(departure.cid, rb, 0, 2.0f, 0, 1.0f - t);
        }
    }
    // Layer 4: Hover-grown (and shrinking-back) thumbnails above all other
    // windows, cards, and labels. Their original bounds were already recorded
    // in window_options above so hit-testing stays on the original slot.
    std::vector<ElevatedThumbnail> hover_elevated;
    for (const auto &[wid, workspace] : monitor.workspaces) {
        for (const auto &[cid, thumbnail] : workspace.thumbnails) {
            if (thumbnail.hover_elevated_order != 0 && cid != monitor.dragged)
                hover_elevated.push_back({thumbnail.hover_elevated_order, wid, cid});
        }
    }
    std::sort(hover_elevated.begin(), hover_elevated.end(), [](const auto &a, const auto &b) { return a.order < b.order; });
    for (const auto &item : hover_elevated)
        paint_thumbnail(item.workspace, item.cid, mb, false);
    if (monitor.dragged != -1 && monitor.workspaces.contains(monitor.dragged_workspace)) {
        auto &workspace = monitor.workspaces.at(monitor.dragged_workspace);
        if (workspace.thumbnails.contains(monitor.dragged))
            paint_thumbnail(monitor.dragged_workspace, monitor.dragged, mb);
    }
}

static int reserve_teaser_workspace(int monitor_id) {
    TRACY_ZONE;
    auto &monitor = scene->monitors.at(monitor_id);
    if (monitor.pending_workspace != 0)
        return monitor.pending_workspace;
    // Workspace numbers are global. Avoid reusing a desktop on another monitor.
    int next = 1;
    for (auto m : actual_monitors) {
        for (auto raw : hypriso->get_workspaces(*datum<int>(m, "cid")))
            next = std::max(next, raw + 1);
    }
    for (const auto &[mid, state] : scene->monitors)
        next = std::max(next, state.pending_workspace + 1);
    monitor.pending_workspace = next;
    return next;
}

static void queue_workspace_drop(int cid, int raw_workspace) {
    TRACY_ZONE;
    const auto generation = lifecycle;
    later_immediate([cid, raw_workspace, generation](Timer *) {
        if (!running || generation != lifecycle || !get_cid_container(cid))
            return;
        hypriso->move_to_workspace(cid, raw_workspace, false);
        update_scene();
    });
}

static bool drop_on_workspace(int cid, double x, double y) {
    TRACY_ZONE;
    const int mid = hypriso->monitor_from_cursor();
    // The switcher is above the overview, so it takes precedence over cards.
    for (auto c : actual_root->children) {
        if (c->custom_type != (int) TYPE::WORKSPACE_SWITCHER)
            continue;
        for (auto ch : c->children) {
            if (!(ch->handles_pierced ? ch->handles_pierced(ch, x, y) : bounds_contains(ch->real_bounds, x, y)))
                continue;
            const int workspace = *datum<int>(ch, "workspace");
            if (workspace != -1 && workspace == hypriso->get_client_workspace_id(cid))
                return true;
            drag_workspace_switcher::land(cid, ch);
            if (workspace == -1) {
                const auto spaces = hypriso->get_workspaces(mid);
                queue_workspace_drop(cid, spaces.empty() ? 1 : spaces.back() + 1);
            } else {
                queue_workspace_drop(cid, hypriso->space_id_to_raw(workspace));
            }
            return false;
        }
    }
    if (!scene || !scene->monitors.contains(mid))
        return false;
    const auto &monitor = scene->monitors.at(mid);
    for (auto it = monitor.workspace_options.rbegin(); it != monitor.workspace_options.rend(); ++it) {
        if (bounds_contains(it->b, x, y)) {
            const int raw = it->workspace == teaser_workspace
                ? reserve_teaser_workspace(mid) : hypriso->space_id_to_raw(it->workspace);
            queue_workspace_drop(cid, raw);
            return false;
        }
    }
    // The space around the central card also belongs to the current desktop in strip overview.
    if (grid_openess < 0.5f && bounds_contains(bounds_monitor(mid), x, y))
        queue_workspace_drop(cid, hypriso->space_id_to_raw(monitor.active));
    return false;
}

static OverviewMonitor *monitor_state(int monitor) {
    TRACY_ZONE;
    if (!scene)
        return nullptr;
    auto it = scene->monitors.find(monitor);
    return it == scene->monitors.end() ? nullptr : &it->second;
}

static void snap_workspace_positions(OverviewMonitor &monitor) {
    TRACY_ZONE;
    const auto active_it = std::find(monitor.order.begin(), monitor.order.end(), monitor.active);
    if (active_it == monitor.order.end())
        return;
    const auto active_index = active_it - monitor.order.begin();
    for (size_t i = 0; i < monitor.order.size(); i++) {
        auto it = monitor.workspaces.find(monitor.order[i]);
        if (it != monitor.workspaces.end())
            it->second.position.reset(double(i) - active_index);
    }
}

static int swap_workspaces_by_id(int monitor_id, int src_wid, int dst_wid) {
    TRACY_ZONE;
    if (!running || !scene || src_wid == dst_wid || src_wid == teaser_workspace || dst_wid == teaser_workspace)
        return src_wid;
    const int src_raw = hypriso->space_id_to_raw(src_wid);
    const int dst_raw = hypriso->space_id_to_raw(dst_wid);
    if (src_raw == dst_raw || src_raw < 1 || dst_raw < 1)
        return src_wid;

    const int active_raw = hypriso->space_id_to_raw(hypriso->get_active_workspace_id(monitor_id));
    std::vector<int> src_windows;
    std::vector<int> dst_windows;
    std::set<int> seen;
    auto collect = [&](int cid) {
        if (!seen.insert(cid).second || !get_cid_container(cid))
            return;
        const int c_raw = hypriso->space_id_to_raw(hypriso->get_active_workspace_id_client(cid));
        if (c_raw == src_raw)
            src_windows.push_back(cid);
        else if (c_raw == dst_raw)
            dst_windows.push_back(cid);
    };
    for (int cid : get_window_stacking_order())
        collect(cid);
    for (auto c : actual_root->children) {
        if (c->custom_type == (int) TYPE::CLIENT)
            collect(*datum<int>(c, "cid"));
    }

    for (int cid : src_windows)
        hypriso->move_to_workspace(cid, dst_raw, false);
    for (int cid : dst_windows)
        hypriso->move_to_workspace(cid, src_raw, false);

    if (active_raw == src_raw)
        hypriso->move_to_workspace(dst_raw, false);
    else if (active_raw == dst_raw)
        hypriso->move_to_workspace(src_raw, false);

    int new_dst_wid = dst_wid;
    int new_src_wid = src_wid;
    if (auto cur = monitor_state(monitor_id)) {
        const auto after_ids = hypriso->get_workspace_ids(monitor_id);
        for (int id : after_ids) {
            const int r = hypriso->space_id_to_raw(id);
            if (r == dst_raw)
                new_dst_wid = id;
            else if (r == src_raw)
                new_src_wid = id;
        }
        if (cur->workspaces.contains(src_wid) && cur->workspaces.contains(dst_wid)) {
            auto src_node = cur->workspaces.extract(src_wid);
            auto dst_node = cur->workspaces.extract(dst_wid);
            if (new_dst_wid != -1) {
                src_node.key() = new_dst_wid;
                cur->workspaces.insert(std::move(src_node));
            }
            if (new_src_wid != -1) {
                dst_node.key() = new_src_wid;
                cur->workspaces.insert(std::move(dst_node));
            }
        }
    }
    return new_dst_wid;
}

static void shift_workspace(int monitor_id, int wid, int delta) {
    TRACY_ZONE;
    if (!running || !scene || wid == teaser_workspace || delta == 0)
        return;
    const int src_raw = hypriso->space_id_to_raw(wid);
    const int dst_raw = src_raw + delta;
    if (dst_raw < 1)
        return;

    // Do not hijack a workspace number currently owned by a different monitor.
    for (auto m : actual_monitors) {
        const int mid = *datum<int>(m, "cid");
        if (mid == monitor_id)
            continue;
        const auto other = hypriso->get_workspaces(mid);
        if (std::find(other.begin(), other.end(), dst_raw) != other.end())
            return;
    }

    const auto local_ids = hypriso->get_workspace_ids(monitor_id);
    int dst_wid = -1;
    for (int id : local_ids) {
        if (hypriso->space_id_to_raw(id) == dst_raw) {
            dst_wid = id;
            break;
        }
    }
    const bool dst_exists = dst_wid != -1;
    const int active_raw = hypriso->space_id_to_raw(hypriso->get_active_workspace_id(monitor_id));

    std::vector<int> src_windows;
    std::vector<int> dst_windows;
    std::set<int> seen;
    auto collect = [&](int cid) {
        if (!seen.insert(cid).second || !get_cid_container(cid))
            return;
        const int c_raw = hypriso->space_id_to_raw(hypriso->get_active_workspace_id_client(cid));
        if (c_raw == src_raw)
            src_windows.push_back(cid);
        else if (c_raw == dst_raw)
            dst_windows.push_back(cid);
    };
    for (int cid : get_window_stacking_order())
        collect(cid);
    for (auto c : actual_root->children) {
        if (c->custom_type == (int) TYPE::CLIENT)
            collect(*datum<int>(c, "cid"));
    }

    for (int cid : src_windows)
        hypriso->move_to_workspace(cid, dst_raw, false);
    if (dst_exists || !dst_windows.empty()) {
        for (int cid : dst_windows)
            hypriso->move_to_workspace(cid, src_raw, false);
    }

    if (active_raw == src_raw)
        hypriso->move_to_workspace(dst_raw, false);
    else if (active_raw == dst_raw && (dst_exists || !dst_windows.empty()))
        hypriso->move_to_workspace(src_raw, false);

    // Re-key the existing overview workspace entry (or swap the two entries) so
    // shifting a workspace to an empty number keeps its card and windows completely
    // stationary, and swapping two desktops glides each card smoothly with its
    // windows anchored inside instead of exploding windows across the screen.
    if (auto cur = monitor_state(monitor_id)) {
        const auto after_ids = hypriso->get_workspace_ids(monitor_id);
        int new_dst_wid = -1;
        int new_src_wid = -1;
        for (int id : after_ids) {
            const int r = hypriso->space_id_to_raw(id);
            if (r == dst_raw)
                new_dst_wid = id;
            else if (r == src_raw)
                new_src_wid = id;
        }
        if (dst_exists && cur->workspaces.contains(wid) && cur->workspaces.contains(dst_wid)) {
            auto src_node = cur->workspaces.extract(wid);
            auto dst_node = cur->workspaces.extract(dst_wid);
            if (new_dst_wid != -1) {
                src_node.key() = new_dst_wid;
                cur->workspaces.insert(std::move(src_node));
            }
            if (new_src_wid != -1) {
                dst_node.key() = new_src_wid;
                cur->workspaces.insert(std::move(dst_node));
            }
        } else if (!dst_exists && new_dst_wid != -1 && new_dst_wid != wid && cur->workspaces.contains(wid)) {
            auto src_node = cur->workspaces.extract(wid);
            src_node.key() = new_dst_wid;
            cur->workspaces.erase(new_dst_wid);
            cur->workspaces.insert(std::move(src_node));
            std::replace(cur->order.begin(), cur->order.end(), wid, new_dst_wid);
            if (cur->active == wid)
                cur->active = new_dst_wid;
        }
    }

    update_scene();
    if (auto cur = monitor_state(monitor_id)) {
        snap_workspace_positions(*cur);
        cur->needs_full_damage = true;
    }
    damage_monitor_entire(monitor_id);
}

bool overview::begin_workspace_gesture(int monitor) {
    TRACY_ZONE;
    if (!running || !initialized || is_closing() || grid_openess > 0.01f)
        return false;
    update_scene();
    auto state = monitor_state(monitor);
    if (!state)
        return false;
    state->workspace_gesture = true;
    state->workspace_gesture_velocity = 0;
    state->workspace_gesture_update = get_current_time_in_ms();
    // Pick up an interrupted spring exactly where it is currently drawn.
    for (auto &[wid, workspace] : state->workspaces)
        workspace.position.velocity = 0;
    return true;
}

void overview::update_workspace_gesture(int monitor, double delta_x) {
    TRACY_ZONE;
    auto state = monitor_state(monitor);
    if (!running || !state || !state->workspace_gesture)
        return;
    const auto order = visible_workspace_order(*state);
    if (order.empty())
        return;
    // One full swipe spans the visible workspace strip, regardless of its
    // length or the monitor resolution. Short strips move at least as fast
    // as a three-workspace strip so one or two workspaces don't feel sluggish.
    constexpr double swipe_distance = 750.0;
    constexpr double min_travel = 2.0;
    const double travel = std::max(min_travel, double(order.size() - 1));
    const double first = state->workspaces.at(order.front()).position.value;
    const double last = state->workspaces.at(order.back()).position.value;
    const double span = std::max(0.0, last - first);
    constexpr double resistance = .35;
    // Undo the resistance before applying each delta so reversing direction
    // retraces the same motion, including when picking up a settling spring.
    double position = first;
    if (position > 0)
        position += position * position / (2.0 * resistance);
    else if (position < -span) {
        const double excess = -span - position;
        position -= excess * excess / (2.0 * resistance);
    }
    position -= delta_x * travel / swipe_distance;
    const auto rubber_band = [](double excess) {
        return 2.0 * excess / (std::sqrt(1.0 + 2.0 * excess / resistance) + 1.0);
    };
    if (position > 0)
        position = rubber_band(position);
    else if (position < -span)
        position = -span - rubber_band(-span - position);
    const double limit = workspace_overscroll_limit();
    position = std::clamp(position, -span - limit, limit);
    const double offset = position - first;
    const auto now = get_current_time_in_ms();
    // Begin and the first update can share a millisecond timestamp.
    const double dt = std::max(8L, now - state->workspace_gesture_update) / 1000.0;
    state->workspace_gesture_velocity = offset / dt;
    state->workspace_gesture_update = now;
    // Apply scaled movement directly, bypassing the springs until release.
    for (auto &[wid, workspace] : state->workspaces) {
        if (!workspace.retiring)
            workspace.position.value += offset;
    }
    state->needs_full_damage = true;
    damage_monitor_entire(monitor);
}

void overview::end_workspace_gesture(int monitor) {
    TRACY_ZONE;
    auto state = monitor_state(monitor);
    if (!running || !state || !state->workspace_gesture)
        return;
    const auto order = visible_workspace_order(*state);
    state->workspace_gesture = false;
    if (order.empty())
        return;
    const double velocity = get_current_time_in_ms() - state->workspace_gesture_update > 100
        ? 0.0 : state->workspace_gesture_velocity;
    // Bias selection toward the swipe so a held drag switches at 20% of a
    // workspace instead of halfway. Keep the flick projection and release velocity.
    constexpr double switch_threshold = .2;
    const double projected_offset = state->workspaces.at(state->active).position.value + velocity * .15;
    const double selection_bias = std::copysign(.5 - switch_threshold, projected_offset);
    const auto nearest = std::min_element(order.begin(), order.end(), [&](int a, int b) {
        return std::abs(state->workspaces.at(a).position.value + velocity * .15 + selection_bias)
            < std::abs(state->workspaces.at(b).position.value + velocity * .15 + selection_bias);
    });
    // Releasing outside the strip always settles on the corresponding edge.
    const int selected = state->workspaces.at(order.front()).position.value > 0 ? order.front()
        : state->workspaces.at(order.back()).position.value < 0 ? order.back() : *nearest;
    for (auto &[wid, workspace] : state->workspaces) {
        if (!workspace.retiring)
            workspace.position.velocity = velocity;
    }
    if (selected == teaser_workspace)
        hypriso->move_to_workspace(reserve_teaser_workspace(monitor), false);
    else if (selected != state->active)
        hypriso->move_to_workspace_id(selected);
    state->needs_full_damage = true;
    update_scene();
}

static OverviewThumbnail *dragged_thumbnail(OverviewMonitor &monitor) {
    TRACY_ZONE;
    auto workspace = monitor.workspaces.find(monitor.dragged_workspace);
    if (workspace == monitor.workspaces.end())
        return nullptr;
    auto thumbnail = workspace->second.thumbnails.find(monitor.dragged);
    return thumbnail == workspace->second.thumbnails.end() ? nullptr : &thumbnail->second;
}

static void focus_and_refresh_window(int cid);

void create_overview_for_monitor(int monitor) {
    TRACY_ZONE;
    auto over = actual_root->child(FILL_SPACE, FILL_SPACE);
    over->custom_type = (int) TYPE::OVERVIEW;
    *datum<int>(over, "overview_monitor") = monitor;
    over->when_drag_end_is_click = false;
    over->pre_layout = [monitor](Container *root, Container *c, const Bounds &b) {
        c->wanted_bounds = bounds_monitor(monitor);
        c->real_bounds = c->wanted_bounds;
        auto s = scale(monitor);
        c->minimum_x_distance_to_move_before_drag_begins = 6 * s;
        c->minimum_y_distance_to_move_before_drag_begins = 6 * s;
    };
    over->when_paint = [monitor](Container *root, Container *c) {
        if (current_rendering_monitor() == monitor && *datum<int>(root, "stage") == (int) STAGE::RENDER_POST_WINDOWS)
            paint_monitor(monitor);
    };
    over->when_mouse_motion = [monitor](Container *root, Container *c) {
        auto state = monitor_state(monitor);
        if (!running || !initialized || !state)
            return;
        if (update_hover_state(monitor, *state, get_current_time_in_ms()))
            wake_hover_animation(monitor);
    };
    over->when_mouse_leaves_container = [monitor](Container *root, Container *c) {
        auto state = monitor_state(monitor);
        if (!running || !initialized || !state)
            return;
        if (state->hover_zoomed_cid != -1 && scene)
            scene->hover_warm_until = get_current_time_in_ms() + hover_warm_ms;
        if (clear_monitor_hover(*state, false))
            wake_hover_animation(monitor);
    };
    over->when_drag_start = [monitor](Container *root, Container *c) {
        auto state = monitor_state(monitor);
        if (!state || c->state.mouse_button_pressed != BTN_LEFT)
            return;
        if (clear_monitor_hover(*state, true))
            wake_hover_animation(monitor);
        state->dragged = -1;
        state->dragged_card = -1;
        for (const auto &btn : state->grid_button_options) {
            if (bounds_contains(btn.b, root->mouse_initial_x, root->mouse_initial_y))
                return;
        }
        for (auto it = state->window_options.rbegin(); it != state->window_options.rend(); ++it) {
            if (!bounds_contains(it->b, root->mouse_initial_x, root->mouse_initial_y))
                continue;
            state->dragged = it->cid;
            state->dragged_workspace = it->workspace;
            if (auto thumbnail = dragged_thumbnail(*state)) {
                thumbnail->elevated_order = ++scene->drag_order;
                state->drag_start_x = root->mouse_initial_x - thumbnail->drag_x.value;
                state->drag_start_y = root->mouse_initial_y - thumbnail->drag_y.value;
                thumbnail->drag_x.value = root->mouse_current_x - state->drag_start_x;
                thumbnail->drag_y.value = root->mouse_current_y - state->drag_start_y;
                thumbnail->drag_x.velocity = 0;
                thumbnail->drag_y.velocity = 0;
                drag_workspace_switcher::begin_drag(state->dragged, true);
            }
            return;
        }
        // In all-workspaces grid mode, dragging from an empty workspace area
        // reorders that workspace card across the grid.
        if (grid_openess > 0.5f) {
            for (auto it = state->workspace_options.rbegin(); it != state->workspace_options.rend(); ++it) {
                if (it->workspace == teaser_workspace || !bounds_contains(it->b, root->mouse_initial_x, root->mouse_initial_y))
                    continue;
                auto ws_it = state->workspaces.find(it->workspace);
                if (ws_it == state->workspaces.end())
                    continue;
                state->dragged_card = it->workspace;
                auto &ws = ws_it->second;
                ws.card_elevated = true;
                state->card_drag_start_x = root->mouse_initial_x - ws.card_drag_x.value;
                state->card_drag_start_y = root->mouse_initial_y - ws.card_drag_y.value;
                ws.card_drag_x.value = root->mouse_current_x - state->card_drag_start_x;
                ws.card_drag_y.value = root->mouse_current_y - state->card_drag_start_y;
                ws.card_drag_x.velocity = 0;
                ws.card_drag_y.velocity = 0;
                state->needs_full_damage = true;
                damage_monitor_entire(monitor);
                break;
            }
        }
    };
    over->when_drag = [monitor](Container *root, Container *c) {
        auto state = monitor_state(monitor);
        if (!state)
            return;
        if (state->dragged_card != -1 && state->workspaces.contains(state->dragged_card)) {
            auto &ws = state->workspaces.at(state->dragged_card);
            const double mx = root->mouse_current_x;
            const double my = root->mouse_current_y;
            ws.card_drag_x.value = mx - state->card_drag_start_x;
            ws.card_drag_y.value = my - state->card_drag_start_y;

            int target_wid = -1;
            for (auto wid : state->order) {
                if (wid == state->dragged_card || wid == teaser_workspace)
                    continue;
                auto other_it = state->workspaces.find(wid);
                if (other_it == state->workspaces.end() || !other_it->second.grid_placed)
                    continue;
                const auto &gs = other_it->second.grid_slot;
                const Bounds target_cell(gs.x.target, gs.y.target, gs.w.target, gs.h.target);
                if (bounds_contains(target_cell, mx, my)) {
                    target_wid = wid;
                    break;
                }
            }
            if (target_wid != -1 && !state->card_swap_pending) {
                state->card_swap_pending = true;
                const int src_wid = state->dragged_card;
                const auto generation = lifecycle;
                later_immediate([monitor, src_wid, target_wid, generation](Timer *) {
                    auto cur = monitor_state(monitor);
                    if (!running || generation != lifecycle || !cur)
                        return;
                    cur->card_swap_pending = false;
                    if (cur->dragged_card != src_wid || !cur->workspaces.contains(src_wid) || !cur->workspaces.contains(target_wid))
                        return;
                    const double old_x = cur->workspaces.at(src_wid).grid_slot.x.value;
                    const double old_y = cur->workspaces.at(src_wid).grid_slot.y.value;
                    const int new_wid = swap_workspaces_by_id(monitor, src_wid, target_wid);
                    cur->dragged_card = new_wid;
                    update_scene();
                    cur = monitor_state(monitor);
                    if (!cur)
                        return;
                    snap_workspace_positions(*cur);
                    if (cur->workspaces.contains(new_wid)) {
                        auto &moved = cur->workspaces.at(new_wid);
                        const Bounds nt(moved.grid_slot.x.target, moved.grid_slot.y.target,
                                        moved.grid_slot.w.target, moved.grid_slot.h.target);
                        moved.grid_slot.reset(nt);
                        cur->card_drag_start_x += nt.x - old_x;
                        cur->card_drag_start_y += nt.y - old_y;
                        moved.card_drag_x.value = actual_root->mouse_current_x - cur->card_drag_start_x;
                        moved.card_drag_y.value = actual_root->mouse_current_y - cur->card_drag_start_y;
                        moved.card_elevated = true;
                    }
                    cur->needs_full_damage = true;
                    damage_monitor_entire(monitor);
                });
            }
            damage_monitor_entire(monitor);
            return;
        }
        if (auto thumbnail = dragged_thumbnail(*state)) {
            if (thumbnail->has_last_drawn)
                damage_logical_box(thumbnail->last_drawn);
            thumbnail->drag_x.value = root->mouse_current_x - state->drag_start_x;
            thumbnail->drag_y.value = root->mouse_current_y - state->drag_start_y;
            const auto mb = bounds_monitor(monitor);
            const float progress = std::clamp(openess, 0.0f, 1.0f);
            const float grid_progress = std::clamp(grid_openess, 0.0f, 1.0f);
            const double pitch = mb.w * (1.0 - .16 * progress);
            const auto &workspace = state->workspaces.at(state->dragged_workspace);
            float alpha = 1.0f;
            const auto drawn = compute_thumbnail_bounds(monitor, mb, workspace, *thumbnail, progress, grid_progress, pitch, false, alpha, state->dragged).intersection(mb);
            damage_logical_box(drawn);
            thumbnail->last_drawn = drawn;
            thumbnail->has_last_drawn = true;
            thumbnail->last_opacity = alpha;
        }
    };
    over->when_drag_end = [monitor](Container *root, Container *c) {
        auto state = monitor_state(monitor);
        if (!state)
            return;
        if (state->dragged_card != -1) {
            if (state->workspaces.contains(state->dragged_card)) {
                auto &ws = state->workspaces.at(state->dragged_card);
                ws.card_drag_x.target = 0;
                ws.card_drag_y.target = 0;
            }
            state->dragged_card = -1;
            state->needs_full_damage = true;
            update_scene();
            return;
        }
        if (auto thumbnail = dragged_thumbnail(*state)) {
            thumbnail->drag_x.target = 0;
            thumbnail->drag_y.target = 0;
            if (thumbnail->has_last_drawn)
                damage_logical_box(thumbnail->last_drawn);
            if (drop_on_workspace(state->dragged, root->mouse_current_x, root->mouse_current_y)) {
                thumbnail->slot.reset({thumbnail->slot.x.target, thumbnail->slot.y.target,
                                       thumbnail->slot.w.target, thumbnail->slot.h.target});
                thumbnail->peek_left_slot.reset({thumbnail->peek_left_slot.x.target, thumbnail->peek_left_slot.y.target,
                                                 thumbnail->peek_left_slot.w.target, thumbnail->peek_left_slot.h.target});
                thumbnail->peek_right_slot.reset({thumbnail->peek_right_slot.x.target, thumbnail->peek_right_slot.y.target,
                                                  thumbnail->peek_right_slot.w.target, thumbnail->peek_right_slot.h.target});
                thumbnail->drag_x.reset(0);
                thumbnail->drag_y.reset(0);
                thumbnail->elevated_order = 0;
            }
        }
        drag_workspace_switcher::end_drag(state->dragged);
        state->dragged = -1;
        state->dragged_workspace = -1;
        update_scene();
    };
    over->when_clicked = [monitor](Container *root, Container *c) {
        auto state = monitor_state(monitor);
        if (!state)
            return;
        if (clear_monitor_hover(*state, true))
            wake_hover_animation(monitor);
        const auto x = root->mouse_current_x;
        const auto y = root->mouse_current_y;
        for (const auto &btn : state->grid_button_options) {
            if (!bounds_contains(btn.b, x, y))
                continue;
            if (c->state.mouse_button_pressed == BTN_LEFT) {
                const int wid = btn.workspace;
                const int delta = btn.delta;
                const auto generation = lifecycle;
                later_immediate([monitor, wid, delta, generation](Timer *) {
                    if (running && generation == lifecycle)
                        shift_workspace(monitor, wid, delta);
                });
            }
            return;
        }
        const bool in_grid = grid_openess > 0.5f;
        if (in_grid) {
            for (auto it = state->window_options.rbegin(); it != state->window_options.rend(); ++it) {
                if (!bounds_contains(it->b, x, y) || !get_cid_container(it->cid))
                    continue;
                if (c->state.mouse_button_pressed == BTN_LEFT) {
                    const int wid = it->workspace;
                    const int cid = it->cid;
                    if (wid != state->active) {
                        hypriso->move_to_workspace_id(wid);
                        update_scene();
                        if (auto cur = monitor_state(monitor))
                            snap_workspace_positions(*cur);
                    }
                    focus_and_refresh_window(cid);
                    const auto generation = lifecycle;
                    later_immediate([generation](Timer *) {
                        if (running && generation == lifecycle)
                            overview::close();
                    });
                } else if (c->state.mouse_button_pressed == BTN_RIGHT) {
                    titlebar::titlebar_right_click(it->cid);
                } else if (c->state.mouse_button_pressed == BTN_MIDDLE) {
                    close_window(it->cid);
                }
                return;
            }
            for (auto it = state->workspace_options.rbegin(); it != state->workspace_options.rend(); ++it) {
                if (!bounds_contains(it->b, x, y))
                    continue;
                if (c->state.mouse_button_pressed == BTN_LEFT) {
                    const int workspace = it->workspace;
                    const auto generation = lifecycle;
                    later_immediate([monitor, workspace, generation](Timer *) {
                        auto state = monitor_state(monitor);
                        if (!running || generation != lifecycle || !state || !state->workspaces.contains(workspace))
                            return;
                        if (workspace == teaser_workspace)
                            hypriso->move_to_workspace(reserve_teaser_workspace(monitor), false);
                        else if (workspace != state->active)
                            hypriso->move_to_workspace_id(workspace);
                        update_scene();
                        if (auto cur = monitor_state(monitor))
                            snap_workspace_positions(*cur);
                        if (workspace == teaser_workspace)
                            overview::close();
                        else
                            overview::close_grid();
                    });
                }
                return;
            }
            if (c->state.mouse_button_pressed == BTN_LEFT) {
                const auto generation = lifecycle;
                later_immediate([generation](Timer *) {
                    if (running && generation == lifecycle)
                        overview::close_grid();
                });
            }
            return;
        }
        // A thumbnail in a peek selects that desktop, just like its wallpaper.
        for (auto it = state->workspace_options.rbegin(); it != state->workspace_options.rend(); ++it) {
            if (it->workspace == state->active || !bounds_contains(it->b, x, y))
                continue;
            if (c->state.mouse_button_pressed == BTN_LEFT) {
                const int workspace = it->workspace;
                const auto generation = lifecycle;
                later_immediate([monitor, workspace, generation](Timer *) {
                    auto state = monitor_state(monitor);
                    if (!running || generation != lifecycle || !state || !state->workspaces.contains(workspace))
                        return;
                    if (workspace == teaser_workspace)
                        hypriso->move_to_workspace(reserve_teaser_workspace(monitor), false);
                    else
                        hypriso->move_to_workspace_id(workspace);
                    update_scene();
                });
            }
            return;
        }
        for (auto it = state->window_options.rbegin(); it != state->window_options.rend(); ++it) {
            if (it->workspace != state->active || !bounds_contains(it->b, x, y) || !get_cid_container(it->cid))
                continue;
            if (c->state.mouse_button_pressed == BTN_LEFT) {
                focus_and_refresh_window(it->cid);
            } else if (c->state.mouse_button_pressed == BTN_RIGHT) {
                titlebar::titlebar_right_click(it->cid);
            } else if (c->state.mouse_button_pressed == BTN_MIDDLE) {
                close_window(it->cid);
            }
            break;
        }
        if (c->state.mouse_button_pressed == BTN_LEFT) {
            const auto generation = lifecycle;
            later_immediate([generation](Timer *) {
                if (running && generation == lifecycle)
                    overview::close();
            });
        }
    };
}

static bool any_monitor_workspace_gesture() {
    TRACY_ZONE;
    if (!scene)
        return false;
    for (const auto &[mid, monitor] : scene->monitors) {
        if (monitor.workspace_gesture)
            return true;
    }
    return false;
}

static bool any_monitor_fullscreen() {
    TRACY_ZONE;
    for (auto m : actual_monitors) {
        const int mid = *datum<int>(m, "cid");
        const int active_ws = hypriso->get_active_workspace_id(mid);
        for (auto c : actual_root->children) {
            if (c->custom_type != (int) TYPE::CLIENT)
                continue;
            const int cid = *datum<int>(c, "cid");
            if (get_monitor(cid) == mid &&
                hypriso->get_active_workspace_id_client(cid) == active_ws &&
                hypriso->is_mapped(cid) && !hypriso->is_hidden(cid) &&
                hypriso->is_fullscreen(cid))
                return true;
        }
    }
    return false;
}

static void damage_window_thumbnail(int cid) {
    TRACY_ZONE;
    if (!scene)
        return;
    for (const auto &[mid, monitor] : scene->monitors) {
        for (const auto &[wid, workspace] : monitor.workspaces) {
            auto it = workspace.thumbnails.find(cid);
            if (it != workspace.thumbnails.end()) {
                if (it->second.has_last_drawn && !it->second.last_drawn.empty())
                    damage_logical_box(it->second.last_drawn);
                return;
            }
        }
    }
}

static void focus_and_refresh_window(int cid) {
    TRACY_ZONE;
    const int prev_active = hypriso->active_window();
    hypriso->bring_to_front(cid, true);
    hypriso->set_hidden(cid, false, false);
    hypriso->settle_focus_decorations(cid);
    const long now = get_current_time_in_ms();
    if (hypriso->screenshot_deco(cid)) {
        preloaded_captures[cid] = now;
        if (scene)
            scene->captures.windows[cid] = now;
        damage_window_thumbnail(cid);
    }
    if (prev_active != -1 && prev_active != cid && get_cid_container(prev_active)) {
        hypriso->settle_focus_decorations(prev_active);
        if (hypriso->screenshot_deco(prev_active)) {
            preloaded_captures[prev_active] = now;
            if (scene)
                scene->captures.windows[prev_active] = now;
            damage_window_thumbnail(prev_active);
        }
    }
}

static void damage_monitor_wallpapers(int mid) {
    TRACY_ZONE;
    if (!scene)
        return;
    auto it = scene->monitors.find(mid);
    if (it == scene->monitors.end())
        return;
    const auto mb = bounds_monitor(mid);
    const float progress = std::clamp(openess, 0.0f, 1.0f);
    const float grid_progress = std::clamp(grid_openess, 0.0f, 1.0f);
    const double pitch = mb.w * (1.0 - .16 * progress);
    for (auto wid : visible_workspace_order(it->second)) {
        auto ws = it->second.workspaces.find(wid);
        if (ws == it->second.workspaces.end())
            continue;
        const auto visible = effective_workspace_card_bounds(mb, ws->second, progress, grid_progress, pitch, false).intersection(mb);
        if (!visible.empty())
            damage_logical_box(visible, 2.0);
    }
}

static bool monitor_exists_in_actual(int mid) {
    TRACY_ZONE;
    for (auto m : actual_monitors) {
        if (*datum<int>(m, "cid") == mid)
            return true;
    }
    return false;
}

static void start_wallpaper_fade_capture(int mid) {
    TRACY_ZONE;
    if (!running || !initialized || !scene || wallpaper_fade_active.contains(mid))
        return;
    auto fade_it = wallpaper_fade_until.find(mid);
    if (fade_it == wallpaper_fade_until.end())
        return;
    wallpaper_fade_active.insert(mid);
    const auto generation = lifecycle;
    const float base_ms = 1000.0f / std::max(1.0f, hypriso->fps(mid));
    later(base_ms, [mid, generation](Timer *t) {
        const bool alive = running && generation == lifecycle && initialized && scene && monitor_exists_in_actual(mid);
        if (!alive) {
            wallpaper_fade_active.erase(mid);
            t->keep_running = false;
            return;
        }
        const long now = get_current_time_in_ms();
        hypriso->screenshot_wallpaper(mid);
        scene->wallpaper_captures[mid] = now;
        damage_monitor_entire(mid);
        auto it = wallpaper_fade_until.find(mid);
        if (it == wallpaper_fade_until.end() || now >= it->second) {
            if (it != wallpaper_fade_until.end())
                wallpaper_fade_until.erase(it);
            if (hypriso->has_wallpaper_thumbnail(mid))
                dirty_wallpapers.erase(mid);
            wallpaper_fade_active.erase(mid);
            t->keep_running = false;
            return;
        }
        const float frame_ms = 1000.0f / std::max(1.0f, hypriso->fps(mid));
        t->delay = std::max(frame_ms, static_cast<float>(max_monitor_render_ms() * 0.85));
        t->keep_running = true;
    });
}

static long screenshots(bool initial = false) {
    if (!scene)
        return fast_capture_ms;
#ifdef TRACY_ENABLE
    ZoneScopedN("Overview screenshot batch");
#endif
    const auto active_workspaces = thumbnail_capture::active_workspaces();
    thumbnail_capture::Batch batch(scene->captures, max_monitor_render_ms(), min_monitor_frame_budget_ms(),
                                   initial, fast_capture_ms, active_workspaces);
    const long effective_wall_ms = batch.scaled_interval(wallpaper_capture_ms, max_wallpaper_capture_ms);
    const bool busy_motion = animating || grid_animating || vertical_gesture_active || any_monitor_workspace_gesture();
    if (busy_motion && !initial) {
        batch.fast_ms = std::max(batch.fast_ms, 80L);
        batch.slow_ms = std::max(batch.slow_ms, 500L);
    }

    // Use the rendered hit boxes, including peek and returning thumbnails,
    // rather than the original desktop window bounds.
    int hovered = -1;
    const auto cursor_monitor = scene->monitors.find(hypriso->monitor_from_cursor());
    if (cursor_monitor != scene->monitors.end()) {
        const auto &options = cursor_monitor->second.window_options;
        for (auto it = options.rbegin(); it != options.rend(); ++it) {
            if (bounds_contains(it->b, actual_root->mouse_current_x, actual_root->mouse_current_y)) {
                hovered = it->cid;
                break;
            }
        }
    }

    // Track which (monitor, workspace) pairs are currently visible on screen.
    const float progress = std::clamp(openess, 0.0f, 1.0f);
    const float grid_progress = std::clamp(grid_openess, 0.0f, 1.0f);
    std::map<std::pair<int, int>, bool> visible_spaces;
    for (const auto &[mid, mon] : scene->monitors) {
        const auto mb = bounds_monitor(mid);
        const double pitch = mb.w * (1.0 - .16 * progress);
        for (auto wid : visible_workspace_order(mon)) {
            auto ws_it = mon.workspaces.find(wid);
            if (ws_it == mon.workspaces.end())
                continue;
            if (!effective_workspace_card_bounds(mb, ws_it->second, progress, grid_progress, pitch, false).intersection(mb).empty())
                visible_spaces[{mid, wid}] = true;
        }
    }

    for (int i = (int) actual_root->children.size() - 1; i >= 0; i--) {
        auto c = actual_root->children[i];
        if (c->custom_type != (int) TYPE::CLIENT)
            continue;
        const int cid = *datum<int>(c, "cid");
        if (is_slept(cid))
            continue;
        const int mid = get_monitor(cid);
        const int wid = hypriso->get_active_workspace_id_client(cid);
        const bool missing = !hypriso->has_deco_thumbnail(cid);
        const bool visible = visible_spaces.contains({mid, wid}) ||
            (scene->monitors.contains(mid) && scene->monitors.at(mid).dragged == cid);
        if (!visible && !missing)
            continue;
        const bool on_active = active_workspaces.contains(mid) && wid == active_workspaces.at(mid);
        if (initial && !missing && !on_active)
            continue;
        const auto pre = preloaded_captures.find(cid);
        batch.add(cid, cid == hovered, {}, missing, hypriso->is_deco_dirty(cid), !initial && on_active,
                  pre == preloaded_captures.end() ? 0 : pre->second);
    }

    for (const auto &candidate : batch.ordered_candidates()) {
        if (batch.defer_capture(candidate.tier == 0 || batch.is_primary(candidate.cid)))
            break;
        hypriso->screenshot_deco(candidate.cid);
        const long timestamp = get_current_time_in_ms();
        batch.record(candidate.cid, timestamp);
        preloaded_captures[candidate.cid] = timestamp;
        if (!initial)
            damage_window_thumbnail(candidate.cid);
    }

    for (auto m : actual_monitors) {
        const int mid = *datum<int>(m, "cid");
        if (!initial && wallpaper_fade_active.contains(mid))
            continue;
        auto fade_it = wallpaper_fade_until.find(mid);
        const bool fading_wall = fade_it != wallpaper_fade_until.end() && batch.now < fade_it->second;
        if (fade_it != wallpaper_fade_until.end() && !fading_wall) {
            wallpaper_fade_until.erase(fade_it);
            dirty_wallpapers.insert(mid);
        }
        const bool missing_wall = !hypriso->has_wallpaper_thumbnail(mid) || dirty_wallpapers.contains(mid) || fading_wall || (initial && !set->draw_wallpaper);
        if (!missing_wall && (initial || busy_motion))
            continue;
        const auto previous = scene->wallpaper_captures.find(mid);
        if (!missing_wall && previous != scene->wallpaper_captures.end() && batch.now - previous->second < effective_wall_ms)
            continue;
        if (batch.defer_capture(missing_wall))
            break;
        hypriso->screenshot_wallpaper(mid);
        if (!fading_wall && hypriso->has_wallpaper_thumbnail(mid))
            dirty_wallpapers.erase(mid);
        scene->wallpaper_captures[mid] = get_current_time_in_ms();
        if (!initial)
            damage_monitor_wallpapers(mid);
    }
    std::erase_if(scene->wallpaper_captures, [&active_workspaces](const auto &entry) { return !active_workspaces.contains(entry.first); });

    return batch.finish();
}

static void set_input_bypass(bool bypass) {
    TRACY_ZONE;
    if (hypriso->input_bypass_whitelist == bypass)
        return;
    hypriso->input_bypass_whitelist = bypass;
    hypriso->simulateMouseMovement();
}

static void hold_overview_open() {
    drag_workspace_switcher::open();
    // drag_workspace_switcher::force_hold_open(true);
    set_input_bypass(false);
}

static bool initialize_overview(int monitor) {
    TRACY_ZONE;
    if (running) {
        if (initialized)
            hold_overview_open();
        return true;
    }
    // Reserve ownership before deferred rendering setup can run.
    running = true;
    overview_monitor = monitor;
    scene = std::make_unique<OverviewScene>();
    scene->taking_desktop = show_desktop::is_opened();
    if (scene->taking_desktop)
        minimize_gesture_count++;
    const auto generation = ++lifecycle;
    later_immediate([monitor, generation](Timer *) {
        if (!running || generation != lifecycle)
            return;
        // Finish snap assist before taking ownership of its shared render filter.
        snap_assist::instant_close();
        const bool taking_desktop = scene->taking_desktop;
        const auto scalar = std::clamp(show_desktop::get_scalar(), 0.0f, 1.0f);
        if (taking_desktop) {
            // Cancel desktop rendering and capture timers before taking any
            // overview screenshots, retaining the compositor's render filter.
            show_desktop::stop();
            hypriso->whitelist_on = true;
            scene->taking_desktop = false;
        }
        update_scene();
        screenshots(true);
        if (taking_desktop) {
            for (const auto &[mid, state] : scene->monitors) {
                const auto mb = bounds_monitor(mid);
                const auto locations = dock::try_get_locations(hypriso->monitor_name(mid));
                for (const auto &[wid, workspace] : state.workspaces) {
                    if (wid != hypriso->get_active_workspace_id(mid))
                        continue;
                    for (const auto &[cid, thumbnail] : workspace.thumbnails) {
                        if (hypriso->is_hidden(cid) || is_slept(cid))
                            continue;
                        const auto location = locations.find(cid);
                        // A busy dock falls back to its bottom-center area.
                        auto origin = location != locations.end() ? location->second : Bounds((mb.w - 100) * .5, 0, 100, 100);
                        origin.x += mb.x;
                        origin.y = mb.bottom();
                        const auto &natural = thumbnail.natural;
                        const auto aspect = natural.w / std::max(1.0, natural.h);
                        if (aspect > origin.w / std::max(1.0, origin.h)) {
                            const auto height = origin.w / aspect;
                            origin.y += (origin.h - height) * .5;
                            origin.h = height;
                        } else {
                            const auto width = origin.h * aspect;
                            origin.x += (origin.w - width) * .5;
                            origin.w = width;
                        }
                        scene->desktop_origins[cid] = lerp(natural, origin, scalar);
                    }
                }
            }
        }
        hypriso->render_whitelist.clear();
        hypriso->whitelist_on = true;
        initialized = true;
        const long now = get_current_time_in_ms();
        for (const auto &[mid, until] : wallpaper_fade_until) {
            if (now < until)
                start_wallpaper_fade_capture(mid);
        }
        // No window is focused in overview, even a fullscreen game hiding its cursor.
        set_input_takeover("overview", true);
        hold_overview_open();
        damage_all_monitors();
    });

    later(idle_scene_update_ms, [generation](Timer *t) {
        t->keep_running = running && generation == lifecycle;
        if (!t->keep_running || !initialized)
            return;
        // Active motion is driven in RENDER_PRE; this fallback only picks up
        // external window changes while overview is sitting completely idle.
        if (animating || grid_animating || last_scene_moving || vertical_gesture_active)
            return;
        last_scene_moving = update_scene();
        if (last_scene_moving)
            damage_all_monitors();
    });
    const long initial_capture_delay = std::clamp(std::lround(min_monitor_frame_budget_ms()), 4L, fast_capture_ms);
    later(initial_capture_delay, [generation](Timer *t) {
        t->keep_running = running && generation == lifecycle;
        if (t->keep_running && initialized)
            t->delay = static_cast<float>(screenshots(false));
    });
    return true;
}

void overview_actual_close() {
    TRACY_ZONE;
    const bool was_initialized = initialized;
    // A thumbnail grabbed while overview was closing becomes a real window
    // drag once the overview is gone, instead of being dropped mid-drag.
    int handoff = -1;
    double handoff_dx = 0;
    double handoff_dy = 0;
    if (scene) {
        for (auto &[mid, monitor] : scene->monitors) {
            if (monitor.dragged_card != -1) {
                if (monitor.workspaces.contains(monitor.dragged_card)) {
                    auto &ws = monitor.workspaces.at(monitor.dragged_card);
                    ws.card_drag_x.target = 0;
                    ws.card_drag_y.target = 0;
                }
                monitor.dragged_card = -1;
            }
            if (monitor.dragged == -1)
                continue;
            auto thumbnail = dragged_thumbnail(monitor);
            if (!thumbnail || hypriso->get_client_workspace_id(monitor.dragged) != hypriso->get_active_workspace_id(mid))
                continue;
            handoff = monitor.dragged;
            handoff_dx = thumbnail->drag_x.value;
            handoff_dy = thumbnail->drag_y.value;
            break;
        }
    }
    lifecycle++;
    animation_generation++;
    animating = false;
    openess_anim.active = false;
    grid_animation_generation++;
    grid_animating = false;
    grid_anim.active = false;
    vertical_gesture_active = false;
    last_scene_moving = false;
    grid_animation_target = 0.0f;
    grid_openess = 0.0f;
    initialized = false;
    openess = 0.0;
    running = false;
    wallpaper_fade_active.clear();
    drag_workspace_switcher::close();
    if (scene && scene->taking_desktop)
        show_desktop::stop();
    scene.reset();

    auto m = actual_root;
    for (int i = m->children.size() - 1; i >= 0; i--) {
        auto c = m->children[i];
        if (c->custom_type == (int) TYPE::OVERVIEW) {
            delete c;
            m->children.erase(m->children.begin() + i);
        }
    }
    if (was_initialized) {
        // A workspace swipe can finish on the same event that closes overview.
        // Settle both incoming and outgoing workspaces before revealing live windows.
        hypriso->finish_workspace_animations();
        if (!screenshot_tool::is_open() || screenshot_tool::is_picking_window())
            hypriso->whitelist_on = false;
        hypriso->input_bypass_whitelist = false;
        hypriso->simulateMouseMovement();
    }
    set_input_takeover("overview", false);
    if (handoff != -1 && get_cid_container(handoff) && hypriso->is_mapped(handoff) && !drag::dragging()) {
        if (hypriso->is_hidden(handoff))
            hypriso->set_hidden(handoff, false, false);
        // At zero openness the thumbnail sits on the window's natural bounds,
        // so its drag offset is where the window has visually been carried to.
        if (hypriso->is_floating(handoff)) {
            auto b = bounds_client(handoff);
            b.x += handoff_dx;
            b.y += handoff_dy;
            hypriso->move_resize(handoff, b);
        }
        drag::begin(handoff);
        hypriso->bring_to_front(handoff);
    }
    damage_all();
    request_refresh();
}

static bool workspace_positions_settled() {
    TRACY_ZONE;
    if (!scene)
        return true;
    for (const auto &[mid, monitor] : scene->monitors) {
        for (const auto &[wid, workspace] : monitor.workspaces) {
            if (!workspace.retiring &&
                (workspace.position.value != workspace.position.target || workspace.position.velocity != 0))
                return false;
        }
    }
    return true;
}

static void animate_overview(float target, float velocity, SpringParams params, bool gesture_release = false) {
    TRACY_ZONE;
    animation_generation++;
    animating = false;
    openess_anim.active = false;
    if (openess == target && (target != 0.0f || workspace_positions_settled())) {
        if (target == 0.0f)
            overview_actual_close();
        return;
    }

    animating = true;
    animation_target = target;
    if (target == 0.0f) {
        grid_animation_generation++;
        grid_animating = false;
        grid_anim.active = false;
    }
    openess_anim.active = true;
    openess_anim.start = std::chrono::steady_clock::now();
    openess_anim.from = openess;
    openess_anim.from_grid = grid_openess;
    openess_anim.from_origin_weight = scene ? scene->desktop_origin_weight : 1.0f;
    openess_anim.target = target;
    openess_anim.velocity = velocity;
    openess_anim.params = params;
    openess_anim.gesture_release = gesture_release;
    damage_all_monitors();
    request_refresh();
}

static void animate_grid(float target, float velocity, SpringParams params, bool gesture_release = false) {
    TRACY_ZONE;
    grid_animation_generation++;
    grid_animating = false;
    grid_anim.active = false;
    if (!running)
        return;
    if (grid_openess == target)
        return;

    grid_animating = true;
    grid_animation_target = target;
    grid_anim.active = true;
    grid_anim.start = std::chrono::steady_clock::now();
    grid_anim.from = grid_openess;
    grid_anim.target = target;
    grid_anim.velocity = velocity;
    grid_anim.params = params;
    grid_anim.gesture_release = gesture_release;
    damage_all_monitors();
    request_refresh();
}

bool overview::needs_frame(int monitor) {
    (void) monitor;
    if (!running || !initialized || hypriso->rendering_snapshot())
        return false;
    return animating || grid_animating || last_scene_moving;
}

void overview::advance_frame(int monitor) {
    (void) monitor;
    if (!running || !initialized || hypriso->rendering_snapshot())
        return;
    TRACY_ZONE;
    const auto now = std::chrono::steady_clock::now();
    bool visual_changed = false;

    if (openess_anim.active) {
        const double elapsed = std::chrono::duration<double>(now - openess_anim.start).count();
        const auto state = springEvaluate(elapsed, openess_anim.from, openess_anim.target, openess_anim.velocity, openess_anim.params);
        const bool finished = std::abs(state.value - openess_anim.target) <= .001 &&
            std::abs(state.velocity) <= (openess_anim.gesture_release ? .02 : .001);
        openess = finished ? openess_anim.target : std::clamp(static_cast<float>(state.value), 0.0f, 1.0f);
        // An interrupted entrance must still close onto the desktop.
        if (openess_anim.target == 0.0f && openess_anim.from > 0.0f && scene) {
            const float ratio = std::clamp(openess / openess_anim.from, 0.0f, 1.0f);
            scene->desktop_origin_weight = openess_anim.from_origin_weight * ratio;
            if (openess_anim.from_grid > 0.0f)
                grid_openess = openess_anim.from_grid * ratio;
        }
        if (openess >= 1.0f && scene)
            scene->desktop_origins.clear();
        if (openess_anim.target == 0.0f && openess < .3f)
            set_input_bypass(true);
        visual_changed = true;

        // Zero openness only finishes the vertical motion. Keep rendering the
        // workspace springs until the selected desktop reaches its final position.
        if (finished && (openess_anim.target != 0.0f || workspace_positions_settled())) {
            const float target = openess_anim.target;
            animating = false;
            openess_anim.active = false;
            if (target == 0.0f) {
                overview_actual_close();
                return;
            }
        }
    }

    if (grid_anim.active) {
        const double elapsed = std::chrono::duration<double>(now - grid_anim.start).count();
        const auto state = springEvaluate(elapsed, grid_anim.from, grid_anim.target, grid_anim.velocity, grid_anim.params);
        const bool finished = std::abs(state.value - grid_anim.target) <= .001 &&
            std::abs(state.velocity) <= (grid_anim.gesture_release ? .02 : .001);
        grid_openess = finished ? grid_anim.target : std::clamp(static_cast<float>(state.value), 0.0f, 1.0f);
        visual_changed = true;
        if (finished) {
            grid_animating = false;
            grid_anim.active = false;
        }
    }

    last_scene_moving = update_scene();
    if (visual_changed || last_scene_moving)
        damage_all_monitors();
}

void overview::open(int monitor) {
    TRACY_ZONE;
    if (!initialize_overview(monitor))
        return;
    if (!animating || animation_target != 1.0f)
        animate_overview(1.0f, 0.0f, {overview_open_time_ms / 2000.0, .97});
}

void overview::open_grid(int monitor) {
    TRACY_ZONE;
    if (!initialize_overview(monitor))
        return;
    if (openess < 1.0f && (!animating || animation_target != 1.0f))
        animate_overview(1.0f, 0.0f, {overview_open_time_ms / 2000.0, .97});
    if (!grid_animating || grid_animation_target != 1.0f)
        animate_grid(1.0f, 0.0f, {overview_open_time_ms / 2000.0, .97});
}

void overview::close_grid() {
    if (!running || (grid_animating && grid_animation_target == 0.0f))
        return;
    animate_grid(0.0f, 0.0f, {overview_close_response, 1.0});
}

void overview::close(bool focus) {
    TRACY_ZONE;
    if (!running || (animating && animation_target == 0.0f))
        return;
    int dragged = -1;
    if (scene) {
        for (auto &[mid, monitor] : scene->monitors) {
            clear_monitor_hover(monitor, true);
            // Released thumbnails must return to desktop stacking when closing;
            // only the active drag is selected and kept above other windows.
            for (auto &[wid, workspace] : monitor.workspaces) {
                for (auto &[cid, thumbnail] : workspace.thumbnails) {
                    if (!focus || cid != monitor.dragged)
                        thumbnail.elevated_order = 0;
                }
            }
            if (monitor.dragged_card != -1) {
                if (monitor.workspaces.contains(monitor.dragged_card)) {
                    auto &ws = monitor.workspaces.at(monitor.dragged_card);
                    ws.card_drag_x.target = 0;
                    ws.card_drag_y.target = 0;
                }
                monitor.dragged_card = -1;
            }
            if (monitor.dragged == -1)
                continue;
            if (get_cid_container(monitor.dragged))
                dragged = monitor.dragged;
            // Release in place without dropping onto the workspace under the
            // pointer. The return springs carry the thumbnail home as we close.
            if (auto thumbnail = dragged_thumbnail(monitor)) {
                thumbnail->drag_x.target = 0;
                thumbnail->drag_y.target = 0;
            }
            drag_workspace_switcher::end_drag(monitor.dragged);
            monitor.dragged = -1;
            monitor.dragged_workspace = -1;
            for (auto c : actual_root->children) {
                if (c->custom_type == (int) TYPE::OVERVIEW && *datum<int>(c, "overview_monitor") == mid)
                    c->state.reset();
            }
        }
    }
    if (initialized)
        set_input_bypass(true);
    if (focus && dragged != -1) {
        focus_and_refresh_window(dragged);
    }
    animate_overview(0.0f, 0.0f, {overview_close_response, 1.0});
}

void overview::begin_gesture(int monitor) {
    TRACY_ZONE;
    if (!initialize_overview(monitor))
        return;
    animation_generation++;
    animating = false;
    openess_anim.active = false;
    vertical_gesture_active = true;
    openess = std::clamp(openess, 0.0f, 1.0f);
    damage_all_monitors();
}

void overview::end_gesture(float release_velocity, float y_offset) {
    TRACY_ZONE;
    vertical_gesture_active = false;
    if (!running)
        return;
    if (openess < .01f && release_velocity >= 0.0f) {
        animate_overview(0.0f, 0.0f, {overview_gesture_close_response, 1.0}, true);
    } else if (openess > .99f && release_velocity <= 0.0f && y_offset < desktop_gesture::intent_offset) {
        overwrite_openess(1.0f);
    } else {
        auto release = desktop_gesture::release(-release_velocity, -y_offset, openess);
        const double response = release.target == 0.0f ? overview_gesture_close_response : overview_gesture_open_response;
        animate_overview(release.target, release.velocity, {response, 1.0}, true);
    }
}

void overview::instant_close() {
    if (running)
        overview_actual_close();
}

void overview::click(int id, int button, int state, float x, float y) {

}

void overview::overwrite_openess(float a) {
    TRACY_ZONE;
    if (!running)
        return;
    animation_generation++;
    animating = false;
    openess_anim.active = false;
    const float next = std::clamp(a, 0.0f, 1.0f);
    const bool changed = next != openess;
    openess = next;
    if (openess == 1.0f)
        scene->desktop_origins.clear();
    if (initialized)
        set_input_bypass(false);
    if (changed)
        damage_all_monitors();
}

void overview::begin_grid_gesture(int monitor) {
    TRACY_ZONE;
    if (!initialize_overview(monitor))
        return;
    grid_animation_generation++;
    grid_animating = false;
    grid_anim.active = false;
    vertical_gesture_active = true;
    grid_openess = std::clamp(grid_openess, 0.0f, 1.0f);
    damage_all_monitors();
}

void overview::end_grid_gesture(float release_velocity, float y_offset) {
    TRACY_ZONE;
    vertical_gesture_active = false;
    if (!running)
        return;
    if (grid_openess < .01f && release_velocity >= 0.0f) {
        animate_grid(0.0f, 0.0f, {overview_gesture_close_response, 1.0}, true);
    } else if (grid_openess > .99f && release_velocity <= 0.0f && y_offset < desktop_gesture::intent_offset) {
        overwrite_grid_openess(1.0f);
    } else {
        auto release = desktop_gesture::release(-release_velocity, -y_offset, grid_openess);
        const double response = release.target == 0.0f ? overview_gesture_close_response : overview_gesture_open_response;
        animate_grid(release.target, release.velocity, {response, 1.0}, true);
    }
}

void overview::overwrite_grid_openess(float a) {
    TRACY_ZONE;
    if (!running)
        return;
    grid_animation_generation++;
    grid_animating = false;
    grid_anim.active = false;
    const float next = std::clamp(a, 0.0f, 1.0f);
    const bool changed = next != grid_openess;
    grid_openess = next;
    if (initialized)
        set_input_bypass(false);
    if (changed)
        damage_all_monitors();
}

void overview::on_window_open(int cid) {
    TRACY_ZONE;
    later(250, [cid](Timer *) {
        if (running || show_desktop::is_opened() || !get_cid_container(cid))
            return;
        if (is_slept(cid) || !hypriso->is_mapped(cid) || hypriso->has_deco_thumbnail(cid))
            return;
        if (hypriso->screenshot_deco(cid))
            preloaded_captures[cid] = get_current_time_in_ms();
    });
}

void overview::on_monitor_open(int mid) {
    TRACY_ZONE;
    later(250, [mid](Timer *) {
        if (running || (hypriso->has_wallpaper_thumbnail(mid) && !dirty_wallpapers.contains(mid)))
            return;
        hypriso->screenshot_wallpaper(mid);
        if (hypriso->has_wallpaper_thumbnail(mid))
            dirty_wallpapers.erase(mid);
    });
}

void overview::on_wallpaper_changed(int mid, long transition_ms) {
    TRACY_ZONE;
    dirty_wallpapers.insert(mid);
    if (transition_ms > 0)
        wallpaper_fade_until[mid] = get_current_time_in_ms() + transition_ms + 50;
    later_immediate([mid](Timer *) {
        if (!monitor_exists_in_actual(mid)) {
            dirty_wallpapers.erase(mid);
            wallpaper_fade_until.erase(mid);
            wallpaper_fade_active.erase(mid);
            return;
        }
        const long now = get_current_time_in_ms();
        auto fade_it = wallpaper_fade_until.find(mid);
        const bool fading = fade_it != wallpaper_fade_until.end() && now < fade_it->second;
        if (running) {
            if (!initialized || !scene)
                return;
            hypriso->screenshot_wallpaper(mid);
            if (!fading && hypriso->has_wallpaper_thumbnail(mid))
                dirty_wallpapers.erase(mid);
            scene->wallpaper_captures[mid] = now;
            damage_monitor_entire(mid);
            if (fading)
                start_wallpaper_fade_capture(mid);
            return;
        }
        if (!dirty_wallpapers.contains(mid))
            return;
        if (show_desktop::is_opened() || drag::dragging() || screenshot_tool::is_open())
            return;
        hypriso->screenshot_wallpaper(mid);
        if (hypriso->has_wallpaper_thumbnail(mid))
            dirty_wallpapers.erase(mid);
    });
}

void overview::start_preloader() {
    TRACY_ZONE;
    if (preloader_started)
        return;
    preloader_started = true;
    later(preload_interval_ms, [](Timer *t) {
        t->keep_running = true;
        if (running || show_desktop::is_opened() || drag::dragging() || screenshot_tool::is_open())
            return;

        std::erase_if(preloaded_captures, [](const auto &entry) { return !get_cid_container(entry.first); });

        // Preload at most one missing or stale monitor wallpaper per tick.
        for (auto m : actual_monitors) {
            const int mid = *datum<int>(m, "cid");
            if (!hypriso->has_wallpaper_thumbnail(mid) || dirty_wallpapers.contains(mid)) {
                hypriso->screenshot_wallpaper(mid);
                if (hypriso->has_wallpaper_thumbnail(mid))
                    dirty_wallpapers.erase(mid);
                break;
            }
        }

        // Preload at most one window thumbnail per tick: missing thumbnails first,
        // otherwise keep one dirty window warm if no fullscreen app is active.
        std::vector<int> missing;
        std::vector<int> dirty;
        const long now = get_current_time_in_ms();
        const bool fullscreen = any_monitor_fullscreen();
        for (auto c : actual_root->children) {
            if (c->custom_type != (int) TYPE::CLIENT)
                continue;
            const int cid = *datum<int>(c, "cid");
            if (is_slept(cid) || !hypriso->is_mapped(cid))
                continue;
            if (!hypriso->has_deco_thumbnail(cid)) {
                missing.push_back(cid);
            } else if (!fullscreen && hypriso->is_deco_dirty(cid)) {
                auto it = preloaded_captures.find(cid);
                if (it == preloaded_captures.end() || now - it->second >= preload_refresh_ms)
                    dirty.push_back(cid);
            }
        }
        int target_cid = -1;
        if (!missing.empty()) {
            target_cid = missing.front();
        } else if (!dirty.empty()) {
            target_cid = dirty[preload_cursor % dirty.size()];
            preload_cursor++;
        }
        if (target_cid != -1 && hypriso->screenshot_deco(target_cid))
            preloaded_captures[target_cid] = get_current_time_in_ms();
    });
}

void overview::fake_paint(int id) {
    snapshot_workspace = id;
}

void overview::should_draw(bool state) {

}

void overview::should_force_paint(bool state) {
    painting_workspace_snapshot = state;
}

bool overview::is_showing() {
    return running;
}

bool overview::is_grid_open() {
    return running && (grid_openess > 0.0f || (grid_animating && grid_animation_target > 0.0f));
}

bool overview::is_grid_closing() {
    return running && grid_animating && grid_animation_target == 0.0f;
}

bool overview::suppresses_desktop_icons() {
    // Keep the live desktop visible until deferred overview setup completes.
    // Captures must still exclude icons so the cards can fade them separately.
    return initialized || hypriso->capturing_wallpaper();
}

bool overview::is_closing() {
    return running && animating && animation_target == 0.0f;
}

bool overview::thumbnail_target_bounds(int cid, Bounds &out) {
    TRACY_ZONE;
    if (!running || !scene)
        return false;
    const float progress = std::clamp(openess, 0.0f, 1.0f);
    const float grid_progress = std::clamp(grid_openess, 0.0f, 1.0f);
    for (const auto &[mid, monitor] : scene->monitors) {
        const auto mb = bounds_monitor(mid);
        const double pitch = mb.w * (1.0 - .16 * progress);
        for (const auto &[wid, workspace] : monitor.workspaces) {
            auto it = workspace.thumbnails.find(cid);
            if (it == workspace.thumbnails.end())
                continue;
            const auto &thumbnail = it->second;
            Bounds slot_target(thumbnail.slot.x.target, thumbnail.slot.y.target,
                               thumbnail.slot.w.target, thumbnail.slot.h.target);
            const double peek_weight = smoothstep(std::abs(workspace.position.value)) * (1.0 - grid_progress);
            const auto &peek_spring = workspace.position.value >= 0.0 ? thumbnail.peek_right_slot : thumbnail.peek_left_slot;
            Bounds peek_target(peek_spring.x.target, peek_spring.y.target,
                               peek_spring.w.target, peek_spring.h.target);
            const auto overview_target = peek_weight > 0.0 ? lerp(slot_target, peek_target, peek_weight) : slot_target;
            if (grid_progress > 0.0f && workspace.grid_placed) {
                auto base_card = mb;
                base_card.scale_from_center(0.8);
                const auto card = effective_workspace_card_bounds(mb, workspace, progress, grid_progress, pitch, false);
                out = map_rect(overview_target, base_card, card);
            } else {
                out = lerp(thumbnail.natural, overview_target, progress);
                out.x += workspace.position.value * pitch;
            }
            return out.w > 0 && out.h > 0;
        }
    }
    return false;
}

float overview::get_openess() {
    return openess;
}

float overview::get_grid_openess() {
    return grid_openess;
}
