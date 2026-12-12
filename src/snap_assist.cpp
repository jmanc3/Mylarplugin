
#include "snap_assist.h"
#include "tracy_helper.h"

#include "heart.h"
#include "thumbnail_capture.h"
#include "events.h"
#include "titlebar.h"
#include "dock/dock.h"
#include "icons.h"
#include "layout_thumbnails.h"
#include "overview.h"

#include <algorithm>
#include <climits>

static bool skip_close = false;
static unsigned int lifecycle = 0;

struct HelperData : UserData {
    bool showing = false;
    int cid = 0;
    int lowest_group_cid = cid;
    int workspace = -1;
    int index = 0;
    int monitor = 0;
    SnapPosition pos;
    long time_mouse_in = 0;
    long time_mouse_out = 0;

    bool closing = false; // is closing
    float visibility = 1.0;

    float scroll_amount = 0;

    long slide_start;
    bool should_slide = false;
    SnapPosition came_from; // For slide
    bool painted_pre_windows = false;
};

static bool same_visible_workspace(const HelperData *helper_data, int second_cid) {
    TRACY_ZONE;
    const int live_workspace = hypriso->get_client_workspace(helper_data->cid);
    const int first_workspace = live_workspace != -1 ? live_workspace : helper_data->workspace;
    if (first_workspace != -1 && first_workspace == hypriso->get_client_workspace(second_cid))
        return true;

    const bool first_on_visible = live_workspace != -1
        ? (get_monitor(helper_data->cid) == helper_data->monitor && hypriso->is_window_workspace_visible(helper_data->cid))
        : (first_workspace != -1 && first_workspace == hypriso->get_active_workspace_id(helper_data->monitor));
    return first_on_visible && get_monitor(second_cid) == helper_data->monitor &&
        hypriso->is_window_workspace_visible(second_cid);
}

static bool anchor_will_render(int cid, int monitor) {
    TRACY_ZONE;
    if (cid == -1)
        return false;
    return hypriso->is_mapped(cid) &&
        !hypriso->is_hidden(cid) &&
        !is_slept(cid) &&
        get_monitor(cid) == monitor &&
        hypriso->is_window_workspace_visible(cid);
}

static int resolve_render_anchor(const HelperData *data, int exclude_cid = -1) {
    TRACY_ZONE;
    // Always pick the lowest rendering whitelisted window in the current stacking order
    // (bottom-to-top) so snap assist never renders above any member of the snap group
    // after new windows are snapped in or focus reorders the group.
    for (auto actual_cid : get_window_stacking_order()) {
        if (actual_cid == exclude_cid)
            continue;
        for (auto wid : hypriso->render_whitelist) {
            if (wid == actual_cid && anchor_will_render(actual_cid, data->monitor))
                return actual_cid;
        }
    }
    return -1;
}

static constexpr SpringParams snap_assist_spring = {0.23, 1.0};

static float fade_in_time() {
    static float amount = 250;
    return hypriso->get_varfloat("plugin:mylardesktop:snap_helper_fade_in", amount);
}

static RGBA color_titlebar_focused() {
    static RGBA default_color("ffffffff");
    return hypriso->get_varcolor("plugin:mylardesktop:titlebar_focused_color", default_color);
}
static RGBA color_titlebar_unfocused() {
    static RGBA default_color("f0f0f0ff");
    return hypriso->get_varcolor("plugin:mylardesktop:titlebar_unfocused_color", default_color);
}
static RGBA color_titlebar_text_focused() {
    static RGBA default_color("000000ff");
    return hypriso->get_varcolor("plugin:mylardesktop:titlebar_focused_text_color", default_color);
}
static RGBA color_titlebar_text_unfocused() {
    static RGBA default_color("303030ff");
    return hypriso->get_varcolor("plugin:mylardesktop:titlebar_unfocused_text_color", default_color);
}
static float titlebar_button_ratio() {
    return hypriso->get_varfloat("plugin:mylardesktop:titlebar_button_ratio", 1.4375f);
}
static float titlebar_text_h() {
    return hypriso->get_varfloat("plugin:mylardesktop:titlebar_text_h", 15);
}
static float titlebar_icon_h() {
    return hypriso->get_varfloat("plugin:mylardesktop:titlebar_icon_h", 21);
}
static float titlebar_button_icon_h() {
    return hypriso->get_varfloat("plugin:mylardesktop:titlebar_button_icon_h", 13);
}
static RGBA titlebar_closed_button_bg_hovered_color() {
    static RGBA default_color("rgba(ff0000ff)");
    return hypriso->get_varcolor("plugin:mylardesktop:titlebar_closed_button_bg_hovered_color", default_color);
}
static RGBA titlebar_closed_button_bg_pressed_color() {
    static RGBA default_color("rgba(0000ffff)");
    return hypriso->get_varcolor("plugin:mylardesktop:titlebar_closed_button_bg_pressed_color", default_color);
}
static RGBA titlebar_closed_button_icon_color_hovered_pressed() {
    static RGBA default_color("rgba(999999ff)");
    return hypriso->get_varcolor("plugin:mylardesktop:titlebar_closed_button_icon_color_hovered_pressed", default_color);
}

static RGBA color_sel_color() {
    static RGBA default_color("99eeff25");
    return hypriso->get_varcolor("plugin:mylardesktop:sel_color", default_color);
}

static RGBA color_sel_border_color() {
    static RGBA default_color("99eeffff");
    return hypriso->get_varcolor("plugin:mylardesktop:sel_border_color", default_color);
}

// {"anchors":[{"x":0,"y":1},{"x":1,"y":0}],"controls":[{"x":0.2623426374390541,"y":0.28518519931369357}]}
std::vector<float> slidetopos = { 0.000, 0.044, 0.085, 0.123, 0.159, 0.193, 0.225, 0.256, 0.285, 0.313, 0.340, 0.365, 0.390, 0.414, 0.436, 0.458, 0.480, 0.500, 0.520, 0.539, 0.557, 0.575, 0.593, 0.610, 0.626, 0.642, 0.657, 0.672, 0.687, 0.701, 0.715, 0.728, 0.741, 0.754, 0.766, 0.778, 0.790, 0.802, 0.813, 0.824, 0.834, 0.845, 0.855, 0.865, 0.874, 0.884, 0.893, 0.902, 0.910, 0.919, 0.927, 0.935, 0.943, 0.951, 0.958, 0.966, 0.973, 0.980, 0.987, 0.993, 1.000 };

