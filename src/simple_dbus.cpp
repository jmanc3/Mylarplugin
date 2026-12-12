//#include "main.h"
//
// Created by jmanc3 on 5/28/21.
//

#include "simple_dbus.h"
#include "tracy_helper.h"
#include "first.h"
#include "hypriso.h"
#include "container.h"
//#include "application.h"
//#include "main.h"
//#include "notifications.h"
//#include "taskbar.h"
//#include "bluetooth_menu.h"
//#include "root.h"
//#include "audio.h"
//#include "settings_menu.h"
//#include "wifi_backend.h"
#include "dbus_helper.h"
#include "dock/dock.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <gio/gio.h>
#include <memory>
#include <cstdint>
#include <cstdlib>
#include <dbus/dbus.h>
#include <wayland-server-core.h>
#include <defer.h>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <string_view>
#include <thread>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cerrno>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#ifdef TRACY_ENABLE

#include "tracy/Tracy.hpp"

#endif

#define guint32 uint32_t


DBusConnection *dbus_connection_session = nullptr;
DBusConnection *dbus_connection_system = nullptr;

std::vector<std::string> running_dbus_services;
std::vector<std::string> status_notifier_items;
std::vector<std::string> status_notifier_hosts;
std::vector<BluetoothInterface *> bluetooth_interfaces;
bool bluetooth_running = false;

bool registered_object_path = false;
bool registered_bluetooth_agent = false;
bool registered_with_bluez = false;

/*************************************************
 *
 * Watch running services.
 * Watch for the ownership of "names" changing.
 * Watch for losing or acquiring of "names".
 *
 *************************************************/

static double max_kde_brightness = 0;
static bool gnome_brightness_running = false;

bool network_manager_running = false;
bool binded_network_manager = false;

static bool registered_network_manager_filter = false;
static bool registered_upower_filter = false;
static std::vector<DBusPendingCall *> pending_calls;


static std::string decodeAddressValue(std::string_view value) {
    TRACY_ZONE;
    std::string decoded;
    decoded.reserve(value.size());
    for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '%' && i + 2 < value.size()) {
            char hex[3] = {value[i + 1], value[i + 2], '\0'};
            char* end = nullptr;
            const auto byte = std::strtol(hex, &end, 16);
            if (end && *end == '\0') {
                decoded.push_back(static_cast<char>(byte));
                i += 2;
                continue;
            }
        }
        decoded.push_back(value[i]);
    }
    return decoded;
}

static bool unixBusAddressReachable(std::string_view address) {
    TRACY_ZONE;
    constexpr int CONNECT_TIMEOUT_MS = 100;
    size_t alternativeStart = 0;
    while (alternativeStart < address.size()) {
        const auto alternativeEnd = address.find(';', alternativeStart);
        const auto alternative = address.substr(alternativeStart, alternativeEnd == std::string_view::npos ? address.size() - alternativeStart : alternativeEnd - alternativeStart);
        alternativeStart = alternativeEnd == std::string_view::npos ? address.size() : alternativeEnd + 1;
        if (!alternative.starts_with("unix:"))
            continue;

        std::string path;
        bool abstract = false;
        size_t fieldStart = 5;
        while (fieldStart < alternative.size()) {
            const auto fieldEnd = alternative.find(',', fieldStart);
            const auto field = alternative.substr(fieldStart, fieldEnd == std::string_view::npos ? alternative.size() - fieldStart : fieldEnd - fieldStart);
            if (field.starts_with("path="))
                path = decodeAddressValue(field.substr(5));
            else if (field.starts_with("abstract=")) {
                path = decodeAddressValue(field.substr(9));
                abstract = true;
            }
            fieldStart = fieldEnd == std::string_view::npos ? alternative.size() : fieldEnd + 1;
        }
        if (path.empty() || path.size() >= sizeof(sockaddr_un{}.sun_path))
            continue;

        const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
        if (fd < 0)
            continue;
        sockaddr_un socketAddress{};
        socketAddress.sun_family = AF_UNIX;
        socklen_t addressLength = sizeof(socketAddress);
        if (abstract) {
            socketAddress.sun_path[0] = '\0';
            std::memcpy(socketAddress.sun_path + 1, path.data(), path.size());
            addressLength = static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + 1 + path.size());
        } else {
            std::memcpy(socketAddress.sun_path, path.c_str(), path.size() + 1);
        }

        int result = connect(fd, reinterpret_cast<sockaddr*>(&socketAddress), addressLength);
        if (result < 0 && errno == EINPROGRESS) {
            pollfd pfd{fd, POLLOUT, 0};
            result = poll(&pfd, 1, CONNECT_TIMEOUT_MS);
            if (result > 0) {
                int error = 0;
                socklen_t errorLength = sizeof(error);
                result = getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &errorLength);
                if (result == 0 && error != 0) {
                    errno = error;
                    result = -1;
                }
            } else
                result = -1;
        }
        close(fd);
        if (result == 0)
            return true;
    }
    return false;
}

static bool busAddressReachable(DBusBusType type) {
    TRACY_ZONE;
    const char* address = std::getenv(type == DBUS_BUS_SESSION ? "DBUS_SESSION_BUS_ADDRESS" : "DBUS_SYSTEM_BUS_ADDRESS");
    if (!address || !*address) {
        if (type == DBUS_BUS_SESSION)
            return false; // Avoid libdbus autolaunch on the compositor thread.
        address = "unix:path=/run/dbus/system_bus_socket";
    }
    if (std::string_view(address).find("autolaunch:") != std::string_view::npos)
        return false;
    return unixBusAddressReachable(address);
}

static DBusHandlerResult network_manager_device_signal_filter(DBusConnection *, DBusMessage *, void *);
static DBusHandlerResult upower_device_signal_filter(DBusConnection *, DBusMessage *, void *);

// Keep a reference until completion so unload can cancel every plugin callback.
// Like dispatch, this list is only accessed on the compositor main thread.
static dbus_bool_t send_with_tracked_reply(DBusConnection *connection, DBusMessage *message,
                                          DBusPendingCall **pending, int timeout) {
    TRACY_ZONE;
    if (!connection || !dbus_connection_send_with_reply(connection, message, pending, timeout) || !*pending)
        return FALSE;
    pending_calls.push_back(dbus_pending_call_ref(*pending));
    return TRUE;
}

static void release_completed_calls() {
    TRACY_ZONE;
    std::erase_if(pending_calls, [](DBusPendingCall *pending) {
        if (!dbus_pending_call_get_completed(pending)) return false;
        dbus_pending_call_unref(pending);
        return true;
    });
}

static void cancel_pending_calls() {
    TRACY_ZONE;
    auto calls = std::move(pending_calls);
    pending_calls.clear();
    for (auto pending : calls) {
        dbus_pending_call_cancel(pending);
        dbus_pending_call_unref(pending);
    }
}

void network_manager_service_started();

void network_manager_service_ended();

void nm_timeout_reload();

void StatusNotifierItemRegistered(const std::string &service);

void StatusNotifierItemUnregistered(const std::string &service);

void StatusNotifierHostRegistered();

static std::vector<NotificationInfo *> notifications;

void bluetooth_service_ended() {
    TRACY_ZONE;
    main_thread([]() {
        if (!dbus_connection_system) return;
        bluetooth_running = false;
        // The old daemon has already dropped our registration.
        registered_with_bluez = false;
        unregister_agent_if_needed();
        dock::change_in_bluetooth();
    });
}

void bluetooth_service_started() {
    TRACY_ZONE;
    main_thread([]() {
        if (!dbus_connection_system || bluetooth_running) return;
        bluetooth_running = true;
        register_agent_if_needed();
        update_devices();
        dock::change_in_bluetooth();
    });
}

void battery_display_device_state_changed() {
    //dock::change_in_battery();
}

void close_notification(int result) {
    dock::close_notification((uint32_t) result);
}

void meta_pressed(int) {

}

void start_run_window() {

}

void show_notification(NotificationInfo *n) {
    if (!n)
        return;
    dock::show_notification(*n);
}

void (*on_bluetooth_request)(BluetoothRequest *) = nullptr;

void bluetooth_wants_response_from_user(BluetoothRequest *br) {
    TRACY_ZONE;
    if (on_bluetooth_request) {
        on_bluetooth_request(br);
        return;
    }
    if (br->message) {
        auto reply = br->type == "Cancelled" ? dbus_message_new_method_return(br->message) :
            dbus_message_new_error(br->message, "org.bluez.Error.Canceled", "Bluetooth menu is closed");
        dbus_connection_send(br->connection, reply, nullptr);
        dbus_message_unref(reply);
    }
    delete br;
}

static bool audio_running = false;

Msg sys_method_call(std::string bus, std::string path, std::string iface, std::string method) {
    return method_call(dbus_connection_system, bus, path, iface, method);
}

Msg sess_method_call(std::string bus, std::string path, std::string iface, std::string method) {
    return method_call(dbus_connection_session, bus, path, iface, method);
}

void remove_service(const std::string &service) {
    TRACY_ZONE;
    for (int x = 0; x < (int) status_notifier_items.size(); x++) {
        if (status_notifier_items[x] == service) {
            StatusNotifierItemUnregistered(service);
            status_notifier_items.erase(status_notifier_items.begin() + x);
        }
    }
    for (int i = 0; i < (int) status_notifier_hosts.size(); i++) {
        if (status_notifier_hosts[i] == service) {
            status_notifier_hosts.erase(status_notifier_hosts.begin() + i);
        }
    }
    for (int i = 0; i < (int) running_dbus_services.size(); i++) {
        if (running_dbus_services[i] == service) {
            if (running_dbus_services[i] == "local.org_kde_powerdevil")
                max_kde_brightness = 0;
            if (running_dbus_services[i] == "org.gnome.SettingsDaemon.Power")
                gnome_brightness_running = false;
            if (running_dbus_services[i] == "org.freedesktop.NetworkManager") {
                network_manager_running = false;
                network_manager_service_ended();
            }
            if (running_dbus_services[i] == "org.bluez") {
                bluetooth_service_ended();
            }
            if (running_dbus_services[i] == "org.freedesktop.UPower")
                upower_service_ended();
            
            running_dbus_services.erase(running_dbus_services.begin() + i);
            return;
        }
    }
}

DBusHandlerResult handle_message_cb(DBusConnection *connection, DBusMessage *message, void *userdata);

void create_status_notifier_watcher();

void create_status_notifier_host();

static bool dbus_kde_max_brightness();

void parse_and_add_or_update_interface(DBusMessageIter iter2);
static bool bluetooth_parse_properties(BluetoothInterface *interface, DBusMessageIter properties);

static DBusHandlerResult signal_handler(DBusConnection *dbus_connection,
                                        DBusMessage *message, void *user_data) {
    TRACY_ZONE;
    if (dbus_message_is_signal(message, "org.freedesktop.DBus",
                               "NameOwnerChanged")) {
        const char *name;
        const char *old_owner;
        const char *new_owner;
        
        if (!dbus_message_get_args(message, NULL,
                                   DBUS_TYPE_STRING, &name,
                                   DBUS_TYPE_STRING, &old_owner,
                                   DBUS_TYPE_STRING, &new_owner,
                                   DBUS_TYPE_INVALID)) {
            fprintf(stderr, "Error getting OwnerChanged args");
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        }
        
        if (std::string(name) == "org.bluez") {
            if (dbus_connection == dbus_connection_system) {
                if (*old_owner) bluetooth_service_ended();
                if (*new_owner) bluetooth_service_started();
                std::erase(running_dbus_services, std::string(name));
                if (*new_owner) running_dbus_services.emplace_back(name);
            }
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        }

        if (strcmp(old_owner, "") == 0) {
            running_dbus_services.emplace_back(name);
            if (std::string(name) == "local.org_kde_powerdevil")
                dbus_kde_max_brightness();
            if (std::string(name) == "org.gnome.SettingsDaemon.Power")
                gnome_brightness_running = true;
            if (std::string(name) == "org.freedesktop.NetworkManager") {
                network_manager_running = true;
                network_manager_service_started();
            }
            if (std::string(name) == "org.freedesktop.UPower")
                upower_service_started();
        } else if (strcmp(new_owner, "") == 0) {
            remove_service(name);
        }
        // TODO: do I have to free "name" and others???
        
        // Other filters (e.g. the systray, which drops items whose owner left) need this signal too.
        return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    } else if (dbus_message_is_signal(message, "org.freedesktop.DBus",
                                      "NameAcquired")) {
        const char *name;
        if (!dbus_message_get_args(message, NULL,
                                   DBUS_TYPE_STRING, &name,
                                   DBUS_TYPE_INVALID)) {
            fprintf(stderr, "Error getting NameAcquired args");
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        }
    
        if (std::string(name) == "local.org_kde_powerdevil")
            dbus_kde_max_brightness();
        if (std::string(name) == "org.gnome.SettingsDaemon.Power")
            gnome_brightness_running = true;
        if (std::string(name) == "org.freedesktop.NetworkManager") {
            network_manager_running = true;
            network_manager_service_started();
        }
        if (dbus_connection == dbus_connection_system && std::string(name) == "org.bluez") {
            bluetooth_service_started();
        }
        if (std::string(name) == "org.freedesktop.UPower")
            upower_service_started();
    
        if (std::string(name) == "org.freedesktop.Notifications" && !registered_object_path) {
            static const DBusObjectPathVTable vtable = {
                    .message_function = handle_message_cb,
            };
            if (!dbus_connection_register_object_path(dbus_connection, "/org/freedesktop/Notifications", &vtable,
                                                      nullptr)) {
                fprintf(stdout, "%s\n",
                        "Error registering object path /org/freedesktop/Notifications on NameAcquired signal");
            } else {
                registered_object_path = true;
            }
        }
        
        return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_signal(message, "org.freedesktop.DBus",
                                      "NameLost")) {
        const char *name;
        if (!dbus_message_get_args(message, NULL,
                                   DBUS_TYPE_STRING, &name,
                                   DBUS_TYPE_INVALID)) {
            fprintf(stderr, "Error getting NameLost args");
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        }
        
        if (std::string(name) == "org.freedesktop.Notifications" && registered_object_path) {
            if (!dbus_connection_unregister_object_path(dbus_connection, "/org/freedesktop/Notifications")) {
                fprintf(stdout, "%s\n", "Error unregistering object path /org/freedesktop/Notifications after losing name");
            } else {
                registered_object_path = false;
            }
        }
        
        return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_signal(message, "org.freedesktop.DBus.ObjectManager", "InterfacesAdded")) {
        // bluetooth or network manager has this signal
        DBusMessageIter args;
        dbus_message_iter_init(message, &args);
        std::string mm;
        if (dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_OBJECT_PATH) {
            char *object_path;
            dbus_message_iter_get_basic(&args, &object_path);
            mm = object_path;
        }
        
        if (mm.find("/org/freedesktop/NetworkManager") != std::string::npos) {
            auto any = parse_iter_message(message);
            if (std::any_cast<std::string>(&any)) {
                nm_timeout_reload();
            }
        } else if (mm.find("/org/bluez") != std::string::npos) {
            DBusMessageIter args;
            dbus_message_iter_init(message, &args);
            parse_and_add_or_update_interface(args);
            if (on_any_bluetooth_property_changed) {
                on_any_bluetooth_property_changed();
            }
        }
    
        return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_signal(message, "org.freedesktop.DBus.ObjectManager", "InterfacesRemoved")) {
        DBusMessageIter args;
        dbus_message_iter_init(message, &args);
        std::string mm;
        if (dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_OBJECT_PATH) {
            char *object_path;
            dbus_message_iter_get_basic(&args, &object_path);
            mm = object_path;
        }
        if (mm.find("/org/freedesktop/NetworkManager") != std::string::npos) {
            auto any = parse_iter_message(message);
            if (std::any_cast<std::string>(&any)) {
                nm_timeout_reload();
            }
        } else if (mm.find("/org/bluez") != std::string::npos) {
            if (dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_OBJECT_PATH) {
                char *object_path;
                dbus_message_iter_get_basic(&args, &object_path);
                
                bool remove_object = false;
                DBusMessageIter removed;
                dbus_message_iter_next(&args);
                if (dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_ARRAY) {
                    dbus_message_iter_recurse(&args, &removed);
                    while (dbus_message_iter_get_arg_type(&removed) == DBUS_TYPE_STRING) {
                        const char *name;
                        dbus_message_iter_get_basic(&removed, &name);
                        remove_object |= std::string(name) == "org.bluez.Device1" || std::string(name) == "org.bluez.Adapter1";
                        if (std::string(name) == "org.bluez.Battery1")
                            for (auto interface : bluetooth_interfaces)
                                if (interface->object_path == object_path && interface->type == BluetoothInterfaceType::Device)
                                    static_cast<Device *>(interface)->percentage.clear();
                        dbus_message_iter_next(&removed);
                    }
                }
                for (int i = 0; remove_object && i < (int) bluetooth_interfaces.size(); i++) {
                    if (bluetooth_interfaces[i]->object_path == object_path) {
                        if (bluetooth_interfaces[i]->type == BluetoothInterfaceType::Device) {
                            delete (Device *) bluetooth_interfaces[i];
                        } else if (bluetooth_interfaces[i]->type == BluetoothInterfaceType::Adapter) {
                            delete (Adapter *) bluetooth_interfaces[i];
                        }
                        bluetooth_interfaces.erase(bluetooth_interfaces.begin() + i);
                        break;
                    }
                }
            }
            
            if (on_any_bluetooth_property_changed) {
                on_any_bluetooth_property_changed();
            }
        }
    
        return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_signal(message, "org.freedesktop.DBus.Properties", "PropertiesChanged")) {
        auto str = dbus_message_get_path(message);
        if (std::string(str) == "/org/freedesktop/UPower/devices/DisplayDevice") {
            battery_display_device_state_changed();
            return DBUS_HANDLER_RESULT_HANDLED;
        }
        
        if (std::string(str).find("/org/bluez/") == std::string::npos)
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        
        for (auto *interface: bluetooth_interfaces) {
            if (dbus_message_has_path(message, interface->object_path.c_str())) {
                DBusMessageIter args;
                bool changed = false;
                if (dbus_message_iter_init(message, &args) && dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_STRING) {
                    dbus_message_iter_next(&args);
                    changed = bluetooth_parse_properties(interface, args);
                }

                if (changed && on_any_bluetooth_property_changed) {
                    on_any_bluetooth_property_changed();
                }
    
                return DBUS_HANDLER_RESULT_HANDLED;
            }
        }
    }
    
    return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
}

static void dbus_reply_to_list_names_request(DBusPendingCall *call, void *data) {
    TRACY_ZONE;
    auto dbus_connection = (DBusConnection *) data;
    DBusMessage *dbus_reply = dbus_pending_call_steal_reply(call);
    if (!dbus_reply) return;
    defer(dbus_message_unref(dbus_reply));
    
    DBusError error = DBUS_ERROR_INIT;
    defer(dbus_error_free(&error));
    
    int len;
    char **args;
    if (!dbus_message_get_args(dbus_reply, &error,
                               DBUS_TYPE_ARRAY, DBUS_TYPE_STRING, &args, &len,
                               DBUS_TYPE_INVALID)) {
        fprintf(stderr, "Couldn't parse arguments of reply to list names request due to: %s\n%s\n",
                error.name, error.message);
        return;
    }
    
    // Add all the names to the running services
    //
    defer(dbus_free_string_array(args));
    for (int i = 0; i < len; ++i) {
        const char *name = args[i];
        if (std::find(running_dbus_services.begin(), running_dbus_services.end(), name) != running_dbus_services.end())
            continue;
        running_dbus_services.emplace_back(name);
        if (std::string(name) == "local.org_kde_powerdevil")
            dbus_kde_max_brightness();
        if (std::string(name) == "org.gnome.SettingsDaemon.Power")
            gnome_brightness_running = true;
        if (std::string(name) == "org.freedesktop.NetworkManager") {
            network_manager_running = true;
            network_manager_service_started();
        }
        if (dbus_connection == dbus_connection_system && std::string(name) == "org.bluez") {
            bluetooth_service_started();
        }
        if (std::string(name) == "org.freedesktop.UPower")
            upower_service_started();
    }
    
}

static void watch_dbus_services(DBusConnection *connection) {
    TRACY_ZONE;
    dbus_connection_add_filter(connection, signal_handler, nullptr, nullptr);
    for (const char *member : {"NameOwnerChanged", "NameAcquired", "NameLost"}) {
        dbus_bus_add_match(connection,
            ("type='signal',sender='org.freedesktop.DBus',interface='org.freedesktop.DBus',member='" +
                std::string(member) + "'").c_str(), nullptr);
    }
    if (connection == dbus_connection_system) {
        dbus_bus_add_match(connection,
            "type='signal',sender='org.bluez',interface='org.freedesktop.DBus.Properties',"
            "member='PropertiesChanged',path_namespace='/org/bluez'", nullptr);
        for (const char *member : {"InterfacesAdded", "InterfacesRemoved"})
            dbus_bus_add_match(connection,
                ("type='signal',sender='org.bluez',interface='org.freedesktop.DBus.ObjectManager',member='" +
                    std::string(member) + "'").c_str(), nullptr);
        dbus_bus_add_match(connection,
            "type='signal',sender='org.freedesktop.UPower',interface='org.freedesktop.DBus.Properties',"
            "member='PropertiesChanged',path='/org/freedesktop/UPower/devices/DisplayDevice'", nullptr);
    }
}

static void request_name_of_every_service_running(DBusConnection *dbus_connection) {
    TRACY_ZONE;
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.freedesktop.DBus",
                                                         "/",
                                                         "org.freedesktop.DBus",
                                                         "ListNames");
    defer(dbus_message_unref(dbus_msg));
    
    DBusPendingCall *pending = nullptr;
    defer(if (pending) dbus_pending_call_unref(pending));
    
    if (!send_with_tracked_reply(dbus_connection, dbus_msg, &pending,
                                         DBUS_TIMEOUT_USE_DEFAULT) || !pending) {
        fprintf(stderr, "Not enough memory available to create message for interface: %s\n",
                dbus_message_get_interface(dbus_msg));
        return;
    }
    
    if (!dbus_pending_call_set_notify(pending, dbus_reply_to_list_names_request, dbus_connection, nullptr)) {
        fprintf(stderr, "Not enough memory available to set notification function for interface: %s\n",
                dbus_message_get_interface(dbus_msg));
        return;
    }
}


/*************************************************
 *
 * Using DBus for what winbar wants to do
 *
 *************************************************/


static void dbus_kde_show_desktop_grid_response(DBusPendingCall *call, void *) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    DBusMessage *dbus_reply = dbus_pending_call_steal_reply(call);
    defer(dbus_message_unref(dbus_reply));
    if (::dbus_message_get_type(dbus_reply) != DBUS_MESSAGE_TYPE_METHOD_RETURN) {
        // The call didn't succeed so, do what we were going to do anyways, as long as it hasn't been too much time
    }
}

static void dbus_kde_show_desktop_response(DBusPendingCall *call, void *) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    DBusMessage *dbus_reply = dbus_pending_call_steal_reply(call);
    defer(dbus_message_unref(dbus_reply));
    if (::dbus_message_get_type(dbus_reply) != DBUS_MESSAGE_TYPE_METHOD_RETURN) {
        // The call didn't succeed so, do what we were going to do anyways, as long as it hasn't been too much time
    }
}

bool dbus_kde_show_desktop_grid() {
    TRACY_ZONE;
    if (!dbus_connection_session) return false;
    
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.kde.kglobalaccel", "/component/kwin",
                                                         "org.kde.kglobalaccel.Component",
                                                         "invokeShortcut");
    defer(dbus_message_unref(dbus_msg));
    const char *arg = "ShowDesktopGrid";
    if (!dbus_message_append_args(dbus_msg, DBUS_TYPE_STRING, &arg, DBUS_TYPE_INVALID)) {
        fprintf(stderr, "%s\n", "In \"dbus_gnome_show_overview\" couldn't append an argument to the DBus message.");
        return false;
    }
    
    DBusPendingCall *pending = nullptr;
    defer(if (pending) dbus_pending_call_unref(pending));
    
    if (!send_with_tracked_reply(dbus_connection_session, dbus_msg, &pending,
                                         DBUS_TIMEOUT_USE_DEFAULT)) {
        fprintf(stderr, "Not enough memory available to create message for interface: %s\n",
                dbus_message_get_interface(dbus_msg));
        return false;
    }
    if (!dbus_pending_call_set_notify(pending, dbus_kde_show_desktop_grid_response, nullptr, nullptr)) {
        fprintf(stderr, "Not enough memory available to set notification function for interface: %s\n",
                dbus_message_get_interface(dbus_msg));
        return false;
    }
    return true;
}

bool dbus_kde_show_desktop() {
    TRACY_ZONE;
    if (!dbus_connection_session) return false;
    
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.kde.kglobalaccel", "/component/kwin",
                                                         "org.kde.kglobalaccel.Component",
                                                         "invokeShortcut");
    defer(dbus_message_unref(dbus_msg));
    const char *arg = "Show Desktop";
    if (!dbus_message_append_args(dbus_msg, DBUS_TYPE_STRING, &arg, DBUS_TYPE_INVALID)) {
        fprintf(stderr, "%s\n", "In \"dbus_gnome_show_overview\" couldn't append an argument to the DBus message.");
        return false;
    }
    
    DBusPendingCall *pending = nullptr;
    defer(if (pending) dbus_pending_call_unref(pending));
    
    if (!send_with_tracked_reply(dbus_connection_session, dbus_msg, &pending,
                                         DBUS_TIMEOUT_USE_DEFAULT)) {
        fprintf(stderr, "Not enough memory available to create message for interface: %s\n",
                dbus_message_get_interface(dbus_msg));
        return false;
    }
    if (!dbus_pending_call_set_notify(pending, dbus_kde_show_desktop_response, nullptr, nullptr)) {
        fprintf(stderr, "Not enough memory available to set notification function for interface: %s\n",
                dbus_message_get_interface(dbus_msg));
        return false;
    }
    return true;
}

static void dbus_gnome_show_overview_response(DBusPendingCall *call, void *) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    DBusMessage *dbus_reply = dbus_pending_call_steal_reply(call);
    defer(dbus_message_unref(dbus_reply));
    if (::dbus_message_get_type(dbus_reply) != DBUS_MESSAGE_TYPE_METHOD_RETURN) {
        // The call didn't succeed so, do what we were going to do anyways, as long as it hasn't been too much time
    }
}

