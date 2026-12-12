#include "dock_thumbnails.h"
#include "tracy_helper.h"

#include "heart.h"
#include "overview.h"
#include "snap_assist.h"
#include "thumbnail_capture.h"
#include "popup.h"
#include "titlebar.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <linux/input-event-codes.h>
#include <vector>

// The dock lives in its own Wayland client, so it cannot draw over its own
// windows. Instead the preview is a normal compositor-side overlay container
// painted in RENDER_PRE_CURSOR (above the dock layer) using the captured
// window thumbnails, exactly like alt_tab/coverflow do.

namespace {

constexpr float kPad = 12;
constexpr float kGap = 12;
constexpr float kThumbSize = 150;      // logical px, along the short side
// Widest a thumbnail is allowed to get. The short side stays at kThumbSize and
// wider windows have their screenshot letterboxed instead of stretching the
// preview past the width a 16:9 thumbnail used to occupy.
constexpr float kThumbMaxWidth = kThumbSize * 16.f / 9.f;
constexpr float kMaxPageFraction = .8; // of the monitor, before shrinking
constexpr float kDockMargin = 8;
constexpr int kCloseGraceMs = 375;
constexpr int kPeekDelayMs = 100;
constexpr double kPeekCaptureFpsFraction = 0.7;
constexpr int kDndRaiseMs = 450;  // drag-and-drop hover time before a thumbnail raises its window
constexpr int kDndPollMs = 30;
constexpr float kCloseInset = 6;
constexpr float kCloseMinSize = 12;
constexpr float kCloseMaxSize = 22;
constexpr float kPressShrink = 0.09f;     // click-in shrink factor (inspired by dock.cpp's press zoom)
constexpr float kPressInMs = 100.0f;
constexpr float kPressReleaseMs = 140.0f;
constexpr float kPressCancelMs = 55.0f;
constexpr float kPressActionProgress = 0.7f; // run click action once 70% grown back
constexpr int kStripMax = 6;    // up to this many windows use a single strip
constexpr int kGridLineMax = 6; // grid rows/columns along the dock edge

// dock alignment: 1 top, 2 right, 3 bottom, 4 left
constexpr int kEdgeTop = 1;
constexpr int kEdgeRight = 2;
constexpr int kEdgeBottom = 3;
constexpr int kEdgeLeft = 4;

// Same ease-out curve as drag_workspace_switcher.cpp.
std::vector<float> slidetopos2 = { 0, 0.017000000000000015, 0.03500000000000003, 0.05400000000000005, 0.07199999999999995, 0.09199999999999997, 0.11099999999999999, 0.132, 0.15200000000000002, 0.17400000000000004, 0.19599999999999995, 0.21899999999999997, 0.242, 0.266, 0.29100000000000004, 0.31699999999999995, 0.344, 0.372, 0.4, 0.43000000000000005, 0.46099999999999997, 0.494, 0.527, 0.563, 0.6, 0.626, 0.651, 0.675, 0.6970000000000001, 0.719, 0.739, 0.758, 0.777, 0.794, 0.8109999999999999, 0.8260000000000001, 0.841, 0.855, 0.868, 0.881, 0.892, 0.903, 0.914, 0.923, 0.9319999999999999, 0.9410000000000001, 0.948, 0.955, 0.962, 0.968, 0.973, 0.978, 0.983, 0.986, 0.99, 0.993, 0.995, 0.997, 0.998, 0.999, 1 };

struct State {
    Container *container = nullptr;
    bool open = false;
    std::vector<int> ids;
    std::string source; // uuid of the dock icon this preview belongs to
    int generation = 0;
    bool hovered = false;
    bool pending_close = false;

    // Placement of the preview that is currently open, so a rebuild (after
    // closing one window) can stay anchored to the same dock edge.
    Bounds anchor_dock;
    int anchor_edge = kEdgeBottom;
    bool has_anchor = false;

    // Bounds of the owning icon (dock-local logical pixels), so the preview can
    // stay centered on it while the dock reflows.
    Bounds anchor_icon;
    bool has_icon = false;

    // Grace area kept open briefly after a rebuild shrinks the preview away
    // from the cursor (see watch_rebuilt_preview).
    Bounds rebuilt_safe_bounds;

    // Bumped every time a preview is (re)built so delayed screenshot refreshes
    // from an older preview become no-ops.
    int refresh_token = 0;

    // Drag-and-drop hover tracking (see watch_dnd_hover).
    bool dnd_watching = false;
    bool dnd_over_preview = false;
    int dnd_hover_cid = -1;
    long dnd_hover_start = 0;

    // Hover-peek of the full decorated window above all other windows.
    int peek_hover_cid = -1;
    int peek_cid = -1;
    int peek_token = 0;
    bool peek_from_dock = false;

    // Cursor-following light border gradients, matching drag_workspace_switcher.
    TextureInfo grad_outer;
    TextureInfo grad_inner;
    TextureInfo grad_inner_rect;
    double grad_scale = 0.0;
    Bounds last_glow;

    thumbnail_capture::History captures;
};

State &state() {
    static State s;
    return s;
}

struct Placement {
    Bounds dock;
    int edge = kEdgeBottom;
    bool has_center = false;
    double center_x = 0;
    double center_y = 0;
    bool has_icon = false;
    Bounds icon; // dock-local logical pixels
};

bool same_ids(const std::vector<int> &a, const std::vector<int> &b) {
    TRACY_ZONE;
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); i++)
        if (a[i] != b[i])
            return false;
    return true;
}

bool same_bounds(const Bounds &a, const Bounds &b) {
    constexpr double epsilon = .5;
    return std::abs(a.x - b.x) < epsilon && std::abs(a.y - b.y) < epsilon &&
           std::abs(a.w - b.w) < epsilon && std::abs(a.h - b.h) < epsilon;
}

Bounds union_bounds(const Bounds &a, const Bounds &b) {
    TRACY_ZONE;
    if (a.w <= 0 || a.h <= 0)
        return b;
    if (b.w <= 0 || b.h <= 0)
        return a;
    const double x = std::min(a.x, b.x);
    const double y = std::min(a.y, b.y);
    const double right = std::max(a.right(), b.right());
    const double bottom = std::max(a.bottom(), b.bottom());
    return Bounds(x, y, right - x, bottom - y);
}

Bounds render_bounds(Bounds b, int monitor) {
    TRACY_ZONE;
    auto mb = bounds_monitor(monitor);
    b.x -= mb.x;
    b.y -= mb.y;
    return b.scale(scale(monitor)).round();
}

void damage_bounds(Bounds b) {
    TRACY_ZONE;
    if (b.w <= 0 || b.h <= 0)
        return;
    b.grow(2);
    hypriso->damage_box(b);
}

void damage_preview(Container *preview) {
    TRACY_ZONE;
    if (!preview)
        return;
    Bounds b = preview->real_bounds;
    b.grow(4);
    hypriso->damage_box(b);
}

void free_gradients() {
    TRACY_ZONE;
    auto &s = state();
    if (s.grad_outer.id != -1) {
        free_text_texture(s.grad_outer.id);
        s.grad_outer = {};
    }
    if (s.grad_inner.id != -1) {
        free_text_texture(s.grad_inner.id);
        s.grad_inner = {};
    }
    if (s.grad_inner_rect.id != -1) {
        free_text_texture(s.grad_inner_rect.id);
        s.grad_inner_rect = {};
    }
    s.grad_scale = 0.0;
}

