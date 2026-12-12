#include "drag.h"
#include "tracy_helper.h"

#include "heart.h"
#include "defer.h"
#include "snap_preview.h"
#include "snap_assist.h"
#include "drag_workspace_switcher.h"

#include <string>
#include <cmath>

struct DraggingData {
    int cid = -1;
    Bounds mouse_start;
    Bounds bounds_start;
};

DraggingData *data = nullptr;

void drag::begin(int cid) {
    TRACY_ZONE;
    if (!hypriso->is_floating(cid)) {
        hypriso->do_default_drag(cid);
        return;
    }
    drag_workspace_switcher::open();
    //notify(fz("wants no decorations {}", hypriso->requested_client_side_decorations(cid)));
    delete data;
    data = new DraggingData;
    data->cid = cid;
    data->mouse_start = mouse();
    clear_snap_groups(cid); 
    if (hypriso->can_maximize(cid))
        snap_preview::on_drag_start(cid, data->mouse_start.x, data->mouse_start.y);
    auto c = get_cid_container(cid);
    if (*datum<bool>(c, "drag_from_titlebar")) {
        data->mouse_start = *datum<Bounds>(c, "initial_click_position");
    }
    auto client_snapped = datum<bool>(c, "snapped");
    if (*client_snapped) {
        data->bounds_start = bounds_client(cid);

        *client_snapped = false;
        hypriso->should_round(cid, true);

        auto client_pre_snap_bounds = *datum<Bounds>(c, "pre_snap_bounds");
        //data->bounds_start.w = client_pre_snap_bounds.w;
        //data->bounds_start.h = client_pre_snap_bounds.h;

        auto b = data->bounds_start;
        auto MOUSECOORDS = data->mouse_start;
        auto mb = bounds_monitor(get_monitor(cid));

        float perc = (MOUSECOORDS.x - b.x) / b.w;
        bool window_left_side = b.x < mb.x + b.w * .5;
        bool click_left_side = perc <= .5;
        float size_from_left = b.w * perc;
        float size_from_right = b.w - size_from_left;
        bool window_smaller_after = b.w > client_pre_snap_bounds.w;
        float x = MOUSECOORDS.x - (perc * (client_pre_snap_bounds.w)); // perc based relocation
        log(fz("{} {} {} {} {} {} {}", perc, window_left_side, click_left_side, size_from_left, size_from_right, window_smaller_after, x));
        // keep window fully on screen
        if (!window_smaller_after) {
            if (click_left_side) {
                if (window_left_side) {
                    x = MOUSECOORDS.x - size_from_left;
                } else {
                    x = MOUSECOORDS.x - client_pre_snap_bounds.w + size_from_right;
                }
            } else {
                if (window_left_side) {
                    x = b.x;
                } else {
                    x = MOUSECOORDS.x - client_pre_snap_bounds.w + size_from_right;
                }
            }
        } else {
            // if offset larger than resulting window use percentage
        }

        hypriso->move_resize(cid, 
            x, 
            b.y, 
            client_pre_snap_bounds.w, 
            client_pre_snap_bounds.h);
        
        data->bounds_start = bounds_client(cid);
    } else {
        data->bounds_start = bounds_client(cid);
    }
    drag::motion(cid);
    drag_workspace_switcher::begin_drag(cid);
    hypriso->damage_entire(get_monitor(cid));
}

void drag::motion(int cid) {
    TRACY_ZONE;
    if (!data)
        return;
    auto mouse_current = mouse();
    auto diff_x = mouse_current.x - data->mouse_start.x;
    auto diff_y = mouse_current.y - data->mouse_start.y;
    auto new_bounds = data->bounds_start;
    new_bounds.x += diff_x;
    new_bounds.y += diff_y;
    // notify_effects keeps window effects (wobble) in sync with plugin-driven drags,
    // which bypass the core drag controller that normally reports position updates.
    hypriso->move_resize(cid, new_bounds, true, true, true);
    { // damage 
        Bounds b = bounds_full_client(cid);
        static Bounds p = b;
        b.grow(20);
        hypriso->damage_box(b);
        hypriso->damage_box(p);
        p = b;
    }

    if (hypriso->can_maximize(cid))
        snap_preview::on_drag(cid, mouse_current.x, mouse_current.y);
}