bool dbus_gnome_show_overview() {
    TRACY_ZONE;
    if (!dbus_connection_session) return false;
    
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.gnome.Shell", "/org/gnome/Shell",
                                                         "org.gnome.Shell",
                                                         "Eval");
    defer(dbus_message_unref(dbus_msg));
    const char *arg = "Main.overview.show();";
    if (!dbus_message_append_args(dbus_msg, DBUS_TYPE_STRING, &arg, DBUS_TYPE_INVALID)) {
        fprintf(stderr, "%s\n", "In \"dbus_gnome_show_overview\" couldn't append an argument to the DBus message.");
        return false;
    }
    
    DBusPendingCall *pending = nullptr;
    defer(if (pending) dbus_pending_call_unref(pending));
    
    if (!send_with_tracked_reply(dbus_connection_session, dbus_msg, &pending,
                                         DBUS_TIMEOUT_USE_DEFAULT)) {
        fprintf(stderr, "Not enough memory available to create message for interface: %s\n",
                dbus_message_get_interface(dbus_msg));
        return false;
    }
    if (!dbus_pending_call_set_notify(pending, dbus_gnome_show_overview_response, nullptr, nullptr)) {
        fprintf(stderr, "Not enough memory available to set notification function for interface: %s\n",
                dbus_message_get_interface(dbus_msg));
        return false;
    }
    return true;
}

static void dbus_kde_max_brightness_response(DBusPendingCall *call, void *) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    DBusMessage *dbus_reply = dbus_pending_call_steal_reply(call);
    defer(dbus_message_unref(dbus_reply));
    
    if (::dbus_message_get_type(dbus_reply) != DBUS_MESSAGE_TYPE_METHOD_RETURN)
        return;
    
    int dbus_result = 0;
    if (::dbus_message_get_args(dbus_reply, nullptr, DBUS_TYPE_INT32, &dbus_result, DBUS_TYPE_INVALID)) {
        max_kde_brightness = dbus_result;
    }
}

static bool dbus_kde_max_brightness() {
    TRACY_ZONE;
    if (!dbus_connection_session) return false;
    
    DBusMessage *dbus_msg = dbus_message_new_method_call("local.org_kde_powerdevil",
                                                         "/org/kde/Solid/PowerManagement/Actions/BrightnessControl",
                                                         "org.kde.Solid.PowerManagement.Actions.BrightnessControl",
                                                         "brightnessMax");
    defer(dbus_message_unref(dbus_msg));
    
    DBusPendingCall *pending = nullptr;
    defer(if (pending) dbus_pending_call_unref(pending));
    
    if (!send_with_tracked_reply(dbus_connection_session, dbus_msg, &pending,
                                         DBUS_TIMEOUT_USE_DEFAULT)) {
        fprintf(stderr, "Not enough memory available to create message for interface: %s\n",
                dbus_message_get_interface(dbus_msg));
        return false;
    }
    if (!dbus_pending_call_set_notify(pending, dbus_kde_max_brightness_response, nullptr, nullptr)) {
        fprintf(stderr, "Not enough memory available to set notification function for interface: %s\n",
                dbus_message_get_interface(dbus_msg));
        return false;
    }
    return true;
}

// TODO time-gate this so it only happens every 3 seconds
double dbus_get_kde_max_brightness() {
    TRACY_ZONE;
    if (max_kde_brightness == 0) {
        for (auto name: running_dbus_services) {
            if (std::string(name) == "local.org_kde_powerdevil")
                dbus_kde_max_brightness();
        }
    }
    return max_kde_brightness;
}

double dbus_get_kde_current_brightness() {
    TRACY_ZONE;
    if (!dbus_connection_session) return 0;
    
    DBusMessage *dbus_msg = dbus_message_new_method_call("local.org_kde_powerdevil",
                                                         "/org/kde/Solid/PowerManagement/Actions/BrightnessControl",
                                                         "org.kde.Solid.PowerManagement.Actions.BrightnessControl",
                                                         "brightness");
    defer(dbus_message_unref(dbus_msg));
    
    DBusMessage *dbus_reply = dbus_connection_send_with_reply_and_block(dbus_connection_session, dbus_msg, 200, nullptr);
    if (dbus_reply) {
        defer(dbus_message_unref(dbus_reply));
        
        int dbus_result = 0;
        if (::dbus_message_get_args(dbus_reply, nullptr, DBUS_TYPE_INT32, &dbus_result, DBUS_TYPE_INVALID))
            return dbus_result;
    }
    return 0;
}

void highlight_windows(const std::vector<std::string> &windows) {
    TRACY_ZONE;
    // Submit an array of strings
    if (!dbus_connection_session) return;
    
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.kde.KWin.HighlightWindow",
                                                         "/org/kde/KWin/HighlightWindow",
                                                         "org.kde.KWin.HighlightWindow",
                                                         "highlightWindows");
    defer(dbus_message_unref(dbus_msg));
    DBusMessageIter iter;
    dbus_message_iter_init_append(dbus_msg, &iter);
    
    DBusMessageIter array_iter;
    dbus_message_iter_open_container(&iter, DBUS_TYPE_ARRAY, "s", &array_iter);
    for (auto &item: windows)
        dbus_message_iter_append_basic(&array_iter, DBUS_TYPE_STRING, &item);
    dbus_message_iter_close_container(&iter, &array_iter);
    
    dbus_connection_send(dbus_connection_session, dbus_msg, NULL);
}

void highlight_window(std::string window_id_as_string) {
    std::vector<std::string> ids = {window_id_as_string};
    highlight_windows(ids);
}

static void dbus_kde_set_brightness_response(DBusPendingCall *call, void *) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    DBusMessage *dbus_reply = dbus_pending_call_steal_reply(call);
    defer(dbus_message_unref(dbus_reply));
}

bool dbus_kde_set_brightness(double percentage) {
    TRACY_ZONE;
    if (!dbus_connection_session) return false;
    
    DBusMessage *dbus_msg = dbus_message_new_method_call("local.org_kde_powerdevil",
                                                         "/org/kde/Solid/PowerManagement/Actions/BrightnessControl",
                                                         "org.kde.Solid.PowerManagement.Actions.BrightnessControl",
                                                         "setBrightness");
    defer(dbus_message_unref(dbus_msg));
    
    const int brightness = max_kde_brightness * percentage;
    if (!dbus_message_append_args(dbus_msg, DBUS_TYPE_INT32, &brightness, DBUS_TYPE_INVALID)) {
        fprintf(stderr, "%s\n", "In \"dbus_kde_set_brightness\" couldn't append an argument to the DBus message.");
        return false;
    }
    
    DBusPendingCall *pending = nullptr;
    defer(if (pending) dbus_pending_call_unref(pending));
    
    if (!send_with_tracked_reply(dbus_connection_session, dbus_msg, &pending,
                                         DBUS_TIMEOUT_USE_DEFAULT)) {
        fprintf(stderr, "Not enough memory available to create message for interface: %s\n",
                dbus_message_get_interface(dbus_msg));
        return false;
    }
    if (!dbus_pending_call_set_notify(pending, dbus_kde_set_brightness_response, nullptr, nullptr)) {
        fprintf(stderr, "Not enough memory available to set notification function for interface: %s\n",
                dbus_message_get_interface(dbus_msg));
        return false;
    }
    return true;
}

bool dbus_kde_running() {
    TRACY_ZONE;
    for (int i = 0; i < (int) running_dbus_services.size(); i++) {
        if (running_dbus_services[i] == "local.org_kde_powerdevil") {
            return true;
        }
    }
    
    return false;
}

bool dbus_gnome_running() {
    return gnome_brightness_running;
}

double dbus_get_gnome_brightness() {
    TRACY_ZONE;
    if (!dbus_connection_session) return 0;
    
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.gnome.SettingsDaemon.Power",
                                                         "/org/gnome/SettingsDaemon/Power",
                                                         "org.freedesktop.DBus.Properties",
                                                         "Get");
    defer(dbus_message_unref(dbus_msg));
    
    const char *interface = "org.gnome.SettingsDaemon.Power.Screen";
    const char *property = "Brightness";
    if (!dbus_message_append_args(dbus_msg, DBUS_TYPE_STRING, &interface, DBUS_TYPE_STRING, &property,
                                  DBUS_TYPE_INVALID)) {
        fprintf(stderr, "%s\n", "In \"dbus_get_gnome_brightness\" couldn't append an arguments to the DBus message.");
        return 0;
    }
    DBusMessage *dbus_reply = dbus_connection_send_with_reply_and_block(dbus_connection_session, dbus_msg, 200, nullptr);
    if (dbus_reply) {
        defer(dbus_message_unref(dbus_reply));
        
        DBusMessageIter iter;
        DBusMessageIter sub;
        int dbus_result;
        
        dbus_message_iter_init(dbus_reply, &iter);
        if (DBUS_TYPE_VARIANT != dbus_message_iter_get_arg_type(&iter)) {
            fprintf(stderr, "Reply from \"dbus_get_gnome_brightness\" wasn't of type Variant.\n");
            return 0;
        }
        dbus_message_iter_recurse(&iter, &sub);
        if (DBUS_TYPE_INT32 != dbus_message_iter_get_arg_type(&sub)) {
            fprintf(stderr, "Reply from \"dbus_get_gnome_brightness\" wasn't of type INT32.\n");
            return 0;
        }
        
        dbus_message_iter_get_basic(&sub, &dbus_result);
        return dbus_result;
    }
    return 0;
}

bool dbus_set_gnome_brightness(double p) {
    TRACY_ZONE;
    if (!dbus_connection_session) return false;
    
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.gnome.SettingsDaemon.Power",
                                                         "/org/gnome/SettingsDaemon/Power",
                                                         "org.freedesktop.DBus.Properties",
                                                         "Set");
    defer(dbus_message_unref(dbus_msg));
    
    const char *interface = "org.gnome.SettingsDaemon.Power.Screen";
    const char *property = "Brightness";
    const int percentage = (int) p;
    
    DBusMessageIter iter, subIter;
    dbus_message_iter_init_append(dbus_msg, &iter);
    
    if (!dbus_message_iter_append_basic(&iter, DBUS_TYPE_STRING, &interface)) {
        fprintf(stderr, "dbus_set_gnome_brightness: Couldn't append interface string\n");
        return false;
    }
    if (!dbus_message_iter_append_basic(&iter, DBUS_TYPE_STRING, &property)) {
        fprintf(stderr, "dbus_set_gnome_brightness: Couldn't append property string\n");
        return false;
    }
    if (!dbus_message_iter_open_container(&iter, DBUS_TYPE_VARIANT, DBUS_TYPE_INT32_AS_STRING, &subIter)) {
        fprintf(stderr, "dbus_set_gnome_brightness: Couldn't open variant container\n");
        return false;
    }
    if (!dbus_message_iter_append_basic(&subIter, DBUS_TYPE_INT32, &percentage)) {
        fprintf(stderr, "dbus_set_gnome_brightness: Couldn't append int32 to variant container\n");
        return false;
    }
    if (!dbus_message_iter_close_container(&iter, &subIter)) {
        fprintf(stderr, "dbus_set_gnome_brightness: Couldn't close variant container\n");
        return false;
    }
    
    DBusMessage *dbus_reply = dbus_connection_send_with_reply_and_block(dbus_connection_session, dbus_msg, 200, nullptr);
    if (dbus_reply) {
        dbus_message_unref(dbus_reply);
    }
    return true;
}

/*************************************************
 *
 * Notifications
 *
 *************************************************/


static const char *introspection_xml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<node name=\"/org/freedesktop/Notifications\">"
        "    <interface name=\"org.freedesktop.Notifications\">"
        
        "        <method name=\"GetCapabilities\">"
        "            <arg direction=\"out\" name=\"capabilities\"    type=\"as\"/>"
        "        </method>"
        
        "        <method name=\"Notify\">"
        "            <arg direction=\"in\"  name=\"app_name\"        type=\"s\"/>"
        "            <arg direction=\"in\"  name=\"replaces_id\"     type=\"u\"/>"
        "            <arg direction=\"in\"  name=\"app_icon\"        type=\"s\"/>"
        "            <arg direction=\"in\"  name=\"summary\"         type=\"s\"/>"
        "            <arg direction=\"in\"  name=\"body\"            type=\"s\"/>"
        "            <arg direction=\"in\"  name=\"actions\"         type=\"as\"/>"
        "            <arg direction=\"in\"  name=\"hints\"           type=\"a{sv}\"/>"
        "            <arg direction=\"in\"  name=\"expire_timeout\"  type=\"i\"/>"
        "            <arg direction=\"out\" name=\"id\"              type=\"u\"/>"
        "        </method>"
        
        "        <method name=\"CloseNotification\">"
        "            <arg direction=\"in\"  name=\"id\"              type=\"u\"/>"
        "        </method>"
        
        "        <method name=\"GetServerInformation\">"
        "            <arg direction=\"out\" name=\"name\"            type=\"s\"/>"
        "            <arg direction=\"out\" name=\"vendor\"          type=\"s\"/>"
        "            <arg direction=\"out\" name=\"version\"         type=\"s\"/>"
        "            <arg direction=\"out\" name=\"spec_version\"    type=\"s\"/>"
        "        </method>"
        
        "        <signal name=\"NotificationClosed\">"
        "            <arg name=\"id\"         type=\"u\"/>"
        "            <arg name=\"reason\"     type=\"u\"/>"
        "        </signal>"
        
        "        <signal name=\"ActionInvoked\">"
        "            <arg name=\"id\"         type=\"u\"/>"
        "            <arg name=\"action_key\" type=\"s\"/>"
        "        </signal>"
        
        "    </interface>"
        
        "    <interface name=\"org.freedesktop.DBus.Introspectable\">"
        
        "        <method name=\"Introspect\">"
        "            <arg direction=\"out\" name=\"xml_data\"    type=\"s\"/>"
        "        </method>"
        
        "    </interface>"
        "</node>";

static bool
dbus_string_array_reply(DBusConnection *connection, DBusMessage *msg, const std::vector<std::string> &array) {
    TRACY_ZONE;
    DBusMessage *reply = dbus_message_new_method_return(msg);
    defer(dbus_message_unref(reply));

    bool success = true;
    DBusMessageIter args, sub;
    dbus_message_iter_init_append(reply, &args);
    if (!dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "s", &sub))
        return false;
    for (const auto &i : array) {
        const char *str = i.c_str();
        if (!dbus_message_iter_append_basic(&sub, DBUS_TYPE_STRING, &str))
            success = false;
    }
    if (!dbus_message_iter_close_container(&args, &sub))
        success = false;

    if (success) {
        success = dbus_connection_send(connection, reply, NULL);
        dbus_connection_flush(connection);
    }
    return success;
}

static bool
dbus_array_reply(DBusConnection *connection, DBusMessage *msg, std::vector<std::string> array) {
    TRACY_ZONE;
    DBusMessage *reply = dbus_message_new_method_return(msg);
    defer(dbus_message_unref(reply));
    
    bool success = true;
    DBusMessageIter args;
    dbus_message_iter_init_append(reply, &args);
    for (auto &i: array) {
        const char *str = i.c_str();
        if (!dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &str))
            success = false;
    }
    
    if (success) {
        success = dbus_connection_send(connection, reply, NULL);
        dbus_connection_flush(connection);
    }
    return success;
}

// https://developer.gnome.org/notification-spec/
DBusHandlerResult handle_message_cb(DBusConnection *connection, DBusMessage *message, void *) {
    TRACY_ZONE;
    if (dbus_message_is_method_call(message, "org.freedesktop.DBus.Introspectable", "Introspect")) {
        DBusMessage *reply = dbus_message_new_method_return(message);
        defer(dbus_message_unref(reply));
        
        dbus_message_append_args(reply, DBUS_TYPE_STRING, &introspection_xml, DBUS_TYPE_INVALID);
        dbus_connection_send(connection, reply, NULL);
        dbus_connection_flush(connection);
        
        return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_method_call(message, "org.freedesktop.Notifications", "GetCapabilities")) {
        std::vector<std::string> strings = {"actions", "body", "body-hyperlinks", "body-markup", "body-images",
                                            "icon-static", "persistence"};
    
        if (dbus_string_array_reply(connection, message, strings))
            return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_method_call(message, "org.freedesktop.Notifications", "GetServerInformation")) {
        std::vector<std::string> strings = {"mylardesktop", "mylardesktop", "0.1", "1.2"};
        
        if (dbus_array_reply(connection, message, strings))
            return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_method_call(message, "org.freedesktop.Notifications", "CloseNotification")) {
        dbus_uint32_t result = 0;
        DBusError error = DBUS_ERROR_INIT;
        if (dbus_message_get_args(message, &error, DBUS_TYPE_UINT32, &result, DBUS_TYPE_INVALID)) {
            close_notification((int) result);
            DBusMessage *reply = dbus_message_new_method_return(message);
            if (reply) {
                dbus_connection_send(connection, reply, NULL);
                dbus_connection_flush(connection);
                dbus_message_unref(reply);
            }
            return DBUS_HANDLER_RESULT_HANDLED;
        } else if (dbus_error_is_set(&error)) {
            fprintf(stderr, "CloseNotification called but couldn't parse arg. Error message: (%s)\n",
                    error.message);
            dbus_error_free(&error);
        }
    } else if (dbus_message_is_method_call(message, "org.freedesktop.Notifications", "Notify")) {
        static dbus_uint32_t id = 1; // id can't be zero due to specification (notice [static])
        
        DBusMessageIter args;
        const char *app_name = nullptr;
        dbus_uint32_t replaces_id = 0;
        const char *app_icon = nullptr;
        const char *summary = nullptr;
        const char *body = nullptr;
        dbus_int32_t expire_timeout_in_milliseconds = -1; // 0 means never unless user interacts, -1 means the server (us) decides
        
        dbus_message_iter_init(message, &args);
        dbus_message_iter_get_basic(&args, &app_name);
        dbus_message_iter_next(&args);
        dbus_message_iter_get_basic(&args, &replaces_id);
        dbus_message_iter_next(&args);
        dbus_message_iter_get_basic(&args, &app_icon);
        dbus_message_iter_next(&args);
        dbus_message_iter_get_basic(&args, &summary);
        dbus_message_iter_next(&args);
        dbus_message_iter_get_basic(&args, &body);
        dbus_message_iter_next(&args);
        std::string summary_str = summary ? std::string(summary) : std::string();
        if (summary_str == "winbaractivate" || summary_str == "winbarrun" || summary_str == "winbaraudio") {
            DBusMessage *reply = dbus_message_new_method_return(message);
            defer(dbus_message_unref(reply));
            if (summary_str == "winbaractivate") {
                meta_pressed(0);
            } else if (summary_str == "winbarrun") {
                start_run_window();
            } else {
                if (!audio_running) {
                    //audio_start(app);
                }
            }
            dbus_message_iter_init_append(reply, &args);
            const dbus_uint32_t current_id = -1;
            if (!dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT32, &current_id) ||
                !dbus_connection_send(connection, reply, NULL)) {
                return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
            }
            return DBUS_HANDLER_RESULT_HANDLED;
        }
        
        auto notification_info = new NotificationInfo;
        defer(delete notification_info);
        int actions_count = dbus_message_iter_get_element_count(&args);
//        printf("App Name: %s\n", app_name);
        if (actions_count > 0) {
            DBusMessageIter el;
            dbus_message_iter_recurse(&args, &el);
            while (dbus_message_iter_get_arg_type(&el) != DBUS_TYPE_INVALID) {
                const char *key = nullptr;
                dbus_message_iter_get_basic(&el, &key);
                dbus_message_iter_next(&el);
                
                if (dbus_message_iter_get_arg_type(&el) != DBUS_TYPE_INVALID) {
                    const char *value = nullptr;
                    dbus_message_iter_get_basic(&el, &value);
                    dbus_message_iter_next(&el);
                    
                    NotificationAction notification_action;
                    notification_action.id = key;
                    std::string v(value);
                    bool only_whitespace = std::all_of(v.begin(), v.end(), isspace);
                    if (!only_whitespace) {
                        notification_action.label = value;                  
                    } else {
                        notification_action.label = "Default Action";
                    }
                    notification_info->actions.push_back(notification_action);
                }
            }
        }
        dbus_message_iter_next(&args);  // actions of type ARRAY
    
        while (dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_ARRAY) {
            DBusMessageIter arr;
            dbus_message_iter_recurse(&args, &arr);
        
            while (dbus_message_iter_get_arg_type(&arr) == DBUS_TYPE_DICT_ENTRY) {
                DBusMessageIter dict;
                dbus_message_iter_recurse(&arr, &dict);
            
                const char *hint_name = nullptr;
                if (dbus_message_iter_get_arg_type(&dict) == DBUS_TYPE_STRING) {
                    dbus_message_iter_get_basic(&dict, &hint_name);
                    dbus_message_iter_next(&dict);
                }
                if (hint_name) {
                    if (dbus_message_iter_get_arg_type(&dict) == DBUS_TYPE_VARIANT) {
                        DBusMessageIter var;
                        dbus_message_iter_recurse(&dict, &var);
//                        printf("hint_name: %s, type: %d, %c\n", hint_name, dbus_message_iter_get_arg_type(&var), dbus_message_iter_get_arg_type(&var));
                        if (dbus_message_iter_get_arg_type(&var) == DBUS_TYPE_STRING) {
                            const char *hint_value = nullptr;
                            dbus_message_iter_get_basic(&var, &hint_value);
        
                            if (strcmp("x-kde-appname", hint_name) == 0) {
                                notification_info->x_kde_appname = hint_value;
                            } else if (strcmp("x-kde-origin-name", hint_name) == 0) {
                                notification_info->x_kde_origin_name = hint_value;
                            } else if (strcmp("x-kde-display-appname", hint_name) == 0) {
                                notification_info->x_kde_display_appname = hint_value;
                            } else if (strcmp("desktop-entry", hint_name) == 0) {
                                notification_info->desktop_entry = hint_value;
                            } else if (strcmp("image-path", hint_name) == 0 || strcmp("image_path", hint_name) == 0) {
                                notification_info->icon_path = hint_value;
                            } else if (strcmp("x-kde-eventId", hint_name) == 0) {
                                notification_info->x_kde_eventId = hint_value;
                            } else if (strcmp("x-kde-reply-placeholder-text", hint_name) == 0) {
                                notification_info->x_kde_reply_placeholder_text = hint_value;
                            } else if (strcmp("x-kde-reply-submit-button-text", hint_name) == 0) {
                                notification_info->x_kde_reply_submit_button_text = hint_value;
                            } else if (strcmp("x-kde-reply-submit-button-icon-name", hint_name) == 0) {
                                notification_info->x_kde_reply_submit_button_icon_name = hint_value;
                            }
                        } else if (strcmp("x-kde-urls", hint_name) == 0) {
                            if (dbus_message_iter_get_arg_type(&var) == DBUS_TYPE_ARRAY) {
                                DBusMessageIter arrs;
                                dbus_message_iter_recurse(&var, &arrs);
            
                                while (dbus_message_iter_get_arg_type(&arrs) == DBUS_TYPE_STRING) {
                                    const char *url = nullptr;
                                    dbus_message_iter_get_basic(&arrs, &url);
                                    dbus_message_iter_next(&arrs);
                
                                    notification_info->x_kde_urls.emplace_back(url);
                                }
                            }
                        }
                    }
                }
                dbus_message_iter_next(&arr);  // hints of type DICT
            }
        
            dbus_message_iter_next(&args);  // hints of type DICT
        }
    
        dbus_message_iter_get_basic(&args, &expire_timeout_in_milliseconds);
        
        notification_info->replaces_id = replaces_id;
        notification_info->id = replaces_id != 0 ? replaces_id : id++;
        notification_info->app_name = app_name ? app_name : "";
        notification_info->app_icon = app_icon ? app_icon : "";
        notification_info->summary = summary ? summary : "";
        notification_info->body = body ? body : "";
        notification_info->expire_timeout_in_milliseconds = expire_timeout_in_milliseconds;
        auto now = std::chrono::system_clock::now();
        auto in_time_t = std::chrono::system_clock::to_time_t(now);
        std::stringstream ss;
        ss << std::put_time(std::localtime(&in_time_t), "%I:%M %p");
        notification_info->time_started = ss.str();
        const char *sender = dbus_message_get_sender(message);
        notification_info->calling_dbus_client = sender ? sender : "";
    
        show_notification(notification_info);
    
        DBusMessage *reply = dbus_message_new_method_return(message);
        defer(dbus_message_unref(reply));
    
        dbus_message_iter_init_append(reply, &args);
        const dbus_uint32_t current_id = notification_info->id;
        if (!dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT32, &current_id) ||
            !dbus_connection_send(connection, reply, NULL)) {
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        }
        dbus_connection_flush(connection);
        return DBUS_HANDLER_RESULT_HANDLED;
    }
    
    return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
}

void notification_closed_signal(uint32_t id, const std::string &calling_dbus_client, NotificationReasonClosed reason) {
    TRACY_ZONE;
    if (id == 0 || calling_dbus_client.empty())
        return;
    main_thread([id, reason]() {
        if (!dbus_connection_session)
            return;
        DBusMessage *dmsg = dbus_message_new_signal("/org/freedesktop/Notifications",
                                                    "org.freedesktop.Notifications",
                                                    "NotificationClosed");
        if (!dmsg)
            return;
        defer(dbus_message_unref(dmsg));

        DBusMessageIter args;
        dbus_message_iter_init_append(dmsg, &args);
        dbus_uint32_t uid = id;
        dbus_uint32_t ureason = (dbus_uint32_t) reason;
        dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT32, &uid);
        dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT32, &ureason);
        dbus_message_set_destination(dmsg, NULL);
        dbus_connection_send(dbus_connection_session, dmsg, NULL);
        dbus_connection_flush(dbus_connection_session);
    });
}

void notification_action_invoked_signal(uint32_t id, const std::string &calling_dbus_client, const std::string &action_id) {
    TRACY_ZONE;
    if (id == 0 || calling_dbus_client.empty())
        return;
    main_thread([id, calling_dbus_client, action_id]() {
        if (!dbus_connection_session)
            return;
        DBusMessage *dmsg = dbus_message_new_signal("/org/freedesktop/Notifications",
                                                    "org.freedesktop.Notifications",
                                                    "ActionInvoked");
        if (!dmsg)
            return;
        defer(dbus_message_unref(dmsg));

        DBusMessageIter args;
        dbus_message_iter_init_append(dmsg, &args);
        dbus_uint32_t uid = id;
        dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT32, &uid);
        const char *text_id = action_id.c_str();
        dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &text_id);
        dbus_message_set_destination(dmsg, calling_dbus_client.c_str());
        dbus_connection_send(dbus_connection_session, dmsg, NULL);
        dbus_connection_flush(dbus_connection_session);
    });
}

