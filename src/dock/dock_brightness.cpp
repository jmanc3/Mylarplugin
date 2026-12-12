#include "dock/dock_brightness.h"
#include "tracy_helper.h"

#include "dock/dock_internal.h"
#include "process.hpp"

#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <fcntl.h>
#include <gio/gio.h>
#include <sstream>
#include <unistd.h>

namespace fs = std::filesystem;

namespace {

enum class InternalBackend {
    Unknown,
    Sysfs,         // KDE PowerDevil-style sysfs detection + direct write / systemd-logind D-Bus / brightnessctl
    Brightnessctl, // Pure brightnessctl CLI fallback
    None,
};

struct SysfsBacklightDevice {
    std::string subsystem; // "backlight" or "leds"
    std::string name;      // e.g. "nvidia_0", "intel_backlight"
    std::string syspath;   // e.g. "/sys/class/backlight/nvidia_0"
    std::string connector; // e.g. "eDP-1" when <syspath>/device is cardN-<connector>, else empty
    int max_brightness = 0;
};

struct DdcDisplayDevice {
    std::string connector; // e.g. "DP-1", "HDMI-A-1"
    int i2c_bus = -1;
    int max_brightness = 100;
};

struct BrightnessState {
    InternalBackend internal_backend = InternalBackend::Unknown;
    std::vector<SysfsBacklightDevice> sysfs_devices;
    bool can_direct_write = false;
    bool can_logind = false;
    std::string brightnessctl_path;
    std::string ddcutil_path;

