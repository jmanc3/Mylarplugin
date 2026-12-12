#include "dock/dock_ui.h"
#include "tracy_helper.h"

#include "dock/dock.h"
#include "client/windowing.h"
#include "heart.h"
#include "pango_font_cache.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <unordered_map>
#include <pango/pango-layout.h>
#include <pango/pangocairo.h>

namespace {

struct TextExtentsKey {
    std::string text;
    std::string font;
    int size = 0;
    int pango_width = -1;
    int height = -1;
    int align = 0;
    bool bold = false;
    bool operator==(const TextExtentsKey &) const = default;
};

struct TextExtentsKeyHash {
    size_t operator()(const TextExtentsKey &k) const noexcept {
        size_t h = std::hash<std::string>{}(k.text);
        h ^= std::hash<std::string>{}(k.font) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<int>{}(k.size) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<int>{}(k.pango_width) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<int>{}(k.height) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<int>{}((k.align << 1) | (k.bold ? 1 : 0)) + 0x9e3779b9 + (h << 6) + (h >> 2);
        return h;
    }
};

static std::mutex g_text_extents_mutex;
static std::unordered_map<TextExtentsKey, Bounds, TextExtentsKeyHash> g_text_extents_cache;

static bool lookup_text_extents(const TextExtentsKey &key, Bounds &out) {
    std::lock_guard<std::mutex> lock(g_text_extents_mutex);
    auto it = g_text_extents_cache.find(key);
    if (it == g_text_extents_cache.end())
        return false;
    out = it->second;
    return true;
}

static void store_text_extents(const TextExtentsKey &key, const Bounds &b) {
    std::lock_guard<std::mutex> lock(g_text_extents_mutex);
    if (g_text_extents_cache.size() >= 2048)
        g_text_extents_cache.clear();
    g_text_extents_cache.emplace(key, b);
}

} // namespace

RGBA accent = RGBA(.0, .52, .9, 1);
RGBA border_color = RGBA(0.7, 0.7, 0.7, 1.0);

float get_icon_size(float dpi) {
    return 28 * dpi;
}

RawWindowSettings make_icon_anchored_popup_settings(Container *icon,
                                                   float dpi,
                                                   int popup_w,
                                                   int popup_h) {
    TRACY_ZONE;
    const int icon_x = (int) std::round(icon->real_bounds.x / dpi);
    const int icon_y = (int) std::round(icon->real_bounds.y / dpi);
    const int icon_w = std::max(1, (int) std::round(icon->real_bounds.w / dpi));
    const int icon_h = std::max(1, (int) std::round(icon->real_bounds.h / dpi));

    RawWindowSettings settings;
    settings.pos.w = popup_w;
    settings.pos.h = popup_h;
    settings.name = "Popup";
    settings.popup.use_explicit_anchor_rect = true;
    settings.popup.anchor_rect_x = icon_x;
    settings.popup.anchor_rect_y = icon_y;
    settings.popup.anchor_rect_w = icon_w;
    settings.popup.anchor_rect_h = icon_h;
    settings.popup.anchor = RawWindowSettings::PopupAnchor::BOTTOM;
    settings.popup.gravity = RawWindowSettings::PopupGravity::BOTTOM;
    settings.popup.use_offset = true;
    settings.popup.offset_y = -8;
    settings.popup.constraint_adjustment =
        RawWindowSettings::POPUP_CONSTRAINT_SLIDE_X |
        RawWindowSettings::POPUP_CONSTRAINT_SLIDE_Y |
        RawWindowSettings::POPUP_CONSTRAINT_FLIP_X |
        RawWindowSettings::POPUP_CONSTRAINT_FLIP_Y;
    return settings;
}