// {"anchors":[{"x":0,"y":1},{"x":0.4,"y":0.4},{"x":1,"y":0}],"controls":[{"x":0.25099658672626207,"y":0.7409722222222223},{"x":0.6439499918619792,"y":0.007916683620876747}]}
std::vector<float> slidetopos2 = { 0.000, 0.044, 0.085, 0.123, 0.159, 0.193, 0.225, 0.256, 0.285, 0.313, 0.340, 0.365, 0.390, 0.414, 0.436, 0.458, 0.480, 0.500, 0.520, 0.539, 0.557, 0.575, 0.593, 0.610, 0.626, 0.642, 0.657, 0.672, 0.687, 0.701, 0.715, 0.728, 0.741, 0.754, 0.766, 0.778, 0.790, 0.802, 0.813, 0.824, 0.834, 0.845, 0.855, 0.865, 0.874, 0.884, 0.893, 0.902, 0.910, 0.919, 0.927, 0.935, 0.943, 0.951, 0.958, 0.966, 0.973, 0.980, 0.987, 0.993, 1.000 };

// {"anchors":[{"x":0,"y":1},{"x":1,"y":0}],"controls":[{"x":0.4484324841621595,"y":0.10111109415690105}]}
std::vector<float> slidetopos2fade = { 0.000, 0.044, 0.085, 0.123, 0.159, 0.193, 0.225, 0.256, 0.285, 0.313, 0.340, 0.365, 0.390, 0.414, 0.436, 0.458, 0.480, 0.500, 0.520, 0.539, 0.557, 0.575, 0.593, 0.610, 0.626, 0.642, 0.657, 0.672, 0.687, 0.701, 0.715, 0.728, 0.741, 0.754, 0.766, 0.778, 0.790, 0.802, 0.813, 0.824, 0.834, 0.845, 0.855, 0.865, 0.874, 0.884, 0.893, 0.902, 0.910, 0.919, 0.927, 0.935, 0.943, 0.951, 0.958, 0.966, 0.973, 0.980, 0.987, 0.993, 1.000 };

static float snap_assist_curve(float x) {
    return 1.0f - pull(slidetopos, 1.0f - x);
}

void do_snap(int snap_mon, int cid, int target_workspace, int pos, Bounds start_pos) {
    TRACY_ZONE;
    if (snap_mon == -1)
        return;
    auto c = get_cid_container(cid);
    if (!c) return;

    auto snapped = datum<bool>(c, "snapped");
    if (!*snapped)
        *datum<Bounds>(c, "pre_snap_bounds") = bounds_client(cid);

    *snapped = true;
    *datum<int>(c, "snap_type") = pos;

    auto p = snap_position_to_bounds(snap_mon, (SnapPosition) pos);
    {
        auto s = start_pos;
        hypriso->move_resize(cid, s.x, s.y, s.w, s.h, true);
    }
    if (target_workspace != -1 && hypriso->get_client_workspace(cid) != target_workspace)
        hypriso->move_to_workspace(cid, target_workspace);
    hypriso->whitelist_on = true;
    hypriso->render_whitelist.push_back(cid);
    if (hypriso->has_decorations(cid)) {
        hypriso->move_resize(cid, p.x, p.y + titlebar_h, p.w, p.h - titlebar_h, false);
    } else {
        hypriso->move_resize(cid, p.x, p.y, p.w, p.h, false);
    }
    hypriso->should_round(cid, false);
    skip_close = true;
    hypriso->bring_to_front(cid, true);
}

bool part_of_group(int o, int cid) {
    TRACY_ZONE;
    if (cid == o)
        return true;
    
    if (auto c = get_cid_container(cid)) {
        auto data = (ClientInfo *) c->user_data;
        for (auto other : data->grouped_with) {
            if (other == o) {
                return true;
            }
        }
    }

    return false;
}

struct SnapThumb : UserData {
    int cid = 0;
    long creation_time = 0;
};

void remove_all_of_cid(int close_cid) {
    TRACY_ZONE;
    for (int i = actual_root->children.size() - 1; i >= 0; i--) {
       auto child = actual_root->children[i];
       if (child->custom_type == (int) TYPE::SNAP_HELPER) {
           for (int snap_i = child->children.size() - 1; snap_i >= 0; snap_i--) {
               auto snap = child->children[snap_i];
               auto snap_data = (SnapThumb *) snap->user_data;
               if (snap_data->cid == close_cid) {
                   delete snap;
                   child->children.erase(child->children.begin() + snap_i);
               }
           }
       }
    }    
}

void possibly_close_if_none_left() {
    TRACY_ZONE;
    bool any_seen = false;
    for (int i = actual_root->children.size() - 1; i >= 0; i--) {
       auto child = actual_root->children[i];
       if (child->custom_type == (int) TYPE::SNAP_HELPER) {
           if (!child->children.empty()) {
               any_seen = true;
           }
       }
    }
    if (!any_seen) {
        snap_assist::close(true);
    }
}
    