    bool ddc_probe_started = false;
    std::unordered_map<std::string, DdcDisplayDevice> ddc_devices; // keyed by DRM connector name
    std::unordered_map<std::string, float> cached_levels;          // keyed by monitor name (or "" for primary)
};

enum class ResolvedKind {
    None,
    Sysfs,
    Brightnessctl,
    Ddc,
};

struct ResolvedTarget {
    ResolvedKind kind = ResolvedKind::None;
    std::string cache_key;
    std::vector<SysfsBacklightDevice> sysfs_devices;
    bool can_direct_write = false;
    bool can_logind = false;
    std::string brightnessctl_path;
    std::string ddcutil_path;
    DdcDisplayDevice ddc;
};

std::mutex brightness_state_mutex;
BrightnessState brightness_state;

std::mutex brightness_worker_mutex;
std::condition_variable brightness_worker_cv;
std::jthread brightness_worker_thread;
std::jthread ddc_probe_thread;
std::unordered_map<std::string, float> brightness_pending_targets;

std::string trim_string(const std::string &s) {
    TRACY_ZONE;
    size_t start = 0;
    while (start < s.size() && std::isspace((unsigned char) s[start]))
        start++;
    size_t end = s.size();
    while (end > start && std::isspace((unsigned char) s[end - 1]))
        end--;
    return s.substr(start, end - start);
}

bool read_trimmed_file(const std::string &path, std::string &out) {
    TRACY_ZONE;
    std::ifstream file(path);
    if (!file.is_open())
        return false;
    std::string line;
    if (!std::getline(file, line))
        return false;
    out = trim_string(line);
    return true;
}

bool read_int_file(const std::string &path, int &out) {
    TRACY_ZONE;
    std::string text;
    if (!read_trimmed_file(path, text) || text.empty())
        return false;
    char *end = nullptr;
    long val = std::strtol(text.c_str(), &end, 10);
    if (!end || *end != '\0')
        return false;
    out = (int) val;
    return true;
}

bool contains_icase(const std::string &haystack, const char *needle) {
    TRACY_ZONE;
    std::string lower;
    lower.reserve(haystack.size());
    for (unsigned char c : haystack)
        lower.push_back((char) std::tolower(c));
    return lower.find(needle) != std::string::npos;
}

bool is_internal_connector(const std::string &name) {
    return name.starts_with("eDP-") || name.starts_with("LVDS-") || name.starts_with("DSI-");
}

// Strips "card<digits>-" from a DRM connector name like "card0-DP-1" -> "DP-1".
std::string strip_drm_card_prefix(const std::string &raw) {
    TRACY_ZONE;
    if (!raw.starts_with("card"))
        return raw;
    size_t i = 4;
    if (i >= raw.size() || !std::isdigit((unsigned char) raw[i]))
        return raw;
    while (i < raw.size() && std::isdigit((unsigned char) raw[i]))
        i++;
    if (i < raw.size() && raw[i] == '-')
        return raw.substr(i + 1);
    return raw;
}

std::string connector_from_sysfs_device(const std::string &syspath) {
    TRACY_ZONE;
    std::error_code ec;
    fs::path dev_link = fs::path(syspath) / "device";
    if (!fs::exists(dev_link, ec))
        return {};
    fs::path target = fs::read_symlink(dev_link, ec);
    if (ec)
        return {};
    std::string base = target.filename().string();
    std::string stripped = strip_drm_card_prefix(base);
    if (stripped != base && !stripped.empty())
        return stripped;
    return {};
}

std::string find_executable_in_path(const char *name) {
    TRACY_ZONE;
    const char *path_env = std::getenv("PATH");
    if (!path_env)
        return {};
    std::string_view paths(path_env);
    size_t pos = 0;
    while (pos <= paths.size()) {
        size_t next = paths.find(':', pos);
        std::string_view dir = next == std::string_view::npos ? paths.substr(pos) : paths.substr(pos, next - pos);
        if (!dir.empty()) {
            std::string candidate = std::string(dir) + "/" + name;
            if (access(candidate.c_str(), X_OK) == 0)
                return candidate;
        }
        if (next == std::string_view::npos)
            break;
        pos = next + 1;
    }
    return {};
}

bool run_command_capture(const std::vector<std::string> &args, std::string &stdout_out) {
    TRACY_ZONE;
    stdout_out.clear();
    TinyProcessLib::Process proc(
        args, "",
        [&stdout_out](const char *bytes, size_t n) {
            stdout_out.append(bytes, n);
        },
        [](const char *, size_t) {});
    return proc.get_exit_status() == 0;
}

bool probe_logind_session() {
    TRACY_ZONE;
    GError *err = nullptr;
    GDBusConnection *conn = g_bus_get_sync(G_BUS_TYPE_SYSTEM, nullptr, &err);
    if (err) {
        g_error_free(err);
        return false;
    }
    if (!conn)
        return false;

    GVariant *res = g_dbus_connection_call_sync(
        conn,
        "org.freedesktop.login1",
        "/org/freedesktop/login1/session/auto",
        "org.freedesktop.DBus.Properties",
        "Get",
        g_variant_new("(ss)", "org.freedesktop.login1.Session", "Id"),
        G_VARIANT_TYPE("(v)"),
        G_DBUS_CALL_FLAGS_NONE,
        1000,
        nullptr,
        &err);
    g_object_unref(conn);
    if (err) {
        g_error_free(err);
        return false;
    }
    if (res) {
        g_variant_unref(res);
        return true;
    }
    return false;
}

bool logind_set_brightness(const std::string &subsystem, const std::string &device, uint32_t value) {
    TRACY_ZONE;
    GError *err = nullptr;
    GDBusConnection *conn = g_bus_get_sync(G_BUS_TYPE_SYSTEM, nullptr, &err);
    if (err) {
        g_error_free(err);
        return false;
    }
    if (!conn)
        return false;

    GVariant *res = g_dbus_connection_call_sync(
        conn,
        "org.freedesktop.login1",
        "/org/freedesktop/login1/session/auto",
        "org.freedesktop.login1.Session",
        "SetBrightness",
        g_variant_new("(ssu)", subsystem.c_str(), device.c_str(), value),
        nullptr,
        G_DBUS_CALL_FLAGS_NONE,
        2000,
        nullptr,
        &err);
    g_object_unref(conn);
    if (err) {
        g_error_free(err);
        return false;
    }
    if (res)
        g_variant_unref(res);
    return true;
}

bool direct_write_sysfs(const std::string &syspath, int value) {
    TRACY_ZONE;
    std::string path = syspath + "/brightness";
    int fd = open(path.c_str(), O_WRONLY | O_CLOEXEC);
    if (fd < 0)
        return false;
    std::string text = std::to_string(value);
    ssize_t written = write(fd, text.data(), text.size());
    int close_rc = close(fd);
    return written == (ssize_t) text.size() && close_rc == 0;
}

// Mirrors KDE PowerDevil's BacklightHelper::getBacklightTypeDevices() priority:
// 1. /sys/class/leds/*lcd* or *wled*
// 2. /sys/class/backlight/* (reverse-sorted so acpi_video1 > acpi_video0),
//    prioritized by type: firmware > platform > raw (with device/enabled == "enabled") > raw.
std::vector<SysfsBacklightDevice> discover_kde_sysfs_devices() {
    TRACY_ZONE;
    std::vector<SysfsBacklightDevice> candidates;
    std::error_code ec;

    // 1. Check /sys/class/leds/ for *lcd* or *wled*
    const std::string leds_root = "/sys/class/leds";
    if (fs::is_directory(leds_root, ec)) {
        std::vector<std::string> led_names;
        for (const auto &entry : fs::directory_iterator(leds_root, ec)) {
            std::string name = entry.path().filename().string();
            if (contains_icase(name, "lcd") || contains_icase(name, "wled")) {
                led_names.push_back(name);
            }
        }
        std::sort(led_names.begin(), led_names.end());
        for (const auto &name : led_names) {
            std::string syspath = leds_root + "/" + name;
            int max_b = 0;
            int cur_b = 0;
            if (read_int_file(syspath + "/max_brightness", max_b) && max_b > 0 &&
                read_int_file(syspath + "/brightness", cur_b)) {
                candidates.push_back({"leds", name, syspath, connector_from_sysfs_device(syspath), max_b});
            }
        }
        if (!candidates.empty())
            return candidates;
    }

    // 2. Check /sys/class/backlight/
    const std::string bl_root = "/sys/class/backlight";
    if (!fs::is_directory(bl_root, ec))
        return {};

    std::vector<std::string> bl_names;
    for (const auto &entry : fs::directory_iterator(bl_root, ec)) {
        bl_names.push_back(entry.path().filename().string());
    }
    // Reverse alphabetical order: prioritizes acpi_video1 over acpi_video0 (matches KDE).
    std::sort(bl_names.begin(), bl_names.end(), std::greater<std::string>());

    std::vector<std::string> firmware, platform, raw_enabled, raw_all;
    for (const auto &name : bl_names) {
        std::string syspath = bl_root + "/" + name;
        std::string type;
        if (!read_trimmed_file(syspath + "/type", type))
            continue;
        if (type == "firmware") {
            firmware.push_back(name);
        } else if (type == "platform") {
            platform.push_back(name);
        } else if (type == "raw") {
            raw_all.push_back(name);
            std::string enabled;
            if (read_trimmed_file(syspath + "/device/enabled", enabled) && enabled == "enabled") {
                raw_enabled.push_back(name);
            }
        }
    }

    const std::vector<std::string> *chosen = nullptr;
    if (!firmware.empty())
        chosen = &firmware;
    else if (!platform.empty())
        chosen = &platform;
    else if (!raw_enabled.empty())
        chosen = &raw_enabled;
    else if (!raw_all.empty())
        chosen = &raw_all;

    if (!chosen)
        return {};

    for (const auto &name : *chosen) {
        std::string syspath = bl_root + "/" + name;
        int max_b = 0;
        int cur_b = 0;
        bool readable = read_int_file(syspath + "/brightness", cur_b) ||
                        read_int_file(syspath + "/actual_brightness", cur_b);
        if (read_int_file(syspath + "/max_brightness", max_b) && max_b > 0 && readable) {
            candidates.push_back({"backlight", name, syspath, connector_from_sysfs_device(syspath), max_b});
        }
    }
    return candidates;
}

bool parse_ddc_vcp_terse(const std::string &out, int &cur_out, int &max_out) {
    TRACY_ZONE;
    // Format: "VCP 10 C <cur> <max>"
    std::istringstream iss(out);
    std::string tag, code, type;
    int cur = -1, max_v = -1;
    if (!(iss >> tag >> code >> type >> cur >> max_v))
        return false;
    if (tag != "VCP" || type != "C" || cur < 0 || max_v <= 0)
        return false;
    cur_out = cur;
    max_out = max_v;
    return true;
}

void probe_ddc_monitors_bg(const std::string &ddcutil_path, std::stop_token st) {
    TRACY_ZONE;
    if (ddcutil_path.empty() || st.stop_requested())
        return;

    std::string out;
    if (!run_command_capture({ddcutil_path, "detect", "--brief"}, out) || st.stop_requested())
        return;

    struct RawCandidate {
        std::string connector;
        int bus = -1;
    };
    std::vector<RawCandidate> found;

    bool in_valid = false;
    RawCandidate current;
    auto flush_current = [&]() {
        if (in_valid && current.bus >= 0 && !current.connector.empty() && !is_internal_connector(current.connector)) {
            found.push_back(current);
        }
        current = {};
    };

    std::istringstream iss(out);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && !std::isspace((unsigned char) line[0])) {
            flush_current();
            in_valid = line.starts_with("Display ");
            continue;
        }
        if (!in_valid)
            continue;
        std::string trimmed = trim_string(line);
        if (trimmed.starts_with("I2C bus:")) {
            std::string val = trim_string(trimmed.substr(8));
            const std::string prefix = "/dev/i2c-";
            if (val.starts_with(prefix)) {
                current.bus = std::atoi(val.substr(prefix.size()).c_str());
            }
        } else if (trimmed.starts_with("DRM connector:")) {
            std::string val = trim_string(trimmed.substr(14));
            current.connector = strip_drm_card_prefix(val);
        }
    }
    flush_current();

    if (found.empty() || st.stop_requested())
        return;

    std::unordered_map<std::string, DdcDisplayDevice> verified;
    std::unordered_map<std::string, float> levels;
    for (const auto &cand : found) {
        if (st.stop_requested())
            return;
        std::string vcp_out;
        if (!run_command_capture({ddcutil_path, "--bus", std::to_string(cand.bus), "--terse", "getvcp", "10"}, vcp_out))
            continue;
        int cur = 0, max_v = 0;
        if (!parse_ddc_vcp_terse(vcp_out, cur, max_v))
            continue;
        verified[cand.connector] = DdcDisplayDevice{cand.connector, cand.bus, max_v};
        levels[cand.connector] = std::clamp(((float) cur / (float) max_v) * 100.0f, 0.0f, 100.0f);
    }

    if (verified.empty() || st.stop_requested())
        return;

    {
        std::lock_guard<std::mutex> lock(brightness_state_mutex);
        brightness_state.ddc_devices = std::move(verified);
        for (const auto &[mon, pct] : levels) {
            brightness_state.cached_levels[mon] = pct;
        }
    }

    main_thread(dock::redraw);
    dock::change_in_battery();
}