void ensure_gradients(int monitor) {
    TRACY_ZONE;
    auto &s = state();
    const double sc = scale(monitor);
    if (s.grad_outer.id != -1 && s.grad_inner.id != -1 && s.grad_inner_rect.id != -1 && s.grad_scale == sc)
        return;
    free_gradients();
    const float size = static_cast<float>(550.0 * sc);
    const RGBA edge = {1, 1, 1, 0};
    s.grad_outer = gen_gradient_texture({1, 1, 1, .3f}, edge, size);
    s.grad_inner = gen_gradient_texture({1, 1, 1, .6f}, edge, size * .4f);
    s.grad_inner_rect = gen_gradient_texture({1, 1, 1, .12f}, edge, size * .8f);
    s.grad_scale = sc;
}

void update_thumbnail_hover(Container *preview) {
    TRACY_ZONE;
    if (!preview)
        return;
    auto &s = state();
    for (auto *thumb : preview->children) {
        const int cid = *datum<int>(thumb, "cid");
        const bool hovered = thumb->state.mouse_hovering || (s.dnd_hover_cid != -1 && s.dnd_hover_cid == cid);
        auto *was_active = datum<bool>(thumb, "was_active");
        if (hovered != *was_active) {
            *was_active = hovered;
            auto *active = datum<float>(thumb, "active_amount");
            animate(active, hovered ? 1.0f : 0.0f, 130.0f, thumb->lifetime, [preview](bool) {
                if (state().container == preview)
                    damage_preview(preview);
            }, [hovered, preview](float a) {
                if (state().container == preview)
                    damage_preview(preview);
                return hovered ? pull(slidetopos2, a) : a;
            });
            damage_preview(preview);
        }
    }
}

void press_thumbnail(Container *thumb) {
    TRACY_ZONE;
    if (!thumb || !thumb->parent)
        return;
    if (*datum<bool>(thumb, "click_pending"))
        return;
    auto *preview = thumb->parent;
    auto *pressed = datum<bool>(thumb, "press_down");
    auto *end_time = datum<long>(thumb, "press_end_time");
    auto *press_amount = datum<float>(thumb, "press_amount");
    *pressed = true;
    *end_time = get_current_time_in_ms() + static_cast<long>(kPressInMs);
    animate(press_amount, 1.0f, kPressInMs, thumb->lifetime, [preview](bool) {
        if (state().container == preview)
            damage_preview(preview);
    }, [preview](float t) {
        if (state().container == preview)
            damage_preview(preview);
        const float inv = 1.0f - t;
        return 1.0f - inv * inv;
    });
    damage_preview(preview);
}

void start_thumbnail_grow_back(Container *thumb, std::function<void()> action) {
    TRACY_ZONE;
    if (!thumb || !thumb->parent)
        return;
    auto *preview = thumb->parent;
    auto *press_amount = datum<float>(thumb, "press_amount");
    auto fired = std::make_shared<bool>(false);
    auto fire_action = [action = std::move(action), fired]() {
        if (*fired || !action)
            return;
        *fired = true;
        later_immediate([action](Timer *) {
            action();
        });
    };

    animate(press_amount, 0.0f, kPressReleaseMs, thumb->lifetime, [preview, thumb, fire_action](bool finished) {
        if (!finished)
            return;
        if (state().container == preview) {
            *datum<bool>(thumb, "click_pending") = false;
            damage_preview(preview);
        }
        fire_action();
    }, [preview, fire_action](float t) {
        if (state().container == preview)
            damage_preview(preview);
        if (t >= kPressActionProgress)
            fire_action();
        return t;
    });
    damage_preview(preview);
}

void commit_thumbnail_click(Container *thumb, std::function<void()> action) {
    TRACY_ZONE;
    if (!thumb || !thumb->parent)
        return;
    auto *preview = thumb->parent;
    auto *pending = datum<bool>(thumb, "click_pending");
    if (*pending)
        return;
    *datum<bool>(thumb, "press_down") = false;
    *pending = true;

    auto *end_time = datum<long>(thumb, "press_end_time");
    auto *press_amount = datum<float>(thumb, "press_amount");
    const long now = get_current_time_in_ms();
    const float remaining_ms = static_cast<float>(std::max<long>(0, *end_time - now));
    const float shrink_ms = remaining_ms > 0.0f
        ? remaining_ms
        : (*press_amount < 0.999f ? kPressInMs * (1.0f - *press_amount) : 0.0f);

    if (shrink_ms > 0.0f) {
        animate(press_amount, 1.0f, shrink_ms, thumb->lifetime, [preview, thumb, action = std::move(action)](bool finished) mutable {
            if (!finished || state().container != preview)
                return;
            damage_preview(preview);
            start_thumbnail_grow_back(thumb, std::move(action));
        }, [preview](float t) {
            if (state().container == preview)
                damage_preview(preview);
            const float inv = 1.0f - t;
            return 1.0f - inv * inv;
        });
        damage_preview(preview);
        return;
    }

    start_thumbnail_grow_back(thumb, std::move(action));
}

void cancel_thumbnail_press(Container *thumb) {
    TRACY_ZONE;
    if (!thumb || !thumb->parent)
        return;
    if (*datum<bool>(thumb, "click_pending"))
        return;
    auto *pressed = datum<bool>(thumb, "press_down");
    if (!*pressed)
        return;
    *pressed = false;
    auto *preview = thumb->parent;
    auto *press_amount = datum<float>(thumb, "press_amount");
    animate(press_amount, 0.0f, kPressCancelMs, thumb->lifetime, [preview](bool) {
        if (state().container == preview)
            damage_preview(preview);
    }, [preview](float t) {
        if (state().container == preview)
            damage_preview(preview);
        return t;
    });
    damage_preview(preview);
}

// Keeps a rebuilt preview open while the pointer is still within the area the
// old preview covered. Closing a thumbnail can shrink the panel away from the
// cursor; the user should still be able to reach the next close button.
void watch_rebuilt_preview(const std::string &source, int generation, const Bounds &safe_bounds, int attempts = 10) {
    TRACY_ZONE;
    state().rebuilt_safe_bounds = safe_bounds;
    later(120, [source, generation, safe_bounds, attempts](Timer *) {
        auto &s = state();
        if (!s.container || s.source != source || s.generation != generation)
            return;
        const auto m = mouse();
        if (bounds_contains(s.container->real_bounds, (int) m.x, (int) m.y)) {
            s.rebuilt_safe_bounds = {};
            s.hovered = true;
            s.pending_close = false;
            s.generation++;
            return;
        }
        if (attempts <= 0 || !bounds_contains(safe_bounds, (int) m.x, (int) m.y)) {
            s.rebuilt_safe_bounds = {};
            dock_thumbnails::close();
            return;
        }
        watch_rebuilt_preview(source, generation, safe_bounds, attempts - 1);
    });
}

bool should_peek_window(int cid) {
    TRACY_ZONE;
    if (cid == -1 || !get_cid_container(cid))
        return false;
    if (hypriso->has_focus(cid) && !hypriso->is_hidden(cid) && hypriso->is_window_workspace_visible(cid))
        return false;
    return true;
}

Bounds peek_desktop_bounds(int cid) {
    TRACY_ZONE;
    const auto body = bounds_client(cid);
    const auto extents = extents_client(cid);
    const Bounds fallback(body.x - extents.left, body.y - extents.top,
                          body.w + extents.left + extents.right,
                          body.h + extents.top + extents.bottom);
    return hypriso->deco_thumbnail_desktop_bounds(cid, fallback);
}

