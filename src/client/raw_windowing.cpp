#include "plugin_lifetime.h"
#include "tracy_helper.h"
#include <optional>
// wl_input.c
 
#include "client/raw_windowing.h"
#include "client/egl_window.h"
#include "drawing/context.h"

#include "heart.h"

#include <cairo-deprecated.h>
#include <cstddef>
#include <chrono>
#include <cmath>
#include <wayland-client-core.h>
#include <wayland-client-protocol.h>
#include <wayland-cursor.h>
#include <wayland-server-core.h>
#include <xkbcommon/xkbcommon-names.h>
#define _POSIX_C_SOURCE 200809L
#include <poll.h>    // for POLLIN, POLLOUT, POLLERR, etc.
#include <errno.h>   // for EAGAIN, EINTR, and other errno constants
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <string>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <ctype.h>
#include <sys/timerfd.h>

#include <wayland-client.h>
#include <vector>
#include <cairo.h>
#include <pango/pangocairo.h>
#include <wayland-client.h>
#include <cairo/cairo.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <functional>
#include <climits>
#include <atomic>

extern "C" {
#define namespace namespace_
#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#undef namespace
#include "xdg-shell-client-protocol.h"
#include "xdg-output-unstable-v1-client-protocol.h"
#include "fractional-scale-v1-client-protocol.h"
#include "wp-viewporter-client-protocol.h"
#include "cursor-shape-v1-client-protocol.h"
#include "wlr-foreign-toplevel-management-unstable-v1-client-protocol.h"
}

#include <xkbcommon/xkbcommon.h>
#include <xkbcommon/xkbcommon-keysyms.h>

#include "../include/container.h"
#include "../include/events.h"
#include "../include/hypriso.h"

#ifdef TRACY_ENABLE
#include "tracy/Tracy.hpp"
#endif

static std::atomic<int> unique_id = 0;
static uint32_t popup_reposition_token = 1;

struct wl_window;
struct wl_context;

bool wl_window_resize_buffer(struct wl_window *win, int new_width, int new_height);

#define WL_TRIPLE_BUFFER_COUNT 3

struct wl_buffer_slot {
    wl_buffer *buffer = nullptr;
    // Software fallback only; the OpenGL path presents through EGL.
    std::unique_ptr<drawing::Context> cr;

    void *data = nullptr;
    size_t size = 0;
    int stride = 0;

    bool busy = false;
};

struct output {
    int id = -1;
    std::string name = "--notsetyet--";
    struct wl_output *output = nullptr;
    bool received_geom = false;
    int32_t physical_height = -1;
    int32_t physical_width  = -1;
};

struct clipboard_offer_state {
    wl_data_offer *offer = nullptr;
    std::vector<std::string> mime_types;
    bool selected = false;
    int active_reads = 0;
    uint32_t dnd_action = 0; // action the compositor picked for a drag offer
};

struct clipboard_source_state {
    wl_data_source *source = nullptr;
    wl_context *ctx = nullptr;
    std::string text;
};

struct clipboard_read_state {
    int fd = -1;
    std::string text;
    clipboard_offer_state *offer = nullptr;
    std::function<void(std::string)> callback;
    bool finish_dnd = false; // a drop: send wl_data_offer.finish before releasing the offer
};

struct pending_pointer_axis_event {
    uint32_t axis = WL_POINTER_AXIS_VERTICAL_SCROLL;
    bool has_event = false;
    bool has_delta = false;
    double delta = 0.0;
    uint32_t time = 0;
    bool has_discrete = false;
    int32_t discrete = 0;
    bool has_value120 = false;
    int32_t value120 = 0;
    bool has_stop = false;
    uint32_t stop_time = 0;
    bool has_relative_direction = false;
    uint32_t relative_direction = 0;

    void clear_payload() {
    TRACY_ZONE;
        has_event = false;
        has_delta = false;
        delta = 0.0;
        time = 0;
        has_discrete = false;
        discrete = 0;
        has_value120 = false;
        value120 = 0;
        has_stop = false;
        stop_time = 0;
        has_relative_direction = false;
        relative_direction = 0;
    }
};

struct pending_pointer_frame_event {
    bool has_source = false;
    uint32_t source = WL_POINTER_AXIS_SOURCE_WHEEL;
    pending_pointer_axis_event axes[2];

    pending_pointer_frame_event() {
        axes[0].axis = WL_POINTER_AXIS_VERTICAL_SCROLL;
        axes[1].axis = WL_POINTER_AXIS_HORIZONTAL_SCROLL;
    }
};

// Wayland axis units per second. Raise this to prevent small motions from gliding.
static constexpr double touchpad_glide_min_velocity = 35.0;

struct pointer_scroll_axis {
    // Release velocity comes from the net motion over this window, not from
    // the last few samples: fingers often roll back slightly as they lift, and
    // following that jitter made the glide run opposite to the swipe.
    static constexpr uint32_t velocity_window_ms = 100;
    static constexpr int max_samples = 32;

    bool tracking = false;
    bool coasting = false;
    uint32_t time = 0;
    int direction = 0;
    double velocity = 0.0; // Wayland axis units per second.
    uint32_t sample_times[max_samples] = {};
    double sample_deltas[max_samples] = {};
    int sample_count = 0;
    int sample_next = 0;

    void sample(double delta, uint32_t now) {
    TRACY_ZONE;
        // A compositor may send axis(0) with axis_stop when fingers lift.
        // It is a terminator, not a measurement of the release velocity.
        if (delta == 0.0) return;
        const uint32_t elapsed = now - time; // Handles Wayland timestamp wraparound.
        if (!tracking || elapsed > velocity_window_ms) {
            sample_count = 0;
            sample_next = 0;
        }
        sample_times[sample_next] = now;
        sample_deltas[sample_next] = delta;
        sample_next = (sample_next + 1) % max_samples;
        if (sample_count < max_samples) sample_count++;
        velocity = 0.0;
        tracking = true;
        coasting = false;
        time = now;
    }

    // Net distance over the recent window divided by the time it covered. The
    // oldest sample's delta happened before its timestamp, so it only marks
    // where the window starts.
    double release_velocity() const {
    TRACY_ZONE;
        double distance = 0.0;
        uint32_t oldest = time;
        for (int i = 0; i < sample_count; ++i) {
            const int index = (sample_next - 1 - i + max_samples) % max_samples;
            const uint32_t age = time - sample_times[index];
            if (age > velocity_window_ms) break;
            oldest = sample_times[index];
            if (i + 1 < sample_count && time - sample_times[(index - 1 + max_samples) % max_samples] <= velocity_window_ms)
                distance += sample_deltas[index];
        }
        const uint32_t span = time - oldest;
        if (span < 8) return 0.0;
        return distance * 1000.0 / span;
    }

    void stop(uint32_t now) {
    TRACY_ZONE;
        velocity = tracking && now - time <= 100 ? release_velocity() : 0.0;
        coasting = std::abs(velocity) >= touchpad_glide_min_velocity;
        tracking = false;
        sample_count = 0;
        sample_next = 0;
        if (!coasting) velocity = 0.0;
    }

    double advance(double seconds) {
    TRACY_ZONE;
        if (!coasting) return 0.0;
        // Integrate exponential friction so distance is independent of timer cadence.
        constexpr double friction = 4.5;
        const double decay = std::exp(-friction * seconds);
        const double delta = velocity * (1.0 - decay) / friction;
        velocity *= decay;
        if (std::abs(velocity) < 5.0) coasting = false;
        return delta;
    }
};

struct wl_context {
    int wake_pipe[2];
    int id;
    RawApp *ra;

    std::vector<std::shared_ptr<PolledFunction>> polled_fds;
    std::mutex poll_mutex;

    void watch_fd(PolledFunction handler) {
        std::lock_guard lock(poll_mutex);
        polled_fds.push_back(std::make_shared<PolledFunction>(std::move(handler)));
    }

    bool unwatch_fd(int fd) {
        std::lock_guard lock(poll_mutex);
        return std::erase_if(polled_fds, [fd](const auto &handler) { return handler->fd == fd; }) != 0;
    }

    auto poll_snapshot() {
        std::lock_guard lock(poll_mutex);
        return polled_fds;
    }

    bool still_watched(const std::shared_ptr<PolledFunction> &handler) {
        std::lock_guard lock(poll_mutex);
        return std::find(polled_fds.begin(), polled_fds.end(), handler) != polled_fds.end();
    }
    
    std::vector<std::function<void()>> functions_to_call;
    std::mutex functions_mut;
    std::atomic_bool have_functions_to_execute = false;

    using StopCallback = std::stop_callback<std::function<void()>>;
    std::optional<StopCallback> plugin_stop;
    std::optional<StopCallback> app_stop;
  
    // close_app() may be called from a thread other than the Wayland event loop.
    // Keep the stop request synchronized with the loop that owns `display`.
    std::atomic_bool running { true };
    
    struct wl_display *display = nullptr;
    
    struct wl_registry *registry = nullptr;
    struct wl_compositor *compositor = nullptr;
    struct wl_shm *shm = nullptr;
    struct wl_seat *seat = nullptr;
    struct wl_data_device_manager *data_device_manager = nullptr;
    struct wl_data_device *data_device = nullptr;
    clipboard_offer_state *selection_offer = nullptr;
    clipboard_offer_state *drag_offer = nullptr;
    wl_window *dnd_window = nullptr; // window a drag-and-drop is currently over
    uint32_t dnd_serial = 0;         // serial of the last wl_data_device.enter
    bool dnd_accepting = false;      // the current drag offer is accepted at the cursor
    float dnd_x = 0, dnd_y = 0;      // last drag position, surface-local logical pixels
    clipboard_source_state *clipboard_source = nullptr;
    std::vector<clipboard_offer_state *> clipboard_offers;
    std::vector<clipboard_read_state *> clipboard_reads;
    uint32_t last_keyboard_serial = 0;
    bool has_keyboard_serial = false;
    struct xdg_wm_base *wm_base = nullptr;
    struct zwlr_layer_shell_v1 *layer_shell = nullptr;
    struct wl_keyboard *keyboard = nullptr;
    struct wl_pointer *pointer = nullptr;
    struct xkb_context *xkb_ctx = nullptr;
    struct wp_fractional_scale_manager_v1 *fractional_scale_manager = nullptr;
    struct wp_viewporter *viewporter = nullptr;
    struct wp_cursor_shape_manager_v1 *shape_manager = nullptr;
    struct wp_cursor_shape_device_v1 *shape_device = nullptr;
    struct zwlr_foreign_toplevel_manager_v1 *top_level_manager = nullptr;
    struct xkb_keymap *keymap = nullptr;
    struct xkb_state *xkb_state = nullptr;
    xkb_mod_index_t mod_shift;
    xkb_mod_index_t mod_caps;
    xkb_mod_index_t mod_alt;
    xkb_mod_index_t mod_ctrl;
    xkb_mod_index_t mod_super;
    int most_recently_pressed = -1;
    int key_repeat_timer_fd = -1;
    int key_repeat_rate = 100;
    int key_repeat_delay = 100;
    uint32_t last_pointer_button_serial = 0;
    // Most recent button or key press: popups opened from the keyboard grab with it.
    uint32_t last_input_serial = 0;
    pending_pointer_frame_event pointer_axis_pending;
    pointer_scroll_axis pointer_scroll_axes[2];
    wl_window *pointer_scroll_window = nullptr;
    int pointer_scroll_timer_fd = -1;
    std::chrono::steady_clock::time_point pointer_scroll_tick;

    std::vector<output *> outputs;
    uint32_t shm_format;

    std::vector<wl_window *> windows;
};

static pending_pointer_axis_event *pointer_pending_axis(wl_context *ctx, uint32_t axis) {
    TRACY_ZONE;
    for (auto &pending : ctx->pointer_axis_pending.axes) {
        if (pending.axis == axis) return &pending;
    }
    return nullptr;
}

struct wl_window {
    int id;
    bool keeper_of_life = true; // While this window exists app should continue to run
    RawWindow *rw = nullptr;
    bool configured = false;
    
    struct wl_context *ctx = nullptr;
    struct wl_surface *surface = nullptr;
    struct xdg_surface *xdg_surface = nullptr;
    struct xdg_toplevel *xdg_toplevel = nullptr;
    struct xdg_popup *xdg_popup = nullptr;
    struct zwlr_layer_surface_v1 *layer_surface = nullptr;
    struct wl_output *output = nullptr;
    struct wl_shm_pool *pool = nullptr;
    struct wp_fractional_scale_v1 *fractional_scale = nullptr;
    wp_viewport *viewport = nullptr;
    wl_buffer_slot slots[WL_TRIPLE_BUFFER_COUNT];
    bool dropped_frame = false;
    bool resize_next = false;
    std::atomic_bool redraw_requested { false };
    struct wl_callback *frame_callback = nullptr;

    struct wl_cursor_theme *cursor_theme = nullptr;
    struct wl_cursor *cursor = nullptr;
    struct wl_surface *cursor_surface = nullptr;

    float current_fractional_scale = 1.0; // default value
    bool fractional_scale_set_once = false;

    std::function<void(wl_window *)> on_render = nullptr;

    // OpenGL ES presentation (default). When EGL/ES3 is unavailable, or
    // MYLAR_RENDERER=cairo, the shm slots with Cairo contexts are used instead.
    // The EGL window itself is created lazily by on_window_render: popups are
    // opened from input handlers holding RawApp::mutex, which the compositor
    // thread also takes, and EGL surface creation may round-trip to it.
    std::unique_ptr<EGLWindow> gpu;
    bool use_gpu = false;
    bool gpu_decided = false;
    bool gpu_failed = false;

    drawing::Context *cr = nullptr;  // the gpu context, or slots[0]'s, for API use
    
    int pending_width, pending_height; // recieved from configured event
    int min_width = 0, min_height = 0; // applied after first configure so initial size is (w,h)
    int max_width = 0, max_height = 0;

    int logical_width, logical_height;
    int scaled_w, scaled_h;

    double cur_x = 0;
    double cur_y = 0;

    std::string title;
    std::string app_id;
    bool has_pointer_focus = false;
    bool has_keyboard_focus = false;
    // An xdg_popup that asked for a grab; the compositor gives it keyboard focus itself.
    bool popup_grabbed = false;
    // Last keyboard interactivity mode sent for this layer surface.
    uint32_t keyboard_interactivity = ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE;
    bool is_layer = true;
    std::atomic_bool marked_for_closing = false;

    RawWindowSettings::PopupPositioner popup_positioner = {};
    bool popup_use_fallback_anchor_rect = false;
    int popup_fallback_anchor_x = 0;
    int popup_fallback_anchor_y = 0;
};

static std::recursive_mutex registry_mutex;
std::vector<wl_context *> apps;
std::vector<wl_window *> windows;

// Raw lookup results are for the owning loop. Cross-thread operations hold
// registry_mutex through the enqueue or wake, never through client callbacks.
static wl_context *find_context(RawApp *app) {
    TRACY_ZONE;
    std::lock_guard lock(registry_mutex);
    for (auto ctx : apps)
        if (ctx->ra == app)
            return ctx;
    return nullptr;
}

static wl_window *find_window(RawWindow *window) {
    TRACY_ZONE;
    std::lock_guard lock(registry_mutex);
    for (auto win : windows)
        if (win->rw == window)
            return win;
    return nullptr;
}

static void register_window(wl_window *window) {
    std::lock_guard lock(registry_mutex);
    windows.push_back(window);
}

static struct wl_buffer *create_shm_buffer(struct wl_context *d, int width, int height);
static struct wl_buffer *get_attach_buffer(struct wl_window *win);
void wl_window_destroy(wl_window *win);
static void commit_initial_buffer(wl_window *win);

static void buffer_release(void *data, struct wl_buffer *wl_buffer) {
    TRACY_ZONE;
    log("buffer released and available");
    auto win = (wl_window *) data;
    for (int i = 0; i < WL_TRIPLE_BUFFER_COUNT; i++) {
        if (win->slots[i].buffer == wl_buffer) {
            win->slots[i].busy = false;
            break;
        }
    }
    if (win->dropped_frame) {
        win->dropped_frame = false;
        if (win->on_render) win->on_render(win);
    }
}

static const struct wl_buffer_listener buffer_listener = {
    .release = buffer_release,
};

