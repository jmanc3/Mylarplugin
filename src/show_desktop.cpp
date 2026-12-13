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

static bool is_open = false;
static bool opening = false;
static unsigned int lifecycle = 0;
static int closing_gesture_count = -1;
static bool dock_bounced_hidden = false;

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
    const auto generation = ++lifecycle;
    later_immediate([generation](Timer *) {
        if (!opening || generation != lifecycle)
            return;
        for (auto c : actual_root->children) {
            if (c->custom_type != (int) TYPE::CLIENT)
                continue;
            auto cid = *datum<int>(c, "cid");
            hypriso->screenshot_min(cid);
            hypriso->set_animate_to_dock(cid, true);
        }
 
        is_open = true;
        opening = false;
        hypriso->whitelist_on = true;
        damage_all();
        later(20, [generation](Timer *) {
            if (is_open && generation == lifecycle)
                hypriso->simulateMouseMovement();
        });
    });

    later((1000.0f / hypriso->fps(current_rendering_monitor())) * .5, [generation](Timer *t) {
        t->keep_running = is_opened() && generation == lifecycle;
        if (!t->keep_running || !is_open)
            return;
        if (show_desktop::get_scalar() != 1.0) {
            for (auto c : actual_root->children) {
                if (c->custom_type != (int) TYPE::CLIENT)
                    continue;
                auto cid = *datum<int>(c, "cid");
                // hypriso->set_animate_to_dock(cid, true);
                hypriso->screenshot_min(cid);
            }
        }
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
    notify_dock_hidden(false);
    show_desktop::set_scalar(0);
    if (!is_open)
        return;

    damage_all();
    actual_stop();
}

static float conf_scalar = 0.0;

void show_desktop::set_scalar(float scalar) {
    conf_scalar = scalar;
    if (is_opened()) {
        if (scalar >= 0.99f)
            notify_dock_hidden(true);
        else if (scalar <= 0.01f)
            notify_dock_hidden(false);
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
 
        auto bounds = dock::get_location(hypriso->monitor_name(mon_id), cid);
        bounds.w = bounds.h;
        auto monitor_b = bounds_monitor(mon_id);
        bounds.y = monitor_b.h;
        bounds.scale(scale(mon_id));
        
        hypriso->draw_raw_min_thumbnail(cid, bounds, 1.0 - conf_scalar);
    }

    damage_all();
    request_refresh();
}


int minimize_gesture_count = 0;

static void actual_spring_anim(long end, float initialVelocity, float scalar_at_start, float target, int start_count) {
    TRACY_ZONE;
    // Gesture takeover invalidates the closing state along with its animation.
    closing_gesture_count = target == 0.0f ? start_count : -1;
    notify_dock_hidden(target >= 0.5f);
    later((1000.0f / hypriso->fps(current_rendering_monitor())) * .8, [end, initialVelocity, scalar_at_start, target, start_count](Timer *t) {
        t->keep_running = true;
        if (minimize_gesture_count != start_count || !show_desktop::is_opened()) {
            request_refresh();
            t->keep_running = false;
            return;
        }

        const auto elapsed = (get_current_time_in_ms() - end) / 1000.0;
        const auto state = springEvaluate(elapsed, scalar_at_start, target, initialVelocity, {0.345, 1.0});
        const auto scalar = static_cast<float>(state.value);

        if (target == 0.0 && scalar <= 0.001f) {
            conf_scalar = 0.0f;
            show_desktop::stop();
            t->keep_running = false;
            request_refresh();
            return;
        }

        if (target == 1.0 && scalar >= 0.999f) {
            conf_scalar = 1.0f;
            t->keep_running = false;
            request_refresh();
            return;
        }

        conf_scalar = scalar;
        request_refresh();
    });
}

void show_desktop::minimize_animate_out(long start, long end, float y_offset, float scalar_at_start) {
    TRACY_ZONE;
    if (!is_opened())
        return;
    if (scalar_at_start < .01f) {
        stop();
        return;
    }
    minimize_gesture_count++;
    if (scalar_at_start > .99f) {
        set_scalar(1.0f);
        return;
    }
    const auto release = desktop_gesture::release(start, end, y_offset, scalar_at_start);
    actual_spring_anim(end, release.velocity, scalar_at_start, release.target, minimize_gesture_count);
}

void show_desktop::start_animation() {
    TRACY_ZONE;
    start();
    if (!is_opened())
        return;
    minimize_gesture_count++;
    actual_spring_anim(get_current_time_in_ms(), 0.0, get_scalar(), 1.0, minimize_gesture_count);
}

void show_desktop::stop_animation() {
    TRACY_ZONE;
    if (!is_opened())
        return;
    if (opening) {
        stop();
        return;
    }
    minimize_gesture_count++;
    actual_spring_anim(get_current_time_in_ms(), 0.0, get_scalar(), 0.0, minimize_gesture_count);
}
