#include "volume_indicator.h"
#include "tracy_helper.h"

#include "audio.h"
#include "dock/dock.h"
#include "dock/dock_volume.h"
#include "heart.h"
#include "hypriso.h"

#include <algorithm>
#include <cmath>
#include <linux/input-event-codes.h>
#include <memory>
#include <string>
#include <unordered_map>

namespace {

constexpr int kSegments = 16;
constexpr float kCardSize = 200.0f;
constexpr float kCardRadius = 18.0f;
constexpr float kRoundingPower = 2.5f;
constexpr float kShadowSize = 18.0f;
constexpr float kHoldMs = 1000.0f;
constexpr float kFadeOutMs = 350.0f;
constexpr float kRepeatDelayMs = 350.0f;
constexpr float kRepeatIntervalMs = 65.0f;
constexpr long kLocalSyncWindowMs = 350;

float osd_alpha = 0.0f;
float shown_volume = 1.0f;
bool shown_muted = false;
bool has_synced_state = false;
long last_local_change_ms = 0;

int target_monitor = -1;
Bounds last_damaged_logical;

Timer *hold_timer = nullptr;
Timer *repeat_timer = nullptr;
int repeating_key = 0;
std::shared_ptr<bool> fade_lifetime;

struct IconKey {
    std::string glyph;
    int px_size = 0;
    bool operator==(const IconKey &other) const = default;
};

struct IconKeyHash {
    size_t operator()(const IconKey &k) const {
        return std::hash<std::string>{}(k.glyph) ^ (std::hash<int>{}(k.px_size) << 1);
    }
};

std::unordered_map<IconKey, TextureInfo, IconKeyHash> icon_cache;

Bounds compute_card_bounds(int rid, float s) {
    auto mon = bounds_reserved_monitor(rid);
    mon.scale(s);
    float card_size = std::round(kCardSize * s);
    float bottom_margin = (float) std::round(std::min<double>(72.0 * s, mon.h * 0.12));
    float card_x = std::round(mon.x + (mon.w - card_size) * 0.5f);
    float card_y = std::round(mon.y + mon.h - bottom_margin - card_size);
    return Bounds(card_x, card_y, card_size, card_size);
}

Bounds compute_damage_box_logical(int rid) {
    if (rid < 0)
        return Bounds();
    float s = scale(rid);
    if (s <= 0.0f)
        s = 1.0f;
    Bounds card = compute_card_bounds(rid, s);
    Bounds dmg = card.scale(1.0 / s);
    dmg.grow(kShadowSize + 6.0f);
    return dmg;
}

void damage_osd() {
    if (last_damaged_logical.w > 0 && last_damaged_logical.h > 0)
        hypriso->damage_box(last_damaged_logical);
    if (target_monitor >= 0) {
        Bounds dmg = compute_damage_box_logical(target_monitor);
        if (dmg.w > 0 && dmg.h > 0) {
            hypriso->damage_box(dmg);
            last_damaged_logical = dmg;
        }
    }
}

TextureInfo get_icon_texture(const std::string &glyph, int px_size) {
    IconKey key{glyph, px_size};
    auto it = icon_cache.find(key);
    if (it != icon_cache.end() && it->second.id != -1)
        return it->second;

    TextureInfo tex = gen_text_texture(icon_font, glyph, (float) px_size, {0.96f, 0.96f, 0.98f, 1.0f});
    if (tex.id != -1)
        icon_cache[key] = tex;
    return tex;
}

void stop_repeat() {
    if (repeat_timer) {
        cancel_timer(repeat_timer);
        repeat_timer = nullptr;
    }
    repeating_key = 0;
}

void read_current_master(float &vol_out, bool &muted_out) {
    const long now = get_current_time_in_ms();
    if (has_synced_state && (now - last_local_change_ms) < kLocalSyncWindowMs) {
        vol_out = shown_volume;
        muted_out = shown_muted;
        return;
    }

    if (!audio_running)
        audio_start();

    bool found = false;
    float vol = std::clamp(volume_level / 100.0f, 0.0f, 1.0f);
    bool muted = is_master_muted;

    audio_read([&]() {
        for (auto client : audio_clients) {
            if (client->is_master_volume()) {
                vol = std::clamp((float) client->get_volume(), 0.0f, 1.0f);
                muted = client->is_muted();
                found = true;
                break;
            }
        }
    });

    if (!found && has_synced_state) {
        vol_out = shown_volume;
        muted_out = shown_muted;
        return;
    }

    vol_out = vol;
    muted_out = muted;
}

void apply_master_audio(float next_vol, bool next_muted, bool update_volume) {
    next_vol = std::clamp(next_vol, 0.0f, 1.0f);
    shown_volume = next_vol;
    shown_muted = next_muted;
    has_synced_state = true;
    last_local_change_ms = get_current_time_in_ms();

    volume_level = std::round(next_vol * 100.0f);
    is_master_muted = next_muted;
    last_time_volume_adjusted = last_local_change_ms;

    if (!audio_running)
        audio_start();

    audio([next_vol, next_muted, update_volume]() {
        for (auto client : audio_clients) {
            if (client->is_master_volume()) {
                client->set_mute(next_muted);
                if (update_volume)
                    client->set_volume(next_vol);
            }
        }
    });

    dock::change_in_audio();
}

void show_osd() {
    int prev_monitor = target_monitor;
    target_monitor = hypriso->monitor_from_cursor();
    if (prev_monitor >= 0 && prev_monitor != target_monitor && last_damaged_logical.w > 0) {
        hypriso->damage_box(last_damaged_logical);
        last_damaged_logical = Bounds();
    }

    fade_lifetime.reset();
    if (hold_timer) {
        cancel_timer(hold_timer);
        hold_timer = nullptr;
    }

    osd_alpha = 1.0f;
    damage_osd();

    hold_timer = later(kHoldMs, [](Timer *) {
        hold_timer = nullptr;
        fade_lifetime = std::make_shared<bool>(true);
        animate(
            &osd_alpha,
            0.0f,
            kFadeOutMs,
            fade_lifetime,
            [](bool) {
                damage_osd();
            },
            [](float t) {
                damage_osd();
                return 1.0f - (1.0f - t) * (1.0f - t);
            });
    });
}

void step_volume(int direction) {
    float cur_vol = 1.0f;
    bool cur_muted = false;
    read_current_master(cur_vol, cur_muted);

    float next_vol = cur_vol;
    if (heart::shift_pressed()) {
        float fine_step = 1.0f / (float) (kSegments * 4);
        next_vol = std::clamp(cur_vol + direction * fine_step, 0.0f, 1.0f);
    } else if (direction > 0) {
        int notch = (int) std::floor(cur_vol * (float) kSegments + 0.01f) + 1;
        next_vol = std::clamp((float) notch / (float) kSegments, 0.0f, 1.0f);
    } else {
        int notch = (int) std::ceil(cur_vol * (float) kSegments - 0.01f) - 1;
        next_vol = std::clamp((float) notch / (float) kSegments, 0.0f, 1.0f);
    }

    bool next_muted = cur_muted;
    if (direction > 0 || next_vol > 0.0f)
        next_muted = false;

    apply_master_audio(next_vol, next_muted, true);
    if (!next_muted && next_vol > 0.0f)
        audio_play_blip();
    show_osd();
}

void schedule_repeat(int key, float delay_ms) {
    if (repeat_timer) {
        cancel_timer(repeat_timer);
        repeat_timer = nullptr;
    }
    repeating_key = key;
    repeat_timer = later(delay_ms, [key](Timer *) {
        repeat_timer = nullptr;
        if (repeating_key != key)
            return;
        if (key == KEY_VOLUMEUP)
            step_volume(1);
        else if (key == KEY_VOLUMEDOWN)
            step_volume(-1);
        else
            return;
        schedule_repeat(key, kRepeatIntervalMs);
    });
}

} // namespace