Bounds draw_text(drawing::Context *cr, int x, int y, std::string text, int size, bool draw, std::string font,
                 int wrap, int h, RGBA color, bool bold, int align) {
    TRACY_ZONE;
    const int pango_width = (wrap == -1) ? -1 : wrap * PANGO_SCALE;
    const int pango_height = (wrap == -1) ? -1 : h;
    TextExtentsKey key{text, font, size, pango_width, pango_height, align, bold};
    Bounds cached;
    const bool hit = lookup_text_extents(key, cached);
    if (!draw && hit)
        return cached;

    auto layout = get_cached_pango_font(cr, font, size, bold ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL, false);

    pango_layout_set_text(layout, text.data(), text.size());
    if (align != PANGO_ALIGN_LEFT)
        pango_layout_set_alignment(layout, (PangoAlignment) align);
    if (wrap == -1) {
        pango_layout_set_wrap(layout, PangoWrapMode::PANGO_WRAP_NONE);
    } else {
        pango_layout_set_wrap(layout, PangoWrapMode::PANGO_WRAP_WORD_CHAR);
        pango_layout_set_width(layout, pango_width);
        pango_layout_set_height(layout, h);
        if (h != -1)
            pango_layout_set_ellipsize(layout, PangoEllipsizeMode::PANGO_ELLIPSIZE_MIDDLE);
    }
    if (!hit) {
        PangoRectangle ink;
        PangoRectangle logical;
        pango_layout_get_pixel_extents(layout, &ink, &logical);
        cached = Bounds(ink.width, ink.height, logical.width, logical.height);
        store_text_extents(key, cached);
    }
    if (draw) {
        set_argb(cr, color);
        cr->move_to(std::round(x), std::round(y));
        cr->show_layout(layout);
    }
    return cached;
}

Bounds draw_text(drawing::Context *cr, int x, int y, std::string text, int size, bool draw, std::string font,
                 int wrap, int h, RGBA color) {
    TRACY_ZONE;
    const int pango_width = (wrap == -1) ? -1 : wrap;
    const int pango_height = (wrap == -1) ? -1 : h;
    TextExtentsKey key{text, font, size, pango_width, pango_height, PANGO_ALIGN_LEFT, false};
    Bounds cached;
    const bool hit = lookup_text_extents(key, cached);
    if (!draw && hit)
        return cached;

    auto layout = get_cached_pango_font(cr, font, size, PANGO_WEIGHT_NORMAL, false);
    pango_layout_set_text(layout, text.data(), text.size());
    if (wrap == -1) {
        pango_layout_set_wrap(layout, PangoWrapMode::PANGO_WRAP_NONE);
    } else {
        pango_layout_set_wrap(layout, PangoWrapMode::PANGO_WRAP_WORD_CHAR);
        pango_layout_set_width(layout, wrap);
        pango_layout_set_height(layout, h);
        pango_layout_set_ellipsize(layout, PangoEllipsizeMode::PANGO_ELLIPSIZE_MIDDLE);
    }
    if (!hit) {
        PangoRectangle ink;
        PangoRectangle logical;
        pango_layout_get_pixel_extents(layout, &ink, &logical);
        cached = Bounds(ink.width, ink.height, logical.width, logical.height);
        store_text_extents(key, cached);
    }
    if (draw) {
        cr->set_source_rgba(color.r, color.g, color.b, color.a);
        cr->move_to(std::round(x), std::round(y));
        cr->show_layout(layout);
    }
    return cached;
}

Bounds draw_text(drawing::Context *cr, Container *c, std::string text, int size, bool draw, std::string font,
                 int wrap, int h) {
    TRACY_ZONE;
    if (!cr)
        return {0, 0, 0, 0};
    const int pango_width = (wrap == -1) ? -1 : wrap;
    const int pango_height = (wrap == -1) ? -1 : h;
    TextExtentsKey key{text, font, size, pango_width, pango_height, PANGO_ALIGN_LEFT, false};
    Bounds cached;
    const bool hit = lookup_text_extents(key, cached);
    if (!draw && hit)
        return cached;

    auto layout = get_cached_pango_font(cr, font, size, PANGO_WEIGHT_NORMAL, false);
    pango_layout_set_text(layout, text.data(), text.size());
    if (wrap == -1) {
        pango_layout_set_wrap(layout, PangoWrapMode::PANGO_WRAP_NONE);
    } else {
        pango_layout_set_wrap(layout, PangoWrapMode::PANGO_WRAP_WORD_CHAR);
        pango_layout_set_width(layout, wrap);
        pango_layout_set_height(layout, h);
        pango_layout_set_ellipsize(layout, PangoEllipsizeMode::PANGO_ELLIPSIZE_MIDDLE);
    }
    if (!hit) {
        PangoRectangle ink;
        PangoRectangle logical;
        pango_layout_get_pixel_extents(layout, &ink, &logical);
        cached = Bounds(ink.width, ink.height, logical.width, logical.height);
        store_text_extents(key, cached);
    }
    if (draw) {
        cr->set_source_rgba(1, 1, 1, 1);
        cr->move_to(std::round(center_x(c, cached.w)), std::round(center_y(c, cached.h)));
        cr->show_layout(layout);
    }
    return cached;
}

