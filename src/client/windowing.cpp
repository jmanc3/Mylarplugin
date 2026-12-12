#include "client/windowing.h"
#include "tracy_helper.h"

#include "events.h"
#include "heart.h"
#include <wayland-server-protocol.h>

static MylarWindow *mylar(RawWindow *rw) {
    return rw->mylar;
}

static MylarWindow *target_popup_if_exists_instead(MylarWindow *mw) {
    TRACY_ZONE;
    MylarWindow* m = mw;
    if (m->popup_window)
        m = target_popup_if_exists_instead(m->popup_window);
    return m;
}

bool on_mouse_move(RawWindow *rw, float x, float y) {
    TRACY_ZONE;
    std::lock_guard<std::mutex> lock(rw->creator->mutex);
    log("on_mouse_move");
    x *= rw->dpi;
    y *= rw->dpi;
    auto m = mylar(rw);
    if (!m) return false;
    ::layout(m->root, m->root, m->root->real_bounds);
    Event event(x, y);
    move_event(m->root, event);
    return false;
}

bool on_mouse_press(RawWindow *rw, int button, int state, float x, float y) {
    TRACY_ZONE;
    if (rw->keyboard_focus_on_click && state == WL_POINTER_BUTTON_STATE_PRESSED)
        windowing::request_keyboard_focus(rw);
    std::lock_guard<std::mutex> lock(rw->creator->mutex);
    log("on_mouse_press");
    x *= rw->dpi;
    y *= rw->dpi;
    auto m = mylar(rw);
    if (!m) return false;
    // A press in a window dismisses the popups opened from it; closing its direct
    // popup also closes every popup nested under that one, at any depth.
    if (m->popup_window) {
        windowing::close_window(m->popup_window->raw_window);
        m->popup_window = nullptr;
    }
    ::layout(m->root, m->root, m->root->real_bounds);
    Event event(x, y, button, state);
    mouse_event(m->root, event);
    return false;
}

bool on_scrolled(RawWindow *rw, int source, int axis, int direction, double delta, int discrete, bool mouse) {
    TRACY_ZONE;
    std::lock_guard<std::mutex> lock(rw->creator->mutex);
    // delta 3820
    log("on_scrolled");
    auto m = mylar(rw);
    if (!m) return false;
    ::layout(m->root, m->root, m->root->real_bounds);
    Event event;
    event.x = m->root->mouse_current_x;
    event.y = m->root->mouse_current_y;
    event.scroll = true;
    event.source = source;
    event.axis = axis;
    event.direction = direction;
    event.delta = delta;
    event.descrete = discrete;
    event.from_mouse = mouse;
    mouse_event(m->root, event);
    return false;
}

bool on_key_press(RawWindow *rw, int key, bool pressed, xkb_keysym_t sym, int mods, bool is_text, std::string text) {
    TRACY_ZONE;
    std::lock_guard<std::mutex> lock(rw->creator->mutex);
    //on_key_press(rw, key, pressed, sym, mods, is_text, text);
    auto m = mylar(rw);
    if (!m) return false;
    // A popup opened by a shortcut may have no pointer serial for a grab.
    // Its focus request then focuses the parent layer surface (the dock).
    auto popup = target_popup_if_exists_instead(m);
    if (popup->raw_window->keyboard_focus_on_click)
        m = popup;
    ::layout(m->root, m->root, m->root->real_bounds);
    key_press(m->root, key, pressed, sym, mods, is_text, text);
    if (m->raw_window != rw)
        windowing::redraw(m->raw_window);

    log("on_key_press");
    return false;
}
    
bool on_mouse_enters(RawWindow *rw, float x, float y) {
    TRACY_ZONE;
    //std::lock_guard<std::mutex> lock(rw->creator->mutex);
    log("on_mouse_enters");
    on_mouse_move(rw, x, y);
    return false;
}
    
bool on_mouse_leaves(RawWindow *rw, float x, float y) {
    TRACY_ZONE;
    //std::lock_guard<std::mutex> lock(rw->creator->mutex);
    log("on_mouse_leaves");
    on_mouse_move(rw, -1000, -1000);
    return false;
}