void ensure_internal_detected_locked() {
    TRACY_ZONE;
    if (brightness_state.internal_backend != InternalBackend::Unknown)
        return;

    brightness_state.brightnessctl_path = find_executable_in_path("brightnessctl");
    brightness_state.ddcutil_path = find_executable_in_path("ddcutil");
    brightness_state.sysfs_devices = discover_kde_sysfs_devices();

    if (!brightness_state.sysfs_devices.empty()) {
        const auto &first = brightness_state.sysfs_devices.front();
        brightness_state.can_direct_write = access((first.syspath + "/brightness").c_str(), W_OK) == 0;
        brightness_state.can_logind = brightness_state.can_direct_write ? false : probe_logind_session();
        if (brightness_state.can_direct_write || brightness_state.can_logind ||
            !brightness_state.brightnessctl_path.empty()) {
            brightness_state.internal_backend = InternalBackend::Sysfs;
            int cur = 0;
            if (read_int_file(first.syspath + "/brightness", cur) ||
                read_int_file(first.syspath + "/actual_brightness", cur)) {
                float pct = std::clamp(((float) cur / (float) first.max_brightness) * 100.0f, 0.0f, 100.0f);
                brightness_state.cached_levels[""] = pct;
                if (!first.connector.empty())
                    brightness_state.cached_levels[first.connector] = pct;
            }
            return;
        }
    }

    // Fallback: brightnessctl CLI (restricted to backlight class so keyboard LEDs are never selected).
    if (!brightness_state.brightnessctl_path.empty()) {
        std::string out;
        if (run_command_capture({brightness_state.brightnessctl_path, "-c", "backlight", "max"}, out)) {
            int max_b = std::atoi(trim_string(out).c_str());
            if (max_b > 0) {
                brightness_state.internal_backend = InternalBackend::Brightnessctl;
                return;
            }
        }
    }

    brightness_state.internal_backend = InternalBackend::None;
}