void snap_helper_pre_layout(Container *actual_root_m, Container *c, const Bounds &b, int monitor, SnapPosition pos) {
    TRACY_ZONE;
    auto s = scale(monitor);
    auto bounds = snap_position_to_bounds(monitor, pos);
    bounds.grow(-8 * s);
    c->wanted_bounds = bounds;
    c->real_bounds = bounds;
    auto helper_data = (HelperData *) c->user_data;

    {
        auto order = get_window_stacking_order();
        std::erase_if(order, [](int id) { return !hypriso->can_maximize(id); });
        std::reverse(order.begin(), order.end());
        std::stable_sort(order.begin(), order.end(),
            [monitor](int a, int b) {
                const bool a_on = get_monitor(a) == monitor && hypriso->is_window_workspace_visible(a);
                const bool b_on = get_monitor(b) == monitor && hypriso->is_window_workspace_visible(b);
                return b_on && !a_on;
            }
        );

        std::vector<int> add;
        std::vector<int> remove;
        
        for (auto ch : c->children) {
            bool found = false;
            auto data = (SnapThumb *) ch->user_data;
            for (auto o : order)
                if (o == data->cid)
                    found = true;

            if (!found)
                remove.push_back(data->cid);
        }

        for (auto o : order) {
            bool found = false;
            for (auto ch : c->children) {
                auto data = (SnapThumb *) ch->user_data;
                if (o == data->cid)
                    found = true;
            }
            if (!found) {
                if (hypriso->alt_tabbable(o) && !part_of_group(o, helper_data->cid)) {
                    add.push_back(o);
                }
            }
        }

        for (int i = c->children.size() - 1; i >= 0; i--) {
            auto ch = c->children[i];
            auto data = (SnapThumb *) ch->user_data;
            for (auto o : remove) {
                if (o == data->cid) {
                    delete ch;
                    c->children.erase(c->children.begin() + i);
                    break;
                }
            }
        }

        //std::reverse(add.begin(), add.end());

        for (auto o : add) {
            auto thumb = c->child(::absolute, 40, 40);
            auto data = new SnapThumb;
            data->cid = o;
            data->creation_time = get_current_time_in_ms();
            thumb->user_data = data;
            thumb->when_clicked = paint {
                auto parent_data = (HelperData *) c->parent->user_data;
                if (parent_data->closing)
                    return;
                auto data = (SnapThumb *) c->user_data;
                if (!hypriso->can_maximize(data->cid))
                    return;
                hypriso->set_hidden(data->cid, false);
                auto close_cid = data->cid;
                auto b = c->real_bounds;
                auto s = scale(parent_data->monitor);
                b.y += titlebar_h * s;
                b.h -= titlebar_h * s;
                skip_close = true;
                const int target_workspace = hypriso->get_client_workspace(parent_data->cid);
                do_snap(parent_data->monitor, data->cid, target_workspace, (int) parent_data->pos, b);
                auto snap_edge_animation = datum<float>(actual_root, "snap_edge_animation");
                *snap_edge_animation = 0.0;
                spring_animate(snap_edge_animation, 1.0, 450, actual_root->lifetime);
                *datum<int>(actual_root, "snap_edge_animation_mon") = get_monitor(data->cid);
                auto mou = mouse();
                *datum<float>(actual_root, "snap_edge_animation_x") = mou.x;
                *datum<float>(actual_root, "snap_edge_animation_y") = mou.y;
                
                if (auto other_c = get_cid_container(parent_data->cid)) {
                    auto other_cdata = (ClientInfo *) other_c->user_data;
                    add_to_snap_group(data->cid, parent_data->cid, other_cdata->grouped_with);
                }

                later_immediate([parent_data, close_cid, generation = lifecycle](Timer *) {
                    if (generation != lifecycle)
                        return;
                    skip_close = false;
                    auto came_from = SnapPosition::NONE;
                    for (int i = actual_root->children.size() - 1; i >= 0; i--) {
                       auto child = actual_root->children[i];
                       auto child_data = (HelperData *) child->user_data;
                       if (child->custom_type == (int) TYPE::SNAP_HELPER && parent_data == child_data && child_data->showing) {
                           came_from = child_data->pos;
                           delete child;
                           actual_root->children.erase(actual_root->children.begin() + i);
                       }
                    }

                    remove_all_of_cid(close_cid);

                    for (int i = actual_root->children.size() - 1; i >= 0; i--) {
                       auto child = actual_root->children[i];
                       auto child_data = (HelperData *) child->user_data;
                       if (child->custom_type == (int) TYPE::SNAP_HELPER) {
                           child_data->showing = true;
                           child_data->came_from = came_from;
                           child->interactable = true;
                           child_data->slide_start = get_current_time_in_ms();
                           child_data->should_slide = true;
                           break;
                       }
                    }
                    possibly_close_if_none_left();
                    for (auto m : actual_monitors)
                        hypriso->damage_entire(*datum<int>(m, "cid"));
                });
            };
            thumb->when_paint = [](Container *actual_root, Container *c) {
                auto root = get_rendering_root();
                if (!root) return;
                auto [rid, s, stage, active_id] = roots_info(actual_root, root);
                renderfix
                auto parent_data = (HelperData *) c->parent->user_data;
                auto data = (SnapThumb *) c->user_data;
                auto cid = data->cid;
                auto ratioscalar = .53;
                if (parent_data->pos != SnapPosition::LEFT && parent_data->pos != SnapPosition::RIGHT) {
                    ratioscalar *= 1.15;
                }
                //float alpha = ((float) (get_current_time_in_ms() - parent_data->creation_time)) / (450.0f * ratioscalar);
                float alpha = parent_data->visibility;
                float fadea = alpha;
                bool start_at_final_position =
                    !same_visible_workspace(parent_data, cid) || hypriso->is_hidden(cid);
                if (hypriso->has_decorations(cid) && !start_at_final_position)
                    fadea = 1.0;
                    
                if (parent_data->should_slide) {
                    fadea = ((float) (get_current_time_in_ms() - parent_data->slide_start)) / (650.0f * ratioscalar);
                    if (fadea > 1.0)
                        fadea = 1.0;
                    fadea = pull(slidetopos2fade, fadea);
                }
                if (parent_data->closing)
                    fadea *= alpha;
               if (!start_at_final_position && parent_data->closing && hypriso->has_decorations(cid)) 
                    fadea = 1.0; 
               
                auto size = hypriso->thumbnail_size(data->cid).scale(s);
                auto pos = bounds_client(data->cid);
                size.x = pos.x * s;
                size.y = pos.y * s;
                auto final_thumb_spot = c->real_bounds;
                final_thumb_spot.y += std::round(titlebar_h * s);
                final_thumb_spot.h -= std::round(titlebar_h * s);
                auto l = lerp(size, final_thumb_spot, alpha);
                if (start_at_final_position) {
                    l = final_thumb_spot;
                }
                if (parent_data->should_slide) {
                    l = final_thumb_spot;
                    float alpha2 = ((float) (get_current_time_in_ms() - parent_data->slide_start)) / (550.0 * ratioscalar);
                    if (alpha2 > 1.0)
                        alpha2 = 1.0;

                    bool from_right = false;
                    bool from_left = false;
                    bool from_top = false;
                    bool from_bottom = false;

                    switch (parent_data->came_from) {
                        case SnapPosition::BOTTOM_LEFT: {
                            if (parent_data->pos == SnapPosition::BOTTOM_LEFT) {
                            } else if (parent_data->pos == SnapPosition::BOTTOM_RIGHT) {
                                from_left = true;
                            } else if (parent_data->pos == SnapPosition::TOP_LEFT) {
                                from_bottom = true;
                            } else if (parent_data->pos == SnapPosition::TOP_RIGHT) {
                                from_bottom = true;
                                from_left = true;
                            }
                            break;
                        }
                        case SnapPosition::BOTTOM_RIGHT: {
                            if (parent_data->pos == SnapPosition::BOTTOM_LEFT) {
                                from_right = true;
                            } else if (parent_data->pos == SnapPosition::BOTTOM_RIGHT) {
                            } else if (parent_data->pos == SnapPosition::TOP_LEFT) {
                                from_right = true;
                                from_bottom = true;
                            } else if (parent_data->pos == SnapPosition::TOP_RIGHT) {
                                from_bottom = true;
                            }
                            break;
                        }
                        case SnapPosition::TOP_LEFT: {
                            if (parent_data->pos == SnapPosition::BOTTOM_LEFT) {
                                from_top = true;
                            } else if (parent_data->pos == SnapPosition::BOTTOM_RIGHT) {
                                from_top = true;
                                from_left = true;
                            } else if (parent_data->pos == SnapPosition::TOP_LEFT) {
                            } else if (parent_data->pos == SnapPosition::TOP_RIGHT) {
                                from_left = true;
                            }
                            break;
                        }
                        case SnapPosition::TOP_RIGHT: {
                            if (parent_data->pos == SnapPosition::BOTTOM_LEFT) {
                                from_top = true;
                                from_right = true;
                            } else if (parent_data->pos == SnapPosition::BOTTOM_RIGHT) {
                                from_top = true;
                            } else if (parent_data->pos == SnapPosition::TOP_LEFT) {
                                from_right = true;
                            } else if (parent_data->pos == SnapPosition::TOP_RIGHT) {
                            }
                            break;
                        }
                        default: break;
                    }
                    
                    float slide_amount = 150 * s;
                    if (from_right)
                        l.x += (slide_amount) * (1.0 - pull(slidetopos2, alpha2));
                    if (from_left)
                        l.x -= (slide_amount) * (1.0 - pull(slidetopos2, alpha2));
                    if (from_bottom)
                        l.y += (slide_amount) * (1.0 - pull(slidetopos2, alpha2));
                    if (from_top)
                        l.y -= (slide_amount) * (1.0 - pull(slidetopos2, alpha2));
                }
                if (parent_data->closing && !start_at_final_position && alpha <= 0.5f && hypriso->has_deco_thumbnail(cid)) {
                    const auto extents = extents_client(cid);
                    Bounds fallback(pos.x - extents.left, pos.y - extents.top,
                                    pos.w + extents.left + extents.right,
                                    pos.h + extents.top + extents.bottom);
                    const auto deco_desktop = hypriso->deco_thumbnail_desktop_bounds(cid, fallback);
                    const double sx = pos.w > 0 ? l.w / pos.w : s;
                    const double sy = pos.h > 0 ? l.h / pos.h : s;
                    Bounds deco_dest(
                        l.x - (pos.x - deco_desktop.x) * sx,
                        l.y - (pos.y - deco_desktop.y) * sy,
                        deco_desktop.w * sx,
                        deco_desktop.h * sy
                    );
                    hypriso->clip = false;
                    hypriso->draw_deco_thumbnail(cid, deco_dest, 0, 2.0f, 0, 1.0f);
                    return;
                }

                auto full = l;
                full.y -= titlebar_h * s;
                full.h += titlebar_h * s;
                {
                    if (parent_data->visibility == 1.0) {
                        clip(to_parent(root, c), s);
                        render_drop_shadow(rid, 1.0, {0, 0, 0, .06f * fadea}, 10 * s, 2.0, full, std::round(6 * s));
                    } else {
                        render_drop_shadow(rid, 1.0, {0, 0, 0, .06f * fadea}, 10 * s, 2.0, full, std::round(6 * s));
                    }
                }
                
                auto backup = c->real_bounds;
                defer(c->real_bounds = backup);
                c->real_bounds.h = std::round(titlebar_h * s);
                c->real_bounds = l;
                c->real_bounds.y -= std::round(titlebar_h * s);
                c->real_bounds.h = std::round(titlebar_h * s) + 1;

                {
                    int titlebar_mask = 12;
                    Bounds titlebar_bounds = c->real_bounds;
                    bool child_hovered = false;
                    if (!c->children.empty()) {
                        if (c->children[0]->state.mouse_hovering || c->children[0]->state.mouse_pressing) {
                            titlebar_bounds.w -= titlebar_h * s * .5;
                            child_hovered = true;
                        }
                    }
                    if (c->state.mouse_hovering || child_hovered) {
                        auto focused = color_titlebar_focused();
                        focused.a = fadea;
                        {
                            if (parent_data->visibility == 1.0) {
                                clip(to_parent(root, c), s);
                                rect(titlebar_bounds, focused, titlebar_mask, 10 * s, 2.0f, false, fadea);
                            } else {
                                rect(titlebar_bounds, focused, titlebar_mask, 10 * s, 2.0f, false, fadea);
                            }
                            
                        }
                    } else {
                        auto unfocused = color_titlebar_unfocused();
                        unfocused.a = fadea;
                        {
                            if (parent_data->visibility == 1.0) {
                                clip(to_parent(root, c), s);
                                rect(titlebar_bounds, unfocused, titlebar_mask, 10 * s, 2.0f, false, fadea);
                            } else {
                                rect(titlebar_bounds, unfocused, titlebar_mask, 10 * s, 2.0f, false, fadea);
                            }
                        }
                    }
                }

                int icon_width = 0; 
                { // load icon
                    TextureInfo *info = datum<TextureInfo>(c, std::to_string(rid) + "_icon");
                    auto real_icon_h = std::round(titlebar_icon_h() * s);
                    if (info->id != -1) {
                        if (info->cached_h != real_icon_h) {
                            free_text_texture(info->id);
                            info->id = -1;
                            info->reattempts_count = 0;
                            info->last_reattempt_time = 0;
                        }                
                    }
                    if (info->id == -1 && info->reattempts_count < 30) {
                        if (icons_loaded && enough_time_since_last_check(1000, info->last_reattempt_time)) {
                            info->last_reattempt_time = get_current_time_in_ms();
                            auto path = dock::find_window_icon_path(cid, real_icon_h);
                            if (!path.empty()) {
                                *info = gen_texture(path, real_icon_h);
                                info->cached_h = real_icon_h;
                            } else {
                                cairo_surface_t *surface = hypriso->get_icon_on_window(cid, real_icon_h);
                                if (surface) {
                                    *info = gen_texture(surface);
                                    cairo_surface_destroy(surface);
                                    if (info->id != -1)
                                        info->cached_h = real_icon_h;
                                }
                            }
                        }
                    }
                    if (info->id != -1)
                        icon_width = info->w;
                    if (parent_data->visibility == 1.0) {
                        clip(to_parent(root, c), s);
                        draw_texture(*info, c->real_bounds.x + 8 * s, center_y(c, info->h), fadea);
                    } else {
                        draw_texture(*info, c->real_bounds.x + 8 * s, center_y(c, info->h), fadea);
                    }
                }
                
                std::string title_text = hypriso->title_name(cid);
                if (!title_text.empty()) {
                    TextureInfo *focused = nullptr;
                    auto color_titlebar_textfo = color_titlebar_text_focused();
                    auto titlebar_text = titlebar_text_h();
                    focused = get_cached_texture(root, c, std::to_string(rid) + "_title_focused", set->font,
                        title_text, color_titlebar_textfo, titlebar_text);
                    
                    auto texture_info = focused;

                    if (texture_info->id != -1) {
                        auto overflow = std::max((c->real_bounds.h - texture_info->h), 0.0);
                        auto overflow_amount = std::max((c->real_bounds.h - texture_info->h), 0.0);
                        if (icon_width != 0)
                            overflow = icon_width + 16 * s;

                        auto clip_w = c->real_bounds.w - overflow - overflow_amount;
                        if (clip_w > 0) {
                            if (parent_data->visibility == 1.0) {
                                clip(to_parent(root, c), s);
                                draw_texture(*texture_info, c->real_bounds.x + overflow, center_y(c, texture_info->h), fadea, clip_w);
                            } else {
                                draw_texture(*texture_info, c->real_bounds.x + overflow, center_y(c, texture_info->h), fadea, clip_w);
                            }
                        }
                    }
                }
                if (alpha >= 0.75 && !parent_data->closing) {
                    hypriso->clip = true;
                    auto parent = c->parent->real_bounds;
                    auto mb = bounds_monitor(rid);
                    parent.x -= mb.x;
                    parent.y -= mb.y;
                    parent.scale(s);
                    parent.round();
                    hypriso->clipbox = parent;
                }
                auto l2 = l;
                if (parent_data->should_slide) {
                    hypriso->draw_thumbnail(data->cid, l2, 10 * s, 2.0, 3, fadea);
                } else if (start_at_final_position) {
                    hypriso->draw_thumbnail(data->cid, l2, 10 * s, 2.0, 3, fadea);
                } else {
                    hypriso->draw_thumbnail(data->cid, l2, 10 * s, 2.0, 3);
                }
                if (c->state.mouse_hovering) {
                    //rect(final_thumb_spot, {1, 1, 1, .3}, 3, 10 * s, 2.0, false, 1.0);
                }
                hypriso->clip = false;
            };

            auto close = thumb->child(FILL_SPACE, FILL_SPACE);
            close->when_paint = [](Container *actual_root, Container *c) {
                auto parent_data = (HelperData *) c->parent->parent->user_data;
                if (parent_data->closing)
                    return;
                
                auto root = get_rendering_root();
                if (!root) return;
                auto [rid, s, stage, active_id] = roots_info(actual_root, root);
                
                renderfix
                clip(to_parent(root, c->parent), s);

                c->real_bounds.h += 1;
                c->real_bounds.round();

                if (c->state.mouse_pressing) {
                    rect(c->real_bounds, titlebar_closed_button_bg_pressed_color(), 13, 10 * s, 2.0);
                } else if (c->state.mouse_hovering) {
                    rect(c->real_bounds, titlebar_closed_button_bg_hovered_color(), 13, 10 * s, 2.0);
                } else if (c->parent->state.mouse_hovering) {
                    rect(c->real_bounds, color_titlebar_focused(), 13, 10 * s, 2.0);
                }

                auto icon = "\ue8bb";
                auto closed = get_cached_texture(root, root, "close_close_invariant", icon_font,
                    icon, titlebar_closed_button_icon_color_hovered_pressed(), titlebar_button_icon_h());

                if (c->state.mouse_pressing || c->state.mouse_hovering || c->parent->state.mouse_hovering) {
                    auto texture_info = closed;
                    if (texture_info->id != -1) {
                        clip(to_parent(root, c->parent), s);
                        draw_texture(*texture_info, center_x(c, texture_info->w), center_y(c, texture_info->h), 1.0);
                    }
                }
            };
            close->pre_layout = [](Container *actual_root, Container *c, const Bounds &b) {
                auto root = get_rendering_root();
                if (!root) return;
                
                auto w = titlebar_h * titlebar_button_ratio();
                c->wanted_bounds = {b.x + b.w - w, b.y, w, (float) titlebar_h};
                c->real_bounds = c->wanted_bounds;
            };
            auto cid_copy = data->cid;
            close->when_clicked = [cid_copy](Container *root, Container *c) {
                close_window(cid_copy);
                auto close_cid = cid_copy;
                later(10, [close_cid, generation = lifecycle](Timer *) {
                    if (generation != lifecycle)
                        return;
                    remove_all_of_cid(close_cid);
                    possibly_close_if_none_left(); 
                });
            };
        }
    }

    std::vector<Item> items;
    for (auto ch : c->children) {
        auto data = (SnapThumb *) ch->user_data;
        auto size = hypriso->thumbnail_size(data->cid);
        Item item;
        item.aspectRatio = size.w / (size.h + titlebar_h);
        items.push_back(item);
    }

    LayoutParams params {
        .availableWidth = (int) c->real_bounds.w,
        .availableHeight = (int) c->real_bounds.h,
        .horizontalSpacing = (int) (10 * s),
        .verticalSpacing = (int) (10 * s),
        .margin = (int) (10 * s),
        .maxThumbWidth = (int) (350 * s * .85),
        .densityPresets = {
            { 4, (int) (200 * s * .75) },
            { 9, (int) (166 * s * .75)},
            { 16, (int) (133 * s * .75) },
            { INT_MAX, (int) (100 * s * .75) }
        }
    };

    auto result = layoutAltTabThumbnails(params, items);
    auto scroll_amount = helper_data->scroll_amount;
    auto overy = (result.bounds.h - c->real_bounds.h + 20 * s);
    if (overy > 10 * s) {
        if (scroll_amount < -overy) {
            scroll_amount = -overy;
            helper_data->scroll_amount = -overy;
        }
        if (scroll_amount > 0) {
            scroll_amount = 0;
            helper_data->scroll_amount = 0;
        }
    } else {
        scroll_amount = 0;
    }
    

    auto parent_data = (HelperData *) c->user_data;
    for (int i = 0; i < (int) c->children.size(); i++) {
        auto ch = c->children[i];
        auto data = (SnapThumb *) ch->user_data;
 
        bool start_at_final_position =
            !same_visible_workspace(parent_data, data->cid) || hypriso->is_hidden(data->cid);
        
        ch->z_index = c->children.size() + 10 - i;
        if (start_at_final_position) {
            ch->z_index -= 4000;
        }
        ch->wanted_bounds = result.items[i];
        ch->wanted_bounds.x += bounds.x;
        ch->wanted_bounds.y += bounds.y + scroll_amount;
        ch->real_bounds = result.items[i];
        ch->real_bounds.x += bounds.x;
        ch->real_bounds.y += bounds.y + scroll_amount;
        ::layout(actual_root, ch, ch->real_bounds);
    }

    hypriso->damage_entire(monitor);
}

