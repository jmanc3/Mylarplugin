#include "show_desktop.h"
#include "tracy_helper.h"

#include "container.h"
#include "hypriso.h"
#include "dock/dock.h"
#include "heart.h"
#include "overview.h"
#include "snap_assist.h"
#include "spring.h"
#include "desktop_gesture.h"
#include "thumbnail_capture.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <unordered_map>

static bool is_open = false;
static bool opening = false;
static unsigned int lifecycle = 0;
static int closing_gesture_count = -1;
static bool dock_bounced_hidden = false;
static std::unordered_map<int, Bounds> cached_dock_bounds;
static thumbnail_capture::History capture_history;
static constexpr long fast_capture_ms = 20;
static constexpr double show_desktop_spring_response = 0.31;

static double max_monitor_render_ms() {
    double worst = 0.0;
    for (auto m : actual_monitors)
        worst = std::max(worst, hypriso->last_render_ms(*datum<int>(m, "cid")));
    return worst;
}

static double min_monitor_frame_budget_ms() {
    double best = 1000.0 / 60.0;
    for (auto m : actual_monitors) {
        const double fps = std::max(1.0, static_cast<double>(hypriso->fps(*datum<int>(m, "cid"))));
        best = std::min(best, 1000.0 / fps);
    }
    return best;
}

static long capture_thumbnails(bool initial) {
    TRACY_ZONE;
    const auto active_workspaces = thumbnail_capture::active_workspaces();
    thumbnail_capture::Batch batch(capture_history, max_monitor_render_ms(), min_monitor_frame_budget_ms(),
                                   initial, fast_capture_ms, active_workspaces);

    for (int i = (int) actual_root->children.size() - 1; i >= 0; i--) {
        auto c = actual_root->children[i];
        if (c->custom_type != (int) TYPE::CLIENT)
            continue;
        const int cid = *datum<int>(c, "cid");
        if (hypriso->is_hidden(cid) || is_slept(cid))
            continue;
        if (!hypriso->is_window_workspace_visible(cid))
            continue;
        const bool missing = !hypriso->has_min_thumbnail(cid);
        const bool dirty = hypriso->is_min_dirty(cid);
        batch.add(cid, false, {}, missing, dirty, !initial);
    }

    bool captured_any = false;
    for (const auto &candidate : batch.ordered_candidates()) {
        if (batch.defer_capture(candidate.tier == 0 || batch.is_primary(candidate.cid)))
            break;
        hypriso->screenshot_min(candidate.cid);
        batch.record(candidate.cid, get_current_time_in_ms());
        captured_any = true;
    }
    if (!initial && captured_any)
        damage_all();

    return batch.finish();
}

struct ShowDesktopSpring {
    bool active = false;
    std::chrono::steady_clock::time_point start;
    float from = 0.0f;
    float target = 0.0f;
    float velocity = 0.0f;
    SpringParams params = {show_desktop_spring_response, 1.0};
    int start_count = 0;
};
static ShowDesktopSpring spring_anim;

static void notify_dock_hidden(bool hidden) {
    if (dock_bounced_hidden == hidden)
        return;
    dock_bounced_hidden = hidden;
    for (auto c : actual_root->children) {
        if (c->custom_type != (int) TYPE::CLIENT)
            continue;
        auto cid = *datum<int>(c, "cid");
        if (hypriso->is_hidden(cid) || is_slept(cid))
            continue;
        if (!hypriso->is_window_workspace_visible(cid))
            continue;
        dock::on_hidden(cid, hidden);
    }
}

bool show_desktop::is_opened() {
    return is_open || opening;
}

bool show_desktop::is_closing() {
    return is_opened() && closing_gesture_count == minimize_gesture_count;
}

