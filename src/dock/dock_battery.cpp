#include "dock/dock_battery.h"
#include "tracy_helper.h"

#include "dock/dock_internal.h"

#include "dock/dock.h"
#include "dock/dock_brightness.h"
#include "dock/dock_extra.h"
#include "settings.h"

#include <iomanip>
#include <locale>

struct BatterySample {
    std::time_t timestamp;
    double percentage;
};

struct BatteryView {
    BatteryStatus status;
    std::vector<BatterySample> history;
    std::time_t updated = 0;
    double percent_per_hour = 0;
    double remaining_seconds = 0;
    bool pending = false;
    bool history_enabled = true;
    std::string action_error;
    std::string history_error;
};

static std::mutex battery_mutex;
static std::condition_variable battery_wakeup;
static std::jthread battery_thread;
static BatteryView battery_view;
static bool watching_battery = false;
static bool battery_refresh_requested = false;
// Positive enables, negative disables; 1 = saver, 2 = protector.
static int battery_action = 0;

static BatteryView battery_snapshot() {
    std::lock_guard<std::mutex> lock(battery_mutex);
    return battery_view;
}

BatteryStatus battery_status_snapshot() {
    std::lock_guard<std::mutex> lock(battery_mutex);
    return battery_view.status;
}

bool has_internal_battery() {
    TRACY_ZONE;
    static const bool cached = []() {
        std::error_code error;
        std::filesystem::directory_iterator entries("/sys/class/power_supply", error);
        for (; !error && entries != std::filesystem::directory_iterator(); entries.increment(error)) {
            const auto &entry = *entries;
            std::string type, scope, present;
            std::ifstream(entry.path() / "type") >> type;
            std::ifstream(entry.path() / "scope") >> scope;
            std::ifstream(entry.path() / "present") >> present;
            if (type == "Battery" && scope != "Device" && present != "0") return true;
        }
        return false;
    }();
    return cached;
}

static std::filesystem::path battery_history_path() {
    if (const char *home = std::getenv("HOME"); home && *home)
        return std::filesystem::path(home) / ".config/mylar/battery-history.tsv";
    return {};
}

static std::vector<BatterySample> load_battery_history(const std::filesystem::path &path) {
    TRACY_ZONE;
    std::vector<BatterySample> samples;
    std::ifstream file(path);
    file.imbue(std::locale::classic());
    const auto now = std::time(nullptr);
    std::string line;
    // Ignore malformed, duplicate, future and expired records independently.
    while (std::getline(file, line)) {
        std::istringstream record(line);
        record.imbue(std::locale::classic());
        BatterySample sample{};
        std::string extra;
        if (!(record >> sample.timestamp >> sample.percentage) || (record >> extra)) continue;
        if (sample.timestamp <= now - 86400 || sample.timestamp > now || sample.timestamp % 300 != 0 ||
            !std::isfinite(sample.percentage) || sample.percentage < 0 || sample.percentage > 100) continue;
        if (!samples.empty() && sample.timestamp <= samples.back().timestamp) continue;
        samples.push_back(sample);
    }
    return samples;
}

static bool save_battery_history(const std::filesystem::path &path, const std::vector<BatterySample> &samples) {
    TRACY_ZONE;
    if (path.empty()) return false;
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return false;
    auto temporary = path;
    temporary += ".tmp";
    std::ofstream file(temporary, std::ios::trunc);
    file.imbue(std::locale::classic());
    file << std::fixed << std::setprecision(2);
    for (const auto &sample : samples)
        file << sample.timestamp << '\t' << sample.percentage << '\n';
    file.close();
    if (!file) return false;
    std::filesystem::rename(temporary, path, error);
    return !error;
}

void request_battery_refresh() {
    TRACY_ZONE;
    {
        std::lock_guard<std::mutex> lock(battery_mutex);
        battery_refresh_requested = true;
    }
    battery_wakeup.notify_all();
}

bool battery_history_enabled() {
    std::lock_guard<std::mutex> lock(battery_mutex);
    return battery_view.history_enabled;
}

void set_battery_history_enabled(bool enabled) {
    TRACY_ZONE;
    main_thread([enabled]() {
        {
            std::lock_guard<std::mutex> lock(battery_mutex);
            if (battery_view.history_enabled == enabled && set->battery_history_enabled == enabled)
                return;
            battery_view.history_enabled = enabled;
            set->battery_history_enabled = battery_view.history_enabled;
            if (!battery_view.history_enabled) battery_view.history_error.clear();
            battery_refresh_requested = true;
        }
        settings::load_save_settings(true, set);
        battery_wakeup.notify_all();
        dock::change_in_battery();
    });
}