void paint_snap_helper_actual(Container *actual_root, Container *c) {
    TRACY_ZONE;
    auto data = (HelperData *) c->user_data;
    auto root = get_rendering_root();
    if (!root) return;
    auto [rid, s, stage, active_id] = roots_info(actual_root, root);

    renderfix

    float alpha = data->visibility;

    auto sha = c->real_bounds;
    render_drop_shadow(rid, 1.0, {0, 0, 0, .08f * alpha}, std::round(8 * s), 2.0, sha, std::round(6 * s));
    auto inside_color = color_sel_color();
    inside_color.a *= alpha;
    auto pos = c->real_bounds;
    rect(pos.round(), inside_color, 0, std::round(8 * s), 2.0, false, 1.0 * alpha);
    if (c->state.mouse_hovering || c->state.mouse_pressing) {
        float alpha2 = ((float) (get_current_time_in_ms() - data->time_mouse_in)) / fade_in_time();
        if (alpha2 > 1.0)
            alpha2 = 1.0;
        //rect(c->real_bounds, {1, 1, 1, .3f * alpha2}, 0, std::round(8 * s), 2.0, false, 1.0);
    } else {
        float alpha2 = ((float) (get_current_time_in_ms() - data->time_mouse_out)) / fade_in_time();
        if (alpha2 > 1.0)
            alpha2 = 1.0;
        //rect(c->real_bounds, {1, 1, 1, .3f * (1.0f - alpha2)}, 0, std::round(8 * s), 2.0, false, 1.0); 
    }
    auto b = c->real_bounds;
    b.shrink(1.0f);
    auto border_color = color_sel_border_color();
    border_color.a *= alpha;
    border(b.round(), border_color, std::round(1.0f * s), 0, 8 * s, 2.0f, false, 1.0);
}