void notification_closed_signal(App *app, NotificationInfo *ni, NotificationReasonClosed reason) {
    TRACY_ZONE;
    if (!ni)
        return;
    notification_closed_signal(ni->id, ni->calling_dbus_client, reason);
    ni->sent_to_action_center = true;
}

void notification_action_invoked_signal(App *app, NotificationInfo *ni, NotificationAction action) {
    if (!ni)
        return;
    notification_action_invoked_signal(ni->id, ni->calling_dbus_client, action.id);
}

/*************************************************
 *
 * Main DBus pluming
 *
 *************************************************/


// libdbus tells us when it needs the main loop: queued incoming messages
// (dispatch status), work queued from another thread (wakeup main), and
// pending-call timeouts. Each of those schedules a dispatch on the compositor
// thread, so nothing needs to poll the connections on a fast timer.

void dbus_poll_wakeup(PF *pf);

static std::thread::id dbus_main_thread_id;
static std::atomic<bool> dbus_dispatch_queued[2] = {};

// Safe to call from any thread, including from inside libdbus callbacks.
static void dbus_schedule_dispatch(int bus) {
    TRACY_ZONE;
    if (dbus_dispatch_queued[bus].exchange(true))
        return;
    main_thread([bus]() {
        dbus_dispatch_queued[bus] = false;
        PF pf;
        pf.data = bus == 0 ? dbus_connection_system : dbus_connection_session;
        if (pf.data)
            dbus_poll_wakeup(&pf);
    });
}

static void dbus_on_dispatch_status(DBusConnection *, DBusDispatchStatus status, void *data) {
    if (status == DBUS_DISPATCH_DATA_REMAINS)
        dbus_schedule_dispatch((int) (intptr_t) data);
}

static void dbus_on_wakeup_main(void *data) {
    dbus_schedule_dispatch((int) (intptr_t) data);
}

struct DBusTimerEntry {
    DBusTimeout *timeout = nullptr;
    Timer *timer = nullptr;
    int bus = 0;
    bool firing = false;
    std::atomic<bool> removed = false;
    // Set when the remove came from another thread; its queued
    // dbus_timer_destroy then owns freeing the entry.
    std::atomic<bool> destroy_queued = false;
};

static void dbus_timer_arm(DBusTimerEntry *entry) {
    TRACY_ZONE;
    const bool enabled = dbus_timeout_get_enabled(entry->timeout);
    // A delay of 0 disarms the wl timer without destroying it.
    entry->timer->delay = enabled ? std::max(1, dbus_timeout_get_interval(entry->timeout)) : 0;
    if (!entry->firing)
        wl_event_source_timer_update(entry->timer->source, (int) entry->timer->delay);
}

static void dbus_timer_destroy(DBusTimerEntry *entry) {
    TRACY_ZONE;
    if (entry->firing)
        return; // The firing callback finishes the teardown.
    if (entry->timer) {
        cancel_timer(entry->timer);
    }
    delete entry;
}

static dbus_bool_t dbus_on_add_timeout(DBusTimeout *timeout, void *data) {
    TRACY_ZONE;
    // Timers live on the compositor's wl event loop, so they can only be made
    // here. Off-thread timeouts stay unarmed (libdbus' behaviour without a loop).
    if (std::this_thread::get_id() != dbus_main_thread_id)
        return TRUE;
    auto entry = new DBusTimerEntry;
    entry->timeout = timeout;
    entry->bus = (int) (intptr_t) data;
    entry->timer = later(entry, 0, [](Timer *t) {
        auto entry = static_cast<DBusTimerEntry *>(t->data);
        t->keep_running = true;
        if (!entry->removed) {
            entry->firing = true;
            dbus_timeout_handle(entry->timeout);
            entry->firing = false;
        }
        if (entry->removed) {
            t->keep_running = false; // later_action frees the timer and its source.
            entry->timer = nullptr;
            if (!entry->destroy_queued)
                delete entry;
            return;
        }
        dbus_timer_arm(entry);
        dbus_schedule_dispatch(entry->bus);
    });
    dbus_timeout_set_data(timeout, entry, nullptr);
    dbus_timer_arm(entry);
    return TRUE;
}

static void dbus_on_remove_timeout(DBusTimeout *timeout, void *) {
    TRACY_ZONE;
    auto entry = static_cast<DBusTimerEntry *>(dbus_timeout_get_data(timeout));
    if (!entry)
        return;
    dbus_timeout_set_data(timeout, nullptr, nullptr);
    if (std::this_thread::get_id() == dbus_main_thread_id) {
        entry->removed = true;
        dbus_timer_destroy(entry);
    } else {
        entry->destroy_queued = true;
        entry->removed = true;
        main_thread([entry]() { dbus_timer_destroy(entry); });
    }
}

static void dbus_on_toggle_timeout(DBusTimeout *timeout, void *) {
    TRACY_ZONE;
    auto entry = static_cast<DBusTimerEntry *>(dbus_timeout_get_data(timeout));
    if (!entry || entry->removed)
        return;
    if (std::this_thread::get_id() == dbus_main_thread_id) {
        dbus_timer_arm(entry);
    } else {
        // Re-read the state on the main thread; it may have changed again by then.
        main_thread([entry]() {
            if (!entry->removed)
                dbus_timer_arm(entry);
        });
    }
}

static void dbus_install_loop_hooks(DBusConnection *connection, int bus) {
    TRACY_ZONE;
    void *data = (void *) (intptr_t) bus;
    dbus_connection_set_dispatch_status_function(connection, dbus_on_dispatch_status, data, nullptr);
    dbus_connection_set_wakeup_main_function(connection, dbus_on_wakeup_main, data, nullptr);
    dbus_connection_set_timeout_functions(connection, dbus_on_add_timeout, dbus_on_remove_timeout,
                                          dbus_on_toggle_timeout, data, nullptr);
}

static void dbus_remove_loop_hooks(DBusConnection *connection) {
    TRACY_ZONE;
    // Clearing the timeout functions removes every armed timeout through the old ones.
    dbus_connection_set_timeout_functions(connection, nullptr, nullptr, nullptr, nullptr, nullptr);
    dbus_connection_set_wakeup_main_function(connection, nullptr, nullptr, nullptr);
    dbus_connection_set_dispatch_status_function(connection, nullptr, nullptr, nullptr);
}

void dbus_poll_wakeup(PF *pf) {
    TRACY_ZONE;
    auto connection = static_cast<DBusConnection *>(pf->data);
    if (!connection || (connection != dbus_connection_system && connection != dbus_connection_session)) return;
    if (!dbus_connection_get_is_connected(connection)) {
        if (connection == dbus_connection_system && bluetooth_running) bluetooth_service_ended();
        return;
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2);
    int dispatched = 0;
    do {
        dbus_connection_read_write_dispatch(connection, 0);
    } while (++dispatched < 32 && std::chrono::steady_clock::now() < deadline &&
        dbus_connection_get_dispatch_status(connection) == DBUS_DISPATCH_DATA_REMAINS);
    release_completed_calls();
    if (dbus_connection_get_dispatch_status(connection) == DBUS_DISPATCH_DATA_REMAINS) {
        static bool queued[2] = {};
        int bus = connection == dbus_connection_system ? 0 : 1;
        if (!queued[bus]) {
            queued[bus] = true;
            later(1, [bus](Timer *) {
                queued[bus] = false;
                PF pending;
                pending.data = bus == 0 ? dbus_connection_system : dbus_connection_session;
                dbus_poll_wakeup(&pending);
            });
        }
    }
}

bool dbus_startup_ready() {
    return busAddressReachable(DBUS_BUS_SYSTEM) && busAddressReachable(DBUS_BUS_SESSION);
}

void dbus_start(DBusBusType dbusType) {
    TRACY_ZONE;
    // The compositor and its libraries use D-Bus from multiple threads. libdbus
    // requires its threading support to be initialized before any other API call.
    static std::once_flag dbus_threads_init_once;
    static dbus_bool_t dbus_threads_initialized = FALSE;
    std::call_once(dbus_threads_init_once, [] {
        dbus_threads_initialized = dbus_threads_init_default();
    });
    if (!dbus_threads_initialized) {
        fprintf(stderr, "%s\n", "Couldn't initialize D-Bus thread support");
        return;
    }

    // Open DBus connection
    //
    DBusError error = DBUS_ERROR_INIT;
    defer(dbus_error_free(&error));
    if (dbusType == DBUS_BUS_SYSTEM ? dbus_connection_system != nullptr : dbus_connection_session != nullptr)
        return;
    // if (!busAddressReachable(dbusType)) {
    //     std::cerr << "Skipping D-Bus startup: "
    //               << (dbusType == DBUS_BUS_SESSION ? "session" : "system")
    //               << " bus address is missing, unsupported, or its Unix socket is unreachable.\n";
    //     return;
    // }

    if (dbusType == DBUS_BUS_SESSION && started_directly_from_hyprland) {
        // During direct startup, autolaunch can wait for our own Xwayland,
        // which needs this thread to finish startup and dispatch events.
        // Plugin loading permits libdbus autolaunch on the running compositor.
        const auto *address = std::getenv("DBUS_SESSION_BUS_ADDRESS");
        if (!address || !*address) {
            std::cerr << "Skipping session D-Bus: DBUS_SESSION_BUS_ADDRESS is unset or empty. "
                         "Start the compositor with a session bus (e.g. dbus-run-session).\n";
            return;
        }

        // An explicit address can also request autolaunch as a fallback.
        std::string_view remaining = address;
        while (!remaining.empty()) {
            const auto separator = remaining.find(';');
            if (remaining.substr(0, separator).starts_with("autolaunch:")) {
                std::cerr << "Skipping session D-Bus: X11 autolaunch cannot run on the compositor thread. "
                             "Set DBUS_SESSION_BUS_ADDRESS to an explicit bus address without autolaunch.\n";
                return;
            }
            if (separator == std::string_view::npos)
                break;
            remaining.remove_prefix(separator + 1);
        }
    }
    
    // Shared bus connections can outlive dlclose and retain callbacks into this plugin.
    auto *dbus_connection = dbus_bus_get_private(dbusType, &error);
    if (dbus_error_is_set(&error)) {
        fprintf(stderr, "DBus Error: %s\n%s\n", error.name, error.message);
        dbus_connection = nullptr;
        return;
    }
    
    if (!dbus_connection) return;
    dbus_connection_set_exit_on_disconnect(dbus_connection, false);
    
    // Weave the DBus file descriptor into our main event loop
    //
    int file_descriptor = -1;
    if (dbus_connection_get_unix_fd(dbus_connection, &file_descriptor) != TRUE) {
        fprintf(stderr, "%s\n", "Couldn't get the file descriptor for the DBus Connection");
        dbus_connection_close(dbus_connection);
        dbus_connection_unref(dbus_connection);
        dbus_connection = nullptr;
        return;
    }
    
    if (dbusType == DBUS_BUS_SESSION) {
        dbus_connection_session = dbus_connection;
    } else {
        dbus_connection_system = dbus_connection;
    }
    
    if (poll_descriptor(file_descriptor, dbus_poll_wakeup, dbus_connection, "dbus")) {
        // Get the names of all the services running
        //
        dbus_main_thread_id = std::this_thread::get_id();
        dbus_install_loop_hooks(dbus_connection, dbusType == DBUS_BUS_SYSTEM ? 0 : 1);
        watch_dbus_services(dbus_connection);
        request_name_of_every_service_running(dbus_connection);
        // The loop hooks above drive dispatch; this slow sweep is only a safety net.
        later(2000, [dbusType](Timer *timer) {
            auto connection = dbusType == DBUS_BUS_SYSTEM ? dbus_connection_system : dbus_connection_session;
            if (!connection) return;
            timer->keep_running = true;
            PF pf;
            pf.data = connection;
            dbus_poll_wakeup(&pf);
        });
        
        if (dbusType == DBUS_BUS_SESSION) {
            // Try to become the owner of the org.freedesktop.Notification name
            //
            int req_ret = dbus_bus_request_name(dbus_connection, "org.freedesktop.Notifications",
                                                DBUS_NAME_FLAG_REPLACE_EXISTING, &error);
    
            if (dbus_error_is_set(&error)) {
                fprintf(stderr, "Ran into error when trying to become the sessions notification manager (%s)\n",
                        error.message);
                dbus_error_free(&error);
                return;
            }
            if ((req_ret == DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER ||
                 req_ret == DBUS_REQUEST_NAME_REPLY_ALREADY_OWNER) &&
                !registered_object_path) {
                static const DBusObjectPathVTable vtable = {
                        .message_function = handle_message_cb,
                };
                if (dbus_connection_register_object_path(dbus_connection, "/org/freedesktop/Notifications", &vtable,
                                                         nullptr)) {
                    registered_object_path = true;
                }
            }
    
            // create_status_notifier_watcher();
            // create_status_notifier_host();
        }

        PF pf;
        pf.data = dbus_connection;
        dbus_poll_wakeup(&pf);
    } else {
        if (dbusType == DBUS_BUS_SYSTEM) dbus_connection_system = nullptr;
        else dbus_connection_session = nullptr;
        dbus_connection_close(dbus_connection);
        dbus_connection_unref(dbus_connection);
    }
}

void dbus_end() {
    TRACY_ZONE;
    status_notifier_hosts.clear();
    status_notifier_hosts.shrink_to_fit();
    status_notifier_items.clear();
    status_notifier_items.shrink_to_fit();
    running_dbus_services.clear();
    running_dbus_services.shrink_to_fit();
    
    for (auto n: notifications) {
        delete n;
    }
    notifications.clear();
    notifications.shrink_to_fit();
    
    unregister_agent_if_needed();
    bluetooth_running = false;
    cancel_pending_calls();
    if (dbus_connection_system) {
        dbus_connection_remove_filter(dbus_connection_system, signal_handler, nullptr);
        if (registered_network_manager_filter)
            dbus_connection_remove_filter(dbus_connection_system, network_manager_device_signal_filter, nullptr);
        if (registered_upower_filter)
            dbus_connection_remove_filter(dbus_connection_system, upower_device_signal_filter, nullptr);
    }
    registered_network_manager_filter = false;
    registered_upower_filter = false;
    binded_network_manager = false;
    network_manager_running = false;
    if (dbus_connection_session) {
        dbus_connection_remove_filter(dbus_connection_session, signal_handler, nullptr);
        if (registered_object_path)
            dbus_connection_unregister_object_path(dbus_connection_session, "/org/freedesktop/Notifications");
    }

    //displaying_notifications.clear();
    //displaying_notifications.shrink_to_fit();
    
    for (int i = 0; i < 2; ++i) {
        DBusConnection *dbus_connection = i == 0 ? dbus_connection_session : dbus_connection_system;
        if (!dbus_connection)
            continue;

        registered_object_path = false;

        dbus_remove_loop_hooks(dbus_connection);
        dbus_connection_close(dbus_connection);
        dbus_connection_unref(dbus_connection);
    }
    dbus_connection_session = nullptr;
    dbus_connection_system = nullptr;
    //std::this_thread::sleep_for(std::chrono::milliseconds(2000));
}

bool kde_shutdown_check_and_call(std::string func) {
    TRACY_ZONE;
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.kde.Shutdown",
                                                         "/Shutdown",
                                                         "org.freedesktop.DBus.Introspectable",
                                                         "Introspect");
    defer(dbus_message_unref(dbus_msg));
    DBusMessage *dbus_reply = dbus_connection_send_with_reply_and_block(dbus_connection_session, dbus_msg, 4000,
                                                                        nullptr);
    if (dbus_reply) {
        defer(dbus_message_unref(dbus_reply));
        
        const char *output;
        if (dbus_message_get_args(dbus_reply, NULL, DBUS_TYPE_STRING, &output, DBUS_TYPE_INVALID)) {
            std::string o(output);
            std::string key = "method name=\"";
            key += func;
            key += "\"";
            if (o.find(key) != std::string::npos) {
                DBusMessage *dbus_msg_logout = dbus_message_new_method_call("org.kde.Shutdown",
                                                                            "/Shutdown",
                                                                            "org.kde.Shutdown",
                                                                            func.c_str());
                defer(dbus_message_unref(dbus_msg_logout));
                DBusMessage *dbus_reply_logout = dbus_connection_send_with_reply_and_block(dbus_connection_session,
                                                                                           dbus_msg_logout, 4000,
                                                                                           nullptr);
                if (dbus_reply_logout) {
                    defer(dbus_message_unref(dbus_reply_logout));
                    
                    int dbus_result = 0;
                    if (::dbus_message_get_args(dbus_reply_logout, nullptr, DBUS_TYPE_INT32, &dbus_result,
                                                DBUS_TYPE_INVALID)) {
                        return true;
                    }
                }
            }
        }
    }
    
    return false;
}

bool new_dbus_computer_logoff() {
    return kde_shutdown_check_and_call("logout");
}

bool gnome_logoff(std::string func) {
    TRACY_ZONE;
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.gnome.SessionManager",
                                                         "/org/gnome/SessionManager",
                                                         "org.freedesktop.DBus.Introspectable",
                                                         "Introspect");
    defer(dbus_message_unref(dbus_msg));
    DBusMessage *dbus_reply = dbus_connection_send_with_reply_and_block(dbus_connection_session, dbus_msg, 4000,
                                                                        nullptr);
    if (dbus_reply) {
        defer(dbus_message_unref(dbus_reply));
        
        const char *output;
        if (dbus_message_get_args(dbus_reply, NULL, DBUS_TYPE_STRING, &output, DBUS_TYPE_INVALID)) {
            std::string o(output);
            std::string key = "method name=\"";
            key += func;
            key += "\"";
            if (o.find(key) != std::string::npos) {
                DBusMessage *dbus_msg_logout = dbus_message_new_method_call("org.gnome.SessionManager",
                                                                            "/org/gnome/SessionManager",
                                                                            "org.gnome.SessionManager",
                                                                            func.c_str());
                defer(dbus_message_unref(dbus_msg_logout));
                
                if (func == "Logout") {
                    // https://github.com/GNOME/gnome-settings-daemon/blob/master/gnome-settings-daemon/org.gnome.SessionManager.xml
                    const unsigned int no_prompt = 1;
                    if (!dbus_message_append_args(dbus_msg_logout, DBUS_TYPE_UINT32, &no_prompt, DBUS_TYPE_INVALID)) {
                        fprintf(stderr, "%s\n", "In \"gnome_logoff\" couldn't append an argument to the DBus message.");
                        return false;
                    }
                }
                
                
                DBusMessage *dbus_reply_logout = dbus_connection_send_with_reply_and_block(dbus_connection_session,
                                                                                           dbus_msg_logout, 4000,
                                                                                           nullptr);
                if (dbus_reply_logout) {
                    defer(dbus_message_unref(dbus_reply_logout));
                    
                    int dbus_result = 0;
                    if (::dbus_message_get_args(dbus_reply_logout, nullptr, DBUS_TYPE_INT32, &dbus_result,
                                                DBUS_TYPE_INVALID)) {
                        return true;
                    }
                }
            }
        }
    }
    
    return false;
}

void dbus_computer_logoff() {
    TRACY_ZONE;
    if (!dbus_connection_session) return;
    
    if (new_dbus_computer_logoff()) return;
    
    if (gnome_logoff("Logout")) return;
    
    const char *desktopSession = std::getenv("DESKTOP_SESSION");
    if (desktopSession && std::strcmp(desktopSession, "openbox") == 0) {
        system("openbox --exit");
        return;
    }
    
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.kde.ksmserver",
                                                         "/KSMServer",
                                                         "org.kde.KSMServerInterface",
                                                         "logout");
    defer(dbus_message_unref(dbus_msg));
    
    const int confirm = 0;
    if (!dbus_message_append_args(dbus_msg, DBUS_TYPE_INT32, &confirm, DBUS_TYPE_INVALID)) {
        fprintf(stderr, "%s\n", "In \"dbus_computer_logout\" couldn't append an argument to the DBus message.");
        return;
    }
    
    const int shutdown_type = 0; // Logout
    if (!dbus_message_append_args(dbus_msg, DBUS_TYPE_INT32, &shutdown_type, DBUS_TYPE_INVALID)) {
        fprintf(stderr, "%s\n", "In \"dbus_computer_logout\" couldn't append an argument to the DBus message.");
        return;
    }
    
    const int shutdown_mode = 2;
    if (!dbus_message_append_args(dbus_msg, DBUS_TYPE_INT32, &shutdown_mode, DBUS_TYPE_INVALID)) {
        fprintf(stderr, "%s\n", "In \"dbus_computer_logout\" couldn't append an argument to the DBus message.");
        return;
    }
    
    DBusMessage *dbus_reply = dbus_connection_send_with_reply_and_block(dbus_connection_session, dbus_msg, 1000,
                                                                        nullptr);
    if (dbus_reply) {
        defer(dbus_message_unref(dbus_reply));
        
        int dbus_result = 0;
        if (::dbus_message_get_args(dbus_reply, nullptr, DBUS_TYPE_INT32, &dbus_result, DBUS_TYPE_INVALID))
            return;
    }
}

bool new_dbus_computer_shut_down() {
    return kde_shutdown_check_and_call("logoutAndShutdown");
}

bool kms_shutdown(int confirm, int shutdown_type, int shutdown_mode) {
    TRACY_ZONE;
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.kde.ksmserver",
                                                         "/KSMServer",
                                                         "org.kde.KSMServerInterface",
                                                         "logout");
    defer(dbus_message_unref(dbus_msg));
    
    if (!dbus_message_append_args(dbus_msg, DBUS_TYPE_INT32, &confirm, DBUS_TYPE_INVALID)) {
        fprintf(stderr, "%s\n", "In \"dbus_computer_logout\" couldn't append an argument to the DBus message.");
        return false;
    }
    
    if (!dbus_message_append_args(dbus_msg, DBUS_TYPE_INT32, &shutdown_type, DBUS_TYPE_INVALID)) {
        fprintf(stderr, "%s\n", "In \"dbus_computer_logout\" couldn't append an argument to the DBus message.");
        return false;
    }
    
    if (!dbus_message_append_args(dbus_msg, DBUS_TYPE_INT32, &shutdown_mode, DBUS_TYPE_INVALID)) {
        fprintf(stderr, "%s\n", "In \"dbus_computer_logout\" couldn't append an argument to the DBus message.");
        return false;
    }
    
    DBusMessage *dbus_reply = dbus_connection_send_with_reply_and_block(dbus_connection_session, dbus_msg, 1000, nullptr);
    if (dbus_reply) {
        defer(dbus_message_unref(dbus_reply));
        
        int dbus_result = 0;
        if (::dbus_message_get_args(dbus_reply, nullptr, DBUS_TYPE_INT32, &dbus_result, DBUS_TYPE_INVALID))
            return dbus_result;
    }
    return false;
}

// All from: https://www.reddit.com/r/kde/comments/70hnzg/command_to_properly_shutdownreboot_kde_machine/
void dbus_computer_shut_down() {
    TRACY_ZONE;
    /*
    if (!dbus_connection_session) {
        if (!winbar_settings->shutdown_command.empty())
            launch_command(winbar_settings->shutdown_command);
        return;
    }
    
    if (new_dbus_computer_shut_down()) return;
    
    if (gnome_logoff("Shutdown")) return;
    
    if (kms_shutdown(0, 2, 2)) return;
    
    if (!winbar_settings->shutdown_command.empty()) {
        launch_command(winbar_settings->shutdown_command);
    }
    */
}

bool new_dbus_computer_restart() {
    return kde_shutdown_check_and_call("logoutAndReboot");
}

// All from: https://www.reddit.com/r/kde/comments/70hnzg/command_to_properly_shutdownreboot_kde_machine/
void dbus_computer_restart() {
    TRACY_ZONE;
    /*
    if (!dbus_connection_session) {
        if (!winbar_settings->restart_command.empty())
            launch_command(winbar_settings->restart_command);
        return;
    }
    
    if (new_dbus_computer_restart()) return;
    
    if (gnome_logoff("Reboot")) return;
    
    if (kms_shutdown(0, 1, 2)) return;
    
    if (!winbar_settings->restart_command.empty()) {
        launch_command(winbar_settings->restart_command);
    }
    */
}

void dbus_open_in_folder(std::string path) {
    TRACY_ZONE;
    if (path.empty()) return;
    if (!dbus_connection_session) return;

    DBusMessage *dbus_msg = dbus_message_new_method_call("org.freedesktop.FileManager1",
                                                         "/org/freedesktop/FileManager1",
                                                         "org.freedesktop.FileManager1",
                                                         "ShowItems");
    defer(dbus_message_unref(dbus_msg));

    DBusMessageIter iter;
    dbus_message_iter_init_append(dbus_msg, &iter);

    DBusMessageIter array_iter;
    dbus_message_iter_open_container(&iter, DBUS_TYPE_ARRAY, "s", &array_iter);

    dbus_message_iter_append_basic(&array_iter, DBUS_TYPE_STRING, &path);

    dbus_message_iter_close_container(&iter, &array_iter);

    const char *id = "";
    if (!dbus_message_append_args(dbus_msg, DBUS_TYPE_STRING, &id, DBUS_TYPE_INVALID)) {
        fprintf(stderr, "%s\n", "In \"dbus_open_in_folder\" couldn't append an argument to the DBus message.");
        return;
    }

    dbus_connection_send(dbus_connection_session, dbus_msg, NULL);
}

void network_manager_service_ended() {
    TRACY_ZONE;
    /*
    if (wifi_data) {
        for (auto l: wifi_data->links)
            delete l;
        wifi_data->links.clear();
        if (wifi_data->when_state_changed) {
            wifi_data->when_state_changed();
        }
    }
    if (dbus_connection_system == nullptr) return;
    binded_network_manager = false;
    */
}

void nm_timeout_reload() {
    TRACY_ZONE;
    /*
    static long start = app->current;
    start = app->current;
    for (auto t: app->timeouts)
        if (t->text == "network_manager_timeout")
            return;
    
    app_timeout_create(app, client_by_name(app, "taskbar"), 20, [](App *, AppClient *, Timeout *t, void *) {
        t->keep_running = true;
        if (app->current - start > 140) {
            t->keep_running = false;
            network_manager_service_get_all_devices();
        }
    }, nullptr, "network_manager_timeout");
    */
}