void clear_peek() {
    TRACY_ZONE;
    auto &s = state();
    const bool had_peek = s.peek_cid != -1;
    s.peek_hover_cid = -1;
    s.peek_cid = -1;
    s.peek_from_dock = false;
    s.peek_token++;
    if (had_peek)
        damage_all();
}

float peek_capture_interval_ms(int cid) {
    TRACY_ZONE;
    int monitor = get_monitor(cid);
    if (monitor < 0)
        monitor = hypriso->monitor_from_cursor();
    const double fps = monitor >= 0 ? std::max(1.0, (double) hypriso->fps(monitor)) : 60.0;
    return static_cast<float>(std::max(1.0, 1000.0 / (fps * kPeekCaptureFpsFraction)));
}

bool peek_blocked() {
    return popup::is_open() || hypriso->dnd_active() || overview::is_showing() || snap_assist::is_showing();
}

void activate_peek(int cid, int token, bool from_dock) {
    TRACY_ZONE;
    auto &s = state();
    if (s.peek_token != token || s.peek_hover_cid != cid || s.peek_from_dock != from_dock)
        return;
    if (!from_dock && !s.container)
        return;
    if (peek_blocked())
        return;
    if (!should_peek_window(cid))
        return;
    hypriso->screenshot_deco(cid);
    if (!hypriso->has_deco_thumbnail(cid))
        return;
    s.peek_cid = cid;
    damage_all();

    const float interval = peek_capture_interval_ms(cid);
    later(interval, [cid, token, from_dock](Timer *t) {
        auto &s = state();
        const bool alive = s.peek_token == token && s.peek_cid == cid &&
            s.peek_from_dock == from_dock && (from_dock || s.container) &&
            !peek_blocked() && should_peek_window(cid);
        t->keep_running = alive;
        if (!alive)
            return;
        if (hypriso->screenshot_deco(cid)) {
            auto damage = peek_desktop_bounds(cid);
            if (damage.w > 0 && damage.h > 0) {
                damage.grow(4.0);
                hypriso->damage_box(damage);
            }
        }
        t->delay = peek_capture_interval_ms(cid);
    });
}

void begin_peek_hover(int cid, bool from_dock = false, int delay_ms = kPeekDelayMs) {
    TRACY_ZONE;
    auto &s = state();
    if (s.peek_hover_cid == cid && s.peek_from_dock == from_dock)
        return;
    s.peek_hover_cid = cid;
    s.peek_from_dock = from_dock;
    const int token = ++s.peek_token;
    if (s.peek_cid != -1 && s.peek_cid != cid) {
        s.peek_cid = -1;
        damage_all();
    }
    if (delay_ms <= 0) {
        activate_peek(cid, token, from_dock);
        return;
    }
    later(delay_ms, [cid, token, from_dock](Timer *) {
        activate_peek(cid, token, from_dock);
    });
}

void end_peek_hover(int cid, bool from_dock = false) {
    TRACY_ZONE;
    auto &s = state();
    if (s.peek_from_dock != from_dock)
        return;
    if (cid != -1 && s.peek_hover_cid != cid && s.peek_cid != cid)
        return;
    if (cid == -1 || s.peek_hover_cid == cid) {
        s.peek_hover_cid = -1;
        s.peek_token++;
    }
    if (cid == -1 || s.peek_cid == cid) {
        const bool had_peek = s.peek_cid != -1;
        s.peek_cid = -1;
        if (had_peek)
            damage_all();
    }
    if (s.peek_hover_cid == -1 && s.peek_cid == -1)
        s.peek_from_dock = false;
}

void paint_hovered_window_peek(int monitor_id) {
    TRACY_ZONE;
    auto &s = state();
    if (s.peek_cid == -1)
        return;
    if (hypriso->rendering_snapshot() || hypriso->capturing_decos() || peek_blocked())
        return;
    if (!should_peek_window(s.peek_cid))
        return;
    if (!hypriso->has_deco_thumbnail(s.peek_cid))
        return;

    const Bounds deco = peek_desktop_bounds(s.peek_cid);
    if (deco.w <= 0 || deco.h <= 0)
        return;

    const Bounds mb = bounds_monitor(monitor_id);
    if (deco.intersection(mb).empty())
        return;

    Bounds render_box = deco;
    render_box.x -= mb.x;
    render_box.y -= mb.y;
    render_box.scale(scale(monitor_id)).round();

    const bool prev_clip = hypriso->clip;
    hypriso->clip = false;
    hypriso->draw_deco_thumbnail(s.peek_cid, render_box, 0, 2.0f, 0, 1.0f);
    hypriso->clip = prev_clip;
}

long capture_thumbnails(Container *preview) {
    TRACY_ZONE;
    if (!preview || preview->children.empty())
        return thumbnail_capture::preview_interval_ms;

    auto &s = state();
    const int monitor = *datum<int>(preview, "mid");
    thumbnail_capture::Batch batch(s.captures, monitor, false, thumbnail_capture::active_workspaces());
    for (auto *thumb : preview->children) {
        const int cid = *datum<int>(thumb, "cid");
        if (!get_cid_container(cid))
            continue;
        const bool hovered = thumb->state.mouse_hovering ||
            (s.dnd_hover_cid != -1 && s.dnd_hover_cid == cid) ||
            std::any_of(thumb->children.begin(), thumb->children.end(), [](Container *sub) { return sub->state.mouse_hovering; });
        batch.add_preview(cid, hovered, thumb->real_bounds);
    }
    return batch.capture_previews();
}

void destroy_now(bool preserve_dock_peek = false, bool preserve_gradients = false) {
    TRACY_ZONE;
    auto &s = state();
    s.dnd_hover_cid = -1;
    s.dnd_over_preview = false;
    if (!preserve_dock_peek) {
        s.peek_hover_cid = -1;
        s.peek_cid = -1;
        s.peek_from_dock = false;
        s.peek_token++;
    }
    s.open = false;
    s.generation++;
    s.refresh_token++;
    s.pending_close = false;
    s.hovered = false;
    s.has_anchor = false;
    s.has_icon = false;
    s.rebuilt_safe_bounds = {};
    s.source.clear();
    s.ids.clear();
    s.captures = {};
    s.last_glow = {};
    if (!preserve_gradients)
        free_gradients();
    if (!s.container)
        return;
    auto *c = s.container;
    s.container = nullptr;
    if (auto *parent = c->parent) {
        parent->children.erase(std::remove(parent->children.begin(), parent->children.end(), c), parent->children.end());
    }
    delete c;
    damage_all();
}

bool cursor_over_dock(double x, double y, Bounds *out = nullptr) {
    TRACY_ZONE;
    for (auto *c : actual_root->children) {
        if (c->custom_type != (int) TYPE::LAYER)
            continue;
        const int cid = *datum<int>(c, "cid");
        if (!is_dock_layer(cid))
            continue;
        Bounds b = bounds_layer(cid);
        if (b.w <= 0 || b.h <= 0)
            b = c->real_bounds;
        if (b.w <= 0 || b.h <= 0)
            continue;
        if (bounds_contains(b, (int) x, (int) y)) {
            if (out)
                *out = b;
            return true;
        }
    }
    return false;
}

int dock_edge_for(const Bounds &dock, const Bounds &monitor) {
    TRACY_ZONE;
    // Docks are strips anchored to one monitor edge; compare against the
    // reserved monitor box so a full-width dock still resolves correctly.
    if (dock.w >= dock.h) {
        const double to_top = std::abs(dock.y - monitor.y);
        const double to_bottom = std::abs(monitor.bottom() - dock.bottom());
        return to_top < to_bottom ? kEdgeTop : kEdgeBottom;
    }
    const double to_left = std::abs(dock.x - monitor.x);
    const double to_right = std::abs(monitor.right() - dock.right());
    return to_left < to_right ? kEdgeLeft : kEdgeRight;
}