// TODO: this should be called by pre window pass
void paint_snap_helper(Container *actual_root, Container *c) {
    TRACY_ZONE;
    auto data = (HelperData *) c->user_data;
    auto root = get_rendering_root();
    if (!root) return;
    auto [rid, s, stage, active_id] = roots_info(actual_root, root);
    if (rid != data->monitor)
        return;
    if (stage == (int) STAGE::RENDER_BEGIN) {
        data->painted_pre_windows = false;
        return;
    }
    const int anchor = resolve_render_anchor(data);
    if (anchor != -1) {
        if (stage != (int) STAGE::RENDER_PRE_WINDOW || active_id != anchor)
            return;
    } else {
        // When the snapped reference window (and any other whitelisted group window) is
        // gone or no longer rendering on this monitor, RENDER_PRE_WINDOW will never fire
        // for it. Render once in RENDER_PRE_WINDOWS so snap assist and its thumbnails stay
        // visible while closing (and still behind any closing window fadeout).
        if (stage != (int) STAGE::RENDER_PRE_WINDOWS || data->painted_pre_windows)
            return;
        data->painted_pre_windows = true;
    }
    if (data->showing)
        c->automatically_paint_children = true;
    else
        return;

    for (auto ch : actual_root->children) {
        if (ch->custom_type == (int) TYPE::SNAP_HELPER) {
            auto ch_data = (HelperData *) ch->user_data;
            if (!ch_data->showing)
                paint_snap_helper_actual(actual_root, ch);
        }
    }
    
    paint_snap_helper_actual(actual_root, c);
}