static void handle_toplevel_close(void *data, struct xdg_toplevel *toplevel) {
    TRACY_ZONE;
    auto win = (wl_window *) data;
    win->marked_for_closing = true;
    // printf("Compositor requested window close\n");
    //running = false;  // set your main loop flag to exit
}

static void handle_toplevel_configure(
    void *data,
    struct xdg_toplevel *toplevel,
    int32_t width,
    int32_t height,
    struct wl_array *states)
{
    TRACY_ZONE;
    auto win = (wl_window *) data;

    // Save for later (don’t resize yet)
    if (width > 0) win->pending_width  = width;
    if (height > 0) win->pending_height = height;
    //wl_window_resize_buffer(win, width, height);
    //wl_window_draw(win);

    // Usually you’d handle resize here
    // printf("size reconfigured\n");
}

int create_timerfd_ms(uint32_t time_ms) {
    TRACY_ZONE;
    // 1. Create the timerfd
    int tfd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    if (tfd < 0) {
        return -1;
    }

    // 2. Prepare the time specification
    struct itimerspec ts;
    ts.it_interval.tv_sec = 0;
    ts.it_interval.tv_nsec = 0;

    // Handle the 0ms case: timerfd_settime disarms if tv_sec/tv_nsec are both 0.
    // If 0 is passed, we set the smallest possible expiration (1 nanosecond).
    if (time_ms == 0) {
        ts.it_value.tv_sec = 0;
        ts.it_value.tv_nsec = 1;
    } else {
        ts.it_value.tv_sec = time_ms / 1000;
        ts.it_value.tv_nsec = (time_ms % 1000) * 1000000L;
    }

    // 3. Set the timer
    // Flags = 0 means relative time (it expires 'time_ms' from now)
    if (timerfd_settime(tfd, 0, &ts, NULL) < 0) {
        close(tfd);
        return -1;
    }

    return tfd;
}

void timerfd_update(int tfd, uint32_t ms) {
    TRACY_ZONE;
    struct itimerspec ts = {0};
    ts.it_value.tv_sec  = ms / 1000;
    ts.it_value.tv_nsec = (ms % 1000) * 1000000L;
    // interval stays zero: still one-shot
    timerfd_settime(tfd, 0, &ts, NULL);
}

static void timerfd_stop(int tfd) {
    TRACY_ZONE;
    if (tfd < 0)
        return;
    struct itimerspec ts = {};
    timerfd_settime(tfd, 0, &ts, nullptr);
}

// After a resize the old buffers are gone and the fresh ones are blank. Paint into them
// right away instead of waiting on a frame callback that was requested for the old size,
// otherwise the surface shows a transparent buffer until the callback fires.
// Returns true if a painted buffer was attached and committed.
static bool paint_after_resize(wl_window *win) {
    TRACY_ZONE;
    if (win->frame_callback) {
        wl_callback_destroy(win->frame_callback);
        win->frame_callback = nullptr;
    }
    if (!win->on_render)
        return false;
    win->on_render(win);
    return win->frame_callback != nullptr;
}

static bool config_surface(wl_window *win, uint32_t w, uint32_t h) {
    TRACY_ZONE;
    wl_window_resize_buffer(win, win->pending_width, win->pending_height);
    if (win->rw && win->rw->on_resize) {
        win->rw->on_resize(win->rw, win->scaled_w, win->scaled_h);
    }
    return paint_after_resize(win);
}

static void handle_surface_configure(void *data,
			  struct xdg_surface *xdg_surface,
			  uint32_t serial) {
    TRACY_ZONE;
    struct wl_window *win = (struct wl_window *)data;

    xdg_surface_ack_configure(xdg_surface, serial);

    bool painted = false;
    if (win->pending_width > 0 && win->pending_height > 0 &&
        (win->pending_width != win->logical_width || win->pending_height != win->logical_height)) {
        if (win->configured) {
            painted = config_surface(win, win->pending_width, win->pending_height);
        } else if (win->xdg_popup) {
            wl_window_resize_buffer(win, win->pending_width, win->pending_height);
        }
    }

    bool first_configure = !win->configured;
    if (first_configure && win->xdg_toplevel) {
        xdg_toplevel_set_min_size(win->xdg_toplevel, win->min_width, win->min_height);
        if (win->max_width > 0 || win->max_height > 0)
            xdg_toplevel_set_max_size(win->xdg_toplevel, win->max_width, win->max_height);
    }
    win->configured = true;
    if (painted)
        return; // the paint already committed (and carried the ack)
    // Only attach on the first configure; afterwards a bare commit keeps the last painted
    // buffer instead of swapping in slot 0, which may be stale or blank.
    log("surface commit");
    if (first_configure) {
        commit_initial_buffer(win);
        return;
    }
    wl_surface_commit(win->surface);
}

static const struct xdg_surface_listener xdg_surface_listener = {
    .configure = handle_surface_configure, 	 
};

static const struct xdg_toplevel_listener xdg_toplevel_listener = {
    .configure = handle_toplevel_configure,
    .close = handle_toplevel_close,
};

static void handle_popup_configure(void *data, struct xdg_popup *popup, int32_t x, int32_t y, int32_t width, int32_t height) {
    TRACY_ZONE;
    (void) popup;
    (void) x;
    (void) y;
    auto win = (wl_window *) data;
    if (width > 0) win->pending_width = width;
    if (height > 0) win->pending_height = height;
}

static void handle_popup_done(void *data, struct xdg_popup *popup) {
    TRACY_ZONE;
    (void) popup;
    auto win = (wl_window *) data;
    win->marked_for_closing = true;
    // Popups nested under a dismissed one go with it.
    if (win->rw) {
        auto children = win->rw->children;
        for (auto child : children)
            windowing::close_window(child);
    }
}

static void handle_popup_repositioned(void *data, struct xdg_popup *popup, uint32_t token) {
    (void) data;
    (void) popup;
    (void) token;
}

static const struct xdg_popup_listener xdg_popup_listener = {
    .configure = handle_popup_configure,
    .popup_done = handle_popup_done,
    .repositioned = handle_popup_repositioned,
};

/* ---- helper: create a simple shm buffer so surface is mapped ---- */
static int create_shm_file(size_t size) {
    TRACY_ZONE;
    char temp[] = "/tmp/wl-shm-XXXXXX";
    int fd = mkstemp(temp);
    if (fd >= 0) {
        unlink(temp); // unlink so it is removed after close
        if (ftruncate(fd, size) < 0) {
            close(fd);
            return -1;
        }
    }
    return fd;
}

static int create_anonymous_file(off_t size) {
    TRACY_ZONE;
    char path[] = "/dev/shm/wayland-shm-XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) {
        fprintf(stderr, "mkstemp failed: %s\n", strerror(errno));
        return -1;
    }
    unlink(path);
    if (ftruncate(fd, size) < 0) {
        fprintf(stderr, "ftruncate failed: %s\n", strerror(errno));
        close(fd);
        return -1;
    }
    return fd;
}

static void destroy_shm_buffer(struct wl_window *win) {
    TRACY_ZONE;
    for (int i = 0; i < WL_TRIPLE_BUFFER_COUNT; i++) {
        wl_buffer_slot *slot = &win->slots[i];
        slot->cr.reset();
        if (slot->buffer) {
            wl_buffer_destroy(slot->buffer);
            slot->buffer = nullptr;
        }
        if (slot->data) {
            munmap(slot->data, slot->size);
            slot->data = nullptr;
        }
        slot->size = 0;
        slot->stride = 0;
        slot->busy = false;
    }
    if (!win->use_gpu) {
        win->cr = nullptr;
        if (win->rw)
            win->rw->drawing_context = nullptr;
    }
}

static wl_buffer *get_attach_buffer(struct wl_window *win) {
    return win->slots[0].buffer;
}

void on_window_render(wl_window *win);

// Commits the surface so it maps / carries an ack. The shm path attaches its
// first slot; EGL attaches its own buffers on swap, so attaching anything here
// (especially a null shm buffer) would unmap the surface.
static void commit_initial_buffer(wl_window *win) {
    TRACY_ZONE;
    if (win->use_gpu) {
        if (win->configured && win->on_render && !win->frame_callback && !win->marked_for_closing)
            on_window_render(win);
        else
            wl_surface_commit(win->surface);
        return;
    }
    wl_surface_attach(win->surface, get_attach_buffer(win), 0, 0);
    wl_surface_commit(win->surface);
}

static void surface_frame_done(void *data, struct wl_callback *callback, uint32_t time) {
    TRACY_ZONE;
    auto win = static_cast<wl_window *>(data);
    wl_callback_destroy(callback);
    win->frame_callback = nullptr;
    if (win->redraw_requested.load() && win->on_render)
        win->on_render(win);
}

static const struct wl_callback_listener surface_frame_listener = {
    .done = surface_frame_done,
};

void on_window_render(wl_window *win) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    if (!win->ctx->running || win->marked_for_closing) return;
    win->redraw_requested.store(true);
    // All paint paths share this gate, including input callbacks and redraw_now.
    // Keep the update pending until the compositor invites the next frame.
    if (win->frame_callback) return;
    // An EGL swap attaches a buffer; xdg surfaces must not get one before
    // their first configure. handle_surface_configure paints once it arrives.
    if (win->use_gpu && !win->configured) return;
    // Handlers not wired yet, so presenting now shows an empty frame. Drop the
    // request (clearing the flag so windowing::redraw wakes the loop again):
    // open_mylar_window requests the first frame once they are.
    if (win->rw && !win->rw->on_render) {
        win->redraw_requested.store(false);
        return;
    }
    if (win->resize_next) {
        wl_window_resize_buffer(win, win->logical_width, win->logical_height);
        win->resize_next = false;
    }
    if (win->use_gpu && !win->gpu) {
        try {
            win->gpu = std::make_unique<EGLWindow>(win->ctx->display, win->surface, win->scaled_w, win->scaled_h);
            win->cr = win->gpu->context();
        } catch (const std::exception &error) {
            // Keep a software path on machines without EGL/ES3 support.
            fprintf(stderr, "OpenGL unavailable; using Cairo: %s\n", error.what());
            win->gpu.reset();
            win->use_gpu = false;
            win->gpu_failed = true;
            if (!wl_window_resize_buffer(win, win->logical_width, win->logical_height))
                return;
        }
    }
    log("on_window_render");
    wl_buffer_slot *slot = nullptr;
    for (int i = 0; !win->gpu && i < WL_TRIPLE_BUFFER_COUNT; i++) {
        if (win->slots[i].cr && !win->slots[i].busy) {
            slot = &win->slots[i];
            break;
        }
    }
    if (!win->gpu && !slot) {
        win->dropped_frame = true;
        return;
    }

    win->dropped_frame = false;
    win->redraw_requested.store(false);
    fprintf(stderr, "TMPFRAME %s %dx%d scale=%.2f set_once=%d\n", win->app_id.c_str(), win->scaled_w, win->scaled_h, win->current_fractional_scale, win->rw ? win->rw->fractional_scale_set_once : -1);
    // Install the gate before painting: paint callbacks may request another frame.
    win->frame_callback = wl_surface_frame(win->surface);
    wl_callback_add_listener(win->frame_callback, &surface_frame_listener, win);
    drawing::Context *context = nullptr;
    if (win->gpu) {
        try {
            win->gpu->begin_frame();
        } catch (const std::exception &error) {
            if (win->ctx && win->ctx->running)
                fprintf(stderr, "OpenGL begin_frame failed: %s\n", error.what());
            return;
        }
        context = win->gpu->context();
    } else {
        context = slot->cr.get();
        context->begin_frame();
    }
    if (win->rw) {
        win->rw->drawing_context = context;
        if (win->rw->on_render) {
            win->rw->on_render(win->rw, win->scaled_w, win->scaled_h);
        }
    }
    if (win->gpu) {
        // eglSwapBuffers attaches, damages and commits (carrying the frame callback).
        try {
            win->gpu->present();
        } catch (const std::exception &error) {
            fprintf(stderr, "OpenGL present failed: %s\n", error.what());
        }
        return;
    }
    context->flush();
    wl_surface_attach(win->surface, slot->buffer, 0, 0);
    wl_surface_damage_buffer(win->surface, 0, 0, INT32_MAX, INT32_MAX);
    log("surface commit");
    wl_surface_commit(win->surface);
    slot->busy = true;
}

bool wl_window_resize_buffer(struct wl_window *win, int _new_width, int _new_height) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
 
    log("wl_window_resize_buffer");
    win->logical_width = std::max(1, _new_width);
    win->logical_height = std::max(1, _new_height);
    win->scaled_w = std::max(1, (int)(win->logical_width * win->current_fractional_scale));
    win->scaled_h = std::max(1, (int)(win->logical_height * win->current_fractional_scale));

    if (!win->gpu_decided) {
        const char *renderer = std::getenv("MYLAR_RENDERER");
        win->use_gpu = !renderer || std::string(renderer) != "cairo";
        win->gpu_decided = true;
    }
    if (win->use_gpu) {
        // Never blocks: the drawable and GL target are resized on the next frame.
        if (win->gpu)
            win->gpu->resize(win->scaled_w, win->scaled_h);
        win->cr = win->gpu ? win->gpu->context() : drawing::placeholder_context();
        if (win->rw) {
            win->rw->drawing_context = win->cr;
            win->on_render = on_window_render;
        }
        if (win->viewport) {
            wl_surface_set_buffer_scale(win->surface, std::ceil(win->current_fractional_scale * 120.0));
            wp_viewport_set_destination(win->viewport, win->logical_width, win->logical_height);
        }
        return true;
    }

    destroy_shm_buffer(win);

    const int stride = win->scaled_w * 4;
    const size_t size = (size_t)stride * win->scaled_h;

    for (int i = 0; i < WL_TRIPLE_BUFFER_COUNT; i++) {
        wl_buffer_slot *slot = &win->slots[i];
        int fd = create_anonymous_file((off_t)size);
        if (fd < 0) {
            fprintf(stderr, "Failed to create shm file\n");
            destroy_shm_buffer(win);
            return false;
        }

        void *data = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (data == MAP_FAILED) {
            fprintf(stderr, "mmap failed: %s\n", strerror(errno));
            close(fd);
            destroy_shm_buffer(win);
            return false;
        }

        struct wl_shm_pool *pool = wl_shm_create_pool(win->ctx->shm, fd, (int)size);
        struct wl_buffer *buffer =
            wl_shm_pool_create_buffer(pool, 0, win->scaled_w, win->scaled_h, stride, WL_SHM_FORMAT_ARGB8888);
        wl_shm_pool_destroy(pool);
        close(fd);

        if (!buffer) {
            fprintf(stderr, "Failed to create wl_buffer\n");
            munmap(data, size);
            destroy_shm_buffer(win);
            return false;
        }

        slot->buffer = buffer;
        slot->data = data;
        slot->size = size;
        slot->stride = stride;

        try {
            slot->cr = drawing::create_cairo_context((unsigned char *)data, win->scaled_w, win->scaled_h, stride);
        } catch (const std::exception &error) {
            fprintf(stderr, "Failed to create drawing context: %s\n", error.what());
            destroy_shm_buffer(win);
            return false;
        }
        wl_buffer_add_listener(slot->buffer, &buffer_listener, win);
    }

    win->cr = win->slots[0].cr.get();
    if (win->rw)
        win->rw->drawing_context = win->cr;

    if (win->rw) {
        win->on_render = on_window_render;
    }

    if (win->viewport) {
        wl_surface_set_buffer_scale(win->surface, std::ceil(win->current_fractional_scale * 120.0));
        
        wp_viewport_set_destination(win->viewport, win->logical_width, win->logical_height);
    }

    return true;
}

static bool config_layer_shell(wl_window *win, uint32_t width, uint32_t height);

static void handle_fractional_scale_preferred_scale(
    void *data,
    wp_fractional_scale_v1 *obj,
    uint32_t scale)
{
    TRACY_ZONE;
    auto win = (wl_window *) data;
    if (!win->rw || find_window(win->rw) != win)
        return;
    win->rw->fractional_scale_set_once = true;
    win->current_fractional_scale = ((float) scale) / 120.0f;

    if (win->rw) {
        win->rw->dpi = win->current_fractional_scale;
        if (win->rw->on_scale_change)
            win->rw->on_scale_change(win->rw, win->rw->dpi);
    }

    win->resize_next = true;

    wl_surface_set_buffer_scale(win->surface, std::ceil(scale));

    wp_viewport_set_destination(win->viewport,
                                win->logical_width,
                                win->logical_height);

    wl_surface_commit(win->surface);

    if (win->rw)
        windowing::redraw(win->rw);
}