static DBusHandlerResult network_manager_device_signal_filter(DBusConnection *dbus_connection,
                                                              DBusMessage *message, void *user_data) {
    TRACY_ZONE;
    if (dbus_message_is_signal(message, "org.freedesktop.DBus.Properties", "PropertiesChanged")) {
        if (std::string(dbus_message_get_path(message)) == "/org/freedesktop/NetworkManager") {
            auto any = parse_iter_message(message);
            if (auto dict = std::any_cast<DbusDict>(&any)) {
                for (const auto &item: dict->map) {
                    if (auto str = std::any_cast<std::string>(&item.first)) {
                        if (*str == "ActiveConnections" || *str == "State") {
                            nm_timeout_reload();
                        }
                    }
                }
            }
            
            return DBUS_HANDLER_RESULT_HANDLED;
        }
    } else if (dbus_message_is_signal(message, "org.freedesktop.NetworkManager", "DeviceAdded")) {
        nm_timeout_reload();
        return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_signal(message, "org.freedesktop.NetworkManager", "DeviceRemoved")) {
        nm_timeout_reload();
        return DBUS_HANDLER_RESULT_HANDLED;
    }
    
    return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
}

DBusMessage *get_property(DBusConnection *connection, std::string bus_name, std::string path, std::string iface,
                          std::string property_name) {
    TRACY_ZONE;
    DBusMessage *get_serial_msg = dbus_message_new_method_call(bus_name.c_str(),
                                                               path.c_str(),
                                                               "org.freedesktop.DBus.Properties",
                                                               "Get");
    defer(dbus_message_unref(get_serial_msg));
    
    // Append String
    DBusMessageIter iter3;
    dbus_message_iter_init_append(get_serial_msg, &iter3);
    const char *interface_name = iface.c_str();
    dbus_message_iter_append_basic(&iter3, DBUS_TYPE_STRING, &interface_name);
    const char *property = property_name.c_str();
    dbus_message_iter_append_basic(&iter3, DBUS_TYPE_STRING, &property);
    
    DBusError error;
    dbus_error_init(&error);
    defer(dbus_error_free(&error));
    
    // Send the message
    DBusMessage *iface_reply = dbus_connection_send_with_reply_and_block(connection,
                                                                         get_serial_msg, 50, &error);
    if (dbus_error_is_set(&error)) {
        fprintf(stderr, "failed get: %s, error: %s\n", property_name.c_str(), error.message);
        return nullptr;
    }
    return iface_reply;
}

DBusMessage *get_property(std::string bus_name, std::string path, std::string iface, std::string property_name) {
    return get_property(dbus_connection_system, bus_name, path, iface, property_name);
}

std::string get_str_property(std::string bus_name, std::string path, std::string iface, std::string property_name) {
    TRACY_ZONE;
    Msg reply = {get_property(bus_name, path, iface, property_name)};
    if (!reply.msg)
        return "";
    std::any val = parse_message(reply.msg);
    if (auto str = std::any_cast<std::string>(&val))
        return *str;
    return "";
}

std::string get_arr_b_property(std::string bus_name, std::string path, std::string iface, std::string property_name) {
    TRACY_ZONE;
    Msg reply = {get_property(bus_name, path, iface, property_name)};
    if (!reply.msg)
        return "";
    std::ostringstream oss;
    std::any val = parse_message(reply.msg);
    if (auto arr = std::any_cast<DbusArray>(&val))
        for (const auto &element: arr->elements)
            if (auto byte = std::any_cast<uint8_t>(element))
                oss << (char) (byte);
    return oss.str();
}

dbus_int64_t get_boottime_millis() {
    TRACY_ZONE;
    struct timespec ts;
    if (clock_gettime(CLOCK_BOOTTIME, &ts) != 0) {
        perror("clock_gettime");
        return 0;
    }
    return (uint64_t(ts.tv_sec) * 1000) + (ts.tv_nsec / 1000000);
}

bool nm_scan_too_soon(std::string device_path) {
    TRACY_ZONE;
    dbus_int64_t time = get_num_property<dbus_int64_t>("org.freedesktop.NetworkManager", device_path.c_str(),
                                                       "org.freedesktop.NetworkManager.Device.Wireless", "LastScan");
    if (time == -1) // -1 means never scanned (or error)
        return false;
    
    dbus_int64_t delta_ms = get_boottime_millis() - time;
    return delta_ms < 60000;
}

void network_manager_request_scan(std::string device_path) {
    TRACY_ZONE;
    if (nm_scan_too_soon(device_path))
        return;
    
    DBusMessage *scan = dbus_message_new_method_call("org.freedesktop.NetworkManager",
                                                     device_path.c_str(),
                                                     "org.freedesktop.NetworkManager.Device.Wireless",
                                                     "RequestScan");
    defer(dbus_message_unref(scan));
    
    DBusMessageIter args;
    dbus_message_iter_init_append(scan, &args);
    DBusMessageIter dict_iter;
    dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "{sv}", &dict_iter);
    
    dbus_message_iter_close_container(&args, &dict_iter);
    
    // Send the message
    DBusMessage *iface_reply = dbus_connection_send_with_reply_and_block(dbus_connection_system,
                                                                         scan, 50, NULL);
    if (iface_reply)
        dbus_message_unref(iface_reply);
}

enum WIFISecurityMode : uint8_t {
    WIFI_SECURITY_NONE          /* @text: NONE */,
    WIFI_SECURITY_WPA_PSK       /* @text: WPA-PSK */,
    WIFI_SECURITY_SAE           /* @text: SAE */,
    WIFI_SECURITY_EAP           /* @text: EAP */,
};

/*! Error code: A recoverable, unexpected error occurred,
 * as defined by one of the following values */
typedef enum _WiFiErrorCode_t {
    WIFI_SSID_CHANGED,              /**< The SSID of the network changed */
    WIFI_CONNECTION_LOST,           /**< The connection to the network was lost */
    WIFI_CONNECTION_FAILED,         /**< The connection failed for an unknown reason */
    WIFI_CONNECTION_INTERRUPTED,    /**< The connection was interrupted */
    WIFI_INVALID_CREDENTIALS,       /**< The connection failed due to invalid credentials */
    WIFI_NO_SSID,                   /**< The SSID does not exist */
    WIFI_UNKNOWN,                   /**< Any other error */
    WIFI_AUTH_FAILED                /**< The connection failed due to auth failure */
} WiFiErrorCode_t;

// Enum 80211ApFlags
enum NM80211ApFlags {
    NM_802_11_AP_FLAGS_NONE = 0,
    NM_802_11_AP_FLAGS_PRIVACY = 1,
    NM_802_11_AP_FLAGS_WPS = 2,
    NM_802_11_AP_FLAGS_WPS_PBC = 4,
    NM_802_11_AP_FLAGS_WPS_PIN = 8,
};

enum NM80211ApSecurityFlags {
    NM_802_11_AP_SEC_NONE = 0,
    NM_802_11_AP_SEC_PAIR_WEP40 = 1,
    NM_802_11_AP_SEC_PAIR_WEP104 = 2,
    NM_802_11_AP_SEC_PAIR_TKIP = 4,
    NM_802_11_AP_SEC_PAIR_CCMP = 8,
    NM_802_11_AP_SEC_GROUP_WEP40 = 16,
    NM_802_11_AP_SEC_GROUP_WEP104 = 32,
    NM_802_11_AP_SEC_GROUP_TKIP = 64,
    NM_802_11_AP_SEC_GROUP_CCMP = 128,
    NM_802_11_AP_SEC_KEY_MGMT_PSK = 256,
    NM_802_11_AP_SEC_KEY_MGMT_802_1X = 512,
    NM_802_11_AP_SEC_KEY_MGMT_SAE = 1024,
    NM_802_11_AP_SEC_KEY_MGMT_OWE = 2048,
    NM_802_11_AP_SEC_KEY_MGMT_OWE_TM = 4096,
    NM_802_11_AP_SEC_KEY_MGMT_EAP_SUITE_B_192 = 8192
};

// Function to convert percentage (0-100) to dBm string
const char *convertPercentageToSignalStrengtStr(int percentage) {
    TRACY_ZONE;
    
    if (percentage <= 0 || percentage > 100) {
        return "";
    }
    
    /*
     * -30 dBm to -50 dBm: Excellent signal strength.
     * -50 dBm to -60 dBm: Very good signal strength.
     * -60 dBm to -70 dBm: Good signal strength; acceptable for basic internet browsing.
     * -70 dBm to -80 dBm: Weak signal; performance may degrade, slower speeds, and possible dropouts.
     * -80 dBm to -90 dBm: Very poor signal; likely unusable or highly unreliable.
     *  Below -90 dBm: Disconnected or too weak to establish a stable connection.
     */
    
    // dBm range: -30 dBm (strong) to -90 dBm (weak)
    const int max_dBm = -30;
    const int min_dBm = -90;
    int dBm_value = max_dBm + ((min_dBm - max_dBm) * (100 - percentage)) / 100;
    static char result[8] = {0};
    snprintf(result, sizeof(result), "%d", dBm_value);
    return result;
}

std::string getSecurityModeString(guint32 flag, guint32 wpaFlags, guint32 rsnFlags) {
    TRACY_ZONE;
    std::string securityStr = "[AP type: ";
    if (flag == NM_802_11_AP_FLAGS_NONE)
        securityStr += "NONE ";
    else {
        if ((flag & NM_802_11_AP_FLAGS_PRIVACY) != 0)
            securityStr += "PRIVACY ";
        if ((flag & NM_802_11_AP_FLAGS_WPS) != 0)
            securityStr += "WPS ";
        if ((flag & NM_802_11_AP_FLAGS_WPS_PBC) != 0)
            securityStr += "WPS_PBC ";
        if ((flag & NM_802_11_AP_FLAGS_WPS_PIN) != 0)
            securityStr += "WPS_PIN ";
    }
    securityStr += "] ";
    
    if (!(flag & NM_802_11_AP_FLAGS_PRIVACY) && (wpaFlags != NM_802_11_AP_SEC_NONE) &&
        (rsnFlags != NM_802_11_AP_SEC_NONE))
        securityStr += ("Encrypted: ");
    
    if ((flag & NM_802_11_AP_FLAGS_PRIVACY) && (wpaFlags == NM_802_11_AP_SEC_NONE)
        && (rsnFlags == NM_802_11_AP_SEC_NONE))
        securityStr += ("WEP ");
    if (wpaFlags != NM_802_11_AP_SEC_NONE)
        securityStr += ("WPA ");
    if ((rsnFlags & NM_802_11_AP_SEC_KEY_MGMT_PSK)
        || (rsnFlags & NM_802_11_AP_SEC_KEY_MGMT_802_1X)) {
        securityStr += ("WPA2 ");
    }
    if (rsnFlags & NM_802_11_AP_SEC_KEY_MGMT_SAE) {
        securityStr += ("WPA3 ");
    }
    if ((rsnFlags & NM_802_11_AP_SEC_KEY_MGMT_OWE)
        || (rsnFlags & NM_802_11_AP_SEC_KEY_MGMT_OWE_TM)) {
        securityStr += ("OWE ");
    }
    if ((wpaFlags & NM_802_11_AP_SEC_KEY_MGMT_802_1X)
        || (rsnFlags & NM_802_11_AP_SEC_KEY_MGMT_802_1X)) {
        securityStr += ("802.1X ");
    }
    
    if (securityStr.empty()) {
        securityStr = "None";
        return securityStr;
    }
    
    uint32_t flags[2] = {wpaFlags, rsnFlags};
    securityStr += "[WPA: ";
    
    for (int i = 0; i < 2; ++i) {
        if (flags[i] & NM_802_11_AP_SEC_PAIR_WEP40)
            securityStr += "pair_wep40 ";
        if (flags[i] & NM_802_11_AP_SEC_PAIR_WEP104)
            securityStr += "pair_wep104 ";
        if (flags[i] & NM_802_11_AP_SEC_PAIR_TKIP)
            securityStr += "pair_tkip ";
        if (flags[i] & NM_802_11_AP_SEC_PAIR_CCMP)
            securityStr += "pair_ccmp ";
        if (flags[i] & NM_802_11_AP_SEC_GROUP_WEP40)
            securityStr += "group_wep40 ";
        if (flags[i] & NM_802_11_AP_SEC_GROUP_WEP104)
            securityStr += "group_wep104 ";
        if (flags[i] & NM_802_11_AP_SEC_GROUP_TKIP)
            securityStr += "group_tkip ";
        if (flags[i] & NM_802_11_AP_SEC_GROUP_CCMP)
            securityStr += "group_ccmp ";
        if (flags[i] & NM_802_11_AP_SEC_KEY_MGMT_PSK)
            securityStr += "psk ";
        if (flags[i] & NM_802_11_AP_SEC_KEY_MGMT_802_1X)
            securityStr += "802.1X ";
        if (flags[i] & NM_802_11_AP_SEC_KEY_MGMT_SAE)
            securityStr += "sae ";
        if (flags[i] & NM_802_11_AP_SEC_KEY_MGMT_OWE)
            securityStr += "owe ";
        if (flags[i] & NM_802_11_AP_SEC_KEY_MGMT_OWE_TM)
            securityStr += "owe_transition_mode ";
        if (flags[i] & NM_802_11_AP_SEC_KEY_MGMT_EAP_SUITE_B_192)
            securityStr += "wpa-eap-suite-b-192 ";
        
        if (i == 0) {
            securityStr += "] [RSN: ";
        }
    }
    securityStr += "] ";
    return securityStr;
}


uint8_t wifiSecurityModeFromAp(const std::string &ssid, guint32 flags, guint32 wpaFlags, guint32 rsnFlags) {
    TRACY_ZONE;
    uint8_t security = WIFISecurityMode::WIFI_SECURITY_NONE;
    //printf("ap [%s] security str %s", ssid.c_str(), getSecurityModeString(flags, wpaFlags, rsnFlags).c_str());
    
    if ((flags != NM_802_11_AP_FLAGS_PRIVACY) && (wpaFlags == NM_802_11_AP_SEC_NONE) &&
        (rsnFlags == NM_802_11_AP_SEC_NONE)) // Open network
        security = WIFISecurityMode::WIFI_SECURITY_NONE;
    else if ((rsnFlags & NM_802_11_AP_SEC_KEY_MGMT_PSK) &&
             (rsnFlags & NM_802_11_AP_SEC_KEY_MGMT_SAE)) // WPA2/WPA3 Transition
        security = WIFISecurityMode::WIFI_SECURITY_WPA_PSK;
    else if (rsnFlags & NM_802_11_AP_SEC_KEY_MGMT_SAE)  // Pure WPA3 (SAE only): WPA3-Personal
        security = WIFISecurityMode::WIFI_SECURITY_SAE;
    else if (wpaFlags & NM_802_11_AP_SEC_KEY_MGMT_802_1X ||
             rsnFlags & NM_802_11_AP_SEC_KEY_MGMT_802_1X) // WPA2/WPA3 Enterprise: EAP present in either WPA or RSN
        security = WIFISecurityMode::WIFI_SECURITY_EAP;
    else
        security = WIFISecurityMode::WIFI_SECURITY_WPA_PSK; // WPA2-PSK
    
    return security;
}

void add_access_point(std::string device_path, std::string ap_path) {
    TRACY_ZONE;
    /*
    InterfaceLink *link = nullptr;
    for (auto l: wifi_data->links) {
        if (l->device_object_path == device_path) {
            link = l;
            break;
        }
    }
    if (!link)
        return;
    
    ScanResult result;
    //std::string interface;
    result.interface = link->interface;
    result.access_point = ap_path;
    
    
    std::string nm_bus = "org.freedesktop.NetworkManager";
    std::string nm_iface = "org.freedesktop.NetworkManager.AccessPoint";
    //std::string mac;
    result.mac = get_str_property(nm_bus, ap_path, nm_iface, "HwAddress");
    
    //std::string network_name;
    result.network_name = get_arr_b_property(nm_bus, ap_path, nm_iface, "Ssid");
    
    result.nm_flags = get_num_property<dbus_uint32_t>(nm_bus, ap_path, nm_iface, "Flags");
    result.nm_rsnFlags = get_num_property<dbus_uint32_t>(nm_bus, ap_path, nm_iface, "RsnFlags");
    result.nm_wpaFlags = get_num_property<dbus_uint32_t>(nm_bus, ap_path, nm_iface, "WpaFlags");
    
    uint8_t security = wifiSecurityModeFromAp(result.network_name, result.nm_flags, result.nm_wpaFlags,
                                              result.nm_rsnFlags);
    if (security != WIFI_SECURITY_NONE) {
        result.encr = 1;
        result.auth = AUTH_WPA2_PSK;
    }
    result.frequency = std::to_string(get_num_property<dbus_uint32_t>(nm_bus, ap_path, nm_iface, "Frequency"));
    result.connection_quality = convertPercentageToSignalStrengtStr(
            get_num_property<char>(nm_bus, ap_path, nm_iface, "Strength"));
    
    result.is_scan_result = true;
    
    link->results.push_back(result);
    */
}

void network_manager_service_get_all_access_points_of_device(std::string device_path) {
    TRACY_ZONE;
    DBusError error;
    dbus_error_init(&error);
    defer(dbus_error_free(&error));
    
    auto aps_message = get_property("org.freedesktop.NetworkManager", device_path,
                                    "org.freedesktop.NetworkManager.Device.Wireless", "AccessPoints");
    if (!aps_message)
        return;
    defer(dbus_message_unref(aps_message));
    
    DBusMessageIter msg_iter;
    if (!dbus_message_iter_init(aps_message, &msg_iter)) {
        fprintf(stderr, "Message has no arguments!\n");
        return;
    }
    
    if (dbus_message_iter_get_arg_type(&msg_iter) != DBUS_TYPE_VARIANT) {
        fprintf(stderr, "Unexpected argument type: %c\n", dbus_message_iter_get_arg_type(&msg_iter));
        return;
    }
    
    DBusMessageIter variant_iter;
    dbus_message_iter_recurse(&msg_iter, &variant_iter);
    
    if (dbus_message_iter_get_arg_type(&variant_iter) != DBUS_TYPE_ARRAY) {
        fprintf(stderr, "Variant does not contain array, type: %c\n", dbus_message_iter_get_arg_type(&variant_iter));
        return;
    }
    DBusMessageIter array_iter;
    dbus_message_iter_recurse(&variant_iter, &array_iter);
    while (dbus_message_iter_get_arg_type(&array_iter) == DBUS_TYPE_OBJECT_PATH) {
        const char *ap_path = nullptr;
        dbus_message_iter_get_basic(&array_iter, &ap_path);
        add_access_point(device_path, ap_path);
        
        dbus_message_iter_next(&array_iter);
    }
}

void update_device_results_based_on_active_connection_info(std::string active_connection_path) {
    TRACY_ZONE;
    /*
    // SpecificOption property tells me what result it applies to
    Msg ap_reply = {get_property("org.freedesktop.NetworkManager", active_connection_path,
                                 "org.freedesktop.NetworkManager.Connection.Active", "SpecificObject")};
    Msg settings_reply = {get_property("org.freedesktop.NetworkManager", active_connection_path,
                                       "org.freedesktop.NetworkManager.Connection.Active", "Connection")};
    if (!ap_reply.msg || !settings_reply.msg)
        return;
    
    auto ap_any = parse_message(ap_reply.msg);
    auto settings_any = parse_message(settings_reply.msg);
    if (auto access_point = std::any_cast<std::string>(&ap_any)) {
        if (auto settings_path = std::any_cast<std::string>(&settings_any)) {
            for (auto l: wifi_data->links) {
                for (auto &item: l->results) {
                    if (item.access_point == *access_point) {
                        item.saved_network = true;
                        if (std::find(item.active_connections.begin(), item.active_connections.end(), *access_point) ==
                            item.active_connections.end()) {
                            item.active_connections.push_back(*access_point);
                        }
                        if (std::find(item.settings_paths.begin(), item.settings_paths.end(), *settings_path) ==
                            item.settings_paths.end()) {
                            item.settings_paths.push_back(*settings_path);
                        }
                    }
                }
            }
        }
    }
    */
}

void network_manager_update_active_connections() {
    TRACY_ZONE;
    /*
    auto reply = sys_method_call("org.freedesktop.NetworkManager",
                                 "/org/freedesktop",
                                 "org.freedesktop.DBus.ObjectManager",
                                 "GetManagedObjects");
    if (!reply.msg)
        return;
    
    for (auto l: wifi_data->links) {
        for (auto &item: l->results) {
            item.active_connections.clear();
        }
    }
    
    std::any val = parse_message(reply.msg);
    if (auto dict = std::any_cast<DbusDict>(&val)) {
        for (const auto &item: dict->map) {
            if (auto object_path = std::any_cast<std::string>(&item.first)) {
                if (object_path->find("/org/freedesktop/NetworkManager/ActiveConnection/") != std::string::npos) {
                    update_device_results_based_on_active_connection_info(*object_path);
                }
            }
        }
    }
    */
}

void network_manager_service_get_all_devices() {
    TRACY_ZONE;
    /*
    DBusError error;
    dbus_error_init(&error);
    defer(dbus_error_free(&error));
    
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.freedesktop.NetworkManager",
                                                         "/org/freedesktop/NetworkManager",
                                                         "org.freedesktop.NetworkManager",
                                                         "GetAllDevices");
    defer(dbus_message_unref(dbus_msg));
    DBusMessage *devices_reply = dbus_connection_send_with_reply_and_block(dbus_connection_system, dbus_msg, 16.6 * 5,
                                                                           &error);
    if (dbus_error_is_set(&error)) {
        std::cerr << "Failed to get NetworkManager devices: " << error.message << std::endl;
        dbus_error_free(&error);
        return;
    }
    defer(dbus_message_unref(devices_reply));
    
    DBusMessageIter iter;
    DBusMessageIter array_iter;
    
    if (!dbus_message_iter_init(devices_reply, &iter)) {
        printf("Message has no arguments!\n");
        return;
    }
    
    if (dbus_message_iter_get_arg_type(&iter) != DBUS_TYPE_ARRAY) {
        printf("Message argument is not an array!\n");
        return;
    }
    
    dbus_message_iter_recurse(&iter, &array_iter);
    
    for (auto links: wifi_data->links)
        delete links;
    wifi_data->links.clear();
    
    while (dbus_message_iter_get_arg_type(&array_iter) != DBUS_TYPE_INVALID) {
        if (dbus_message_iter_get_arg_type(&array_iter) == DBUS_TYPE_OBJECT_PATH) {
            const char *object_path;
            dbus_message_iter_get_basic(&array_iter, &object_path);
            
            DBusMessage *dbus_msg = dbus_message_new_method_call("org.freedesktop.NetworkManager",
                                                                 object_path,
                                                                 "org.freedesktop.DBus.Introspectable",
                                                                 "Introspect");
            dbus_error_init(&error);
            
            defer(dbus_message_unref(dbus_msg));
            DBusMessage *dbus_reply = dbus_connection_send_with_reply_and_block(dbus_connection_system, dbus_msg, 50,
                                                                                &error);
            
            if (dbus_error_is_set(&error)) {
                std::cerr << "Failed to get Device xml: " << error.message << std::endl;
                dbus_error_free(&error);
                return;
            }
            
            if (dbus_reply) {
                defer(dbus_message_unref(dbus_reply));
                
                const char *output;
                if (dbus_message_get_args(dbus_reply, NULL, DBUS_TYPE_STRING, &output, DBUS_TYPE_INVALID)) {
                    std::string xml(output);
                    
                    //if (xml.find("org.freedesktop.NetworkManager.Device.Wireless") != std::string::npos) {
                    std::string interface = get_str_property("org.freedesktop.NetworkManager", object_path, "org.freedesktop.NetworkManager.Device", "Interface");

                    if (!interface.empty()) {
                        auto link = new InterfaceLink;
                        link->interface = interface;
                        link->device_object_path = object_path;
                        wifi_data->links.push_back(link);
                        wifi_data->seen_interfaces.emplace_back(interface);
                        //winbar_settings->set_preferred_interface(interface);

                        network_manager_service_get_all_access_points_of_device(object_path);
                    }
                    //}
                }
            }
        } else {
            printf("Unexpected type in array: %c\n", dbus_message_iter_get_arg_type(&array_iter));
        }
        
        dbus_message_iter_next(&array_iter);
    }
    
    // Determine if links->results are saved config via searching all active_connections info and seeing if they corrolate
    network_manager_update_active_connections();
    if (wifi_data->when_state_changed) {
        wifi_data->when_state_changed();
    }
    */
}

void network_manager_service_started() {
    TRACY_ZONE;
    if (dbus_connection_system == nullptr) return;
    binded_network_manager = true;
    
    // Watch for device added and removed events
    dbus_bus_add_match(dbus_connection_system,
                       "type='signal',interface='org.freedesktop.NetworkManager',member='DeviceAdded'",
                       NULL);
    dbus_bus_add_match(dbus_connection_system,
                       "type='signal',interface='org.freedesktop.NetworkManager',member='DeviceRemoved'",
                       NULL);
    DBusError error;
    dbus_error_init(&error);
    defer(dbus_error_free(&error));
    dbus_bus_add_match(dbus_connection_system,
                       ("type='signal',"
                        "sender='org.freedesktop.NetworkManager',"
                        "interface='org.freedesktop.DBus.Properties',"
                        "member='PropertiesChanged',"
                        "path='" + std::string("/org/freedesktop/NetworkManager") + "'").c_str(),
                       &error);
    if (dbus_error_is_set(&error)) {
        fprintf(stderr, "error: %s\n%s\n",
                error.name, error.message);
        dbus_error_free(&error);
    }
    
    dbus_bus_add_match(dbus_connection_system,
                       "type='signal',"
                       "sender='org.freedesktop.NetworkManager',"
                       "interface='org.freedesktop.DBus.ObjectManager',"
                       "member='InterfacesAdded'",
                       &error);
    if (dbus_error_is_set(&error)) {
        fprintf(stderr, "Couldn't watch signal InterfacesAdded because: %s\n%s\n",
                error.name, error.message);
        dbus_error_free(&error);
    }
    dbus_bus_add_match(dbus_connection_system,
                       "type='signal',"
                       "sender='org.freedesktop.NetworkManager',"
                       "interface='org.freedesktop.DBus.ObjectManager',"
                       "member='InterfacesRemoved'",
                       &error);
    if (dbus_error_is_set(&error)) {
        fprintf(stderr, "Couldn't watch signal InterfacesRemoved because: %s\n%s\n",
                error.name, error.message);
        dbus_error_free(&error);
    }
    
    if (!registered_network_manager_filter)
        registered_network_manager_filter = dbus_connection_add_filter(dbus_connection_system, network_manager_device_signal_filter, nullptr, nullptr);
    
    network_manager_service_get_all_devices();
}