void drawRoundedRect(drawing::Context *cr, double x, double y, double width, double height,
                     double radius, double stroke_width) {
    TRACY_ZONE;
    double half_stroke = stroke_width / 2.0;
    double adjusted_radius = std::fmin(radius, std::fmin(width, height) / 2.0);
    double inner_width = width - stroke_width;
    double inner_height = height - stroke_width - 1;

    if (inner_width <= 0 || inner_height <= 0)
        return;

    double adjusted_x = x + half_stroke;
    double adjusted_y = y + half_stroke;

    cr->new_path();

    cr->move_to(adjusted_x + adjusted_radius, adjusted_y);
    cr->line_to(adjusted_x + inner_width - adjusted_radius, adjusted_y);
    cr->arc(adjusted_x + inner_width - adjusted_radius, adjusted_y + adjusted_radius,
              adjusted_radius, -M_PI / 2, 0);
    cr->line_to(adjusted_x + inner_width, adjusted_y + inner_height - adjusted_radius);
    cr->arc(adjusted_x + inner_width - adjusted_radius, adjusted_y + inner_height - adjusted_radius,
              adjusted_radius, 0, M_PI / 2);
    cr->line_to(adjusted_x + adjusted_radius, adjusted_y + inner_height);
    cr->arc(adjusted_x + adjusted_radius, adjusted_y + inner_height - adjusted_radius,
              adjusted_radius, M_PI / 2, M_PI);
    cr->line_to(adjusted_x, adjusted_y + adjusted_radius);
    cr->arc(adjusted_x + adjusted_radius, adjusted_y + adjusted_radius,
              adjusted_radius, M_PI, 3 * M_PI / 2);

    cr->close_path();
    cr->set_line_width(stroke_width);
}

// Rounded outline shared by popup painting and clipping. The compositor shadow takes
// an integer pixel radius; use the same rounding here.
static void popup_background_path(drawing::Context *cr, const Bounds &bounds, double dpi, double inset) {
    TRACY_ZONE;
    const double radius = std::min(std::round(dock::popup_corner_radius * dpi), std::floor(std::min(bounds.w, bounds.h) * .5));
    const double r = std::max(0.0, radius - inset);
    const double left = bounds.x + inset;
    const double top = bounds.y + inset;
    const double right = bounds.x + bounds.w - inset;
    const double bottom = bounds.y + bounds.h - inset;
    cr->new_path();
    cr->arc(right - r, top + r, r, -M_PI / 2, 0);
    cr->arc(right - r, bottom - r, r, 0, M_PI / 2);
    cr->arc(left + r, bottom - r, r, M_PI / 2, M_PI);
    cr->arc(left + r, top + r, r, M_PI, 3 * M_PI / 2);
    cr->close_path();
}

struct PopupFrameKey {
    int w, h;
    int fx, fy; // sub-pixel offset, 1/8th px
    int radius, border; // 1/8th px
    uint32_t fill, stroke;
    bool operator==(const PopupFrameKey &) const = default;
};

struct PopupFrameEntry {
    PopupFrameKey key;
    cairo_surface_t *surface;
};

// A plain pointer: a thread_local with a destructor would keep the plugin from
// unloading while its thread is alive. Freed by cleanup_popup_frames().
static thread_local std::vector<PopupFrameEntry> *popup_frames = nullptr;

void cleanup_popup_frames() {
    TRACY_ZONE;
    if (!popup_frames)
        return;
    for (auto &entry : *popup_frames)
        cairo_surface_destroy(entry.surface);
    delete popup_frames;
    popup_frames = nullptr;
}