// While a drag-and-drop is in progress the normal hover events can be held back
// (the button that started the drag is still down), so poll the cursor instead.
// Keeps the preview open while the drag is over it, and raises the window of a
// thumbnail the drag has rested on for kDndRaiseMs so the drop can land there.
void watch_dnd_hover() {
    TRACY_ZONE;
    auto &s = state();
    if (s.dnd_watching)
        return;
    s.dnd_watching = true;
    later(kDndPollMs, [](Timer *) {
        auto &s = state();
        s.dnd_watching = false;
        if (!s.container)
            return;
        if (!hypriso->dnd_active()) {
            if (s.dnd_over_preview) {
                s.dnd_over_preview = false;
                s.hovered = false;
                dock_thumbnails::close();
            }
            if (s.dnd_hover_cid != -1) {
                s.dnd_hover_cid = -1;
                damage_all();
            }
            return;
        }

        const auto m = mouse();
        dock_thumbnails::on_mouse_move((int) m.x, (int) m.y);
        const bool over = bounds_contains(s.container->real_bounds, (int) m.x, (int) m.y);
        if (over && !s.dnd_over_preview) {
            s.dnd_over_preview = true;
            s.hovered = true;
            s.pending_close = false;
            s.generation++;
        } else if (!over && s.dnd_over_preview) {
            s.dnd_over_preview = false;
            s.hovered = false;
            dock_thumbnails::close();
        }

        int cid = -1;
        if (over) {
            for (auto *thumb : s.container->children) {
                if (bounds_contains(thumb->real_bounds, (int) m.x, (int) m.y)) {
                    cid = *datum<int>(thumb, "cid");
                    break;
                }
            }
        }
        const long now = get_current_time_in_ms();
        if (cid != s.dnd_hover_cid) {
            s.dnd_hover_cid = cid;
            s.dnd_hover_start = now;
            update_thumbnail_hover(s.container);
            damage_all();
        } else if (cid != -1 && now - s.dnd_hover_start >= kDndRaiseMs) {
            hypriso->set_hidden(cid, false);
            hypriso->bring_to_front(cid);
            hypriso->hold_focus_during_dnd(cid);
            destroy_now();
            return;
        }
        watch_dnd_hover();
    });
}

void paint_preview(Container *actual_root, Container *c) {
    TRACY_ZONE;
    auto *root = get_rendering_root();
    if (!root)
        return;
    auto [rid, s, stage, active_id] = roots_info(actual_root, root);
    if (stage != (int) STAGE::RENDER_PRE_CURSOR)
        return;
    if (rid != *datum<int>(c, "mid"))
        return;

    if (c->pre_layout)
        c->pre_layout(actual_root, c, actual_root->real_bounds);

    renderfix
    const float rounding = std::round(8 * s);
    render_drop_shadow(rid, 1.0, {0, 0, 0, .025f}, rounding, 2.0f, c->real_bounds, std::round(20 * s));
    auto b = c->real_bounds;
    rect(b, {.18, .18, .18, 1.0f}, 0, rounding, 2.0f, true, 1.0f);
    // The border expands its input bounds by its monitor-scaled thickness.
    b.shrink(std::round(s));
    border(b, {.3, .3, .3, 1.0f}, 1.0f, 0, rounding, 2.0f, false);
}

void paint_preview_after(Container *actual_root, Container *c) {
    TRACY_ZONE;
    auto *root = get_rendering_root();
    if (!root)
        return;
    auto [rid, s, stage, active_id] = roots_info(actual_root, root);
    if (stage != (int) STAGE::RENDER_PRE_CURSOR)
        return;
    if (rid != *datum<int>(c, "mid"))
        return;

    renderfix
    auto clip_bounds = c->real_bounds;
    if (hypriso->clip)
        clip_bounds = clip_bounds.intersection(hypriso->clipbox);
    if (clip_bounds.empty())
        return;
    clip(clip_bounds, 1.0);

    ensure_gradients(rid);
    auto &st = state();
    auto mou = mouse();
    const auto monitor_bounds = bounds_monitor(rid);
    mou.x -= monitor_bounds.x;
    mou.y -= monitor_bounds.y;

    const float rounding = std::round(8 * s);
    {
        auto info = st.grad_outer;
        std::vector<MatteCommands> commands;
        MatteCommands command;
        command.bounds = c->real_bounds;
        command.bounds.shrink(std::round(s));
        command.bounds.round();
        command.thickness = 1.0;
        command.type = 1;
        // Matte borders add their thickness to the supplied corner radius.
        command.roundness = std::max(0.0f, rounding - std::round(s));
        commands.push_back(command);

        draw_texture_matted(info, std::round(mou.x * s - info.w * .5), std::round(mou.y * s - info.h * .5), commands);
    }
    {
        auto info = st.grad_inner;
        std::vector<MatteCommands> commands;
        MatteCommands command;
        bool hovered = false;
        for (auto *ch : c->children) {
            const int cid = *datum<int>(ch, "cid");
            if (ch->state.mouse_hovering || (st.dnd_hover_cid != -1 && st.dnd_hover_cid == cid))
                hovered = true;
            command.bounds = render_bounds(ch->real_bounds, rid);
            command.bounds.shrink(1.0);
            command.bounds.round();
            command.thickness = 1.0;
            command.type = 1;
            command.roundness = 8 * s;
            commands.push_back(command);
        }
        draw_texture_matted(info, std::round(mou.x * s - info.w * .5), std::round(mou.y * s - info.h * .5),
                            commands, hovered ? 1.0f : .5f);
    }
    {
        auto info = st.grad_inner_rect;
        for (auto *ch : c->children) {
            const float alpha = *datum<float>(ch, "active_amount");
            if (alpha > 0.0f) {
                std::vector<MatteCommands> commands;
                MatteCommands command;
                command.bounds = render_bounds(ch->real_bounds, rid);
                command.bounds.round();
                command.type = 2;
                command.roundness = 8 * s;
                commands.push_back(command);
                draw_texture_matted(info,
                    std::round(mou.x * s - info.w * .5),
                    std::round(mou.y * s - info.h * .5),
                    commands, alpha);
            }
        }
    }
}

void paint_thumbnail(Container *actual_root, Container *c) {
    TRACY_ZONE;
    auto *root = get_rendering_root();
    if (!root)
        return;
    auto [rid, s, stage, active_id] = roots_info(actual_root, root);
    if (stage != (int) STAGE::RENDER_PRE_CURSOR)
        return;
    if (rid != *datum<int>(c, "mid"))
        return;

    renderfix
    const int cid = *datum<int>(c, "cid");
    const float rounding = std::round(8 * s);
    // Keep the screenshot's aspect ratio: a window wider than the preview gets
    // letterboxed and vertically centered instead of being stretched wider.
    Bounds thumb = c->real_bounds;
    const auto size = hypriso->thumbnail_size(cid);
    if (size.w > 1 && size.h > 1) {
        const double aspect = size.w / size.h;
        const double w = std::min(thumb.w, thumb.h * aspect);
        const double h = w / aspect;
        thumb = Bounds(thumb.x + (thumb.w - w) * .5, thumb.y + (thumb.h - h) * .5, w, h);
    }
    hypriso->draw_thumbnail(cid, thumb, rounding, 2.0f, 0);

    // Window title along the bottom, styled like the drag workspace switcher's
    // "Desktop #" label: a translucent black bar with white text on it.
    const std::string title = hypriso->title_name(cid);
    if (!title.empty()) {
        auto *text = get_cached_texture(root, c, "dock_thumb_title", set->font, title, RGBA(1, 1, 1, 1), 12);
        if (text && text->id != -1) {
            const double padding = std::round(6 * s);
            auto b = c->real_bounds;
            const double bar_h = std::min<double>(b.h, std::max<double>(text->h + padding, std::round(b.h * .25)));
            b.y += b.h - bar_h;
            b.h = bar_h;
            b.round();
            rect(b, {0, 0, 0, .5f}, 3, rounding);

            clip(c->real_bounds, 1.0);
            draw_texture(*text, {c->real_bounds.x + padding, b.y + (bar_h - text->h) * .5, (double) text->w, (double) text->h},
                         1.0, c->real_bounds.w - padding * 2);
        }
    }

    const float active_amount = *datum<float>(c, "active_amount");
    auto b = c->real_bounds;
    if (active_amount > 0.0f)
        rect(b, {1, 1, 1, .05f * active_amount}, 0, rounding, 2.0f, false);

    b.shrink(2.0);
    b.round();
    border(b, {1, 1, 1, .1f}, 1.0f, 0, rounding, 2.0f, false);
}