static void request_battery_action(bool protector) {
    TRACY_ZONE;
    {
        std::lock_guard<std::mutex> lock(battery_mutex);
        auto &s = battery_view.status;
        if (battery_view.pending || !(protector ? s.protector_available : s.saver_available)) return;
        battery_action = (protector ? 2 : 1) * ((protector ? s.protector_enabled : s.battery_saver) ? -1 : 1);
        battery_view.pending = true;
        battery_view.action_error.clear();
    }
    battery_wakeup.notify_all();
    dock::change_in_battery();
}

void watch_battery_level() {
    TRACY_ZONE;
    std::lock_guard<std::mutex> lock(battery_mutex);
    if (watching_battery || finished) return;
    if (battery_thread.joinable()) battery_thread.join();
    battery_action = 0;
    battery_refresh_requested = false;
    battery_view = BatteryView{};
    battery_view.history_enabled = set->battery_history_enabled;
    watching_battery = true;
    battery_thread = std::jthread([](std::stop_token stop) {
        const auto path = battery_history_path();
        BatteryView next;
        next.history = load_battery_history(path);
        // Session samples carry only known continuous discharge. Persisted levels
        // alone cannot tell us whether the laptop was charging between readings.
        std::vector<BatterySample> discharge;
        bool save_needed = true;
        while (!stop.stop_requested() && !finished) {
            int action;
            {
                std::lock_guard<std::mutex> lock(battery_mutex);
                action = battery_action;
                battery_action = 0;
                battery_refresh_requested = false;
            }
            if (action) {
                next.action_error.clear();
                bool applied = std::abs(action) == 2 ? dbus_set_battery_protector(action > 0, next.action_error) :
                    dbus_set_battery_saver(action > 0, next.action_error);
                if (!applied && next.action_error.empty()) next.action_error = "The power setting could not be changed.";
            }
            next.status = dbus_read_battery();
            const auto now = std::time(nullptr);
            const auto bucket = now - now % 300;
            next.updated = now;
            {
                // Serialize recording with the toggle so no write starts after disabling it.
                std::lock_guard<std::mutex> lock(battery_mutex);
                next.history_enabled = battery_view.history_enabled;
                auto old_size = next.history.size();
                std::erase_if(next.history, [now](const auto &s) { return s.timestamp <= now - 86400 || s.timestamp > now; });
                save_needed |= old_size != next.history.size();
                if (next.history_enabled && next.status.valid && (next.history.empty() || next.history.back().timestamp < bucket)) {
                    next.history.push_back({bucket, next.status.percentage});
                    save_needed = true;
                }
                if (next.history_enabled && save_needed) {
                    bool saved = save_battery_history(path, next.history);
                    next.history_error = saved ? "" : "History could not be saved. Check your Mylar config-folder permissions.";
                    save_needed = !saved;
                }
                if (!next.history_enabled) next.history_error.clear();
            }
            next.percent_per_hour = 0;
            next.remaining_seconds = 0;
            auto &status = next.status;
            if (status.valid && status.state == 2) {
                if (!discharge.empty() && (now <= discharge.back().timestamp || now - discharge.back().timestamp > 120 ||
                    status.percentage > discharge.back().percentage + .2)) discharge.clear();
                std::erase_if(discharge, [now](const auto &s) { return s.timestamp < now - 1800; });
                discharge.push_back({now, status.percentage});
                // Average over 15–30 minutes to avoid extrapolating 1% quantisation noise.
                if (discharge.size() >= 2 && now - discharge.front().timestamp >= 900) {
                    double drop = discharge.front().percentage - status.percentage;
                    if (drop >= 1)
                        next.percent_per_hour = drop * 3600 / double(now - discharge.front().timestamp);
                }
                if (next.percent_per_hour <= 0 && std::isfinite(status.energy_rate) && status.energy_rate > .1 &&
                    std::isfinite(status.energy_full) && status.energy_full > 0)
                    next.percent_per_hour = 100 * status.energy_rate / status.energy_full;
                if (status.time_to_empty > 0 && status.time_to_empty <= 7 * 86400)
                    next.remaining_seconds = status.time_to_empty;
                else if (next.percent_per_hour > 0)
                    next.remaining_seconds = status.percentage / next.percent_per_hour * 3600;
                else if (std::isfinite(status.energy) && status.energy > 0 &&
                    std::isfinite(status.energy_rate) && status.energy_rate > .1)
                    next.remaining_seconds = status.energy / status.energy_rate * 3600;
                if (!std::isfinite(next.remaining_seconds) || next.remaining_seconds > 7 * 86400)
                    next.remaining_seconds = 0;
            } else {
                discharge.clear();
            }
            if (action && next.action_error.empty()) {
                bool actual = std::abs(action) == 2 ? status.protector_enabled : status.battery_saver;
                bool available = std::abs(action) == 2 ? status.protector_available : status.saver_available;
                if (!available || actual != (action > 0))
                    next.action_error = "The requested setting was not confirmed by the power service.";
            }
            {
                std::lock_guard<std::mutex> lock(battery_mutex);
                next.pending = battery_action != 0;
                next.history_enabled = battery_view.history_enabled;
                if (!next.history_enabled) next.history_error.clear();
                battery_view = next;
            }
            if (!finished) dock::change_in_battery();
            std::unique_lock<std::mutex> lock(battery_mutex);
            battery_wakeup.wait_for(lock, std::chrono::seconds(next.status.valid ? 30 : 2), [&]() {
                return stop.stop_requested() || finished || battery_action != 0 || battery_refresh_requested;
            });
        }
        std::lock_guard<std::mutex> lock(battery_mutex);
        watching_battery = false;
    });
}