// TODO: multi-monitor broken
// I don't think it's mon, it's workspace that we have to worry about
void drag::snap_window(int snap_mon, int cid, int pos) {
    TRACY_ZONE;
    if (snap_mon == -1)
        return;
    auto c = get_cid_container(cid);
    if (!c) return;
    if (pos != (int) SnapPosition::NONE && !hypriso->can_maximize(cid))
        return;

    auto snapped = datum<bool>(c, "snapped");
    
    if (!(*snapped) && pos == (int) SnapPosition::NONE) // no need to unsnap
        return;

    if (get_monitor(cid) != snap_mon) {
        const auto workspace = hypriso->get_active_workspace(snap_mon);
        if (workspace == -1)
            return;
        hypriso->move_to_workspace(cid, workspace, false);
    }

    if (*snapped) {
        // perform unsnap
        *snapped = false; 
        auto p = *datum<Bounds>(c, "pre_snap_bounds");
        auto mon = snap_mon;
        auto bounds = bounds_reserved_monitor(mon);
        p.x = bounds.x + bounds.w * .5 - p.w * .5; 
        if (p.x < bounds.x)
            p.x = bounds.x;
        p.y = bounds.y + bounds.h * .5 - p.h * .5; 
        if (p.y < bounds.y)
            p.y = bounds.y;
        hypriso->move_resize(cid, p.x, p.y, p.w, p.h, false);
        hypriso->should_round(cid, true);
        clear_snap_groups(cid);
    } else {
        auto p = snap_position_to_bounds(snap_mon, (SnapPosition) pos);

        // perform snap
        *snapped = true; 
        *datum<Bounds>(c, "pre_snap_bounds") = bounds_client(cid);
        *datum<int>(c, "snap_type") = pos;
        
        if (hypriso->has_decorations(cid)) {
            hypriso->move_resize(cid, p.x, p.y + titlebar_h, p.w, p.h - titlebar_h, false);
        } else {
            hypriso->move_resize(cid, p.x, p.y, p.w, p.h, false);
        }
        hypriso->should_round(cid, false); 
    }
    hypriso->damage_entire(snap_mon);
    update_restore_info_for(cid, true);

    // This is so that windows that are being moved get unhovered my mouse
    later(10, [times = 0](Timer *t) mutable {
        t->keep_running = ++times <= 20;
        if (hypriso->on_mouse_move) {
            auto m = mouse();
            hypriso->on_mouse_move(0, m.x, m.y);
        }
    });
}

void drag::end(int cid) {
    TRACY_ZONE;
    later_immediate([](Timer *) {
        if (!drag::dragging())
            drag_workspace_switcher::close_visually();
    });
    const bool dropped_on_workspace = drag_workspace_switcher::drop_window(cid);
    drag_workspace_switcher::end_drag(cid);

    delete data;
    data = nullptr;

    int mon = hypriso->monitor_from_cursor();
    auto m = mouse();
    auto pos = dropped_on_workspace ? SnapPosition::NONE : mouse_to_snap_position(mon, m.x, m.y);
    if (!hypriso->can_maximize(cid))
        pos = SnapPosition::NONE;
    if (dropped_on_workspace)
        snap_preview::cancel(cid);
    else
        snap_preview::on_drag_end(cid, m.x, m.y, (int) pos);
    if (pos != SnapPosition::NONE) {
        auto snap_edge_animation = datum<float>(actual_root, "snap_edge_animation");
        *snap_edge_animation = 0.0;
        animate(snap_edge_animation, 1.0, 600, actual_root->lifetime);
        *datum<int>(actual_root, "snap_edge_animation_mon") = mon;
        *datum<float>(actual_root, "snap_edge_animation_x") = m.x;
        *datum<float>(actual_root, "snap_edge_animation_y") = m.y;
    }
    snap_window(mon, cid, (int) pos);
    *datum<long>(actual_root, "drag_end_time") = get_current_time_in_ms();

    drag::merge_client_into_existant_groups(cid, true);
}

void drag::merge_client_into_existant_groups(int cid, bool create_snap_assist_if_needed) {
    TRACY_ZONE;
    if (auto c = get_cid_container(cid)) {
        *datum<bool>(c, "drag_from_titlebar") = false;
        bool is_snapped = *datum<bool>(c, "snapped");
        if (!(is_snapped)) {
            update_restore_info_for(cid);
        } else {
            //return;
            bool create_snap_helper = true;
            // attempt to merge
            // find first top to bottom snapped client that is not self
            // if not mergeble, don't do anything special
            // if can be merged, then merge by adding to itself and other to each other groups
            for (auto ch : actual_root->children) {
                if (ch->custom_type == (int)TYPE::CLIENT) {
                    auto other_cdata = (ClientInfo*)ch->user_data;
                    auto othercid = *datum<int>(ch, "cid");
                    if (othercid == cid)
                        continue; // skip self
                    auto other_client = get_cid_container(othercid);
                    if (!(*datum<bool>(other_client, "snapped")))
                        continue; // skip non snapped
                    std::vector<int> ids;
                    ids.push_back(othercid);
                    for (auto grouped_id : other_cdata->grouped_with)
                        ids.push_back(grouped_id);
                    bool mergable = groupable(((SnapPosition)*datum<int>(c, "snap_type")), ids);
                    if (mergable) {
                        add_to_snap_group(cid, othercid, other_cdata->grouped_with);
                        create_snap_helper = false;
                    } else {
                        // if first merge attempt fails, we don't seek deeper layers
                        break;
                    }
                }
            }

            if (create_snap_assist_if_needed && create_snap_helper)
                snap_assist::open(get_monitor(cid), cid);
        }
    }
}

bool drag::dragging() {
    if (!data)
        return false;
    return data->cid != -1;
}

int drag::drag_window() {
    if (!data)
        return -1;
    return data->cid;
}