bool on_keyboard_focus(RawWindow *rw, bool gained) {
    std::lock_guard<std::mutex> lock(rw->creator->mutex);
    log("on_keyboard_focus");
    return false;
}
    
void on_render(RawWindow *rw, int w, int h) {
    TRACY_ZONE;
    std::lock_guard<std::mutex> lock(rw->creator->mutex);
    log("on_render");
    if (!rw->drawing_context)
        return;
    if (!rw->fractional_scale_set_once)
        return;
    auto m = mylar(rw);
    if (!m) return;
    m->root->real_bounds = Bounds(0, 0, w, h);
    m->root->wanted_bounds = m->root->real_bounds;
    ::layout(m->root, m->root, m->root->real_bounds);
    // The drawing context starts every frame cleared to transparent.
    paint_root(m->root);
}

void on_resize(RawWindow *rw, int w, int h) {
    TRACY_ZONE;
    std::lock_guard<std::mutex> lock(rw->creator->mutex);
    log("on_resize");
    auto m = mylar(rw);
    if (!m) return;
    m->root->real_bounds = Bounds(0, 0, w, h);
}

void on_close(RawWindow *rw) {
    TRACY_ZONE;
    std::lock_guard<std::mutex> lock(rw->creator->mutex);
    auto m = mylar(rw);
    if (!m) return;
    if (rw->keyboard_focus_on_click)
        windowing::release_keyboard_focus(rw);
    if (rw->parent) {
        auto parent = mylar(rw->parent);
        if (parent && parent->popup_window == m)
            parent->popup_window = nullptr;
        std::erase(rw->parent->children, rw);
    }
    if (m->root && m->root->on_closed) {
        auto on_closed = std::move(m->root->on_closed);
        on_closed(m->root);
    }
    if (rw->parent)
        windowing::redraw(rw->parent);
    rw->mylar = nullptr;
    delete m->root;
    m->root = nullptr;
    delete m;
}

void on_scale_change(RawWindow *rw, float dpi) {
    windowing::redraw(rw);
}

static void wire_handlers(MylarWindow *m) {
    TRACY_ZONE;
    m->raw_window->on_mouse_move = on_mouse_move;
    m->raw_window->on_mouse_press = on_mouse_press;
    m->raw_window->on_scrolled = on_scrolled;
    m->raw_window->on_key_press = on_key_press;
    m->raw_window->on_mouse_enters = on_mouse_enters;
    m->raw_window->on_mouse_leaves = on_mouse_leaves;
    m->raw_window->on_keyboard_focus = on_keyboard_focus;
    m->raw_window->on_render = on_render;
    m->raw_window->on_resize = on_resize;
    m->raw_window->on_close = on_close;
    m->raw_window->on_scale_change = on_scale_change;
}

MylarWindow *open_mylar_window(RawApp *app, WindowType type, RawWindowSettings settings) {
    TRACY_ZONE;
    auto m = new MylarWindow;
    m->raw_window = windowing::open_window(app, type, settings);
    if (!m->raw_window) {
        delete m;
        return nullptr;
    }
    m->root = new Container();
    m->root->real_bounds = Bounds(0, 0, settings.pos.w, settings.pos.h);
    wire_handlers(m);
    m->raw_window->mylar = m;
    // open_window could not paint before on_render was wired. The paint runs
    // on the window's loop, after the caller has filled the root.
    windowing::redraw(m->raw_window);
    return m;
}

MylarWindow *open_mylar_popup(MylarWindow *parent, RawWindowSettings settings) {
    TRACY_ZONE;
    if (!parent || !parent->raw_window)
        return nullptr;
    assert(!parent->popup_window && "More than one popup window was set at the same time on parent window which shouldn't be possible");

    auto m = new MylarWindow;
    m->raw_window = windowing::open_popup(parent->raw_window, settings);
    if (!m->raw_window) {
        delete m;
        return nullptr;
    }
    m->root = new Container();
    m->root->real_bounds = Bounds(0, 0, settings.pos.w, settings.pos.h);
    wire_handlers(m);
    m->raw_window->mylar = m;

    parent->popup_window = m;
    windowing::redraw(m->raw_window);

    return m;
}