static std::string battery_duration(double seconds) {
    auto minutes = std::max(1, int(std::round(seconds / 60)));
    if (minutes < 60) return std::format("{} min", minutes);
    return std::format("{} hr {} min", minutes / 60, minutes % 60);
}

static std::string battery_clock(std::time_t timestamp, bool include_day = false) {
    TRACY_ZONE;
    std::tm local{};
    localtime_r(&timestamp, &local);
    char text[64];
    std::strftime(text, sizeof(text), set->clock_24h ? (include_day ? "%a %H:%M" : "%H:%M") : (include_day ? "%a %I:%M %p" : "%I:%M %p"), &local);
    std::string result = text;
    if (!set->clock_24h && !include_day && result[0] == '0') result.erase(0, 1);
    return result;
}

static void battery_text(drawing::Context *cr, double x, double y, const std::string &text, double size,
                         double dpi, RGBA color, double width = -1, bool bold = false) {
    draw_text(cr, x, y, text, size * dpi, true, set->font, width, -1, color, bold);
}

static void paint_battery_graph(drawing::Context *cr, const Bounds &b, double dpi, const BatteryView &view,
                                double mouse_x, bool hovered, const BatteryGraphPalette &palette) {
    TRACY_ZONE;
    const RGBA muted = palette.muted;
    const RGBA blue = {.08, .48, .88, 1};
    const auto now = std::time(nullptr);
    const bool forecast = view.status.valid && view.status.state == 2 && view.remaining_seconds > 0;
    const double history_seconds = 3 * 3600;
    // Keep one third of the plot available for a discharge projection.
    const double future_seconds = 5400;
    const double start = now - history_seconds;
    const double total = history_seconds + future_seconds;
    const Bounds plot(b.x + 32 * dpi, b.y + 8 * dpi, b.w - 44 * dpi, b.h - 40 * dpi);
    auto x = [&](double t) { return plot.x + (t - start) / total * plot.w; };
    auto y = [&](double percent) { return plot.y + (1 - percent / 100) * plot.h; };
    cr->save();
    set_argb(cr, {.08, .48, .88, .04});
    cr->rectangle(x(now), plot.y, plot.right() - x(now), plot.h);
    cr->fill();
    for (int percent : {0, 25, 50, 75, 100}) {
        set_argb(cr, palette.grid);
        cr->set_line_width(dpi);
        cr->move_to(plot.x, y(percent));
        cr->line_to(plot.right(), y(percent));
        cr->stroke();
        battery_text(cr, b.x, y(percent) - 6 * dpi, std::to_string(percent), 8, dpi, muted);
    }
    set_argb(cr, palette.now_line);
    cr->move_to(x(now), plot.y);
    cr->line_to(x(now), plot.bottom());
    cr->stroke();
    std::vector<BatterySample> points;
    for (const auto &sample : view.history)
        if (sample.timestamp >= start && sample.timestamp <= now) points.push_back(sample);
    const auto recorded_points = points.size();
    if (view.status.valid && now - view.updated <= 90) points.push_back({view.updated, view.status.percentage});
    // Draw separate segments across missed samples (suspend, shutdown, missing service).
    for (size_t begin = 0; begin < points.size();) {
        size_t end = begin + 1;
        while (end < points.size() && points[end].timestamp - points[end - 1].timestamp <= 360) ++end;
        if (end - begin >= 2) {
            cr->move_to(x(points[begin].timestamp), y(0));
            for (size_t i = begin; i < end; ++i) cr->line_to(x(points[i].timestamp), y(points[i].percentage));
            cr->line_to(x(points[end - 1].timestamp), y(0));
            cr->close_path();
            cr->set_linear_gradient(0, plot.y, 0, plot.bottom(), RGBA(.08, .48, .88, .24), RGBA(.08, .48, .88, .02));
            cr->fill();
            set_argb(cr, blue);
            cr->set_line_width(2 * dpi);
            cr->set_line_join(CAIRO_LINE_JOIN_ROUND);
            cr->move_to(x(points[begin].timestamp), y(points[begin].percentage));
            for (size_t i = begin + 1; i < end; ++i) cr->line_to(x(points[i].timestamp), y(points[i].percentage));
            cr->stroke();
        } else {
            set_argb(cr, blue);
            cr->arc(x(points[begin].timestamp), y(points[begin].percentage), 2.5 * dpi, 0, 2 * M_PI);
            cr->fill();
        }
        begin = end;
    }
    if (forecast) {
        set_argb(cr, {.08, .48, .88, .65});
        double dash[] = {4 * dpi, 4 * dpi};
        cr->set_dash(dash, 2, 0);
        cr->set_line_width(2 * dpi);
        cr->move_to(x(now), y(view.status.percentage));
        const double duration = std::min(future_seconds, view.remaining_seconds);
        cr->line_to(x(now + duration), y(view.status.percentage * (1 - duration / view.remaining_seconds)));
        cr->stroke();
        cr->set_dash(nullptr, 0, 0);
    }
    if (view.status.valid) {
        set_argb(cr, blue);
        cr->arc(x(now), y(view.status.percentage), 3.5 * dpi, 0, 2 * M_PI);
        cr->fill();
    }
    if (hovered) {
        const double hover_x = std::clamp(mouse_x, plot.x, plot.right());
        const double hover_time = start + (hover_x - plot.x) / plot.w * total;
        double hover_percent = 0;
        bool intersects = false;
        for (size_t i = 1; i < points.size(); ++i) {
            if (hover_time < points[i - 1].timestamp || hover_time > points[i].timestamp ||
                points[i].timestamp - points[i - 1].timestamp > 360) continue;
            const double fraction = (hover_time - points[i - 1].timestamp) /
                double(points[i].timestamp - points[i - 1].timestamp);
            hover_percent = points[i - 1].percentage + fraction *
                (points[i].percentage - points[i - 1].percentage);
            intersects = true;
            break;
        }
        if (forecast && hover_time >= now && hover_time <= now + std::min(future_seconds, view.remaining_seconds)) {
            hover_percent = view.status.percentage * (1 - (hover_time - now) / view.remaining_seconds);
            intersects = true;
        }
        if (intersects) {
            const double hover_y = y(hover_percent);
            RGBA cursor = palette.text;
            cursor.a *= .6;
            set_argb(cr, cursor);
            double dash[] = {3 * dpi, 3 * dpi};
            cr->set_dash(dash, 2, 0);
            cr->set_line_width(dpi);
            cr->move_to(hover_x, plot.y);
            cr->line_to(hover_x, plot.bottom());
            cr->stroke();
            cr->set_dash(nullptr, 0, 0);
            set_argb(cr, blue);
            cr->arc(hover_x, hover_y, 3.5 * dpi, 0, 2 * M_PI);
            cr->fill();
            const auto time_label = battery_clock(static_cast<std::time_t>(std::round(hover_time)));
            const auto charge_label = std::format("{:.1f}%", hover_percent);
            const double label_x = std::clamp(hover_x + 6 * dpi, plot.x, plot.right() - 68 * dpi);
            const double label_y = std::clamp(hover_y - 26 * dpi, plot.y, plot.bottom() - 28 * dpi);
            battery_text(cr, label_x, label_y, charge_label, 9, dpi, palette.text, 65 * dpi, true);
            battery_text(cr, label_x, label_y + 14 * dpi, time_label, 8, dpi, muted, 68 * dpi);
        }
    }
    battery_text(cr, plot.x, plot.bottom() + 10 * dpi, battery_clock(now - 10800), 8, dpi, muted);
    battery_text(cr, x(now - 5400) - 24 * dpi, plot.bottom() + 10 * dpi, battery_clock(now - 5400), 8, dpi, muted);
    battery_text(cr, x(now) - 12 * dpi, plot.bottom() + 10 * dpi, "Now", 8, dpi, muted);
    battery_text(cr, plot.right() - 48 * dpi, plot.bottom() + 10 * dpi, battery_clock(now + future_seconds), 8, dpi, muted);
    if (recorded_points < 2) {
        battery_text(cr, plot.x + 12 * dpi, plot.y + 45 * dpi,
            view.history_enabled ? "Collecting battery history" : "History recording disabled", 11, dpi, muted);
        battery_text(cr, plot.x + 12 * dpi, plot.y + 67 * dpi,
            view.history_enabled ? "A new reading every 5 minutes" : "Enable history to record battery levels", 9, dpi, muted);
    }
    cr->restore();
}