void paint_close_button(Container *actual_root, Container *c) {
    TRACY_ZONE;
    auto *root = get_rendering_root();
    if (!root)
        return;
    auto [rid, s, stage, active_id] = roots_info(actual_root, root);
    if (stage != (int) STAGE::RENDER_PRE_CURSOR)
        return;
    if (rid != *datum<int>(c, "mid"))
        return;

    renderfix
    auto b = c->real_bounds;
    b.round();
    const double rounding = std::round(b.w * .5);
    const bool hot = c->state.mouse_hovering || c->state.mouse_pressing;
    const RGBA bg = hot ? RGBA(.78f, .22f, .22f, .95f) : RGBA(0, 0, 0, .55f);
    rect(b, bg, 0, rounding, 2.0f);
    border(b, {1, 1, 1, .22}, std::max(1.0f, std::round(s)), 0, rounding, 2.0f);

    // Cache on the monitor root so rebuilding the preview does not leak a
    // texture per close button (and each monitor keeps its own scale).
    auto *texture = get_cached_texture(root, root, "dock_thumb_close", icon_font,
        "\uE8BB", RGBA(1, 1, 1, 1), 10);
    if (texture && texture->id != -1)
        draw_texture(*texture, center_x(c, texture->w), center_y(c, texture->h), .95f);
}