void show_desktop::start() {
    TRACY_ZONE;
    if (is_opened() || overview::is_showing() || snap_assist::is_showing())
        return;
    bool any_client_visible = false;
    for (auto c : actual_root->children) {
        if (c->custom_type == (int) TYPE::CLIENT) {
            auto cid = *datum<int>(c, "cid");
            if (!hypriso->is_hidden(cid) && !is_slept(cid))
                any_client_visible = true;
        }
    }
    if (!any_client_visible)
        return;
    
    opening = true;
    spring_anim.active = false;
    const auto generation = ++lifecycle;
    later_immediate([generation](Timer *) {
        if (!opening || generation != lifecycle)
            return;
        cached_dock_bounds.clear();
        std::unordered_map<int, std::map<int, Bounds>> monitor_locations;
        for (auto m : actual_monitors) {
            const int mid = *datum<int>(m, "cid");
            monitor_locations[mid] = dock::try_get_locations(hypriso->monitor_name(mid));
        }

        for (auto c : actual_root->children) {
            if (c->custom_type != (int) TYPE::CLIENT)
                continue;
            auto cid = *datum<int>(c, "cid");
            if (hypriso->is_hidden(cid) || is_slept(cid))
                continue;
            if (!hypriso->is_window_workspace_visible(cid))
                continue;

            hypriso->set_animate_to_dock(cid, true);

            const int mon_id = get_monitor(cid);
            const auto mon_b = bounds_monitor(mon_id);
            Bounds b = {(mon_b.w - 100.0) * 0.5, mon_b.h, 100.0, 100.0};
            auto mon_it = monitor_locations.find(mon_id);
            if (mon_it != monitor_locations.end()) {
                auto loc_it = mon_it->second.find(cid);
                if (loc_it != mon_it->second.end()) {
                    b = loc_it->second;
                    b.w = b.h;
                    b.y = mon_b.h;
                }
            }
            b.scale(scale(mon_id));
            cached_dock_bounds[cid] = b;
        }
        capture_thumbnails(true);

        is_open = true;
        opening = false;
        hypriso->whitelist_on = true;
        damage_all();
        later(20, [generation](Timer *) {
            if (is_open && generation == lifecycle)
                hypriso->simulateMouseMovement();
        });
    });

    const long initial_capture_delay = std::clamp(std::lround(min_monitor_frame_budget_ms()), 4L, fast_capture_ms);
    later(initial_capture_delay, [generation](Timer *t) {
        t->keep_running = is_opened() && generation == lifecycle;
        if (!t->keep_running || !is_open)
            return;
        if (show_desktop::get_scalar() >= 1.0f) {
            t->delay = 50.0f;
            return;
        }
        t->delay = static_cast<float>(capture_thumbnails(false));
    });
}

static void actual_stop() {
    TRACY_ZONE;
    is_open = false;
    hypriso->whitelist_on = false;
    hypriso->render_whitelist.clear();
    for (auto c : actual_root->children) {
        if (c->custom_type != (int) TYPE::CLIENT)
            continue;
        auto cid = *datum<int>(c, "cid");
        hypriso->set_animate_to_dock(cid, false);
    }
    damage_all();
}

void show_desktop::stop() {
    TRACY_ZONE;
    minimize_gesture_count++;
    lifecycle++;
    opening = false;
    spring_anim.active = false;
    cached_dock_bounds.clear();
    notify_dock_hidden(false);
    show_desktop::set_scalar(0);
    if (!is_open)
        return;

    damage_all();
    actual_stop();
}

static float conf_scalar = 0.0;

void show_desktop::set_scalar(float scalar) {
    const float next = std::clamp(scalar, 0.0f, 1.0f);
    const bool changed = next != conf_scalar;
    conf_scalar = next;
    spring_anim.active = false;
    if (is_opened()) {
        if (next >= 0.99f)
            notify_dock_hidden(true);
        else if (next <= 0.01f)
            notify_dock_hidden(false);
        if (changed)
            damage_all();
    }
}

float show_desktop::get_scalar() {
    return conf_scalar;
}