/*************************************************
 *
 * Talking with org.bluez
 *
 *************************************************/

// The agent is made on dbus, and then attached to the org.bluez service. This us removing it from org.bluez not dbus.
void unregister_agent_with_bluez() {
    TRACY_ZONE;
    if (dbus_connection_system == nullptr) return;
    registered_with_bluez = false;
    
    const char *agent_path = "/winbar/bluetooth";
    DBusError error;
    dbus_error_init(&error);
    defer(dbus_error_free(&error));
    
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.bluez",
                                                         "/org/bluez",
                                                         "org.bluez.AgentManager1",
                                                         "UnregisterAgent");
    defer(dbus_message_unref(dbus_msg));
    dbus_message_append_args(dbus_msg, DBUS_TYPE_OBJECT_PATH, &agent_path, DBUS_TYPE_INVALID);
    DBusMessage *reply = dbus_connection_send_with_reply_and_block(dbus_connection_system, dbus_msg, 500, &error);
    if (dbus_error_is_set(&error)) {
        std::cerr << "Failed to unregister agent: " << error.message << std::endl;
        dbus_error_free(&error);
        return;
    }
    defer(dbus_message_unref(reply));
}

bool dbus_bluetooth_agent_ready() {
    return registered_with_bluez;
}

bool become_default_bluetooth_agent() {
    TRACY_ZONE;
    if (dbus_connection_system == nullptr) return false;
    if (!registered_with_bluez) return false;
    
    const char *agent_path = "/winbar/bluetooth";
    DBusError error;
    dbus_error_init(&error);
    defer(dbus_error_free(&error));
    
    // become default agent by callilng RequestDefaultAgent
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.bluez",
                                                         "/org/bluez",
                                                         "org.bluez.AgentManager1",
                                                         "RequestDefaultAgent");
    defer(dbus_message_unref(dbus_msg));
    
    dbus_message_append_args(dbus_msg, DBUS_TYPE_OBJECT_PATH, &agent_path, DBUS_TYPE_INVALID);
    DBusMessage *reply = dbus_connection_send_with_reply_and_block(dbus_connection_system, dbus_msg, 500, &error);
    if (dbus_error_is_set(&error)) {
        std::cerr << "Failed to become default agent: " << error.message << std::endl;
        dbus_error_free(&error);
        return false;
    }
    defer(dbus_message_unref(reply));
    return true;
}

DBusHandlerResult bluetooth_agent_message(DBusConnection *conn, DBusMessage *message, void *user_data) {
    TRACY_ZONE;
    if (dbus_message_is_method_call(message, "org.bluez.Agent1", "Release")) {
        registered_with_bluez = false;
        bluetooth_wants_response_from_user(new BluetoothRequest(conn, nullptr, "Cancelled"));
        auto reply = dbus_message_new_method_return(message);
        dbus_connection_send(conn, reply, nullptr);
        dbus_message_unref(reply);
        return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_method_call(message, "org.bluez.Agent1", "RequestPinCode")) {
        DBusMessageIter args;
        dbus_message_iter_init(message, &args);
        
        if (dbus_message_iter_get_arg_type(&args) != DBUS_TYPE_OBJECT_PATH)
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        
        char const *device_object_path;
        dbus_message_iter_get_basic(&args, &device_object_path);
        
        auto br = new BluetoothRequest(conn, message, "RequestPinCode");
        br->object_path = device_object_path;
        bluetooth_wants_response_from_user(br);
        
        return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_method_call(message, "org.bluez.Agent1", "DisplayPinCode")) {
        DBusMessageIter args;
        dbus_message_iter_init(message, &args);
        
        if (dbus_message_iter_get_arg_type(&args) != DBUS_TYPE_OBJECT_PATH)
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        
        char const *device_object_path;
        dbus_message_iter_get_basic(&args, &device_object_path);
        
        dbus_message_iter_next(&args);
        
        if (dbus_message_iter_get_arg_type(&args) != DBUS_TYPE_STRING)
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        
        char const *pin_code;
        dbus_message_iter_get_basic(&args, &pin_code);
        
        auto br = new BluetoothRequest(conn, message, "DisplayPinCode");
        br->object_path = device_object_path;
        br->pin = pin_code;
        bluetooth_wants_response_from_user(br);
        
        return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_method_call(message, "org.bluez.Agent1", "RequestPasskey")) {
        DBusMessageIter args;
        dbus_message_iter_init(message, &args);
        
        if (dbus_message_iter_get_arg_type(&args) != DBUS_TYPE_OBJECT_PATH)
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        
        char const *device_object_path;
        dbus_message_iter_get_basic(&args, &device_object_path);
        
        auto br = new BluetoothRequest(conn, message, "RequestPasskey");
        br->object_path = device_object_path;
        bluetooth_wants_response_from_user(br);
        
        return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_method_call(message, "org.bluez.Agent1", "DisplayPasskey")) {
        DBusMessageIter args;
        dbus_message_iter_init(message, &args);
        
        if (dbus_message_iter_get_arg_type(&args) != DBUS_TYPE_OBJECT_PATH)
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        
        char const *device_object_path;
        dbus_message_iter_get_basic(&args, &device_object_path);
        dbus_message_iter_next(&args);
        
        if (dbus_message_iter_get_arg_type(&args) != DBUS_TYPE_UINT32)
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        
        uint32_t passkey = 0;
        dbus_message_iter_get_basic(&args, &passkey);
        dbus_message_iter_next(&args);
        
        if (dbus_message_iter_get_arg_type(&args) != DBUS_TYPE_UINT16)
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        
        uint16_t entered = 0;
        dbus_message_iter_get_basic(&args, &entered);
        
        auto br = new BluetoothRequest(conn, message, "DisplayPasskey");
        br->object_path = device_object_path;
        br->pin = std::to_string(passkey);
        br->pin.insert(0, 6 - br->pin.length(), '0');
        
        bluetooth_wants_response_from_user(br);
        
        return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_method_call(message, "org.bluez.Agent1", "RequestConfirmation")) {
        DBusMessageIter args;
        dbus_message_iter_init(message, &args);
        
        if (dbus_message_iter_get_arg_type(&args) != DBUS_TYPE_OBJECT_PATH)
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        
        char const *device_object_path;
        dbus_message_iter_get_basic(&args, &device_object_path);
        dbus_message_iter_next(&args);
        
        if (dbus_message_iter_get_arg_type(&args) != DBUS_TYPE_UINT32)
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        
        uint32_t passkey = 0;
        dbus_message_iter_get_basic(&args, &passkey);
        
        auto br = new BluetoothRequest(conn, message, "RequestConfirmation");
        br->object_path = device_object_path;
        br->pin = std::to_string(passkey);
        br->pin.insert(0, 6 - br->pin.length(), '0');
        
        bluetooth_wants_response_from_user(br);
        
        return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_method_call(message, "org.bluez.Agent1", "RequestAuthorization")) {
        DBusMessageIter args;
        dbus_message_iter_init(message, &args);
        
        if (dbus_message_iter_get_arg_type(&args) != DBUS_TYPE_OBJECT_PATH)
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        
        char const *device_object_path;
        dbus_message_iter_get_basic(&args, &device_object_path);
        
        auto br = new BluetoothRequest(conn, message, "RequestAuthorization");
        br->object_path = device_object_path;
        bluetooth_wants_response_from_user(br);
        
        return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_method_call(message, "org.bluez.Agent1", "AuthorizeService")) {
        const char *device_path, *uuid;
        if (!dbus_message_get_args(message, nullptr, DBUS_TYPE_OBJECT_PATH, &device_path,
            DBUS_TYPE_STRING, &uuid, DBUS_TYPE_INVALID)) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        auto request = new BluetoothRequest(conn, message, "AuthorizeService");
        request->object_path = device_path;
        bluetooth_wants_response_from_user(request);
        return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_method_call(message, "org.bluez.Agent1", "Cancel")) {
        auto br = new BluetoothRequest(conn, message, "Cancelled");
        
        bluetooth_wants_response_from_user(br);
        
        return DBUS_HANDLER_RESULT_HANDLED;
    }
    
    return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
}

void register_agent_if_needed() {
    TRACY_ZONE;
    if (dbus_connection_system == nullptr) return;
    if (registered_with_bluez) return;
    
    static const DBusObjectPathVTable agent_vtable = {
            .message_function = &bluetooth_agent_message,
    };
    
    if (!registered_bluetooth_agent && !dbus_connection_register_object_path(dbus_connection_system, "/winbar/bluetooth", &agent_vtable, nullptr)) {
        fprintf(stdout, "%s\n",
                "Error registering object path /winbar/bluetooth on NameAcquired signal");
        return;
    } else {
        registered_bluetooth_agent = true;
    }
    
    const char *agent_path = "/winbar/bluetooth";
    DBusError error;
    dbus_error_init(&error);
    defer(dbus_error_free(&error));
    
    {
        DBusMessage *dbus_msg = dbus_message_new_method_call("org.bluez",
                                                             "/org/bluez",
                                                             "org.bluez.AgentManager1",
                                                             "RegisterAgent");
        defer(dbus_message_unref(dbus_msg));
        
        const char *capability = "KeyboardDisplay";
        dbus_message_append_args(dbus_msg, DBUS_TYPE_OBJECT_PATH, &agent_path, DBUS_TYPE_STRING, &capability,
                                 DBUS_TYPE_INVALID);
        
        DBusMessage *reply = dbus_connection_send_with_reply_and_block(dbus_connection_system, dbus_msg, 500, &error);
        if (dbus_error_is_set(&error)) {
            std::cerr << "Failed to register agent: " << error.message << std::endl;
            dbus_error_free(&error);
            return;
        }
        defer(dbus_message_unref(reply));
    }
    registered_with_bluez = true;
    
    update_devices();
}

void unregister_agent_if_needed() {
    TRACY_ZONE;
    if (!dbus_connection_system) return;
    if (registered_bluetooth_agent) {
        dbus_connection_unregister_object_path(dbus_connection_system, "/winbar/bluetooth");
        registered_bluetooth_agent = false;
    }
    if (registered_with_bluez) unregister_agent_with_bluez();
    registered_with_bluez = false;
    for (auto interface : bluetooth_interfaces) {
        delete interface;
    }
    bluetooth_interfaces.clear();
}

void update_upower_battery();

static bool bluetooth_parse_properties(BluetoothInterface *interface, DBusMessageIter properties) {
    TRACY_ZONE;
    if (dbus_message_iter_get_arg_type(&properties) != DBUS_TYPE_ARRAY) return false;
    bool changed = false;
    auto assign = [&changed](auto &target, const auto &value) {
        if (target != value) {
            target = value;
            changed = true;
        }
    };
    DBusMessageIter entries;
    dbus_message_iter_recurse(&properties, &entries);
    while (dbus_message_iter_get_arg_type(&entries) == DBUS_TYPE_DICT_ENTRY) {
        DBusMessageIter entry, value;
        dbus_message_iter_recurse(&entries, &entry);
        const char *key = nullptr;
        if (dbus_message_iter_get_arg_type(&entry) != DBUS_TYPE_STRING) break;
        dbus_message_iter_get_basic(&entry, &key);
        dbus_message_iter_next(&entry);
        if (dbus_message_iter_get_arg_type(&entry) != DBUS_TYPE_VARIANT) break;
        dbus_message_iter_recurse(&entry, &value);
        const std::string property(key);
        const int type = dbus_message_iter_get_arg_type(&value);
        auto device = dynamic_cast<Device *>(interface);
        auto adapter = dynamic_cast<Adapter *>(interface);
        if (type == DBUS_TYPE_STRING || type == DBUS_TYPE_OBJECT_PATH) {
            const char *text;
            dbus_message_iter_get_basic(&value, &text);
            if (property == "Address") assign(interface->mac_address, text);
            else if (property == "Name") assign(interface->name, text);
            else if (property == "Alias") assign(interface->alias, text);
            else if (device && property == "Icon") assign(device->icon, text);
            else if (device && property == "Adapter") assign(device->adapter, text);
        } else if (type == DBUS_TYPE_BOOLEAN) {
            dbus_bool_t enabled;
            dbus_message_iter_get_basic(&value, &enabled);
            if (adapter && property == "Powered") assign(adapter->powered, enabled);
            else if (adapter && property == "Discovering") assign(adapter->discovering, enabled);
            else if (device && property == "Paired") assign(device->paired, enabled);
            else if (device && property == "Connected") assign(device->connected, enabled);
            else if (device && property == "Bonded") assign(device->bonded, enabled);
            else if (device && property == "Trusted") assign(device->trusted, enabled);
        } else if (device && property == "Percentage" && type == DBUS_TYPE_BYTE) {
            unsigned char percentage;
            dbus_message_iter_get_basic(&value, &percentage);
            assign(device->percentage, std::to_string(percentage));
        }
        dbus_message_iter_next(&entries);
    }
    return changed;
}

void parse_and_add_or_update_interface(DBusMessageIter iter2) {
    TRACY_ZONE;
    if (dbus_message_iter_get_arg_type(&iter2) != DBUS_TYPE_OBJECT_PATH) return;
    const char *object_path;
    dbus_message_iter_get_basic(&iter2, &object_path);
    dbus_message_iter_next(&iter2);
    if (dbus_message_iter_get_arg_type(&iter2) != DBUS_TYPE_ARRAY) return;
    // Device1 must be created before applying Battery1, regardless of dictionary order.
    for (int pass = 0; pass < 2; ++pass) {
        DBusMessageIter entries;
        dbus_message_iter_recurse(&iter2, &entries);
        while (dbus_message_iter_get_arg_type(&entries) == DBUS_TYPE_DICT_ENTRY) {
            DBusMessageIter entry;
            dbus_message_iter_recurse(&entries, &entry);
            const char *name;
            dbus_message_iter_get_basic(&entry, &name);
            const bool adapter = std::string(name) == "org.bluez.Adapter1";
            const bool device = std::string(name) == "org.bluez.Device1";
            const bool battery = std::string(name) == "org.bluez.Battery1";
            if ((pass == 0 && (adapter || device)) || (pass == 1 && battery)) {
                BluetoothInterface *interface = nullptr;
                for (auto existing : bluetooth_interfaces)
                    if (existing->object_path == object_path) interface = existing;
                if (!interface && !battery) {
                    interface = adapter ? static_cast<BluetoothInterface *>(new Adapter(object_path)) : new Device(object_path);
                    bluetooth_interfaces.push_back(interface);

                }
                dbus_message_iter_next(&entry);
                if (interface) bluetooth_parse_properties(interface, entry);
            }
            dbus_message_iter_next(&entries);
        }
    }
}

static void on_get_managed_objects_response(DBusPendingCall *call, void *) {
    TRACY_ZONE;
    DBusMessage *dbus_reply = dbus_pending_call_steal_reply(call);
    defer(dbus_message_unref(dbus_reply));
    
    if (dbus_message_get_type(dbus_reply) == DBUS_MESSAGE_TYPE_ERROR) {
        fprintf(stderr, "Error getting managed objects: %s\n", dbus_message_get_error_name(dbus_reply));
        return;
    } else {
        DBusMessageIter iter0;
        if (!dbus_message_iter_init(dbus_reply, &iter0)) return;
        
        while (dbus_message_iter_get_arg_type(&iter0) == DBUS_TYPE_ARRAY) {
            DBusMessageIter iter1;
            dbus_message_iter_recurse(&iter0, &iter1);
            
            while (dbus_message_iter_get_arg_type(&iter1) == DBUS_TYPE_DICT_ENTRY) {
                DBusMessageIter iter2;
                dbus_message_iter_recurse(&iter1, &iter2);
                
                parse_and_add_or_update_interface(iter2);
                
                dbus_message_iter_next(&iter1);
            }
            
            dbus_message_iter_next(&iter0);
        }
    }
    if (on_any_bluetooth_property_changed)
        on_any_bluetooth_property_changed();
}

void update_devices() {
    TRACY_ZONE;
    // Call GetManagedObjects
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.bluez",
                                                         "/",
                                                         "org.freedesktop.DBus.ObjectManager",
                                                         "GetManagedObjects");
    defer(dbus_message_unref(dbus_msg));
    
    DBusError error;
    dbus_error_init(&error);
    defer(dbus_error_free(&error));
    
    DBusPendingCall *pending = nullptr;
    defer(if (pending) dbus_pending_call_unref(pending));
    if (!dbus_connection_system || !send_with_tracked_reply(dbus_connection_system, dbus_msg, &pending,
                                         DBUS_TIMEOUT_USE_DEFAULT) || !pending) {
        fprintf(stderr, "Not enough memory available to create message for interface: %s\n",
                dbus_message_get_interface(dbus_msg));
        return;
    }
    if (!dbus_pending_call_set_notify(pending, on_get_managed_objects_response, nullptr, nullptr)) {
        fprintf(stderr, "Not enough memory available to set notification function for interface: %s\n",
                dbus_message_get_interface(dbus_msg));
        return;
    }
}

// remove trailing new lines and whitespace
static std::string
trim(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == ' ' || s.back() == '\t'))
        s.pop_back();
    return s;
}

static void general_response(DBusPendingCall *call, void *user_data) {
    TRACY_ZONE;
    // cast user_data to void (*function)(bool, std::string)
    auto callback_info = (BluetoothCallbackInfo *) user_data;
    
    DBusMessage *dbus_reply = dbus_pending_call_steal_reply(call);
    defer(dbus_message_unref(dbus_reply));
    
    if (dbus_message_get_type(dbus_reply) == DBUS_MESSAGE_TYPE_ERROR) {
        fprintf(stderr, "Error setting power: %s\n", dbus_message_get_error_name(dbus_reply));
        if (callback_info->function) {
            callback_info->succeeded = false;
            callback_info->message = dbus_message_get_error_name(dbus_reply);
            DBusMessageIter iter;
            if (dbus_message_iter_init(dbus_reply, &iter)) {
                if (dbus_message_iter_get_arg_type(&iter) == DBUS_TYPE_STRING) {
                    char *error_message;
                    dbus_message_iter_get_basic(&iter, &error_message);
                    callback_info->message += ": ";
                    callback_info->message += error_message;
                    callback_info->message = trim(callback_info->message);
                }
            }
            callback_info->function(callback_info);
        }
    } else {
        if (callback_info->function) {
            callback_info->succeeded = true;
            callback_info->function(callback_info);
        }
    }
}

void submit_message(DBusMessage *dbus_msg, BluetoothCallbackInfo *callback_info) {
    TRACY_ZONE;
    DBusPendingCall *pending = nullptr;
    // Pairing may require the user to type a code on another device.
    int timeout = callback_info->command == "Pair" ? 120000 : 25000;
    if (!dbus_connection_system ||
        !send_with_tracked_reply(dbus_connection_system, dbus_msg, &pending, timeout) || !pending) {
        callback_info->message = "Could not send the Bluetooth request";
        if (callback_info->function) callback_info->function(callback_info);
        delete callback_info;
        return;
    }
    if (!dbus_pending_call_set_notify(pending, general_response, callback_info, [](void *data) { delete static_cast<BluetoothCallbackInfo *>(data); })) {
        dbus_pending_call_cancel(pending);
        callback_info->message = "Could not track the Bluetooth request";
        if (callback_info->function) callback_info->function(callback_info);
        delete callback_info;
    }
    dbus_pending_call_unref(pending);
}

void set_bool_property(bool from_device, const std::string &object_path, const std::string &property_name, bool value,
                       BluetoothCallbackInfo *callback_info) {
    TRACY_ZONE;
    // Set the Connected property to true
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.bluez",
                                                         object_path.c_str(),
                                                         "org.freedesktop.DBus.Properties",
                                                         "Set");
    defer(dbus_message_unref(dbus_msg));
    
    // Append String, String, Variant Bool
    DBusMessageIter iter0;
    dbus_message_iter_init_append(dbus_msg, &iter0);
    
    const char *device_interface = "org.bluez.Device1";
    const char *adapter_interface = "org.bluez.Adapter1";
    if (from_device)
        dbus_message_iter_append_basic(&iter0, DBUS_TYPE_STRING, &device_interface);
    else
        dbus_message_iter_append_basic(&iter0, DBUS_TYPE_STRING, &adapter_interface);
    
    const char *property = property_name.c_str();
    dbus_message_iter_append_basic(&iter0, DBUS_TYPE_STRING, &property);
    
    DBusMessageIter iter1;
    dbus_message_iter_open_container(&iter0, DBUS_TYPE_VARIANT, "b", &iter1);
    dbus_bool_t val = value;
    dbus_message_iter_append_basic(&iter1, DBUS_TYPE_BOOLEAN, &val);
    dbus_message_iter_close_container(&iter0, &iter1);
    
    submit_message(dbus_msg, callback_info);
}

void Device::connect(void (*function)(BluetoothCallbackInfo *)) {
    TRACY_ZONE;
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.bluez",
                                                         object_path.c_str(),
                                                         "org.bluez.Device1",
                                                         "Connect");
    defer(dbus_message_unref(dbus_msg));
    submit_message(dbus_msg, new BluetoothCallbackInfo(this, "Connect", function));
}

void Device::disconnect(void (*function)(BluetoothCallbackInfo *)) {
    TRACY_ZONE;
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.bluez",
                                                         object_path.c_str(),
                                                         "org.bluez.Device1",
                                                         "Disconnect");
    defer(dbus_message_unref(dbus_msg));
    submit_message(dbus_msg, new BluetoothCallbackInfo(this, "Disconnect", function));
}

void Device::trust(void (*function)(BluetoothCallbackInfo *)) {
    set_bool_property(true, object_path, "Trusted", true, new BluetoothCallbackInfo(this, "Trust", function));
}

void Device::untrust(void (*function)(BluetoothCallbackInfo *)) {
    set_bool_property(true, object_path, "Trusted", false, new BluetoothCallbackInfo(this, "Untrust", function));
}

void Device::pair(void (*function)(BluetoothCallbackInfo *)) {
    TRACY_ZONE;
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.bluez",
                                                         object_path.c_str(),
                                                         "org.bluez.Device1",
                                                         "Pair");
    defer(dbus_message_unref(dbus_msg));
    submit_message(dbus_msg, new BluetoothCallbackInfo(this, "Pair", function));
}

void Device::cancel_pair(void (*function)(BluetoothCallbackInfo *)) {
    TRACY_ZONE;
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.bluez",
                                                         object_path.c_str(),
                                                         "org.bluez.Device1",
                                                         "CancelPairing");
    defer(dbus_message_unref(dbus_msg));
    submit_message(dbus_msg, new BluetoothCallbackInfo(this, "Cancel Pair", function));
}

void Device::unpair(void (*function)(BluetoothCallbackInfo *)) {
    TRACY_ZONE;
    for (auto &interface: bluetooth_interfaces) {
        if (interface->object_path == this->adapter) {
            // Unpair message
            DBusMessage *dbus_msg = dbus_message_new_method_call("org.bluez",
                                                                 interface->object_path.c_str(),
                                                                 "org.bluez.Adapter1",
                                                                 "RemoveDevice");
            defer(dbus_message_unref(dbus_msg));
            
            // Append String
            DBusMessageIter iter0;
            dbus_message_iter_init_append(dbus_msg, &iter0);
            const char *device = this->object_path.c_str();
            dbus_message_iter_append_basic(&iter0, DBUS_TYPE_OBJECT_PATH, &device);
            
            submit_message(dbus_msg, new BluetoothCallbackInfo(this, "Unpair", function));
            return;
        }
    }
    BluetoothCallbackInfo result(this, "Unpair", function);
    result.message = "The Bluetooth adapter is no longer available";
    if (function) function(&result);
}

void Adapter::scan_on(void (*function)(BluetoothCallbackInfo *)) {
    TRACY_ZONE;
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.bluez",
                                                         object_path.c_str(),
                                                         "org.bluez.Adapter1",
                                                         "StartDiscovery");
    defer(dbus_message_unref(dbus_msg));
    submit_message(dbus_msg, new BluetoothCallbackInfo(this, "Scan On", function));
}

void Adapter::scan_off(void (*function)(BluetoothCallbackInfo *)) {
    TRACY_ZONE;
    DBusMessage *dbus_msg = dbus_message_new_method_call("org.bluez",
                                                         object_path.c_str(),
                                                         "org.bluez.Adapter1",
                                                         "StopDiscovery");
    defer(dbus_message_unref(dbus_msg));
    submit_message(dbus_msg, new BluetoothCallbackInfo(this, "Scan Off", function));
}

void Adapter::power_on(void (*function)(BluetoothCallbackInfo *)) {
    set_bool_property(false, object_path, "Powered", true, new BluetoothCallbackInfo(this, "Power On", function));
}

void Adapter::power_off(void (*function)(BluetoothCallbackInfo *)) {
    set_bool_property(false, object_path, "Powered", false, new BluetoothCallbackInfo(this, "Power Off", function));
}

void (*on_any_bluetooth_property_changed)() = nullptr;

BluetoothCallbackInfo::BluetoothCallbackInfo(BluetoothInterface *blue_interface, std::string command,
                                             void (*function)(BluetoothCallbackInfo *)) {
    TRACY_ZONE;
    this->mac_address = blue_interface->mac_address;
    this->object_path = blue_interface->object_path;
    this->command = command;
    this->function = function;
}

/*************************************************
 *
 * Talking with org.freedesktop.UPower
 *
 *************************************************/

bool iequals(const std::string &a, const std::string &b) {
    TRACY_ZONE;
    unsigned int sz = a.size();
    if (b.size() != sz)
        return false;
    for (unsigned int i = 0; i < sz; ++i)
        if (tolower(a[i]) != tolower(b[i]))
            return false;
    return true;
}