// Creates the overlay container and its thumbnails. Does not check whether the
// cursor is over the dock, so it can rebuild the preview after closing a window.
void build_preview(const std::vector<int> &ids, const Placement *placement = nullptr,
                   const std::string &source = "") {
    TRACY_ZONE;
    if (ids.empty()) {
        destroy_now();
        return;
    }

    const auto m = mouse();
    const int mid = hypriso->monitor_from_cursor();
    if (mid < 0)
        return;

    const Bounds mb = bounds_reserved_monitor(mid);
    if (mb.w <= 0 || mb.h <= 0)
        return;

    Bounds dock_b;
    int edge = kEdgeBottom;
    if (placement && placement->dock.w > 0 && placement->dock.h > 0) {
        dock_b = placement->dock;
        edge = placement->edge;
    } else if (cursor_over_dock(m.x, m.y, &dock_b)) {
        edge = dock_edge_for(dock_b, mb);
    } else {
        edge = m.y < mb.y + mb.h * .5 ? kEdgeTop : kEdgeBottom;
        const float thickness = 40;
        switch (edge) {
            case kEdgeTop: dock_b = Bounds(mb.x, mb.y, mb.w, thickness); break;
            case kEdgeRight: dock_b = Bounds(mb.right() - thickness, mb.y, thickness, mb.h); break;
            case kEdgeLeft: dock_b = Bounds(mb.x, mb.y, thickness, mb.h); break;
            default: dock_b = Bounds(mb.x, mb.bottom() - thickness, mb.w, thickness); break;
        }
    }

    const bool vertical = edge == kEdgeLeft || edge == kEdgeRight;

    // Capture before measuring the aspect ratio: a window that was never
    // captured has no thumbnail geometry yet, and falling back to 16:9 would
    // stretch the resulting screenshot. The fresh capture also makes sure the
    // width can be squeezed to the screenshot's real aspect ratio.
    const long initial_capture_time = get_current_time_in_ms();
    for (int cid : ids)
        hypriso->screenshot(cid);

    struct Item {
        int cid;
        double aspect;
    };
    std::vector<Item> items;
    items.reserve(ids.size());
    for (int cid : ids) {
        auto t = hypriso->thumbnail_size(cid);
        double aspect = (t.w > 1 && t.h > 1) ? t.w / t.h : 16.0 / 9.0;
        aspect = std::clamp(aspect, .4, 4.0);
        items.push_back({cid, aspect});
    }

    const int n = (int) items.size();
    const bool grid = n > kStripMax;

    int cols = 1;
    int rows = n;
    if (grid) {
        if (vertical) {
            rows = kGridLineMax;
            cols = (n + rows - 1) / rows;
        } else {
            cols = kGridLineMax;
            rows = (n + cols - 1) / cols;
        }
    } else if (!vertical) {
        cols = n;
        rows = 1;
    }

    const double max_panel_w = mb.w * kMaxPageFraction;
    const double max_panel_h = mb.h * kMaxPageFraction;

    double sum_along = 0;
    double max_w_unit = vertical ? 1.0 : 0.0;
    double max_h_unit = vertical ? 0.0 : 1.0;
    for (const auto &item : items) {
        if (vertical) {
            sum_along += 1.0 / item.aspect;
            max_h_unit = std::max(max_h_unit, 1.0 / item.aspect);
        } else {
            sum_along += item.aspect;
            max_w_unit = std::max(max_w_unit, item.aspect);
        }
    }

    std::vector<double> widths(n), heights(n);
    double cw = 0;
    double ch = 0;
    double cell_w = 0;
    double cell_h = 0;

    if (!grid) {
        // A single strip: every thumbnail shares the same short side.
        double s = kThumbSize;
        if (vertical)
            s = std::min<double>(kThumbSize * 1.5, mb.w * .35);

        const double gaps = kGap * std::max(0, n - 1);
        if (vertical) {
            const double avail_h = std::max(1.0, max_panel_h - 2 * kPad - gaps);
            const double avail_w = std::max(1.0, max_panel_w - 2 * kPad);
            if (sum_along > 0)
                s = std::min(s, avail_h / sum_along);
            s = std::min(s, avail_w);
        } else {
            const double avail_w = std::max(1.0, max_panel_w - 2 * kPad - gaps);
            const double avail_h = std::max(1.0, max_panel_h - 2 * kPad);
            if (sum_along > 0)
                s = std::min(s, avail_w / sum_along);
            s = std::min(s, avail_h);
        }
        s = std::max(1.0, s);

        double sum_w = 0;
        double sum_h = 0;
        for (int i = 0; i < n; i++) {
            if (vertical) {
                widths[i] = std::round(s);
                heights[i] = std::max(1.0, std::round(s / items[i].aspect));
            } else {
                widths[i] = std::min<double>(kThumbMaxWidth, std::max(1.0, std::round(s * items[i].aspect)));
                heights[i] = std::round(s);
            }
            sum_w += widths[i];
            sum_h += heights[i];
        }

        if (vertical) {
            cw = std::round(s) + 2 * kPad;
            ch = sum_h + gaps + 2 * kPad;
        } else {
            cw = sum_w + gaps + 2 * kPad;
            ch = std::round(s) + 2 * kPad;
        }
    } else {
        // A grid with uniform cells; each thumbnail keeps its own aspect ratio.
        double s = kThumbSize;
        const double avail_w = std::max(1.0, max_panel_w - 2 * kPad - (cols - 1) * kGap);
        const double avail_h = std::max(1.0, max_panel_h - 2 * kPad - (rows - 1) * kGap);
        if (max_w_unit > 0)
            s = std::min(s, (avail_w / cols) / max_w_unit);
        if (max_h_unit > 0)
            s = std::min(s, (avail_h / rows) / max_h_unit);
        s = std::max(1.0, s);

        cell_w = std::max(1.0, std::round(max_w_unit * s));
        if (!vertical)
            cell_w = std::min<double>(kThumbMaxWidth, cell_w);
        cell_h = std::max(1.0, std::round(max_h_unit * s));
        cw = cols * cell_w + (cols - 1) * kGap + 2 * kPad;
        ch = rows * cell_h + (rows - 1) * kGap + 2 * kPad;

        for (int i = 0; i < n; i++) {
            const double aspect = items[i].aspect;
            double w;
            double h;
            if (cell_w / cell_h > aspect) {
                h = cell_h;
                w = h * aspect;
            } else {
                w = cell_w;
                h = w / aspect;
            }
            widths[i] = std::max(1.0, std::round(w));
            heights[i] = std::max(1.0, std::round(h));
        }
    }

    double anchor_x = m.x;
    double anchor_y = m.y;
    if (placement && placement->has_icon) {
        // Center the preview on the dock icon rather than the cursor.
        anchor_x = dock_b.x + placement->icon.x + placement->icon.w * .5;
        anchor_y = dock_b.y + placement->icon.y + placement->icon.h * .5;
    } else if (placement && placement->has_center) {
        anchor_x = placement->center_x;
        anchor_y = placement->center_y;
    }

    double x = 0;
    double y = 0;
    if (vertical) {
        y = std::clamp<double>(anchor_y - ch * .5, mb.y + kDockMargin, std::max<double>(mb.y + kDockMargin, mb.bottom() - ch - kDockMargin));
        if (edge == kEdgeRight)
            x = dock_b.x - kDockMargin - cw;
        else
            x = dock_b.right() + kDockMargin;
    } else {
        x = std::clamp<double>(anchor_x - cw * .5, mb.x + kDockMargin, std::max<double>(mb.x + kDockMargin, mb.right() - cw - kDockMargin));
        if (edge == kEdgeBottom)
            y = dock_b.y - kDockMargin - ch;
        else
            y = dock_b.bottom() + kDockMargin;
    }
    x = std::clamp<double>(x, mb.x + kDockMargin, std::max<double>(mb.x + kDockMargin, mb.right() - cw - kDockMargin));
    y = std::clamp<double>(y, mb.y + kDockMargin, std::max<double>(mb.y + kDockMargin, mb.bottom() - ch - kDockMargin));

    auto *preview = actual_root->child((int) std::round(cw), (int) std::round(ch));
    preview->custom_type = (int) TYPE::DOCK_THUMBNAILS;
    preview->z_index = 2000;
    preview->wanted_bounds = Bounds(x, y, cw, ch);
    preview->real_bounds = Bounds(x, y, cw, ch);
    preview->automatically_paint_children = true;
    preview->receive_events_even_if_obstructed = true;
    *datum<int>(preview, "mid") = mid;
    *datum<bool>(preview, "vertical") = vertical;
    *datum<bool>(preview, "grid") = grid;
    *datum<int>(preview, "cols") = cols;
    *datum<int>(preview, "rows") = rows;
    *datum<double>(preview, "cell_w") = cell_w;
    *datum<double>(preview, "cell_h") = cell_h;

    consume_everything(preview);
    preview->when_mouse_enters_container = paint {
        auto &s = state();
        s.rebuilt_safe_bounds = {};
        s.hovered = true;
        s.pending_close = false;
        s.generation++;
        consume_event(root, c);
    };
    preview->when_mouse_leaves_container = paint {
        state().hovered = false;
        if (!state().peek_from_dock)
            clear_peek();
        dock_thumbnails::close();
    };
    preview->when_paint = paint_preview;
    preview->after_paint = paint_preview_after;
    preview->pre_layout = [](Container *root, Container *c, const Bounds &) {
        const bool vertical = *datum<bool>(c, "vertical");
        const bool grid = *datum<bool>(c, "grid");
        const int cols = std::max(1, *datum<int>(c, "cols"));
        const double cell_w = *datum<double>(c, "cell_w");
        const double cell_h = *datum<double>(c, "cell_h");

        double x = c->real_bounds.x + kPad;
        double y = c->real_bounds.y + kPad;
        int index = 0;
        for (auto *thumb : c->children) {
            if (grid) {
                const int col = index % cols;
                const int row = index / cols;
                const double cx = x + col * (cell_w + kGap);
                const double cy = y + row * (cell_h + kGap);
                const double tw = thumb->wanted_bounds.w;
                const double th = thumb->wanted_bounds.h;
                thumb->real_bounds = Bounds(
                    std::round(cx + (cell_w - tw) * .5),
                    std::round(cy + (cell_h - th) * .5),
                    tw, th);
            } else {
                thumb->real_bounds = Bounds(x, y, thumb->wanted_bounds.w, thumb->wanted_bounds.h);
                if (vertical)
                    y += thumb->wanted_bounds.h + kGap;
                else
                    x += thumb->wanted_bounds.w + kGap;
            }

            const float press_amount = *datum<float>(thumb, "press_amount");
            const double scale = 1.0 - (kPressShrink * press_amount);
            if (scale != 1.0)
                thumb->real_bounds.scale_from_center(scale);

            // Position the close button in this thumbnail's top-right corner.
            for (auto *close : thumb->children) {
                const double size = close->wanted_bounds.w;
                const double room = std::min(thumb->real_bounds.w, thumb->real_bounds.h) - size;
                const double inset = std::clamp<double>(room * .5, 0.0, kCloseInset);
                close->real_bounds = Bounds(
                    thumb->real_bounds.x + thumb->real_bounds.w - inset - size,
                    thumb->real_bounds.y + inset,
                    size, size);
            }
            index++;
        }
    };
    preview->on_closed = [](Container *c) {
        auto &s = state();
        if (s.container == c) {
            s.container = nullptr;
            s.open = false;
            s.ids.clear();
            s.source.clear();
            s.hovered = false;
            s.pending_close = false;
            s.has_anchor = false;
            s.has_icon = false;
            s.rebuilt_safe_bounds = {};
            s.refresh_token++;
            if (!s.peek_from_dock) {
                s.peek_hover_cid = -1;
                s.peek_cid = -1;
                s.peek_token++;
            }
            s.captures = {};
            s.last_glow = {};
            free_gradients();
        }
    };

    for (int i = 0; i < n; i++) {
        auto *thumb = preview->child((int) widths[i], (int) heights[i]);
        thumb->z_index = i;
        thumb->wanted_bounds = Bounds(0, 0, widths[i], heights[i]);
        thumb->real_bounds = Bounds(0, 0, widths[i], heights[i]);
        // Keep the thumbnail hovered while the pointer is over its close
        // button, which sits above it in the pierced list.
        thumb->receive_events_even_if_obstructed_by_one = true;
        *datum<int>(thumb, "cid") = items[i].cid;
        *datum<int>(thumb, "mid") = mid;
        *datum<bool>(thumb, "was_active") = false;
        *datum<float>(thumb, "active_amount") = 0.0f;
        *datum<float>(thumb, "press_amount") = 0.0f;
        *datum<bool>(thumb, "press_down") = false;
        *datum<bool>(thumb, "click_pending") = false;
        *datum<long>(thumb, "press_end_time") = 0;
        thumb->when_paint = paint_thumbnail;
        thumb->when_mouse_enters_container = paint {
            consume_event(root, c);
            begin_peek_hover(*datum<int>(c, "cid"));
            update_thumbnail_hover(c->parent);
            damage_all();
        };
        thumb->when_mouse_leaves_container = paint {
            cancel_thumbnail_press(c);
            end_peek_hover(*datum<int>(c, "cid"));
            update_thumbnail_hover(c->parent);
            damage_all();
        };
        thumb->when_mouse_down = paint {
            if (c->state.mouse_button_pressed != BTN_LEFT && c->state.mouse_button_pressed != BTN_RIGHT &&
                c->state.mouse_button_pressed != BTN_MIDDLE)
                return;
            for (auto *child : c->children) {
                if (bounds_contains(child->real_bounds, root->mouse_current_x, root->mouse_current_y))
                    return;
            }
            consume_event(root, c);
            press_thumbnail(c);
        };
        thumb->when_drag_end = paint {
            if (!bounds_contains(c->real_bounds, root->mouse_current_x, root->mouse_current_y))
                cancel_thumbnail_press(c);
        };
        thumb->when_clicked = paint {
            if (c->state.mouse_button_pressed == BTN_MIDDLE) {
                consume_event(root, c);
                const int cid = *datum<int>(c, "cid");
                commit_thumbnail_click(c, [cid]() {
                    close_window(cid);
                    dock_thumbnails::remove_window(cid);
                });
                return;
            }
            if (c->state.mouse_button_pressed == BTN_RIGHT) {
                consume_event(root, c);
                const int cid = *datum<int>(c, "cid");
                commit_thumbnail_click(c, [cid]() {
                    auto &s = state();
                    if (!s.container)
                        return;
                    clear_peek();
                    titlebar::titlebar_right_click(cid);
                    // The preview paints in RENDER_PRE_CURSOR; lift the menu
                    // above it so it is not hidden behind the thumbnails.
                    popup::set_above_overlays();
                    s.pending_close = false;
                    s.generation++;
                });
                return;
            }
            if (c->state.mouse_button_pressed != BTN_LEFT) {
                cancel_thumbnail_press(c);
                return;
            }

            // The close button handles its own click; do not restore/raise the
            // window when the click landed on it.
            for (auto *child : c->children) {
                if (bounds_contains(child->real_bounds, root->mouse_current_x, root->mouse_current_y)) {
                    cancel_thumbnail_press(c);
                    return;
                }
            }

            consume_event(root, c);
            const int cid = *datum<int>(c, "cid");
            commit_thumbnail_click(c, [cid]() {
                hypriso->set_hidden(cid, false);
                hypriso->bring_to_front(cid);
                dock_thumbnails::open({});
            });
        };

        thumb->on_closed = [](Container *c) {
            // The cached title texture belongs to this thumbnail; release it
            // when the preview is rebuilt so it does not leak.
            auto *title = datum<TextureInfo>(c, "dock_thumb_title");
            if (title->id != -1) {
                free_text_texture(title->id);
                title->id = -1;
            }
        };

        const double close_size = std::round(std::clamp(0.35 * std::min(widths[i], heights[i]), (double) kCloseMinSize, (double) kCloseMaxSize));
        auto *close = thumb->child((int) close_size, (int) close_size);
        close->z_index = 100;
        close->wanted_bounds = Bounds(0, 0, close_size, close_size);
        close->real_bounds = Bounds(0, 0, close_size, close_size);
        *datum<int>(close, "cid") = items[i].cid;
        *datum<int>(close, "mid") = mid;
        close->when_paint = paint_close_button;
        close->when_mouse_down = consume_event;
        close->when_mouse_up = consume_event;
        close->when_mouse_enters_container = paint {
            consume_event(root, c);
            damage_all();
        };
        close->when_mouse_leaves_container = paint {
            damage_all();
        };
        close->when_clicked = paint {
            if (c->state.mouse_button_pressed != BTN_LEFT)
                return;
            if (!bounds_contains(c->real_bounds, root->mouse_current_x, root->mouse_current_y))
                return;

            consume_event(root, c);
            const int cid = *datum<int>(c, "cid");
            later_immediate([cid](Timer *) {
                close_window(cid);
                dock_thumbnails::remove_window(cid);
            });
        };
    }

    auto &s = state();
    s.open = true;
    s.container = preview;
    s.ids = ids;
    s.source = source;
    s.hovered = false;
    s.pending_close = false;
    s.generation++;
    s.anchor_dock = dock_b;
    s.anchor_edge = edge;
    s.has_anchor = true;
    s.anchor_icon = placement && placement->has_icon ? placement->icon : Bounds{};
    s.has_icon = placement && placement->has_icon;
    const int token = ++s.refresh_token;

    s.captures = {};
    for (int cid : ids)
        s.captures.windows[cid] = initial_capture_time;

    ensure_gradients(mid);
    preview->pre_layout(actual_root, preview, actual_root->real_bounds);
    damage_all();

    later(thumbnail_capture::preview_interval_ms, [preview, token](Timer *t) {
        auto &s = state();
        t->keep_running = s.container && s.container == preview && s.refresh_token == token;
        if (!t->keep_running)
            return;
        t->delay = static_cast<float>(capture_thumbnails(preview));
    });

    if (hypriso->dnd_active())
        watch_dnd_hover();
}

} // namespace