void paint_popup_background(drawing::Context *cr, const Bounds &bounds, double dpi,
                            RGBA background, RGBA outline) {
    TRACY_ZONE;
    if (bounds.w <= 0 || bounds.h <= 0)
        return;
    if (!popup_frames)
        popup_frames = new std::vector<PopupFrameEntry>;
    auto &cache = *popup_frames;

    const double stroke = std::min(dpi, std::min(bounds.w, bounds.h));
    const double radius = std::min(std::round(dock::popup_corner_radius * dpi), std::floor(std::min(bounds.w, bounds.h) * .5));
    const double x0 = std::floor(bounds.x);
    const double y0 = std::floor(bounds.y);
    const int w = (int) std::ceil(bounds.x + bounds.w) - (int) x0;
    const int h = (int) std::ceil(bounds.y + bounds.h) - (int) y0;
    if (w <= 0 || h <= 0)
        return;

    auto pack = [](RGBA c) {
        auto ch = [](double v) { return (uint32_t) std::lround(std::clamp(v, 0.0, 1.0) * 255); };
        return ch(c.r) << 24 | ch(c.g) << 16 | ch(c.b) << 8 | ch(c.a);
    };
    const PopupFrameKey key{w, h, (int) std::lround((bounds.x - x0) * 8), (int) std::lround((bounds.y - y0) * 8),
                            (int) std::lround(radius * 8), (int) std::lround(stroke * 8),
                            pack(background), pack(outline)};

    cairo_surface_t *surface = nullptr;
    for (auto &entry : cache) {
        if (entry.key == key) {
            surface = entry.surface;
            break;
        }
    }
    if (!surface) {
        if (cache.size() >= 48) {
            cairo_surface_destroy(cache.front().surface);
            cache.erase(cache.begin());
        }
        surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
        auto c = cairo_create(surface);
        cairo_set_antialias(c, CAIRO_ANTIALIAS_BEST);
        const double half = stroke * 0.5;
        const double x = key.fx / 8.0 + half;
        const double y = key.fy / 8.0 + half;
        const double rw = std::max(0.0, bounds.w - stroke);
        const double rh = std::max(0.0, bounds.h - stroke);
        const double r = std::max(0.0, std::min(radius - half, std::min(rw, rh) * 0.5));
        cairo_new_sub_path(c);
        cairo_arc(c, x + rw - r, y + r, r, -M_PI / 2, 0);
        cairo_arc(c, x + rw - r, y + rh - r, r, 0, M_PI / 2);
        cairo_arc(c, x + r, y + rh - r, r, M_PI / 2, M_PI);
        cairo_arc(c, x + r, y + r, r, M_PI, 3 * M_PI / 2);
        cairo_close_path(c);
        cairo_set_source_rgba(c, background.r, background.g, background.b, background.a);
        cairo_fill_preserve(c);
        if (stroke > 0) {
            cairo_set_line_width(c, stroke);
            cairo_set_source_rgba(c, outline.r, outline.g, outline.b, outline.a);
            cairo_stroke(c);
        }
        cairo_destroy(c);
        cairo_surface_flush(surface);
        cache.push_back({key, surface});
    }

    cr->save();
    cr->new_path();
    cr->set_source_surface(surface, x0, y0);
    cr->rectangle(x0, y0, w, h);
    cr->fill();
    cr->restore();
}

void clip_to_popup_background(drawing::Context *cr, const Bounds &bounds, double dpi) {
    TRACY_ZONE;
    if (bounds.w <= 0 || bounds.h <= 0)
        return;
    // Stay inside the outline so clipped content never paints over the border.
    popup_background_path(cr, bounds, dpi, std::min(dpi, std::min(bounds.w, bounds.h)));
    cr->clip_path();
}