void update_object_path(const std::string &object_path) {
    TRACY_ZONE;
    const char *interface_name = "org.freedesktop.UPower.Device";
    std::string serial = get_str_property("org.freedesktop.UPower", object_path, interface_name, "Serial");
    
    for (auto interface: bluetooth_interfaces) {
        if (interface->type == BluetoothInterfaceType::Device) {
            auto device = (Device *) interface;
            if (device->mac_address.empty())
                continue;
            if (iequals(device->mac_address, serial)) {
                if (device->upower_path.empty()) {
                    // Watch signal PropertiesChanged
                    dbus_bus_add_match(dbus_connection_system, std::string("type='signal',"
                                                                           "interface='org.freedesktop.DBus.Properties',"
                                                                           "member='PropertiesChanged',"
                                                                           "path='" + std::string(object_path) +
                                                                           "'").c_str(), NULL);
                }
                device->upower_path = object_path;
                
                // Get the battery level
                DBusMessage *something = dbus_message_new_method_call("org.freedesktop.UPower",
                                                                      object_path.c_str(),
                                                                      "org.freedesktop.DBus.Properties",
                                                                      "Get");
                defer(dbus_message_unref(something));
                
                // Append String
                DBusMessageIter iter6;
                dbus_message_iter_init_append(something, &iter6);
                dbus_message_iter_append_basic(&iter6, DBUS_TYPE_STRING, &interface_name);
                const char *percentage_property = "Percentage";
                dbus_message_iter_append_basic(&iter6, DBUS_TYPE_STRING, &percentage_property);
                
                // Send the message
                DBusMessage *reply = dbus_connection_send_with_reply_and_block(dbus_connection_system,
                                                                               something,
                                                                               500, NULL);
                if (!reply)
                    continue;
                defer(dbus_message_unref(reply));
                
                // Get the battery level
                DBusMessageIter iter7;
                dbus_message_iter_init(reply, &iter7);
                DBusMessageIter iter8;
                dbus_message_iter_recurse(&iter7, &iter8);
                double battery_level;
                dbus_message_iter_get_basic(&iter8, &battery_level);
                
                device->percentage = std::to_string(battery_level);
            }
        }
    }
}

static DBusHandlerResult upower_device_signal_filter(DBusConnection *dbus_connection,
                                                     DBusMessage *message, void *user_data) {
    TRACY_ZONE;
    // Check if it's added signal or removed signal
    if (dbus_message_is_signal(message, "org.freedesktop.UPower", "DeviceAdded")) {
        // Get the object path
        DBusMessageIter iter;
        dbus_message_iter_init(message, &iter);
        const char *object_path;
        dbus_message_iter_get_basic(&iter, &object_path);
        
        update_object_path(object_path);
        return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_signal(message, "org.freedesktop.UPower", "DeviceRemoved")) {
        // Get the object path
        DBusMessageIter iter;
        dbus_message_iter_init(message, &iter);
        const char *object_path;
        dbus_message_iter_get_basic(&iter, &object_path);
        
        for (auto interface: bluetooth_interfaces) {
            if (interface->type == BluetoothInterfaceType::Device) {
                auto device = (Device *) interface;
                if (device->upower_path == object_path) {
                    device->upower_path = "";
                    device->percentage = "";
                }
            }
        }
        
        dbus_bus_remove_match(dbus_connection_system, std::string("type='signal',"
                                                                  "interface='org.freedesktop.DBus.Properties',"
                                                                  "member='PropertiesChanged',"
                                                                  "path='" + std::string(object_path) +
                                                                  "'").c_str(), NULL);
        
        return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_signal(message, "org.freedesktop.DBus.Properties", "PropertiesChanged")) {
        for (auto *interface: bluetooth_interfaces) {
            if (dbus_message_has_path(message, interface->upower_path.c_str())) {
                DBusMessageIter args;
                dbus_message_iter_init(message, &args);
                
                if (dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_STRING) {
                    dbus_message_iter_next(&args);
                    
                    while (dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_ARRAY) {
                        DBusMessageIter array;
                        dbus_message_iter_recurse(&args, &array);
                        
                        while (dbus_message_iter_get_arg_type(&array) == DBUS_TYPE_DICT_ENTRY) {
                            DBusMessageIter dict;
                            dbus_message_iter_recurse(&array, &dict);
                            
                            char *key = nullptr;
                            if (dbus_message_iter_get_arg_type(&dict) == DBUS_TYPE_STRING)
                                dbus_message_iter_get_basic(&dict, &key);
                            dbus_message_iter_next(&dict);
                            
                            if (dbus_message_iter_get_arg_type(&dict) == DBUS_TYPE_VARIANT) {
                                DBusMessageIter variant;
                                dbus_message_iter_recurse(&dict, &variant);
                                
                                if (key && strcmp(key, "Percentage") == 0) {
                                    if (interface->type == BluetoothInterfaceType::Device) {
                                        auto device = (Device *) interface;
                                        if (dbus_message_iter_get_arg_type(&variant) == DBUS_TYPE_DOUBLE) {
                                            double percentage;
                                            dbus_message_iter_get_basic(&variant, &percentage);
                                            device->percentage = std::to_string(percentage);
                                        } else if (dbus_message_iter_get_arg_type(&variant) == DBUS_TYPE_STRING) {
                                            const char *percentage;
                                            dbus_message_iter_get_basic(&variant, &percentage);
                                            device->percentage = percentage;
                                        }
                                    }
                                }
                            }
                            dbus_message_iter_next(&array);
                        }
                        dbus_message_iter_next(&args);
                    }
                }
                
                return DBUS_HANDLER_RESULT_HANDLED;
            }
        }
    }
    
    return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
}

void upower_service_ended() {
    TRACY_ZONE;
    for (auto *interface: bluetooth_interfaces) {
        if (interface->type == BluetoothInterfaceType::Device) {
            ((Device *) interface)->percentage = "";
        }
    }
    
    // remove deviced added/removed
    dbus_bus_remove_match(dbus_connection_system, "type='signal',"
                                                  "interface='org.freedesktop.UPower',"
                                                  "member='DeviceAdded'", NULL);
    dbus_bus_remove_match(dbus_connection_system, "type='signal',"
                                                  "interface='org.freedesktop.UPower',"
                                                  "member='DeviceRemoved'", NULL);
    
    // remove match
    for (auto *device: bluetooth_interfaces) {
        if (device->upower_path.empty())
            continue;
        dbus_bus_remove_match(dbus_connection_system, std::string("type='signal',"
                                                                  "interface='org.freedesktop.DBus.Properties',"
                                                                  "member='PropertiesChanged',"
                                                                  "path='" + device->upower_path +
                                                                  "'").c_str(), NULL);
    }
}

void update_upower_battery() {
    TRACY_ZONE;
    Msg reply = method_call(dbus_connection_system, "org.freedesktop.UPower", "/org/freedesktop/UPower",
                            "org.freedesktop.UPower", "EnumerateDevices");
    if (!reply.msg)
        return;
    auto any = parse_message(reply.msg);
    if (auto *arr = std::any_cast<DbusArray>(&any)) {
        for (auto el: arr->elements) {
            if (auto *str = std::any_cast<std::string>(&el)) {
                update_object_path(*str);
            }
        }
    }
}

void upower_service_started() {
    TRACY_ZONE;
    update_upower_battery();
    
    // Register upower device added signal and device removed signal
    dbus_bus_add_match(dbus_connection_system,
                       "type='signal',interface='org.freedesktop.UPower',member='DeviceAdded'",
                       NULL);
    dbus_bus_add_match(dbus_connection_system,
                       "type='signal',interface='org.freedesktop.UPower',member='DeviceRemoved'",
                       NULL);
    if (!registered_upower_filter)
        registered_upower_filter = dbus_connection_add_filter(dbus_connection_system, upower_device_signal_filter, nullptr, nullptr);
}


/*************************************************
 *
 * Talking with org.kde.StatusNotifierItem since org.freedesktop.StatusNotifierItem is not ACTUALLY USED by anyone
 *
 *************************************************/

static const char *status_notifier_watcher_xml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<node name=\"/StatusNotifierWatcher\">\n"
        "<interface name=\"org.kde.StatusNotifierWatcher\">\n"
        "\n"
        "    <!-- methods -->\n"
        "    <method name=\"RegisterStatusNotifierItem\">\n"
        "        <arg name=\"service\" type=\"s\" direction=\"in\"/>\n"
        "    </method>\n"
        "\n"
        "    <method name=\"RegisterStatusNotifierHost\">\n"
        "        <arg name=\"service\" type=\"s\" direction=\"in\"/>\n"
        "    </method>\n"
        "\n"
        "\n"
        "    <!-- properties -->\n"
        "\n"
        "    <property name=\"RegisteredStatusNotifierItems\" type=\"as\" access=\"read\">\n"
        "        <annotation name=\"org.qtproject.QtDBus.QtTypeName.Out0\" value=\"QStringList\"/>\n"
        "    </property>\n"
        "\n"
        "    <property name=\"IsStatusNotifierHostRegistered\" type=\"b\" access=\"read\"/>\n"
        "\n"
        "    <property name=\"ProtocolVersion\" type=\"i\" access=\"read\"/>\n"
        "\n"
        "\n"
        "    <!-- signals -->\n"
        "\n"
        "    <signal name=\"StatusNotifierItemRegistered\">\n"
        "        <arg type=\"s\"/>\n"
        "    </signal>\n"
        "\n"
        "    <signal name=\"StatusNotifierItemUnregistered\">\n"
        "        <arg type=\"s\"/>\n"
        "    </signal>\n"
        "\n"
        "    <signal name=\"StatusNotifierHostRegistered\">\n"
        "    </signal>\n"
        "\n"
        "    <signal name=\"StatusNotifierHostUnregistered\">\n"
        "    </signal>\n"
        "</interface>\n"
        "</node>";

DBusHandlerResult sni_message(DBusConnection *conn, DBusMessage *message, void *user_data) {
    TRACY_ZONE;
    printf("SNI message: %s, %s, %s\n", dbus_message_get_interface(message), dbus_message_get_member(message),
           dbus_message_get_path(message));
    if (dbus_message_is_method_call(message, "org.freedesktop.DBus.Introspectable", "Introspect")) {
        DBusMessage *reply = dbus_message_new_method_return(message);
        defer(dbus_message_unref(reply));
        
        dbus_message_append_args(reply, DBUS_TYPE_STRING, &status_notifier_watcher_xml, DBUS_TYPE_INVALID);
        dbus_connection_send(conn, reply, NULL);
        
        return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_method_call(message, "org.freedesktop.DBus.Properties", "Get")) {
        const char *interface_name_char;
        const char *property_name_char;
        dbus_message_get_args(message, NULL, DBUS_TYPE_STRING, &interface_name_char, DBUS_TYPE_STRING,
                              &property_name_char, DBUS_TYPE_INVALID);
        std::string property_name = property_name_char;
        printf("Property: %s\n", property_name.c_str());
        
        if (property_name == "ProtocolVersion" || property_name == "IsStatusNotifierHostRegistered" ||
            property_name == "RegisteredStatusNotifierItems") {
            if (property_name == "ProtocolVersion") {
                DBusMessage *reply = dbus_message_new_method_return(message);
                defer(dbus_message_unref(reply));
                
                dbus_int32_t version = 0;
                
                dbus_message_append_args(reply, DBUS_TYPE_UINT32, &version, DBUS_TYPE_INVALID);
                dbus_connection_send(conn, reply, NULL);
            } else if (property_name == "IsStatusNotifierHostRegistered") {
                // Since Winbar is a StatusNotifierHost, this is always true if we are running
                // reply boolean true
                DBusMessage *reply = dbus_message_new_method_return(message);
                defer(dbus_message_unref(reply));
                
                dbus_bool_t is_registered = !status_notifier_hosts.empty();
                dbus_message_append_args(reply, DBUS_TYPE_BOOLEAN, &is_registered, DBUS_TYPE_INVALID);
                dbus_connection_send(conn, reply, NULL);
            } else if (property_name == "RegisteredStatusNotifierItems") {
                // reply with array of strings
                DBusMessage *reply = dbus_message_new_method_return(message);
                
                DBusMessageIter iter;
                dbus_message_iter_init_append(reply, &iter);
                
                DBusMessageIter array_iter;
                dbus_message_iter_open_container(&iter, DBUS_TYPE_ARRAY, "s", &array_iter);
                
                for (auto &item: status_notifier_items) {
                    dbus_message_iter_append_basic(&array_iter, DBUS_TYPE_STRING, &item);
                }
                
                dbus_message_iter_close_container(&iter, &array_iter);
                
                dbus_connection_send(conn, reply, NULL);
                dbus_message_unref(reply);
            }
            
            return DBUS_HANDLER_RESULT_HANDLED;
        }
    } else if (dbus_message_is_method_call(message, "org.kde.StatusNotifierWatcher", "RegisterStatusNotifierItem")) {
        const char *service_name;
        dbus_message_get_args(message, NULL, DBUS_TYPE_STRING, &service_name, DBUS_TYPE_INVALID);
        
        std::string fixed_name(service_name);
        
        if (fixed_name[0] == '/') {
            // Get the name of the service or the bus address of the remote method call.
            const char *sender = dbus_message_get_sender(message);
            if (sender) {
                fixed_name = sender;
            }
        }
        
        // TODO: we need the below code to know how to call the services
//        if (serviceOrPath.startsWith('/')) {
//            service = message().service();
//            path = serviceOrPath;
//        } else {
//            service = serviceOrPath;
//            path = "/StatusNotifierItem";
//        }
        
        status_notifier_items.emplace_back(fixed_name);
        StatusNotifierItemRegistered(fixed_name);
        
        DBusMessage *reply = dbus_message_new_method_return(message);
        defer(dbus_message_unref(reply));
        
        dbus_connection_send(conn, reply, NULL);
        
        return DBUS_HANDLER_RESULT_HANDLED;
    } else if (dbus_message_is_method_call(message, "org.kde.StatusNotifierWatcher", "RegisterStatusNotifierHost")) {
        const char *service_name;
        dbus_message_get_args(message, NULL, DBUS_TYPE_STRING, &service_name, DBUS_TYPE_INVALID);
        
        status_notifier_hosts.emplace_back(service_name);
        
        StatusNotifierHostRegistered();
        
        return DBUS_HANDLER_RESULT_HANDLED;
    }
    
    return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
}

void create_status_notifier_watcher() {
    TRACY_ZONE;
    static const DBusObjectPathVTable notifier_watcher_vtable = {
            .message_function = &sni_message,
    };
    
    std::string status_notifier_watcher_service = std::string("/StatusNotifierWatcher");
    
    if (!dbus_connection_register_object_path(dbus_connection_session, status_notifier_watcher_service.c_str(),
                                              &notifier_watcher_vtable,
                                              nullptr)) {
        fprintf(stdout, "%s\n",
                "Error registering object path /StatusNotifierWatcher on NameAcquired signal");
        return;
    }
    
    DBusError error;
    dbus_error_init(&error);
    defer(dbus_error_free(&error));
    int result = dbus_bus_request_name(dbus_connection_session, "org.kde.StatusNotifierWatcher",
                                       DBUS_NAME_FLAG_REPLACE_EXISTING, &error);
    
    if (dbus_error_is_set(&error)) {
        fprintf(stderr, "Ran into error when trying to become \"org.kde.StatusNotifierWatcher\" (%s)\n",
                error.message);
        dbus_error_free(&error);
        return;
    }
    
    if (result != DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER) {
        fprintf(stderr, "Failed to become StatusNotifierWatcher\n");
        return;
    }
}

void RegisterStatusNotifierHost(const std::string &service);

void create_status_notifier_host() {
    TRACY_ZONE;
    int pid = 23184910;
    
    DBusError error;
    dbus_error_init(&error);
    defer(dbus_error_free(&error));
    auto host = std::string("org.kde.StatusNotifierHost-" + std::to_string(pid));
    int result = dbus_bus_request_name(dbus_connection_session,
                                       host.c_str(),
                                       DBUS_NAME_FLAG_REPLACE_EXISTING, &error);
    
    if (dbus_error_is_set(&error)) {
        fprintf(stderr, "Ran into error when trying to become \"org.kde.StatusNotifierHost\" (%s)\n",
                error.message);
        dbus_error_free(&error);
        return;
    }
    
    if (result != DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER) {
        fprintf(stderr, "Failed to become StatusNotifierHost\n");
        return;
    }
    
    RegisterStatusNotifierHost(host);
}

void RegisterStatusNotifierHost(const std::string &service) {
    TRACY_ZONE;
    if (!dbus_connection_session)
        return;
    
    printf("Registering Host: %s\n", service.c_str());
    
    DBusMessage *dmsg = dbus_message_new_method_call("org.kde.StatusNotifierWatcher", "/StatusNotifierWatcher",
                                                     "org.kde.StatusNotifierWatcher",
                                                     "RegisterStatusNotifierHost");
    defer(dbus_message_unref(dmsg));
    dbus_message_append_args(dmsg, DBUS_TYPE_STRING, &service, DBUS_TYPE_INVALID);
    dbus_connection_send(dbus_connection_session, dmsg, NULL);
}

void StatusNotifierItemRegistered(const std::string &service) {
    TRACY_ZONE;
    if (!dbus_connection_session)
        return;
    
    printf("Registering SNI: %s\n", service.c_str());
    
    DBusMessage *dmsg = dbus_message_new_signal("/StatusNotifierWatcher",
                                                "org.kde.StatusNotifierWatcher",
                                                "StatusNotifierItemRegistered");
    defer(dbus_message_unref(dmsg));
    dbus_message_set_destination(dmsg, NULL);
    dbus_message_append_args(dmsg, DBUS_TYPE_STRING, &service, DBUS_TYPE_INVALID);
    dbus_connection_send(dbus_connection_session, dmsg, NULL);
    dbus_connection_flush(dbus_connection_session);
}

void StatusNotifierItemUnregistered(const std::string &service) {
    TRACY_ZONE;
    if (!dbus_connection_session)
        return;
    
    printf("Unregistering SNI: %s\n", service.c_str());
    
    DBusMessage *dmsg = dbus_message_new_signal("/StatusNotifierWatcher",
                                                "org.kde.StatusNotifierWatcher",
                                                "StatusNotifierItemUnregistered");
    defer(dbus_message_unref(dmsg));
    dbus_message_set_destination(dmsg, NULL);
    dbus_message_append_args(dmsg, DBUS_TYPE_STRING, &service, DBUS_TYPE_INVALID);
    dbus_connection_send(dbus_connection_session, dmsg, NULL);
    dbus_connection_flush(dbus_connection_session);
}

void StatusNotifierHostRegistered() {
    TRACY_ZONE;
    if (!dbus_connection_session)
        return;
    
    DBusMessage *dmsg = dbus_message_new_signal("/StatusNotifierWatcher",
                                                "org.kde.StatusNotifierWatcher",
                                                "StatusNotifierHostRegistered");
    defer(dbus_message_unref(dmsg));
    
    dbus_message_set_destination(dmsg, NULL);
    dbus_connection_send(dbus_connection_session, dmsg, NULL);
    dbus_connection_flush(dbus_connection_session);
}

// Battery queries run on the dock's worker, independently of the signal connection.
namespace {
using BatteryVariant = std::unique_ptr<GVariant, decltype(&g_variant_unref)>;

struct BatteryBus {
    GDBusConnection *connection = nullptr;
    BatteryBus() {
        auto address = g_dbus_address_get_for_bus_sync(G_BUS_TYPE_SYSTEM, nullptr, nullptr);
        if (address) {
            connection = g_dbus_connection_new_for_address_sync(address,
                GDBusConnectionFlags(G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT |
                                     G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),
                nullptr, nullptr, nullptr);
            g_free(address);
        }
    }
    ~BatteryBus() {
    TRACY_ZONE;
        if (connection) {
            g_dbus_connection_close_sync(connection, nullptr, nullptr);
            g_object_unref(connection);
        }
    }
};

static BatteryVariant battery_call(BatteryBus &bus, const char *service, const char *path,
                                  const char *interface, const char *method,
                                  GVariant *args, const GVariantType *type, std::string *error = nullptr,
                                  GDBusCallFlags flags = G_DBUS_CALL_FLAGS_NO_AUTO_START) {
    TRACY_ZONE;
    // Consume the floating argument even when the bus is unavailable.
    BatteryVariant parameters(args ? g_variant_ref_sink(args) : nullptr, g_variant_unref);
    if (!bus.connection) {
        if (error) *error = "Cannot connect to the system power service.";
        return {nullptr, g_variant_unref};
    }
    GError *failure = nullptr;
    auto reply = g_dbus_connection_call_sync(bus.connection, service, path, interface, method,
        parameters.get(), type, flags, 2000, nullptr, &failure);
    if (failure) {
        if (error) {
            if (g_error_matches(failure, G_DBUS_ERROR, G_DBUS_ERROR_ACCESS_DENIED) ||
                std::string(failure->message).find("uthoriz") != std::string::npos)
                *error = "Permission denied. Check your system's power-management permissions.";
            else
                *error = "The power service could not apply the change. Please try again.";
        }
        g_error_free(failure);
    }
    return {reply, g_variant_unref};
}

static bool battery_service_running(BatteryBus &bus, const char *service) {
    TRACY_ZONE;
    auto reply = battery_call(bus, "org.freedesktop.DBus", "/org/freedesktop/DBus",
        "org.freedesktop.DBus", "NameHasOwner", g_variant_new("(s)", service), G_VARIANT_TYPE("(b)"));
    gboolean running = false;
    if (reply) g_variant_get(reply.get(), "(b)", &running);
    return running;
}

static BatteryVariant battery_properties(BatteryBus &bus, const char *service, const char *path,
                                         const char *interface) {
    auto reply = battery_call(bus, service, path, "org.freedesktop.DBus.Properties", "GetAll",
        g_variant_new("(s)", interface), G_VARIANT_TYPE("(a{sv})"));
    return {reply ? g_variant_get_child_value(reply.get(), 0) : nullptr, g_variant_unref};
}

static BatteryStatus read_battery(BatteryBus &bus) {
    TRACY_ZONE;
    BatteryStatus result;
    constexpr auto service = "org.freedesktop.UPower";
    constexpr auto interface = "org.freedesktop.UPower.Device";
    bool all_protected = true;
    bool all_supported = true;
    // UPower may be activated on demand at boot. Query it directly and allow
    // activation; checking NameHasOwner first would keep skipping it forever.
    auto reply = battery_call(bus, service, "/org/freedesktop/UPower", service,
        "EnumerateDevices", nullptr, G_VARIANT_TYPE("(ao)"), nullptr, G_DBUS_CALL_FLAGS_NONE);
    bool enumeration_complete = bool(reply);
    if (reply) {
        {
            BatteryVariant paths(g_variant_get_child_value(reply.get(), 0), g_variant_unref);
            GVariantIter iter;
            g_variant_iter_init(&iter, paths.get());
            const char *path;
            while (g_variant_iter_next(&iter, "&o", &path)) {
                auto properties = battery_properties(bus, service, path, interface);
                if (!properties) {
                    enumeration_complete = false;
                    continue;
                }
                guint type = 0;
                gboolean supply = false, present = false, supported = false, enabled = false;
                g_variant_lookup(properties.get(), "Type", "u", &type);
                g_variant_lookup(properties.get(), "PowerSupply", "b", &supply);
                g_variant_lookup(properties.get(), "IsPresent", "b", &present);
                // Exclude mice, keyboards and UPS devices, including their batteries.
                if (type != 2 || !supply || !present) continue;
                result.present = true;
                result.battery_paths.emplace_back(path);
                g_variant_lookup(properties.get(), "ChargeThresholdSupported", "b", &supported);
                g_variant_lookup(properties.get(), "ChargeThresholdEnabled", "b", &enabled);
                all_supported &= supported;
                all_protected &= enabled;
            }
        }
        if (result.present) {
            // DisplayDevice aggregates multiple internal batteries, weighted by energy.
            auto properties = battery_properties(bus, service,
                "/org/freedesktop/UPower/devices/DisplayDevice", interface);
            if (properties) {
                guint type = 0;
                gboolean present = false;
                g_variant_lookup(properties.get(), "Type", "u", &type);
                g_variant_lookup(properties.get(), "IsPresent", "b", &present);
                bool percentage_known = g_variant_lookup(properties.get(), "Percentage", "d", &result.percentage);
                result.valid = present && type == 2 && percentage_known &&
                    std::isfinite(result.percentage) && result.percentage >= 0 && result.percentage <= 100;
                g_variant_lookup(properties.get(), "Energy", "d", &result.energy);
                g_variant_lookup(properties.get(), "EnergyFull", "d", &result.energy_full);
                g_variant_lookup(properties.get(), "EnergyRate", "d", &result.energy_rate);
                gint64 remaining = 0;
                g_variant_lookup(properties.get(), "TimeToEmpty", "x", &remaining);
                result.time_to_empty = remaining;
                g_variant_lookup(properties.get(), "State", "u", &result.state);
            }
            result.reading_reason = result.valid ? "" : "Battery readings are temporarily unavailable.";
        } else {
            result.reading_reason = "Waiting for an internal battery reading…";
        }
    } else {
        result.reading_reason = "Waiting for UPower battery information…";
    }

    result.protector_enabled = result.present && enumeration_complete && all_protected;
    if (battery_service_running(bus, "org.freedesktop.UPower.PowerProfiles")) {
        result.profile_service = "org.freedesktop.UPower.PowerProfiles";
        result.profile_path = "/org/freedesktop/UPower/PowerProfiles";
    } else if (battery_service_running(bus, "net.hadess.PowerProfiles")) {
        result.profile_service = "net.hadess.PowerProfiles";
        result.profile_path = "/net/hadess/PowerProfiles";
    }
    if (result.profile_service.empty()) {
        result.saver_reason = "Start power-profiles-daemon to use battery saver.";
        result.protector_reason = "Start power-profiles-daemon to use battery protection.";
        return result;
    }
    auto profiles = battery_properties(bus, result.profile_service.c_str(), result.profile_path.c_str(),
                                      result.profile_service.c_str());
    bool saver = false, balanced = false;
    if (profiles) {
        const char *active = nullptr;
        bool active_known = g_variant_lookup(profiles.get(), "ActiveProfile", "&s", &active);
        result.battery_saver = active_known && std::string(active) == "power-saver";
        BatteryVariant available(g_variant_lookup_value(profiles.get(), "Profiles", G_VARIANT_TYPE("aa{sv}")), g_variant_unref);
        if (available && active_known) {
            for (gsize i = 0; i < g_variant_n_children(available.get()); ++i) {
                BatteryVariant profile(g_variant_get_child_value(available.get(), i), g_variant_unref);
                const char *name = nullptr;
                if (g_variant_lookup(profile.get(), "Profile", "&s", &name)) {
                    saver |= std::string(name) == "power-saver";
                    balanced |= std::string(name) == "balanced";
                }
            }
        }
    }
    result.saver_available = saver && balanced;
    result.saver_reason = result.saver_available ? "Reduce power use to extend battery life." :
        "The power service does not expose battery saver and balanced profiles.";
    result.protector_available = result.present && enumeration_complete && all_supported;
    if (!result.present || !enumeration_complete)
        result.protector_reason = "UPower battery information is unavailable.";
    else if (!all_supported)
        result.protector_reason = "This laptop or UPower version does not support charge limits.";
    else
        result.protector_reason = "Use your laptop's charge limits to help preserve battery health.";
    return result;
}
} // namespace

