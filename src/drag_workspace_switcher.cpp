#include "drag_workspace_switcher.h"
#include "tracy_helper.h"

#include "heart.h"
#include "container.h"
#include "titlebar.h"
#include "hypriso.h"
#include "overview.h"
#include "events.h"
#include "drag.h"

#include <algorithm>
#include <chrono>
#include <unordered_map>
#include <fcntl.h>
#include <unistd.h>

static bool switcher_showing = false;
static bool switcher_closing = false;
static bool hold_open = false;
static bool layout_dirty = false;
static bool workspace_thumbnails_ready = false;
static unsigned int switcher_generation = 0;
static unsigned int close_generation = 0;
static constexpr float active_thumbnail_refresh_ms = 16.0f;
static constexpr float inactive_thumbnail_refresh_ms = 500.0f;
static std::unordered_map<int, double> saved_scroll_offsets;

int target_monitor();

static Bounds thumbnail_clip_bounds(Container *c);

static void damage_bounds(Bounds b) {
    TRACY_ZONE;
    if (b.w <= 0 || b.h <= 0)
        return;
    b.grow(2); // Cover rounding at fractional scales.
    hypriso->damage_box(b);
}

static bool same_bounds(const Bounds &a, const Bounds &b) {
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

static void capture_switcher_workspace(int monitor, int workspace) {
#ifdef TRACY_ENABLE
    ZoneScopedN("Switcher workspace capture");
#endif
    hypriso->screenshot_space(monitor, workspace);
    if (monitor != target_monitor())
        return;
    for (auto panel : actual_root->children) {
        if (panel->custom_type != (int) TYPE::WORKSPACE_SWITCHER)
            continue;
        for (auto card : panel->children) {
            if (*datum<int>(card, "workspace") == workspace)
                damage_bounds(thumbnail_clip_bounds(card).intersection(bounds_monitor(monitor)));
        }
    }
}

static void capture_workspace_thumbnails() {
    TRACY_ZONE;
    if (workspace_thumbnails_ready || !switcher_showing)
        return;

    const auto monitor = target_monitor();
    if (monitor == -1)
        return;

    workspace_thumbnails_ready = true;
    for (auto id : hypriso->get_workspace_ids(monitor))
        capture_switcher_workspace(monitor, id);
    hypriso->screenshot_wallpaper(monitor);
}

static constexpr double drag_transition_ms = 120.0;
static constexpr long drag_hover_delay_ms = 150;
static unsigned int drag_generation = 0;
static int released_window = -1;
static struct {
    int monitor = -1;
    Bounds bounds;
    Bounds clip;
    float alpha = 1.0f;
} released_thumbnail;

static void set_released_window(int cid) {
    TRACY_ZONE;
    if (released_window == cid)
        return;
    released_window = cid;
    released_thumbnail = {};
    for (auto c : actual_root->children)
        if (c->custom_type == (int) TYPE::WORKSPACE_SWITCHER)
            damage_bounds(c->real_bounds);
}

static bool paint_switcher_at(int stage) {
    TRACY_ZONE;
    if (hypriso->rendering_snapshot())
        return false;
    const bool behind_windows = released_window != -1 && !overview::is_showing();
    return stage == (int)(behind_windows ? STAGE::RENDER_POST_WALLPAPER : STAGE::RENDER_PRE_CURSOR);
}
static struct {
    int cid = -1;
    bool from_overview = false;
    bool ready = false;
    Bounds source;
    Bounds last_preview;
    float alpha = 1.0f;
    float amount = 0.0f;
    float from = 0.0f;
    float target = 0.0f;
    long started = 0;
    long hover_started = -1;
    double fit_width = 0;
    double fit_height = 0;
} dragged_preview;

// After a drop onto a thumbnail, the preview keeps flying to the window's
// final place on the screen instead of vanishing on release.
static constexpr double landing_ms = 260.0;
static constexpr float landing_release_start = .85f;
static unsigned int landing_generation = 0;
static struct {
    int cid = -1;
    int monitor = -1;
    int source_workspace = -1;
    Bounds from;
    Bounds current;
    float alpha = 1.0f;
    std::chrono::steady_clock::time_point started;
    bool snapshot_released = false;
    bool close_pending = false;
    bool held_open = false;
    bool previous_hold_open = false;
} landing;

struct SwitcherScrollLayout {
    int monitor = -1;
    int active_workspace = -1;
    int active_index = -1;
    double thumbnail_width = 0.0;
    double viewport_width = 0.0;
};

// {"anchors":[{"x":0,"y":1},{"x":0.4,"y":0.4},{"x":1,"y":0}],"controls":[{"x":0.25099658672626207,"y":0.7409722222222223},{"x":0.6439499918619792,"y":0.007916683620876747}]}
static std::vector<float> slidetopos2 = { 0, 0.017000000000000015, 0.03500000000000003, 0.05400000000000005, 0.07199999999999995, 0.09199999999999997, 0.11099999999999999, 0.132, 0.15200000000000002, 0.17400000000000004, 0.19599999999999995, 0.21899999999999997, 0.242, 0.266, 0.29100000000000004, 0.31699999999999995, 0.344, 0.372, 0.4, 0.43000000000000005, 0.46099999999999997, 0.494, 0.527, 0.563, 0.6, 0.626, 0.651, 0.675, 0.6970000000000001, 0.719, 0.739, 0.758, 0.777, 0.794, 0.8109999999999999, 0.8260000000000001, 0.841, 0.855, 0.868, 0.881, 0.892, 0.903, 0.914, 0.923, 0.9319999999999999, 0.9410000000000001, 0.948, 0.955, 0.962, 0.968, 0.973, 0.978, 0.983, 0.986, 0.99, 0.993, 0.995, 0.997, 0.998, 0.999, 1 };

// {"anchors":[{"x":0,"y":1},{"x":0.30000000000000004,"y":0.675},{"x":1,"y":0}],"controls":[{"x":0.20596153063651845,"y":0.9462499830457899},{"x":0.4476281973031851,"y":0.06847220526801215}]}
static std::vector<float> snapback = { 0, 0.0050000000000000044, 0.010000000000000009, 0.017000000000000015, 0.02400000000000002, 0.03300000000000003, 0.04300000000000004, 0.05400000000000005, 0.06699999999999995, 0.08099999999999996, 0.09599999999999997, 0.11399999999999999, 0.134, 0.15600000000000003, 0.18200000000000005, 0.20999999999999996, 0.243, 0.281, 0.32499999999999996, 0.387, 0.43999999999999995, 0.486, 0.527, 0.563, 0.596, 0.626, 0.654, 0.679, 0.7030000000000001, 0.725, 0.745, 0.764, 0.782, 0.798, 0.8140000000000001, 0.8280000000000001, 0.842, 0.855, 0.867, 0.878, 0.888, 0.898, 0.908, 0.917, 0.925, 0.933, 0.94, 0.947, 0.953, 0.959, 0.964, 0.969, 0.974, 0.978, 0.982, 0.986, 0.989, 0.993, 0.995, 0.998, 1 };

static int over_monitor = -1;

void drag_workspace_switcher::set_overwrite_monitor(int rid) {
    over_monitor = rid;
}

int target_monitor() {
    if (over_monitor != -1)
        return over_monitor;
    return hypriso->monitor_from_cursor();
}

static Bounds switcher_bounds(Container *c) {
    TRACY_ZONE;
    auto b = c->real_bounds;
    if (*datum<float>(c, "openess") != 0.0)
        b.shrink(30);
    return b;
}

static Bounds switcher_render_bounds(Bounds b, int monitor) {
    TRACY_ZONE;
    auto mb = bounds_monitor(monitor);
    b.x -= mb.x;
    b.y -= mb.y;
    return b.scale(scale(monitor)).round();
}

static void finish_landing(bool run_pending_close);
static Bounds dragged_bounds();

void drag_workspace_switcher::begin_drag(int cid, bool from_overview) {
    TRACY_ZONE;
    finish_landing(false);
    end_drag(dragged_preview.cid);
    set_released_window(-1);
    dragged_preview.cid = cid;
    dragged_preview.from_overview = from_overview;
    dragged_preview.ready = from_overview;
    const auto generation = ++drag_generation;
    if (!from_overview) {
        // Capture outside a render pass, including decorations, while the real
        // window continues to move normally underneath the preview.
        later(1.0f, [generation](Timer *t) {
            t->keep_running = false;
            if (generation != drag_generation)
                return;
            if (!hypriso->is_mapped(dragged_preview.cid)) {
                end_drag(dragged_preview.cid);
                return;
            }
            if (!dragged_preview.ready || dragged_preview.target > 0.0f || dragged_preview.amount > 0.0f) {
                dragged_preview.ready = hypriso->screenshot_deco(dragged_preview.cid);
                damage_bounds(dragged_preview.last_preview);
            }
            t->delay = 16;
            t->keep_running = true;
        });
    }
}

void drag_workspace_switcher::end_drag(int cid) {
    TRACY_ZONE;
    if (cid == -1 || dragged_preview.cid != cid)
        return;
    set_released_window(landing.cid == cid ? -1 : cid);
    ++drag_generation;
    damage_bounds(dragged_preview.last_preview);
    if (!dragged_preview.last_preview.empty())
        damage_bounds(dragged_preview.source);
    dragged_preview = {};
}

void drag_workspace_switcher::update_drag() {
    if (dragged_preview.cid == -1 || hypriso->rendering_snapshot())
        return;
    if (!hypriso->is_mapped(dragged_preview.cid)) {
        end_drag(dragged_preview.cid);
        return;
    }
#ifdef TRACY_ENABLE
    ZoneScopedN("Switcher drag update");
#endif
    auto &p = dragged_preview;
    if (!p.from_overview) {
        p.source = bounds_client(p.cid);
        const auto extents = extents_client(p.cid);
        p.source.x -= extents.left;
        p.source.y -= extents.top;
        p.source.w += extents.left + extents.right;
        p.source.h += extents.top + extents.bottom;
    }
    const float previous_amount = p.amount;
    const auto now = get_current_time_in_ms();
    const auto elapsed = std::clamp((now - p.started) / drag_transition_ms, 0.0, 1.0);
    const auto eased = elapsed * elapsed * (3.0 - 2.0 * elapsed);
    p.amount = p.from + (p.target - p.from) * eased;
    bool hovered = false;
    if (switcher_showing && !switcher_closing && p.ready) {
        const auto m = mouse();
        for (auto c : actual_root->children) {
            if (c->custom_type != (int) TYPE::WORKSPACE_SWITCHER || c->children.empty())
                continue;
            // Use the unscaled target size so its hover/press animation does
            // not resize the dragged window a second time.
            p.fit_width = c->children.front()->wanted_bounds.w * .82;
            p.fit_height = c->children.front()->wanted_bounds.h * .82;
            // Overview uses the padded hover area. Regular drags grow back
            // in the gap above the visible panel so they can maximize.
            hovered = bounds_contains(p.from_overview ? c->real_bounds : switcher_bounds(c), m.x, m.y);
            break;
        }
    }
    if (!hovered)
        p.hover_started = -1;
    else if (p.hover_started == -1)
        p.hover_started = now;
    // Passing through on the way to maximize must not start shrinking.
    // Leaving cancels the pending delay and starts growing immediately.
    const bool waiting = hovered && !p.from_overview && now - p.hover_started < drag_hover_delay_ms;
    const float target = hovered && !waiting ? 1.0f : 0.0f;
    if (target != p.target) {
        p.from = p.amount;
        p.target = target;
        p.started = now;
    }
    const Bounds preview = p.ready && p.amount > 0.0f ? dragged_bounds() : Bounds{};
    if (!same_bounds(preview, p.last_preview) || previous_amount != p.amount) {
        damage_bounds(p.last_preview);
        damage_bounds(preview);
        if (preview.empty() || p.last_preview.empty())
            damage_bounds(p.source);
        p.last_preview = preview;
    }
}

static Bounds dragged_bounds() {
    TRACY_ZONE;
    const auto &p = dragged_preview;
    auto b = p.source;
    if (b.w <= 0 || b.h <= 0 || p.fit_width <= 0 || p.fit_height <= 0)
        return b;
    const auto fit = std::min({1.0, p.fit_width / b.w, p.fit_height / b.h});
    const auto factor = 1.0 + (fit - 1.0) * p.amount;
    const auto m = mouse();
    const auto anchor_x = std::clamp((m.x - b.x) / b.w, 0.0, 1.0);
    const auto anchor_y = std::clamp((m.y - b.y) / b.h, 0.0, 1.0);
    b.x += b.w * (1.0 - factor) * anchor_x;
    b.y += b.h * (1.0 - factor) * anchor_y;
    b.w *= factor;
    b.h *= factor;
    return b;
}

void drag_workspace_switcher::transform_thumbnail(int cid, Bounds &bounds, float &alpha) {
    TRACY_ZONE;
    // The landing copy stands in for the overview thumbnail until it arrives.
    if (cid == landing.cid && !hypriso->rendering_snapshot()) {
        alpha = 0.0f;
        return;
    }
    if (cid != dragged_preview.cid || !dragged_preview.from_overview || hypriso->rendering_snapshot())
        return;
    dragged_preview.source = bounds;
    dragged_preview.alpha = alpha;
    bounds = dragged_bounds();
    alpha *= 1.0f - dragged_preview.amount;
}

bool drag_workspace_switcher::replaces_window(int cid) {
    TRACY_ZONE;
    if (cid != -1 && cid == landing.cid && !hypriso->rendering_snapshot())
        return true;
    return cid == dragged_preview.cid && hypriso->get_client_workspace_id(cid) >= 0 &&
        !dragged_preview.from_overview && dragged_preview.ready && dragged_preview.amount > 0.0f &&
        !hypriso->rendering_snapshot();
}

bool drag_workspace_switcher::omit_from_workspace_snapshot(int cid) {
    TRACY_ZONE;
    if (cid != -1 && cid == landing.cid && !landing.snapshot_released)
        return true;
    return cid != -1 && cid == dragged_preview.cid && hypriso->get_client_workspace_id(cid) >= 0 &&
        dragged_preview.ready && (dragged_preview.target > 0.0f || dragged_preview.amount > 0.0f);
}

bool drag_workspace_switcher::defer_released_thumbnail(int monitor, int cid, Bounds bounds, Bounds clip, float alpha) {
    TRACY_ZONE;
    if (cid != released_window || monitor != target_monitor() || hypriso->rendering_snapshot())
        return false;
    // Keep the normal overview stacking everywhere the panel is out of reach.
    for (auto panel : actual_root->children) {
        if (panel->custom_type != (int) TYPE::WORKSPACE_SWITCHER)
            continue;
        const auto panel_bounds = switcher_render_bounds(switcher_bounds(panel), monitor);
        if (panel_bounds.intersection(bounds).intersection(clip).empty())
            return false;
        released_thumbnail = {monitor, bounds, clip, alpha};
        return true;
    }
    return false;
}

static void paint_landing(int monitor);

void drag_workspace_switcher::paint_drag(int monitor, bool above_switcher) {
    TRACY_ZONE;
    if (above_switcher && !hypriso->rendering_snapshot()) {
        if (released_thumbnail.monitor == monitor) {
            const auto old_clip = hypriso->clip;
            const auto old_clipbox = hypriso->clipbox;
            defer(hypriso->clip = old_clip; hypriso->clipbox = old_clipbox);
            hypriso->clip = true;
            hypriso->clipbox = released_thumbnail.clip;
            hypriso->draw_deco_thumbnail(released_window, released_thumbnail.bounds, 0, 2.0f, 0, released_thumbnail.alpha);
            released_thumbnail = {};
        }
        paint_landing(monitor);
    }
    const auto &p = dragged_preview;
    if (p.cid == -1 || hypriso->get_client_workspace_id(p.cid) < 0 || !p.ready || p.amount <= 0.0f || hypriso->rendering_snapshot())
        return;
    const float alpha = p.alpha * (above_switcher ? p.amount : 1.0f - p.amount);
    if (alpha <= 0.0f)
        return;
    const auto old_clip = hypriso->clip;
    const auto old_clipbox = hypriso->clipbox;
    defer(hypriso->clip = old_clip; hypriso->clipbox = old_clipbox);
    // The raised copy must not inherit the switcher's clipping rectangle.
    hypriso->clip = true;
    hypriso->clipbox = switcher_render_bounds(bounds_monitor(monitor), monitor);
    hypriso->draw_deco_thumbnail(p.cid, switcher_render_bounds(dragged_bounds(), monitor), 0, 2.0f, 0, alpha);
}

static Bounds thumbnail_clip_bounds(Container *c) {
    auto b = c->real_bounds;
    b.y += b.h * (1.0 - *datum<float>(c, "slide_in_amount"));
    return b.intersection(c->real_bounds).intersection(switcher_bounds(c->parent));
}

static Bounds window_bounds_with_extents(int cid) {
    TRACY_ZONE;
    auto b = bounds_client(cid);
    const auto extents = extents_client(cid);
    b.x -= extents.left;
    b.y -= extents.top;
    b.w += extents.left + extents.right;
    b.h += extents.top + extents.bottom;
    return b;
}

// Where the window ends up on the screen right now. In overview it follows the
// window's final overview slot on its destination workspace; in regular view it
// follows the window's live desktop placement (including retiling).
static bool landing_target(Bounds &out) {
    TRACY_ZONE;
    if (!hypriso->is_mapped(landing.cid))
        return false;
    if (overview::is_showing() && overview::thumbnail_target_bounds(landing.cid, out))
        return true;
    out = window_bounds_with_extents(landing.cid);
    return out.w > 0 && out.h > 0;
}

static void finish_landing(bool run_pending_close) {
    TRACY_ZONE;
    if (landing.cid == -1)
        return;
    ++landing_generation;
    const bool close_pending = landing.close_pending;
    if (landing.held_open)
        hold_open = landing.previous_hold_open;
    damage_bounds(landing.current);
    Bounds target;
    if (landing_target(target))
        damage_bounds(target);
    landing = {};
    if (run_pending_close && close_pending)
        drag_workspace_switcher::close_visually();
}

static double landing_progress() {
    const std::chrono::duration<double, std::milli> elapsed = std::chrono::steady_clock::now() - landing.started;
    return elapsed.count() / landing_ms;
}

bool drag_workspace_switcher::landing_on_monitor(int monitor) {
    return landing.cid != -1 && monitor == landing.monitor && !hypriso->rendering_snapshot();
}

// RENDER_PRE runs before Hyprland collects damage for this output.
void drag_workspace_switcher::advance_landing(int monitor) {
    if (!landing_on_monitor(monitor))
        return;
#ifdef TRACY_ENABLE
    ZoneScopedN("Switcher landing frame");
#endif
    const auto progress = landing_progress();
    if (progress >= 1.0 && landing.snapshot_released) {
        finish_landing(true);
        return;
    }
    Bounds target;
    if (!landing_target(target))
        return;
    damage_bounds(landing.current);
    landing.current = lerp(landing.from, target, pull(slidetopos2, progress));
    damage_bounds(landing.current);
}

static void start_landing(int cid, Container *target) {
    TRACY_ZONE;
    const auto &p = dragged_preview;
    if (cid == -1 || p.cid != cid || !p.ready || !target || hypriso->rendering_snapshot())
        return;
    const int source_workspace = hypriso->get_client_workspace_id(cid);
    // Dropping onto the window's own desktop leaves it where it is.
    if (*datum<int>(target, "workspace") == source_workspace)
        return;
    finish_landing(false);
    landing.cid = cid;
    landing.monitor = target_monitor();
    landing.source_workspace = source_workspace;
    landing.from = dragged_bounds();
    landing.current = landing.from;
    damage_bounds(landing.current);
    landing.alpha = p.alpha;
    landing.started = std::chrono::steady_clock::now();
    if (overview::is_showing()) {
        landing.held_open = true;
        landing.previous_hold_open = hold_open;
        // Keep the panel up until the window has visibly arrived.
        hold_open = true;
    } else {
        landing.snapshot_released = true;
    }
    const auto generation = ++landing_generation;
    // Workspace capture needs its own render pass outside the output frame.
    later(16.0f, [generation](Timer *t) {
        t->keep_running = false;
        if (generation != landing_generation || landing.cid == -1)
            return;
        if (!hypriso->is_mapped(landing.cid)) {
            finish_landing(true);
            return;
        }
        const auto t_norm = landing_progress();
        const int workspace = hypriso->get_client_workspace_id(landing.cid);
        if (!landing.snapshot_released && workspace >= 0 &&
            (workspace != landing.source_workspace || t_norm >= landing_release_start)) {
            // The copy flies to the window's place on screen, not over the
            // destination thumbnail, so that thumbnail can show the window as
            // soon as it has moved there.
#ifdef TRACY_ENABLE
            ZoneScopedN("Switcher landing snapshot handoff");
#endif
            landing.snapshot_released = true;
            if (switcher_showing) {
                if (overview::is_showing())
                    overview::fake_paint(workspace);
                capture_switcher_workspace(landing.monitor, workspace);
                if (overview::is_showing())
                    overview::fake_paint(-1);
            }
        }
        if (t_norm >= 1.0) {
            finish_landing(true);
            return;
        }
        // Once the snapshot is restored, only the deadline fallback remains.
        if (landing.snapshot_released)
            t->delay = std::ceil((1.0 - t_norm) * landing_ms);
        t->keep_running = true;
    });
}

static void paint_landing(int monitor) {
    if (landing.cid == -1 || monitor != landing.monitor || hypriso->rendering_snapshot())
        return;
#ifdef TRACY_ENABLE
    ZoneScopedN("Switcher landing draw");
#endif
    const auto &b = landing.current;
    const float alpha = landing.alpha;
    if (alpha <= 0.0f)
        return;
    const auto old_clip = hypriso->clip;
    const auto old_clipbox = hypriso->clipbox;
    defer(hypriso->clip = old_clip; hypriso->clipbox = old_clipbox);
    hypriso->clip = true;
    hypriso->clipbox = switcher_render_bounds(bounds_monitor(monitor), monitor);
    hypriso->draw_deco_thumbnail(landing.cid, switcher_render_bounds(b, monitor), 0, 2.0f, 0, alpha);
}

void drag_workspace_switcher::land(int cid, Container *target) {
    start_landing(cid, target);
}

bool drag_workspace_switcher::is_landing(int cid) {
    return cid != -1 && landing.cid == cid;
}

void layout_spaces(Container *actual_root, Container *parent, int monitor) {
    TRACY_ZONE;
    auto b = switcher_bounds(parent);
    int spacing = 12;
    auto thumb_h = b.h - 44;
    auto monb = bounds_monitor(monitor);
    auto thumb_w = thumb_h * (monb.w / monb.h);
    auto content_w = spacing + parent->children.size() * (thumb_w + spacing);
    auto max_scroll = datum<double>(parent, "max_scroll");
    *max_scroll = std::max(0.0, content_w - b.w);
    auto previous = datum<SwitcherScrollLayout>(parent, "scroll_layout");
    const bool restore_scroll = previous->monitor != monitor;
    if (restore_scroll)
        parent->scroll_h_real = saved_scroll_offsets[monitor];
    parent->scroll_h_real = std::clamp(parent->scroll_h_real, -*max_scroll, 0.0);

    const auto active_workspace = hypriso->get_active_workspace_id(monitor);
    int active_index = -1;
    for (int i = 0; i < (int) parent->children.size(); i++) {
        if (*datum<int>(parent->children[i], "workspace") == active_workspace) {
            active_index = i;
            break;
        }
    }
    // Reveal on reopening or workspace/layout changes, without fighting manual scrolling.
    if (active_index >= 0 && (restore_scroll || previous->active_workspace != active_workspace ||
        previous->active_index != active_index || previous->thumbnail_width != thumb_w || previous->viewport_width != b.w)) {
        const double left = spacing + active_index * (thumb_w + spacing);
        const double right = left + thumb_w;
        if (left + parent->scroll_h_real < spacing || thumb_w > b.w - 2 * spacing)
            parent->scroll_h_real = spacing - left;
        else if (right + parent->scroll_h_real > b.w - spacing)
            parent->scroll_h_real = b.w - spacing - right;
        parent->scroll_h_real = std::clamp(parent->scroll_h_real, -*max_scroll, 0.0);
    }
    *previous = {monitor, active_workspace, active_index, thumb_w, b.w};
    saved_scroll_offsets[monitor] = parent->scroll_h_real;
    double pen_x = b.x + spacing + parent->scroll_h_real;
    double pen_y = b.y + spacing;
    
    for (int i = 0; i < (int) parent->children.size(); i++) {
        auto ch = parent->children[i];
        auto slide_in_amount = *datum<float>(ch, "slide_in_amount"); 
        ch->wanted_bounds = Bounds(pen_x, pen_y - thumb_h * (1.0 - slide_in_amount), thumb_w, thumb_h);
        ch->real_bounds = ch->wanted_bounds;
        pen_x += thumb_w + spacing;
        auto pressed_amount = datum<float>(ch, "pressed_amount"); 
        auto active_amount = datum<float>(ch, "active_amount"); 
        //ch->real_bounds.grow(1.4 * s * (*active_amount));
        ch->real_bounds.scale_from_center(1.0 + (.05 * *active_amount));
        ch->real_bounds.scale_from_center(1.0 - (.16 * *pressed_amount));
    }
}

static void animate_switcher(float *value, float target, float duration, std::shared_ptr<bool> lifetime,
                             std::function<void(bool)> completion, std::function<float(float)> ease) {
    TRACY_ZONE;
    animate(value, target, duration, lifetime, completion, [ease](float progress) {
        layout_dirty = true;
        return ease(progress);
    });
}

static void update_switcher_damage(Container *c);

static void scroll_switcher(Container *c, double elapsed) {
    TRACY_ZONE;
    if (switcher_closing || *datum<float>(c, "openess") < .94)
        return;
    auto b = switcher_bounds(c);
    auto m = mouse();
    if (!bounds_contains(b, m.x, m.y))
        return;
    auto max_scroll = *datum<double>(c, "max_scroll");
    if (max_scroll <= 0.0)
        return;

    const double edge = std::min(144.0, b.w * .5);
    double speed = 0.0;
    if (m.x < b.x + edge)
        speed = 360.0 + 600.0 * (b.x + edge - m.x) / edge;
    else if (m.x > b.right() - edge)
        speed = -(360.0 + 600.0 * (m.x - (b.right() - edge)) / edge);
    const auto offset = std::clamp(c->scroll_h_real + speed * elapsed, -max_scroll, 0.0);
    if (offset == c->scroll_h_real)
        return;
    c->scroll_h_real = offset;
    layout_spaces(actual_root, c, target_monitor());
    // Refresh the hovered thumbnail even when the pointer has not moved.
    Event event(m.x, m.y);
    move_event(c, event);
    update_switcher_damage(c);
}

struct SwitcherCardVisual {
    int workspace;
    Bounds bounds;
    Bounds visible;
    float hover;
    float press;
};

struct SwitcherVisual {
    Bounds panel;
    Bounds glow;
    double mouse_x = 0, mouse_y = 0;
    float openness = 0;
    float peek = 0;
    std::vector<SwitcherCardVisual> cards;
};

static void update_switcher_damage(Container *c) {
    TRACY_ZONE;
    const int monitor = target_monitor();
    if (monitor == -1)
        return;
    const auto screen = bounds_monitor(monitor);
    const auto panel = switcher_bounds(c).intersection(screen);
    const auto openness = *datum<float>(c, "openess");
    const auto peek = *datum<float>(c, "peaking_amount");
    auto &last = *datum<SwitcherVisual>(c, "switcher_visual");
    const bool panel_changed = !same_bounds(panel, last.panel) || openness != last.openness || peek != last.peek;
    if (panel_changed) {
        damage_bounds(last.panel);
        damage_bounds(panel);
    }

    // The three pointer highlights fit inside the largest gradient texture.
    const auto m = mouse();
    const double size = datum<TextureInfo>(actual_root, "drag_gradient")->w / scale(monitor);
    const auto glow = Bounds(m.x - size * .5, m.y - size * .5, size, size).intersection(panel);
    if (!panel_changed && (last.mouse_x != m.x || last.mouse_y != m.y || !same_bounds(glow, last.glow))) {
        damage_bounds(last.glow);
        damage_bounds(glow);
    }
    last.mouse_x = m.x;
    last.mouse_y = m.y;
    last.glow = glow;
    last.panel = panel;
    last.openness = openness;
    last.peek = peek;

    size_t index = 0;
    for (auto card : c->children) {
        auto active = datum<float>(card, "active_amount");
        const bool hovered = card->state.mouse_hovering || card->state.mouse_pressing;
        auto was_active = datum<bool>(card, "was_active");
        if (hovered != *was_active) {
            *was_active = hovered;
            animate_switcher(active, hovered ? 1.0 : 0.0, 130, card->lifetime, nullptr, [hovered](float a) {
                return hovered ? pull(slidetopos2, a) : a;
            });
            damage_bounds(glow);
        }
        SwitcherCardVisual now{*datum<int>(card, "workspace"), card->real_bounds, thumbnail_clip_bounds(card).intersection(panel),
                               *active, *datum<float>(card, "pressed_amount")};
        if (index == last.cards.size()) {
            if (!panel_changed)
                damage_bounds(now.visible);
            last.cards.push_back(now);
        } else {
            auto &old = last.cards[index];
            if (!panel_changed && (now.workspace != old.workspace || !same_bounds(now.bounds, old.bounds) ||
                !same_bounds(now.visible, old.visible) || now.hover != old.hover || now.press != old.press)) {
                damage_bounds(old.visible);
                damage_bounds(now.visible);
            }
            old = now;
        }
        ++index;
    }
    while (last.cards.size() > index) {
        if (!panel_changed)
            damage_bounds(last.cards.back().visible);
        last.cards.pop_back();
    }
}

static void update_panel_hover(Container *c) {
    TRACY_ZONE;
    // A pointer left over the switcher must not reverse its exit animation.
    if (switcher_closing)
        return;
    const bool expand = c->state.mouse_hovering || hold_open;
    auto openness = datum<float>(c, "openess");
    const float target = expand ? 1.0f : 0.0f;
    if (*openness != target && !is_being_animating_to(openness, target)) {
        animate_switcher(openness, target, expand ? 180.0 : 200.0, c->lifetime, nullptr, [expand](float a) {
            return pull(expand ? slidetopos2 : snapback, a);
        });
    }
}

void drag_switcher_actual_open() {
    TRACY_ZONE;
    auto c = actual_root->child(::absolute, FILL_SPACE, FILL_SPACE);
    *datum<float>(c, "openess") = 0.0;
    auto peaking_amount = datum<float>(c, "peaking_amount");
    *peaking_amount = 0.0;
    animate_switcher(peaking_amount, 1.0, 200.0, c->lifetime, nullptr, [](float a) {
        return pull(snapback, a);
    });
    c->custom_type = (int) TYPE::WORKSPACE_SWITCHER;
    c->pre_layout = [](Container *actual_root, Container *c, const Bounds &bounds) {
        auto openess = *datum<float>(c, "openess");
        auto peaking_amount = *datum<float>(c, "peaking_amount");
        auto monitor = target_monitor();
        
        auto b = bounds_monitor(monitor);
        auto new_h = 30;
        {
            // The hint text is ~385 logical px wide at any scale, so 45% alone
            // clipped it on narrow logical widths (e.g. 1280x720 at 1.5).
            auto new_w = std::min<double>(b.w - 16, std::max<double>(b.w * .45, 440));
            b.x += b.w * .5 - new_w * .5;
            b.w = new_w;
        }
        {
            b.h = 140;
        }
        auto s = scale(monitor);

        if (overview::is_showing()) {
            // Follow overview progress in both directions, including gestures
            // and reversals, while retaining the hover-to-expand behavior.
            const auto progress = std::clamp(overview::get_openess(), 0.0f, 1.0f);
            b.y += -b.h - new_h + progress * (2 * new_h + (b.h - 8) * openess);
        } else {
            b.y += (-b.h * (1.0 - openess)) + ((7 * s) * peaking_amount);
        }
        if (openess != 0.0) {
            b.grow(new_h);
        }
        auto ids = hypriso->get_workspace_ids(monitor);
        if (set->dynamic_workspaces)
            ids.push_back(-1);
        merge_create<int>(c, ids, [](Container *c) {
            return *datum<int>(c, "workspace");
        }, [monitor](Container *parent, int space) {
            auto c = parent->child(FILL_SPACE, FILL_SPACE);
            c->handles_pierced = [](Container *c, int x, int y) {
                auto b = thumbnail_clip_bounds(c);
                return !b.empty() && bounds_contains(b, x, y);
            };
            *datum<int>(c, "workspace") = space;
            c->on_closed = [](Container *c) {
                free_text_texture(datum<TextureInfo>(c, "desktop_label")->id);
                free_text_texture(datum<TextureInfo>(c, "plus")->id);
            };
            *datum<bool>(c, "was_active") = false;
            *datum<float>(c, "active_amount") = 0.0;
            *datum<bool>(c, "was_pressed") = false;
            *datum<float>(c, "pressed_amount") = 0.0; 
            auto slide_in_amount = datum<float>(c, "slide_in_amount");
            *slide_in_amount = 1.0;
            auto openess = *datum<float>(parent, "openess");
            if (openess == 1.0) {
                *slide_in_amount = 0.0;
                animate_switcher(slide_in_amount, 1.0, 200, c->lifetime,  nullptr, [](float a) {
                    return pull(slidetopos2, a);
                });
            }
            c->when_paint = [](Container *actual_root, Container *c) {
                const int monitor = target_monitor();
                auto root = get_rendering_root();
                if (!root) return;
                auto [rid, s, stage, active_id] = roots_info(actual_root, root);
                if (rid != monitor || !paint_switcher_at(stage))
                    return;

                const auto active_amount = *datum<float>(c, "active_amount");
                auto clip_bounds = switcher_render_bounds(thumbnail_clip_bounds(c), monitor);
                if (hypriso->clip)
                    clip_bounds = clip_bounds.intersection(hypriso->clipbox);
                if (clip_bounds.empty())
                    return;
                renderfix
                clip(clip_bounds, 1.0);

                auto space = *datum<int>(c, "workspace");
                float pressed_amount = *datum<float>(c, "pressed_amount");

                if (space != -1) {
                    hypriso->draw_workspace(monitor, space, c->real_bounds, 8 * s);

                    {
                        auto b = c->real_bounds;
                        float bar_perc = .25f;
                        b.y += b.h - b.h * bar_perc;
                        b.h = b.h * bar_perc;
                        rect(b, {0, 0, 0, .5}, 3, 8 * s);

                        auto num = hypriso->space_id_to_raw(space);

                        // Cached on the thumbnail; only regenerated when the number or scale changes.
                        auto text = *get_cached_texture(root, c, "desktop_label", set->font, fz("Desktop {}", num), {1, 1, 1, 1}, 12);
                        b.w = text.w;
                        b.h = text.h;
                        b.x += 6 * s;
                        b.y += (c->real_bounds.h * bar_perc) * .5 - text.h * .5;
                        draw_texture(text, b, 1.0, c->real_bounds.w - 8 * s);
                    }
                }
                
                auto b = c->real_bounds;
                if (active_amount >= 0.0)
                    rect(b, {1, 1, 1, .05f * active_amount}, 0, 8 * s, 2.0, false);

                b.shrink(2.0);
                b.round();
                border(b, {1, 1, 1, .1f}, 1.0, 0, 8 * s, 2.0, false);
                
                if (space == -1) {
                    //auto info = get_cached_texture(root, c, "plus", icon_font, "\uF8AA", {1, 1, 1, .8}, 20);
                    auto info = get_cached_texture(root, c, "plus", icon_font, "\uE710", {1, 1, 1, .8}, 20);
                    Bounds tb = {center_x(c, info->w), center_y(c, info->h), (float) info->w, (float) info->h};
                    tb.scale_from_center(1.0f + (.08f * active_amount));
                    
                    tb.scale_from_center(1.0f - (.15f * pressed_amount));
                    draw_texture(*info, tb, 1.0);
                }
            };
            c->when_clicked = [monitor](Container *root, Container *c) {
                if (!overview::is_showing())
                    return;
                //return;
                drag_workspace_switcher::press(c->uuid);
                auto space = *datum<int>(c, "workspace");
                if (space == -1) {
                    // next avaialable
                    auto spaces = hypriso->get_workspaces(monitor);
                    int next = 1;
                    if (!spaces.empty())
                        next = spaces[spaces.size() - 1] + 1;
                    later_immediate([next](Timer *) {
                        hypriso->move_to_workspace(next, false);
                    });
                } else {
                    later_immediate([space](Timer *) {
                        hypriso->move_to_workspace(hypriso->space_id_to_raw(space), false);
                    });
                }
            };
        });

        Container *last = nullptr;
        for (int i = c->children.size() - 1; i >= 0; i--) {
            auto ch = c->children[i];
            auto space = *datum<int>(ch, "workspace");
            if (space == -1) {
                last = ch;
                c->children.erase(c->children.begin() + i);
                break;
            }
        }
        if (last)
            c->children.push_back(last);

        c->wanted_bounds = b;
        c->real_bounds = c->wanted_bounds;

        layout_spaces(actual_root, c, monitor);
        if (!hypriso->rendering_snapshot())
            update_switcher_damage(c);
    };
    c->when_paint = [](Container *actual_root, Container *c) {
        auto root = get_rendering_root();
        if (!root) return;
        auto [rid, s, stage, active_id] = roots_info(actual_root, root);
        auto monitor = target_monitor();
        if (rid != monitor || !paint_switcher_at(stage))
            return;
        auto openess = *datum<float>(c, "openess");
        auto backup = c->real_bounds;
        defer(c->real_bounds = backup);
        auto new_h = 30;
        if (openess != 0.0) {
            c->real_bounds.shrink(new_h); 
        }
        renderfix;
        auto clip_bounds = c->real_bounds;
        if (hypriso->clip)
            clip_bounds = clip_bounds.intersection(hypriso->clipbox);
        if (clip_bounds.empty())
            return;
        clip(clip_bounds, 1.0);

        RGBA col = {.18, .18, .18, 1.0f};
        auto b = c->real_bounds;
        const auto corner_mask = openess == 0.0 ? 3 : 0;
        const auto rounding = std::round(8 * s * (openess == 0.0 ? 1.0f : openess));
        rect(b, col, corner_mask, rounding, 2.0, true, 1.0);
        // The border expands its input bounds by its monitor-scaled thickness.
        b.shrink(std::round(s));
        border(b, {.3, .3, .3, 1.0f}, 1.0f, corner_mask, rounding, 2.0, false);

        {
            const float slide = overview::is_showing() ? std::clamp(overview::get_openess(), 0.0f, 1.0f) : openess;
            const float hint_alpha = slide * *datum<float>(c, "peaking_amount");
            auto icon = get_cached_texture(root, c, "drag_text_icon", icon_font, "\uf407", {.8, .8, .8, 1}, 13);
            draw_texture(*icon, c->real_bounds.x + 14 * s, c->real_bounds.y + c->real_bounds.h - icon->h * 1.60, hint_alpha);
            auto t = get_cached_texture(root, c, "drag_text", set->font, "Drag a window here to move it to another workspace.",
                {.8, .8, .8, 1}, 13);
            draw_texture(*t, 
                c->real_bounds.x + 14 * s + 10 * s + icon->w, 
                c->real_bounds.y + c->real_bounds.h - t->h * 1.30, 
                hint_alpha);
        }


    };
    c->receive_events_even_if_obstructed_by_one = true;
    c->after_paint = [](Container *actual_root, Container *c) {
        auto root = get_rendering_root();
        if (!root) return;
        auto [rid, s, stage, active_id] = roots_info(actual_root, root);
        auto monitor = target_monitor();
        if (rid != monitor || !paint_switcher_at(stage))
            return;
        auto openess = *datum<float>(c, "openess");
        auto backup = c->real_bounds;
        defer(c->real_bounds = backup);
        auto new_h = 30;
        if (openess != 0.0) {
            c->real_bounds.shrink(new_h); 
        }
        renderfix;
        auto clip_bounds = c->real_bounds;
        if (hypriso->clip)
            clip_bounds = clip_bounds.intersection(hypriso->clipbox);
        if (clip_bounds.empty())
            return;
        clip(clip_bounds, 1.0);

        auto mou = mouse();
        const auto monitor_bounds = bounds_monitor(monitor);
        mou.x -= monitor_bounds.x;
        mou.y -= monitor_bounds.y;

        {
            auto info = *datum<TextureInfo>(actual_root, "drag_gradient");
            std::vector<MatteCommands> commands;
            MatteCommands command;
            command.bounds = c->real_bounds;
            command.bounds.shrink(std::round(s));
            command.bounds.round();
            command.thickness = 1.0;
            command.type = 1;
            // Matte borders add their thickness to the supplied corner radius.
            const auto rounding = std::round(8 * s * (openess == 0.0 ? 1.0f : openess));
            command.roundness = std::max(0.0f, rounding - std::round(s));
            commands.push_back(command);
            
            draw_texture_matted(info, std::round(mou.x * s - info.w * .5), std::round(mou.y * s - info.h * .5), commands);
        }
        {
            auto info = *datum<TextureInfo>(actual_root, "drag_gradient_inner");
            std::vector<MatteCommands> commands;
            MatteCommands command;
            bool hovered = false;
            for (auto ch : c->children) {
                if (ch->state.mouse_hovering) {
                    hovered = true;
                }
                auto b = ch->real_bounds;
                command.bounds = switcher_render_bounds(b, monitor);
                command.bounds.shrink(1.0);
                command.bounds.round();
                command.thickness = 1.0;
                command.type = 1;
                command.roundness = 8 * s;
                commands.push_back(command);
            }
            if (hovered)
                draw_texture_matted(info, std::round(mou.x * s - info.w * .5), std::round(mou.y * s - info.h * .5), commands, 1.0);
            else
                draw_texture_matted(info, std::round(mou.x * s - info.w * .5), std::round(mou.y * s - info.h * .5), commands, .5);
        }
        if (true) {
            auto info = *datum<TextureInfo>(actual_root, "drag_gradient_inner_rect");
            for (auto ch : c->children) {
                float alpha = *datum<float>(ch, "active_amount");
                if (alpha != 0.0) {
                    std::vector<MatteCommands> commands;
                    MatteCommands command;
                    auto b = ch->real_bounds;
                    command.bounds = switcher_render_bounds(b, monitor);
                    command.bounds.round();
                    command.type = 2;
                    command.roundness = 8 * s;
                    commands.push_back(command);
                    draw_texture_matted(info, 
                        std::round(mou.x * s - info.w * .5), 
                        std::round(mou.y * s - info.h * .5), 
                        //std::round(b.x + b.w * .5 - info.w * .5), 
                        //std::round(b.y + b.h * .76 - info.h * .5), 
                        commands, alpha);
                }
            }
        }

    };
    c->when_mouse_enters_container = [](Container *root, Container *c) {
        capture_workspace_thumbnails();
    };
    c->when_mouse_motion = [](Container *root, Container *c) {
        capture_workspace_thumbnails();
    };
    c->when_fine_scrolled = [](Container *root, Container *c, double scroll_x, double scroll_y, bool came_from_touchpad) {
        consume_event(root, c);
        const auto max_scroll = *datum<double>(c, "max_scroll");
        const auto offset = std::clamp(c->scroll_h_real + (scroll_x + scroll_y) * (came_from_touchpad ? 1.0 : 6.0), -max_scroll, 0.0);
        if (offset == c->scroll_h_real)
            return;
        c->scroll_h_real = offset;
        layout_spaces(actual_root, c, target_monitor());
        update_switcher_damage(c);
    };
    c->pre_layout(actual_root, c, actual_root->real_bounds);
}

// TODO: technically we have to open one per monitor
void drag_workspace_switcher::open() {
    TRACY_ZONE;
    if (switcher_showing) {
        if (switcher_closing) {
            switcher_closing = false;
            close_generation++;
            for (auto c : actual_root->children) {
                if (c->custom_type != (int) TYPE::WORKSPACE_SWITCHER)
                    continue;
                animate_switcher(datum<float>(c, "peaking_amount"), 1.0, 200.0, c->lifetime, nullptr, [](float a) {
                    return pull(snapback, a);
                });
            }
        }
        return;
    }
    switcher_showing = true;
    hold_open = false;
    workspace_thumbnails_ready = false;
    const auto generation = ++switcher_generation;

    later_immediate([generation](Timer *) {
        if (!switcher_showing || generation != switcher_generation)
            return;
        auto mon = target_monitor();
        int size = 550 * scale(mon);
        RGBA center = {1, 1, 1, .3};
        RGBA edge = {1, 1, 1, 0};
        *datum<TextureInfo>(actual_root, "drag_gradient") = gen_gradient_texture(center, edge, size);
        *datum<TextureInfo>(actual_root, "drag_gradient_inner") = gen_gradient_texture({1, 1, 1, .6}, edge, size * .4);
        *datum<TextureInfo>(actual_root, "drag_gradient_inner_rect") = gen_gradient_texture({1, 1, 1, .12}, edge, size * .8);
        if (overview::is_showing() && overview::get_openess() > 0.0f)
            capture_workspace_thumbnails();
        drag_switcher_actual_open();
    });

    later(16.0f, [generation, previous = get_current_time_in_ms()](Timer *t) mutable {
        t->keep_running = false;
        if (!switcher_showing || generation != switcher_generation)
            return;
        const auto now = get_current_time_in_ms();
        const double elapsed = std::clamp((now - previous) / 1000.0, 0.0, .05);
        previous = now;
        for (auto c : actual_root->children) {
            if (c->custom_type == (int) TYPE::WORKSPACE_SWITCHER) {
                t->keep_running = true;
                update_panel_hover(c);
                if (layout_dirty) {
                    layout_dirty = false;
                    c->pre_layout(actual_root, c, actual_root->real_bounds);
                }
                scroll_switcher(c, elapsed);
                drag_workspace_switcher::update_drag();
            }
        }
    });
    
    later(active_thumbnail_refresh_ms, [generation, previous_dragged_workspace = -1](Timer *t) mutable {
        if (!switcher_showing || generation != switcher_generation) {
            t->keep_running = false;
            return;
        }
        auto monitor = target_monitor();
        t->keep_running = true;
        bool found = false;
        for (int i = actual_root->children.size() - 1; i >= 0; i--) {
            auto c = actual_root->children[i];
            if (c->custom_type == (int) TYPE::WORKSPACE_SWITCHER) {
                found = true;
            }
        }
        if (!found) {
            t->keep_running = false;
            return;
        }
        if (!workspace_thumbnails_ready)
            return;
        
        auto spaces = hypriso->get_workspace_ids(monitor);
        int active_id = hypriso->get_active_workspace_id(monitor);
        const int dragged_workspace = dragged_preview.cid == -1 ? -1 : hypriso->get_client_workspace_id(dragged_preview.cid);
        for (auto s : spaces) {
            // Refresh the source even for an overview drag from an inactive
            // workspace, and restore its screenshot immediately after release.
            if (s == active_id || s == dragged_workspace || s == previous_dragged_workspace) {
                overview::fake_paint(s);
                capture_switcher_workspace(monitor, s);
            }
        }
        previous_dragged_workspace = dragged_workspace;
        overview::fake_paint(-1);
    });
    later(inactive_thumbnail_refresh_ms, [generation](Timer *t) {
        if (!switcher_showing || generation != switcher_generation) {
            t->keep_running = false;
            return;
        }
        auto monitor = target_monitor();
        t->keep_running = true;
        bool found = false;
        for (int i = actual_root->children.size() - 1; i >= 0; i--) {
            auto c = actual_root->children[i];
            if (c->custom_type == (int) TYPE::WORKSPACE_SWITCHER) {
                found = true;
            }
        }
        if (!found) {
            t->keep_running = false;
            return;
        }
        if (!workspace_thumbnails_ready)
            return;
        
        auto spaces = hypriso->get_workspace_ids(monitor);
        int active_id = hypriso->get_active_workspace_id(monitor);
        for (auto s : spaces) {
            if (s != active_id) {
                overview::fake_paint(s);
                capture_switcher_workspace(monitor, s);
            }
        }
        overview::fake_paint(-1);
    });
}

static void actual_drag_workspace_switcher_close() {
    TRACY_ZONE;
    defer(switcher_showing = false);
    for (int i = actual_root->children.size() - 1; i >= 0; i--) {
        auto c = actual_root->children[i];
        if (c->custom_type == (int) TYPE::WORKSPACE_SWITCHER) {
            {
                auto info = *datum<TextureInfo>(actual_root, "drag_gradient");
                free_text_texture(info.id);
            }
            {
                auto info = *datum<TextureInfo>(actual_root, "drag_gradient_inner");
                free_text_texture(info.id);
            }
            {
                auto info = *datum<TextureInfo>(actual_root, "drag_gradient_inner_rect");
                free_text_texture(info.id);
            }
            damage_bounds(datum<SwitcherVisual>(c, "switcher_visual")->panel);
            damage_bounds(switcher_bounds(c).intersection(bounds_monitor(target_monitor())));
            delete c;
            actual_root->children.erase(actual_root->children.begin() + i);
        }
    }
}

static void remove_switcher_keep_landing() {
    TRACY_ZONE;
    switcher_generation++;
    close_generation++;
    switcher_closing = false;
    hold_open = false;
    set_released_window(-1);
    actual_drag_workspace_switcher_close();
}

void drag_workspace_switcher::close_visually() {
    TRACY_ZONE;
    if (!switcher_showing || switcher_closing || overview::is_showing())
        return;
    if (landing.cid != -1) {
        remove_switcher_keep_landing();
        return;
    }
    const auto m = mouse();
    for (auto c : actual_root->children) {
        if (c->custom_type == (int) TYPE::WORKSPACE_SWITCHER &&
            bounds_contains(switcher_bounds(c), m.x, m.y)) {
            remove_switcher_keep_landing();
            return;
        }
    }
    switcher_closing = true;
    hold_open = false;
    const auto generation = ++close_generation;
    bool found = false;
    for (int i = actual_root->children.size() - 1; i >= 0; i--) {
        auto c = actual_root->children[i];
        if (c->custom_type == (int) TYPE::WORKSPACE_SWITCHER) {
            found = true;
            auto peaking_amount = datum<float>(c, "peaking_amount");
            auto openess = datum<float>(c, "openess");
            animate_switcher(openess, 0.0, 200.0, c->lifetime,
                nullptr, [](float a) {
                    return pull(snapback, a);
                });
            animate_switcher(peaking_amount, 0.0, 200.0, c->lifetime, [generation](bool completed) {
                if (!completed)
                    return;
                // Defer deletion until animation callbacks have finished, and
                // leave a switcher reopened by a new drag alive.
                later_immediate([generation](Timer *) {
                    if (switcher_closing && generation == close_generation)
                        drag_workspace_switcher::close();
                });
            }, [](float a) {
                return pull(snapback, a);
            });
        }
    }
    // A drag can end before the deferred opening has created the container.
    if (!found)
        close();
}

void drag_workspace_switcher::close() {
    TRACY_ZONE;
    finish_landing(false);
    end_drag(dragged_preview.cid);
    switcher_generation++;
    close_generation++;
    switcher_closing = false;
    hold_open = false;
    set_released_window(-1);
    actual_drag_workspace_switcher_close();
    return;
}


void drag_workspace_switcher::click(int id, int button, int state, float x, float y) {
    
}

bool drag_workspace_switcher::drop_window(int cid) {
    TRACY_ZONE;
    if (!switcher_showing || switcher_closing || !hypriso->is_mapped(cid))
        return false;
    const auto mou = mouse();
    const int monitor = target_monitor();
    if (monitor == -1)
        return false;
    for (auto c : actual_root->children) {
        if (c->custom_type != (int) TYPE::WORKSPACE_SWITCHER || *datum<float>(c, "openess") < .94)
            continue;
        for (auto ch : c->children) {
            if (!(ch->handles_pierced ? ch->handles_pierced(ch, mou.x, mou.y) : bounds_contains(ch->real_bounds, mou.x, mou.y)))
                continue;
            const int space = *datum<int>(ch, "workspace");
            int destination;
            if (space == -1) {
                const auto spaces = hypriso->get_workspaces(monitor);
                destination = spaces.empty() ? 1 : spaces.back() + 1;
            } else
                destination = hypriso->space_id_to_raw(space);
            const bool center_on_drop = !overview::is_showing();
            // Finish the compositor's drag before moving the window; otherwise
            // its final retiling can undo the workspace drop.
            later_immediate([cid, monitor, destination, center_on_drop](Timer *) {
                if (!hypriso->is_mapped(cid))
                    return;
                const auto before = hypriso->get_active_workspace_id(monitor);
                const int source = hypriso->get_client_workspace_id(cid);
                hypriso->move_to_workspace(cid, destination, false);
                const int after = hypriso->get_client_workspace_id(cid);
                if (center_on_drop && after != -1 && after != source && hypriso->is_floating(cid) && !hypriso->is_fullscreen(cid)) {
                    const auto screen = bounds_monitor(get_monitor(cid));
                    auto window = bounds_client_final(cid);
                    if (screen.w > 0 && screen.h > 0 && window.w > 0 && window.h > 0) {
                        const auto extents = extents_client(cid);
                        const auto width = window.w + extents.left + extents.right;
                        const auto height = window.h + extents.top + extents.bottom;
                        window.x = screen.x + std::max(0.0, (screen.w - width) * .5) + extents.left;
                        window.y = screen.y + std::max(0.0, (screen.h - height) * .5) + extents.top;
                        hypriso->move_resize(cid, window);
                    }
                }
                hypriso->bring_to_front(cid);
                if (switcher_showing) {
                    if (before != after)
                        capture_switcher_workspace(monitor, before);
                    // The landing handoff captures the destination with the window
                    // visible. Avoid a full workspace render with it still hidden.
                    if (landing.cid != cid || landing.snapshot_released)
                        capture_switcher_workspace(monitor, after);
                }
            });
            start_landing(cid, ch);
            if (!overview::is_showing())
                remove_switcher_keep_landing();
            return true;
        }
    }
    return false;
}

void drag_workspace_switcher::on_mouse_move(int x, int y) {
    TRACY_ZONE;
    if (switcher_closing)
        return;
    for (int i = actual_root->children.size() - 1; i >= 0; i--) {
        auto c = actual_root->children[i];
        if (c->custom_type == (int) TYPE::WORKSPACE_SWITCHER) {
            if (!bounds_contains(c->real_bounds, x, y)) {
                if (!drag::dragging() && overview::is_showing()) {
                    //drag_workspace_switcher::close();
                }
            }
            Event event(x, y);
            move_event(c, event);
            update_switcher_damage(c);
        }
    }
    update_drag();
}

void drag_workspace_switcher::force_hold_open(bool state) {
    TRACY_ZONE;
    hold_open = state;
    if (state)
        capture_workspace_thumbnails();
    auto m = mouse();
    drag_workspace_switcher::on_mouse_move(m.x, m.y);
}

void press_to(std::string uuid, float value, float time) {
    TRACY_ZONE;
    for (auto c : actual_root->children) {
        if (c->custom_type == (int) TYPE::WORKSPACE_SWITCHER) {
            for (auto ch : c->children) {
                if (ch->uuid == uuid) {
                    float *pressed = datum<float>(ch, "pressed_amount");
                    animate_switcher(pressed, value, time, ch->lifetime, nullptr, [](float a) { return pull(snapback, a); });
                }
            }
        }
    }
}

void drag_workspace_switcher::press(std::string uuid) {
    TRACY_ZONE;
    static int latest = 0;
    latest++;
    press_to(uuid, 1.0, 130);
    auto latest_copy = latest;
    later(130, [latest_copy, uuid](Timer *) {
        if (latest_copy != latest)
            return;
        press_to(uuid, 0.0, 120);
    });
}
