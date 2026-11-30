#pragma once

#include <string>

struct Dock;

void fill_brightness_container(Dock *dock);

// Per-screen brightness API. An empty monitor_name targets the primary
// supported display (internal backlight first, then first DDC/CI display).
bool brightness_supported(const std::string &monitor_name = {});
bool brightness_is_external(const std::string &monitor_name);
float get_brightness(const std::string &monitor_name = {});
float cached_brightness(const std::string &monitor_name = {});
void set_brightness(const std::string &monitor_name, float amount);
void set_brightness(float amount);
void adjust_brightness(float delta_percent, const std::string &monitor_name = {});
void brightness_probe_async();
void brightness_stop();