void paint_slider(Container *root, Container *c, drawing::Context *cr, float dpi, float value, float meter, float high_water) {
    TRACY_ZONE;
    static constexpr float dotr = 17;
    static constexpr float thickness = 8;
    float final_thickness = std::round(thickness * dpi);
    float final_dotr = std::round(dotr * dpi);
    {
        auto b = c->real_bounds;
        b.y += b.h * .5 - final_thickness * .5;
        b.h = final_thickness;
        drawRoundedRect(cr, b.x, b.y, b.w, b.h, final_thickness * .45, 1.0);
        set_argb(cr, {0, 0, 0, .1});
        cr->fill();

        // The level meter fills the track, scaled by the volume so it never runs past the knob.
        // Behind it, like winbar, a pale high-water mark that holds the recent peak and falls slowly.
        double scale = b.w * std::clamp(value, 0.0f, 1.0f);
        double level_w = scale * std::clamp(meter, 0.0f, 1.0f);
        double mark_w = std::max(level_w, scale * std::clamp(high_water, 0.0f, 1.0f));
        if (mark_w > 0.5) {
            cr->save();
            drawRoundedRect(cr, b.x, b.y, b.w, b.h, final_thickness * .45, 1.0);
            cr->clip_path();
            // A pill whose right end sits at the level; when it is shorter than it is tall,
            // its left end slides out of the track and is clipped away.
            auto pill = [cr, &b](double fill_w) {
                double pill_w = std::max(fill_w, (double) b.h);
                double pill_x = b.x + fill_w - pill_w;
                double rad = b.h * .5;
                cr->new_path();
                cr->arc(pill_x + pill_w - rad, b.y + rad, rad, -M_PI / 2, M_PI / 2);
                cr->arc(pill_x + rad, b.y + rad, rad, M_PI / 2, 3 * M_PI / 2);
                cr->close_path();
            };
            auto color = accent;
            color.a = .22;
            set_argb(cr, color);
            pill(mark_w);
            cr->fill();
            if (level_w > 0.5) {
                color.a = .55;
                set_argb(cr, color);
                pill(level_w);
                cr->fill();
            }
            cr->restore();
        }
    }

    {
        auto b = c->real_bounds;
        b.x += b.w * value - final_dotr * .5;
        b.w = final_dotr;
        b.y += b.h * .5 - final_dotr * .5;
        b.h = final_dotr;
        drawRoundedRect(cr, b.x, b.y, b.w, b.h, final_dotr * .45, 1.0);
        set_argb(cr, {1, 1, 1, 1});
        cr->fill();
        drawRoundedRect(cr, b.x, b.y, b.w, b.h, final_dotr * .45, 1.0);
        auto bigger = b;
        bigger.scale_from_center(1.4);
        bool dot_intersected = bounds_contains(bigger, root->mouse_current_x, root->mouse_current_y);
        if ((c->state.mouse_hovering || c->state.mouse_pressing) && dot_intersected) {
            b.scale_from_center(.7);
        } else {
            b.scale_from_center(.55);
        }
        set_argb(cr, {0, 0, 0, .1});
        cr->stroke();
        drawRoundedRect(cr, b.x, b.y, b.w, b.h, final_dotr * .45, 1.0);
        set_argb(cr, accent);
        cr->fill();
    }
}