BatteryStatus dbus_read_battery() {
    BatteryBus bus;
    return read_battery(bus);
}

bool dbus_set_battery_saver(bool enabled, std::string &error) {
    TRACY_ZONE;
    BatteryBus bus;
    auto status = read_battery(bus);
    if (!status.saver_available) {
        error = status.saver_reason;
        return false;
    }
    auto reply = battery_call(bus, status.profile_service.c_str(), status.profile_path.c_str(),
        "org.freedesktop.DBus.Properties", "Set",
        g_variant_new("(ssv)", status.profile_service.c_str(), "ActiveProfile",
                      g_variant_new_string(enabled ? "power-saver" : "balanced")),
        G_VARIANT_TYPE("()"), &error);
    return bool(reply);
}

bool dbus_set_battery_protector(bool enabled, std::string &error) {
    TRACY_ZONE;
    BatteryBus bus;
    auto status = read_battery(bus);
    if (!status.protector_available) {
        error = status.protector_reason;
        return false;
    }
    for (const auto &path : status.battery_paths) {
        auto reply = battery_call(bus, "org.freedesktop.UPower", path.c_str(),
            "org.freedesktop.UPower.Device", "EnableChargeThreshold", g_variant_new("(b)", enabled),
            G_VARIANT_TYPE("()"), &error);
        if (!reply) {
            // A subsequent read reports the actual state, including partial multi-battery changes.
            error += " Check the charge limit on each battery.";
            return false;
        }
    }
    return true;
}

/*************************************************
 *
 * NetworkManager Wi-Fi (ported from winbar's wifi_backend.cpp)
 *
 *************************************************/

// The menu worker owns its own private connection so blocking NetworkManager
// calls never stall the compositor's signal connection.
using WifiVariant = std::unique_ptr<GVariant, decltype(&g_variant_unref)>;

static constexpr auto nm_service = "org.freedesktop.NetworkManager";
static constexpr auto nm_path = "/org/freedesktop/NetworkManager";

struct WpaSocket;

struct WifiBus {
    GDBusConnection *connection = nullptr;
    // wpa_supplicant control sockets by interface (used when NetworkManager is absent).
    std::map<std::string, std::shared_ptr<WpaSocket>> wpa;
    // Interfaces the user switched off with DISCONNECT. wpa_state=DISCONNECTED alone is
    // ambiguous: it is also reported transiently between connection attempts.
    std::set<std::string> wpa_off;
    // SELECT_NETWORK disables every other network; these get re-enabled afterwards.
    std::map<std::string, std::vector<std::string>> wpa_restore;
    // GET_CAPABILITY key_mgmt per interface.
    std::map<std::string, std::string> wpa_key_mgmt;
};

static WifiBus *nm_open() {
    TRACY_ZONE;
    auto bus = new WifiBus;
    auto address = g_dbus_address_get_for_bus_sync(G_BUS_TYPE_SYSTEM, nullptr, nullptr);
    if (address) {
        bus->connection = g_dbus_connection_new_for_address_sync(address,
            GDBusConnectionFlags(G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT |
                                 G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),
            nullptr, nullptr, nullptr);
        g_free(address);
    }
    return bus;
}

static void nm_close(WifiBus *bus) {
    TRACY_ZONE;
    if (!bus) return;
    if (bus->connection) {
        g_dbus_connection_close_sync(bus->connection, nullptr, nullptr);
        g_object_unref(bus->connection);
    }
    delete bus;
}

static void wifi_reconnect_if_needed(WifiBus *bus) {
    TRACY_ZONE;
    if (bus->connection && !g_dbus_connection_is_closed(bus->connection)) return;
    if (bus->connection) g_object_unref(bus->connection);
    bus->connection = nullptr;
    auto fresh = nm_open();
    bus->connection = fresh->connection;
    fresh->connection = nullptr;
    delete fresh;
}

static WifiVariant wifi_call(WifiBus *bus, const char *path, const char *interface, const char *method,
                             GVariant *args, const GVariantType *type, std::string *error = nullptr,
                             const char *service = nm_service, int timeout = 4000) {
    TRACY_ZONE;
    // Consume the floating argument even when the bus is unavailable.
    WifiVariant parameters(args ? g_variant_ref_sink(args) : nullptr, g_variant_unref);
    wifi_reconnect_if_needed(bus);
    if (!bus->connection) {
        if (error) *error = "Cannot connect to the system bus.";
        return {nullptr, g_variant_unref};
    }
    GError *failure = nullptr;
    auto reply = g_dbus_connection_call_sync(bus->connection, service, path, interface, method,
        parameters.get(), type, G_DBUS_CALL_FLAGS_NO_AUTO_START, timeout, nullptr, &failure);
    if (failure) {
        if (error) {
            if (g_error_matches(failure, G_DBUS_ERROR, G_DBUS_ERROR_ACCESS_DENIED) ||
                std::string(failure->message).find("uthoriz") != std::string::npos ||
                std::string(failure->message).find("ermission") != std::string::npos) {
                *error = "Permission denied by NetworkManager.";
            } else {
                g_dbus_error_strip_remote_error(failure);
                *error = failure->message;
            }
        }
        g_error_free(failure);
    }
    return {reply, g_variant_unref};
}

static WifiVariant wifi_properties(WifiBus *bus, const char *path, const char *interface) {
    auto reply = wifi_call(bus, path, "org.freedesktop.DBus.Properties", "GetAll",
        g_variant_new("(s)", interface), G_VARIANT_TYPE("(a{sv})"));
    return {reply ? g_variant_get_child_value(reply.get(), 0) : nullptr, g_variant_unref};
}

static std::string wifi_lookup_string(GVariant *dict, const char *key, const GVariantType *type = G_VARIANT_TYPE_STRING) {
    WifiVariant value(g_variant_lookup_value(dict, key, type), g_variant_unref);
    return value ? g_variant_get_string(value.get(), nullptr) : "";
}

static std::string wifi_lookup_bytes(GVariant *dict, const char *key) {
    TRACY_ZONE;
    WifiVariant value(g_variant_lookup_value(dict, key, G_VARIANT_TYPE_BYTESTRING), g_variant_unref);
    if (!value) return "";
    gsize size = 0;
    auto data = static_cast<const char *>(g_variant_get_fixed_array(value.get(), &size, 1));
    return data ? std::string(data, size) : "";
}

static std::vector<std::string> wifi_lookup_paths(GVariant *dict, const char *key) {
    TRACY_ZONE;
    std::vector<std::string> paths;
    WifiVariant value(g_variant_lookup_value(dict, key, G_VARIANT_TYPE_OBJECT_PATH_ARRAY), g_variant_unref);
    if (!value) return paths;
    GVariantIter iter;
    g_variant_iter_init(&iter, value.get());
    const char *path;
    while (g_variant_iter_next(&iter, "&o", &path))
        paths.emplace_back(path);
    return paths;
}

static bool wifi_service_running(WifiBus *bus) {
    TRACY_ZONE;
    auto reply = wifi_call(bus, "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner",
        g_variant_new("(s)", nm_service), G_VARIANT_TYPE("(b)"), nullptr, "org.freedesktop.DBus");
    gboolean running = false;
    if (reply) g_variant_get(reply.get(), "(b)", &running);
    return running;
}

static void wifi_classify_security(WifiAccessPoint &ap, guint32 flags, guint32 wpa, guint32 rsn) {
    TRACY_ZONE;
    // Mapping follows NetworkManager's 802-11-wireless-security key-mgmt docs:
    // open = no security setting, "owe", "none" (static WEP), "wpa-psk" (WPA/WPA2 and
    // WPA2+WPA3 transition), "sae" (WPA3 only), "wpa-eap"/"wpa-eap-suite-b-192".
    const guint32 both = wpa | rsn;
    ap.secured = false;
    ap.enterprise = false;
    ap.key_mgmt.clear();
    ap.security.clear();
    if (both & (NM_802_11_AP_SEC_KEY_MGMT_802_1X | NM_802_11_AP_SEC_KEY_MGMT_EAP_SUITE_B_192)) {
        ap.secured = ap.enterprise = true;
        ap.key_mgmt = "wpa-eap";
        ap.security = "802.1X";
    } else if (rsn & NM_802_11_AP_SEC_KEY_MGMT_SAE) {
        ap.secured = true;
        bool transition = rsn & NM_802_11_AP_SEC_KEY_MGMT_PSK;
        ap.key_mgmt = transition ? "wpa-psk" : "sae";
        ap.security = transition ? "WPA2/WPA3" : "WPA3";
    } else if (both & NM_802_11_AP_SEC_KEY_MGMT_PSK) {
        ap.secured = true;
        ap.key_mgmt = "wpa-psk";
        bool wpa1 = wpa & NM_802_11_AP_SEC_KEY_MGMT_PSK, wpa2 = rsn & NM_802_11_AP_SEC_KEY_MGMT_PSK;
        ap.security = wpa1 && wpa2 ? "WPA/WPA2" : wpa2 ? "WPA2" : "WPA";
    } else if (rsn & NM_802_11_AP_SEC_KEY_MGMT_OWE) {
        // Enhanced Open: encrypted, but no password.
        ap.key_mgmt = "owe";
        ap.security = "OWE";
    } else if (flags & NM_802_11_AP_FLAGS_PRIVACY) {
        // Privacy without WPA/RSN key management is static WEP.
        ap.secured = true;
        ap.key_mgmt = "none";
        ap.security = "WEP";
    }
    // Anything else, including the open half of an OWE transition network
    // (KEY_MGMT_OWE_TM only), is a plain open network: omit the security setting.
}

// SSID -> saved connection profile paths.
static std::map<std::string, std::vector<std::string>> wifi_saved_connections(WifiBus *bus, const std::string &interface) {
    TRACY_ZONE;
    std::map<std::string, std::vector<std::string>> saved;
    auto reply = wifi_call(bus, "/org/freedesktop/NetworkManager/Settings",
        "org.freedesktop.NetworkManager.Settings", "ListConnections", nullptr, G_VARIANT_TYPE("(ao)"));
    if (!reply) return saved;
    WifiVariant paths(g_variant_get_child_value(reply.get(), 0), g_variant_unref);
    GVariantIter iter;
    g_variant_iter_init(&iter, paths.get());
    const char *path;
    while (g_variant_iter_next(&iter, "&o", &path)) {
        auto settings = wifi_call(bus, path, "org.freedesktop.NetworkManager.Settings.Connection", "GetSettings",
            nullptr, G_VARIANT_TYPE("(a{sa{sv}})"));
        if (!settings) continue;
        WifiVariant groups(g_variant_get_child_value(settings.get(), 0), g_variant_unref);
        WifiVariant connection(g_variant_lookup_value(groups.get(), "connection", G_VARIANT_TYPE_VARDICT), g_variant_unref);
        WifiVariant wireless(g_variant_lookup_value(groups.get(), "802-11-wireless", G_VARIANT_TYPE_VARDICT), g_variant_unref);
        if (!connection || !wireless) continue;
        if (wifi_lookup_string(connection.get(), "type") != "802-11-wireless") continue;
        // Hotspot and mesh profiles share the SSID but would start an access point.
        auto mode = wifi_lookup_string(wireless.get(), "mode");
        if (!mode.empty() && mode != "infrastructure") continue;
        auto bound = wifi_lookup_string(connection.get(), "interface-name");
        if (!bound.empty() && bound != interface) continue;
        auto ssid = wifi_lookup_bytes(wireless.get(), "ssid");
        if (!ssid.empty()) saved[ssid].emplace_back(path);
    }
    return saved;
}

static WifiStatus nm_read(WifiBus *bus, const std::string &device_path) {
    TRACY_ZONE;
    WifiStatus status;
    if (!bus || !wifi_service_running(bus)) return status;
    auto manager = wifi_properties(bus, nm_path, nm_service);
    if (!manager) return status;
    status.service_running = true;
    status.backend = "NetworkManager";
    gboolean enabled = false, hardware = true;
    guint32 state = 0;
    g_variant_lookup(manager.get(), "WirelessEnabled", "b", &enabled);
    g_variant_lookup(manager.get(), "WirelessHardwareEnabled", "b", &hardware);
    g_variant_lookup(manager.get(), "State", "u", &state);
    status.wireless_enabled = enabled;
    status.hardware_enabled = hardware;
    status.state = state;
    guint32 connectivity = 0;
    g_variant_lookup(manager.get(), "Connectivity", "u", &connectivity);
    status.connectivity = connectivity;
    status.portal_uri = wifi_lookup_string(manager.get(), "ConnectivityCheckUri");

    auto devices = wifi_call(bus, nm_path, nm_service, "GetDevices", nullptr, G_VARIANT_TYPE("(ao)"));
    if (!devices) return status;
    WifiVariant paths(g_variant_get_child_value(devices.get(), 0), g_variant_unref);
    GVariantIter iter;
    g_variant_iter_init(&iter, paths.get());
    const char *path;
    std::vector<std::string> access_point_paths;
    while (g_variant_iter_next(&iter, "&o", &path)) {
        auto device = wifi_properties(bus, path, "org.freedesktop.NetworkManager.Device");
        if (!device) continue;
        guint32 type = 0;
        g_variant_lookup(device.get(), "DeviceType", "u", &type);
        if (type != 2) continue; // NM_DEVICE_TYPE_WIFI
        WifiDevice entry;
        entry.path = path;
        entry.interface = wifi_lookup_string(device.get(), "Interface");
        guint32 device_state = 0, reason = 0;
        g_variant_lookup(device.get(), "State", "u", &device_state);
        g_variant_lookup(device.get(), "StateReason", "(uu)", &device_state, &reason);
        entry.state = device_state;
        entry.state_reason = reason;
        auto wireless = wifi_properties(bus, path, "org.freedesktop.NetworkManager.Device.Wireless");
        if (wireless) {
            gint64 last_scan = -1;
            g_variant_lookup(wireless.get(), "LastScan", "x", &last_scan);
            entry.last_scan = last_scan;
            entry.active_access_point = wifi_lookup_string(wireless.get(), "ActiveAccessPoint", G_VARIANT_TYPE_OBJECT_PATH);
            if (entry.active_access_point == "/") entry.active_access_point.clear();
        }
        bool chosen = status.device_path.empty() || entry.path == device_path;
        if (chosen && wireless) {
            status.device_path = entry.path;
            access_point_paths = wifi_lookup_paths(wireless.get(), "AccessPoints");
        }
        status.devices.push_back(std::move(entry));
    }
    if (status.device_path.empty() || !status.wireless_enabled) return status;

    const WifiDevice *device = nullptr;
    for (const auto &d : status.devices)
        if (d.path == status.device_path) device = &d;
    auto saved = wifi_saved_connections(bus, device ? device->interface : "");
    std::map<std::string, WifiAccessPoint> by_ssid;
    for (const auto &ap_path : access_point_paths) {
        auto properties = wifi_properties(bus, ap_path.c_str(), "org.freedesktop.NetworkManager.AccessPoint");
        if (!properties) continue;
        WifiAccessPoint ap;
        ap.path = ap_path;
        ap.ssid = wifi_lookup_bytes(properties.get(), "Ssid");
        if (ap.ssid.empty()) continue; // Hidden networks need manual setup.
        ap.bssid = wifi_lookup_string(properties.get(), "HwAddress");
        guchar strength = 0;
        guint32 flags = 0, wpa = 0, rsn = 0, frequency = 0;
        g_variant_lookup(properties.get(), "Strength", "y", &strength);
        g_variant_lookup(properties.get(), "Frequency", "u", &frequency);
        g_variant_lookup(properties.get(), "Flags", "u", &flags);
        g_variant_lookup(properties.get(), "WpaFlags", "u", &wpa);
        g_variant_lookup(properties.get(), "RsnFlags", "u", &rsn);
        ap.strength = strength;
        ap.frequency = frequency;
        ap.active = device && device->active_access_point == ap_path;
        wifi_classify_security(ap, flags, wpa, rsn);
        if (auto found = saved.find(ap.ssid); found != saved.end()) ap.saved_connections = found->second;
        auto [existing, inserted] = by_ssid.try_emplace(ap.ssid, ap);
        if (!inserted && !existing->second.active && (ap.active || ap.strength > existing->second.strength))
            existing->second = ap;
    }
    for (auto &[ssid, ap] : by_ssid)
        status.access_points.push_back(std::move(ap));
    std::sort(status.access_points.begin(), status.access_points.end(), [](const WifiAccessPoint &a, const WifiAccessPoint &b) {
        if (a.active != b.active) return a.active;
        bool a_saved = !a.saved_connections.empty(), b_saved = !b.saved_connections.empty();
        if (a_saved != b_saved) return a_saved;
        if (a.strength != b.strength) return a.strength > b.strength;
        return a.ssid < b.ssid;
    });
    return status;
}

static bool nm_scan(WifiBus *bus, const std::string &device_path, std::string &error) {
    TRACY_ZONE;
    if (!bus || device_path.empty()) return false;
    GVariantBuilder options;
    g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
    auto reply = wifi_call(bus, device_path.c_str(), "org.freedesktop.NetworkManager.Device.Wireless", "RequestScan",
        g_variant_new("(a{sv})", &options), G_VARIANT_TYPE("()"), &error);
    return bool(reply);
}

static bool nm_set_enabled(WifiBus *bus, bool enabled, std::string &error) {
    TRACY_ZONE;
    if (!bus) return false;
    // winbar toggled all networking with Enable(); WirelessEnabled leaves wired links alone.
    auto reply = wifi_call(bus, nm_path, "org.freedesktop.DBus.Properties", "Set",
        g_variant_new("(ssv)", nm_service, "WirelessEnabled", g_variant_new_boolean(enabled)),
        G_VARIANT_TYPE("()"), &error);
    return bool(reply);
}

static bool nm_connect(WifiBus *bus, const std::string &device_path, const WifiAccessPoint &ap,
                       const std::string &password, std::string &active_connection,
                       std::string &created_connection, std::string &error) {
    TRACY_ZONE;
    active_connection.clear();
    created_connection.clear();
    if (!bus || device_path.empty()) return false;
    if (!ap.saved_connections.empty()) {
        auto reply = wifi_call(bus, nm_path, nm_service, "ActivateConnection",
            g_variant_new("(ooo)", ap.saved_connections.front().c_str(), device_path.c_str(), ap.path.c_str()),
            G_VARIANT_TYPE("(o)"), &error, nm_service, 10000);
        if (!reply) return false;
        const char *active = nullptr;
        g_variant_get(reply.get(), "(&o)", &active);
        active_connection = active ? active : "";
        return true;
    }

    auto add = [](GVariantBuilder *group, const char *key, GVariant *value) {
        g_variant_builder_add(group, "{sv}", key, value);
    };
    GVariantBuilder settings;
    g_variant_builder_init(&settings, G_VARIANT_TYPE("a{sa{sv}}"));
    GVariantBuilder connection;
    g_variant_builder_init(&connection, G_VARIANT_TYPE_VARDICT);
    add(&connection, "id", g_variant_new_string(ap.ssid.c_str()));
    add(&connection, "type", g_variant_new_string("802-11-wireless"));
    g_variant_builder_add(&settings, "{s@a{sv}}", "connection", g_variant_builder_end(&connection));
    GVariantBuilder wireless;
    g_variant_builder_init(&wireless, G_VARIANT_TYPE_VARDICT);
    add(&wireless, "ssid", g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, ap.ssid.data(), ap.ssid.size(), 1));
    g_variant_builder_add(&settings, "{s@a{sv}}", "802-11-wireless", g_variant_builder_end(&wireless));
    if (!ap.key_mgmt.empty()) {
        GVariantBuilder security;
        g_variant_builder_init(&security, G_VARIANT_TYPE_VARDICT);
        add(&security, "key-mgmt", g_variant_new_string(ap.key_mgmt.c_str()));
        if (ap.key_mgmt == "wpa-psk" || ap.key_mgmt == "sae") {
            add(&security, "psk", g_variant_new_string(password.c_str()));
            add(&security, "psk-flags", g_variant_new_uint32(0)); // Stored by NetworkManager.
        } else if (ap.key_mgmt == "none") {
            // NMWepKeyType: 1 = key (5/13 ASCII or 10/26 hex), 2 = passphrase (MD5 hashed).
            auto size = password.size();
            bool hex = std::all_of(password.begin(), password.end(), [](unsigned char c) { return std::isxdigit(c) != 0; });
            bool key = size == 5 || size == 13 || ((size == 10 || size == 26) && hex);
            add(&security, "auth-alg", g_variant_new_string("open"));
            add(&security, "wep-key0", g_variant_new_string(password.c_str()));
            add(&security, "wep-key-type", g_variant_new_uint32(key ? 1 : 2));
            add(&security, "wep-key-flags", g_variant_new_uint32(0));
        }
        g_variant_builder_add(&settings, "{s@a{sv}}", "802-11-wireless-security", g_variant_builder_end(&security));
    }
    auto reply = wifi_call(bus, nm_path, nm_service, "AddAndActivateConnection",
        g_variant_new("(@a{sa{sv}}oo)", g_variant_builder_end(&settings), device_path.c_str(), ap.path.c_str()),
        G_VARIANT_TYPE("(oo)"), &error, nm_service, 10000);
    if (!reply) return false;
    const char *created = nullptr, *active = nullptr;
    g_variant_get(reply.get(), "(&o&o)", &created, &active);
    created_connection = created ? created : "";
    active_connection = active ? active : "";
    return true;
}

static bool nm_disconnect(WifiBus *bus, const std::string &device_path, std::string &error) {
    TRACY_ZONE;
    if (!bus || device_path.empty()) return false;
    auto reply = wifi_call(bus, device_path.c_str(), "org.freedesktop.NetworkManager.Device", "Disconnect",
        nullptr, G_VARIANT_TYPE("()"), &error);
    return bool(reply);
}

static bool nm_forget(WifiBus *bus, const std::vector<std::string> &connections, std::string &error) {
    TRACY_ZONE;
    if (!bus) return false;
    bool ok = true;
    for (const auto &path : connections) {
        auto reply = wifi_call(bus, path.c_str(), "org.freedesktop.NetworkManager.Settings.Connection", "Delete",
            nullptr, G_VARIANT_TYPE("()"), &error);
        ok &= bool(reply);
    }
    return ok;
}

static unsigned nm_active_state(WifiBus *bus, const std::string &active_connection) {
    TRACY_ZONE;
    if (!bus || active_connection.empty()) return 0;
    auto reply = wifi_call(bus, active_connection.c_str(), "org.freedesktop.DBus.Properties", "Get",
        g_variant_new("(ss)", "org.freedesktop.NetworkManager.Connection.Active", "State"), G_VARIANT_TYPE("(v)"));
    if (!reply) return 0;
    WifiVariant value(g_variant_get_child_value(reply.get(), 0), g_variant_unref);
    WifiVariant inner(g_variant_get_variant(value.get()), g_variant_unref);
    return g_variant_is_of_type(inner.get(), G_VARIANT_TYPE_UINT32) ? g_variant_get_uint32(inner.get()) : 0;
}

/*************************************************
 *
 * wpa_supplicant control interface (ported from winbar's wpa_ctrl backend)
 *
 *************************************************/

// Minimal replacement for wpa_ctrl.c: the control interface is a unix datagram
// socket per interface. Commands are sent and answered synchronously; we poll
// from the worker instead of attaching for unsolicited events.
static const char *wpa_socket_dirs[] = {"/var/run/wpa_supplicant", "/run/wpa_supplicant"};

struct WpaSocket {
    int fd = -1;
    std::string local_path;

    ~WpaSocket() {
        if (fd != -1) close(fd);
        if (!local_path.empty()) unlink(local_path.c_str());
    }
};

static std::shared_ptr<WpaSocket> wpa_open(const std::string &interface, std::string &error) {
    TRACY_ZONE;
    static std::atomic<int> counter = 0;
    auto socket_path = std::string();
    for (auto dir : wpa_socket_dirs) {
        auto candidate = std::string(dir) + "/" + interface;
        if (std::filesystem::exists(candidate)) {
            socket_path = candidate;
            break;
        }
    }
    if (socket_path.empty()) {
        error = "wpa_supplicant is not managing " + interface + ".";
        return nullptr;
    }
    auto result = std::make_shared<WpaSocket>();
    result->fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (result->fd == -1) {
        error = "Couldn't create a wpa_supplicant control socket.";
        return nullptr;
    }
    sockaddr_un local = {};
    local.sun_family = AF_UNIX;
    result->local_path = "/tmp/mylar_wpa_" + std::to_string(getpid()) + "_" + std::to_string(counter++);
    unlink(result->local_path.c_str());
    std::snprintf(local.sun_path, sizeof(local.sun_path), "%s", result->local_path.c_str());
    if (bind(result->fd, reinterpret_cast<sockaddr *>(&local), sizeof(local)) != 0) {
        result->local_path.clear();
        error = "Couldn't bind a wpa_supplicant control socket.";
        return nullptr;
    }
    sockaddr_un remote = {};
    remote.sun_family = AF_UNIX;
    std::snprintf(remote.sun_path, sizeof(remote.sun_path), "%s", socket_path.c_str());
    if (connect(result->fd, reinterpret_cast<sockaddr *>(&remote), sizeof(remote)) != 0) {
        error = errno == EACCES || errno == EPERM ?
            "Permission denied by wpa_supplicant. Add your user to its control group." :
            "Couldn't reach wpa_supplicant on " + interface + ".";
        return nullptr;
    }
    return result;
}

static bool wpa_request(WifiBus *bus, const std::string &interface, const std::string &command,
                        std::string &reply, std::string *error = nullptr) {
    TRACY_ZONE;
    reply.clear();
    std::string open_error;
    auto &socket = bus->wpa[interface];
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (!socket) socket = wpa_open(interface, open_error);
        if (!socket) break;
        if (send(socket->fd, command.data(), command.size(), MSG_NOSIGNAL) < 0) {
            socket.reset(); // wpa_supplicant restarted; reopen once.
            continue;
        }
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (true) {
            auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
            if (remaining <= 0) break;
            pollfd pfd = {socket->fd, POLLIN, 0};
            if (poll(&pfd, 1, remaining) <= 0) break;
            std::string buffer(16384, '\0');
            auto received = recv(socket->fd, buffer.data(), buffer.size(), 0);
            if (received < 0) break;
            buffer.resize(received);
            // Unsolicited event messages start with "<level>"; we never attach, but skip them anyway.
            if (!buffer.empty() && buffer[0] == '<') continue;
            reply = std::move(buffer);
            return true;
        }
        socket.reset();
        if (error) *error = "wpa_supplicant did not answer \"" + command.substr(0, command.find(' ')) + "\".";
        return false;
    }
    if (error) *error = open_error;
    return false;
}