void volume_indicator::volume_up() {
    TRACY_ZONE;
    step_volume(1);
}

void volume_indicator::volume_down() {
    TRACY_ZONE;
    step_volume(-1);
}

void volume_indicator::toggle_mute() {
    TRACY_ZONE;
    float cur_vol = 1.0f;
    bool cur_muted = false;
    read_current_master(cur_vol, cur_muted);

    bool next_muted = !cur_muted;
    apply_master_audio(cur_vol, next_muted, false);
    if (!next_muted && cur_vol > 0.0f)
        audio_play_blip();
    show_osd();
}

bool volume_indicator::on_key_press(int key, int state) {
    TRACY_ZONE;
    if (key != KEY_MUTE && key != KEY_VOLUMEDOWN && key != KEY_VOLUMEUP)
        return false;

    if (state) {
        if (key == KEY_VOLUMEUP) {
            volume_up();
            schedule_repeat(key, kRepeatDelayMs);
        } else if (key == KEY_VOLUMEDOWN) {
            volume_down();
            schedule_repeat(key, kRepeatDelayMs);
        } else {
            stop_repeat();
            toggle_mute();
        }
    } else {
        if (repeating_key == key)
            stop_repeat();
    }
    return true;
}

void volume_indicator::render(int monitor_id) {
    TRACY_ZONE;
    if (osd_alpha <= 0.001f)
        return;
    if (hypriso->rendering_snapshot())
        return;
    if (hypriso->is_session_locked())
        return;
    if (monitor_id != target_monitor)
        return;

    float s = scale(monitor_id);
    if (s <= 0.0f)
        s = 1.0f;

    Bounds card = compute_card_bounds(monitor_id, s);
    float radius = std::round(kCardRadius * s);

    // Soft drop shadow
    Bounds shadow_box = card;
    shadow_box.shrink(std::round(1.0f * s));
    render_drop_shadow(monitor_id, 1.0f, {0.0f, 0.0f, 0.0f, 0.04f * osd_alpha}, radius, kRoundingPower, shadow_box, std::round(kShadowSize * s));

    // Frosted dark translucent glass card (Apple macOS HUD style)
    rect(card, {0.11f, 0.11f, 0.12f, 0.72f * osd_alpha}, 0, radius, kRoundingPower, true, osd_alpha);
    border(card, {1.0f, 1.0f, 1.0f, 0.15f * osd_alpha}, std::max(1.0f, std::round(1.0f * s)), 0, radius, kRoundingPower);

    // 16-segment volume bar near bottom
    float pad_x = std::round(18.0f * s);
    float bar_pad = std::round(2.0f * s);
    float bar_h = std::round(8.0f * s);
    float bar_w = card.w - pad_x * 2.0f;
    float bar_x = card.x + pad_x;
    float bar_y = card.y + card.h - std::round(24.0f * s) - bar_h;

    Bounds tray(bar_x - bar_pad, bar_y - bar_pad, bar_w + bar_pad * 2.0f, bar_h + bar_pad * 2.0f);
    rect(tray, {0.0f, 0.0f, 0.0f, 0.36f * osd_alpha}, 0, std::round(3.0f * s), 2.0f);

    float gap = std::max(1.0f, std::round(1.5f * s));
    float seg_w = (bar_w - gap * (kSegments - 1)) / (float) kSegments;
    float seg_r = std::max(1.0f, std::round(1.0f * s));
    float filled = shown_muted ? 0.0f : std::clamp(shown_volume, 0.0f, 1.0f) * (float) kSegments;

    for (int i = 0; i < kSegments; i++) {
        float sx = bar_x + i * (seg_w + gap);
        float sw = (i == kSegments - 1) ? (bar_x + bar_w - sx) : seg_w;
        rect(Bounds(sx, bar_y, sw, bar_h), {1.0f, 1.0f, 1.0f, 0.12f * osd_alpha}, 0, seg_r, 2.0f);
        float frac = std::clamp(filled - (float) i, 0.0f, 1.0f);
        if (frac > 0.01f)
            rect(Bounds(sx, bar_y, sw * frac, bar_h), {0.96f, 0.96f, 0.98f, 0.95f * osd_alpha}, 0, seg_r, 2.0f);
    }

    // Large centered speaker icon
    const char *glyph = "\uE995";
    if (shown_muted)
        glyph = "\uE74F";
    else if (shown_volume <= 0.001f)
        glyph = "\uE992";
    else if (shown_volume < 0.34f)
        glyph = "\uE993";
    else if (shown_volume < 0.67f)
        glyph = "\uE994";
    else
        glyph = "\uE995";

    int icon_h = (int) std::round(76.0f * s);
    TextureInfo tex = get_icon_texture(glyph, icon_h);
    if (tex.id != -1) {
        float icon_area_top = card.y + std::round(16.0f * s);
        float icon_area_bottom = tray.y - std::round(12.0f * s);
        float ix = std::round(card.x + (card.w - tex.w) * 0.5f);
        float iy = std::round(icon_area_top + (icon_area_bottom - icon_area_top - tex.h) * 0.5f);
        draw_texture(tex, (int) ix, (int) iy, 0.94f * osd_alpha);
    }

    Bounds dmg = card.scale(1.0 / s);
    dmg.grow(kShadowSize + 6.0f);
    last_damaged_logical = dmg;
}

void volume_indicator::stop() {
    TRACY_ZONE;
    stop_repeat();
    if (hold_timer) {
        cancel_timer(hold_timer);
        hold_timer = nullptr;
    }
    fade_lifetime.reset();
    osd_alpha = 0.0f;
    target_monitor = -1;
    last_damaged_logical = Bounds();
    for (auto &[key, tex] : icon_cache) {
        if (tex.id != -1)
            free_text_texture(tex.id);
    }
    icon_cache.clear();
}