void actual_open(int monitor, int cid) {
    TRACY_ZONE;
    auto c = get_cid_container(cid);
    if (!c)
        return;

    auto type = (SnapPosition) *datum<int>(c, "snap_type");
    if (type == SnapPosition::MAX || type == SnapPosition::NONE)
        return;

    // collect those that shall be represented
    auto cdata = (ClientInfo *) c->user_data;
    std::vector<int> others;
    for (auto o : get_window_stacking_order()) {
        if (hypriso->alt_tabbable(o) && hypriso->can_maximize(o) && o != cid) {
            bool skip = false;
            for (auto grouped : cdata->grouped_with) {
                if (grouped == o)
                    skip = true;
            }
            if (!skip) {
                others.push_back(o);
            }
        }
    }
    if (others.empty())
        return;

    std::vector<int> ids;
    ids.push_back(cid);
    for (auto grouped_id : cdata->grouped_with)
        ids.push_back(grouped_id);
    
    std::vector<SnapPosition> open_slots;
    
    if (type == SnapPosition::LEFT || type == SnapPosition::RIGHT) {
        if (type == SnapPosition::LEFT) {
            auto top_open = groupable(SnapPosition::TOP_RIGHT, ids);
            auto bottom_open = groupable(SnapPosition::BOTTOM_RIGHT, ids);
            if (groupable(SnapPosition::RIGHT, ids) && (top_open && bottom_open)) {
                open_slots.push_back(SnapPosition::RIGHT);
            } else if (top_open) {
                open_slots.push_back(SnapPosition::TOP_RIGHT);
            } else if (bottom_open) {
                open_slots.push_back(SnapPosition::BOTTOM_RIGHT);
            }
        } else {
            auto top_open = groupable(SnapPosition::TOP_LEFT, ids);
            auto bottom_open = groupable(SnapPosition::BOTTOM_LEFT, ids);
            if (groupable(SnapPosition::LEFT, ids) && (top_open && bottom_open)) {
                open_slots.push_back(SnapPosition::LEFT);
            } else if (top_open) {
                open_slots.push_back(SnapPosition::TOP_LEFT);
            } else if (bottom_open) {
                open_slots.push_back(SnapPosition::BOTTOM_LEFT);
            }            
        }
    } else {
        if (type == SnapPosition::TOP_LEFT) {
            for (auto pos : {SnapPosition::BOTTOM_LEFT, SnapPosition::TOP_RIGHT, SnapPosition::BOTTOM_RIGHT})
                if (groupable(pos, ids))
                    open_slots.push_back(pos);
        } else if (type == SnapPosition::BOTTOM_LEFT) {
            for (auto pos : {SnapPosition::TOP_LEFT, SnapPosition::BOTTOM_RIGHT, SnapPosition::TOP_RIGHT, })
                if (groupable(pos, ids))
                    open_slots.push_back(pos);
        } else if (type == SnapPosition::BOTTOM_RIGHT) {
            for (auto pos : {SnapPosition::TOP_RIGHT, SnapPosition::BOTTOM_LEFT, SnapPosition::TOP_LEFT,})
                if (groupable(pos, ids))
                    open_slots.push_back(pos);
        } else if (type == SnapPosition::TOP_RIGHT) {
            for (auto pos : {SnapPosition::BOTTOM_RIGHT, SnapPosition::TOP_LEFT, SnapPosition::BOTTOM_LEFT, })
                if (groupable(pos, ids))
                    open_slots.push_back(pos);
        }
    }

    // ==============================================
    // open containers
    // ==============================================

    for (int i = 0; i < (int) open_slots.size(); i++) {
        auto pos = open_slots[i];
        auto snap_helper = actual_root->child(::absolute, FILL_SPACE, FILL_SPACE);
        snap_helper->automatically_paint_children = false;
        auto helper_data = new HelperData;
        helper_data->index = i;
        helper_data->cid = cid;
        helper_data->workspace = hypriso->get_client_workspace(cid);
        helper_data->monitor = monitor;
        helper_data->pos = pos;
        helper_data->lowest_group_cid = helper_data->cid;
        auto cid_data = (ClientInfo *) get_cid_container(cid)->user_data;
        for (auto actual_cid : get_window_stacking_order()) {
            for (auto g : cid_data->grouped_with) {
                if (g == actual_cid) {
                    helper_data->lowest_group_cid = actual_cid;
                    goto done;
                }
            }
            if (actual_cid == cid) {
                helper_data->lowest_group_cid = cid;
                goto done;
            }
        }
        done:
        if (i == 0) {
            helper_data->showing = true;
            snap_helper->interactable = true;
        } else {
            snap_helper->interactable = false;
        }
        helper_data->visibility = 0.0;
        snap_helper->user_data = helper_data; 
        snap_helper->custom_type = (int) TYPE::SNAP_HELPER;
        snap_helper->receive_events_even_if_obstructed = true;
        *datum<bool>(snap_helper, "setting_cursor") = false;
        snap_helper->on_closed = [](Container *c) {
            // unset the resize if it's set?
            if (*datum<bool>(c, "setting_cursor")) {
                unsetCursorImage(true);
            }
        };
        snap_helper->when_mouse_enters_container = paint {
            auto data = (HelperData *) c->user_data;
            data->time_mouse_in = get_current_time_in_ms();
            setCursorImageUntilUnset("default");
            *datum<bool>(c, "setting_cursor") = true;
        };
        snap_helper->when_mouse_leaves_container = paint {
            auto data = (HelperData *) c->user_data;
            data->time_mouse_out = get_current_time_in_ms();
            unsetCursorImage(true);
            *datum<bool>(c, "setting_cursor") = false;
        };
        snap_helper->when_mouse_down = paint {
            consume_event(root, c);
        };
        snap_helper->when_mouse_up = paint {
            consume_event(root, c);
        };
        snap_helper->when_mouse_motion = paint {
            consume_event(root, c);
        };
        snap_helper->when_clicked = paint {
            later_immediate([](Timer *) {
                //snap_assist::close();
            });
        };
        snap_helper->when_fine_scrolled = [](Container* root, Container* c, int scroll_x, int scroll_y, bool came_from_touchpad) {
            auto data = (HelperData *) c->user_data;
            data->scroll_amount += scroll_y;
        };

        snap_helper->pre_layout = [](Container *actual_root, Container *c, const Bounds &b) {
            auto data = (HelperData *) c->user_data;
            snap_helper_pre_layout(actual_root, c, b, data->monitor, data->pos);
        };

        snap_helper->when_paint = [](Container *actual_root, Container *c) {
            paint_snap_helper(actual_root, c);
        };
        snap_helper->after_paint = paint {
            c->automatically_paint_children = false;
        };
    }

    for (auto m : actual_monitors)
        hypriso->damage_entire(*datum<int>(m, "cid"));

    hypriso->whitelist_on = true;
    for (auto i : ids)
        hypriso->render_whitelist.push_back(i);
}