BatterySummary battery_summary() {
    TRACY_ZONE;
    const auto view = battery_snapshot();
    const auto &s = view.status;
    BatterySummary summary;
    summary.valid = s.valid;
    summary.percent = s.valid ? std::format("{:.0f}%", s.percentage) : "—";
    summary.state = "Waiting for data";
    if (s.valid) {
        switch (s.state) {
            case 1: summary.state = "Charging"; break;
            case 2: summary.state = "On battery"; break;
            case 3: summary.state = "Battery empty"; break;
            case 4: summary.state = "Fully charged"; break;
            case 5: summary.state = "Charging paused"; break;
            case 6: summary.state = "Discharge paused"; break;
            default: summary.state = "Status unavailable"; break;
        }
    }
    summary.estimate = s.valid ? "An estimate will appear while discharging." : s.reading_reason;
    if (s.valid && s.state == 2) {
        summary.estimate = view.remaining_seconds > 0 ? "About " + battery_duration(view.remaining_seconds) + " remaining" :
            "Estimating remaining time…";
    } else if (s.valid && s.protector_enabled) {
        summary.estimate = "Charge protection is enabled.";
    } else if (s.valid && s.state == 1) {
        summary.estimate = "Connected to power · battery is charging";
    }
    if (s.valid) {
        summary.detail = "Estimates adapt to your current usage.";
        if (s.state == 2 && view.remaining_seconds > 0) {
            auto end = view.updated + static_cast<std::time_t>(view.remaining_seconds);
            std::tm today{}, then{};
            localtime_r(&view.updated, &today);
            localtime_r(&end, &then);
            summary.detail = "Estimated empty at " + battery_clock(end, today.tm_yday != then.tm_yday || today.tm_year != then.tm_year);
        } else if (s.state == 2) {
            summary.detail = "Waiting for a reliable discharge rate.";
        }
    }
    if (s.valid && s.state == 2) {
        if (view.percent_per_hour > 0) summary.rate = std::format("−{:.1f}% / hr", view.percent_per_hour);
        if (std::isfinite(s.energy_rate) && s.energy_rate > .1)
            summary.rate += std::format("  {:.1f} W", s.energy_rate);
        if (summary.rate.empty()) summary.rate = "Measuring discharge…";
    }
    summary.message = view.pending ? "Applying power setting…" : view.action_error;
    if (summary.message.empty()) summary.message = view.history_error;
    summary.message_is_error = !view.action_error.empty() || !view.history_error.empty();
    return summary;
}