bool sysfs_matches_monitor_locked(const std::string &monitor_name, std::vector<SysfsBacklightDevice> &matched) {
    TRACY_ZONE;
    matched.clear();
    if (brightness_state.internal_backend != InternalBackend::Sysfs || brightness_state.sysfs_devices.empty())
        return false;

    if (monitor_name.empty()) {
        matched = brightness_state.sysfs_devices;
        return true;
    }

    // 1. Exact DRM connector match (e.g. /sys/class/backlight/intel_backlight/device -> card0-eDP-1).
    for (const auto &dev : brightness_state.sysfs_devices) {
        if (!dev.connector.empty() && dev.connector == monitor_name)
            matched.push_back(dev);
    }
    if (!matched.empty())
        return true;

    // 2. If the monitor is an internal panel (eDP-*, LVDS-*, DSI-*), match sysfs backlight devices
    //    that don't explicitly belong to a different connector (e.g. nvidia_0 -> PCI device).
    if (is_internal_connector(monitor_name)) {
        for (const auto &dev : brightness_state.sysfs_devices) {
            if (dev.connector.empty())
                matched.push_back(dev);
        }
        if (!matched.empty())
            return true;
    }

    return false;
}

ResolvedTarget resolve_target_locked(const std::string &monitor_name) {
    TRACY_ZONE;
    ensure_internal_detected_locked();

    ResolvedTarget t;
    t.can_direct_write = brightness_state.can_direct_write;
    t.can_logind = brightness_state.can_logind;
    t.brightnessctl_path = brightness_state.brightnessctl_path;
    t.ddcutil_path = brightness_state.ddcutil_path;

    if (sysfs_matches_monitor_locked(monitor_name, t.sysfs_devices)) {
        t.kind = ResolvedKind::Sysfs;
        t.cache_key = monitor_name;
        return t;
    }

    if (brightness_state.internal_backend == InternalBackend::Brightnessctl &&
        (monitor_name.empty() || is_internal_connector(monitor_name))) {
        t.kind = ResolvedKind::Brightnessctl;
        t.cache_key = monitor_name;
        return t;
    }

    if (!monitor_name.empty()) {
        if (auto it = brightness_state.ddc_devices.find(monitor_name); it != brightness_state.ddc_devices.end()) {
            t.kind = ResolvedKind::Ddc;
            t.cache_key = monitor_name;
            t.ddc = it->second;
            return t;
        }
    } else if (!brightness_state.ddc_devices.empty()) {
        const auto &[conn, dev] = *brightness_state.ddc_devices.begin();
        t.kind = ResolvedKind::Ddc;
        t.cache_key = conn;
        t.ddc = dev;
        return t;
    }

    return t;
}

