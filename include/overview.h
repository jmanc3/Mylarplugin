#ifndef overview_h_INCLUDED
#define overview_h_INCLUDED

struct Bounds;

namespace overview {
    void start_preloader();
    void on_window_open(int cid);
    void on_monitor_open(int mid);
    void on_wallpaper_changed(int mid, long transition_ms = 0);

    void open(int monitor);
    void open_grid(int monitor);
    void close_grid();
    void close(bool focus = true);
    void instant_close();
    void click(int id, int button, int state, float x, float y);

    void overwrite_openess(float a);
    void begin_gesture(int monitor);
    void end_gesture(float release_velocity, float y_offset);
    void overwrite_grid_openess(float a);
    void begin_grid_gesture(int monitor);
    void end_grid_gesture(float release_velocity, float y_offset);
    void advance_frame(int monitor);
    bool needs_frame(int monitor);
    bool begin_workspace_gesture(int monitor);
    void update_workspace_gesture(int monitor, double delta_x);
    void end_workspace_gesture(int monitor);

    // When screenshoting a workspace, we need to fake paint the final output because the actual overview has too much state
    // in animating in and out and draggging that we don't want to deal with recreating every time we simply want a screenshot
    // of a certain workspace.
    void fake_paint(int id);
    
    void should_draw(bool state);
    void should_force_paint(bool state);

    bool is_showing();
    bool is_grid_open();
    bool is_grid_closing();
    bool suppresses_desktop_icons();
    bool is_closing();
    bool thumbnail_target_bounds(int cid, Bounds &out);

    float get_openess();
    float get_grid_openess();
};

#endif // overview_h_INCLUDED