// Uses a known scale before the compositor sends one (it does so only after
// the surface maps). The next frame resizes the buffers to match; the real
// preferred_scale event later corrects it if the guess was wrong.
static void apply_scale_hint(wl_window *win, float scale) {
    TRACY_ZONE;
    if (!win->rw)
        return;
    win->rw->fractional_scale_set_once = true;
    win->current_fractional_scale = scale;
    win->rw->dpi = scale;
    win->resize_next = true;
}

static const wp_fractional_scale_v1_listener fractional_scale_listener = {
    .preferred_scale = handle_fractional_scale_preferred_scale
};

bool still_need_work(wl_context *ctx) {
    TRACY_ZONE;
    bool any_false = false;
    for (auto o : ctx->outputs) {
        if (!o->received_geom) {
            any_false = true;
        }
        if (o->name == "--notsetyet--")
            any_false = true;
    }
    return any_false;
}

struct wl_window *wl_window_create(struct wl_context *ctx,
                                   int width, int height,
                                   int min_width, int min_height,
                                   const char *title, RawWindow *rw, std::string app_id,
                                   struct xdg_toplevel *parent_toplevel = nullptr,
                                   int max_width = 0, int max_height = 0)
{
    TRACY_ZONE;
    struct wl_window *win = new wl_window;
    win->ctx = ctx;
    win->logical_width = width;
    win->logical_height = height;
    win->scaled_w = win->logical_width * win->current_fractional_scale;
    win->scaled_h = win->logical_height * win->current_fractional_scale;
    win->title = title;
    win->pending_width = width;
    win->pending_height = height;
    win->min_width = min_width;
    win->min_height = min_height;
    win->max_width = max_width;
    win->max_height = max_height;
    win->pool = NULL;
    win->rw = rw;
    win->app_id = app_id;

    // 1️⃣ Create surface
    win->surface = wl_compositor_create_surface(ctx->compositor);
    if (!win->surface) {
        fprintf(stderr, "Failed to create wl_surface\n");
        delete win;
        return nullptr;
    }

    win->viewport = wp_viewporter_get_viewport(ctx->viewporter, win->surface); 

    // 2️⃣ Get xdg_surface
    win->xdg_surface = xdg_wm_base_get_xdg_surface(ctx->wm_base, win->surface);
    if (!win->xdg_surface) {
        fprintf(stderr, "Failed to get xdg_surface\n");
        wl_surface_destroy(win->surface);
        delete win;
        return nullptr;
    }

    // 3️⃣ Add surface listener BEFORE committing
    xdg_surface_add_listener(win->xdg_surface, &xdg_surface_listener, win);

    // 4️⃣ Create toplevel
    win->xdg_toplevel = xdg_surface_get_toplevel(win->xdg_surface);
    if (!win->xdg_toplevel) {
        fprintf(stderr, "Failed to get xdg_toplevel\n");
        xdg_surface_destroy(win->xdg_surface);
        wl_surface_destroy(win->surface);
        delete win;
        return nullptr;
    }

    // 5️⃣ Add toplevel listener
    xdg_toplevel_add_listener(win->xdg_toplevel, &xdg_toplevel_listener, win);

    // 6️⃣ Set metadata (min_size set after first configure so window opens at requested w×h)
    xdg_toplevel_set_title(win->xdg_toplevel, title ? title : "Wayland Window");
    
    xdg_toplevel_set_app_id(win->xdg_toplevel, win->app_id.c_str()); 
    // Before the initial commit, so the compositor knows it is a child when it maps.
    if (parent_toplevel)
        xdg_toplevel_set_parent(win->xdg_toplevel, parent_toplevel);

    // 7️⃣ Single initial commit
    log("surface commit");
    wl_surface_commit(win->surface);

    if (!win->configured && wl_display_dispatch(ctx->display) < 0) {
        win->rw = nullptr;
        wl_window_destroy(win);
        return nullptr;
    }

    wl_window_resize_buffer(win, win->scaled_w, win->scaled_h); // create gpu or shm buffers
    if (!win->use_gpu)
        wl_surface_attach(win->surface, get_attach_buffer(win), 0, 0);
    log("surface commit");
    wl_surface_commit(win->surface);

    win->fractional_scale = wp_fractional_scale_manager_v1_get_fractional_scale(ctx->fractional_scale_manager, win->surface);
    if (win->fractional_scale)
        wp_fractional_scale_v1_add_listener(win->fractional_scale, &fractional_scale_listener, win);

    ctx->windows.push_back(win);
    return win;
}

struct wl_window *wl_popup_window_create(struct wl_context *ctx,
                                         int width, int height,
                                         const char *title, RawWindow *rw)
{
    TRACY_ZONE;
    struct wl_window *win = new wl_window;
    win->ctx = ctx;
    win->logical_width = width;
    win->logical_height = height;
    win->scaled_w = win->logical_width * win->current_fractional_scale;
    win->scaled_h = win->logical_height * win->current_fractional_scale;
    win->title = title ? title : "";
    win->pending_width = width;
    win->pending_height = height;
    win->pool = NULL;
    win->rw = rw;

    win->surface = wl_compositor_create_surface(ctx->compositor);
    if (!win->surface) {
        fprintf(stderr, "Failed to create wl_surface\n");
        delete win;
        return nullptr;
    }

    win->viewport = wp_viewporter_get_viewport(ctx->viewporter, win->surface);

    win->xdg_surface = xdg_wm_base_get_xdg_surface(ctx->wm_base, win->surface);
    if (!win->xdg_surface) {
        fprintf(stderr, "Failed to get xdg_surface for popup\n");
        wl_surface_destroy(win->surface);
        delete win;
        return nullptr;
    }

    xdg_surface_add_listener(win->xdg_surface, &xdg_surface_listener, win);

    wl_window_resize_buffer(win, win->scaled_w, win->scaled_h);

    win->fractional_scale = wp_fractional_scale_manager_v1_get_fractional_scale(ctx->fractional_scale_manager, win->surface);
    if (win->fractional_scale)
        wp_fractional_scale_v1_add_listener(win->fractional_scale, &fractional_scale_listener, win);

    ctx->windows.push_back(win);
    return win;
}

static bool config_layer_shell(wl_window *win, uint32_t width, uint32_t height) {
    TRACY_ZONE;
    wl_window_resize_buffer(win, width, height);
    if (win->rw)
        if (win->rw->on_resize)
            win->rw->on_resize(win->rw, win->scaled_w, win->scaled_h);
    return paint_after_resize(win);
}

static void configure_layer_shell(void *data,
                        		  struct zwlr_layer_surface_v1 *surf,
                        		  uint32_t serial,
                        		  uint32_t width,
                            	  uint32_t height) {
    TRACY_ZONE;
    zwlr_layer_surface_v1_ack_configure(surf, serial);
    struct wl_window *win = (struct wl_window *)data;
    if (win->configured) {
        if (!config_layer_shell(win, width, height)) {
            if (!win->use_gpu)
                wl_surface_attach(win->surface, get_attach_buffer(win), 0, 0);
            wl_surface_commit(win->surface);
        }
    }
    const bool first_configure = !win->configured;
    win->configured = true;
    // A GPU frame requested before the first configure was held back.
    if (first_configure && win->use_gpu && win->redraw_requested.load())
        commit_initial_buffer(win);
}

static void closed_layer_shell(void* data, struct zwlr_layer_surface_v1*) {
    auto* win               = static_cast<wl_window*>(data);
    win->marked_for_closing = true;
}

static const struct zwlr_layer_surface_v1_listener layer_shell_listener = {
    .configure = configure_layer_shell,
    .closed    = closed_layer_shell,
};