void apply_brightness_sync(const std::string &monitor_name, float amount) {
    TRACY_ZONE;
    ResolvedTarget target;
    {
        std::lock_guard<std::mutex> lock(brightness_state_mutex);
        target = resolve_target_locked(monitor_name);
    }

    amount = std::clamp(amount, 0.0f, 100.0f);

    if (target.kind == ResolvedKind::Sysfs && !target.sysfs_devices.empty()) {
        const int first_max = std::max(1, target.sysfs_devices.front().max_brightness);
        int raw = (int) std::round((amount / 100.0) * first_max);
        // Match KDE's BacklightBrightness::knownSafeMinBrightness() = 1 for internal panels
        // so laptop screens do not turn completely off at 0%.
        const int first_min = first_max > 1 ? 1 : 0;
        raw = std::clamp(raw, first_min, first_max);

        for (const auto &dev : target.sysfs_devices) {
            const int64_t scaled = (int64_t) raw * (int64_t) dev.max_brightness / (int64_t) first_max;
            const int dev_min = dev.max_brightness > 1 ? 1 : 0;
            const int val = (int) std::clamp<int64_t>(scaled, dev_min, dev.max_brightness);

            bool ok = false;
            if (target.can_direct_write) {
                ok = direct_write_sysfs(dev.syspath, val);
            }
            if (!ok) {
                ok = logind_set_brightness(dev.subsystem, dev.name, (uint32_t) val);
            }
            if (!ok && !target.brightnessctl_path.empty()) {
                std::string dummy;
                run_command_capture({
                    target.brightnessctl_path,
                    "-c", dev.subsystem,
                    "-d", dev.name,
                    "set", std::to_string(val),
                }, dummy);
            }
        }
        return;
    }

    if (target.kind == ResolvedKind::Brightnessctl && !target.brightnessctl_path.empty()) {
        std::string dummy;
        run_command_capture({
            target.brightnessctl_path,
            "-c", "backlight",
            "-n1",
            "set", std::to_string((int) std::round(amount)) + "%",
        }, dummy);
        return;
    }

    if (target.kind == ResolvedKind::Ddc && !target.ddcutil_path.empty() && target.ddc.i2c_bus >= 0) {
        // External monitors are safe down to 0 (matches KDE's DDCutilDisplay::knownSafeMinBrightness()).
        int val = std::clamp((int) std::round((amount / 100.0) * target.ddc.max_brightness), 0, target.ddc.max_brightness);
        std::string dummy;
        run_command_capture({
            target.ddcutil_path,
            "--bus", std::to_string(target.ddc.i2c_bus),
            "setvcp", "10", std::to_string(val),
        }, dummy);
    }
}

