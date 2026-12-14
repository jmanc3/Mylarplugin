#pragma once

extern int minimize_gesture_count;

namespace show_desktop {
    bool is_opened();
    bool is_closing();
    
    void start();
    void stop();
    
    void set_scalar(float scalar);
    float get_scalar();

    void minimize_animate_out(float release_velocity, float y_offset, float scalar_at_start);

    void stop_animation();
    void start_animation(float initial_velocity = 0.0f);

    void advance_frame(int monitor);
    bool needs_frame(int monitor);

    void render();
}