void dock_thumbnails::open(const std::vector<int> &ids, const Bounds &icon, const std::string &source) {
    TRACY_ZONE;
    auto &s = state();

    if (ids.empty()) {
        destroy_now();
        return;
    }

    // A right-click menu or snap assist is showing; do not cover it with a hover preview.
    if (popup::is_open() || snap_assist::is_showing())
        return;

    // The hover timer fires on the dock thread; by the time it reaches us the
    // cursor may have left the dock already. Use the stored dock placement when
    // refreshing an already visible preview from a non-dock position.
    const auto m = mouse();
    Bounds dock_b;
    int edge = kEdgeBottom;
    bool have_dock = false;
    bool over_dock = false;
    if (cursor_over_dock(m.x, m.y, &dock_b)) {
        const int mid = hypriso->monitor_from_cursor();
        if (mid < 0)
            return;
        const Bounds mb = bounds_reserved_monitor(mid);
        if (mb.w <= 0 || mb.h <= 0)
            return;
        edge = dock_edge_for(dock_b, mb);
        have_dock = true;
        over_dock = true;
    } else if (s.open && s.has_anchor) {
        dock_b = s.anchor_dock;
        edge = s.anchor_edge;
        have_dock = true;
    }
    if (!have_dock)
        return;

    const bool cursor_was_over_preview = s.container && bounds_contains(s.container->real_bounds, (int) m.x, (int) m.y);
    const bool has_icon = icon.w > 0 && icon.h > 0;
    if (s.open && same_ids(s.ids, ids) && s.source == source &&
        (!has_icon || (s.has_icon && same_bounds(s.anchor_icon, icon)))) {
        if (over_dock || cursor_was_over_preview) {
            s.pending_close = false;
            s.generation++;
        }
        damage_all();
        return;
    }

    const Bounds old_preview_bounds = s.container ? s.container->real_bounds : Bounds{};
    const bool preserve_dock_peek = s.peek_from_dock && ids.size() == 1 &&
        (s.peek_hover_cid == ids[0] || s.peek_cid == ids[0]);
    destroy_now(preserve_dock_peek, true);

    Placement placement;
    placement.dock = dock_b;
    placement.edge = edge;
    placement.has_icon = has_icon;
    placement.icon = icon;
    build_preview(ids, &placement, source);

    // When a visible preview was rebuilt underneath the pointer, keep it
    // hovered. If it moved away from the pointer but the cursor is still in the
    // old panel area, keep it open for a moment so the user can keep closing
    // thumbnails with the X buttons.
    auto &next = state();
    if (!next.container)
        return;
    if (bounds_contains(next.container->real_bounds, (int) m.x, (int) m.y)) {
        next.hovered = true;
        next.pending_close = false;
        next.generation++;
    } else if (cursor_was_over_preview) {
        next.hovered = false;
        next.pending_close = false;
        watch_rebuilt_preview(next.source, next.generation, union_bounds(old_preview_bounds, next.container->real_bounds));
    } else if (!over_dock) {
        dock_thumbnails::close();
    }
}