void ensure_worker_running_locked() {
    TRACY_ZONE;
    if (brightness_worker_thread.joinable())
        return;
    brightness_worker_thread = std::jthread([](std::stop_token st) {
        while (!st.stop_requested()) {
            {
                std::unique_lock<std::mutex> lock(brightness_worker_mutex);
                brightness_worker_cv.wait(lock, [&]() {
                    return st.stop_requested() || !brightness_pending_targets.empty();
                });
                if (st.stop_requested())
                    break;
            }

            // Pick a coalesce delay based on what kind of target is pending.
            int delay_ms = 16;
            {
                std::lock_guard<std::mutex> wlock(brightness_worker_mutex);
                std::lock_guard<std::mutex> slock(brightness_state_mutex);
                for (const auto &[mon, _] : brightness_pending_targets) {
                    auto t = resolve_target_locked(mon);
                    if (t.kind == ResolvedKind::Ddc) {
                        delay_ms = std::max(delay_ms, 250);
                    } else if (t.kind == ResolvedKind::Brightnessctl) {
                        delay_ms = std::max(delay_ms, 100);
                    }
                }
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms));
            if (st.stop_requested())
                break;

            std::unordered_map<std::string, float> batch;
            {
                std::lock_guard<std::mutex> lock(brightness_worker_mutex);
                batch.swap(brightness_pending_targets);
            }

            for (const auto &[mon, pct] : batch) {
                if (st.stop_requested())
                    break;
                apply_brightness_sync(mon, pct);
            }

            if (!st.stop_requested()) {
                main_thread(dock::redraw);
                dock::change_in_battery();
            }
        }
    });
}

} // namespace

void brightness_probe_async() {
    TRACY_ZONE;
    std::string ddcutil_path;
    {
        std::lock_guard<std::mutex> lock(brightness_state_mutex);
        ensure_internal_detected_locked();
        if (brightness_state.ddc_probe_started || brightness_state.ddcutil_path.empty())
            return;
        brightness_state.ddc_probe_started = true;
        ddcutil_path = brightness_state.ddcutil_path;
    }

    std::lock_guard<std::mutex> wlock(brightness_worker_mutex);
    if (!ddc_probe_thread.joinable()) {
        ddc_probe_thread = std::jthread([ddcutil_path](std::stop_token st) {
            probe_ddc_monitors_bg(ddcutil_path, st);
        });
    }
}