static bool wpa_ok(WifiBus *bus, const std::string &interface, const std::string &command, std::string &error) {
    TRACY_ZONE;
    std::string reply;
    if (!wpa_request(bus, interface, command, reply, &error)) return false;
    if (reply.starts_with("FAIL")) {
        error = "wpa_supplicant rejected \"" + command.substr(0, command.find(' ')) + "\".";
        return false;
    }
    return true;
}

static std::vector<std::string> wpa_interfaces() {
    TRACY_ZONE;
    std::vector<std::string> interfaces;
    for (auto dir : wpa_socket_dirs) {
        std::error_code error;
        for (std::filesystem::directory_iterator entries(dir, error), end; !error && entries != end; entries.increment(error)) {
            auto name = entries->path().filename().string();
            // Same filter winbar used: skip p2p and other dashed virtual interfaces.
            if (entries->is_directory() || name.find('-') != std::string::npos) continue;
            if (std::find(interfaces.begin(), interfaces.end(), name) == interfaces.end()) interfaces.push_back(name);
        }
    }
    std::sort(interfaces.begin(), interfaces.end());
    return interfaces;
}

static std::vector<std::string> wpa_split(const std::string &text, char separator) {
    TRACY_ZONE;
    std::vector<std::string> parts;
    std::stringstream stream(text);
    for (std::string part; std::getline(stream, part, separator);) parts.push_back(part);
    return parts;
}

static std::string wpa_trim(std::string_view s) {
    s.remove_prefix(std::min(s.find_first_not_of(" \t\r\v\n"), s.size()));
    s.remove_suffix(std::min(s.size() - s.find_last_not_of(" \t\r\v\n") - 1, s.size()));
    return std::string(s);
}

// Parses a tab separated table whose first line is a " / " separated header.
static std::vector<std::map<std::string, std::string>> wpa_table(const std::string &reply) {
    TRACY_ZONE;
    std::vector<std::map<std::string, std::string>> rows;
    auto lines = wpa_split(reply, '\n');
    if (lines.empty()) return rows;
    std::vector<std::string> header;
    for (const auto &column : wpa_split(lines[0], '/')) header.push_back(wpa_trim(column));
    for (size_t i = 1; i < lines.size(); ++i) {
        if (lines[i].empty()) continue;
        auto cells = wpa_split(lines[i], '\t');
        std::map<std::string, std::string> row;
        for (size_t x = 0; x < cells.size() && x < header.size(); ++x) row[header[x]] = cells[x];
        rows.push_back(std::move(row));
    }
    return rows;
}

static std::map<std::string, std::string> wpa_status(WifiBus *bus, const std::string &interface) {
    TRACY_ZONE;
    std::map<std::string, std::string> status;
    std::string reply;
    if (!wpa_request(bus, interface, "STATUS", reply)) return status;
    for (const auto &line : wpa_split(reply, '\n')) {
        auto equals = line.find('=');
        if (equals != std::string::npos) status[line.substr(0, equals)] = line.substr(equals + 1);
    }
    return status;
}

// wpa_supplicant prints SSIDs with printf_encode(); undo it.
static std::string wpa_decode_ssid(const std::string &text) {
    TRACY_ZONE;
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '\\' || i + 1 >= text.size()) {
            out += text[i];
            continue;
        }
        char next = text[++i];
        auto hex = [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; };
        if (next == 'x' && i + 2 < text.size() && hex(text[i + 1]) && hex(text[i + 2])) {
            out += static_cast<char>(std::stoi(text.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else if (next == 'n') out += '\n';
        else if (next == 'r') out += '\r';
        else if (next == 't') out += '\t';
        else if (next == 'e') out += '\033';
        else out += next;
    }
    return out;
}

static std::string wpa_hex(const std::string &bytes) {
    TRACY_ZONE;
    std::string out;
    char digits[3];
    for (unsigned char c : bytes) {
        std::snprintf(digits, sizeof(digits), "%02x", c);
        out += digits;
    }
    return out;
}

static std::string wpa_quote(const std::string &text) {
    // Values containing quotes or control characters are sent hex encoded instead.
    bool plain = std::all_of(text.begin(), text.end(), [](unsigned char c) { return c >= 32 && c != 127 && c != '"'; });
    return plain ? "\"" + text + "\"" : wpa_hex(text);
}

// "wpa:<interface>:<network id>"
static std::string wpa_network_path(const std::string &interface, const std::string &id) {
    return "wpa:" + interface + ":" + id;
}

static bool wpa_parse_network_path(const std::string &path, std::string &interface, std::string &id) {
    TRACY_ZONE;
    if (!path.starts_with("wpa:")) return false;
    auto colon = path.rfind(':');
    if (colon <= 4) return false;
    interface = path.substr(4, colon - 4);
    id = path.substr(colon + 1);
    return !interface.empty() && !id.empty();
}

static void wpa_classify_security(WifiAccessPoint &ap, const std::string &flags) {
    TRACY_ZONE;
    // Extends winbar's parse_wifi_flags. Flags look like "[WPA2-PSK+SAE-CCMP][ESS]".
    auto has = [&flags](const char *text) { return flags.find(text) != std::string::npos; };
    if (has("-EAP")) {
        ap.secured = ap.enterprise = true;
        ap.key_mgmt = "wpa-eap";
        ap.security = "802.1X";
    } else if (has("SAE")) {
        ap.secured = true;
        bool transition = has("-PSK");
        ap.key_mgmt = transition ? "wpa-psk" : "sae";
        ap.security = transition ? "WPA2/WPA3" : "WPA3";
    } else if (has("-PSK")) {
        ap.secured = true;
        ap.key_mgmt = "wpa-psk";
        bool wpa1 = has("[WPA-PSK"), wpa2 = has("[WPA2-PSK") || has("[RSN-PSK");
        ap.security = wpa1 && wpa2 ? "WPA/WPA2" : wpa1 ? "WPA" : "WPA2";
    } else if (has("-OWE")) {
        // "[OWE-TRANS]" alone marks the open half of a transition network: keep it open.
        ap.key_mgmt = "owe";
        ap.security = "OWE";
    } else if (has("WEP")) {
        ap.secured = true;
        ap.key_mgmt = "none";
        ap.security = "WEP";
    }
}

static WifiStatus wpa_read(WifiBus *bus, const std::string &device_path) {
    TRACY_ZONE;
    WifiStatus status;
    auto interfaces = wpa_interfaces();
    if (interfaces.empty()) return status;
    status.backend = "wpa_supplicant";
    status.service_running = true;
    std::map<std::string, std::string> chosen_status;
    for (const auto &interface : interfaces) {
        auto info = wpa_status(bus, interface);
        if (info.empty()) continue;
        WifiDevice device;
        device.path = "wpa:" + interface;
        device.interface = interface;
        auto state = info["wpa_state"];
        // Map onto NMDeviceState so the menu only deals with one vocabulary.
        device.state = state == "COMPLETED" ? 100 : state == "INTERFACE_DISABLED" ? 20 :
            state == "DISCONNECTED" || state == "INACTIVE" || state == "SCANNING" ? 30 : 50;
        if (state == "COMPLETED") device.active_access_point = info["bssid"];
        if (status.device_path.empty() || device.path == device_path) {
            status.device_path = device.path;
            chosen_status = info;
        }
        status.devices.push_back(std::move(device));
    }
    if (status.devices.empty()) {
        status.service_running = false;
        return status;
    }
    auto state = chosen_status["wpa_state"];
    auto interface = status.device_path.substr(4);
    status.wireless_enabled = !bus->wpa_off.contains(interface) && state != "INTERFACE_DISABLED";
    status.state = state == "COMPLETED" ? 70 : 20;
    if (!status.wireless_enabled) return status;

    std::string reply;
    std::map<std::string, std::vector<std::string>> saved;
    if (wpa_request(bus, interface, "LIST_NETWORKS", reply)) {
        for (auto &row : wpa_table(reply)) {
            auto ssid = wpa_decode_ssid(row["ssid"]);
            if (!ssid.empty() && !row["network id"].empty())
                saved[ssid].push_back(wpa_network_path(interface, row["network id"]));
        }
    }
    std::map<std::string, WifiAccessPoint> by_ssid;
    auto add = [&](const std::string &raw_ssid, const std::string &bssid, const std::string &frequency,
                   const std::string &level, const std::string &flags) {
        WifiAccessPoint ap;
        ap.ssid = wpa_decode_ssid(raw_ssid);
        // Hidden networks show up with an empty or all-NUL SSID; they need manual setup.
        if (ap.ssid.empty() || ap.ssid.find_first_not_of('\0') == std::string::npos) return;
        ap.bssid = bssid;
        ap.path = bssid;
        try {
            ap.frequency = std::stoul(frequency);
            // Signal level is dBm; map -100..-50 onto 0..100 like NetworkManager.
            ap.strength = std::clamp((std::stoi(level) + 100) * 2, 0, 100);
        } catch (...) {
        }
        ap.active = state == "COMPLETED" && (chosen_status["bssid"] == ap.bssid || chosen_status["ssid"] == raw_ssid);
        wpa_classify_security(ap, flags);
        if (auto found = saved.find(ap.ssid); found != saved.end()) ap.saved_connections = found->second;
        auto [existing, inserted] = by_ssid.try_emplace(ap.ssid, ap);
        if (!inserted && !existing->second.active && (ap.active || ap.strength > existing->second.strength))
            existing->second = ap;
    };
    // Control replies are capped at 4 KiB, so SCAN_RESULTS gets truncated in crowded
    // places. Walk the BSS table one entry per request instead. MASK selects
    // id | bssid | freq | level | flags | ssid | "####" delimiter.
    constexpr auto mask = " MASK=0x21887";
    std::string command = std::string("BSS FIRST") + mask;
    bool walked = false;
    for (int guard = 0; guard < 1024 && wpa_request(bus, interface, command, reply); ++guard) {
        if (reply.empty() || reply.starts_with("FAIL") || reply.find('=') == std::string::npos) break;
        walked = true;
        std::map<std::string, std::string> fields;
        for (const auto &line : wpa_split(reply, '\n')) {
            auto equals = line.find('=');
            if (equals != std::string::npos) fields[line.substr(0, equals)] = line.substr(equals + 1);
        }
        add(fields["ssid"], fields["bssid"], fields["freq"], fields["level"], fields["flags"]);
        if (fields["id"].empty()) break;
        command = "BSS NEXT-" + fields["id"] + mask;
    }
    if (!walked && wpa_request(bus, interface, "SCAN_RESULTS", reply)) {
        // Older wpa_supplicant without BSS masks.
        for (auto &row : wpa_table(reply))
            add(row["ssid"], row["bssid"], row["frequency"], row["signal level"], row["flags"]);
    }
    for (auto &[ssid, ap] : by_ssid)
        status.access_points.push_back(std::move(ap));
    std::sort(status.access_points.begin(), status.access_points.end(), [](const WifiAccessPoint &a, const WifiAccessPoint &b) {
        if (a.active != b.active) return a.active;
        bool a_saved = !a.saved_connections.empty(), b_saved = !b.saved_connections.empty();
        if (a_saved != b_saved) return a_saved;
        if (a.strength != b.strength) return a.strength > b.strength;
        return a.ssid < b.ssid;
    });
    return status;
}

static bool wpa_has_key_mgmt(WifiBus *bus, const std::string &interface, const std::string &value) {
    TRACY_ZONE;
    auto &caps = bus->wpa_key_mgmt[interface];
    if (caps.empty()) {
        std::string reply;
        if (wpa_request(bus, interface, "GET_CAPABILITY key_mgmt", reply) && !reply.starts_with("FAIL"))
            caps = " " + wpa_trim(reply) + " ";
    }
    return caps.find(" " + value + " ") != std::string::npos;
}

static void wpa_restore_networks(WifiBus *bus, const std::string &interface) {
    TRACY_ZONE;
    auto found = bus->wpa_restore.find(interface);
    if (found == bus->wpa_restore.end()) return;
    std::string ignored;
    // ENABLE_NETWORK doesn't make wpa_supplicant leave a network it is connected to.
    for (const auto &id : found->second)
        wpa_ok(bus, interface, "ENABLE_NETWORK " + id, ignored);
    bus->wpa_restore.erase(found);
}

static bool wpa_select(WifiBus *bus, const std::string &interface, const std::string &id, std::string &error) {
    TRACY_ZONE;
    // "Select a network (disable others)": remember which networks were enabled so they
    // can be re-enabled once this attempt settles, before anything is saved.
    std::string reply;
    if (!bus->wpa_restore.contains(interface) && wpa_request(bus, interface, "LIST_NETWORKS", reply)) {
        std::vector<std::string> enabled;
        for (auto &row : wpa_table(reply))
            if (row["network id"] != id && row["flags"].find("DISABLED") == std::string::npos)
                enabled.push_back(row["network id"]);
        bus->wpa_restore[interface] = std::move(enabled);
    }
    bus->wpa_off.erase(interface);
    return wpa_ok(bus, interface, "SELECT_NETWORK " + id, error);
}

static bool wpa_connect(WifiBus *bus, const std::string &device_path, const WifiAccessPoint &ap,
                        const std::string &password, std::string &active_connection,
                        std::string &created_connection, std::string &error) {
    TRACY_ZONE;
    auto interface = device_path.substr(4);
    std::string id, saved_interface;
    if (!ap.saved_connections.empty() && wpa_parse_network_path(ap.saved_connections.front(), saved_interface, id)) {
        if (!wpa_select(bus, interface, id, error)) return false;
        active_connection = ap.saved_connections.front();
        return true;
    }
    if (ap.key_mgmt == "none" && password.size() != 5 && password.size() != 13 &&
        !((password.size() == 10 || password.size() == 26) &&
          std::all_of(password.begin(), password.end(), [](unsigned char c) { return std::isxdigit(c) != 0; }))) {
        error = "WEP keys must be 5 or 13 characters, or 10 or 26 hex digits.";
        return false;
    }
    std::string reply;
    if (!wpa_request(bus, interface, "ADD_NETWORK", reply, &error)) return false;
    id = wpa_trim(reply);
    if (id.empty() || id.starts_with("FAIL")) {
        error = "wpa_supplicant couldn't add the network.";
        return false;
    }
    created_connection = wpa_network_path(interface, id);
    auto set = [&](const std::string &field, const std::string &value) {
        return wpa_ok(bus, interface, "SET_NETWORK " + id + " " + field + " " + value, error);
    };
    // Value syntax per wpa_supplicant.conf: ssid as hex; psk as "passphrase" (8..63,
    // the parser reads up to the last quote) or 64 unquoted hex digits, where hex means
    // the raw PSK; sae_password / wep_key0 as "string" or hex bytes; key_mgmt as an
    // unquoted space-separated list.
    bool ok = set("ssid", wpa_hex(ap.ssid));
    if (ap.key_mgmt.empty()) {
        ok = ok && set("key_mgmt", "NONE");
    } else if (ap.key_mgmt == "owe") {
        ok = ok && set("key_mgmt", "OWE") && set("ieee80211w", "2"); // OWE requires PMF.
    } else if (ap.key_mgmt == "sae") {
        // "WPA3-Personal-only mode: ieee80211w=2 and key_mgmt=SAE".
        std::string key_mgmt = wpa_has_key_mgmt(bus, interface, "SAE-EXT-KEY") ? "SAE SAE-EXT-KEY" : "SAE";
        ok = ok && set("key_mgmt", key_mgmt) && set("sae_password", wpa_quote(password)) &&
            set("ieee80211w", "2");
    } else if (ap.key_mgmt == "none") {
        // Static WEP: key_mgmt=NONE plus wep_key0.
        bool ascii = password.size() == 5 || password.size() == 13;
        ok = ok && set("key_mgmt", "NONE") && set("wep_key0", ascii ? wpa_quote(password) : password) &&
            set("wep_tx_keyidx", "0");
    } else {
        // WPA/WPA2, and WPA2/WPA3 transition where SAE reuses psk for the SAE password.
        std::string key_mgmt = "WPA-PSK";
        if (wpa_has_key_mgmt(bus, interface, "WPA-PSK-SHA256")) key_mgmt += " WPA-PSK-SHA256";
        bool transition = ap.security == "WPA2/WPA3" && wpa_has_key_mgmt(bus, interface, "SAE");
        if (transition) key_mgmt += " SAE";
        bool raw = password.size() == 64 && std::all_of(password.begin(), password.end(),
            [](unsigned char c) { return std::isxdigit(c) != 0; });
        ok = ok && set("key_mgmt", key_mgmt) &&
            set("psk", raw ? password : "\"" + password + "\"");
        // PMF optional for RSN networks (needed by SHA256/SAE, harmless otherwise).
        if (ap.security != "WPA") ok = ok && set("ieee80211w", "1");
    }
    ok = ok && wpa_select(bus, interface, id, error);
    if (!ok) {
        std::string ignored;
        wpa_ok(bus, interface, "REMOVE_NETWORK " + id, ignored);
        wpa_restore_networks(bus, interface);
        created_connection.clear();
        return false;
    }
    active_connection = created_connection;
    return true;
}

static unsigned wpa_active_state(WifiBus *bus, const std::string &active_connection) {
    TRACY_ZONE;
    std::string interface, id, reply;
    if (!wpa_parse_network_path(active_connection, interface, id)) return 0;
    if (!wpa_request(bus, interface, "LIST_NETWORKS", reply)) return 0;
    for (auto &row : wpa_table(reply)) {
        if (row["network id"] != id) continue;
        auto flags = row["flags"];
        // Wrong keys and failed authentication make wpa_supplicant temp-disable the network.
        if (flags.find("DISABLED") != std::string::npos) return 4;
        auto status = wpa_status(bus, interface);
        if (status["wpa_state"] == "COMPLETED" && status["id"] == id) return 2;
        return 1;
    }
    return 0;
}

static bool wpa_forget(WifiBus *bus, const std::vector<std::string> &connections, std::string &error) {
    TRACY_ZONE;
    bool ok = true;
    std::vector<std::string> touched;
    for (const auto &path : connections) {
        std::string interface, id;
        if (!wpa_parse_network_path(path, interface, id)) continue;
        ok &= wpa_ok(bus, interface, "REMOVE_NETWORK " + id, error);
        if (std::find(touched.begin(), touched.end(), interface) == touched.end()) touched.push_back(interface);
    }
    for (const auto &interface : touched) {
        wpa_restore_networks(bus, interface);
        std::string ignored; // Fails harmlessly when update_config=0.
        wpa_ok(bus, interface, "SAVE_CONFIG", ignored);
    }
    return ok;
}

/*************************************************
 *
 * Wi-Fi backend dispatch (winbar's wifi_* functions)
 *
 *************************************************/

static bool wifi_is_wpa(const std::string &device_path) {
    return device_path.starts_with("wpa:");
}

WifiBus *wifi_backend_open() {
    return nm_open();
}

void wifi_backend_close(WifiBus *bus) {
    TRACY_ZONE;
    if (bus) {
        auto pending = bus->wpa_restore;
        for (const auto &[interface, ids] : pending) wpa_restore_networks(bus, interface);
        bus->wpa.clear();
    }
    nm_close(bus);
}

static std::string network_sysfs(const std::string &interface, const char *file) {
    std::string value;
    std::ifstream(std::string("/sys/class/net/") + interface + "/" + file) >> value;
    return value;
}

static bool network_physical(const std::string &interface) {
    return std::filesystem::exists("/sys/class/net/" + interface + "/device");
}

static bool network_wireless(const std::string &interface) {
    return std::filesystem::exists("/sys/class/net/" + interface + "/wireless") ||
        std::filesystem::exists("/sys/class/net/" + interface + "/phy80211");
}

static bool network_oper_up(const std::string &interface) {
    auto state = network_sysfs(interface, "operstate");
    // PPP and some virtual links report "unknown" while working.
    return state == "up" || state == "unknown";
}

NetworkLink default_network_link() {
    TRACY_ZONE;
    // winbar parsed `route` / `ip route`; read the kernel tables directly instead.
    std::string best;
    unsigned long best_metric = ~0ul;
    {
        std::ifstream routes("/proc/net/route");
        std::string line;
        std::getline(routes, line); // header
        while (std::getline(routes, line)) {
            std::istringstream fields(line);
            std::string interface, destination, gateway, flags, refcnt, use, metric, mask;
            if (!(fields >> interface >> destination >> gateway >> flags >> refcnt >> use >> metric >> mask)) continue;
            // Default route: destination and mask 0, RTF_UP set.
            if (destination != "00000000" || mask != "00000000" || !(std::stoul(flags, nullptr, 16) & 0x1)) continue;
            auto value = std::stoul(metric);
            if (value < best_metric) {
                best_metric = value;
                best = interface;
            }
        }
    }
    if (best.empty()) {
        // IPv6-only networks.
        std::ifstream routes("/proc/net/ipv6_route");
        std::string destination, prefix, source, source_prefix, next_hop, metric, refcnt, use, flags, interface;
        while (routes >> destination >> prefix >> source >> source_prefix >> next_hop >> metric >> refcnt >> use >> flags >> interface) {
            if (destination != std::string(32, '0') || prefix != "00" || interface == "lo") continue;
            if (next_hop == std::string(32, '0')) continue; // unreachable / blackhole defaults
            auto value = std::stoul(metric, nullptr, 16);
            if (value < best_metric) {
                best_metric = value;
                best = interface;
            }
        }
    }
    NetworkLink link;
    if (best.empty()) return link;
    if (!network_physical(best)) {
        // VPNs, bridges and other virtual links: report the physical link underneath.
        std::error_code error;
        std::string wired, wireless;
        for (std::filesystem::directory_iterator entries("/sys/class/net", error), end; !error && entries != end; entries.increment(error)) {
            auto name = entries->path().filename().string();
            if (!network_physical(name) || network_sysfs(name, "operstate") != "up") continue;
            (network_wireless(name) ? wireless : wired) = name;
        }
        if (!wired.empty()) best = wired;
        else if (!wireless.empty()) best = wireless;
    }
    link.interface = best;
    link.up = network_oper_up(best);
    link.wired = !network_wireless(best);
    return link;
}

WifiStatus wifi_backend_read(WifiBus *bus, const std::string &device_path) {
    TRACY_ZONE;
    if (!bus) return {};
    // Prefer NetworkManager when it owns the bus name, exactly like winbar.
    auto status = nm_read(bus, device_path);
    if (status.service_running) {
        bus->wpa.clear();
    } else {
        status = wpa_read(bus, device_path);
    }
    status.link = default_network_link();
    return status;
}

bool wifi_backend_scan(WifiBus *bus, const std::string &device_path, std::string &error) {
    TRACY_ZONE;
    if (!bus || device_path.empty()) return false;
    if (wifi_is_wpa(device_path)) {
        std::string reply;
        if (!wpa_request(bus, device_path.substr(4), "SCAN", reply, &error)) return false;
        if (reply.starts_with("FAIL-BUSY")) return true; // A scan is already running.
        if (reply.starts_with("FAIL")) error = "wpa_supplicant couldn't start a scan.";
        return !reply.starts_with("FAIL");
    }
    return nm_scan(bus, device_path, error);
}

bool wifi_backend_set_enabled(WifiBus *bus, const std::string &device_path, bool enabled, std::string &error) {
    TRACY_ZONE;
    if (!bus) return false;
    if (wifi_is_wpa(device_path)) {
        // winbar's toggle: DISCONNECT stays put until RECONNECT / REASSOCIATE / SELECT_NETWORK.
        auto interface = device_path.substr(4);
        if (!enabled) wpa_restore_networks(bus, interface);
        if (!wpa_ok(bus, interface, enabled ? "RECONNECT" : "DISCONNECT", error)) return false;
        if (enabled) bus->wpa_off.erase(interface);
        else bus->wpa_off.insert(interface);
        return true;
    }
    return nm_set_enabled(bus, enabled, error);
}

bool wifi_backend_connect(WifiBus *bus, const std::string &device_path, const WifiAccessPoint &ap,
                          const std::string &password, std::string &active_connection,
                          std::string &created_connection, std::string &error) {
    TRACY_ZONE;
    active_connection.clear();
    created_connection.clear();
    if (!bus || device_path.empty()) return false;
    if (wifi_is_wpa(device_path))
        return wpa_connect(bus, device_path, ap, password, active_connection, created_connection, error);
    return nm_connect(bus, device_path, ap, password, active_connection, created_connection, error);
}

bool wifi_backend_disconnect(WifiBus *bus, const std::string &device_path, std::string &error) {
    if (!bus || device_path.empty()) return false;
    if (wifi_is_wpa(device_path)) return wpa_ok(bus, device_path.substr(4), "DISCONNECT", error);
    return nm_disconnect(bus, device_path, error);
}

bool wifi_backend_forget(WifiBus *bus, const std::vector<std::string> &connections, std::string &error) {
    if (!bus || connections.empty()) return false;
    if (connections.front().starts_with("wpa:")) return wpa_forget(bus, connections, error);
    return nm_forget(bus, connections, error);
}

unsigned wifi_backend_active_state(WifiBus *bus, const std::string &active_connection) {
    if (!bus) return 0;
    if (active_connection.starts_with("wpa:")) return wpa_active_state(bus, active_connection);
    return nm_active_state(bus, active_connection);
}

unsigned wifi_backend_check_connectivity(WifiBus *bus) {
    TRACY_ZONE;
    if (!bus || !wifi_service_running(bus)) return 0;
    // Blocks until NetworkManager finishes its HTTP probe.
    auto reply = wifi_call(bus, nm_path, nm_service, "CheckConnectivity", nullptr, G_VARIANT_TYPE("(u)"),
        nullptr, nm_service, 15000);
    guint32 connectivity = 0;
    if (reply) g_variant_get(reply.get(), "(u)", &connectivity);
    return connectivity;
}

void wifi_backend_finish(WifiBus *bus, const std::string &active_connection, bool connected) {
    TRACY_ZONE;
    std::string interface, id;
    if (!bus || !wpa_parse_network_path(active_connection, interface, id)) return;
    wpa_restore_networks(bus, interface);
    std::string ignored; // winbar saved on menu close; persist once the outcome is known.
    if (connected) wpa_ok(bus, interface, "SAVE_CONFIG", ignored);
}