void dock_thumbnails::refresh_if_open(const std::string &source, const std::vector<int> &ids, const Bounds &icon,
                                      bool allow_switch) {
    TRACY_ZONE;
    auto &s = state();
    if (!s.open)
        return;
    // Do not replace the preview while a context menu or snap assist is open.
    if (popup::is_open() || snap_assist::is_showing())
        return;
    // Background reflows (new windows, dock relayout) may only update the
    // preview owned by the icon they came from. Switching to another icon is
    // reserved for actual hover, otherwise the preview jumps around whenever a
    // new window appears while it is visible.
    if (s.source != source && !allow_switch)
        return;

    if (ids.empty()) {
        destroy_now();
        return;
    }

    const bool has_icon = icon.w > 0 && icon.h > 0;
    if (s.source == source && same_ids(s.ids, ids) &&
        (!has_icon || (s.has_icon && same_bounds(s.anchor_icon, icon))))
        return;

    open(ids, icon, source);
}

void dock_thumbnails::remove_window(int cid) {
    TRACY_ZONE;
    auto &s = state();
    if (!s.container)
        return;

    std::vector<int> ids;
    ids.reserve(s.ids.size());
    for (int id : s.ids)
        if (id != cid)
            ids.push_back(id);

    if (ids.empty()) {
        destroy_now();
        return;
    }

    const bool had_anchor = s.has_anchor;
    const bool had_icon = s.has_icon;
    const Bounds old_icon = s.anchor_icon;
    const Bounds old_preview_bounds = s.container->real_bounds;
    const std::string source = s.source;
    Placement placement;
    if (had_anchor) {
        placement.dock = s.anchor_dock;
        placement.edge = s.anchor_edge;
        placement.has_center = true;
        placement.center_x = s.container->real_bounds.x + s.container->real_bounds.w * .5;
        placement.center_y = s.container->real_bounds.y + s.container->real_bounds.h * .5;
    }

    destroy_now(false, true);
    build_preview(ids, had_anchor ? &placement : nullptr, source);

    // Keep the icon association so later reflows still update this preview,
    // even though the rebuild was positioned around the old center.
    auto &next = state();
    if (!next.container)
        return;
    if (had_icon) {
        next.anchor_icon = old_icon;
        next.has_icon = true;
    }

    // Avoid a stale close timer destroying the rebuilt preview before the next
    // mouse-move enter/leave event. If the panel shrank away from the pointer,
    // keep it open while the cursor is still inside the old panel area.
    const auto m = mouse();
    if (bounds_contains(next.container->real_bounds, (int) m.x, (int) m.y)) {
        next.hovered = true;
        next.pending_close = false;
        next.generation++;
        return;
    }
    next.hovered = false;
    next.pending_close = false;
    watch_rebuilt_preview(next.source, next.generation, union_bounds(old_preview_bounds, next.container->real_bounds));
}

void dock_thumbnails::close() {
    TRACY_ZONE;
    auto &s = state();
    if (!s.open || s.pending_close)
        return;
    s.pending_close = true;
    const int generation = ++s.generation;
    later(kCloseGraceMs, [generation](Timer *) {
        auto &s = state();
        // Re-entering the preview or the dock icon bumps the generation
        // (keep_open/open), so a stale timer becomes a no-op.
        if (generation != s.generation || !s.open)
            return;
        // Keep the preview while the pointer is inside a context menu opened
        // from it (or back over the preview once that menu closes).
        const auto m = mouse();
        const bool over_preview = s.container && bounds_contains(s.container->real_bounds, (int) m.x, (int) m.y);
        if (s.hovered) {
            if (over_preview || s.dnd_over_preview) {
                s.pending_close = false;
                return;
            }
            s.hovered = false;
        }
        if (popup::contains((int) m.x, (int) m.y) || (popup::is_open() && over_preview)) {
            s.pending_close = false;
            dock_thumbnails::close();
            return;
        }
        if (over_preview) {
            s.hovered = true;
            s.pending_close = false;
            return;
        }
        destroy_now();
    });
}

void dock_thumbnails::keep_open() {
    TRACY_ZONE;
    auto &s = state();
    const auto m = mouse();
    const bool over_preview = s.container && bounds_contains(s.container->real_bounds, (int) m.x, (int) m.y);
    if (!over_preview && !cursor_over_dock(m.x, m.y))
        return;
    s.pending_close = false;
    s.generation++;
}

void dock_thumbnails::begin_dock_peek(int cid) {
    begin_peek_hover(cid, true, 0);
}

void dock_thumbnails::end_dock_peek(int cid) {
    end_peek_hover(cid, true);
}

bool dock_thumbnails::is_open() {
    return state().open;
}

void dock_thumbnails::paint_peek(int monitor_id) {
    paint_hovered_window_peek(monitor_id);
}

void dock_thumbnails::on_mouse_move(int x, int y) {
    TRACY_ZONE;
    auto &s = state();
    if (!s.container)
        return;
    auto *preview = s.container;
    const int mid = *datum<int>(preview, "mid");
    const double sc = scale(mid);
    const Bounds panel = preview->real_bounds;
    const double size = s.grad_outer.w > 0 ? s.grad_outer.w / sc : 550.0;
    const Bounds glow(x - size * .5, y - size * .5, size, size);
    const Bounds hit = glow.intersection(panel);
    if (!hit.empty() || !s.last_glow.empty()) {
        damage_bounds(s.last_glow);
        damage_bounds(hit);
        s.last_glow = hit;
    }

    if (hypriso->dnd_active())
        return;

    // Reconcile hover/close state directly from cursor position so a missed or
    // eaten container leave event (or a stale dock hover timer) cannot leave
    // the preview stuck open after the cursor moves into another window.
    if (bounds_contains(panel, x, y)) {
        s.rebuilt_safe_bounds = {};
        if (!s.hovered || s.pending_close) {
            s.hovered = true;
            s.pending_close = false;
            s.generation++;
        }
    } else {
        if (!s.rebuilt_safe_bounds.empty() && !bounds_contains(s.rebuilt_safe_bounds, x, y))
            s.rebuilt_safe_bounds = {};
        if (s.hovered) {
            s.hovered = false;
            if (!s.peek_from_dock)
                clear_peek();
            dock_thumbnails::close();
        } else if (!s.pending_close && s.rebuilt_safe_bounds.empty() && !cursor_over_dock(x, y)) {
            dock_thumbnails::close();
        }
    }
}