bool brightness_supported(const std::string &monitor_name) {
    std::lock_guard<std::mutex> lock(brightness_state_mutex);
    return resolve_target_locked(monitor_name).kind != ResolvedKind::None;
}

bool brightness_is_external(const std::string &monitor_name) {
    std::lock_guard<std::mutex> lock(brightness_state_mutex);
    return resolve_target_locked(monitor_name).kind == ResolvedKind::Ddc;
}

float cached_brightness(const std::string &monitor_name) {
    TRACY_ZONE;
    std::lock_guard<std::mutex> lock(brightness_state_mutex);
    ensure_internal_detected_locked();
    if (auto it = brightness_state.cached_levels.find(monitor_name); it != brightness_state.cached_levels.end())
        return it->second;
    if (auto it = brightness_state.cached_levels.find(""); it != brightness_state.cached_levels.end())
        return it->second;
    return 100.0f;
}

float get_brightness(const std::string &monitor_name) {
    TRACY_ZONE;
    ResolvedTarget target;
    {
        std::lock_guard<std::mutex> lock(brightness_state_mutex);
        target = resolve_target_locked(monitor_name);
    }

    float pct = cached_brightness(monitor_name);
    bool updated = false;

    if (target.kind == ResolvedKind::Sysfs && !target.sysfs_devices.empty()) {
        const auto &first = target.sysfs_devices.front();
        int cur = 0;
        if ((read_int_file(first.syspath + "/brightness", cur) ||
             read_int_file(first.syspath + "/actual_brightness", cur)) &&
            first.max_brightness > 0) {
            pct = std::clamp(((float) cur / (float) first.max_brightness) * 100.0f, 0.0f, 100.0f);
            updated = true;
        }
    } else if (target.kind == ResolvedKind::Brightnessctl && !target.brightnessctl_path.empty()) {
        std::string max_out, cur_out;
        if (run_command_capture({target.brightnessctl_path, "-c", "backlight", "max"}, max_out) &&
            run_command_capture({target.brightnessctl_path, "-c", "backlight", "get"}, cur_out)) {
            int max_b = std::atoi(trim_string(max_out).c_str());
            int cur_b = std::atoi(trim_string(cur_out).c_str());
            if (max_b > 0) {
                pct = std::clamp(((float) cur_b / (float) max_b) * 100.0f, 0.0f, 100.0f);
                updated = true;
            }
        }
    } else if (target.kind == ResolvedKind::Ddc && !target.ddcutil_path.empty() && target.ddc.i2c_bus >= 0) {
        std::string vcp_out;
        int cur = 0, max_v = 0;
        if (run_command_capture({target.ddcutil_path, "--bus", std::to_string(target.ddc.i2c_bus), "--terse", "getvcp", "10"}, vcp_out) &&
            parse_ddc_vcp_terse(vcp_out, cur, max_v)) {
            pct = std::clamp(((float) cur / (float) max_v) * 100.0f, 0.0f, 100.0f);
            updated = true;
        }
    }

    if (updated) {
        std::lock_guard<std::mutex> lock(brightness_state_mutex);
        brightness_state.cached_levels[target.cache_key] = pct;
        if (target.kind == ResolvedKind::Sysfs || target.kind == ResolvedKind::Brightnessctl) {
            brightness_state.cached_levels[""] = pct;
        }
    }
    return pct;
}

void set_brightness(const std::string &monitor_name, float amount) {
    TRACY_ZONE;
    if (!brightness_supported(monitor_name))
        return;
    amount = std::clamp(amount, 0.0f, 100.0f);

    std::string key;
    {
        std::lock_guard<std::mutex> lock(brightness_state_mutex);
        auto t = resolve_target_locked(monitor_name);
        if (t.kind == ResolvedKind::None)
            return;
        key = t.cache_key;
        brightness_state.cached_levels[key] = amount;
        if (t.kind == ResolvedKind::Sysfs || t.kind == ResolvedKind::Brightnessctl) {
            brightness_state.cached_levels[""] = amount;
        }
    }

    {
        std::lock_guard<std::mutex> lock(brightness_worker_mutex);
        ensure_worker_running_locked();
        brightness_pending_targets[key] = amount;
    }
    brightness_worker_cv.notify_one();
}

