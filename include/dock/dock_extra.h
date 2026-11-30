#pragma once

#include <string>

struct Container;
struct Dock;
struct MylarWindow;

extern bool nightlight_on;
// Starts or stops night light's warmer colour temperature.
void toggle_nightlight();

// Night light colour temperature in kelvin, kept in the settings file.
inline constexpr int nightlight_min_kelvin = 2500;
inline constexpr int nightlight_max_kelvin = 6500;
int nightlight_temperature();
int nightlight_day_temperature();
// Stores the temperature and applies it right away when relevant.
void set_nightlight_temperature(int kelvin);
void set_nightlight_day_temperature(int kelvin);

// Schedule mode ("Always off", "Always on", "Custom schedule") and timings.
std::string nightlight_mode();
void set_nightlight_mode(const std::string &mode);
int nightlight_morning_start();
int nightlight_evening_start();
int nightlight_transition_minutes();
void set_nightlight_schedule(int morning_start, int evening_start, int transition_minutes);

// Temporarily previews a colour temperature while dragging a settings slider.
void nightlight_preview_kelvin(int kelvin);
void nightlight_stop_preview();

// Current effective temperature (6500 when off) and RGB tint for UI previews.
int nightlight_effective_kelvin();
void nightlight_kelvin_rgb(float kelvin, double &r, double &g, double &b);

// Starts/stops the periodic schedule timer (called from heart::begin/end).
void nightlight_init();
void nightlight_stop();

// Adds the temperature slider row to a dock popup.
void make_nightlight_slider(Container *parent, MylarWindow *(*get_window)(Dock *));

inline constexpr int extra_popup_w = 370;
// Tall enough for the main page's grid of tiles and the tray under it.
int extra_popup_height();

// Builds the extra menu into a popup's root. `page` is "main" or "project".
// via_keyboard: opened by a shortcut, so the Project page starts with a row
// selected and Escape closes the menu instead of going back.
void fill_extra_container(Container *root, std::string page = "main", bool via_keyboard = false);
// Opens the extra menu from the dock's "extra" button.
void open_extra_popup(Dock *dock, std::string page = "main", bool via_keyboard = false);