struct wl_window *wl_layer_window_create(struct wl_context *ctx, int width, int height,
                                         zwlr_layer_shell_v1_layer layer, const char *title,
                                         int alignment,
                                         std::string monitor_name, bool exclusive_zone, RawWindow *rw,
                                         const RawWindowSettings::LayerMargins *margins = nullptr,
                                         bool bottom_right_anchor = false,
                                         bool top_left_anchor = false,
                                         bool ignore_exclusive_zones = false)
{
    TRACY_ZONE;
    struct wl_window *win = new wl_window;
    win->ctx = ctx;
    win->logical_width = width;
    win->logical_height = height;
    win->scaled_w = win->logical_width * win->current_fractional_scale;
    win->scaled_h = win->logical_height * win->current_fractional_scale;
    win->title = title;
    win->rw = rw;

    win->surface = wl_compositor_create_surface(ctx->compositor);
    if (!win->surface) {
        delete win;
        return nullptr;
    }

    win->viewport = wp_viewporter_get_viewport(ctx->viewporter, win->surface);

    bool found = false;
    for (auto o : ctx->outputs) {
        if (o->name == monitor_name) {
            found = true;
            win->layer_surface = zwlr_layer_shell_v1_get_layer_surface(
                ctx->layer_shell, win->surface, o->output, layer, title);
             break;
        }
    }
    if (!found) {
        win->layer_surface = zwlr_layer_shell_v1_get_layer_surface(
            ctx->layer_shell, win->surface, NULL, layer, title);
    }

    if (!win->layer_surface) {
        win->rw = nullptr;
        wl_window_destroy(win);
        return nullptr;
    }

    if (top_left_anchor) {
        zwlr_layer_surface_v1_set_anchor(win->layer_surface,
            ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
            ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT);
    } else if (bottom_right_anchor) {
        zwlr_layer_surface_v1_set_anchor(win->layer_surface,
            ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM |
            ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
    } else if (alignment == 1) {
        zwlr_layer_surface_v1_set_anchor(win->layer_surface,
            ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
            ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT |
            ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
    } else if (alignment == 2) {
        zwlr_layer_surface_v1_set_anchor(win->layer_surface,
            ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT |
            ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
            ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM);
    } else if (alignment == 3 || alignment == 0) {
        zwlr_layer_surface_v1_set_anchor(win->layer_surface,
            ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM |
            ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT |
            ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
    } else if (alignment == 4) {
        zwlr_layer_surface_v1_set_anchor(win->layer_surface,
            ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT |
            ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
            ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM);
    }

    zwlr_layer_surface_v1_set_size(win->layer_surface, width, height);
    zwlr_layer_surface_v1_set_keyboard_interactivity(win->layer_surface,
        ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE);

    if (margins) {
        zwlr_layer_surface_v1_set_margin(win->layer_surface, margins->top, margins->right, margins->bottom, margins->left);
    }

    if (exclusive_zone) {
        if (alignment == 1 || alignment == 3 || alignment == 0) {
            zwlr_layer_surface_v1_set_exclusive_zone(win->layer_surface, height);
        } else {
            zwlr_layer_surface_v1_set_exclusive_zone(win->layer_surface, width);
        }
    } else if (ignore_exclusive_zones) {
        zwlr_layer_surface_v1_set_exclusive_zone(win->layer_surface, -1);
    } else {
        zwlr_layer_surface_v1_set_exclusive_zone(win->layer_surface, 0);
    }

    zwlr_layer_surface_v1_add_listener(win->layer_surface, &layer_shell_listener, win);

    log("surface commit");
    wl_surface_commit(win->surface);
    if (!win->configured && wl_display_dispatch(ctx->display) < 0) {
        win->rw = nullptr;
        wl_window_destroy(win);
        return nullptr;
    }

    wl_window_resize_buffer(win, win->scaled_w, win->scaled_h); // create gpu or shm buffers
    if (!win->use_gpu)
        wl_surface_attach(win->surface, get_attach_buffer(win), 0, 0);
    log("surface commit");
    wl_surface_commit(win->surface);

    win->fractional_scale = wp_fractional_scale_manager_v1_get_fractional_scale(ctx->fractional_scale_manager, win->surface);
    if (win->fractional_scale)
        wp_fractional_scale_v1_add_listener(win->fractional_scale, &fractional_scale_listener, win);

    ctx->windows.push_back(win);
    return win;
}

static struct wl_buffer *create_shm_buffer(struct wl_context *ctx, int width, int height) {
    TRACY_ZONE;
    int stride = width * 4;
    size_t size = stride * height;
    int fd = create_shm_file(size);
    if (fd < 0) return NULL;
    void *data = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (data == MAP_FAILED) {
        close(fd);
        return NULL;
    }
    // fill with transparent black
    memset(data, 0, size);
        // Fill with white (255,255,255) at 60% transparency (A=153)
    uint8_t *pixels = (uint8_t *) data;
    const uint8_t alpha = (255.f * .2);
    const uint8_t value = 255 * alpha / 255; // premultiplied: 153
    for (size_t i = 0; i < size; i += 4) {
        pixels[i + 0] = value; // B
        pixels[i + 1] = value; // G
        pixels[i + 2] = value; // R
        pixels[i + 3] = alpha; // A
    }

    struct wl_shm_pool *pool = wl_shm_create_pool(ctx->shm, fd, size);
    struct wl_buffer *buffer = wl_shm_pool_create_buffer(pool, 0,
                                                         width, height,
                                                         stride, ctx->shm_format);
    wl_shm_pool_destroy(pool);
    munmap(data, size);
    close(fd);
    return buffer;
}

struct wl_buffer *create_shm_buffer_with_cairo(struct wl_context *ctx,
                                               int width, int height,
                                               void (**out_unmap)(void*, size_t),
                                               void **out_data,
                                               size_t *out_size)
{
    TRACY_ZONE;
    int stride = width * 4;
    size_t size = stride * height;
    int fd = create_shm_file(size);
    if (fd < 0) return NULL;

    void *data = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (data == MAP_FAILED) {
        close(fd);
        return NULL;
    }

    // Create shm pool + buffer
    struct wl_shm_pool *pool = wl_shm_create_pool(ctx->shm, fd, size);
    struct wl_buffer *buffer =
        wl_shm_pool_create_buffer(pool, 0, width, height, stride, ctx->shm_format);
    wl_shm_pool_destroy(pool);
    close(fd);

    //if (out_unmap) *out_unmap = munmap;
    if (out_data) *out_data = data;
    if (out_size) *out_size = size;
    return buffer;
}

/* ---- pointer callbacks ---- */
static bool pointer_scroll_coasting(wl_context *ctx) {
    return ctx->pointer_scroll_axes[0].coasting || ctx->pointer_scroll_axes[1].coasting;
}

static void pointer_scroll_cancel(wl_context *ctx) {
    timerfd_stop(ctx->pointer_scroll_timer_fd);
    for (auto &axis : ctx->pointer_scroll_axes) axis = {};
    ctx->pointer_scroll_window = nullptr;
}

static void pointer_scroll_tick(wl_context *ctx) {
    TRACY_ZONE;
    auto w = ctx->pointer_scroll_window;
    if (!ctx->running || !w || !w->has_pointer_focus || w->marked_for_closing) {
        pointer_scroll_cancel(ctx);
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    const double seconds = std::chrono::duration<double>(now - ctx->pointer_scroll_tick).count();
    ctx->pointer_scroll_tick = now;
    // Don't deliver a large jump after a stalled event loop.
    if (seconds > 0.1) {
        pointer_scroll_cancel(ctx);
        return;
    }
    for (int i = 0; i < 2; ++i) {
        auto &axis = ctx->pointer_scroll_axes[i];
        const double delta = axis.advance(seconds);
        if (delta != 0.0 && w->rw->on_scrolled) {
            const uint32_t kind = ctx->pointer_axis_pending.axes[i].axis;
            // Raw Wayland sign on both axes, like the compositor-side path.
            w->rw->on_scrolled(w->rw, WL_POINTER_AXIS_SOURCE_FINGER, kind,
                axis.direction, delta, 0, false);
        }
        if (!ctx->running || w->marked_for_closing) {
            pointer_scroll_cancel(ctx);
            return;
        }
    }
    if (w->on_render) w->on_render(w);
    if (pointer_scroll_coasting(ctx))
        timerfd_update(ctx->pointer_scroll_timer_fd, 8);
}

static void pointer_handle_enter(void *data, struct wl_pointer *wl_pointer,
                                 uint32_t serial, struct wl_surface *surface,
                                 wl_fixed_t sx, wl_fixed_t sy) {
    TRACY_ZONE;
    auto ctx = (wl_context *) data;
    pointer_scroll_cancel(ctx);
    for (auto w : ctx->windows) {
        if (w->surface == surface) {
            // printf("pointer: enter at %.2f, %.2f for %s\n", dx, dy, w->title.data());
            w->has_pointer_focus = true;
            // Positions arrive as wl_fixed_t (24.8 fixed point), not pixels.
            w->cur_x = wl_fixed_to_double(sx);
            w->cur_y = wl_fixed_to_double(sy);
            if (w->rw->on_mouse_enters) {
               w->rw->on_mouse_enters(w->rw, w->cur_x, w->cur_y);
            }
            if (w->on_render)
                w->on_render(w);

            {
                wp_cursor_shape_device_v1_set_shape(ctx->shape_device, serial, WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT);
            }
        }
    }
}

static void pointer_handle_leave(void *data, struct wl_pointer *wl_pointer,
                                 uint32_t serial, struct wl_surface *surface) {
    TRACY_ZONE;
    // printf("pointer: leave\n");
    auto ctx = (wl_context *) data;
    pointer_scroll_cancel(ctx);
    ctx->pointer_axis_pending = {};
    for (auto w : ctx->windows) {
        if (w->surface == surface) {
            w->has_pointer_focus = false;
            if (w->rw->on_mouse_leaves) {
               w->rw->on_mouse_leaves(w->rw, w->cur_x, w->cur_y);
            }
            if (w->on_render)
                w->on_render(w);
        }
    }
}

static void pointer_handle_motion(void *data, struct wl_pointer *wl_pointer,
                                  uint32_t time, wl_fixed_t sx, wl_fixed_t sy) {
    TRACY_ZONE;
    double dx = wl_fixed_to_double(sx);
    double dy = wl_fixed_to_double(sy);
    auto ctx = (wl_context *) data;
    pointer_scroll_cancel(ctx);
    auto windows_snapshot = ctx->windows;
    for (auto w : windows_snapshot) {
        if (w->has_pointer_focus) {
            log(fz("pointer: motion at {}, {} for %s\n", dx, dy, w->title.data()));
            w->cur_x = dx;
            w->cur_y = dy;
            if (w->rw->on_mouse_move)
               w->rw->on_mouse_move(w->rw, dx, dy);
            if (w->on_render)
                w->on_render(w);
        }
    }
    //running = false;
}

static void pointer_handle_button(void *data, struct wl_pointer *wl_pointer,
                                  uint32_t serial, uint32_t time,
                                  uint32_t button, uint32_t state) {
    TRACY_ZONE;
    //win->marked_for_closing = true;
    auto ctx = (wl_context *) data;
    if (state == WL_POINTER_BUTTON_STATE_PRESSED) {
        pointer_scroll_cancel(ctx);
        ctx->last_pointer_button_serial = serial;
        ctx->last_input_serial = serial;
    }

    auto windows_snapshot = ctx->windows;
    for (auto w : windows_snapshot) {
        if (w->has_pointer_focus) {
            log(fz("pointer: handle button {} {} {} {}", w->cur_x, w->cur_y, button, state));
            if (w->rw->on_mouse_press) {
                w->rw->on_mouse_press(w->rw, button, state, w->cur_x, w->cur_y);
            }

            if (w->on_render)
                w->on_render(w);
        }
    }

    //running = false;
    //stop_dock();
}

static void pointer_handle_axis(void *data, struct wl_pointer *wl_pointer,
                                uint32_t time, uint32_t axis, wl_fixed_t value) {
    TRACY_ZONE;
    auto ctx = (wl_context *) data;
    pending_pointer_axis_event *pending = pointer_pending_axis(ctx, axis);
    if (!pending) return;

    pending->has_event = true;
    pending->has_delta = true;
    pending->delta += wl_fixed_to_double(value);
    pending->time = time;
}

static void pointer_handle_frame(void *data,
	      struct wl_pointer *wl_pointer) {
    TRACY_ZONE;
    auto ctx = (wl_context *) data;
    auto windows_snapshot = ctx->windows;

    bool has_delta = false;
    bool has_event = false;
    for (const auto &pending : ctx->pointer_axis_pending.axes) {
        has_delta |= pending.has_delta && pending.delta != 0.0;
        has_event |= pending.has_event;
    }
    if ((has_delta && pointer_scroll_coasting(ctx)) ||
        (has_event && ctx->pointer_axis_pending.has_source &&
         ctx->pointer_axis_pending.source != WL_POINTER_AXIS_SOURCE_FINGER))
        pointer_scroll_cancel(ctx);

    const bool was_coasting = pointer_scroll_coasting(ctx);

    auto dispatch_axis = [&](pending_pointer_axis_event &pending) {
        if (!pending.has_event) return;

        auto &motion = ctx->pointer_scroll_axes[&pending - ctx->pointer_axis_pending.axes];
        int source = ctx->pointer_axis_pending.has_source ? (int)ctx->pointer_axis_pending.source : (int)WL_POINTER_AXIS_SOURCE_WHEEL;
        // Some compositors omit source on the frame containing only axis_stop.
        if (!ctx->pointer_axis_pending.has_source && pending.has_stop &&
            (!pending.has_delta || pending.delta == 0.0) && motion.tracking)
            source = WL_POINTER_AXIS_SOURCE_FINGER;
        int direction = pending.has_relative_direction ? (int)pending.relative_direction : 0;
        double delta = pending.has_delta ? pending.delta : 0.0;
        int discrete = 0;
        if (pending.has_discrete) {
            discrete = pending.discrete;
        } else if (pending.has_value120) {
            discrete = pending.value120 / 120;
        }
        bool mouse = source == WL_POINTER_AXIS_SOURCE_WHEEL ||
                     source == WL_POINTER_AXIS_SOURCE_WHEEL_TILT;

        for (auto w : windows_snapshot) {
            if (!w->has_pointer_focus || w->marked_for_closing) continue;
            if (source == WL_POINTER_AXIS_SOURCE_FINGER) {
                ctx->pointer_scroll_window = w;
                if (pending.has_relative_direction) motion.direction = direction;
                if (pending.has_delta) motion.sample(delta, pending.time);
                if (pending.has_stop) motion.stop(pending.stop_time);
            } else {
                motion = {};
            }
            // Raw Wayland sign on both axes (positive = right/down), like the
            // compositor-side path; events.cpp maps the axis to scroll_x/scroll_y.
            if (w->rw->on_scrolled)
                w->rw->on_scrolled(w->rw, source, pending.axis, direction, delta, discrete, mouse);
            if (w->on_render) {
                w->on_render(w);
            }
        }

        pending.clear_payload();
    };

    for (auto &pending : ctx->pointer_axis_pending.axes) {
        dispatch_axis(pending);
    }
    ctx->pointer_axis_pending.has_source = false;
    if (!was_coasting && pointer_scroll_coasting(ctx) && ctx->pointer_scroll_timer_fd >= 0) {
        ctx->pointer_scroll_tick = std::chrono::steady_clock::now();
        timerfd_update(ctx->pointer_scroll_timer_fd, 8);
    }
}

static void pointer_handle_axis_source(void *data,
	    struct wl_pointer *wl_pointer,
	    uint32_t axis_source) {
    auto ctx = (wl_context *) data;
    ctx->pointer_axis_pending.has_source = true;
    ctx->pointer_axis_pending.source = axis_source;
}

static void pointer_handle_axis_stop(void *data,
		  struct wl_pointer *wl_pointer,
		  uint32_t time,
		  uint32_t axis) {
    TRACY_ZONE;
    auto ctx = (wl_context *) data;
    pending_pointer_axis_event *pending = pointer_pending_axis(ctx, axis);
    if (!pending) return;

    pending->has_event = true;
    pending->has_stop = true;
    pending->stop_time = time;
}

static void pointer_handle_axis_discrete(void *data,
    struct wl_pointer *wl_pointer,
    uint32_t axis,
    int32_t discrete) {
    TRACY_ZONE;
    auto ctx = (wl_context *) data;
    pending_pointer_axis_event *pending = pointer_pending_axis(ctx, axis);
    if (!pending) return;

    pending->has_event = true;
    pending->has_discrete = true;
    pending->discrete = discrete;
}

static void pointer_handle_axis_value120(void *data,
    struct wl_pointer *wl_pointer,
    uint32_t axis,
    int32_t value120) {
    TRACY_ZONE;
    auto ctx = (wl_context *) data;
    pending_pointer_axis_event *pending = pointer_pending_axis(ctx, axis);
    if (!pending) return;

    pending->has_event = true;
    pending->has_value120 = true;
    pending->value120 = value120;
}

static void pointer_handle_axis_relative_direction(void *data,
				struct wl_pointer *wl_pointer,
				uint32_t axis,
				uint32_t direction) {
    TRACY_ZONE;
    auto ctx = (wl_context *) data;
    pending_pointer_axis_event *pending = pointer_pending_axis(ctx, axis);
    if (!pending) return;

    pending->has_event = true;
    pending->has_relative_direction = true;
    pending->relative_direction = direction;
}

static const struct wl_pointer_listener pointer_listener = {
    .enter = pointer_handle_enter,
    .leave = pointer_handle_leave,
    .motion = pointer_handle_motion,
    .button = pointer_handle_button,
    .axis = pointer_handle_axis,
    .frame = pointer_handle_frame,
    .axis_source = pointer_handle_axis_source,
    .axis_stop = pointer_handle_axis_stop,
    .axis_discrete = pointer_handle_axis_discrete,
    .axis_value120 = pointer_handle_axis_value120,
    .axis_relative_direction = pointer_handle_axis_relative_direction,
};

/* ---- keyboard callbacks ---- */
static void keyboard_handle_keymap(void *data, struct wl_keyboard *wl_keyboard,
                                   uint32_t format, int fd, uint32_t size) {
    TRACY_ZONE;
    wl_context *ctx = (wl_context *) data;
    if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) {
        close(fd);
        return;
    }

    char *map_shm = (char *) mmap(NULL, size, PROT_READ, MAP_SHARED, fd, 0);
    if (map_shm == MAP_FAILED) {
        close(fd);
        return;
    }

    struct xkb_keymap *keymap = xkb_keymap_new_from_string(ctx->xkb_ctx,
                                                           map_shm,
                                                           XKB_KEYMAP_FORMAT_TEXT_V1,
                                                           XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (!keymap) {
        printf("Failed to compile xkb keymap\n");
    } else {
        if (ctx->keymap) xkb_keymap_unref(ctx->keymap);
        if (ctx->xkb_state) xkb_state_unref(ctx->xkb_state);
        ctx->keymap = keymap;
        ctx->xkb_state = xkb_state_new(ctx->keymap);
        ctx->mod_shift = xkb_keymap_mod_get_index(ctx->keymap, XKB_MOD_NAME_SHIFT);
        ctx->mod_caps = xkb_keymap_mod_get_index(ctx->keymap, XKB_MOD_NAME_CAPS);
        ctx->mod_ctrl  = xkb_keymap_mod_get_index(ctx->keymap, XKB_MOD_NAME_CTRL);
        ctx->mod_alt   = xkb_keymap_mod_get_index(ctx->keymap, XKB_MOD_NAME_ALT);
        ctx->mod_super = xkb_keymap_mod_get_index(ctx->keymap, XKB_MOD_NAME_LOGO);
    }

    munmap(map_shm, size);
    close(fd);
}

static void keyboard_handle_enter(void *data, struct wl_keyboard *wl_keyboard,
                                 uint32_t serial, struct wl_surface *surface,
                                 struct wl_array *keys) {
    TRACY_ZONE;
    //(void) wl_keyboard; (void) serial; (void) surface; (void) keys;
    auto ctx = (wl_context *) data;
    // printf("keyboard: enter (focus)\n");
    for (auto w : ctx->windows) {
        if (w->surface == surface) {
            w->has_keyboard_focus = true;
            if (w->rw->on_keyboard_focus) {
                w->rw->on_keyboard_focus(w->rw, true);
            }
            if (w->on_render)
                w->on_render(w);
        }
    }
}

static void keyboard_handle_leave(void *data, struct wl_keyboard *wl_keyboard,
                                 uint32_t serial, struct wl_surface *surface) {
    TRACY_ZONE;
    //(void) wl_keyboard; (void) serial; (void) surface;
    // printf("keyboard: leave (lost focus)\n");
    auto ctx = (wl_context *) data;
    ctx->most_recently_pressed = -1;
    timerfd_stop(ctx->key_repeat_timer_fd);
    for (auto w : ctx->windows) {
        if (w->surface == surface) {
            w->has_keyboard_focus = false;
            if (w->rw->on_keyboard_focus) {
                w->rw->on_keyboard_focus(w->rw, false);
            }
            if (w->on_render)
                w->on_render(w);
        }
    }
}

static void keyboard_emit_key(wl_context *ctx, uint32_t key, uint32_t state,
                              bool update_xkb_state) {
    TRACY_ZONE;
    wl_window *win = nullptr;
    for (auto w : ctx->windows)
        if (w->has_keyboard_focus)
            win = w;
    if (!win) {
        for (auto w : ctx->windows)
            if (w->has_pointer_focus)
                win = w;
    }
    if (!win)
        return;

    /* ---- CRITICAL: update XKB key state ---- */
    if (ctx->xkb_state && update_xkb_state) {
        enum xkb_key_direction dir =
            (state == WL_KEYBOARD_KEY_STATE_PRESSED)
                ? XKB_KEY_DOWN
                : XKB_KEY_UP;

        xkb_state_update_key(ctx->xkb_state, key + 8, dir);
    }
                                    
    if (ctx->xkb_state) {
        xkb_keysym_t sym = xkb_state_key_get_one_sym(ctx->xkb_state, key + 8);

        xkb_mod_mask_t mods = xkb_state_serialize_mods(ctx->xkb_state, (xkb_state_component) (XKB_STATE_MODS_DEPRESSED | XKB_STATE_MODS_LATCHED));

        uint32_t modmask = MOD_NONE;
        if (ctx->mod_shift != XKB_MOD_INVALID && (mods & (1u << ctx->mod_shift)))
            modmask |= MOD_SHIFT;
        if (ctx->mod_ctrl != XKB_MOD_INVALID && (mods & (1u << ctx->mod_ctrl)))
            modmask |= MOD_CTRL;
        if (ctx->mod_alt != XKB_MOD_INVALID && (mods & (1u << ctx->mod_alt)))
            modmask |= MOD_ALT;
        if (ctx->mod_super != XKB_MOD_INVALID && (mods & (1u << ctx->mod_super)))
            modmask |= MOD_SUPER;
        if (ctx->mod_caps != XKB_MOD_INVALID && (mods & (1u << ctx->mod_caps)))
            modmask |= MOD_CAPS;

        char utf8[64];
        int len = xkb_state_key_get_utf8(ctx->xkb_state, key + 8, utf8, sizeof(utf8));
        if (win->rw) {
            bool is_text = len > 0;
            if (is_text) {
                if (iscntrl(utf8[0])) {
                    is_text = false;
                }
                if (modmask & MOD_CTRL || modmask & MOD_ALT || modmask & MOD_SUPER) {
                    is_text = false;
                }
            }
            if (sym == XKB_KEY_Escape && win->xdg_popup) {
                // Close on release, not press: closing on press hands keyboard focus back with
                // Escape still held (the compositor lists it in wl_keyboard.enter), so the window
                // underneath gets the release, e.g. a fullscreen video in a browser unfullscreens.
                if (state == WL_KEYBOARD_KEY_STATE_PRESSED)
                    return;
                // Popups nest: Escape closes only the innermost one, which may not be the
                // surface holding keyboard focus.
                RawWindow *innermost = win->rw;
                while (!innermost->children.empty())
                    innermost = innermost->children.back();
                windowing::close_window(innermost);
                return;
            }
            win->rw->on_key_press(win->rw, key, state == WL_KEYBOARD_KEY_STATE_PRESSED, sym, modmask, is_text, std::string(utf8, len));
        }
    }

    if (win->on_render)
        win->on_render(win);
}

static void keyboard_handle_key(void *data, struct wl_keyboard *wl_keyboard,
                                uint32_t serial, uint32_t time, uint32_t key, uint32_t state) {
    TRACY_ZONE;
    wl_context *ctx = (wl_context *) data;
    // Record the serial first: a popup opened by this key press grabs with it.
    if (state == WL_KEYBOARD_KEY_STATE_PRESSED) {
        ctx->last_keyboard_serial = serial;
        ctx->has_keyboard_serial = true;
        ctx->last_input_serial = serial;
    }
    keyboard_emit_key(ctx, key, state, true);

    if (state == WL_KEYBOARD_KEY_STATE_PRESSED) {
        const xkb_keycode_t keycode = key + 8;
        const bool repeatable = ctx->keymap && xkb_keymap_key_repeats(ctx->keymap, keycode);
        if (repeatable && ctx->key_repeat_rate > 0) {
            ctx->most_recently_pressed = key;
            timerfd_update(ctx->key_repeat_timer_fd, ctx->key_repeat_delay);
        }
    } else {
        if (ctx->most_recently_pressed == (int) key) {
            ctx->most_recently_pressed = -1;
            timerfd_stop(ctx->key_repeat_timer_fd);
        }
    }
}

static void keyboard_handle_modifiers(void *data, struct wl_keyboard *wl_keyboard,
                                      uint32_t serial,
                                      uint32_t mods_depressed,
                                      uint32_t mods_latched,
                                      uint32_t mods_locked,
                                      uint32_t group)
{
    TRACY_ZONE;
    wl_context *ctx = (wl_context *)data;

    if (!ctx->xkb_state)
        return;

    xkb_state_update_mask(
        ctx->xkb_state,
        mods_depressed,
        mods_latched,
        mods_locked,
        0,        // depressed layout switches (rarely used)
        0,        // latched layout switches
        group
    );
}

static void keyboard_handle_repeat_info(void *data,
                            		    struct wl_keyboard *wl_keyboard,
                            		    int32_t rate,
                            		    int32_t delay) {
    wl_context *ctx = (wl_context *)data;
    ctx->key_repeat_rate = rate;
    ctx->key_repeat_delay = delay;
}


static const struct wl_keyboard_listener keyboard_listener = {
    .keymap = keyboard_handle_keymap,
    .enter = keyboard_handle_enter,
    .leave = keyboard_handle_leave,
    .key = keyboard_handle_key,
    .modifiers = keyboard_handle_modifiers,
    .repeat_info = keyboard_handle_repeat_info,
};

/* ---- seat listener ---- */
static void ensure_data_device(wl_context *ctx);

static void seat_handle_capabilities(void *data, struct wl_seat *seat, uint32_t caps) {
    TRACY_ZONE;
    wl_context *d = (wl_context *) data;
    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !d->pointer) {
        d->pointer = wl_seat_get_pointer(seat);
        wl_pointer_add_listener(d->pointer, &pointer_listener, d);
        if (d->shape_manager && d->pointer)
            d->shape_device = wp_cursor_shape_manager_v1_get_pointer(d->shape_manager, d->pointer);
    } else if (!(caps & WL_SEAT_CAPABILITY_POINTER) && d->pointer) {
        pointer_scroll_cancel(d);
        d->pointer_axis_pending = {};
        if (d->shape_device) {
            wp_cursor_shape_device_v1_destroy(d->shape_device);
            d->shape_device = NULL;
        }
        wl_pointer_destroy(d->pointer);
        d->pointer = NULL;
    }

    if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !d->keyboard) {
        d->keyboard = wl_seat_get_keyboard(seat);
        wl_keyboard_add_listener(d->keyboard, &keyboard_listener, d);
    } else if (!(caps & WL_SEAT_CAPABILITY_KEYBOARD) && d->keyboard) {
        wl_keyboard_destroy(d->keyboard);
        d->keyboard = NULL;
    }
    ensure_data_device(d);
}

static void seat_handle_name(void *data, struct wl_seat *seat, const char *name) {
    (void)data; (void)seat; (void)name;
}

static const struct wl_seat_listener seat_listener = {
    .capabilities = seat_handle_capabilities,
    .name = seat_handle_name,
};

static void clipboard_offer_mime_type(void *data, wl_data_offer *offer, const char *mime_type) {
    auto state = static_cast<clipboard_offer_state *>(data);
    if (mime_type)
        state->mime_types.emplace_back(mime_type);
}

// Clipboard offers share their interface with drag-and-drop offers. The latter
// also send action events, even when this client does not accept drops.
static void clipboard_offer_source_actions(void*, wl_data_offer*, uint32_t) {
    ;
}

static void clipboard_offer_action(void *data, wl_data_offer*, uint32_t dnd_action) {
    auto state = static_cast<clipboard_offer_state *>(data);
    state->dnd_action = dnd_action;
}

static const wl_data_offer_listener clipboard_offer_listener = {
    .offer = clipboard_offer_mime_type,
    .source_actions = clipboard_offer_source_actions,
    .action = clipboard_offer_action,
};

static void clipboard_data_device_offer(void *data, wl_data_device *device, wl_data_offer *offer) {
    TRACY_ZONE;
    auto ctx = static_cast<wl_context *>(data);
    auto state = new clipboard_offer_state;
    state->offer = offer;
    ctx->clipboard_offers.push_back(state);
    wl_data_offer_add_listener(offer, &clipboard_offer_listener, state);
}

static void destroy_clipboard_offer(wl_context *ctx, clipboard_offer_state *state) {
    TRACY_ZONE;
    if (!state || state->active_reads > 0)
        return;
    if (ctx->selection_offer == state)
        ctx->selection_offer = nullptr;
    if (ctx->drag_offer == state)
        ctx->drag_offer = nullptr;
    wl_data_offer_destroy(state->offer);
    for (int i = ctx->clipboard_offers.size() - 1; i >= 0; --i) {
        if (ctx->clipboard_offers[i] == state) {
            ctx->clipboard_offers.erase(ctx->clipboard_offers.begin() + i);
            break;
        }
    }
    delete state;
}

static void clipboard_data_device_selection(void *data, wl_data_device *device, wl_data_offer *offer) {
    TRACY_ZONE;
    auto ctx = static_cast<wl_context *>(data);
    auto previous = ctx->selection_offer;
    ctx->selection_offer = nullptr;
    if (previous)
        previous->selected = false;
    if (offer) {
        for (auto state : ctx->clipboard_offers) {
            if (state->offer == offer) {
                state->selected = true;
                ctx->selection_offer = state;
                break;
            }
        }
    }
    if (previous && previous != ctx->selection_offer)
        destroy_clipboard_offer(ctx, previous);
}

// While a drag-and-drop is over one of our surfaces the compositor sends
// wl_data_device events instead of wl_pointer events. Forward them as plain
// mouse motion (with RawWindow::dnd_hovering set) so containers still get
// hover enter/leave and can react to a drag passing over them.
static void dnd_window_leave(wl_context *ctx) {
    TRACY_ZONE;
    auto w = ctx->dnd_window;
    if (!w)
        return;
    ctx->dnd_window = nullptr;
    if (w->marked_for_closing)
        return;
    if (w->rw->on_mouse_leaves)
        w->rw->on_mouse_leaves(w->rw, w->cur_x, w->cur_y);
    w->rw->dnd_hovering = false;
    if (w->on_render)
        w->on_render(w);
}

static void dnd_window_motion(wl_context *ctx, double x, double y) {
    TRACY_ZONE;
    auto w = ctx->dnd_window;
    if (!w || w->marked_for_closing)
        return;
    w->cur_x = x;
    w->cur_y = y;
    if (w->rw->on_mouse_move)
        w->rw->on_mouse_move(w->rw, x, y);
    if (w->on_render)
        w->on_render(w);
}

static void finish_clipboard_read(wl_context *ctx, clipboard_read_state *state, bool deliver);

static constexpr const char *kUriListMime = "text/uri-list";

static bool offer_has_mime(clipboard_offer_state *offer, const char *mime) {
    TRACY_ZONE;
    if (!offer)
        return false;
    for (const auto &m : offer->mime_types)
        if (m == mime)
            return true;
    return false;
}

// Accept or reject the current drag offer depending on whether the window
// under the cursor wants a file dropped at this position.
static void dnd_update_accept(wl_context *ctx) {
    TRACY_ZONE;
    auto state = ctx->drag_offer;
    if (!state)
        return;
    bool accept = false;
    auto w = ctx->dnd_window;
    if (w && !w->marked_for_closing && w->rw->accepts_file_drop && offer_has_mime(state, kUriListMime))
        accept = w->rw->accepts_file_drop(w->rw, ctx->dnd_x, ctx->dnd_y);
    if (accept == ctx->dnd_accepting)
        return;
    ctx->dnd_accepting = accept;
    wl_data_offer_accept(state->offer, ctx->dnd_serial, accept ? kUriListMime : nullptr);
    if (wl_data_offer_get_version(state->offer) >= WL_DATA_OFFER_SET_ACTIONS_SINCE_VERSION) {
        const uint32_t action = accept ? WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY : WL_DATA_DEVICE_MANAGER_DND_ACTION_NONE;
        wl_data_offer_set_actions(state->offer, action, action);
    }
}

static void clipboard_data_device_leave(void *data, wl_data_device*) {
    TRACY_ZONE;
    auto ctx = static_cast<wl_context *>(data);
    dnd_window_leave(ctx);
    ctx->dnd_accepting = false;
    destroy_clipboard_offer(ctx, ctx->drag_offer);
}

static void clipboard_data_device_enter(void *data, wl_data_device *device, uint32_t serial,
                                        wl_surface *surface, wl_fixed_t sx, wl_fixed_t sy, wl_data_offer *offer) {
    TRACY_ZONE;
    auto ctx = static_cast<wl_context *>(data);
    clipboard_data_device_leave(data, device);
    ctx->dnd_serial = serial;
    ctx->dnd_x = wl_fixed_to_double(sx);
    ctx->dnd_y = wl_fixed_to_double(sy);

    for (auto w : ctx->windows) {
        if (w->surface != surface || w->marked_for_closing)
            continue;
        ctx->dnd_window = w;
        w->rw->dnd_hovering = true;
        const double x = wl_fixed_to_double(sx);
        const double y = wl_fixed_to_double(sy);
        w->cur_x = x;
        w->cur_y = y;
        if (w->rw->on_mouse_enters)
            w->rw->on_mouse_enters(w->rw, x, y);
        if (w->on_render)
            w->on_render(w);
        break;
    }

    if (!offer)
        return;

    for (auto state : ctx->clipboard_offers) {
        if (state->offer != offer)
            continue;
        ctx->drag_offer = state;
        break;
    }

    // Start out rejecting the payload and actions; dnd_update_accept switches
    // to accepting text/uri-list where the window wants a file drop.
    wl_data_offer_accept(offer, serial, nullptr);
    if (wl_data_offer_get_version(offer) >= WL_DATA_OFFER_SET_ACTIONS_SINCE_VERSION)
        wl_data_offer_set_actions(offer, WL_DATA_DEVICE_MANAGER_DND_ACTION_NONE,
                                 WL_DATA_DEVICE_MANAGER_DND_ACTION_NONE);
    dnd_update_accept(ctx);
}

static void clipboard_data_device_motion(void *data, wl_data_device*, uint32_t, wl_fixed_t sx, wl_fixed_t sy) {
    TRACY_ZONE;
    auto ctx = static_cast<wl_context *>(data);
    ctx->dnd_x = wl_fixed_to_double(sx);
    ctx->dnd_y = wl_fixed_to_double(sy);
    dnd_window_motion(ctx, ctx->dnd_x, ctx->dnd_y);
    dnd_update_accept(ctx);
}

// Reads the dropped uri-list and hands it to the window's on_file_drop. The
// offer stays alive (active_reads) until the read finishes and it is finished.
static void dnd_receive_drop(wl_context *ctx) {
    TRACY_ZONE;
    auto offer = ctx->drag_offer;
    auto w = ctx->dnd_window;
    if (!offer || !w || !ctx->dnd_accepting || !w->rw->on_file_drop)
        return;

    int fds[2];
    if (pipe2(fds, O_CLOEXEC) < 0)
        return;
    int flags = fcntl(fds[0], F_GETFL, 0);
    if (flags >= 0)
        fcntl(fds[0], F_SETFL, flags | O_NONBLOCK);

    auto rw = w->rw;
    const float x = ctx->dnd_x;
    const float y = ctx->dnd_y;
    auto state = new clipboard_read_state;
    state->fd = fds[0];
    state->offer = offer;
    state->finish_dnd = true;
    state->callback = [ctx, rw, x, y](std::string text) {
        for (auto win : ctx->windows) {
            if (win->rw != rw)
                continue;
            if (!win->marked_for_closing && rw->on_file_drop && !text.empty())
                rw->on_file_drop(rw, x, y, std::move(text));
            break;
        }
    };
    ++offer->active_reads;

    wl_data_offer_receive(offer->offer, kUriListMime, fds[1]);
    close(fds[1]);

    PolledFunction read_function;
    read_function.fd = state->fd;
    read_function.name = "Wayland drop read";
    read_function.func = [ctx, state](PolledFunction pf) {
        bool finished = (pf.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0;
        char buffer[4096];
        while (pf.revents & (POLLIN | POLLHUP)) {
            ssize_t bytes = read(state->fd, buffer, sizeof buffer);
            if (bytes > 0) {
                state->text.append(buffer, static_cast<size_t>(bytes));
                continue;
            }
            if (bytes == 0) {
                finished = true;
                break;
            }
            if (errno == EINTR)
                continue;
            if (errno != EAGAIN && errno != EWOULDBLOCK)
                finished = true;
            break;
        }
        if (finished)
            finish_clipboard_read(ctx, state, true);
    };
    ctx->clipboard_reads.push_back(state);
    ctx->watch_fd(std::move(read_function));
    wl_display_flush(ctx->display);
}

static void clipboard_data_device_drop(void *data, wl_data_device *device) {
    auto ctx = static_cast<wl_context *>(data);
    dnd_receive_drop(ctx);
    clipboard_data_device_leave(data, device);
}

static const wl_data_device_listener clipboard_data_device_listener = {
    .data_offer = clipboard_data_device_offer,
    .enter = clipboard_data_device_enter,
    .leave = clipboard_data_device_leave,
    .motion = clipboard_data_device_motion,
    .drop = clipboard_data_device_drop,
    .selection = clipboard_data_device_selection,
};

static void ensure_data_device(wl_context *ctx) {
    TRACY_ZONE;
    if (!ctx->data_device && ctx->seat && ctx->data_device_manager) {
        ctx->data_device = wl_data_device_manager_get_data_device(ctx->data_device_manager, ctx->seat);
        wl_data_device_add_listener(ctx->data_device, &clipboard_data_device_listener, ctx);
    }
}

static void clipboard_source_send(void *data, wl_data_source *source, const char *mime_type, int fd) {
    TRACY_ZONE;
    auto state = static_cast<clipboard_source_state *>(data);
    size_t written = 0;
    while (written < state->text.size()) {
        ssize_t result = write(fd, state->text.data() + written, state->text.size() - written);
        if (result > 0) {
            written += static_cast<size_t>(result);
        } else if (result < 0 && errno == EINTR) {
            continue;
        } else {
            break;
        }
    }
    close(fd);
}

static void clipboard_source_target(void*, wl_data_source*, const char*) {
    ;
}

static void clipboard_source_cancelled(void *data, wl_data_source *source) {
    TRACY_ZONE;
    auto state = static_cast<clipboard_source_state *>(data);
    if (state->ctx->clipboard_source == state)
        state->ctx->clipboard_source = nullptr;
    wl_data_source_destroy(source);
    delete state;
}

static const wl_data_source_listener clipboard_source_listener = {
    .target = clipboard_source_target,
    .send = clipboard_source_send,
    .cancelled = clipboard_source_cancelled,
};

static void finish_clipboard_read(wl_context *ctx, clipboard_read_state *state, bool deliver) {
    TRACY_ZONE;
    ctx->unwatch_fd(state->fd);
    close(state->fd);
    if (state->offer) {
        // finish is only valid once an action was negotiated.
        if (state->finish_dnd && state->offer->dnd_action != WL_DATA_DEVICE_MANAGER_DND_ACTION_NONE &&
            wl_data_offer_get_version(state->offer->offer) >= WL_DATA_OFFER_FINISH_SINCE_VERSION)
            wl_data_offer_finish(state->offer->offer);
        --state->offer->active_reads;
        if (!state->offer->selected)
            destroy_clipboard_offer(ctx, state->offer);
    }
    for (int i = ctx->clipboard_reads.size() - 1; i >= 0; --i) {
        if (ctx->clipboard_reads[i] == state) {
            ctx->clipboard_reads.erase(ctx->clipboard_reads.begin() + i);
            break;
        }
    }
    auto callback = std::move(state->callback);
    auto text = std::move(state->text);
    delete state;
    if (deliver && callback)
        callback(std::move(text));
}

/* ---- xdg_wm_base ping handler ---- */
static void xdg_wm_base_ping(void *data, struct xdg_wm_base *wm_base, uint32_t serial) {
    xdg_wm_base_pong(wm_base, serial);
}

static const struct xdg_wm_base_listener wm_base_listener = {
    .ping = xdg_wm_base_ping
};


//
// ----- TOPLEVEL CALLBACKS -----
//
static void handle_toplevel_title(void* data, zwlr_foreign_toplevel_handle_v1*, const char* title) {
    //notify(fz("{}", title));
}

static void handle_toplevel_app_id(void* data, zwlr_foreign_toplevel_handle_v1*, const char* app_id) {
    //notify(fz("{}", app_id));
}

static void handle_toplevel_state(void* data, zwlr_foreign_toplevel_handle_v1*, wl_array* state) {

}

static void handle_toplevel_closed(void* data, zwlr_foreign_toplevel_handle_v1* handle) {
    //zwlr_foreign_toplevel_handle_v1_destroy(handle);
}

static void output_enter(void *data,
             struct zwlr_foreign_toplevel_handle_v1 *zwlr_foreign_toplevel_handle_v1,
             struct wl_output *output) {

}

static void output_leave(void *data,
             struct zwlr_foreign_toplevel_handle_v1 *zwlr_foreign_toplevel_handle_v1,
             struct wl_output *output) {

}

static void done(void *data,
         struct zwlr_foreign_toplevel_handle_v1 *zwlr_foreign_toplevel_handle_v1) {

}

static void parent(void *data,
           struct zwlr_foreign_toplevel_handle_v1 *zwlr_foreign_toplevel_handle_v1,
           struct zwlr_foreign_toplevel_handle_v1 *parent) {

}

static const zwlr_foreign_toplevel_handle_v1_listener toplevel_listener = {
    .title = handle_toplevel_title,
    .app_id = handle_toplevel_app_id,
    .output_enter = output_enter,
    .output_leave = output_leave,
    .state = handle_toplevel_state,
    .done = done,
    .closed = handle_toplevel_closed,
    .parent = parent
};

static void handle_manager_toplevel(void*d, zwlr_foreign_toplevel_manager_v1*, zwlr_foreign_toplevel_handle_v1* toplevel_handle) {
    zwlr_foreign_toplevel_handle_v1_add_listener(toplevel_handle, &toplevel_listener, d);
}

static void handle_manager_finished(void*, zwlr_foreign_toplevel_manager_v1*) {
    //std::cout << "Toplevel manager finished\n";
}

static const zwlr_foreign_toplevel_manager_v1_listener manager_listener = {
    .toplevel = handle_manager_toplevel,
    .finished = handle_manager_finished,
};

void out_geometry(void *data,
    struct wl_output *wl_output,
    int32_t x,
    int32_t y,
    int32_t physical_width,
    int32_t physical_height,
    int32_t subpixel,
    const char *make,
    const char *model,
    int32_t transform) {
}

void out_mode(void *data,
    struct wl_output *wl_output,
    uint32_t flags,
    int32_t width,
    int32_t height,
    int32_t refresh) {
    TRACY_ZONE;
    auto ctx = (wl_context *) data;
    for (int i = ctx->outputs.size() - 1; i >= 0; i--) {
        if (ctx->outputs[i]->output == wl_output) {
            auto mon = ctx->outputs[i];
            mon->received_geom = true;
            mon->physical_width = width;
            mon->physical_height = height;
        }
    }
}

void out_done(void *data,
	     struct wl_output *wl_output) {

}

void out_scale(void *data,
	      struct wl_output *wl_output,
	      int32_t factor) {
    	      
}

void out_name(void *data,
	     struct wl_output *wl_output,
	     const char *name) {
    TRACY_ZONE;
    auto ctx = (wl_context *) data;
    for (int i = ctx->outputs.size() - 1; i >= 0; i--) {
        if (ctx->outputs[i]->output == wl_output) {
            auto mon = ctx->outputs[i];
            mon->name = name;
        }
    }
}

void out_description(void *data,
		    struct wl_output *wl_output,
		    const char *description) {
     //notify(description);
}

static const wl_output_listener output_listener = {
    .geometry = out_geometry,
    .mode = out_mode,
    .done = out_done,
    .scale = out_scale,
    .name = out_name,
    .description = out_description,
};


/* ---- registry ---- */
static void registry_handle_global(void *data, struct wl_registry *registry,
                                   uint32_t id, const char *interface, uint32_t version) {
    TRACY_ZONE;
    wl_context *d = (wl_context *)data;
    if (strcmp(interface, wl_compositor_interface.name) == 0) {
        d->compositor = (wl_compositor *) wl_registry_bind(registry, id, &wl_compositor_interface, 4);
    } else if (strcmp(interface, wl_shm_interface.name) == 0) {
        d->shm = (wl_shm *) wl_registry_bind(registry, id, &wl_shm_interface, 1);
        d->shm_format = WL_SHM_FORMAT_ARGB8888;
    } else if (strcmp(interface, wl_seat_interface.name) == 0) {
        d->seat = (wl_seat *) wl_registry_bind(registry, id, &wl_seat_interface, 5);
        wl_seat_add_listener(d->seat, &seat_listener, d);
        ensure_data_device(d);
    } else if (strcmp(interface, wl_data_device_manager_interface.name) == 0) {
        const uint32_t manager_version = version < 3 ? version : 3;
        d->data_device_manager = (wl_data_device_manager *) wl_registry_bind(registry, id, &wl_data_device_manager_interface, manager_version);
        ensure_data_device(d);
    } else if (strcmp(interface, xdg_wm_base_interface.name) == 0) {
        const uint32_t wm_base_version = version < 3 ? version : 3;
        d->wm_base = (xdg_wm_base *) wl_registry_bind(registry, id, &xdg_wm_base_interface, wm_base_version);
        xdg_wm_base_add_listener(d->wm_base, &wm_base_listener, d);
    } else if (strcmp(interface, zwlr_layer_shell_v1_interface.name) == 0) {
        d->layer_shell = (zwlr_layer_shell_v1 *) wl_registry_bind(registry, id, &zwlr_layer_shell_v1_interface, 5);
    } else if (strcmp(interface, wl_output_interface.name) == 0) {
        auto output_raw = (wl_output *) wl_registry_bind(registry, id, &wl_output_interface, 4);
        auto mon = new output;
        mon->id = id;
        mon->output = output_raw;
        d->outputs.push_back(mon);
        wl_output_add_listener(output_raw, &output_listener, d);
    } else if (strcmp(interface, wp_fractional_scale_manager_v1_interface.name) == 0) {
        d->fractional_scale_manager = (wp_fractional_scale_manager_v1 *) wl_registry_bind(registry, id, &wp_fractional_scale_manager_v1_interface, 1);
    } else if (strcmp(interface, wp_viewporter_interface.name) == 0) {
        d->viewporter = (wp_viewporter*) wl_registry_bind(registry, id, &wp_viewporter_interface, 1);
    } else if (strcmp(interface, wp_cursor_shape_manager_v1_interface.name) == 0) {
        d->shape_manager = (wp_cursor_shape_manager_v1 *) wl_registry_bind(registry, id, &wp_cursor_shape_manager_v1_interface, 1);
        if (d->shape_manager && d->pointer)
            d->shape_device = wp_cursor_shape_manager_v1_get_pointer(d->shape_manager, d->pointer);
    }
}

static void registry_handle_global_remove(void *data, struct wl_registry *registry, uint32_t id) {
    TRACY_ZONE;
    wl_context *d = (wl_context *)data;
    for (int i = d->outputs.size() - 1; i >= 0; i--) {
        if (d->outputs[i]->id == (int) id) {
            if (d->outputs[i]->output)
                wl_output_release(d->outputs[i]->output);
            delete d->outputs[i];
            d->outputs.erase(d->outputs.begin() + i) ;
        }
    }
}

static const struct wl_registry_listener registry_listener = {
    .global = registry_handle_global,
    .global_remove = registry_handle_global_remove
};

void wl_window_destroy(struct wl_window *win) {
    TRACY_ZONE;
    if (!win) return;
    {
        std::lock_guard lock(registry_mutex);
        std::erase(windows, win);
    }
    if (win->fractional_scale) wp_fractional_scale_v1_destroy(win->fractional_scale);
    if (win->viewport) wp_viewport_destroy(win->viewport);
    if (win->ctx->pointer_scroll_window == win)
        pointer_scroll_cancel(win->ctx);
    if (win->ctx->dnd_window == win)
        win->ctx->dnd_window = nullptr;
    if (win->frame_callback) wl_callback_destroy(win->frame_callback);

    if (win->xdg_popup) xdg_popup_destroy(win->xdg_popup);
    if (win->xdg_toplevel) xdg_toplevel_destroy(win->xdg_toplevel);
    if (win->xdg_surface) xdg_surface_destroy(win->xdg_surface);
    if (win->layer_surface) zwlr_layer_surface_v1_destroy(win->layer_surface);

    // EGL resources reference the wl_surface: release them first.
    win->gpu.reset();
    destroy_shm_buffer(win);

    if (win->surface) wl_surface_destroy(win->surface);

    delete win->rw;
    delete win;
}

void wl_context_destroy(struct wl_context *ctx) {
    TRACY_ZONE;
    if (!ctx) return;

    {
        std::lock_guard lock(registry_mutex);
        std::erase(apps, ctx);
    }
    for (auto it = ctx->windows.rbegin(); it != ctx->windows.rend(); ++it) {
        auto win = *it;
        if (win->rw && win->rw->on_close)
            win->rw->on_close(win->rw);
        wl_window_destroy(win);
    }
    ctx->windows.clear();

    for (auto read : ctx->clipboard_reads)
        delete read;
    ctx->clipboard_reads.clear();
    for (auto offer : ctx->clipboard_offers) {
        wl_data_offer_destroy(offer->offer);
        delete offer;
    }
    ctx->clipboard_offers.clear();
    ctx->selection_offer = nullptr;
    if (ctx->clipboard_source) {
        wl_data_source_destroy(ctx->clipboard_source->source);
        delete ctx->clipboard_source;
        ctx->clipboard_source = nullptr;
    }
    if (ctx->data_device) wl_data_device_destroy(ctx->data_device);
    if (ctx->data_device_manager) wl_data_device_manager_destroy(ctx->data_device_manager);

    if (ctx->shape_device) wp_cursor_shape_device_v1_destroy(ctx->shape_device);
    if (ctx->shape_manager) wp_cursor_shape_manager_v1_destroy(ctx->shape_manager);
    if (ctx->fractional_scale_manager) wp_fractional_scale_manager_v1_destroy(ctx->fractional_scale_manager);
    if (ctx->viewporter) wp_viewporter_destroy(ctx->viewporter);
    if (ctx->top_level_manager) zwlr_foreign_toplevel_manager_v1_destroy(ctx->top_level_manager);
    for (auto mon : ctx->outputs) {
        if (mon->output)
            wl_output_release(mon->output);
        delete mon;
    }
    ctx->outputs.clear();

    if (ctx->keyboard) wl_keyboard_release(ctx->keyboard);
    if (ctx->xkb_state) xkb_state_unref(ctx->xkb_state);
    if (ctx->keymap) xkb_keymap_unref(ctx->keymap);
    if (ctx->pointer) wl_pointer_release(ctx->pointer);
    if (ctx->seat) wl_seat_release(ctx->seat);
    if (ctx->shm) wl_shm_destroy(ctx->shm);
    if (ctx->compositor) wl_compositor_destroy(ctx->compositor);
    if (ctx->wm_base) xdg_wm_base_destroy(ctx->wm_base);
    if (ctx->layer_shell) zwlr_layer_shell_v1_destroy(ctx->layer_shell);
    if (ctx->xkb_ctx) xkb_context_unref(ctx->xkb_ctx);

    if (ctx->registry) wl_registry_destroy(ctx->registry);
    ctx->app_stop.reset();
    ctx->plugin_stop.reset();
    wl_display_disconnect(ctx->display);

    for (const auto &pf : ctx->polled_fds)
        if (pf->fd >= 0 && pf->fd != ctx->wake_pipe[0])
            close(pf->fd);
    close(ctx->wake_pipe[0]);
    close(ctx->wake_pipe[1]);

    delete ctx;
}

int wake_pipe[2];

void windowing::main_loop(RawApp *app) {
    TRACY_ZONE;
    auto ctx = find_context(app);
    if (!ctx)
        return;

    bool need_flush = false;
    const int wayland_fd = wl_display_get_fd(ctx->display);

    PolledFunction wake_pf;
    wake_pf.fd = ctx->wake_pipe[0];
    wake_pf.name = "wake pipe";
    wake_pf.func = [ctx](PolledFunction pf) {
        if (pf.revents & POLLIN) {
            char buf[64];
            while (read(ctx->wake_pipe[0], buf, sizeof buf) > 0) {}
            for (auto w : ctx->windows) {
                if (w->redraw_requested.load() && !w->frame_callback &&
                    !w->dropped_frame && w->on_render) {
                    w->on_render(w);
                }
            }
            // wake simply interrupts the poll
        }
    };

    ctx->watch_fd(wake_pf);

    // Keep one stable repeat descriptor in the poll set. Creating/removing it
    // from a Wayland callback would invalidate the poll snapshot being walked.
    ctx->key_repeat_timer_fd = create_timerfd_ms(0);
    timerfd_stop(ctx->key_repeat_timer_fd);
    if (ctx->key_repeat_timer_fd >= 0) {
        PolledFunction repeat_pf;
        repeat_pf.fd = ctx->key_repeat_timer_fd;
        repeat_pf.name = "key repeat";
        repeat_pf.func = [ctx](PolledFunction pf) {
            uint64_t expirations = 0;
            if (!(pf.revents & POLLIN) || read(pf.fd, &expirations, sizeof expirations) < 0)
                return;
            if (ctx->most_recently_pressed < 0 || ctx->key_repeat_rate <= 0) {
                timerfd_stop(pf.fd);
                return;
            }
            keyboard_emit_key(ctx, static_cast<uint32_t>(ctx->most_recently_pressed),
                              WL_KEYBOARD_KEY_STATE_PRESSED, false);
            const uint32_t interval_ms = std::max(1, 1000 / ctx->key_repeat_rate);
            timerfd_update(pf.fd, interval_ms);
        };
        ctx->watch_fd(repeat_pf);
    }

    ctx->pointer_scroll_timer_fd = create_timerfd_ms(0);
    timerfd_stop(ctx->pointer_scroll_timer_fd);
    if (ctx->pointer_scroll_timer_fd >= 0) {
        PolledFunction scroll_pf;
        scroll_pf.fd = ctx->pointer_scroll_timer_fd;
        scroll_pf.name = "touchpad momentum";
        scroll_pf.func = [ctx](PolledFunction pf) {
            uint64_t expirations = 0;
            if ((pf.revents & POLLIN) && read(pf.fd, &expirations, sizeof expirations) > 0)
                pointer_scroll_tick(ctx);
        };
        ctx->watch_fd(scroll_pf);
    }

    while (ctx->running) {
        // A Wayland read must always be paired: prepare_read() before poll(),
        // then read_events() when readable or cancel_read() otherwise.  In
        // particular, never begin a read after the display has been woken for
        // shutdown.
        int prepared = wl_display_prepare_read(ctx->display);
        while (prepared != 0 && ctx->running) {
            if (wl_display_dispatch_pending(ctx->display) < 0) {
                ctx->running = false;
                break;
            }
            prepared = wl_display_prepare_read(ctx->display);
        }
        if (!ctx->running) {
            if (prepared == 0)
                wl_display_cancel_read(ctx->display);
            break;
        }

        if (wl_display_flush(ctx->display) < 0) {
            if (errno == EAGAIN) {
                need_flush = true;
            } else {
                wl_display_cancel_read(ctx->display);
                ctx->running = false;
                break;
            }
        } else {
            need_flush = false;
        }

        // Build pollfds based on ctx->polled_fds
        const auto polled_functions = ctx->poll_snapshot();
        std::vector<struct pollfd> pfds;
        pfds.reserve(polled_functions.size() + 1);

        for (const auto &p : polled_functions) {
            short ev = POLLIN | POLLERR | POLLHUP | POLLNVAL;
            if (p->fd == wayland_fd && need_flush)
                ev |= POLLOUT;
            pfds.push_back({ p->fd, ev, 0 });
        }
        pfds.insert(pfds.begin(), { wayland_fd,
                                    static_cast<short>(POLLIN | POLLERR | POLLHUP | POLLNVAL |
                                                       (need_flush ? POLLOUT : 0)),
                                    0 });

        const int poll_result = poll(pfds.data(), pfds.size(), -1);
        if (poll_result < 0) {
            wl_display_cancel_read(ctx->display);
            if (errno == EINTR)
                continue;
            ctx->running = false;
            break;
        }

        const short wayland_revents = pfds[0].revents;
        if (wayland_revents & POLLIN) {
            if (wl_display_read_events(ctx->display) < 0) {
                ctx->running = false;
                break;
            }
        } else {
            wl_display_cancel_read(ctx->display);
        }

        // The wake pipe is the cross-thread stop notification.  Handle it
        // before dispatching any newly received Wayland events: poll can
        // report both descriptors in the same iteration.
        for (size_t i = 0; i < polled_functions.size(); ++i) {
            if (polled_functions[i]->fd == ctx->wake_pipe[0] &&
                (pfds[i + 1].revents & POLLIN)) {
                char buf[64];
                while (read(ctx->wake_pipe[0], buf, sizeof buf) > 0) {}
                break;
            }
        }

        // close_app() sets this flag and writes the wake pipe.  Once the
        // outstanding read is cancelled, leave without dispatching callbacks
        // against an application that is shutting down.
        if (!ctx->running)
            break;

        if (wayland_revents & (POLLERR | POLLHUP | POLLNVAL)) {
            ctx->running = false;
            break;
        }
        if ((wayland_revents & POLLOUT) && wl_display_flush(ctx->display) == 0)
            need_flush = false;

        if (!ctx->running || wl_display_get_error(ctx->display) != 0 ||
            wl_display_dispatch_pending(ctx->display) < 0) {
            ctx->running = false;
            break;
        }

        // The Wayland display is owned entirely by the code above.  Dispatch
        // the auxiliary descriptors only after its read transaction is closed.
        // Timer callbacks can remove themselves and register another timer.
        // Keep callbacks paired with the descriptors that were actually polled.
        for (size_t i = 0; ctx->running && i < polled_functions.size(); i++) {
            const auto &handler = polled_functions[i];
            if (pfds[i + 1].revents && ctx->still_watched(handler) && handler->func) {
                auto event = *handler;
                event.revents = pfds[i + 1].revents;
                event.func(event);
            }
        }

        if (!ctx->running)
            break;

        if (ctx->have_functions_to_execute) {
            std::vector<std::function<void()>> to_call;
            {
                std::lock_guard<std::mutex> lock(ctx->functions_mut);
                to_call.swap(ctx->functions_to_call);
                ctx->have_functions_to_execute = false;
            }
            for (auto &func : to_call) {
                if (!ctx->running) break;
                func();
            }
        }

        // ---- Application-level window cleanup ----

        for (int i = ctx->windows.size() - 1; i >= 0; i--) {
            auto win = ctx->windows[i];
            if (win->marked_for_closing) {
                if (win->rw->on_close)
                    win->rw->on_close(win->rw);
                wl_window_destroy(win);
                ctx->windows.erase(ctx->windows.begin() + i);
            }
        }

        bool any_keepers = false;
        for (auto w : ctx->windows) {
            if (w->keeper_of_life) {
                any_keepers = true;
                break;
            }
        }
        if (!any_keepers)
            ctx->running = false;
    }

    // 4. Cleanup
    wl_context_destroy(ctx);
}

RawApp *windowing::open_app(std::stop_token stop) {
    TRACY_ZONE;
    if (stop.stop_requested() || plugin_lifetime.stop_requested())
        return nullptr;
    auto ctx = new wl_context;
    ctx->display = wl_display_connect(nullptr);
    if (!ctx->display || pipe2(ctx->wake_pipe, O_CLOEXEC | O_NONBLOCK) < 0) {
        if (ctx->display)
            wl_display_disconnect(ctx->display);
        delete ctx;
        return nullptr;
    }

    auto interrupt = [ctx, fd = wl_display_get_fd(ctx->display)] {
        ctx->running = false;
        shutdown(fd, SHUT_RDWR);
        write(ctx->wake_pipe[1], "x", 1);
    };
    ctx->plugin_stop.emplace(plugin_lifetime.get_token(), interrupt);
    ctx->app_stop.emplace(stop, interrupt);
    ctx->xkb_ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    ctx->shm_format = WL_SHM_FORMAT_ARGB8888;
    ctx->registry = wl_display_get_registry(ctx->display);
    if (ctx->registry) {
        wl_registry_add_listener(ctx->registry, &registry_listener, ctx);
        if (wl_display_roundtrip(ctx->display) < 0)
            ctx->running = false;
    }
    while (ctx->running && still_need_work(ctx))
        if (wl_display_dispatch(ctx->display) < 0)
            ctx->running = false;
    if (!ctx->running || !ctx->registry || !ctx->compositor) {
        wl_context_destroy(ctx);
        return nullptr;
    }
    auto app = new RawApp;
    app->id = unique_id++;
    ctx->ra = app;
    ctx->id = app->id;
    std::lock_guard lock(registry_mutex);
    apps.push_back(ctx);
    return app;
}

static wl_window *layer_surface_for(wl_window *window) {
    TRACY_ZONE;
    while (window && !window->layer_surface) {
        auto parent = window->rw ? window->rw->parent : nullptr;
        window = find_window(parent);
    }
    return window;
}

static uint32_t to_xdg_popup_anchor(RawWindowSettings::PopupAnchor anchor) {
    TRACY_ZONE;
    switch (anchor) {
        case RawWindowSettings::PopupAnchor::NONE: return XDG_POSITIONER_ANCHOR_NONE;
        case RawWindowSettings::PopupAnchor::TOP: return XDG_POSITIONER_ANCHOR_TOP;
        case RawWindowSettings::PopupAnchor::BOTTOM: return XDG_POSITIONER_ANCHOR_BOTTOM;
        case RawWindowSettings::PopupAnchor::LEFT: return XDG_POSITIONER_ANCHOR_LEFT;
        case RawWindowSettings::PopupAnchor::RIGHT: return XDG_POSITIONER_ANCHOR_RIGHT;
        case RawWindowSettings::PopupAnchor::TOP_LEFT: return XDG_POSITIONER_ANCHOR_TOP_LEFT;
        case RawWindowSettings::PopupAnchor::BOTTOM_LEFT: return XDG_POSITIONER_ANCHOR_BOTTOM_LEFT;
        case RawWindowSettings::PopupAnchor::TOP_RIGHT: return XDG_POSITIONER_ANCHOR_TOP_RIGHT;
        case RawWindowSettings::PopupAnchor::BOTTOM_RIGHT: return XDG_POSITIONER_ANCHOR_BOTTOM_RIGHT;
    }
    return XDG_POSITIONER_ANCHOR_TOP_LEFT;
}

static uint32_t to_xdg_popup_gravity(RawWindowSettings::PopupGravity gravity) {
    TRACY_ZONE;
    switch (gravity) {
        case RawWindowSettings::PopupGravity::NONE: return XDG_POSITIONER_GRAVITY_NONE;
        case RawWindowSettings::PopupGravity::TOP: return XDG_POSITIONER_GRAVITY_TOP;
        case RawWindowSettings::PopupGravity::BOTTOM: return XDG_POSITIONER_GRAVITY_BOTTOM;
        case RawWindowSettings::PopupGravity::LEFT: return XDG_POSITIONER_GRAVITY_LEFT;
        case RawWindowSettings::PopupGravity::RIGHT: return XDG_POSITIONER_GRAVITY_RIGHT;
        case RawWindowSettings::PopupGravity::TOP_LEFT: return XDG_POSITIONER_GRAVITY_TOP_LEFT;
        case RawWindowSettings::PopupGravity::BOTTOM_LEFT: return XDG_POSITIONER_GRAVITY_BOTTOM_LEFT;
        case RawWindowSettings::PopupGravity::TOP_RIGHT: return XDG_POSITIONER_GRAVITY_TOP_RIGHT;
        case RawWindowSettings::PopupGravity::BOTTOM_RIGHT: return XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT;
    }
    return XDG_POSITIONER_GRAVITY_TOP_LEFT;
}

static void apply_popup_positioner_settings(
    xdg_positioner *positioner,
    const wl_window *win,
    int popup_w,
    int popup_h)
{
    TRACY_ZONE;
    if (!positioner || !win)
        return;

    const auto &popup = win->popup_positioner;
    xdg_positioner_set_size(positioner, popup_w, popup_h);

    if (popup.use_explicit_anchor_rect) {
        xdg_positioner_set_anchor_rect(
            positioner,
            popup.anchor_rect_x,
            popup.anchor_rect_y,
            popup.anchor_rect_w > 0 ? popup.anchor_rect_w : 1,
            popup.anchor_rect_h > 0 ? popup.anchor_rect_h : 1
        );
    } else if (win->popup_use_fallback_anchor_rect) {
        xdg_positioner_set_anchor_rect(positioner, win->popup_fallback_anchor_x, win->popup_fallback_anchor_y, 1, 1);
    } else {
        xdg_positioner_set_anchor_rect(positioner, 0, 0, 1, 1);
    }

    xdg_positioner_set_anchor(positioner, to_xdg_popup_anchor(popup.anchor));
    xdg_positioner_set_gravity(positioner, to_xdg_popup_gravity(popup.gravity));

    if (popup.use_offset)
        xdg_positioner_set_offset(positioner, popup.offset_x, popup.offset_y);

    if (popup.constraint_adjustment != RawWindowSettings::POPUP_CONSTRAINT_NONE)
        xdg_positioner_set_constraint_adjustment(positioner, popup.constraint_adjustment);

    if (popup.reactive)
        xdg_positioner_set_reactive(positioner);

    if (popup.use_parent_size)
        xdg_positioner_set_parent_size(positioner, popup.parent_w, popup.parent_h);

    if (popup.use_parent_configure)
        xdg_positioner_set_parent_configure(positioner, popup.parent_configure_serial);
}

static xdg_popup *create_popup_role(wl_window *win, wl_window *parent_win, xdg_positioner *positioner) {
    TRACY_ZONE;
    if (!win || !parent_win || !positioner || !win->xdg_surface)
        return nullptr;

    if (win->xdg_popup)
        return win->xdg_popup;

    struct xdg_surface *popup_parent = parent_win->xdg_surface;
    if (parent_win->layer_surface)
        popup_parent = nullptr;

    win->xdg_popup = xdg_surface_get_popup(win->xdg_surface, popup_parent, positioner);
    if (!win->xdg_popup)
        return nullptr;

    xdg_popup_add_listener(win->xdg_popup, &xdg_popup_listener, win);

    if (parent_win->layer_surface)
        zwlr_layer_surface_v1_get_popup(parent_win->layer_surface, win->xdg_popup);
    return win->xdg_popup;
}

RawWindow *windowing::open_window(RawApp *app, WindowType type, RawWindowSettings settings) {
    TRACY_ZONE;
    auto ctx = find_context(app);
    if (!ctx || !ctx->running)
        return nullptr;
    
    auto rw = new RawWindow;
    rw->creator = app;
    rw->id = unique_id++;

    if (type == WindowType::NORMAL) {
        struct xdg_toplevel *parent_toplevel = nullptr;
        if (auto parent = find_window(settings.parent_window))
            parent_toplevel = parent->xdg_toplevel;
        auto window = wl_window_create(ctx, settings.pos.w, settings.pos.h, settings.pos.min_w, settings.pos.min_h, settings.name.c_str(), rw, settings.app_id,
                                       parent_toplevel, settings.pos.max_w, settings.pos.max_h);
        if (!window) {
            delete rw;
            return nullptr;
        }
        rw->drawing_context = window->cr;
        window->id = rw->id;
        if (settings.scale_hint > 0 && !rw->fractional_scale_set_once)
            apply_scale_hint(window, settings.scale_hint);
        window->on_render = on_window_render;  // set now that rw is set (resize_buffer skipped it)
        if (window->on_render)
            window->on_render(window);  // paint first frame so window is not blank on first show
        register_window(window);
    }
    if (type == WindowType::DOCK) {
        auto window = wl_layer_window_create(ctx, settings.pos.w, settings.pos.h, ZWLR_LAYER_SHELL_V1_LAYER_TOP, settings.name.c_str(), settings.alignment, settings.monitor_name, true, rw);
        if (!window) {
            delete rw;
            return nullptr;
        }
        rw->drawing_context = window->cr;
        window->id = rw->id;
        window->on_render = on_window_render;
        if (window->on_render)
            window->on_render(window);
        register_window(window);
    }
    if (type == WindowType::NOTIFICATION) {
        auto window = wl_layer_window_create(ctx, settings.pos.w, settings.pos.h, ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, settings.name.c_str(), settings.alignment, settings.monitor_name, false, rw, &settings.layer_margins, true);
        if (!window) {
            delete rw;
            return nullptr;
        }
        rw->drawing_context = window->cr;
        window->id = rw->id;
        if (settings.scale_hint > 0 && !rw->fractional_scale_set_once)
            apply_scale_hint(window, settings.scale_hint);
        window->on_render = on_window_render;
        if (window->on_render)
            window->on_render(window);
        register_window(window);
    }
    if (type == WindowType::OVERLAY) {
        auto window = wl_layer_window_create(ctx, settings.pos.w, settings.pos.h, ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, settings.name.c_str(), settings.alignment, settings.monitor_name, false, rw, &settings.layer_margins, false, true, true);
        if (!window) {
            delete rw;
            return nullptr;
        }
        rw->drawing_context = window->cr;
        window->id = rw->id;
        if (settings.scale_hint > 0 && !rw->fractional_scale_set_once)
            apply_scale_hint(window, settings.scale_hint);
        window->on_render = on_window_render;
        if (window->on_render)
            window->on_render(window);
        register_window(window);
    }
    return rw;
}

RawWindow *windowing::open_popup(RawWindow *parent, RawWindowSettings settings) {
    TRACY_ZONE;
    if (!parent || !parent->creator)
        return nullptr;

    wl_context *ctx = find_context(parent->creator);
    if (!ctx || !ctx->running || !ctx->wm_base)
        return nullptr;

    auto rw = new RawWindow;
    rw->creator = parent->creator;
    rw->id = unique_id++;
    rw->keyboard_focus_on_click = settings.keyboard_focus_on_click;

    auto window = wl_popup_window_create(ctx, settings.pos.w, settings.pos.h, settings.name.c_str(), rw);
    if (!window) {
        delete rw;
        return nullptr;
    }

    rw->drawing_context = window->cr;
    window->id = rw->id;
    // A popup opens on its parent's monitor.
    if (parent->fractional_scale_set_once && !rw->fractional_scale_set_once)
        apply_scale_hint(window, parent->dpi);
    window->on_render = on_window_render;
    window->popup_positioner = settings.popup;
    window->popup_use_fallback_anchor_rect = !settings.popup.use_explicit_anchor_rect;
    window->popup_fallback_anchor_x = settings.pos.x;
    window->popup_fallback_anchor_y = settings.pos.y;
    register_window(window);

    xdg_positioner *positioner = xdg_wm_base_create_positioner(ctx->wm_base);
    if (!positioner) {
        std::erase(ctx->windows, window);
        wl_window_destroy(window);
        return nullptr;
    }

    const int popup_w = settings.pos.w > 0 ? settings.pos.w : 1;
    const int popup_h = settings.pos.h > 0 ? settings.pos.h : 1;
    apply_popup_positioner_settings(positioner, window, popup_w, popup_h);

    wl_window *window_wl = find_window(rw);
    wl_window *parent_wl = find_window(parent);
    if (!create_popup_role(window_wl, parent_wl, positioner)) {
        xdg_positioner_destroy(positioner);
        std::erase(ctx->windows, window);
        wl_window_destroy(window);
        return nullptr;
    }

    if (settings.keyboard_focus_on_click) {
        auto layer = layer_surface_for(parent_wl);
        // A nested popup (e.g. the power menu inside the applications menu) must not
        // downgrade EXCLUSIVE to ON_DEMAND: the compositor would move focus off the
        // layer and dismiss the whole grabbed popup chain.
        if (layer && layer->layer_surface &&
            layer->keyboard_interactivity == ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE) {
            const auto mode = zwlr_layer_surface_v1_get_version(layer->layer_surface) >=
                                      ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_ON_DEMAND_SINCE_VERSION
                                  ? ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_ON_DEMAND
                                  : ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE;
            zwlr_layer_surface_v1_set_keyboard_interactivity(layer->layer_surface, mode);
            layer->keyboard_interactivity = mode;
            wl_surface_commit(layer->surface);
        }
    }
    if (settings.passive) {
        auto region = wl_compositor_create_region(ctx->compositor);
        wl_surface_set_input_region(window_wl->surface, region);
        wl_region_destroy(region);
    } else if (window_wl->xdg_popup && ctx->seat && ctx->last_input_serial != 0) {
        xdg_popup_grab(window_wl->xdg_popup, ctx->seat, ctx->last_input_serial);
        window_wl->popup_grabbed = true;
    }

    if (!window_wl->use_gpu)
        wl_surface_attach(window_wl->surface, get_attach_buffer(window_wl), 0, 0);
    wl_surface_commit(window_wl->surface);

    xdg_positioner_destroy(positioner);

    rw->parent = parent;
    parent->children.push_back(rw);

    if (window->on_render)
        window->on_render(window);

    return rw;
}

void windowing::wake_up(RawWindow *window) {
    TRACY_ZONE;
    std::lock_guard registry_lock(registry_mutex);
    auto ctx = find_context(window->creator);
    if (!ctx)
        return;
    auto win = find_window(window);
    if (!win)
        return;
    write(ctx->wake_pipe[1], "x", 1);
}

void windowing::redraw_now(RawWindow *window) {
    if (auto win = find_window(window))
        if (!win->marked_for_closing && win->ctx->running && win->on_render)
            win->on_render(win);
}

static void queue_keyboard_interactivity(RawWindow *window, uint32_t mode, bool only_if_unfocused) {
    TRACY_ZONE;
    std::lock_guard registry_lock(registry_mutex);
    if (!window || !window->creator)
        return;
    auto ctx = find_context(window->creator);
    auto target = find_window(window);
    auto layer = layer_surface_for(target);
    if (!ctx || !target || !layer)
        return;

    const int target_id = target->id;
    const int layer_id = layer->id;
    {
        std::lock_guard<std::mutex> lock(ctx->functions_mut);
        ctx->functions_to_call.push_back([ctx, target_id, layer_id, mode, only_if_unfocused]() {
            wl_window *target = nullptr;
            wl_window *layer = nullptr;
            for (auto candidate : ctx->windows) {
                if (candidate->id == target_id)
                    target = candidate;
                if (candidate->id == layer_id)
                    layer = candidate;
            }
            if (!layer || !layer->layer_surface)
                return;
            if (mode != ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE &&
                (!target || target->marked_for_closing || (only_if_unfocused && target->has_keyboard_focus)))
                return;
            // A grabbed popup gets keyboard focus from the grab once it maps, which can take
            // longer than callers wait (e.g. while another window held focus). Going EXCLUSIVE
            // in the meantime makes Hyprland drop the grab and dismiss the popup right away.
            if (mode == ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE && target->popup_grabbed)
                return;
            if (mode == ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE &&
                layer->keyboard_interactivity != ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE) {
                // Going EXCLUSIVE makes Hyprland drop the popup grab, dismissing every open
                // popup. If another surface of this layer (e.g. the parent popup of a nested
                // menu) already has keyboard focus, keys already reach us: leave it alone.
                for (auto candidate : ctx->windows) {
                    if (!candidate->marked_for_closing && candidate->has_keyboard_focus &&
                        layer_surface_for(candidate) == layer)
                        return;
                }
            }
            if (mode == ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE) {
                // A replacement popup may already own focus by the time cleanup runs.
                for (auto candidate : ctx->windows) {
                    if (candidate != target && !candidate->marked_for_closing && candidate->rw &&
                        candidate->rw->keyboard_focus_on_click && layer_surface_for(candidate) == layer)
                        return;
                }
            }

            zwlr_layer_surface_v1_set_keyboard_interactivity(layer->layer_surface, mode);
            layer->keyboard_interactivity = mode;
            wl_surface_commit(layer->surface);
        });
        ctx->have_functions_to_execute = true;
    }
    write(ctx->wake_pipe[1], "x", 1);
}

void windowing::request_keyboard_focus(RawWindow *window) {
    queue_keyboard_interactivity(window, ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE, true);
}

void windowing::release_keyboard_focus(RawWindow *window) {
    queue_keyboard_interactivity(window, ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE, false);
}

bool windowing::set_clipboard(RawWindow *window, const std::string &text) {
    TRACY_ZONE;
    if (!window || !window->creator)
        return false;
    auto ctx = find_context(window->creator);
    if (!ctx || !ctx->data_device || !ctx->data_device_manager || !ctx->has_keyboard_serial)
        return false;

    auto source = new clipboard_source_state;
    source->ctx = ctx;
    source->text = text;
    source->source = wl_data_device_manager_create_data_source(ctx->data_device_manager);
    if (!source->source) {
        delete source;
        return false;
    }
    wl_data_source_add_listener(source->source, &clipboard_source_listener, source);
    wl_data_source_offer(source->source, "text/plain;charset=utf-8");
    wl_data_source_offer(source->source, "text/plain");

    if (ctx->clipboard_source) {
        wl_data_source_destroy(ctx->clipboard_source->source);
        delete ctx->clipboard_source;
    }
    ctx->clipboard_source = source;
    wl_data_device_set_selection(ctx->data_device, source->source, ctx->last_keyboard_serial);
    return true;
}

void windowing::get_clipboard(RawWindow *window, std::function<void(std::string)> callback) {
    TRACY_ZONE;
    if (!window || !window->creator)
        return;
    auto ctx = find_context(window->creator);
    auto offer = ctx ? ctx->selection_offer : nullptr;
    if (!ctx || !ctx->data_device || !offer) {
        if (callback)
            callback({});
        return;
    }

    const char *mime_type = nullptr;
    for (const auto &candidate : offer->mime_types) {
        if (candidate == "text/plain;charset=utf-8") {
            mime_type = candidate.c_str();
            break;
        }
        if (!mime_type && (candidate == "text/plain" || candidate == "UTF8_STRING"))
            mime_type = candidate.c_str();
    }
    if (!mime_type) {
        if (callback)
            callback({});
        return;
    }

    int fds[2];
    if (pipe2(fds, O_CLOEXEC) < 0) {
        if (callback)
            callback({});
        return;
    }
    int flags = fcntl(fds[0], F_GETFL, 0);
    if (flags >= 0)
        fcntl(fds[0], F_SETFL, flags | O_NONBLOCK);

    auto state = new clipboard_read_state;
    state->fd = fds[0];
    state->offer = offer;
    state->callback = std::move(callback);
    ++offer->active_reads;

    wl_data_offer_receive(offer->offer, mime_type, fds[1]);
    close(fds[1]);

    PolledFunction read_function;
    read_function.fd = state->fd;
    read_function.name = "Wayland clipboard read";
    read_function.func = [ctx, state](PolledFunction pf) {
        bool finished = (pf.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0;
        char buffer[4096];
        while (pf.revents & (POLLIN | POLLHUP)) {
            ssize_t bytes = read(state->fd, buffer, sizeof buffer);
            if (bytes > 0) {
                state->text.append(buffer, static_cast<size_t>(bytes));
                continue;
            }
            if (bytes == 0) {
                finished = true;
                break;
            }
            if (errno == EINTR)
                continue;
            if (errno != EAGAIN && errno != EWOULDBLOCK)
                finished = true;
            break;
        }
        if (finished)
            finish_clipboard_read(ctx, state, true);
    };
    ctx->clipboard_reads.push_back(state);
    ctx->watch_fd(std::move(read_function));
}

void windowing::redraw(RawWindow *window) {
    TRACY_ZONE;
    std::lock_guard registry_lock(registry_mutex);
    if (!window) return;
    for (auto win : windows) {
        if (win->rw == window) {
            // Coalesce requests across threads. Only the owning Wayland loop
            // paints, and outstanding frame callbacks retain pending updates.
            if (!win->redraw_requested.exchange(true))
                write(win->ctx->wake_pipe[1], "x", 1);
            return;
        }
    }
}

void windowing::set_size(RawWindow *window, int width, int height) {
    TRACY_ZONE;
    std::lock_guard registry_lock(registry_mutex);
    auto ctx = find_context(window->creator);
    if (!ctx)
        return;
    auto win = find_window(window);
    if (!win)
        return;
    
    std::lock_guard<std::mutex> lock(ctx->functions_mut);
    ctx->functions_to_call.push_back([window, width, height]() {
        auto win = find_window(window);
        if (!win || !win->layer_surface) return;
        zwlr_layer_surface_v1_set_size(win->layer_surface, width, height);
        wl_surface_commit(win->surface);
    });
    ctx->have_functions_to_execute = true;
    write(ctx->wake_pipe[1], "x", 1);
};

void windowing::set_layer_margin(RawWindow *window, int top, int right, int bottom, int left) {
    TRACY_ZONE;
    std::lock_guard registry_lock(registry_mutex);
    if (!window || !window->creator)
        return;
    auto ctx = find_context(window->creator);
    if (!ctx)
        return;
    auto win = find_window(window);
    if (!win || !win->layer_surface)
        return;

    std::lock_guard<std::mutex> lock(ctx->functions_mut);
    ctx->functions_to_call.push_back([window, top, right, bottom, left]() {
        auto win = find_window(window);
        if (!win || win->marked_for_closing || !win->layer_surface)
            return;
        zwlr_layer_surface_v1_set_margin(win->layer_surface, top, right, bottom, left);
        wl_surface_commit(win->surface);
    });
    ctx->have_functions_to_execute = true;
    write(ctx->wake_pipe[1], "x", 1);
}

static void set_popup_size_impl(
    RawWindow *window,
    int width,
    int height,
    const RawWindowSettings *settings)
{
    TRACY_ZONE;
    std::lock_guard registry_lock(registry_mutex);
    if (!window || !window->creator)
        return;

    auto ctx = find_context(window->creator);
    if (!ctx)
        return;

    auto win = find_window(window);
    if (!win || !win->xdg_popup || !ctx->wm_base)
        return;

    const int popup_w = width > 0 ? width : 1;
    const int popup_h = height > 0 ? height : 1;
    const bool has_settings = settings != nullptr;
    const auto updated_popup_positioner = has_settings ? settings->popup : RawWindowSettings::PopupPositioner{};
    const bool updated_use_fallback_anchor_rect = has_settings ? !settings->popup.use_explicit_anchor_rect : false;
    const int updated_fallback_anchor_x = has_settings ? settings->pos.x : 0;
    const int updated_fallback_anchor_y = has_settings ? settings->pos.y : 0;

    std::lock_guard<std::mutex> lock(ctx->functions_mut);
    ctx->functions_to_call.push_back([
        ctx,
        window,
        popup_w,
        popup_h,
        has_settings,
        updated_popup_positioner,
        updated_use_fallback_anchor_rect,
        updated_fallback_anchor_x,
        updated_fallback_anchor_y
    ]() {
        auto win = find_window(window);
        if (!ctx || !win || !win->xdg_popup || !ctx->wm_base)
            return;

        if (has_settings) {
            win->popup_positioner = updated_popup_positioner;
            win->popup_use_fallback_anchor_rect = updated_use_fallback_anchor_rect;
            win->popup_fallback_anchor_x = updated_fallback_anchor_x;
            win->popup_fallback_anchor_y = updated_fallback_anchor_y;
        }

        const uint32_t popup_version = xdg_popup_get_version(win->xdg_popup);
        if (popup_version >= XDG_POPUP_REPOSITION_SINCE_VERSION) {
            xdg_positioner *positioner = xdg_wm_base_create_positioner(ctx->wm_base);
            if (!positioner)
                return;

            apply_popup_positioner_settings(positioner, win, popup_w, popup_h);
            xdg_popup_reposition(win->xdg_popup, positioner, popup_reposition_token++);
            xdg_positioner_destroy(positioner);
        }

        win->pending_width = popup_w;
        win->pending_height = popup_h;
        wl_window_resize_buffer(win, popup_w, popup_h);
        // The replacement buffers are available; paint after leaving functions_mut.
        win->dropped_frame = false;
        win->redraw_requested.store(true);
        write(ctx->wake_pipe[1], "x", 1);
    });
    ctx->have_functions_to_execute = true;
    write(ctx->wake_pipe[1], "x", 1);
}

void windowing::set_popup_size(RawWindow *window, int width, int height) {
    set_popup_size_impl(window, width, height, nullptr);
}

void windowing::set_popup_size(RawWindow *window, int width, int height, const RawWindowSettings &settings) {
    set_popup_size_impl(window, width, height, &settings);
}

bool windowing::has_window(RawWindow *window) {
    TRACY_ZONE;
    std::lock_guard registry_lock(registry_mutex);
    for (auto w : windows)
        if (w->rw == window)
            return true;
    return false;
}

bool windowing::close_window(RawWindow *window) {
    TRACY_ZONE;
    std::lock_guard registry_lock(registry_mutex);
    auto win = find_window(window);
    if (!win)
        return false;
    auto ctx = win->ctx;
    win->marked_for_closing = true;
    // Child popups must be destroyed before their parent (xdg-shell protocol error otherwise).
    // They were created later, so the back-to-front cleanup loop destroys them first.
    auto children = window->children;
    for (auto child : children)
        windowing::close_window(child);
    write(ctx->wake_pipe[1], "x", 1);
    return true;
}

void windowing::close_app(RawApp *app) {
    TRACY_ZONE;
    std::lock_guard lock(registry_mutex);
    if (auto ctx = find_context(app)) {
        ctx->running = false;
        shutdown(wl_display_get_fd(ctx->display), SHUT_RDWR);
        write(ctx->wake_pipe[1], "x", 1);
    }
}

void RawApp::update_monitor_information() {
    TRACY_ZONE;
    auto ctx = find_context(this);
    if (!ctx) return;
    monitor_names.clear();
    
    for (auto o : ctx->outputs) {
        monitor_names.push_back({o->id, o->name, o->physical_width, o->physical_height});
    }
}

void RawApp::print_monitors() {
    ;
}

// returns file descriptor takes the function that will be called after ms time
void windowing::run_on_app(RawApp *app, std::function<void()> function) {
    TRACY_ZONE;
    std::lock_guard registry_lock(registry_mutex);
    if (!app || !function)
        return;
    auto ctx = find_context(app);
    if (!ctx)
        return;
    std::lock_guard<std::mutex> lock(ctx->functions_mut);
    ctx->functions_to_call.push_back(std::move(function));
    ctx->have_functions_to_execute = true;
    write(ctx->wake_pipe[1], "x", 1);
}

int windowing::timer(RawApp *app, int ms, std::function<void(void *data)> actual_function, void *data) {
    TRACY_ZONE;
    std::lock_guard lock(registry_mutex);
    if (!app)
        return -1;
    auto ctx = find_context(app);
    if (!ctx)
        return -1;
    PolledFunction pf;
    pf.fd = create_timerfd_ms(ms);
    pf.data = data;
    pf.func = [ctx, actual_function](PolledFunction f) {
        if (!ctx->unwatch_fd(f.fd))
            return;
        close(f.fd);
        if (actual_function)
            actual_function(f.data);
    };
    ctx->watch_fd(pf);
    write(ctx->wake_pipe[1], "x", 1);
    return pf.fd;
}

// updates the file descriptor to pop in ms amount of time
void windowing::timer_update(int fd, int ms) {
    if (fd == -1)
        return;
    timerfd_update(fd, ms);
}

void windowing::timer_stop(RawApp *app, int fd) {
    TRACY_ZONE;
    std::lock_guard lock(registry_mutex);
   if (fd == -1)
        return;
   if (!app)
        return;
    auto ctx = find_context(app);
    if (!ctx)
        return;
    if (ctx->unwatch_fd(fd))
        close(fd);
}