static thumbnail_capture::History captures;
static thumbnail_capture::History deco_captures;

static std::set<int> top_preview_cids(const Container *helper, int limit = 3) {
    TRACY_ZONE;
    std::set<int> present;
    for (auto thumb : helper->children) {
        auto data = (SnapThumb *) thumb->user_data;
        if (data)
            present.insert(data->cid);
    }
    std::set<int> top;
    const auto stacking = get_window_stacking_order();
    for (auto it = stacking.rbegin(); it != stacking.rend() && (int) top.size() < limit; ++it) {
        if (present.contains(*it))
            top.insert(*it);
    }
    return top;
}

static long snap_capture_thumbnails(int monitor, bool initial) {
    TRACY_ZONE;
    const thumbnail_capture::Workspaces workspaces = {{monitor, hypriso->get_active_workspace_id(monitor)}};
    thumbnail_capture::Batch batch(captures, monitor, initial, workspaces);
    thumbnail_capture::Batch deco_batch(deco_captures, monitor, false, workspaces);
    std::set<int> seen;
    std::set<int> seen_deco;
    bool has_deco = false;
    for (auto child : actual_root->children) {
        if (child->custom_type != (int) TYPE::SNAP_HELPER)
            continue;
        auto helper_data = (HelperData *) child->user_data;
        if (!helper_data || !helper_data->showing)
            continue;
        const auto top = top_preview_cids(child, 3);
        const bool closing_deco = helper_data->closing && helper_data->visibility <= 0.5f;
        for (auto thumb : child->children) {
            auto data = (SnapThumb *) thumb->user_data;
            if (!data)
                continue;
            const int cid = data->cid;
            const bool hovered = thumb->state.mouse_hovering ||
                (!thumb->children.empty() && thumb->children[0]->state.mouse_hovering);
            const bool fast = hovered || top.contains(cid);
            const bool start_at_final_position =
                !same_visible_workspace(helper_data, cid) || hypriso->is_hidden(cid);
            if (closing_deco && !start_at_final_position) {
                if (seen_deco.contains(cid))
                    continue;
                has_deco = true;
                if (deco_batch.add(cid, fast, thumb->real_bounds, !hypriso->has_deco_thumbnail(cid), hypriso->is_deco_dirty(cid), true))
                    seen_deco.insert(cid);
            } else {
                if (seen.contains(cid))
                    continue;
                if (batch.add_preview(cid, fast, thumb->real_bounds))
                    seen.insert(cid);
            }
        }
    }
    const long preview_delay = batch.capture_previews();
    if (!has_deco)
        return preview_delay;

    bool captured_deco = false;
    for (const auto &candidate : deco_batch.ordered_candidates()) {
        if (deco_batch.defer_capture(candidate.tier == 0))
            break;
        hypriso->screenshot_deco(candidate.cid);
        deco_batch.record(candidate.cid, get_current_time_in_ms());
        captured_deco = true;
    }
    const long deco_delay = deco_batch.finish();
    if (captured_deco)
        hypriso->damage_entire(monitor);
    return std::min(preview_delay, deco_delay);
}

void snap_assist::open(int monitor, int cid) {
    TRACY_ZONE;
    if (overview::is_showing())
        return;

    // A new open supersedes whatever is currently on screen. This matters most when
    // the previous snap assist is still fading out: its completion callback would
    // otherwise close the helpers we are about to create. Tear it down immediately
    // (which also advances the lifecycle and invalidates those stale callbacks).
    if (is_showing())
        instant_close();

    captures = {};
    deco_captures = {};

    const auto generation = lifecycle;
    later_immediate([monitor, cid, generation](Timer *) {
        if (generation != lifecycle || overview::is_showing())
            return;
        actual_open(monitor, cid);
        heart::layout_containers();
        snap_capture_thumbnails(monitor, true);

        bool any_helper = false;
        for (auto child : actual_root->children) {
            if (child->custom_type != (int) TYPE::SNAP_HELPER)
                continue;
            auto helper_data = (HelperData *) child->user_data;
            if (!helper_data)
                continue;
            any_helper = true;
            spring_animate(&helper_data->visibility, 1.0, snap_assist_spring, child->lifetime, nullptr, snap_assist_curve);
        }
        if (!any_helper)
            return;

        for (auto m : actual_monitors)
            hypriso->damage_entire(*datum<int>(m, "cid"));

        later(thumbnail_capture::preview_interval_ms, [monitor, generation](Timer *t) {
            t->keep_running = generation == lifecycle && !overview::is_showing();
            if (!t->keep_running)
                return;

            bool found = false;
            for (int i = actual_root->children.size() - 1; i >= 0; i--) {
               auto child = actual_root->children[i];
               if (child->custom_type == (int) TYPE::SNAP_HELPER) {
                   found = true;
               }
            }
            if (!found) {
                t->keep_running = false;
                return;
            }
            t->delay = static_cast<float>(snap_capture_thumbnails(monitor, false));
        });
    });
}

