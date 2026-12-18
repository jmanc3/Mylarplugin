#ifndef volume_indicator_h_INCLUDED
#define volume_indicator_h_INCLUDED

namespace volume_indicator {
    bool on_key_press(int key, int state);
    void volume_up();
    void volume_down();
    void toggle_mute();
    void render(int monitor_id);
    void stop();
}

#endif // volume_indicator_h_INCLUDED