void show_desktop::render() {
    TRACY_ZONE;
    if (!is_open || show_desktop::get_scalar() == 1.0)
        return;
    
    auto current_monitor = current_rendering_monitor();
    auto current_workspace_id = hypriso->get_active_workspace_id(current_monitor);

    for (int i = actual_root->children.size() - 1; i >= 0; i--) {
        auto c = actual_root->children[i];
        if (c->custom_type != (int) TYPE::CLIENT)
            continue;
            
        auto cid = *datum<int>(c, "cid");
        if (hypriso->is_hidden(cid) || is_slept(cid))
            continue;

        auto mon_id = get_monitor(cid);
        if (mon_id != current_monitor)
            continue;
        
        auto cl_id = hypriso->get_active_workspace_id_client(cid);
        if (cl_id != current_workspace_id)
            continue;
 
        Bounds bounds;
        auto cached = cached_dock_bounds.find(cid);
        if (cached != cached_dock_bounds.end()) {
            bounds = cached->second;
        } else {
            auto monitor_b = bounds_monitor(mon_id);
            bounds = {(monitor_b.w - 100.0) * 0.5, monitor_b.h, 100.0, 100.0};
            bounds.scale(scale(mon_id));
        }

        hypriso->draw_raw_min_thumbnail(cid, bounds, 1.0 - conf_scalar);
    }
}


int minimize_gesture_count = 0;

static void actual_spring_anim(float initialVelocity, float scalar_at_start, float target, int start_count) {
    TRACY_ZONE;
    // Gesture takeover invalidates the closing state along with its animation.
    closing_gesture_count = target == 0.0f ? start_count : -1;
    notify_dock_hidden(target >= 0.5f);
    spring_anim.active = true;
    spring_anim.start = std::chrono::steady_clock::now();
    spring_anim.from = scalar_at_start;
    spring_anim.target = target;
    spring_anim.velocity = initialVelocity;
    spring_anim.params = {show_desktop_spring_response, 1.0};
    spring_anim.start_count = start_count;
    damage_all();
    request_refresh();
}

bool show_desktop::needs_frame(int monitor) {
    (void) monitor;
    return spring_anim.active && is_opened() && !hypriso->rendering_snapshot();
}

void show_desktop::advance_frame(int monitor) {
    (void) monitor;
    if (!spring_anim.active || hypriso->rendering_snapshot())
        return;
    TRACY_ZONE;
    if (minimize_gesture_count != spring_anim.start_count || !is_opened()) {
        spring_anim.active = false;
        return;
    }
    if (!is_open) {
        damage_all();
        return;
    }

    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - spring_anim.start).count();
    const auto state = springEvaluate(elapsed, spring_anim.from, spring_anim.target, spring_anim.velocity, spring_anim.params);
    const float scalar = std::clamp(static_cast<float>(state.value), 0.0f, 1.0f);
    const bool settled = std::abs(state.value - spring_anim.target) <= 0.001 && std::abs(state.velocity) <= 0.02;

    if (settled) {
        const float target = spring_anim.target;
        spring_anim.active = false;
        if (target == 0.0f) {
            conf_scalar = 0.0f;
            show_desktop::stop();
            hypriso->restore_focus_after_show_desktop();
            return;
        }
        conf_scalar = 1.0f;
        damage_all();
        return;
    }

    conf_scalar = scalar;
    damage_all();
}

void show_desktop::minimize_animate_out(float release_velocity, float y_offset, float scalar_at_start) {
    TRACY_ZONE;
    if (!is_opened())
        return;
    if (scalar_at_start < .01f && release_velocity <= 0.0f) {
        stop();
        hypriso->restore_focus_after_show_desktop();
        return;
    }
    minimize_gesture_count++;
    if (scalar_at_start > .99f && release_velocity >= 0.0f) {
        set_scalar(1.0f);
        return;
    }
    const auto release = desktop_gesture::release(release_velocity, y_offset, scalar_at_start);
    actual_spring_anim(release.velocity, scalar_at_start, release.target, minimize_gesture_count);
}

void show_desktop::start_animation(float initial_velocity) {
    TRACY_ZONE;
    start();
    if (!is_opened())
        return;
    minimize_gesture_count++;
    actual_spring_anim(std::clamp(initial_velocity, -4.5f, 4.5f), get_scalar(), 1.0f, minimize_gesture_count);
}

void show_desktop::stop_animation() {
    TRACY_ZONE;
    if (!is_opened())
        return;
    if (opening) {
        stop();
        hypriso->restore_focus_after_show_desktop();
        return;
    }
    minimize_gesture_count++;
    actual_spring_anim(0.0f, get_scalar(), 0.0f, minimize_gesture_count);
}