Container *make_self_sizing_slider(Container *root,
                                   std::function<std::string(Container *)> left_text,
                                   std::function<std::string(Container *)> right_text,
                                   std::function<void(Container *, float)> on_value_change,
                                   std::function<float(Container *)> get_value,
                                   std::function<MylarWindow *(Dock *)> get_window) {
    TRACY_ZONE;
    static float height = 32;
    auto slider_parent = root->child(::hbox, FILL_SPACE, FILL_SPACE);
    auto left = slider_parent->child(FILL_SPACE, FILL_SPACE);
    auto slider = slider_parent->child(FILL_SPACE, FILL_SPACE);
    auto right = slider_parent->child(FILL_SPACE, FILL_SPACE);

    slider_parent->pre_layout = [get_window](Container *root, Container *c, const Bounds &b) {
        auto dock = (Dock *) root->user_data;
        auto window = get_window(dock);
        auto dpi = window->raw_window->dpi;
        c->wanted_bounds.h = height * dpi;
    };
    left->pre_layout = [get_window](Container *root, Container *c, const Bounds &b) {
        auto dock = (Dock *) root->user_data;
        auto window = get_window(dock);
        auto dpi = window->raw_window->dpi;
        c->wanted_bounds.h = height * dpi;
        c->wanted_bounds.w = height * dpi;
    };
    left->when_paint = [left_text, get_window](Container *root, Container *c) {
        auto dock = (Dock *) root->user_data;
        auto window = get_window(dock);
        auto dpi = window->raw_window->dpi;
        auto cr = window->raw_window->drawing_context;
        auto left = left_text(c);
        auto b = draw_text(cr, 0, 0, left, 12 * dpi, false, icon_font);
        draw_text(cr,
            c->real_bounds.x + c->real_bounds.w * .5 - b.w * .5,
            c->real_bounds.y + c->real_bounds.h * .5 - b.h * .5, left, 12 * dpi, true, icon_font, -1, -1, {0, 0, 0, 1});
    };
    right->pre_layout = [get_window](Container *root, Container *c, const Bounds &b) {
        auto dock = (Dock *) root->user_data;
        auto window = get_window(dock);
        auto dpi = window->raw_window->dpi;
        auto cr = window->raw_window->drawing_context;
        c->wanted_bounds.h = height * dpi;
        // Wide enough for "100%" plus the half of the slider knob that pokes past
        // the track's end at full value, so the two never overlap.
        auto widest = draw_text(cr, 0, 0, "100%", 12 * dpi, false);
        c->wanted_bounds.w = std::max((double) (height * dpi * 1.2), (double) (widest.w + 12 * dpi));
    };
    right->when_paint = [right_text, get_window](Container *root, Container *c) {
        auto dock = (Dock *) root->user_data;
        auto window = get_window(dock);
        auto dpi = window->raw_window->dpi;
        auto cr = window->raw_window->drawing_context;
        auto right = right_text(c);
        auto b = draw_text(cr, 0, 0, right, 12 * dpi, false);
        draw_text(cr,
            c->real_bounds.x + c->real_bounds.w - b.w,
            c->real_bounds.y + c->real_bounds.h * .5 - b.h * .5, right, 12 * dpi, true, set->font, -1, -1, {0, 0, 0, 1});
    };
    slider->when_paint = [get_window, get_value](Container *root, Container *c) {
        auto dock = (Dock *) root->user_data;
        auto window = get_window(dock);
        auto dpi = window->raw_window->dpi;
        auto cr = window->raw_window->drawing_context;

        paint_slider(root, c, cr, dpi, get_value(c));
    };
    slider->when_clicked = [on_value_change](Container *root, Container *c) {
        float scalar = (root->mouse_current_x - c->real_bounds.x) / c->real_bounds.w;
        on_value_change(c, scalar);
    };
    slider->when_drag_start = [on_value_change](Container *root, Container *c) {
        float scalar = (root->mouse_current_x - c->real_bounds.x) / c->real_bounds.w;
        on_value_change(c, scalar);
    };
    slider->when_drag = [on_value_change](Container *root, Container *c) {
        float scalar = (root->mouse_current_x - c->real_bounds.x) / c->real_bounds.w;
        on_value_change(c, scalar);
    };
    slider->when_drag_end = [on_value_change](Container *root, Container *c) {
        float scalar = (root->mouse_current_x - c->real_bounds.x) / c->real_bounds.w;
        on_value_change(c, scalar);
    };
    slider->when_fine_scrolled = [get_value, on_value_change](Container *root, Container *c, double scroll_x, double scroll_y, bool came_from_touchpad) {
        auto value = get_value(c) * 100.0f;
        if (came_from_touchpad) {
            value += scroll_y * .25;
        } else {
            // When changing volume with mouse, round to next, 0, 5, 3, or 7
            int full = std::round(value);
            int last_digit;
            do {
                if (scroll_y > 0) {
                    full++;
                } else if (scroll_y < 0) {
                    full--;
                }
                last_digit = full % 10;
            } while (!(last_digit == 0 || last_digit == 5));

            value = ((double) full);
        }
        if (value > 100)
            value = 100;
        if (value < 0)
            value = 0;
        on_value_change(c, value * .01);
    };
    return slider_parent;
}

Container *make_self_sizing_label(Container *root, std::string text, int size,
                                  std::function<MylarWindow *(Dock *)> get_window) {
    TRACY_ZONE;
    auto label = root->child(FILL_SPACE, FILL_SPACE);
    label->pre_layout = [text, size, get_window](Container *root, Container *c, const Bounds &b) {
        auto dock = (Dock *) root->user_data;
        auto window = get_window(dock);
        auto dpi = window->raw_window->dpi;
        auto cr = window->raw_window->drawing_context;
        auto bounds = draw_text(cr, c, text, size * dpi, false);
        c->wanted_bounds.h = bounds.h;
    };
    label->when_paint = [text, size, get_window](Container *root, Container *c) {
        auto dock = (Dock *) root->user_data;
        auto window = get_window(dock);
        auto dpi = window->raw_window->dpi;
        auto cr = window->raw_window->drawing_context;
        draw_text(cr, c->real_bounds.x, c->real_bounds.y, text, size * dpi, true, set->font, -1, -1, {0, 0, 0, 1});
    };
    return label;
}