void paint_battery_history(drawing::Context *cr, const Bounds &b, double dpi, double mouse_x, bool hovered,
                           const BatteryGraphPalette &palette) {
    paint_battery_graph(cr, b, dpi, battery_snapshot(), mouse_x, hovered, palette);
}

void fill_battery_container(Dock *dock) {
    TRACY_ZONE;
    auto root = dock->battery->root;
    root->type = ::vbox;
    root->when_paint = [](Container *root, Container *c) {
        auto dock = (Dock *) root->user_data;
        auto cr = dock->battery->raw_window->drawing_context;
        auto dpi = dock->battery->raw_window->dpi;
        paint_popup_background(cr, c->real_bounds, dpi);
    };
    auto content = root->child(::vbox, FILL_SPACE, FILL_SPACE);
    content->pre_layout = [](Container *root, Container *c, const Bounds &) {
        auto dock = (Dock *) root->user_data;
        auto dpi = dock->battery->raw_window->dpi;
        c->wanted_pad = Bounds(20 * dpi, 12 * dpi, 16 * dpi, 12 * dpi);
    };
    auto sized_row = [content](double height) {
        auto row = content->child(FILL_SPACE, height);
        row->pre_layout = [height](Container *root, Container *c, const Bounds &) {
            auto dock = (Dock *) root->user_data;
            c->wanted_bounds.h = height * dock->battery->raw_window->dpi;
        };
        return row;
    };
    auto header = sized_row(36);
    header->type = ::hbox;
    auto title = header->child(FILL_SPACE, FILL_SPACE);
    title->when_paint = [](Container *root, Container *c) {
        auto dock = (Dock *) root->user_data;
        auto cr = dock->battery->raw_window->drawing_context;
        auto dpi = dock->battery->raw_window->dpi;
        const auto bounds = draw_text(cr, 0, 0, "Battery", 13 * dpi, false, set->font, -1, -1, {.12, .17, .24, 1}, true);
        battery_text(cr, c->real_bounds.x, c->real_bounds.y + (c->real_bounds.h - bounds.h) * .5,
            "Battery", 13, dpi, {.12, .17, .24, 1}, -1, true);
    };
    // Opens the Battery page in Settings, where the usage history lives.
    auto gear = header->child(36, FILL_SPACE);
    gear->pre_layout = [](Container *root, Container *c, const Bounds &) {
        c->wanted_bounds.w = 36 * static_cast<Dock *>(root->user_data)->battery->raw_window->dpi;
    };
    gear->when_paint = [](Container *root, Container *c) {
        const auto dock = static_cast<Dock *>(root->user_data);
        const auto cr = dock->battery->raw_window->drawing_context;
        const auto dpi = dock->battery->raw_window->dpi;
        const auto b = c->real_bounds;
        drawRoundedRect(cr, b.x, b.y, b.w, b.h, 8 * dpi, 1.0);
        set_argb(cr, {0, 0, 0, c->state.mouse_pressing ? .14f : (c->state.mouse_hovering ? .1f : .06f)});
        cr->fill();
        const std::string glyph = ""; // Settings
        const auto t = draw_text(cr, 0, 0, glyph, 13 * dpi, false, icon_font);
        draw_text(cr, center_x(c, t.w), center_y(c, t.h), glyph, 13 * dpi, true, icon_font, -1, -1, {0, 0, 0, .8});
    };
    gear->when_clicked = [](Container *root, Container *) {
        auto dock = (Dock *) root->user_data;
        windowing::close_window(dock->battery->raw_window);
        main_thread([]() {
            settings::start("Battery");
        });
    };
    auto summary = sized_row(110);
    summary->when_paint = [](Container *root, Container *c) {
        auto dock = (Dock *) root->user_data;
        auto cr = dock->battery->raw_window->drawing_context;
        auto dpi = dock->battery->raw_window->dpi;
        const auto s = battery_summary();
        auto b = c->real_bounds;
        RGBA ink = {.12, .17, .24, 1}, muted = {.40, .46, .54, 1};
        battery_text(cr, b.x, b.y + dpi, s.percent, 30, dpi, ink, -1, true);
        battery_text(cr, b.x + 135 * dpi, b.y + 11 * dpi, s.state, 11, dpi, muted);
        battery_text(cr, b.x, b.y + 54 * dpi, s.estimate, 11, dpi, ink, b.w);
        if (!s.detail.empty()) battery_text(cr, b.x, b.y + 82 * dpi, s.detail, 10, dpi, muted, b.w);
    };

    // Brightness and night light, moved here from the dock and its extra menu.
    const std::string monitor_name = dock->creation_settings.monitor_name;
    const bool show_brightness = brightness_supported(monitor_name);
    if (show_brightness) {
        auto brightness_title = sized_row(30);
        brightness_title->when_paint = [](Container *root, Container *c) {
            auto dock = (Dock *) root->user_data;
            auto cr = dock->battery->raw_window->drawing_context;
            auto dpi = dock->battery->raw_window->dpi;
            auto b = c->real_bounds;
            set_argb(cr, {.88, .91, .95, 1});
            cr->set_line_width(dpi);
            cr->move_to(b.x, b.y);
            cr->line_to(b.right(), b.y);
            cr->stroke();
            battery_text(cr, b.x, b.y + 9 * dpi, "Brightness", 11, dpi, {.12, .17, .24, 1}, -1, true);
        };
        auto set_level = [monitor_name](Container *root, float amount) {
            auto dock = (Dock *) root->user_data;
            set_brightness(monitor_name, std::round(std::clamp(amount, 0.0f, 1.0f) * 100.0f));
            windowing::redraw(dock->battery->raw_window);
            // Slider events run with the dock app's mutex held, and dock::redraw locks it
            // again, so calling it directly here deadlocks the dock.
            main_thread(dock::redraw);
        };
        make_self_sizing_slider(content,
            [](Container *) { return std::string("\uE706"); },
            [monitor_name](Container *) { return std::to_string((int) std::round(cached_brightness(monitor_name))) + "%"; },
            [set_level](Container *c, float amount) {
                Container *root = c;
                while (root->parent) root = root->parent;
                set_level(root, amount);
            },
            [monitor_name](Container *) { return cached_brightness(monitor_name) / 100.0f; },
            [](Dock *d) { return d->battery; });
    }
    auto night = sized_row(56);
    night->when_clicked = [](Container *root, Container *c) {
        auto dock = (Dock *) root->user_data;
        auto dpi = dock->battery->raw_window->dpi;
        auto b = c->real_bounds;
        const double gear_sz = 26 * dpi;
        const double gear_gap = 6 * dpi;
        const double gear_x = b.right() - gear_sz;
        const double pill_w = 114 * dpi;
        const double pill_x = gear_x - gear_gap - pill_w;
        const double mx = root->mouse_current_x;
        if (mx >= gear_x && mx <= b.right()) {
            windowing::close_window(dock->battery->raw_window);
            main_thread([]() {
                settings::open_search_result({"Display", "Night Light", "Switching times", "", ""});
            });
            return;
        }
        static const char *modes[3] = {"Always off", "Custom schedule", "Always on"};
        if (mx >= pill_x && mx < gear_x - gear_gap) {
            int idx = std::clamp((int) ((mx - pill_x) / (pill_w / 3.0)), 0, 2);
            set_nightlight_mode(modes[idx]);
        } else {
            const std::string cur = nightlight_mode();
            if (cur == "Always off")
                set_nightlight_mode("Custom schedule");
            else if (cur == "Custom schedule")
                set_nightlight_mode("Always on");
            else
                set_nightlight_mode("Always off");
        }
        windowing::redraw(dock->battery->raw_window);
    };
    night->when_paint = [show_brightness](Container *root, Container *c) {
        auto dock = (Dock *) root->user_data;
        auto cr = dock->battery->raw_window->drawing_context;
        auto dpi = dock->battery->raw_window->dpi;
        auto b = c->real_bounds;
        if (!show_brightness) {
            set_argb(cr, {.88, .91, .95, 1});
            cr->set_line_width(dpi);
            cr->move_to(b.x, b.y);
            cr->line_to(b.right(), b.y);
            cr->stroke();
        }
        const std::string mode = nightlight_mode();
        const int active_idx = mode == "Always on" ? 2 : (mode == "Custom schedule" ? 1 : 0);
        std::string sub;
        if (active_idx == 0)
            sub = "Off";
        else if (active_idx == 1)
            sub = std::string("Auto · ") + (nightlight_on ? "Active (" : "Day (") + std::to_string(nightlight_effective_kelvin()) + "K)";
        else
            sub = "On · " + std::to_string(nightlight_temperature()) + "K";

        const double gear_sz = 26 * dpi;
        const double gear_gap = 6 * dpi;
        const double gear_x = b.right() - gear_sz;
        const double gear_y = b.y + (b.h - gear_sz) * 0.5;

        const double pill_w = 114 * dpi;
        const double pill_h = 26 * dpi;
        const double pill_x = gear_x - gear_gap - pill_w;
        const double pill_y = b.y + (b.h - pill_h) * 0.5;
        const double seg_w = pill_w / 3.0;

        battery_text(cr, b.x, b.y + 6 * dpi, "Night light", 11, dpi, {.12, .17, .24, 1}, -1, true);
        battery_text(cr, b.x, b.y + 27 * dpi, sub, 9, dpi, {.40, .46, .54, 1}, pill_x - b.x - 8 * dpi);

        drawRoundedRect(cr, pill_x, pill_y, pill_w, pill_h, 8 * dpi, 1);
        set_argb(cr, {.88, .91, .95, 1});
        cr->fill();

        static const char *labels[3] = {"Off", "Auto", "On"};
        const double mx = root->mouse_current_x;
        const double my = root->mouse_current_y;
        for (int i = 0; i < 3; ++i) {
            const double sx = pill_x + i * seg_w;
            const bool active = (i == active_idx);
            const bool hovered = c->state.mouse_hovering && mx >= sx && mx < sx + seg_w && my >= pill_y && my <= pill_y + pill_h;
            if (active || hovered) {
                const double pad = 2 * dpi;
                drawRoundedRect(cr, sx + pad, pill_y + pad, seg_w - pad * 2, pill_h - pad * 2, 6 * dpi, 1);
                if (active)
                    set_argb(cr, hovered ? RGBA(.06, .40, .78, 1) : RGBA(.08, .48, .88, 1));
                else
                    set_argb(cr, {.80, .85, .91, 1});
                cr->fill();
            }
            RGBA ink = active ? RGBA(1, 1, 1, 1) : (hovered ? RGBA(.12, .17, .24, 1) : RGBA(.34, .40, .48, 1));
            auto tb = draw_text(cr, 0, 0, labels[i], 9 * dpi, false, set->font, -1, -1, ink, false);
            draw_text(cr, sx + (seg_w - tb.w) * 0.5, pill_y + (pill_h - tb.h) * 0.5, labels[i], 9 * dpi, true, set->font, -1, -1, ink, false);
        }

        // Settings gear button jumping straight to Display -> Night Light.
        const bool gear_hovered = c->state.mouse_hovering && mx >= gear_x && mx <= gear_x + gear_sz && my >= gear_y && my <= gear_y + gear_sz;
        drawRoundedRect(cr, gear_x, gear_y, gear_sz, gear_sz, 7 * dpi, 1.0);
        set_argb(cr, {0, 0, 0, (gear_hovered && c->state.mouse_pressing) ? .14f : (gear_hovered ? .10f : .06f)});
        cr->fill();
        const std::string glyph = "\uE713";
        const auto gt = draw_text(cr, 0, 0, glyph, 11 * dpi, false, icon_font);
        draw_text(cr, gear_x + (gear_sz - gt.w) * 0.5, gear_y + (gear_sz - gt.h) * 0.5, glyph, 11 * dpi, true, icon_font, -1, -1, {0, 0, 0, .8});
    };
    make_nightlight_slider(content, [](Dock *d) { return d->battery; });
    for (bool protector : {false, true}) {
        auto control = sized_row(70);
        control->when_clicked = [protector](Container *, Container *) { request_battery_action(protector); };
        control->when_paint = [protector](Container *root, Container *c) {
            auto dock = (Dock *) root->user_data;
            auto cr = dock->battery->raw_window->drawing_context;
            auto dpi = dock->battery->raw_window->dpi;
            const auto view = battery_snapshot();
            const auto &s = view.status;
            const bool enabled = protector ? s.protector_enabled : s.battery_saver;
            const bool available = (protector ? s.protector_available : s.saver_available) && !view.pending;
            auto b = c->real_bounds;
            set_argb(cr, {.88, .91, .95, 1});
            cr->set_line_width(dpi);
            cr->move_to(b.x, b.y);
            cr->line_to(b.right(), b.y);
            cr->stroke();
            RGBA ink = available ? RGBA(.12, .17, .24, 1) : RGBA(.43, .47, .53, 1);
            battery_text(cr, b.x, b.y + 9 * dpi, protector ? "Battery protector" : "Battery saver", 11, dpi, ink, -1, true);
            std::string reason = protector ? s.protector_reason : s.saver_reason;
            if (reason.empty()) reason = "Checking power service…";
            const std::string label = enabled ? "On" : "Off";
            const auto label_bounds = draw_text(cr, 0, 0, label, 9 * dpi, false);
            double width = protector ? label_bounds.w + 16 * dpi : 42 * dpi;
            double height = protector ? label_bounds.h + 10 * dpi : 24 * dpi;
            battery_text(cr, b.x, b.y + 32 * dpi, reason, 9, dpi, {.40, .46, .54, 1}, b.w - width - 8 * dpi);
            double x = b.right() - width, y = b.y + 28 * dpi - height * .5;
            RGBA fill = enabled ? RGBA(.08, .48, .88, available ? 1 : .4) : RGBA(.81, .85, .90, available ? 1 : .5);
            if (available && c->state.mouse_hovering) fill = enabled ? RGBA(.06, .40, .78, 1) : RGBA(.72, .79, .87, 1);
            set_argb(cr, fill);
            drawRoundedRect(cr, x, y, width, height, (protector ? 6 : 12) * dpi, 1);
            cr->fill();
            if (protector) {
                battery_text(cr, x + 8 * dpi, y + 5 * dpi, label, 9, dpi,
                    enabled ? RGBA(1, 1, 1, 1) : ink);
            } else {
                set_argb(cr, {1, 1, 1, 1});
                cr->arc(x + (enabled ? 30 : 12) * dpi, y + 12 * dpi, 9 * dpi, 0, 2 * M_PI);
                cr->fill();
            }
        };
    }
    auto feedback = content->child(FILL_SPACE, FILL_SPACE);
    feedback->when_paint = [](Container *root, Container *c) {
        auto dock = (Dock *) root->user_data;
        auto s = battery_summary();
        if (s.message.empty()) return;
        battery_text(dock->battery->raw_window->drawing_context, c->real_bounds.x, c->real_bounds.y + 4 * dock->battery->raw_window->dpi,
            s.message, 8, dock->battery->raw_window->dpi,
            s.message_is_error ? RGBA(.70, .23, .16, 1) : RGBA(.40, .46, .54, 1), c->real_bounds.w);
    };
}

void battery_stop() {
    TRACY_ZONE;
    std::jthread worker;
    {
        std::lock_guard<std::mutex> lock(battery_mutex);
        battery_thread.request_stop();
        worker = std::move(battery_thread);
    }
    battery_wakeup.notify_all();
    if (worker.joinable())
        worker.join();
}