void set_brightness(float amount) {
    set_brightness({}, amount);
}

void adjust_brightness(float delta_percent, const std::string &monitor_name) {
    TRACY_ZONE;
    if (!monitor_name.empty() && brightness_supported(monitor_name)) {
        float current = get_brightness(monitor_name);
        set_brightness(monitor_name, std::clamp(std::round(current + delta_percent), 0.0f, 100.0f));
        return;
    }

    // Fallback (e.g. cursor is on a monitor without brightness support): adjust all supported displays.
    std::vector<std::string> targets;
    {
        std::lock_guard<std::mutex> lock(brightness_state_mutex);
        ensure_internal_detected_locked();
        if (brightness_state.internal_backend == InternalBackend::Sysfs ||
            brightness_state.internal_backend == InternalBackend::Brightnessctl) {
            targets.push_back("");
        }
        for (const auto &[conn, _] : brightness_state.ddc_devices) {
            targets.push_back(conn);
        }
    }
    for (const auto &mon : targets) {
        float current = get_brightness(mon);
        set_brightness(mon, std::clamp(std::round(current + delta_percent), 0.0f, 100.0f));
    }
}

void brightness_stop() {
    TRACY_ZONE;
    std::jthread worker;
    std::jthread probe;
    {
        std::lock_guard<std::mutex> lock(brightness_worker_mutex);
        brightness_worker_thread.request_stop();
        ddc_probe_thread.request_stop();
        brightness_pending_targets.clear();
        worker = std::move(brightness_worker_thread);
        probe = std::move(ddc_probe_thread);
    }
    brightness_worker_cv.notify_all();
    if (worker.joinable())
        worker.join();
    if (probe.joinable())
        probe.join();
}

struct BrightnessSliderInfo : UserData {
    float amount = 0;
    std::string monitor_name;
};

void fill_brightness_container(Dock *dock) {
    TRACY_ZONE;
    dock->brightness->root->when_paint = [](Container *root, Container *c) {
        auto dock = (Dock *) root->user_data;
        auto cr = dock->brightness->raw_window->drawing_context;
        paint_popup_background(cr, c->real_bounds, dock->brightness->raw_window->dpi);
    };
    auto parent = dock->brightness->root->child(::vbox, FILL_SPACE, FILL_SPACE);
    parent->pre_layout = [](Container *root, Container *c, const Bounds &b) {
        auto dock = (Dock *) root->user_data;
        auto s = dock->brightness->raw_window->dpi;
        c->wanted_pad = Bounds(8 * s, 8 * s, 8 * s, 8 * s);
    };

    auto slider = make_self_sizing_slider(parent, [](Container *c) {
        return "\uE706";
    }, [](Container *c) {
        auto slider = c->parent;
        auto slider_info = (BrightnessSliderInfo *) slider->user_data;
        return std::to_string((int) std::round(slider_info->amount * 100));
    }, [](Container *c, float amount) {
        auto slider = c->parent;
        auto slider_info = (BrightnessSliderInfo *) slider->user_data;
        slider_info->amount = std::max(0.0f, std::min(1.0f, amount));
        set_brightness(slider_info->monitor_name, std::round(slider_info->amount * 100.0f));
    }, [](Container *c) {
        auto slider = c->parent;
        auto slider_info = (BrightnessSliderInfo *) slider->user_data;
        return slider_info->amount;
    },
    [](Dock *d) { return d->brightness; });
    auto slider_info = new BrightnessSliderInfo;
    slider_info->monitor_name = dock->creation_settings.monitor_name;
    slider_info->amount = cached_brightness(slider_info->monitor_name) / 100.0f;
    slider->user_data = slider_info;
}
