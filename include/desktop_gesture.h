#pragma once

#include <algorithm>
#include <cmath>

namespace desktop_gesture {
    constexpr float sensitivity = .42f;
    constexpr float speed = 1.35f;
    constexpr float activation_offset = 2.0f * sensitivity;
    constexpr float maximum_offset = 217.0f * sensitivity;
    constexpr float stage_travel = maximum_offset - activation_offset;
    constexpr float breakthrough_offset = 40.0f * sensitivity;
    constexpr float maximum_delta = 22.0f;
    constexpr float intent_offset = 12.0f * sensitivity;

    enum class Owner { None, Overview, OverviewGrid, ShowDesktop };

    struct State {
        Owner owner = Owner::None;
        float current_progress = 0.0f;
        float y_offset = 0.0f;
        float overshoot = 0.0f;
        bool resting_in_overview = false;
        bool broke_through = false;

        void begin(bool overview_open, bool grid_open, bool desktop_open,
                   float overview_progress, float grid_progress, float desktop_progress) {
            y_offset = 0.0f;
            overshoot = 0.0f;
            resting_in_overview = false;
            broke_through = false;
            if (grid_open) {
                owner = Owner::OverviewGrid;
                current_progress = std::clamp(grid_progress, 0.0f, 1.0f);
            } else if (overview_open) {
                owner = Owner::Overview;
                current_progress = std::clamp(overview_progress, 0.0f, 1.0f);
                resting_in_overview = current_progress >= 0.99f;
            } else if (desktop_open) {
                owner = Owner::ShowDesktop;
                current_progress = std::clamp(desktop_progress, 0.0f, 1.0f);
            } else {
                owner = Owner::None;
                current_progress = 0.0f;
            }
        }

        void update(float delta_y) {
            const float dy = std::clamp(delta_y, -maximum_delta, maximum_delta) * sensitivity * speed;
            y_offset = std::clamp(y_offset + dy, -maximum_offset * 3.0f, maximum_offset * 3.0f);

            if (owner == Owner::None) {
                if (std::abs(y_offset) <= activation_offset)
                    return;
                if (y_offset < 0.0f) {
                    owner = Owner::Overview;
                    current_progress = std::clamp((-y_offset - activation_offset) / stage_travel, 0.0f, 1.0f);
                } else {
                    owner = Owner::ShowDesktop;
                    current_progress = std::clamp((y_offset - activation_offset) / stage_travel, 0.0f, 1.0f);
                }
                overshoot = 0.0f;
                return;
            }

            if (resting_in_overview) {
                if (std::abs(y_offset) <= activation_offset)
                    return;
                resting_in_overview = false;
                if (y_offset < 0.0f) {
                    owner = Owner::OverviewGrid;
                    current_progress = std::clamp((-y_offset - activation_offset) / stage_travel, 0.0f, 1.0f);
                } else {
                    owner = Owner::Overview;
                    current_progress = std::clamp(1.0f - (y_offset - activation_offset) / stage_travel, 0.0f, 1.0f);
                }
                overshoot = 0.0f;
                return;
            }

            const float sign = owner == Owner::ShowDesktop ? 1.0f : -1.0f;
            float remaining = dy;

            if (overshoot != 0.0f) {
                if ((overshoot > 0.0f && remaining < 0.0f) || (overshoot < 0.0f && remaining > 0.0f)) {
                    if (std::abs(remaining) <= std::abs(overshoot)) {
                        overshoot += remaining;
                        return;
                    }
                    remaining += overshoot;
                    overshoot = 0.0f;
                }
            }

            if (overshoot == 0.0f) {
                const float raw_next = current_progress + (sign * remaining) / stage_travel;
                if (raw_next < 0.0f) {
                    current_progress = 0.0f;
                    overshoot = -sign * (-raw_next) * stage_travel;
                } else if (raw_next > 1.0f) {
                    current_progress = 1.0f;
                    overshoot = sign * (raw_next - 1.0f) * stage_travel;
                } else {
                    current_progress = raw_next;
                    return;
                }
            } else {
                overshoot += remaining;
            }

            if (owner == Owner::ShowDesktop && current_progress <= 0.0f && overshoot <= -breakthrough_offset) {
                const float excess = -overshoot - breakthrough_offset;
                owner = Owner::Overview;
                current_progress = std::clamp(std::max(0.02f, excess / stage_travel), 0.0f, 1.0f);
                overshoot = 0.0f;
                broke_through = true;
            } else if (owner == Owner::Overview && current_progress >= 1.0f && overshoot <= -breakthrough_offset) {
                const float excess = -overshoot - breakthrough_offset;
                owner = Owner::OverviewGrid;
                current_progress = std::clamp(std::max(0.02f, excess / stage_travel), 0.0f, 1.0f);
                overshoot = 0.0f;
                broke_through = true;
            } else if (owner == Owner::OverviewGrid && current_progress <= 0.0f && overshoot >= breakthrough_offset) {
                const float excess = overshoot - breakthrough_offset;
                owner = Owner::Overview;
                current_progress = std::clamp(1.0f - std::max(0.02f, excess / stage_travel), 0.0f, 1.0f);
                overshoot = 0.0f;
                broke_through = true;
            } else if (owner == Owner::Overview && current_progress <= 0.0f && overshoot >= breakthrough_offset) {
                const float excess = overshoot - breakthrough_offset;
                owner = Owner::ShowDesktop;
                current_progress = std::clamp(std::max(0.02f, excess / stage_travel), 0.0f, 1.0f);
                overshoot = 0.0f;
                broke_through = true;
            } else if ((owner == Owner::ShowDesktop && current_progress >= 1.0f) ||
                       (owner == Owner::OverviewGrid && current_progress >= 1.0f)) {
                overshoot = 0.0f;
            }
        }

        float progress() const {
            return current_progress;
        }
    };

    // Follow the latest deliberate vertical stroke, ignoring small reversals.
    struct VerticalStroke {
        float offset = 0.0f;
        float origin = 0.0f;
        float extreme = 0.0f;
        int direction = 0;
        long start = 0;
        long extreme_time = 0;

        void update(float delta_y, long now) {
            if (extreme_time == 0)
                start = extreme_time = now;
            offset += std::clamp(delta_y, -maximum_delta, maximum_delta) * sensitivity * speed;
            if (direction == 0) {
                if (std::abs(offset) < intent_offset)
                    return;
                direction = offset > 0.0f ? 1 : -1;
            } else if ((extreme - offset) * direction >= intent_offset) {
                origin = extreme;
                start = extreme_time;
                direction = -direction;
            }
            if ((offset - extreme) * direction >= 0.0f) {
                extreme = offset;
                extreme_time = now;
            }
        }

        float displacement() const {
            return direction == 0 ? 0.0f : offset - origin;
        }
    };

    struct Release {
        float target;
        float velocity;
    };

    // Positive offset opens the selected view; overview reverses its physical Y offset.
    inline Release release(long start, long end, float opening_offset, float progress) {
        const double duration = std::max(end - start, 1L) / 1000.0;
        const double velocity = std::abs(opening_offset) / stage_travel / duration;
        const bool flick = velocity >= 0.6;

        float target;
        if (flick && opening_offset > 0.0f)
            target = progress >= .01f ? 1.0f : 0.0f;
        else if (flick && opening_offset < 0.0f)
            target = progress <= .99f ? 0.0f : 1.0f;
        else
            target = progress < .5f ? 0.0f : 1.0f;

        return {target, static_cast<float>((target < progress ? -velocity : velocity) * .8)};
    }
}