static void actual_close() {
    TRACY_ZONE;
    lifecycle++;
    skip_close = false;
    hypriso->input_bypass_whitelist = false;
    for (int i = actual_root->children.size() - 1; i >= 0; i--) {
       auto child = actual_root->children[i];
       if (child->custom_type == (int) TYPE::SNAP_HELPER) {
           delete child;
           actual_root->children.erase(actual_root->children.begin() + i);
       }
    }
    hypriso->whitelist_on = false;
    hypriso->render_whitelist.clear();
    for (auto m : actual_monitors)
        hypriso->damage_entire(*datum<int>(m, "cid"));
    hypriso->simulateMouseMovement();
}

void snap_assist::instant_close() {
    TRACY_ZONE;
    // Invalidate queued work even if the last helper has already disappeared.
    lifecycle++;
    skip_close = false;
    if (is_showing())
        actual_close();
}

void snap_assist::close(bool force) {
    TRACY_ZONE;
    if (!force)
        if (!snap_assist::is_showing())
            return;
    if (skip_close)
        return;
    bool already_started_closing = false;
    bool any_animated = false;
    for (int i = actual_root->children.size() - 1; i >= 0; i--) {
       auto child = actual_root->children[i];
       if (child->custom_type == (int) TYPE::SNAP_HELPER) {
           any_animated = true;
           auto helper_data = (HelperData *) child->user_data;
           if (helper_data->closing)
               continue;
           helper_data->closing = true;
           helper_data->should_slide = false;
           if (helper_data->showing) {
               deco_captures = {};
               const auto top = top_preview_cids(child, 3);
               for (auto thumb : child->children) {
                   auto tdata = (SnapThumb *) thumb->user_data;
                   if (!tdata)
                       continue;
                   if (!same_visible_workspace(helper_data, tdata->cid) || hypriso->is_hidden(tdata->cid))
                       continue;
                   if (!hypriso->has_deco_thumbnail(tdata->cid) || hypriso->is_deco_dirty(tdata->cid) || top.contains(tdata->cid)) {
                       hypriso->screenshot_deco(tdata->cid);
                       deco_captures.windows[tdata->cid] = get_current_time_in_ms();
                   }
               }
           }
           if (!already_started_closing) {
               already_started_closing = true;
               spring_animate(&helper_data->visibility, 0.0, snap_assist_spring, child->lifetime, [generation = lifecycle](bool normal_end) {
                   if (normal_end && generation == lifecycle) {
                       later_immediate([generation](Timer *) {
                           if (generation == lifecycle)
                               actual_close();
                       });
                   }
               }, [generation = lifecycle](float x) {
                   if (generation == lifecycle && x < .4) {
                       bool sim = !hypriso->input_bypass_whitelist;
                       hypriso->input_bypass_whitelist = true;
                       if (sim)
                           hypriso->simulateMouseMovement();
                   }
                   return snap_assist_curve(x); 
               });
           } else {
               spring_animate(&helper_data->visibility, 0.0, snap_assist_spring, child->lifetime, nullptr, snap_assist_curve);
           }
       }
    }
    // If no snap helpers were left (e.g. last one was already removed by thumb click),
    // clear whitelist and damage so other windows render again.
    if (!any_animated)
        actual_close();
}

void snap_assist::on_window_closed(int id) {
    TRACY_ZONE;
    if (!is_showing())
        return;

    std::erase(hypriso->render_whitelist, id);

    bool anchor_closed = false;
    for (auto child : actual_root->children) {
        if (child->custom_type != (int) TYPE::SNAP_HELPER)
            continue;
        auto helper_data = (HelperData *) child->user_data;
        if (!helper_data)
            continue;
        if (helper_data->cid == id)
            anchor_closed = true;
        if (helper_data->lowest_group_cid == id)
            helper_data->lowest_group_cid = resolve_render_anchor(helper_data, id);
    }

    remove_all_of_cid(id);

    if (anchor_closed) {
        snap_assist::close();
        for (auto m : actual_monitors)
            hypriso->damage_entire(*datum<int>(m, "cid"));
    } else {
        possibly_close_if_none_left();
    }
}

void snap_assist::click(int id, int button, int state, float x, float y) {
    TRACY_ZONE;
    auto pierced = pierced_containers(actual_root, x, y);
    for (int i = actual_root->children.size() - 1; i >= 0; i--) {
       auto child = actual_root->children[i];
       if (child->custom_type == (int) TYPE::SNAP_HELPER) {
           for (auto p : pierced)
               if (p == child)
                   return;
       }
    }

    snap_assist::close();

    // The fade-out only lets input through to windows on its next animation tick, but this
    // runs before Hyprland routes the press. Let it through now so the window under the
    // cursor gets the press (e.g. a client-side titlebar starting an xdg_toplevel.move).
    if (state && snap_assist::is_showing() && !skip_close && !hypriso->input_bypass_whitelist) {
        hypriso->input_bypass_whitelist = true;
        hypriso->simulateMouseMovement();
    }
}

void snap_assist::fix_order() {
    TRACY_ZONE;
    struct TempLocation {
        Container* c;
        int target_index;
        bool set = false;
    };

    TempLocation current;
    TempLocation last;

    // Collect helpers
    for (int i = 0; i < (int)actual_root->children.size(); i++) {
        Container* child = actual_root->children[i];
        if (child->custom_type == (int)TYPE::SNAP_HELPER) {
            auto* helper_data = (HelperData*)child->user_data;
            last.set = true;
            last.c = child;
            last.target_index = i;
            if (helper_data->showing) {
                current.set = true;
                current.c = child;
                current.target_index = i;
            }
        }
    }

    if (last.set && current.set) {
        if (last.target_index != current.target_index) {
            std::swap(last.c, current.c);
        }
    }
}

bool snap_assist::is_showing() {
    TRACY_ZONE;
    for (int i = 0; i < (int)actual_root->children.size(); i++) {
        Container* child = actual_root->children[i];
        if (child->custom_type == (int)TYPE::SNAP_HELPER) {
            return true;
        }
    }
    
    return false;
}
