/*
 *  The hyprland isolation file.
 *
 *  This file is the sole place where we anything hyprland specific is allowed to be included.
 *
 *  The purpose is to minimize our interaction surface so that our program stays as functional as possible on new updates, and we only need to fix up this file for new versions. 
 */

#define STB_IMAGE_IMPLEMENTATION
#include "dock/dock.h"
#include "tracy_helper.h"
#include "silk_waves.h"
#include "simple_dbus.h"
#include "stb_image.h"
#include <webp/decode.h>

#include <any>
#include <array>
#include <climits>
#include <iomanip>
#include <locale>
#include <sstream>
#include <unordered_set>
#define private public
#define protected public
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/desktop/view/window/WindowPresentation.hpp>
#include <hyprland/src/desktop/view/window/WindowGroupMembership.hpp>
#include <hyprland/src/desktop/view/window/WindowEffectsController.hpp>
#include <hyprland/src/desktop/view/window/X11Backend.hpp>
#include <hyprland/src/xwayland/XSurface.hpp>
#include <hyprland/src/workspace/HLWorkspace.hpp>
#include <hyprland/src/workspace/RegularWorkspace.hpp>
#include <hyprland/src/workspace/AbstractWorkspace.hpp>
#include <hyprland/src/desktop/state/FocusState.hpp>
#include <hyprland/src/desktop/state/ViewHitTester.hpp>
#include <hyprland/src/desktop/state/WindowFadeout.hpp>
#include <hyprland/src/desktop/view/types/GeometricMovableAnimated.hpp>
#include <hyprutils/animation/AnimatedVariable.hpp>
#include <hyprutils/utils/ScopeGuard.hpp>
#undef private
#undef protected

#include <hyprland/src/keybinds/Manager.hpp>
#include <hyprland/src/keybinds/Resolver.hpp>
#include <hyprland/src/ipc/s2/S2.hpp>

#include <cstring>
#include "hypriso.h"
#include "shortcuts.h"
#include "settings.h"
#include "overview.h"
#include "screenshot.h"
#include "show_desktop.h"
#include "drag_workspace_switcher.h"
//#include "heart.h"
//#include "dock/dock.h"
//#include "container.h"
//#include "first.h"
#include <pango/pangocairo.h>
#include <pango/pango-layout.h>
#include <pango/pango-types.h>

#include <hyprland/src/helpers/math/Math.hpp>
#include <hyprland/src/helpers/CMType.hpp>
#include <hyprland/src/helpers/TransferFunction.hpp>
#include <hyprland/src/SharedDefs.hpp>
#include <hyprland/src/config/shared/Types.hpp>
#include <hyprland/src/config/values/types/ColorValue.hpp>
#include <hyprland/src/config/values/types/FloatValue.hpp>
#include <hyprland/src/config/values/types/IntValue.hpp>
#include <cstdint>
//#include <hyprland/src/SharedDefs.hpp>
#include <hyprland/src/devices/IKeyboard.hpp>
#include <hyprland/src/config/shared/actions/ConfigActions.hpp>
//#include <hyprland/src/debug/HyprDebugOverlay.hpp>
// #include <hyprland/src/debug/HyprNotificationOverlay.hpp>
// #include <hyprland/src/hyprerror/HyprError.hpp>
// #include <hyprland/src/config/shared/actions/ConfigActions.cpp>
#include <hyprland/src/config/shared/parserUtils/ParserUtils.hpp>
#include <hyprutils/memory/SharedPtr.hpp>

#define private public
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/decorations/DecorationPositioner.hpp>
#undef private

//#include "xdg-decoration-unstable-v1.hpp"
// extern "C" {
// #include "client/xdg-shell-client-protocol.h"
// }
#include <hyprland/src/state/MonitorQueryCore.hpp>
#include <hyprland/src/state/MonitorState.hpp>

#include <hyprland/src/desktop/state/GlobalWindowController.hpp>
#include <hyprland/src/desktop/state/WindowState.hpp>
#include <hyprland/src/desktop/state/ViewHitTester.hpp>

#include <hyprland/src/render/Shader.hpp>

#include <GLES3/gl32.h>
#include <cairo.h>
#include <fstream>
#include <glib.h>
#include <hyprutils/math/Box.hpp>
#include <hyprutils/math/Misc.hpp>
#include <hyprutils/string/ConstVarList.hpp>
#include <iostream>
#include <bits/types/idtype_t.h>
#include <cmath>
#include <cstring>
#include <cerrno>
#include <drm_fourcc.h>
#include <fcntl.h>
#include <glib-object.h>
#include <hyprland/src/desktop/view/Popup.hpp>
#include <hyprland/src/desktop/view/WLSurface.hpp>
#include <hyprland/src/protocols/core/Compositor.hpp>
#include <hyprland/src/protocols/core/Subcompositor.hpp>
#include <hyprland/src/desktop/view/Subsurface.hpp>
#define private public
#include <hyprland/src/protocols/CTMControl.hpp>
#undef private
#include <hyprland/src/managers/SeatManager.hpp>
#include <hyprland/src/animation/AnimationManager.hpp>
// #include <hyprland/src/managers/animation/DesktopAnimationManager.hpp>





#include <hyprland/src/animation/WorkspaceAnimationController.hpp>

#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/managers/fullscreen/FullscreenController.hpp>
#include <hyprland/src/state/WorkspaceState.hpp>
#include <hyprland/src/state/workspace/State.hpp>
#include <hyprland/src/state/workspace/Resolver.hpp>

#include <unordered_map>
#include <wlr-layer-shell-unstable-v1.hpp>

#include <wayland-server-core.h>
#include <wayland-server-protocol.h>
#include <wlr-layer-shell-unstable-v1.hpp>
#include <xcb/xproto.h>
#include <xkbcommon/xkbcommon.h>
#include <filesystem>
#include <poll.h>
#include <sys/inotify.h>
#include <unistd.h>

#ifdef TRACY_ENABLE
#include "tracy/Tracy.hpp"
#endif

#include <cassert>
#include <hyprland/src/helpers/time/Time.hpp>

#include <algorithm>
#include <limits>
#include <mutex>
#include <vector>
#include <memory>
#include <hyprutils/math/Vector2D.hpp>
#include <librsvg/rsvg.h>


#include <hyprland/src/helpers/Color.hpp>
#include <kde-server-decoration.hpp>
//#include <hyprland/protocols/kde-server-decoration.hpp>
//#include <hyprland/protocols/wlr-layer-shell-unstable-v1.hpp>

#include <hyprland/src/desktop/state/FadingOutState.hpp>
#include <hyprland/src/render/scene/SceneSelection.hpp>
#include <hyprland/src/render/scene/MonitorScene.hpp>
#include <hyprland/src/render/SceneResources.hpp>
#include <hyprland/src/output/OutputCommitCoordinator.hpp>
#include <hyprland/src/render/WindowRenderPresentation.hpp>
#include <hyprland/src/render/pass/BackdropScopePassElement.hpp>
#include <hyprland/src/render/pass/TransformedWindowPassElement.hpp>
#include <hyprland/src/render/pass/ShadowPassElement.hpp>
#include <hyprland/src/render/pass/RendererHintsPassElement.hpp>
//#include <hyprland/src/desktop/LayerSurface.hpp>
#include <hyprland/src/desktop/view/LayerSurface.hpp>
#include <hyprland/src/protocols/PointerConstraints.hpp>
#include <hyprland/src/protocols/RelativePointer.hpp>
#include <hyprland/src/protocols/SessionLock.hpp>
#include <hyprland/src/protocols/LayerShell.hpp>
#include <hyprland/src/protocols/OutputManagement.hpp>
#include <hyprland/src/config/values/ConfigValues.hpp>
#include <hyprland/src/config/supplementary/jeremy/Jeremy.hpp>

#define private public
#include <hyprland/src/protocols/core/DataDevice.hpp>
#include <hyprland/src/protocols/ColorManagement.hpp>
#include <hyprland/src/managers/XWaylandManager.hpp>
#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/config/ConfigManager.hpp>
#include <hyprland/src/render/pass/SurfacePassElement.hpp>
#include <hyprland/src/render/decorations/CHyprDropShadowDecoration.hpp>
#include <hyprland/src/render/decorations/CHyprBorderDecoration.hpp>
#include <hyprland/src/render/decorations/CHyprInnerGlowDecoration.hpp>
#include <hyprland/src/protocols/ServerDecorationKDE.hpp>
#include <hyprland/src/protocols/XDGDecoration.hpp>
#include <hyprland/src/protocols/XDGShell.hpp>
#define protected public
#include <hyprland/src/render/Renderer.hpp>
#undef protected
//#include <hyprland/src/managers/KeybindManager.hpp>

#include <hyprland/src/managers/input/InputManager.hpp>
#include <hyprland/src/xwayland/XWM.hpp>
#include <hyprland/src/render/OpenGL.hpp>
//#include <hyprland/src/desktop/view/Window.hpp>
#include <hyprland/src/layout/LayoutManager.hpp>
#include <hyprland/src/layout/target/WindowTarget.hpp>
#include <hyprland/src/layout/space/Space.hpp>
#include <hyprland/src/errorOverlay/Overlay.hpp>
#include <hyprland/src/notification/NotificationOverlay.hpp>
#include <hyprland/src/debug/Overlay.hpp>
#include <hyprland/src/config/shared/animation/AnimationTree.hpp>
#include <hyprland/src/output/MonitorResources.hpp>
#undef private

#include <hyprland/src/layout/algorithm/Algorithm.hpp>
#include <hyprland/src/i18n/Engine.hpp>

#include <hyprland/src/managers/eventLoop/EventLoopManager.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/managers/input/trackpad/GestureTypes.hpp>
#include <hyprland/src/managers/input/trackpad/TrackpadGestures.hpp>

#include <hyprland/src/xwayland/XWayland.hpp>
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/plugins/PluginSystem.hpp>
#include <hyprland/src/devices/IPointer.hpp>
#include <hyprland/src/render/pass/TexPassElement.hpp>
#include <hyprland/src/render/pass/RectPassElement.hpp>
#include <hyprland/src/render/pass/BorderPassElement.hpp>
//#include <hyprland/src/managers/HookSystemManager.hpp>
#include <hyprland/src/pointer/PointerManager.hpp>
#include <hyprland/src/pointer/cursor/CursorManager.hpp>
#include <hyprland/src/pointer/cursor/CursorShapeOverrideController.hpp>
#include <hyprland/src/render/decorations/DecorationPositioner.hpp>
#include <hyprland/src/render/decorations/IHyprWindowDecoration.hpp>
#include <hyprland/src/render/Framebuffer.hpp>

#include <hyprutils/utils/ScopeGuard.hpp>

#include <hyprlang.hpp>
#include <xcb/xcb_ewmh.h>

#define MYLAR_WINDOW_DECORATIONS(w) ((w)->presentation().decorations())

static inline bool mw_is_floating(const PHLWINDOW& w) {
    if (!w)
        return false;
    return w->isFloating();
}

static inline bool mw_is_mapped(const PHLWINDOW& w) {
    if (!w)
        return false;
    return w->mapped();
}

static inline bool mw_is_x11(const PHLWINDOW& w) {
    if (!w)
        return false;
    return w->backend().isX11();
}

static inline bool mw_backend_valid(const PHLWINDOW& w) {
    if (!w)
        return false;
    return w->backend().valid();
}

static inline SP<CWLSurfaceResource> mw_window_surface(const PHLWINDOW& w) {
    if (!w)
        return nullptr;
    return w->resource();
}

static inline uint64_t mw_client_id(const PHLWINDOW& w) {
    if (!w)
        return 0;
    return w->backend().clientID().id;
}

static inline bool mw_override_redirect(const PHLWINDOW& w) {
    if (!w)
        return false;
    return w->backend().traits().overrideRedirect;
}

static inline bool mw_wants_focus(const PHLWINDOW& w) {
    if (!w)
        return true;
    return w->backend().traits().wantsFocus;
}

static inline bool mw_has_modal_child(const PHLWINDOW& w) {
    if (!w)
        return false;
    return w->backend().traits().hasModalChild;
}

static inline bool mw_suggests_no_border(const PHLWINDOW& w) {
    if (!w)
        return false;
    return w->backend().traits().suggestsNoBorder;
}

static inline CBox mw_xdg_geometry(const PHLWINDOW& w) {
    if (!w)
        return {};
    return w->backend().geometry().box;
}

static inline bool mw_shouldnt_focus(const PHLWINDOW& w) {
    if (!w)
        return false;
    return w->shouldntFocus();
}

static inline bool mw_pinned(const PHLWINDOW& w) {
    if (!w)
        return false;
    return sc<bool>(w->m_state & Desktop::View::WINDOW_STATE_PINNED);
}

static inline void mw_set_pinned(const PHLWINDOW& w, bool pinned) {
    TRACY_ZONE;
    if (!w)
        return;
    if (pinned)
        w->m_state |= Desktop::View::WINDOW_STATE_PINNED;
    else
        w->m_state &= ~Desktop::View::WINDOW_STATE_PINNED;
}

static inline bool mw_urgent(const PHLWINDOW& w) {
    if (!w)
        return false;
    return sc<bool>(w->m_hints & Desktop::View::WINDOW_HINT_URGENT);
}

static inline void mw_set_urgent(const PHLWINDOW& w, bool urgent) {
    TRACY_ZONE;
    if (!w)
        return;
    if (urgent)
        w->m_hints |= Desktop::View::WINDOW_HINT_URGENT;
    else
        w->m_hints &= ~Desktop::View::WINDOW_HINT_URGENT;
}

static inline float mw_alpha_value(const PHLWINDOW& w, Desktop::View::eWindowAlpha type) {
    if (!w)
        return 0.f;
    return w->presentation().alphaValue(type);
}

static inline float mw_alpha_total(const PHLWINDOW& w) {
    if (!w)
        return 0.f;
    return w->presentation().alphaTotal();
}

static inline float mw_rounding(const PHLWINDOW& w) {
    if (!w)
        return 0.f;
    return w->presentation().rounding();
}

static inline float mw_rounding_power(const PHLWINDOW& w) {
    if (!w)
        return 2.f;
    return w->presentation().roundingPower();
}

static inline bool mw_opaque(const PHLWINDOW& w) {
    if (!w)
        return true;
    return w->presentation().opaque();
}

static inline Vector2D mw_floating_offset(const PHLWINDOW& w) {
    if (!w)
        return {};
    return w->presentation().floatingOffset();
}

static inline bool mw_moving_from_monitor(const PHLWINDOW& w) {
    if (!w)
        return false;
    return w->presentation().movingFromMonitor();
}

static inline void mw_refresh_values(const PHLWINDOW& w) {
    if (!w)
        return;
    w->presentation().refreshValues();
}

static inline void mw_update_decorations(const PHLWINDOW& w) {
    if (!w)
        return;
    w->presentation().updateDecorations();
}

static inline void mw_on_focus_anim_update(const PHLWINDOW& w) {
    if (!w)
        return;
    w->presentation().onFocusAnimUpdate();
}

static inline void mw_set_not_responding(const PHLWINDOW& w, bool notResponding) {
    if (!w)
        return;
    w->presentation().setNotResponding(notResponding);
}

static inline SP<CXDGSurfaceResource> mw_wayland_resource(const PHLWINDOW& w) {
    TRACY_ZONE;
    if (!w)
        return {};

    const auto RESOURCE = w->resource();
    if (!RESOURCE || !RESOURCE->m_role || RESOURCE->m_role->role() != SURFACE_ROLE_XDG_SHELL)
        return {};

    return sc<CXDGSurfaceRole*>(RESOURCE->m_role.get())->m_xdgSurface.lock();
}

static inline SP<Layout::ITarget> mw_window_target(const PHLWINDOW& w) {
    if (!w)
        return nullptr;
    return w->windowTarget();
}

static inline SP<Desktop::View::CGroup> mw_window_group(const PHLWINDOW& w) {
    if (!w)
        return nullptr;
    return w->grouping().group();
}

static inline const std::string& mw_appid(const PHLWINDOW& w) {
    TRACY_ZONE;
    static const std::string EMPTY;
    if (!w)
        return EMPTY;
    return w->metadata().appID();
}

static inline const std::string& mw_title(const PHLWINDOW& w) {
    TRACY_ZONE;
    static const std::string EMPTY;
    if (!w)
        return EMPTY;
    return w->metadata().title();
}

static inline pid_t mw_pid(const PHLWINDOW& w) {
    if (!w)
        return -1;
    return w->backend().pid();
}

static inline PHLWINDOW mw_parent(const PHLWINDOW& w) {
    if (!w)
        return nullptr;
    return w->backend().parent();
}

static inline bool mw_has_active_transformers(const PHLWINDOW& w) {
    if (!w)
        return false;
    return w->effects().hasActiveTransformers();
}

static inline bool mw_popup_visible(const WP<Desktop::View::CPopup>& popup) {
    if (!popup)
        return false;
    return popup->mapped();
}

static inline SP<Desktop::View::CPopup> mw_popup_head(const PHLWINDOW& w) {
    if (!w)
        return nullptr;
    return w->popupHead();
}

static bool x11_skip_blur(const PHLWINDOW& w);

static inline bool mw_window_should_blur(const PHLWINDOW& w) {
    if (!w)
        return false;
    return w->shouldBlur() && !x11_skip_blur(w);
}

static inline bool mw_popup_should_blur(const PHLWINDOW& w) {
    TRACY_ZONE;
    if (!w)
        return false;
    const auto HEAD = mw_popup_head(w);
    return HEAD && HEAD->shouldBlur();
}

// Workspaces are identified by a variant. Mylar only
// needs a stable, sortable integer, so named/special spaces get a lazily
// assigned negative id the same way Hyprland used to number them.
static inline int mw_workspace_raw_id(const PHLWORKSPACE& workspace) {
    TRACY_ZONE;
    if (!workspace)
        return -1;

    if (const auto NUMBERED = workspace->numberedID())
        return sc<int>(*NUMBERED);

    static std::unordered_map<std::string, int> SPECIAL_IDS;
    static int                                  NEXT_SPECIAL_ID = -1337;

    const auto& ADDRESS = workspace->addressableName();
    const auto  IT      = SPECIAL_IDS.find(ADDRESS);
    if (IT != SPECIAL_IDS.end())
        return IT->second;

    const int ID = NEXT_SPECIAL_ID--;
    SPECIAL_IDS.emplace(ADDRESS, ID);
    return ID;
}

static inline bool mw_workspace_is_special(const PHLWORKSPACE& workspace) {
    if (!workspace)
        return false;
    return workspace->type() == Workspace::eWorkspaceType::SPECIAL;
}

static inline Workspace::CRegularWorkspace* mw_regular_workspace(const PHLWORKSPACE& workspace) {
    if (!workspace)
        return nullptr;
    return dynamic_cast<Workspace::CRegularWorkspace*>(workspace.get());
}

static inline bool mw_workspace_is_persistent(const PHLWORKSPACE& workspace) {
    const auto REGULAR = mw_regular_workspace(workspace);
    return REGULAR && REGULAR->isPersistent();
}

static inline void mw_set_workspace_persistent(const PHLWORKSPACE& workspace, bool persistent) {
    const auto REGULAR = mw_regular_workspace(workspace);
    if (REGULAR)
        REGULAR->setPersistent(persistent);
}

static inline PHLWORKSPACE mw_find_workspace_by_raw_id(int id) {
    TRACY_ZONE;
    for (const auto& ws : State::workspaceState()->workspaces()) {
        const auto SPACE = ws.lock();
        if (SPACE && mw_workspace_raw_id(SPACE) == id)
            return SPACE;
    }
    return nullptr;
}

static inline std::string mw_workspace_config_name(const PHLWORKSPACE& workspace) {
    TRACY_ZONE;
    if (!workspace)
        return "";

    if (const auto NUMBERED = workspace->numberedID())
        return std::to_string(*NUMBERED);

    if (workspace->type() == Workspace::eWorkspaceType::SPECIAL)
        return workspace->displayName();

    return std::format("name:{}", workspace->displayName());
}
#define MYLAR_EXCLUSIVE_LSES g_pInputManager->m_exclusiveKeyboardLSes

static void check_touchpads_changed();
using MylarModifierMask = uint32_t;
static inline MylarModifierMask mw_modmask_from_string(const std::string& value) {
    return sc<uint32_t>(Keybinds::modMaskFromString(value));
}

static inline void mw_post_event(const std::string& event, const std::string& data) {
    IPC::Socket2::sock()->postEvent({.event = event, .data = data});
}

#ifdef AS_SHARED_OBJECT
struct Globals {
    void *api = nullptr;
};

static Globals *globals = new Globals;
#else
#include "first.h"
#endif

template<typename F>
struct privDefer {
    F f;
    
    privDefer(F f) : f(f) {}
    
    ~privDefer() { f(); }
};

template<typename F>
privDefer<F> defer_func(F f) {
    return privDefer<F>(f);
}

#define DEFER_1(x, y) x##y
#define DEFER_2(x, y) DEFER_1(x, y)
#define DEFER_3(x)    DEFER_2(x, __COUNTER__)
#define defer(code)   auto DEFER_3(_defer_) = defer_func([&](){code;})


HyprIso *hypriso = new HyprIso;

static int unique_id = 0;

static bool next_check = false;
static int native_tiled_drag_id = -1;
static bool native_tiled_drag_released = false;
static bool capturing_workspace = false;
static std::string previously_seen_instance_signature = "";
static xcb_ewmh_connection_t ewmh;
ConfigSettings *set = new ConfigSettings;

std::vector<SleptWindow> slept_windows;

static int deco_offset_x = 0;
static int deco_offset_y = 0;
static bool capturing_window_decos = false;
static bool capturing_wallpaper_background = false;

void* pRenderWindow = nullptr;
void* pRenderLayer = nullptr;
void* pRenderMonitor = nullptr;
void* pRenderWorkspace = nullptr;
typedef void (*tRenderWindow)(void *, PHLWINDOW, PHLMONITOR, const Time::steady_tp&, bool decorate, Render::eRenderPassMode, bool ignorePosition, bool standalone);
typedef void (*tRenderMonitor)(void *, PHLMONITOR pMonitor, bool commit);
typedef void (*tRenderWorkspace)(void *, PHLMONITOR, PHLWORKSPACE, const Time::steady_tp &, const CBox &geom);
typedef void (*tRenderWorkspaceWindows)(void *, PHLMONITOR, PHLWORKSPACE, const Time::steady_tp &);
typedef void (*tRenderWorkspaceWindowsFullscreen)(void *, PHLMONITOR, PHLWORKSPACE, const Time::steady_tp &);

typedef enum
{
    OB_CLIENT_TYPE_DESKTOP, /*!< A desktop (bottom-most window) */
    OB_CLIENT_TYPE_DOCK,    /*!< A dock bar/panel window */
    OB_CLIENT_TYPE_TOOLBAR, /*!< A toolbar window, pulled off an app */
    OB_CLIENT_TYPE_MENU,    /*!< An unpinned menu from an app */
    OB_CLIENT_TYPE_UTILITY, /*!< A small utility window such as a palette */
    OB_CLIENT_TYPE_SPLASH,  /*!< A splash screen window */
    OB_CLIENT_TYPE_DIALOG,  /*!< A dialog window */
    OB_CLIENT_TYPE_NORMAL   /*!< A normal application window */
} ObClientType;

typedef struct _ObMwmHints ObMwmHints;

/*! The MWM Hints as retrieved from the window property
  This structure only contains 3 elements, even though the Motif 2.0
  structure contains 5. We only use the first 3, so that is all gets
  defined.
*/
struct _ObMwmHints
{
    /*! A bitmask of ObMwmFlags values */
    guint flags;
    /*! A bitmask of ObMwmFunctions values */
    guint functions;
    /*! A bitmask of ObMwmDecorations values */
    guint decorations;
};

/*! The number of elements in the ObMwmHints struct */
#define OB_MWM_ELEMENTS 3

/*! Possible flags for MWM Hints (defined by Motif 2.0) */
typedef enum
{
    OB_MWM_FLAG_FUNCTIONS   = 1 << 0, /*!< The MMW Hints define funcs */
    OB_MWM_FLAG_DECORATIONS = 1 << 1  /*!< The MWM Hints define decor */
} ObMwmFlags;

/*! Possible functions for MWM Hints (defined by Motif 2.0) */
typedef enum
{
    OB_MWM_FUNC_ALL      = 1 << 0, /*!< All functions */
    OB_MWM_FUNC_RESIZE   = 1 << 1, /*!< Allow resizing */
    OB_MWM_FUNC_MOVE     = 1 << 2, /*!< Allow moving */
    OB_MWM_FUNC_ICONIFY  = 1 << 3, /*!< Allow to be iconfied */
    OB_MWM_FUNC_MAXIMIZE = 1 << 4  /*!< Allow to be maximized */
#if 0
    OM_MWM_FUNC_CLOSE    = 1 << 5  /*!< Allow to be closed */
#endif
} ObMwmFunctions;

/*! Possible decorations for MWM Hints (defined by Motif 2.0) */
typedef enum
{
    OB_MWM_DECOR_ALL      = 1 << 0, /*!< All decorations */
    OB_MWM_DECOR_BORDER   = 1 << 1, /*!< Show a border */
    OB_MWM_DECOR_HANDLE   = 1 << 2, /*!< Show a handle (bottom) */
    OB_MWM_DECOR_TITLE    = 1 << 3, /*!< Show a titlebar */
#if 0
    OB_MWM_DECOR_MENU     = 1 << 4, /*!< Show a menu */
#endif
    OB_MWM_DECOR_ICONIFY  = 1 << 5, /*!< Show an iconify button */
    OB_MWM_DECOR_MAXIMIZE = 1 << 6  /*!< Show a maximize button */
} ObMwmDecorations;

typedef enum {
    OB_FRAME_DECOR_TITLEBAR    = 1 << 0, /*!< Display a titlebar */
    OB_FRAME_DECOR_HANDLE      = 1 << 1, /*!< Display a handle (bottom) */
    OB_FRAME_DECOR_GRIPS       = 1 << 2, /*!< Display grips in the handle */
    OB_FRAME_DECOR_BORDER      = 1 << 3, /*!< Display a border */
    OB_FRAME_DECOR_ICON        = 1 << 4, /*!< Display the window's icon */
    OB_FRAME_DECOR_ICONIFY     = 1 << 5, /*!< Display an iconify button */
    OB_FRAME_DECOR_MAXIMIZE    = 1 << 6, /*!< Display a maximize button */
    /*! Display a button to toggle the window's placement on
      all desktops */
    OB_FRAME_DECOR_ALLDESKTOPS = 1 << 7,
    OB_FRAME_DECOR_SHADE       = 1 << 8, /*!< Display a shade button */
    OB_FRAME_DECOR_CLOSE       = 1 << 9  /*!< Display a close button */
} ObFrameDecorations;

/*! The things the user can do to the client window */
typedef enum
{
    OB_CLIENT_FUNC_RESIZE     = 1 << 0, /*!< Allow user resizing */
    OB_CLIENT_FUNC_MOVE       = 1 << 1, /*!< Allow user moving */
    OB_CLIENT_FUNC_ICONIFY    = 1 << 2, /*!< Allow to be iconified */
    OB_CLIENT_FUNC_MAXIMIZE   = 1 << 3, /*!< Allow to be maximized */
    OB_CLIENT_FUNC_SHADE      = 1 << 4, /*!< Allow to be shaded */
    OB_CLIENT_FUNC_FULLSCREEN = 1 << 5, /*!< Allow to be made fullscreen */
    OB_CLIENT_FUNC_CLOSE      = 1 << 6, /*!< Allow to be closed */
    OB_CLIENT_FUNC_ABOVE      = 1 << 7, /*!< Allow to be put in lower layer */
    OB_CLIENT_FUNC_BELOW      = 1 << 8, /*!< Allow to be put in higher layer */
    OB_CLIENT_FUNC_UNDECORATE = 1 << 9  /*!< Allow to be undecorated */
} ObFunctions;

struct GestureHolding {
    int fingerCount = 3;
    eTrackpadGestureDirection direction = TRACKPAD_GESTURE_DIR_HORIZONTAL;
    uint32_t modMask = 0;
    float deltaScale = 1.0f;
    bool disableInhibit = true;
    
    GestureHolding(int fingerCount, eTrackpadGestureDirection direction, uint32_t modMask, float deltaScale, bool disableInhibit) {
        this->fingerCount = fingerCount;
        this->direction = direction;
        this->modMask = modMask;
        this->deltaScale = deltaScale;
        this->disableInhibit = disableInhibit;
    };
};

static std::vector<GestureHolding> gestures_created;

struct Anim {
    float *value = nullptr;
    float start_value = 0.0f;
    float target = 0.0f;
    float delay = 0.0f;
    long start_time = 0;
    float time_ms = 0.0f;
    std::weak_ptr<bool> lifetime;
    std::function<void(bool)> on_completion = nullptr;
    std::function<float(float)> lerp_func = nullptr;
    bool spring = false;
    bool spring_finishes_on_time = false;
    SpringParams spring_params = {0.3, 0.8};
};

static std::vector<Anim *> anims;

static void remove_anim(Anim *anim) {
    TRACY_ZONE;
    for (int i = anims.size() - 1; i >= 0; i--) {
        if (anims[i] != anim)
            continue;

        anims.erase(anims.begin() + i);
        break;
    }
}

static void start_anim_timer(Anim *anim) {
    TRACY_ZONE;
    // TODO: this creates a later per animation which is dumb, they should all be combined into one that calls over a vec of anims
    later(1000.0f / 165.0f, [anim](Timer *t) {
        t->keep_running = true;

        if (!anim->lifetime.lock()) {
            remove_anim(anim);
            t->keep_running = false;
            const auto on_completion = anim->on_completion;
            delete anim;
            if (on_completion)
                on_completion(false);
            return;
        }

        const long  delta    = get_current_time_in_ms() - anim->start_time;
        const float delta_ms = sc<float>(delta);
        float       scalar   = 0.0f;

        if (anim->spring) {
            const auto state = springEvaluate(delta_ms / 1000.0, 0.0, 1.0, 0.0, anim->spring_params);
            scalar           = sc<float>(state.value);

            if (anim->spring_finishes_on_time)
                t->keep_running = delta_ms < anim->time_ms;
            else
                t->keep_running = std::abs(1.0 - state.value) > 0.001 || std::abs(state.velocity) > 0.001;

            if (anim->start_value == anim->target)
                t->keep_running = false;
        } else {
            scalar = delta_ms / anim->time_ms;
            if (scalar > 1.0f) {
                t->keep_running = false;
                scalar         = 1.0f;
            }
        }

        if (anim->lerp_func)
            scalar = anim->lerp_func(scalar);

        *anim->value = anim->start_value + (anim->target - anim->start_value) * scalar;
        if (t->keep_running)
            return;

        *anim->value = anim->target;
        remove_anim(anim);
        const auto on_completion = anim->on_completion;
        delete anim;
        if (on_completion)
            on_completion(true);
    });
}

// What an X11 window is and what the user may do with it; see x11_info().
struct SX11Info {
    ObClientType type = OB_CLIENT_TYPE_NORMAL;
    bool popup = false; // popup/dropdown menu, tooltip, notification, combo, dnd icon
    bool transient = false; // WM_TRANSIENT_FOR, or a type that implies it (dialog, menu, toolbar, utility)
    bool has_transient_for = false; // WM_TRANSIENT_FOR is set
    bool has_parent = false; // WM_TRANSIENT_FOR points at a window we know
    bool fixed_size = false;
    bool no_blur = false; // Wine WS_EX_LAYERED: per-pixel alpha that must show the desktop unblurred
    ObMwmHints mwm = {0, 0, 0};
    guint decorations = 0; // ObFrameDecorations
    guint functions = 0; // ObFunctions
};

struct HyprWindow {
    int id;  
    PHLWINDOW w;

    SurfacePassInfo pass_info;
    Vector2D snap_configure_goal;
    double snap_configure_error = INFINITY;
    

    bool was_workspace_visible = false;

    bool is_hidden = false; // used in show/hide desktop
    bool was_hidden = false; // used in show/hide desktop

    // CFramebuffer *fb = nullptr;
    SP<Render::IFramebuffer> fb = nullptr;
    Bounds w_bounds_raw; // 0 -> 1, percentage of fb taken up by the actual window used for drawing
    Bounds w_size; // 0 -> 1, percentage of fb taken up by the actual window used for drawing

    SP<Render::IFramebuffer> deco_fb = nullptr;
    Bounds captured_body; // Main surface within the decorated snapshot, in logical coordinates.
    Bounds w_deco_raw; // 0 -> 1, percentage of fb taken up by the actual window used for drawing
    Bounds w_decos_size; // 0 -> 1, percentage of fb taken up by the actual window used for drawing
    bool deco_dirty = true;
    bool thumb_dirty = true;
    bool min_dirty = true;
    Hyprutils::Signal::CHyprSignalListener commit_listener;
    Hyprutils::Signal::CHyprSignalListener resize_listener;

    // CFramebuffer *min_fb = nullptr;
    SP<Render::IFramebuffer> min_fb = nullptr;
    Bounds w_min_mon;
    Bounds w_min_raw;
    Bounds w_min_size;
    long unminize_start = 0;
    bool animate_to_dock = false;

    int cornermask = 0; // when rendering the surface, what corners should be rounded
    bool no_rounding = false;

    bool x11_info_valid = false;
    SX11Info x11_info;
    // Properties Hyprland doesn't track: read once, then kept current by hook_OnReadProp.
    bool x11_props_valid = false;
    ObMwmHints mwm = {0, 0, 0};
    uint32_t wine_exstyle = 0; // _WINE_HWND_EXSTYLE
};

static std::vector<HyprWindow *> hyprwindows;
static const SX11Info& x11_info(HyprWindow* hw);
void hook_x11_read_prop();
static void hook_snap_geometry();

struct HyprMonitor {
    int id;  
    PHLMONITOR m;
    bool callback_notified = false;
    long creation_time = get_current_time_in_ms();
    bool first = true;

    // CFramebuffer *wallfb = nullptr;
    SP<Render::IFramebuffer> wallfb = nullptr;
    Bounds wall_size; // 0 -> 1, percentage of fb taken up by the actual window used for drawing

    // CFramebuffer *monfb = nullptr;
    SP<Render::IFramebuffer> monfb = nullptr;
    Bounds mon_size; // 0 -> 1, percentage of fb taken up by the actual window used for drawing
    double smoothed_render_ms = 0.0;
};

static std::vector<HyprMonitor *> hyprmonitors;

// Similar to windows (docks, locksavers, and stuff like that)
struct HyprLayer {
    int id;  
    PHLLS l;
};

static std::vector<HyprLayer *> hyprlayers;

struct HyprWorkspaces {
    int id = -1;
    PHLWORKSPACEREF w;
    SP<Render::IFramebuffer> buffer = nullptr;

    bool is_tiling = false;
};

static std::vector<HyprWorkspaces *> hyprspaces;

static bool workspace_tiling_state(const std::string& workspace) {
    const auto saved = std::ranges::find(set->workspace_tiling, workspace, &SWorkspaceTiling::workspace);
    return saved == set->workspace_tiling.end() ? set->new_workspace_is_tiling : saved->is_tiling;
}

static void remember_workspace_tiling(const std::string& workspace, bool state) {
    TRACY_ZONE;
    const auto saved = std::ranges::find(set->workspace_tiling, workspace, &SWorkspaceTiling::workspace);
    if (saved == set->workspace_tiling.end())
        set->workspace_tiling.push_back({workspace, state,});
    else
        saved->is_tiling = state;
}

struct Texture {
    SP<Render::ITexture> texture;
    TextureInfo info;
};

static std::vector<Texture *> hyprtextures;

class AnyPass : public IPassElement {
public:
    struct AnyData {
        std::function<void(AnyPass*, Render::CRenderContext&)> draw = nullptr;
        bool liveBlur = false;
        std::optional<CBox> box = std::nullopt;
    };
    AnyData* m_data = nullptr;

    AnyPass(const AnyData& data) {
        m_data = new AnyData(data);
    }
    virtual ~AnyPass() {
        delete m_data;
    }

    std::vector<UP<IPassElement>> draw(Render::CRenderContext& ctx) override {
    TRACY_ZONE;
        if (m_data->draw) {
            m_data->draw(this, ctx);
        }
        return {};
    }

    bool needsLiveBlur(Render::CRenderContext& ctx) override {
        return m_data->liveBlur;
    }
    bool needsPrecomputeBlur(Render::CRenderContext& ctx) override {
        return false;
    }
    std::optional<CBox> boundingBox(Render::CRenderContext& ctx) override {
        if (!m_data->box || !ctx.m_data.pMonitor)
            return std::nullopt;
        return m_data->box->copy().scale(1.F / ctx.m_data.pMonitor->m_scale).round();
    }

    ePassElementType type() override {
        return EK_CUSTOM;
    };

    const char* passName() override {
        return "CAnyPassElement";
    }
};



static bool change_mask = true;
static int surface_mask = 0;

struct CornerMaskLocCacheEntry {
    GLuint program = 0;
    GLint loc = -1;
};
static CornerMaskLocCacheEntry g_cornerMaskLocCache[32];
static size_t g_cornerMaskLocCount = 0;
static void *g_cornerMaskLocShaders = nullptr;

// GL program names get recycled when Hyprland rebuilds its shaders. On plugin
// load the stock shaders (no cornerDisableMask, loc -1) are cached first; after
// our reload() recompiles them with corner_rounding.glsl the new programs often
// reuse the same names, so a stale -1 would keep the mask from ever being set.
static void invalidate_corner_mask_loc_cache() {
    g_cornerMaskLocCount = 0;
    g_cornerMaskLocShaders = nullptr;
}

static GLint get_corner_mask_uniform_loc(GLuint program) {
    void *shaders = Render::GL::g_pHyprOpenGL ? (void *) Render::GL::g_pHyprOpenGL->m_shaders.get() : nullptr;
    if (shaders != g_cornerMaskLocShaders) {
        g_cornerMaskLocCount = 0;
        g_cornerMaskLocShaders = shaders;
    }
    for (size_t i = 0; i < g_cornerMaskLocCount; ++i) {
        if (g_cornerMaskLocCache[i].program == program)
            return g_cornerMaskLocCache[i].loc;
    }
    GLint loc = glGetUniformLocation(program, "cornerDisableMask");
    if (g_cornerMaskLocCount < 32) {
        g_cornerMaskLocCache[g_cornerMaskLocCount++] = {program, loc};
    } else {
        g_cornerMaskLocCache[program & 31] = {program, loc};
    }
    return loc;
}

inline CFunctionHook* g_pOnUseShader = nullptr;
typedef WP<CShader> (*origUseShader)(Render::GL::CHyprOpenGLImpl *, WP<CShader> prog);
WP<CShader> hook_onUseShader(void* thisptr, WP<CShader> prog) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto shader = (*(origUseShader)g_pOnUseShader->m_original)((Render::GL::CHyprOpenGLImpl *) thisptr, prog);
    if (change_mask && shader && shader->program() != 0) {
        GLint loc = get_corner_mask_uniform_loc(shader->program());
        if (loc != -1) {
            glUniform1i(loc, surface_mask);
        }
    }
    return shader;
}

void set_rounding(int mask) {
    TRACY_ZONE;
    //change_mask = true;
    surface_mask = mask;
    return;
    //return; //possibly the slow bomb
    if (!Render::GL::g_pHyprOpenGL || !Render::GL::g_pHyprOpenGL->m_shaders) {
        return;
    }

    // todo set shader mask to 3, and then to 0 afterwards
    // {
    //     auto shader = Render::GL::g_pHyprOpenGL->useShader(Render::GL::g_pHyprOpenGL->m_shaders->frag[Render::SH_FRAG_QUAD]);
    //     GLint loc = glGetUniformLocation(shader->program(), "cornerDisableMask");
    //     glUniform1i(loc, mask);
    // }
    // {
    //     auto shader = Render::GL::g_pHyprOpenGL->useShader(Render::GL::g_pHyprOpenGL->m_shaders->frag[Render::SH_FRAG_SHADOW]);
    //     GLint loc = glGetUniformLocation(shader->program(), "cornerDisableMask");
    //     glUniform1i(loc, mask);
    // }
    // {
    //     auto shader = Render::GL::g_pHyprOpenGL->useShader(Render::GL::g_pHyprOpenGL->m_shaders->frag[Render::SH_FRAG_BORDER1]);
    //     GLint loc = glGetUniformLocation(shader->program(), "cornerDisableMask");
    //     glUniform1i(loc, mask);
    // }
    // {
    //     auto shader = Render::GL::g_pHyprOpenGL->useShader(Render::GL::g_pHyprOpenGL->m_shaders->frag[Render::SH_FRAG_EXT]);
    //     GLint loc = glGetUniformLocation(shader->program(), "cornerDisableMask");
    //     glUniform1i(loc, mask);
    // }
    // {
    //     auto shader = Render::GL::g_pHyprOpenGL->useShader(Render::GL::g_pHyprOpenGL->m_shaders->frag[Render::SH_FRAG_CM_BORDER1]);
    //     GLint loc = glGetUniformLocation(shader->program(), "cornerDisableMask");
    //     glUniform1i(loc, mask);
    // }
    // {
    //     auto shader = Render::GL::g_pHyprOpenGL->useShader(Render::GL::g_pHyprOpenGL->m_shaders->frag[Render::SH_FRAG_PASSTHRURGBA]);
    //     GLint loc = glGetUniformLocation(shader->program(), "cornerDisableMask");
    //     glUniform1i(loc, mask);
    // }
    // {
    //     auto shader = Render::GL::g_pHyprOpenGL->useShader(Render::GL::g_pHyprOpenGL->m_shaders->frag[Render::SH_FRAG_PASSTHRURGBA]);
    //     GLint loc = glGetUniformLocation(shader->program(), "cornerDisableMask");
    //     glUniform1i(loc, mask);
    // }
}

PHLWINDOW get_window_from_mouse() {
    const auto      MOUSECOORDS = g_pInputManager->getMouseCoordsInternal();
    const PHLWINDOW PWINDOW     = Desktop::viewState()->hitTest().windowAt(MOUSECOORDS, Desktop::View::RESERVED_EXTENTS | Desktop::View::INPUT_EXTENTS | Desktop::View::ALLOW_FLOATING);
    return PWINDOW;
}

void on_open_monitor(PHLMONITOR m);

// TODO: need to see how performance intensive this is
void HyprIso::overwrite_animation_speed(float speed) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
 
    //const std::string& nodeName, int enabled, float speed, const std::string& bezier, const std::string& style = ""
    Config::animationTree()->setConfigForNode("zoomFactor", true, speed, "quick", "");
}

int get_wid(PHLWINDOW w) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->w == w) {
            return hw->id;
        }
    }
    return -1;
}

static void change_float_state(PHLWINDOW PWINDOW, bool should_float) {
    TRACY_ZONE;
    if (!PWINDOW || mw_is_floating(PWINDOW) == should_float)
        return;
    const auto target = PWINDOW->layoutTarget();
    if (!target || !target->space())
        return;

    // remove drag status
    if (g_layoutManager->dragController()->target())
        g_layoutManager->endDragTarget();
        //CKeybindManager::changeMouseBindMode(MBIND_INVALID);

    // Preserve fullscreen state and emit the compositor's floating-mode event.
    g_layoutManager->changeFloatingMode(target);

    if (PWINDOW->m_workspace) {
        PWINDOW->m_workspace->updateWindows();
        PWINDOW->m_workspace->updateWindowData();
    }

    Desktop::globalWindowController()->updateAllWindowsDecorations();

    return;
}

bool HyprIso::requested_client_side_decorations(int cid) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id != cid)
            continue;
        auto w = hw->w;
        // Wayland clients announce their preference through either xdg-decoration or the
        // older KDE server-decoration protocol; only honored when the user opts in.
        if (set && set->respect_csd_requests && !mw_is_x11(w)) {
            if (PROTO::serverDecorationKDE) {
                auto surf = mw_window_surface(w);
                for (const auto &s : PROTO::serverDecorationKDE->m_decos) {
                    if (s && surf && s->m_surf == surf && s->m_mostRecentlyRequested == ORG_KDE_KWIN_SERVER_DECORATION_MODE_CLIENT)
                        return true;
                }
            }
            if (PROTO::xdgDecoration) {
                auto xdg = mw_wayland_resource(w);
                if (xdg && xdg->m_toplevel && xdg->m_toplevel->m_resource) {
                    auto it = PROTO::xdgDecoration->m_decorations.find(xdg->m_toplevel->m_resource->resource());
                    if (it != PROTO::xdgDecoration->m_decorations.end() && it->second &&
                        it->second->mostRecentlyRequested == ZXDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE)
                        return true;
                }
            }
        }

        // Openbox's rules: Motif hints with no title and no handle, or a type that never gets decor.
        if (mw_is_x11(w))
            return !(x11_info(hw).decorations & OB_FRAME_DECOR_TITLEBAR);
    }
    
    return false;
}

void on_open_window(PHLWINDOW w) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->w == w)
            return;
    }
    // The system tray's hidden XEmbed containers (see systray.cpp) are not windows to manage.
    if (mw_is_x11(w) && mw_appid(w) == "mylar-xembed-tray")
        return;
    for (auto m : State::monitorState()->monitors()) {
        on_open_monitor(m);
    }
    if (!mw_is_x11(w) && mw_backend_valid(w)) {
        if (auto surface = mw_wayland_resource(w)) {
            if (auto toplevel = surface->m_toplevel.lock()) {
                auto resource = toplevel->m_resource;
                if (resource) {
                    resource->setMove([](CXdgToplevel* t, wl_resource*, uint32_t) {
                        if (!hypriso->on_drag_start_requested)
                            return;
                        // Resolve from the requesting toplevel, not the cursor: window hit-testing
                        // is suppressed while overlays like snap assist hold the render whitelist.
                        for (auto hw : hyprwindows) {
                            if (mw_is_x11(hw->w) || !mw_backend_valid(hw->w))
                                continue;
                            auto surf = mw_wayland_resource(hw->w);
                            if (!surf)
                                continue;
                            auto top = surf->m_toplevel.lock();
                            if (!top || top->m_resource.get() != t)
                                continue;
                            hypriso->on_drag_start_requested(hw->id);
                            return;
                        }
                    });
                    resource->setResize([](CXdgToplevel* t, wl_resource*, uint32_t, xdgToplevelResizeEdge e) {
                        for (auto w : Desktop::windowState()->windows()) {
                            if (!mw_is_x11(w) && mw_backend_valid(w)) {
                                if (auto surf = mw_wayland_resource(w)) {
                                    if (auto top = surf->m_toplevel.lock()) {
                                        auto resource = top->m_resource;
                                        if (resource.get() == t) {
                                            auto type = RESIZE_TYPE::NONE;
                                            if (e == XDG_TOPLEVEL_RESIZE_EDGE_NONE) {
                                                type = RESIZE_TYPE::NONE;
                                            } else if (e == XDG_TOPLEVEL_RESIZE_EDGE_TOP) {
                                                type = RESIZE_TYPE::TOP;
                                            } else if (e == XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM) {
                                                type = RESIZE_TYPE::BOTTOM;
                                            } else if (e == XDG_TOPLEVEL_RESIZE_EDGE_LEFT) {
                                                type = RESIZE_TYPE::LEFT;
                                            } else if (e == XDG_TOPLEVEL_RESIZE_EDGE_TOP_LEFT) {
                                                type = RESIZE_TYPE::TOP_LEFT;
                                            } else if (e == XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM_LEFT) {
                                                type = RESIZE_TYPE::BOTTOM_LEFT;
                                            } else if (e == XDG_TOPLEVEL_RESIZE_EDGE_RIGHT) {
                                                type = RESIZE_TYPE::RIGHT;
                                            } else if (e == XDG_TOPLEVEL_RESIZE_EDGE_TOP_RIGHT) {
                                                type = RESIZE_TYPE::TOP_RIGHT;
                                            } else if (e == XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM_RIGHT) {
                                                type = RESIZE_TYPE::BOTTOM_RIGHT;
                                            }
                                            int id = 0;
                                            for (auto hw : hyprwindows)
                                                if (hw->w == w)
                                                    id = hw->id;
                                            hypriso->on_resize_start_requested(id, type);
                                        }
                                    }
                                }
                            }
                        }
                    });
                }
            }
        }
    }

    auto hw = new HyprWindow;
    hw->id = unique_id++;
    hw->w = w;
    if (w) {
        if (w->wlSurface() && w->wlSurface()->resource()) {
            hw->commit_listener = w->wlSurface()->resource()->m_events.commit.listen([hw] {
                hw->deco_dirty = true;
                hw->thumb_dirty = true;
                hw->min_dirty = true;
            });
        }
        hw->resize_listener = w->m_events.resize.listen([hw] {
            hw->deco_dirty = true;
            hw->thumb_dirty = true;
            hw->min_dirty = true;
        });
    }
    hyprwindows.push_back(hw);
    hypriso->on_window_open(hw->id);
}

void schedule_prune_expired_popups();

void on_close_window(PHLWINDOW w) {
    TRACY_ZONE;
    schedule_prune_expired_popups();
    HyprWindow *hw = nullptr;
    int target_index = 0;
    for (int i = 0; i < (int) hyprwindows.size(); i++) {
        auto hr = hyprwindows[i];
        if (hr->w == w) {
            target_index = i;
            hw = hr;
        }
    }
    if (hw) {
        hypriso->on_window_closed(hw->id);
        delete hw;
        hyprwindows.erase(hyprwindows.begin() + target_index);
    }
}

void on_open_monitor(PHLMONITOR m) {
    TRACY_ZONE;
    for (auto mons : hyprmonitors) {
        if (mons->m == m) {
            if (!mons->callback_notified && hypriso->on_monitor_open) {
                hypriso->on_monitor_open(mons->id);
                mons->callback_notified = true;
                main_thread([]() {
                    hypriso->apply_workspace_settings();
                });
            }
            return;
        }
    }
    auto hm = new HyprMonitor;
    hm->id = unique_id++;
    hm->m = m;
    hyprmonitors.push_back(hm);
    if (hypriso->on_monitor_open) {
        hypriso->on_monitor_open(hm->id);
        hm->callback_notified = true;
    }
    main_thread([]() {
        hypriso->apply_workspace_settings();
    });
}

void on_close_monitor(PHLMONITOR m) {
    TRACY_ZONE;
    HyprMonitor *hm = nullptr;
    int target_index = 0;
    for (int i = 0; i < (int) hyprmonitors.size(); i++) {
        auto hr = hyprmonitors[i];
        if (hr->m == m) {
            target_index = i;
            hm = hr;
        }
    }
    if (hm) {
        hypriso->on_monitor_closed(hm->id);
        delete hm;
        hyprmonitors.erase(hyprmonitors.begin() + target_index);
        main_thread([]() {
            hypriso->apply_workspace_settings();
        });
    }
}
SurfacePassInfo HyprIso::pass_info(int cid) {
    TRACY_ZONE;
    for (auto h : hyprwindows) {
        if (h->id == cid) {
            return h->pass_info;
        }
    }
        
    return SurfacePassInfo();
}


Bounds tobounds(CBox box);

inline CFunctionHook* g_pOnSurfacePassDraw = nullptr;
typedef void (*origSurfacePassDraw)(Render::IElementRenderer*, Render::CRenderContext& ctx, WP<CSurfacePassElement> element, const CRegion& damage);
void hook_onSurfacePassDraw(void* thisptr, Render::CRenderContext& ctx, WP<CSurfacePassElement> element, const CRegion& damage) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
 
    auto  spe = (Render::IElementRenderer *) thisptr;

    auto window = element.get()->m_data.pWindow;
    int cornermask = 0;
    for (auto hw: hyprwindows) {
        if (hw->w == window) {
            cornermask = hw->cornermask;
            break;
        }
    }
    set_rounding(cornermask); // only top rounding
    (*(origSurfacePassDraw)g_pOnSurfacePassDraw->m_original)(spe, ctx, element, damage);
    set_rounding(0);
}

void fix_window_corner_rendering() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
 
    //return;
//void IElementRenderer::drawSurface(WP<CSurfacePassElement> element, const CRegion& damage) {
    static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "drawSurface");
    // TODO: check if m.address is same as set_rounding even though signature is SurfacePassElement
    for (auto m : METHODS) {
        if (m.signature.find("IElementRenderer") != std::string::npos) {
            g_pOnSurfacePassDraw = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_onSurfacePassDraw);
            g_pOnSurfacePassDraw->hook();
            return;
        }
    }
}


// Hyprland's "auto" scale only goes up from 1 (by PPI), so monitors under
// 1080p get 1.0 and everything is huge on them. For those, scale by
// shorter side / 1080 instead (the shorter side, so portrait monitors
// work too), laying the desktop out as if it were 1080 tall
// (720p -> 0.667). Hyprland then snaps it to a scale that divides the
// mode into whole logical pixels.
inline CFunctionHook* g_pOnDefaultScale = nullptr;
typedef float (*origDefaultScale)(void*);
float hook_onDefaultScale(void* thisptr) {
    TRACY_ZONE;
    const auto original = (*(origDefaultScale)g_pOnDefaultScale->m_original)(thisptr);
    const auto monitor  = (Monitor::CMonitor*)thisptr;
    // A nested session's output reports no physical size, so Hyprland's PPI
    // guess comes out infinite and picks 2x. Auto means 1x in a nested window.
    if (is_nested_output(monitor->m_name))
        return 1.0f;
    const double shorter = std::min(monitor->m_pixelSize.x, monitor->m_pixelSize.y);
    if (shorter <= 0 || shorter >= 1080)
        return original;
    return std::min<float>(original, shorter / 1080.0);
}

void hook_default_monitor_scale() {
    TRACY_ZONE;
    static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "getDefaultScale");
    for (auto m : METHODS) {
        if (m.demangled.find("CMonitor::getDefaultScale") != std::string::npos) {
            g_pOnDefaultScale = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_onDefaultScale);
            g_pOnDefaultScale->hook();
            return;
        }
    }
    notify("Couldn't hook the default monitor scale; monitors under 1080p will use 1.0");
}

static wl_event_source *source = nullptr;

void remove_request_listeners() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    
    for (auto& w : Desktop::windowState()->windows()) {
        if (!mw_is_x11(w) && mw_backend_valid(w)) {
            if (auto surface = mw_wayland_resource(w)) {
                if (auto toplevel = surface->m_toplevel.lock()) {
                    auto resource = toplevel->m_resource;
                    if (resource) {
                        resource->setMove(nullptr);
                        resource->setResize(nullptr);
                    }
                }
            }
        }
    }
}

inline CFunctionHook* g_pOnRMS = nullptr;
typedef Vector2D (*origOnRMS)(void*);
Vector2D hook_OnRMS(void* thisptr) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    //recheck_csd_for_all_wayland_windows();
    return Vector2D(4, 4);
    //return (*(origOnRMS)g_pOnRMS->m_original)(thisptr);
}

void overwrite_min() {
    return;
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    {
        static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "requestedMinSize");
        g_pOnRMS = HyprlandAPI::createFunctionHook(globals->api, METHODS[0].address, (void*)&hook_OnRMS);
        g_pOnRMS->hook();
    }
    
}

void recheck_csd_for_all_wayland_windows() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    // later(10, [](Timer *) {
    //     for (auto w : Desktop::windowState()->windows()) {
    //         if (mw_is_x11(w))
    //             continue;
    //
    //         bool remove_csd = false;
    //         for (const auto &s : NProtocols::serverDecorationKDE->m_decos) {
    //             if (w->m_xdgSurface && s->m_surf == w->m_xdgSurface->m_surface) {
    //                 if (s->m_mostRecentlyRequested == ORG_KDE_KWIN_SERVER_DECORATION_MODE_CLIENT) {
    //                     remove_csd = true;
    //                 }
    //             }
    //         }
    //
    //         for (const auto &[a, b] : NProtocols::xdgDecoration->m_decorations) {
    //             if (w->m_xdgSurface && w->m_xdgSurface->m_toplevel && w->m_xdgSurface->m_toplevel->m_resource) {
    //             // if (w->m_xdgSurface && w->m_xdgSurface->m_toplevel && w->m_xdgSurface->m_toplevel->m_resource && b->m_resource == w->m_xdgSurface->m_toplevel->m_resource) {
    //                 if (b->mostRecentlyRequested == ZXDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE) {
    //                     remove_csd = true;
    //                 }
    //             }
    //         }
    //
    //
    //         bool has_csd = false;
    //         for (auto& wd : MYLAR_WINDOW_DECORATIONS(w))
    //             if (wd->getDisplayName() == "MylarBar")
    //                 has_csd = true;
    //         if (has_csd && remove_csd) {
    //             for (auto hw : hyprwindows) {
    //                 if (hw->w == w) {
    //                     hypriso->on_window_closed(hw->id);
    //                 }
    //             }
    //         } else if (!has_csd && !remove_csd) {
    //             for (auto hw : hyprwindows) {
    //                 if (hw->w == w) {
    //                     hypriso->on_window_open(hw->id);
    //                 }
    //             }
    //         }
    //     }
    // });
}

// inline CFunctionHook* g_pOnKDECSD = nullptr;
// typedef uint32_t (*origOnKDECSD)(void*);
// uint32_t hook_OnKDECSD(void* thisptr) {
// #ifdef TRACY_ENABLE
//     ZoneScoped;
// #endif
//
//     auto ptr = (CServerDecorationKDE *) thisptr;
//     for (auto hw : hyprwindows) {
//         for (const auto &s : NProtocols::serverDecorationKDE->m_decos) {
//             if (hw->w->m_xdgSurface && s->m_surf == hw->w->m_xdgSurface->m_surface) {
//                 break;
//             }
//         }
//     }
//     //ptr->m_resource
//     //recheck_csd_for_all_wayland_windows();
//     //
//     return ORG_KDE_KWIN_SERVER_DECORATION_MANAGER_MODE_CLIENT;
// }
//
// inline CFunctionHook* g_pOnKDERequestCSD = nullptr;
// typedef uint32_t (*origOnKDERequestCSD)(void*, uint32_t mode);
// uint32_t hook_OnKDERequestCSD(void* thisptr, uint32_t mode) {
// #ifdef TRACY_ENABLE
//     ZoneScoped;
// #endif
//     //recheck_csd_for_all_wayland_windows();
//     for (auto hw : hyprwindows) {
//         for (const auto &s : NProtocols::serverDecorationKDE->m_decos) {
//             if (hw->w->m_xdgSurface && s->m_surf == hw->w->m_xdgSurface->m_surface) {
//                 break;
//             }
//         }
//     }
//
//     return ORG_KDE_KWIN_SERVER_DECORATION_MANAGER_MODE_CLIENT;
// }

// inline CFunctionHook* g_pOnKDEReleaseCSD = nullptr;
// typedef uint32_t (*origOnKDEReleaseCSD)(void*);
// uint32_t hook_OnKDEReleaseCSD(void* thisptr) {
// #ifdef TRACY_ENABLE
//     ZoneScoped;
// #endif
//
//     //recheck_csd_for_all_wayland_windows();
//     for (auto hw : hyprwindows) {
//         for (const auto &s : NProtocols::serverDecorationKDE->m_decos) {
//             if (hw->w->m_xdgSurface && s->m_surf == hw->w->m_xdgSurface->m_surface) {
//                 break;
//             }
//         }
//     }
//     return ORG_KDE_KWIN_SERVER_DECORATION_MANAGER_MODE_CLIENT;
// }
//
//
//
// inline CFunctionHook* g_pOnXDGCSD = nullptr;
// typedef zxdgToplevelDecorationV1Mode (*origOnXDGCSD)(void*);
// zxdgToplevelDecorationV1Mode hook_OnXDGCSD(void* thisptr) {
// #ifdef TRACY_ENABLE
//     ZoneScoped;
// #endif
//     recheck_csd_for_all_wayland_windows();
//     return (*(origOnXDGCSD)g_pOnXDGCSD->m_original)(thisptr);
// }
//
// void detect_csd_request_change() {
//     return;
// #ifdef TRACY_ENABLE
//     ZoneScoped;
// #endif
//     // hook xdg and kde csd request mode, then set timeout for 25 ms, 5 times which checks and updates csd for current windows based on most recent requests
//     {
//         static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "kdeDefaultModeCSD");
//         g_pOnKDECSD = HyprlandAPI::createFunctionHook(globals->api, METHODS[0].address, (void*)&hook_OnKDECSD);
//         g_pOnKDECSD->hook();
//     }
//     {
//         static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "kdeModeOnRequestCSD");
//         g_pOnKDERequestCSD = HyprlandAPI::createFunctionHook(globals->api, METHODS[0].address, (void*)&hook_OnKDERequestCSD);
//         g_pOnKDERequestCSD->hook();
//     }
//     {
//         static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "kdeModeOnReleaseCSD");
//         g_pOnKDEReleaseCSD = HyprlandAPI::createFunctionHook(globals->api, METHODS[0].address, (void*)&hook_OnKDEReleaseCSD);
//         g_pOnKDEReleaseCSD->hook();
//     }
//
//     /*{
//         static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "xdgDefaultModeCSD");
//         g_pOnXDGCSD = HyprlandAPI::createFunctionHook(globals->api, METHODS[0].address, (void*)&hook_OnXDGCSD);
//         g_pOnXDGCSD->hook();
//     }*/
//
//     // hook props change xwayland function, parse motifs, set or remove decorations as needed
//     {
//         static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "readProp");
//         g_pOnReadProp = HyprlandAPI::createFunctionHook(globals->api, METHODS[0].address, (void*)&hook_OnReadProp);
//         g_pOnReadProp->hook();
//     }
//
// }


#define _NET_WM_MOVERESIZE_SIZE_TOPLEFT     0
#define _NET_WM_MOVERESIZE_SIZE_TOP         1
#define _NET_WM_MOVERESIZE_SIZE_TOPRIGHT    2
#define _NET_WM_MOVERESIZE_SIZE_RIGHT       3
#define _NET_WM_MOVERESIZE_SIZE_BOTTOMRIGHT 4
#define _NET_WM_MOVERESIZE_SIZE_BOTTOM      5
#define _NET_WM_MOVERESIZE_SIZE_BOTTOMLEFT  6
#define _NET_WM_MOVERESIZE_SIZE_LEFT        7
#define _NET_WM_MOVERESIZE_MOVE             8  /* movement only */
#define _NET_WM_MOVERESIZE_SIZE_KEYBOARD    9  /* size via keyboard */
#define _NET_WM_MOVERESIZE_MOVE_KEYBOARD    10 /* move via keyboard */
#define _NET_WM_MOVERESIZE_CANCEL           11 /* cancel operation */

std::string get_atom_name(xcb_connection_t* conn, xcb_atom_t atom) {
    TRACY_ZONE;
    if (atom == XCB_ATOM_NONE)
        return "XCB_ATOM_NONE";

    xcb_get_atom_name_cookie_t cookie = xcb_get_atom_name(conn, atom);
    xcb_get_atom_name_reply_t* reply  = xcb_get_atom_name_reply(conn, cookie, nullptr);
    if (!reply)
        return "(failed to get atom)";

    std::string name(xcb_get_atom_name_name(reply), xcb_get_atom_name_name_length(reply));
    free(reply);
    return name;
}

PHLWINDOW winref_from_x11(xcb_window_t window) {
    TRACY_ZONE;
    for (auto w : Desktop::windowState()->windows()) {
        if (mw_backend_valid(w) && mw_is_x11(w) && mw_client_id(w) == window) {
            return w;
        }
    }
    return nullptr;
}

void resizing_start(RESIZE_TYPE type, PHLWINDOW w, Vector2D mouse) {
    TRACY_ZONE;
    if (hypriso->on_resize_start_requested) {
        for (auto hw : hyprwindows) {
            if (hw->w == w) {
                hypriso->on_resize_start_requested(hw->id, type);
                return;                
            }
        }
    }
}

inline CFunctionHook* g_pOnClientMessageHook = nullptr;
typedef void (*origOnClientMessage)(void*, xcb_client_message_event_t* e);
void hook_onClientMessage(void* thisptr, xcb_client_message_event_t* e) {
    TRACY_ZONE;
    (*(origOnClientMessage)g_pOnClientMessageHook->m_original)(thisptr, e);
    auto spe = (CXWM*)thisptr;

    xcb_connection_t* conn = spe->getConnection(); // calls the private getConnection()
    if (conn && e->type != HYPRATOMS["WM_PROTOCOLS"]) {
        //auto name = get_atom_name(conn, e->type);
        if (e->type == HYPRATOMS["_NET_WM_MOVERESIZE"]) {
            auto direction = e->data.data32[2];
            //n(f("move resize: {}", direction));
            if (auto w = winref_from_x11(e->window)) {
                auto mouse = g_pInputManager->getMouseCoordsInternal();
                if (direction == _NET_WM_MOVERESIZE_SIZE_TOPLEFT) {
                    resizing_start(RESIZE_TYPE::TOP_LEFT, w, mouse);
                } else if (direction == _NET_WM_MOVERESIZE_SIZE_TOP) {
                    resizing_start(RESIZE_TYPE::TOP, w, mouse);
                } else if (direction == _NET_WM_MOVERESIZE_SIZE_TOPRIGHT) {
                    resizing_start(RESIZE_TYPE::TOP_RIGHT, w, mouse);
                } else if (direction == _NET_WM_MOVERESIZE_SIZE_RIGHT) {
                    resizing_start(RESIZE_TYPE::RIGHT, w, mouse);
                } else if (direction == _NET_WM_MOVERESIZE_SIZE_BOTTOMRIGHT) {
                    resizing_start(RESIZE_TYPE::BOTTOM_RIGHT, w, mouse);
                } else if (direction == _NET_WM_MOVERESIZE_SIZE_BOTTOM) {
                    resizing_start(RESIZE_TYPE::BOTTOM, w, mouse);
                } else if (direction == _NET_WM_MOVERESIZE_SIZE_BOTTOMLEFT) {
                    resizing_start(RESIZE_TYPE::BOTTOM_LEFT, w, mouse);
                } else if (direction == _NET_WM_MOVERESIZE_SIZE_LEFT) {
                    resizing_start(RESIZE_TYPE::LEFT, w, mouse);
                } else if (direction == _NET_WM_MOVERESIZE_MOVE) {
                    if (hypriso->on_drag_start_requested) {
                        for (auto hw : hyprwindows) {
                            if (hw->w == w) {
                                hypriso->on_drag_start_requested(hw->id);
                                break;
                            }
                        }
                    }
                } else if (_NET_WM_MOVERESIZE_CANCEL) {
                    if (hypriso->on_drag_or_resize_cancel_requested) {
                        hypriso->on_drag_or_resize_cancel_requested();
                    }
                }
            }
        } 
/*
        else if (e->type == HYPRATOMS["WM_CHANGE_STATE"]) { // visibility change
            int type = e->data.data32[0];
            if (auto w = winref_from_x11(e->window)) {
                if (type == 3) { // iconify
                    hypriso->set_hidden(w, true);
                } else if (type == 1) { // show
                    hypriso->set_hidden(w, false);
                }
            }
        }
        */

        /*
		if (get_atom_name(conn, e->type) == "WM_PROTOCOLS") {
            xcb_atom_t protocol = e->data.data32[0]; // first element usually
            xcb_get_atom_name_cookie_t proto_cookie = xcb_get_atom_name(conn, protocol);
            xcb_get_atom_name_reply_t* proto_reply = xcb_get_atom_name_reply(conn, proto_cookie, nullptr);
            if (proto_reply) {
                int len = xcb_get_atom_name_name_length(proto_reply);
                char* name = xcb_get_atom_name_name(proto_reply);
                std::string proto_name(name, len);
                //n(f("Protocol: {}", proto_name));
                free(proto_reply);
            }
		}
		*/
    }
}

void detect_x11_move_resize_requests() {
    TRACY_ZONE;
    {
        static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "handleClientMessage");
        if (!METHODS.empty()) {
            g_pOnClientMessageHook = HyprlandAPI::createFunctionHook(globals->api, METHODS[0].address, (void*)&hook_onClientMessage);
            g_pOnClientMessageHook->hook();
        } else {
            notify("Couldn't hook handleClientMessage");
        }
    }
}

static void configHandleGradientDestroy(void** data) {
    // if (*data)
        // delete sc<CGradientValueData*>(*data);
}

void ourRenderMonitor(PHLMONITOR pMonitor, bool commit);

inline CFunctionHook* g_pRenderMonitorHook = nullptr;
typedef void (*origRenderMonitorFunc)(Render::IHyprRenderer *, PHLMONITOR pMonitor, bool commit);
void hook_RenderMonitor(void* thisptr, PHLMONITOR pMonitor, bool commit) {
    ourRenderMonitor(pMonitor, commit);
    //(*(origRenderMonitorFunc)g_pRenderMonitorHook->m_original)((Render::IHyprRenderer *)thisptr, pMonitor, commit);
}


inline CFunctionHook* g_pRenderWindowHook = nullptr;

typedef void (*origRenderWindowFunc)(Render::IHyprRenderer*, Render::CRenderContext& ctx, PHLWINDOW pWindow, PHLMONITOR pMonitor, const Render::SWindowRenderPresentation& presentation,
                                     const Time::steady_tp& time, bool decorate, Render::eRenderPassMode mode, bool ignorePosition, bool standalone);

void hook_RenderWindow(void* thisptr, Render::CRenderContext& ctx, PHLWINDOW pWindow, PHLMONITOR pMonitor, const Render::SWindowRenderPresentation& presentation, const Time::steady_tp& time,
                       bool decorate, Render::eRenderPassMode mode, bool ignorePosition, bool standalone) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    if (capturing_workspace && !standalone && drag_workspace_switcher::omit_from_workspace_snapshot(get_wid(pWindow)))
        return;
    // The system tray's XEmbed containers are moved on screen briefly to be clicked; never draw them.
    if (mw_is_x11(pWindow) && mw_appid(pWindow) == "mylar-xembed-tray")
        return;
    if (!hypriso->render_whitelist.empty() || hypriso->whitelist_on) {
        bool found = false;
        for (auto hw : hyprwindows) {
            if (hw->w == pWindow) {
                for (auto white : hypriso->render_whitelist) {
                    if (white == hw->id) {
                        found = true;
                        break;
                    }
                }
                break;
            }
        }
        if (!found && !g_pHyprRenderer->context().m_renderingSnapshot) {
            return;
        }
    }
    for (auto hw : hyprwindows) {
        if (hw->w == pWindow) {
            for (auto sw : slept_windows) {
                if (hw->id == sw.cid) {
                    return;
                }
            }
        }
    }

    if (!standalone && drag_workspace_switcher::replaces_window(get_wid(pWindow))) {
        if (mode != Render::RENDER_PASS_POPUP) {
            for (auto m : hyprmonitors) {
                if (m->m == pMonitor) {
                    drag_workspace_switcher::paint_drag(m->id, false);
                    break;
                }
            }
        }
        return;
    }

    int initial_value = 0;
    int initial_border_size = 0;
    bool set = false;

    auto current = get_current_time_in_ms();

    for (auto hw : hyprwindows) {
        if (hw->w == pWindow) {
            if (current - hw->unminize_start < minimize_anim_time && hw->animate_to_dock)
                return;
        }
        if (hw->w == pWindow && hw->no_rounding) {
            static auto PROUNDING = CConfigValue<Config::INTEGER>("decoration:rounding");
            initial_value = *PROUNDING;
            *PROUNDING.ptr() = 0;
            
            static auto PBORD = CConfigValue<Config::INTEGER>("general:border_size");
            initial_border_size = *PBORD;
            *PBORD.ptr() = 0;

            set = true;
        }
    }
    (*(origRenderWindowFunc)g_pRenderWindowHook->m_original)((Render::IHyprRenderer*)thisptr, ctx, pWindow, pMonitor, presentation, time, decorate, mode, ignorePosition, standalone);
    if (set) {
        static auto PBORD = CConfigValue<Config::INTEGER>("general:border_size");
        *PBORD.ptr() = initial_border_size;
        static auto PROUNDING = CConfigValue<Config::INTEGER>("decoration:rounding");
        *PROUNDING.ptr() = initial_value;
        //if (active_border) {
            //active_border = initial_active_border;
        //}
    }
}

inline CFunctionHook* g_pWindowRoundingHook = nullptr;
typedef float (*origWindowRoundingFunc)(Desktop::View::CWindow *);
float hook_WindowRounding(void* thisptr) {
#ifdef FORK_WARN
//float CWindow::rounding() {
    static_assert(false, "[Function Body] Make sure our `roundingPower` and Hyprland's are synced!");
#endif
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    float result = (*(origWindowRoundingFunc)g_pWindowRoundingHook->m_original)((Desktop::View::CWindow *)thisptr);
    return result;
}

inline CFunctionHook* g_pWindowRoundingPowerHook = nullptr;
typedef float (*origWindowRoundingPowerFunc)(Desktop::View::CWindow *);
float hook_WindowRoundingPower(void* thisptr) {
#ifdef FORK_WARN
//float CWindow::roundingPower() {
    static_assert(false, "[Function Body] Make sure our `roundingPower` and Hyprland's are synced!");
#endif
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    float result = (*(origWindowRoundingPowerFunc)g_pWindowRoundingPowerHook->m_original)((Desktop::View::CWindow *)thisptr);
    return result;
}

void hook_render_functions() {
    TRACY_ZONE;
    {
        static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "renderWindow");
        for (auto m : METHODS) {
            if (m.demangled.find("IHyprRenderer") != std::string::npos) {
                g_pRenderWindowHook = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_RenderWindow);
                g_pRenderWindowHook->hook();
                pRenderWindow = m.address;
            }
        }
    }
    {
        static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "renderLayer");
        pRenderLayer = METHODS[0].address;
    }
    {
        static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "renderWorkspace");
        pRenderWorkspace = METHODS[0].address;
    }
    {
        static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "renderMonitor");
        for (auto m : METHODS) {
            // findFunctionsByName() does a substring match, so "renderMonitor" also
            // returns renderMonitorBackground(), which has a different signature.
            if (m.demangled.find("IHyprRenderer::renderMonitor(") != std::string::npos) {
                g_pRenderMonitorHook = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_RenderMonitor);
                g_pRenderMonitorHook->hook();
                pRenderMonitor = m.address;
            }
        }
    }
    
}

// inline CFunctionHook* g_pOnCircleNextHook = nullptr;
// typedef bool (*origOnCircleNextFunc)(void*, const IPointer::SButtonEvent&);
// SDispatchResult hook_onCircleNext(void* thisptr, std::string arg) {
//     // we don't call the original function because we want to remove it
//     return {};
// }

// void disable_default_alt_tab_behaviour() {
//     //return;
// #ifdef TRACY_ENABLE
//     ZoneScoped;
// #endif
//     {
//         static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "circleNext");
//         g_pOnCircleNextHook       = HyprlandAPI::createFunctionHook(globals->api, METHODS[0].address, (void*)&hook_onCircleNext);
//         g_pOnCircleNextHook->hook();
//     }
// }

void set_window_corner_mask(int id, int cornermask) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    notify("deprecated(set_window_corner_mask): use set_corner_rendering_mask_for_window");
    hypriso->set_corner_rendering_mask_for_window(id, cornermask);
}

std::string HyprIso::class_name(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hyprwindow : hyprwindows) {
        if (hyprwindow->id == id) {
            if (hyprwindow->w) {
                return mw_appid(hyprwindow->w);
            }
        }
    }
 
    return "";
}

cairo_surface_t* HyprIso::get_icon_on_window(int id, int size) {
    TRACY_ZONE;
    if (size < 0 || !ewmh.connection || ewmh._NET_WM_ICON == XCB_ATOM_NONE)
        return nullptr;

    xcb_window_t window = XCB_WINDOW_NONE;
    for (auto hw : hyprwindows) {
        if (hw->id != id)
            continue;
        auto w = hw->w;
        if (!w || !mw_is_x11(w) || !mw_backend_valid(w))
            return nullptr;
        window = mw_client_id(w);
        break;
    }
    if (window == XCB_WINDOW_NONE)
        return nullptr;

    xcb_generic_error_t* error = nullptr;
    xcb_ewmh_get_wm_icon_reply_t wm_icon = {};
    auto cookie = xcb_ewmh_get_wm_icon(&ewmh, window);
    auto success = xcb_ewmh_get_wm_icon_reply(&ewmh, cookie, &wm_icon, &error);
    defer(free(error));
    defer(xcb_ewmh_get_wm_icon_reply_wipe(&wm_icon));
    if (!success || error)
        return nullptr;

    xcb_ewmh_wm_icon_iterator_t best = {};
    // When size == 0, pick the largest available icon and return it at native size.
    // Otherwise prefer the smallest icon that covers the requested size, or the largest.
    for (auto iter = xcb_ewmh_get_wm_icon_iterator(&wm_icon); iter.rem; xcb_ewmh_get_wm_icon_next(&iter)) {
        if (!iter.width || !iter.height || iter.width > INT_MAX || iter.height > INT_MAX)
            continue;
        auto extent = std::max(iter.width, iter.height);
        auto best_extent = std::max(best.width, best.height);
        if (size == 0) {
            if (!best.data || extent > best_extent)
                best = iter;
        } else if (!best.data || (best_extent < (uint32_t) size && extent > best_extent) ||
            (extent >= (uint32_t) size && best_extent >= (uint32_t) size && extent < best_extent)) {
            best = iter;
        }
    }
    if (!best.data)
        return nullptr;

    auto source = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, best.width, best.height);
    if (cairo_surface_status(source) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(source);
        return nullptr;
    }

    auto pixels = cairo_image_surface_get_data(source);
    auto stride = cairo_image_surface_get_stride(source);
    // EWMH stores straight ARGB; Cairo requires premultiplied alpha.
    for (uint32_t y = 0; y < best.height; ++y) {
        auto row = reinterpret_cast<uint32_t*>(pixels + static_cast<size_t>(y) * stride);
        for (uint32_t x = 0; x < best.width; ++x) {
            auto pixel = best.data[static_cast<size_t>(y) * best.width + x];
            auto alpha = pixel >> 24;
            auto red = (((pixel >> 16) & 0xff) * alpha + 127) / 255;
            auto green = (((pixel >> 8) & 0xff) * alpha + 127) / 255;
            auto blue = ((pixel & 0xff) * alpha + 127) / 255;
            row[x] = (alpha << 24) | (red << 16) | (green << 8) | blue;
        }
    }
    cairo_surface_mark_dirty(source);

    if (size == 0)
        return source;

    defer(cairo_surface_destroy(source));

    auto surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
    auto cr = cairo_create(surface);
    double scale = static_cast<double>(size) / std::max(best.width, best.height);
    cairo_translate(cr, (size - best.width * scale) / 2.0, (size - best.height * scale) / 2.0);
    cairo_scale(cr, scale, scale);
    cairo_set_source_surface(cr, source, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BEST);
    cairo_paint(cr);
    auto status = cairo_status(cr);
    cairo_destroy(cr);
    if (status != CAIRO_STATUS_SUCCESS || cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(surface);
        return nullptr;
    }
    return surface;
}

float HyprIso::get_rounding(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw: hyprwindows)
        if (hw->id == id)
            return mw_rounding(hw->w);
    return 0;
}

RGBA HyprIso::get_shadow_color(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw: hyprwindows)
        if (hw->id == id) {
            // auto c = hw->w->m_realShadowColor;

            auto c = CHyprColor(0.0, 0.0, 0.0, .1);
            return RGBA(c.r, c.g, c.b, c.a);
        }
    return {0, 0, 0, 1};
}

void HyprIso::set_float_state(int id, bool should_float) {
    for (auto hw: hyprwindows)
        if (hw->id == id)    
            change_float_state(hw->w, should_float);
}

struct MylarHyprConfigValues {
    SP<Config::Values::CColorValue> titlebar_button_bg_hovered_color;
    SP<Config::Values::CColorValue> titlebar_button_bg_pressed_color;
    SP<Config::Values::CColorValue> titlebar_closed_button_bg_hovered_color;
    SP<Config::Values::CColorValue> titlebar_closed_button_bg_pressed_color;
    SP<Config::Values::CColorValue> titlebar_closed_button_icon_color_hovered_pressed;
    SP<Config::Values::CColorValue> titlebar_focused_color;
    SP<Config::Values::CColorValue> titlebar_unfocused_color;
    SP<Config::Values::CColorValue> titlebar_focused_text_color;
    SP<Config::Values::CColorValue> titlebar_unfocused_text_color;
    SP<Config::Values::CFloatValue> overview_anim_time;
    SP<Config::Values::CFloatValue> thumb_to_position_time;
    SP<Config::Values::CFloatValue> snap_helper_fade_in;
    SP<Config::Values::CFloatValue> titlebar_button_ratio;
    SP<Config::Values::CFloatValue> titlebar_text_h;
    SP<Config::Values::CFloatValue> titlebar_icon_h;
    SP<Config::Values::CFloatValue> titlebar_button_icon_h;
    SP<Config::Values::CFloatValue> resize_edge_size;
    SP<Config::Values::CIntValue> dock;
    SP<Config::Values::CColorValue> dock_color;
    SP<Config::Values::CColorValue> dock_sel_active_color;
    SP<Config::Values::CColorValue> dock_sel_press_color;
    SP<Config::Values::CColorValue> dock_sel_hover_color;
    SP<Config::Values::CColorValue> dock_sel_accent_color;
    SP<Config::Values::CColorValue> sel_color;
    SP<Config::Values::CColorValue> sel_border_color;
    SP<Config::Values::CFloatValue> desktop_font_size;
    SP<Config::Values::CFloatValue> desktop_icon_size;
    SP<Config::Values::CFloatValue> desktop_pad;
    SP<Config::Values::CIntValue> desktop_vertical;
    SP<Config::Values::CStringValue> desktop_folder;
};

MylarHyprConfigValues *values = new MylarHyprConfigValues;

static std::unordered_map<std::string, Config::Values::CIntValue *> g_varint_cache;
static std::unordered_map<std::string, Config::Values::CStringValue *> g_varstring_cache;
static std::unordered_map<std::string, Config::Values::CFloatValue *> g_varfloat_cache;
static std::unordered_map<std::string, Config::Values::CColorValue *> g_varcolor_cache;

static void clear_var_caches() {
    g_varint_cache.clear();
    g_varstring_cache.clear();
    g_varfloat_cache.clear();
    g_varcolor_cache.clear();
}

int HyprIso::get_varint(std::string target, int default_int) {
    TRACY_ZONE;
    if (auto it = g_varint_cache.find(target); it != g_varint_cache.end()) {
        return it->second ? it->second->value() : default_int;
    }
    auto* const PLUGIN = g_pPluginSystem->getPluginByHandle(globals->api);
    for (const auto& p : PLUGIN->m_registeredApiValues) {
        if (p->name() == target) {
            auto a = dynamic_cast<Config::Values::CIntValue *>(p.get());
            g_varint_cache.emplace(std::move(target), a);
            return a ? a->value() : default_int;
        }
    }
    g_varint_cache.emplace(std::move(target), nullptr);
    return default_int;
}

std::string HyprIso::get_varstring(std::string target, std::string default_string) {
    TRACY_ZONE;
    if (auto it = g_varstring_cache.find(target); it != g_varstring_cache.end()) {
        return it->second ? it->second->value() : default_string;
    }
    auto* const PLUGIN = g_pPluginSystem->getPluginByHandle(globals->api);
    for (const auto& p : PLUGIN->m_registeredApiValues) {
        if (p->name() == target) {
            auto a = dynamic_cast<Config::Values::CStringValue *>(p.get());
            g_varstring_cache.emplace(std::move(target), a);
            return a ? a->value() : default_string;
        }
    }
    g_varstring_cache.emplace(std::move(target), nullptr);
    return default_string;
}

float HyprIso::get_varfloat(std::string target, float default_float) {
    TRACY_ZONE;
    if (auto it = g_varfloat_cache.find(target); it != g_varfloat_cache.end()) {
        return it->second ? it->second->value() : default_float;
    }
    auto* const PLUGIN = g_pPluginSystem->getPluginByHandle(globals->api);
    for (const auto& p : PLUGIN->m_registeredApiValues) {
        if (p->name() == target) {
            auto a = dynamic_cast<Config::Values::CFloatValue *>(p.get());
            g_varfloat_cache.emplace(std::move(target), a);
            return a ? a->value() : default_float;
        }
    }
    g_varfloat_cache.emplace(std::move(target), nullptr);
    return default_float;
}

RGBA HyprIso::get_varcolor(std::string target, RGBA default_color) {
    TRACY_ZONE;
    if (auto it = g_varcolor_cache.find(target); it != g_varcolor_cache.end()) {
        if (!it->second)
            return default_color;
        auto color = CHyprColor(it->second->value());
        return RGBA(color.r, color.g, color.b, color.a);
    }
    auto* const PLUGIN = g_pPluginSystem->getPluginByHandle(globals->api);
    for (const auto& p : PLUGIN->m_registeredApiValues) {
        if (p->name() == target) {
            auto a = dynamic_cast<Config::Values::CColorValue *>(p.get());
            g_varcolor_cache.emplace(std::move(target), a);
            if (!a)
                return default_color;
            auto color = CHyprColor(a->value());
            return RGBA(color.r, color.g, color.b, color.a);
        }
    }
    g_varcolor_cache.emplace(std::move(target), nullptr);
    return default_color;
}

void HyprIso::create_config_variables() {
    TRACY_ZONE;
    clear_var_caches();
    values->titlebar_button_bg_hovered_color = makeShared<Config::Values::CColorValue>("plugin:mylardesktop:titlebar_button_bg_hovered_color", "", Config::ParserUtils::parseColor("rgba(202020ff)").value());
    values->titlebar_button_bg_pressed_color = makeShared<Config::Values::CColorValue>("plugin:mylardesktop:titlebar_button_bg_pressed_color", "", Config::ParserUtils::parseColor("rgba(111111ff)").value());
    values->titlebar_closed_button_bg_hovered_color = makeShared<Config::Values::CColorValue>("plugin:mylardesktop:titlebar_closed_button_bg_hovered_color", "", Config::ParserUtils::parseColor("rgba(dd1111ff)").value());
    values->titlebar_closed_button_bg_pressed_color = makeShared<Config::Values::CColorValue>("plugin:mylardesktop:titlebar_closed_button_bg_pressed_color", "", Config::ParserUtils::parseColor("rgba(880000ff)").value());
    values->titlebar_closed_button_icon_color_hovered_pressed = makeShared<Config::Values::CColorValue>("plugin:mylardesktop:titlebar_closed_button_icon_color_hovered_pressed", "", Config::ParserUtils::parseColor("rgba(ffffffff)").value());
    values->titlebar_focused_color = makeShared<Config::Values::CColorValue>("plugin:mylardesktop:titlebar_focused_color", "", Config::ParserUtils::parseColor("rgba(000000ff)").value());
    values->titlebar_unfocused_color = makeShared<Config::Values::CColorValue>("plugin:mylardesktop:titlebar_unfocused_color", "", Config::ParserUtils::parseColor("rgba(222222ff)").value());
    values->titlebar_focused_text_color = makeShared<Config::Values::CColorValue>("plugin:mylardesktop:titlebar_focused_text_color", "", Config::ParserUtils::parseColor("rgba(ffffffff)").value());
    values->titlebar_unfocused_text_color = makeShared<Config::Values::CColorValue>("plugin:mylardesktop:titlebar_unfocused_text_color", "", Config::ParserUtils::parseColor("rgba(999999ff)").value());
    values->overview_anim_time = makeShared<Config::Values::CFloatValue>("plugin:mylardesktop:overview_anim_time", "", Hyprlang::FLOAT{280});
    values->thumb_to_position_time = makeShared<Config::Values::CFloatValue>("plugin:mylardesktop:thumb_to_position_time", "", Hyprlang::FLOAT{355});
    values->snap_helper_fade_in = makeShared<Config::Values::CFloatValue>("plugin:mylardesktop:snap_helper_fade_in", "", Hyprlang::FLOAT{400});
    values->titlebar_button_ratio = makeShared<Config::Values::CFloatValue>("plugin:mylardesktop:titlebar_button_ratio", "", Hyprlang::FLOAT{1.4375});
    values->titlebar_text_h = makeShared<Config::Values::CFloatValue>("plugin:mylardesktop:titlebar_text_h", "", Hyprlang::FLOAT{15});
    values->titlebar_icon_h = makeShared<Config::Values::CFloatValue>("plugin:mylardesktop:titlebar_icon_h", "", Hyprlang::FLOAT{21});
    values->titlebar_button_icon_h = makeShared<Config::Values::CFloatValue>("plugin:mylardesktop:titlebar_button_icon_h", "", Hyprlang::FLOAT{13});
    values->resize_edge_size = makeShared<Config::Values::CFloatValue>("plugin:mylardesktop:resize_edge_size", "", Hyprlang::FLOAT{10});
    values->dock = makeShared<Config::Values::CIntValue>("plugin:mylardesktop:dock", "", Hyprlang::INT{3});
    values->dock_color = makeShared<Config::Values::CColorValue>("plugin:mylardesktop:dock_color", "", Config::ParserUtils::parseColor("rgba(00000088)").value());
    values->dock_sel_active_color = makeShared<Config::Values::CColorValue>("plugin:mylardesktop:dock_sel_active_color", "", Config::ParserUtils::parseColor("rgba(ffffff44)").value());
    values->dock_sel_press_color = makeShared<Config::Values::CColorValue>("plugin:mylardesktop:dock_sel_press_color", "", Config::ParserUtils::parseColor("rgba(ffffff44)").value());
    values->dock_sel_hover_color = makeShared<Config::Values::CColorValue>("plugin:mylardesktop:dock_sel_hover_color", "", Config::ParserUtils::parseColor("rgba(ffffff44)").value());
    values->dock_sel_accent_color = makeShared<Config::Values::CColorValue>("plugin:mylardesktop:dock_sel_accent_color", "", Config::ParserUtils::parseColor("rgba(76b9edff)").value());
    values->sel_color = makeShared<Config::Values::CColorValue>("plugin:mylardesktop:sel_color", "", Config::ParserUtils::parseColor("rgba(5ce0ff25)").value());
    values->sel_border_color = makeShared<Config::Values::CColorValue>("plugin:mylardesktop:sel_border_color", "", Config::ParserUtils::parseColor("rgba(5fe5fff1)").value());
    values->desktop_font_size = makeShared<Config::Values::CFloatValue>("plugin:mylardesktop:desktop_font_size", "", Hyprlang::FLOAT{14});
    values->desktop_icon_size = makeShared<Config::Values::CFloatValue>("plugin:mylardesktop:desktop_icon_size", "", Hyprlang::FLOAT{68});
    values->desktop_pad = makeShared<Config::Values::CFloatValue>("plugin:mylardesktop:desktop_pad", "", Hyprlang::FLOAT{12});
    values->desktop_vertical = makeShared<Config::Values::CIntValue>("plugin:mylardesktop:desktop_vertical", "", Hyprlang::INT{1});
    values->desktop_folder = makeShared<Config::Values::CStringValue>("plugin:mylardesktop:desktop_folder", "", "~/Desktop");

    HyprlandAPI::addConfigValueV2(globals->api, values->titlebar_button_bg_hovered_color);
    HyprlandAPI::addConfigValueV2(globals->api, values->titlebar_button_bg_pressed_color);
    HyprlandAPI::addConfigValueV2(globals->api, values->titlebar_closed_button_bg_hovered_color);
    HyprlandAPI::addConfigValueV2(globals->api, values->titlebar_closed_button_bg_pressed_color);
    HyprlandAPI::addConfigValueV2(globals->api, values->titlebar_closed_button_icon_color_hovered_pressed);
    HyprlandAPI::addConfigValueV2(globals->api, values->titlebar_focused_color);
    HyprlandAPI::addConfigValueV2(globals->api, values->titlebar_unfocused_color);
    HyprlandAPI::addConfigValueV2(globals->api, values->titlebar_focused_text_color);
    HyprlandAPI::addConfigValueV2(globals->api, values->titlebar_unfocused_text_color);
    HyprlandAPI::addConfigValueV2(globals->api, values->overview_anim_time);
    HyprlandAPI::addConfigValueV2(globals->api, values->thumb_to_position_time);
    HyprlandAPI::addConfigValueV2(globals->api, values->snap_helper_fade_in);
    HyprlandAPI::addConfigValueV2(globals->api, values->titlebar_button_ratio);
    HyprlandAPI::addConfigValueV2(globals->api, values->titlebar_text_h);
    HyprlandAPI::addConfigValueV2(globals->api, values->titlebar_icon_h);
    HyprlandAPI::addConfigValueV2(globals->api, values->titlebar_button_icon_h);
    HyprlandAPI::addConfigValueV2(globals->api, values->resize_edge_size);
    HyprlandAPI::addConfigValueV2(globals->api, values->dock);
    HyprlandAPI::addConfigValueV2(globals->api, values->dock_color);
    HyprlandAPI::addConfigValueV2(globals->api, values->dock_sel_active_color);
    HyprlandAPI::addConfigValueV2(globals->api, values->dock_sel_press_color);
    HyprlandAPI::addConfigValueV2(globals->api, values->dock_sel_hover_color);
    HyprlandAPI::addConfigValueV2(globals->api, values->dock_sel_accent_color);
    HyprlandAPI::addConfigValueV2(globals->api, values->sel_color);
    HyprlandAPI::addConfigValueV2(globals->api, values->sel_border_color);
    HyprlandAPI::addConfigValueV2(globals->api, values->desktop_font_size);
    HyprlandAPI::addConfigValueV2(globals->api, values->desktop_icon_size);
    HyprlandAPI::addConfigValueV2(globals->api, values->desktop_pad);
    HyprlandAPI::addConfigValueV2(globals->api, values->desktop_vertical);
    HyprlandAPI::addConfigValueV2(globals->api, values->desktop_folder);
}

static void on_open_layer(PHLLS l) {
    TRACY_ZONE;
    for (auto hl : hyprlayers) {
        if (hl->l == l)
            return;
    }
    if (l->m_layer == ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND) {
        return;
    }

    // Hyprland's layers:allow_new_top_layers_over_existing_fullscreen defaults
    // to true (for launchers), so a dock recreated on plugin reload/hotplug
    // while a fullscreen window is active maps with LAYER_FLAG_ABOVE_FULLSCREEN
    // and fades in above it. Clear the flag and hide it; sync_top_layers_over_fullscreen
    // will lift it again if something is focused over the fullscreen window.
    if (l->m_layer == ZWLR_LAYER_SHELL_V1_LAYER_TOP && l->m_namespace == "Dock" && l->getPID() == getpid()) {
        l->m_flags &= ~Desktop::View::LAYER_FLAG_ABOVE_FULLSCREEN;
        if (const auto m = l->m_monitor.lock(); m && Fullscreen::controller()->hasFullscreen(m, true) &&
            Fullscreen::controller()->getFullscreenModes(m, true).internal == Fullscreen::FSMODE_FULLSCREEN) {
            l->alpha()[Desktop::View::LS_ALPHA_FADE]->setValueAndWarp(0.F);
            g_pInputManager->simulateMouseMovement();
        }
    }

    auto hl = new HyprLayer;
    hl->id = unique_id++;
    hl->l = l;
    //log(fz("{} {} {} {} {} {}", l->m_position.x, l->m_position.y, l->m_realSize->goal().x, l->m_realSize->goal().y, l->m_realPosition->goal().x, l->m_realPosition->goal().y));
    hyprlayers.push_back(hl);

    if (hypriso->on_layer_open) {
       hypriso->on_layer_open(hl->id); 
    }
}

void on_layer_close(PHLLS l) {
    TRACY_ZONE;
    HyprLayer *hl = nullptr;
    int target_index = 0;
    for (int i = 0; i < (int) hyprlayers.size(); i++) {
        auto hlt = hyprlayers[i];
        if (hlt->l == l) {
            target_index = i;
            hl = hlt;
        }
    }
    schedule_prune_expired_popups();
    if (hl) {
        hypriso->on_layer_closed(hl->id);
        delete hl;
        hyprlayers.erase(hyprlayers.begin() + target_index);
    }
}

static int main_wake_pipe[2] = {-1, -1};
static wl_event_source *main_wake_source = nullptr;
static std::vector<std::function<void()>> funcs;
static std::mutex funcs_mutex;

void main_thread(std::function<void()> func) {
    TRACY_ZONE;
    std::lock_guard<std::mutex> lock(funcs_mutex);
    if (main_wake_pipe[1] == -1)
        return;
    funcs.emplace_back(std::move(func));
    write(main_wake_pipe[1], "x", 1);
}

// Last-call-wins counters for debounce_main(); only touched on the main thread.
static std::unordered_map<std::string, uint64_t> debounce_generations;

void debounce_main(const std::string &key, float delay_ms, std::function<void()> func) {
    TRACY_ZONE;
    main_thread([key, delay_ms, func = std::move(func)]() {
        const uint64_t generation = ++debounce_generations[key];
        later(delay_ms, [key, generation, func](Timer *) {
            if (debounce_generations[key] == generation)
                func();
        });
    });
}

void setup_wake_main_thread() {
    TRACY_ZONE;
    std::lock_guard<std::mutex> lock(funcs_mutex);
    if (main_wake_source)
        return;
    if (pipe2(main_wake_pipe, O_CLOEXEC | O_NONBLOCK) == -1)
        return;
    int fd = main_wake_pipe[0];
    uint32_t mask = WL_EVENT_READABLE;
    main_wake_source = wl_event_loop_add_fd(g_pCompositor->m_wlEventLoop, fd, mask, [](int fd, uint32_t mask, void *data){
        char buf[64];
        while (read(main_wake_pipe[0], buf, sizeof buf) > 0) {}

        std::vector<std::function<void()>> pending;
        {
            std::lock_guard<std::mutex> lock(funcs_mutex);
            pending.swap(funcs);
        }

        for (auto &f : pending)
            f();
        return 0;
    }, nullptr);
    if (!main_wake_source) {
        close(main_wake_pipe[0]);
        close(main_wake_pipe[1]);
        main_wake_pipe[0] = main_wake_pipe[1] = -1;
    }
}

static void stop_wake_main_thread() {
    TRACY_ZONE;
    std::vector<std::function<void()>> pending;
    {
        std::lock_guard<std::mutex> lock(funcs_mutex);
        if (main_wake_source) {
            wl_event_source_remove(main_wake_source);
            main_wake_source = nullptr;
        }
        for (auto &fd : main_wake_pipe) {
            if (fd != -1)
                close(fd);
            fd = -1;
        }
        pending.swap(funcs);
    }
    // Destroy captured objects outside the mutex, while the plugin is still loaded.
}

PHLMONITORREF rendering_monitor;

static std::vector<PHLWORKSPACE> monitor_workspaces(PHLMONITOR monitor, size_t minimum = 0) {
    TRACY_ZONE;
    std::vector<PHLWORKSPACE> spaces;
    int                       next = 1;
    for (const auto& workspace : State::workspaceState()->workspaces()) {
        const auto SPACE = workspace.lock();
        if (!SPACE)
            continue;

        const int ID = mw_workspace_raw_id(SPACE);
        if (ID > 0)
            next = std::max(next, ID + 1);

        if (!mw_workspace_is_special(SPACE) && SPACE->m_monitor == monitor)
            spaces.push_back(SPACE);
    }
    std::sort(spaces.begin(), spaces.end(), [](const auto& a, const auto& b) {
        return mw_workspace_raw_id(a) < mw_workspace_raw_id(b);
    });
    while (spaces.size() < minimum) {
        auto workspace = State::workspaceState()->createNumbered(Workspace::SWorkspaceNumberedID{sc<uint32_t>(next)}, monitor, std::to_string(next));
        if (!workspace)
            break;
        // Since Hyprland 0.57 a newly created workspace must be marked ready, or workspace.createdLate
        // never fires and Mylar never tracks it (fixed workspaces then vanish from the overview/switcher).
        workspace->ready();
        spaces.push_back(workspace);
        ++next;
    }
    return spaces;
}

static PHLWORKSPACE ensure_workspace_one() {
    TRACY_ZONE;
    if (auto workspace = mw_find_workspace_by_raw_id(1)) {
        workspace->ready();
        return workspace;
    }
    PHLMONITOR monitor = nullptr;
    if (!hyprmonitors.empty())
        monitor = hyprmonitors.front()->m;
    if (!monitor)
        monitor = Desktop::focusState()->monitor();
    if (!monitor && !State::monitorState()->monitors().empty())
        monitor = State::monitorState()->monitors().front();
    if (!monitor)
        return nullptr;
    auto workspace = State::workspaceState()->createNumbered(Workspace::SWorkspaceNumberedID{1}, monitor, "1");
    if (!workspace)
        return nullptr;
    workspace->ready();
    return workspace;
}

static bool updating_workspace_persistence = false;

static void update_workspace_persistence() {
    TRACY_ZONE;
    // Declared first so it is cleared last, after workspaces created only for this pass are released.
    struct UpdatingGuard {
        UpdatingGuard() { updating_workspace_persistence = true; }
        ~UpdatingGuard() { updating_workspace_persistence = false; }
    } updating_guard;
    // Track only persistence added by Mylar so user workspace rules survive.
    static std::vector<PHLWORKSPACEREF> persistent_workspaces;
    std::vector<PHLWORKSPACE> wanted;
    auto add_wanted = [&](const PHLWORKSPACE& workspace) {
        if (workspace && std::find(wanted.begin(), wanted.end(), workspace) == wanted.end())
            wanted.push_back(workspace);
    };
    const auto workspace_one = ensure_workspace_one();
    add_wanted(workspace_one);
    const size_t fixed_count = std::clamp(set->fixed_workspace_count, 1, 20);
    if (set->workspaces_span_monitors) {
        // Keep matching slots alive on every monitor. Otherwise an empty
        // workspace disappearing on just one monitor would shift its indices.
        size_t count = set->dynamic_workspaces ? 0 : fixed_count;
        for (auto monitor : hyprmonitors)
            count = std::max(count, monitor_workspaces(monitor->m).size());
        std::vector<std::vector<PHLWORKSPACE>> groups;
        for (auto monitor : hyprmonitors)
            groups.push_back(monitor_workspaces(monitor->m, count));
        for (size_t i = 0; i < count; ++i) {
            bool keep = !set->dynamic_workspaces && i < fixed_count;
            for (const auto& spaces : groups) {
                if (i >= spaces.size())
                    continue;
                const auto& workspace = spaces[i];
                const auto monitor = workspace->m_monitor.lock();
                const bool owned = std::any_of(persistent_workspaces.begin(), persistent_workspaces.end(), [&](const auto& entry) {
                    return entry.lock() == workspace;
                });
                keep = keep || workspace == workspace_one || workspace->getWindowCount() > 0 ||
                    (monitor && monitor->m_activeWorkspace == workspace) ||
                    (mw_workspace_is_persistent(workspace) && !owned);
            }
            if (keep)
                for (const auto& spaces : groups)
                    if (i < spaces.size())
                        add_wanted(spaces[i]);
        }
    } else if (!set->dynamic_workspaces) {
        for (auto monitor : hyprmonitors) {
            auto spaces = monitor_workspaces(monitor->m, fixed_count);
            for (size_t i = 0; i < std::min(fixed_count, spaces.size()); ++i)
                add_wanted(spaces[i]);
        }
    }
    for (auto it = persistent_workspaces.begin(); it != persistent_workspaces.end();) {
        const auto workspace = it->lock();
        if (!workspace || std::find(wanted.begin(), wanted.end(), workspace) == wanted.end()) {
            if (workspace)
                mw_set_workspace_persistent(workspace, false);
            it = persistent_workspaces.erase(it);
        } else {
            ++it;
        }
    }
    for (const auto& workspace : wanted) {
        if (!mw_workspace_is_persistent(workspace)) {
            mw_set_workspace_persistent(workspace, true);
            const bool tracked = std::any_of(persistent_workspaces.begin(), persistent_workspaces.end(), [&](const auto& entry) {
                return entry.lock() == workspace;
            });
            if (!tracked)
                persistent_workspaces.push_back(workspace);
        }
    }
}

static void sync_monitor_workspaces(PHLWORKSPACE active) {
    TRACY_ZONE;
    static bool syncing = false;
    if (syncing || !set->workspaces_span_monitors || !active || mw_workspace_is_special(active))
        return;
    const auto source_monitor = active->m_monitor.lock();
    if (!source_monitor)
        return;
    syncing = true;
    defer(syncing = false);
    update_workspace_persistence();
    auto source = monitor_workspaces(source_monitor);
    const auto position = std::find(source.begin(), source.end(), active);
    if (position == source.end())
        return;
    const size_t index = position - source.begin();
    for (auto monitor : hyprmonitors) {
        if (monitor->m == source_monitor)
            continue;
        auto spaces = monitor_workspaces(monitor->m, index + 1);
        if (index < spaces.size() && monitor->m->m_activeWorkspace != spaces[index])
            monitor->m->changeWorkspace(spaces[index], false, true, true);
    }
}

bool HyprIso::xwayland_ready() {
    return g_pXWayland && g_pXWayland->m_wm;
}

bool HyprIso::cursor_in_xwayland_coords(int *x, int *y) {
    TRACY_ZONE;
    if (!g_pInputManager || !g_pXWaylandManager)
        return false;
    auto pos = g_pXWaylandManager->waylandToXWaylandCoords(g_pInputManager->getMouseCoordsInternal());
    *x = (int) std::round(pos.x);
    *y = (int) std::round(pos.y);
    return true;
}

static PHLWINDOW x11_window_by_xid(uint32_t xid) {
    TRACY_ZONE;
    for (const auto &w : Desktop::windowState()->windows()) {
        if (!mw_is_x11(w) || !mw_is_mapped(w))
            continue;
        const auto X11BACKEND = dynamic_cast<Desktop::View::CX11Backend*>(&w->backend());
        if (X11BACKEND && X11BACKEND->m_xwaylandSurface && X11BACKEND->m_xwaylandSurface->m_xID == xid)
            return w;
    }
    return nullptr;
}

// Xwayland only trusts input that arrives over Wayland (synthetic X events and XTest are
// dropped by toolkits or by Xwayland itself), so the system tray's XEmbed icons are clicked
// by pointing the seat at their container's surface for a moment.
bool HyprIso::send_pointer_to_x11_window(uint32_t xid, int local_x, int local_y, int button) {
    TRACY_ZONE;
    auto w = x11_window_by_xid(xid);
    if (!w)
        return false;
    auto surface = mw_window_surface(w);
    if (!surface)
        return false;
    const Vector2D local = {(double) local_x, (double) local_y};
    const auto     now   = (uint32_t) Time::millis(Time::steadyNow());
    g_pSeatManager->setPointerFocus(surface, local);
    g_pSeatManager->sendPointerMotion(now, local);
    g_pSeatManager->sendPointerFrame();
    if (button >= 4 && button <= 7) {
        // X buttons 4/5 scroll vertically, 6/7 horizontally.
        auto   axis  = button <= 5 ? WL_POINTER_AXIS_VERTICAL_SCROLL : WL_POINTER_AXIS_HORIZONTAL_SCROLL;
        double sign  = (button == 4 || button == 6) ? -1.0 : 1.0;
        g_pSeatManager->sendPointerAxis(now, axis, sign * 10.0, (int32_t) sign, (int32_t) sign * 120, WL_POINTER_AXIS_SOURCE_WHEEL,
                                        WL_POINTER_AXIS_RELATIVE_DIRECTION_IDENTICAL);
        g_pSeatManager->sendPointerFrame();
    } else {
        uint32_t code = button == 3 ? BTN_RIGHT : button == 2 ? BTN_MIDDLE : BTN_LEFT;
        g_pSeatManager->sendPointerButton(now, code, WL_POINTER_BUTTON_STATE_PRESSED);
        g_pSeatManager->sendPointerFrame();
        g_pSeatManager->sendPointerButton(now + 1, code, WL_POINTER_BUTTON_STATE_RELEASED);
        g_pSeatManager->sendPointerFrame();
    }
    return true;
}

void HyprIso::refocus_pointer() {
    g_pInputManager->simulateMouseMovement();
}

void HyprIso::apply_workspace_settings() {
    TRACY_ZONE;
    update_workspace_persistence();
    const auto focused = Desktop::focusState()->monitor();
    if (focused)
        sync_monitor_workspaces(focused->m_activeWorkspace);
}

// unmapWindow emits window.close before it refocuses, and the focus path may
// raise another window above the closing one. Remember the pre-raise slot so
// the fadeout keeps the stacking position the window had when it was closed.
struct SClosingWindowZIndex {
    WP<Desktop::View::CWindow> window;
    int                        zIndex = 0;
};

static std::unordered_map<Desktop::View::CWindow*, SClosingWindowZIndex> closingWindowZIndices;

static void rememberClosingWindowZIndex(PHLWINDOW window) {
    TRACY_ZONE;
    if (!window)
        return;

    const auto& WINDOWS = Desktop::windowState()->windows();
    const auto  IT      = std::ranges::find(WINDOWS, window);
    if (IT == WINDOWS.end())
        return;

    std::erase_if(closingWindowZIndices, [](const auto& entry) { return entry.second.window.expired(); });
    closingWindowZIndices[window.get()] = SClosingWindowZIndex{.window = window, .zIndex = static_cast<int>(std::distance(WINDOWS.begin(), IT))};
}

std::string get_previous_instance_signature();

void HyprIso::init_early_render() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    if (early_render_initialized)
        return;
    early_render_initialized = true;

    setup_wake_main_thread();
    previously_seen_instance_signature = get_previous_instance_signature();

    eventListeners.emplace_back(Event::bus()->m_events.render.preChecks.listen([this](const PHLMONITOR &m) {
        rendering_monitor = m;
    }));

    eventListeners.emplace_back(Event::bus()->m_events.render.stage.listen([this](const Event::SRenderStageEvent& event) {
        const auto stage = event.stage;
        if (stage == RENDER_PRE) {
            #ifdef TRACY_ENABLE
                FrameMarkStart("Render");
            #endif
        }
        if (hypriso->on_render) {
            HyprMonitor *target = nullptr;
            for (auto m : hyprmonitors) {
                if (m->m == event.monitor) {
                    target = m;
                    break;
                }
            }
            if (!target && event.monitor) {
                target = new HyprMonitor;
                target->id = unique_id++;
                target->m = event.monitor;
                hyprmonitors.push_back(target);
            }
            if (target) {
                if (stage == RENDER_PRE) {
                    drag_workspace_switcher::advance_landing(target->id);
                    overview::advance_frame(target->id);
                    show_desktop::advance_frame(target->id);
                }
                if (stage == RENDER_LAST_MOMENT &&
                    (drag_workspace_switcher::landing_on_monitor(target->id) ||
                     overview::needs_frame(target->id) ||
                     show_desktop::needs_frame(target->id)))
                    event.monitor->scheduleFrame(Aquamarine::IOutput::AQ_SCHEDULE_ANIMATION);
                hypriso->on_render(target->id, (int)stage);
            }
        }
        if (stage == RENDER_LAST_MOMENT) {
            #ifdef TRACY_ENABLE
                FrameMarkEnd("Render");
            #endif
        }
    }));
}

void HyprIso::create_callbacks() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif    
    init_early_render();

    for (auto m : State::monitorState()->monitors()) {
        on_open_monitor(m);
    }

    for (auto w : Desktop::windowState()->windows()) {
        // Unmapped windows will emit window.open when they can accept decorations.
        if (Desktop::View::validMapped(w))
            on_open_window(w);
    }
    
    for (auto l : Desktop::layerState()->layers()) {
        on_open_layer(l);
    }

    // Disabling a monitor (e.g. from the display settings) disconnects it without destroying it,
    // and re-enabling connects it again; track both so per-monitor things like the dock follow.
    eventListeners.emplace_back(Event::bus()->m_events.monitor.added.listen([](PHLMONITOR m) {
        on_open_monitor(m);
        extern void apply_nightlight_ctm_to_monitor(PHLMONITOR m);
        apply_nightlight_ctm_to_monitor(m);
    }));
    // preRemoved fires before the monitor's layer surfaces are closed.
    eventListeners.emplace_back(Event::bus()->m_events.monitor.preRemoved.listen([](PHLMONITOR m) {
        on_close_monitor(m);
    }));
    eventListeners.emplace_back(Event::bus()->m_events.monitor.layoutChanged.listen([]() {
        if (hypriso->on_monitor_layout_change)
            hypriso->on_monitor_layout_change();
    }));

    eventListeners.emplace_back(Event::bus()->m_events.window.open.listen([this](PHLWINDOW w) {
        if (hypriso->on_window_open)
            on_open_window(w);
    }));
    eventListeners.emplace_back(Event::bus()->m_events.window.close.listen([this](PHLWINDOW w) {
        rememberClosingWindowZIndex(w);
        if (hypriso->on_window_closed)
            on_close_window(w);
    }));
    eventListeners.emplace_back(Event::bus()->m_events.window.title.listen([this](PHLWINDOW w) {
        for (auto hw : hyprwindows) {
            if (hw->w == w) {
                hw->deco_dirty = true;
                hw->thumb_dirty = true;
                hw->min_dirty = true;
                if (hypriso->on_title_change)
                    hypriso->on_title_change(hw->id);
                break;
            }
        }
    }));

    eventListeners.emplace_back(Event::bus()->m_events.layer.opened.listen([this](PHLLS l) {
        on_open_layer(l);

        if (hypriso->on_layer_change)
            hypriso->on_layer_change();
    }));
    eventListeners.emplace_back(Event::bus()->m_events.layer.closed.listen([this](PHLLS l) {
        on_layer_close(l);

        if (hypriso->on_layer_change)
            hypriso->on_layer_change();
    }));
    
    eventListeners.emplace_back(Event::bus()->m_events.input.mouse.move.listen([this](Vector2D event, Event::SCallbackInfo &info) {
        check_touchpads_changed();
        if (g_layoutManager->dragController()->target()) {
            if (native_tiled_drag_id != -1 && hypriso->on_tiled_drag_motion)
                hypriso->on_tiled_drag_motion();
            return;
        }
        auto consume = false;
        if (hypriso->on_mouse_move) {
            auto mouse = g_pInputManager->getMouseCoordsInternal();
            auto m     = State::monitorState()->query().vec(g_pInputManager->getMouseCoordsInternal()).run();
            consume    = hypriso->on_mouse_move(0, mouse.x * m->m_scale, mouse.y * m->m_scale);
        }
        // A titlebar or resize edge can start a native interaction in this callback.
        info.cancelled = consume && !hypriso->dnd_active() && !g_layoutManager->dragController()->target();
    }));

    eventListeners.emplace_back(Event::bus()->m_events.input.mouse.button.listen([this](IPointer::SButtonEvent e, Event::SCallbackInfo &info) {
        const bool native_drag = !!g_layoutManager->dragController()->target();
        if (native_tiled_drag_id != -1)
            native_tiled_drag_released = e.state == WL_POINTER_BUTTON_STATE_RELEASED;
        auto consume = false;
        if (hypriso->on_mouse_press) {
            auto mouse = g_pInputManager->getMouseCoordsInternal();
            auto s     = State::monitorState()->query().vec(g_pInputManager->getMouseCoordsInternal()).run()->m_scale;
            consume    = hypriso->on_mouse_press(e.mouse, e.button, e.state, mouse.x * s, mouse.y * s);
        }
        // Still release Mylar's pressed containers, but let Hyprland finish its drag.
        // Never cancel a release for a button Hyprland still considers held, or
        // m_currentlyHeldButtons leaks and locks pointer focus to the active surface.
        const bool held_by_hyprland = e.state == WL_POINTER_BUTTON_STATE_RELEASED &&
            std::ranges::any_of(g_pInputManager->m_currentlyHeldButtons, [&](const auto& held) { return held.button == e.button; });
        info.cancelled = consume && !held_by_hyprland && !hypriso->dnd_active() && !native_drag && !g_layoutManager->dragController()->target();
    }));

    eventListeners.emplace_back(Event::bus()->m_events.input.mouse.axis.listen([this](IPointer::SAxisEvent axisevent, Event::SCallbackInfo &info) {
        bool consume = false;
        if (hypriso->on_scrolled) {
            consume = hypriso->on_scrolled(0, axisevent.source, axisevent.axis, axisevent.relativeDirection, axisevent.delta, axisevent.deltaDiscrete, axisevent.mouse);
        }
        info.cancelled = consume;
    }));

    eventListeners.emplace_back(Event::bus()->m_events.input.keyboard.key.listen([this](IKeyboard::SKeyEvent skeyevent, Event::SCallbackInfo &info) {
        auto consume = false;
        if (hypriso->on_key_press) {
            consume = hypriso->on_key_press(0, skeyevent.keycode, skeyevent.state, skeyevent.updateMods);
        }
        info.cancelled = consume;
    }));

    eventListeners.emplace_back(Event::bus()->m_events.config.reloaded.listen([this]() {
        main_thread([]() {
            hypriso->apply_workspace_settings();
        });
        if (hypriso->on_config_reload) {
            hypriso->on_config_reload();
            
            // Hyprlang::CConfigValue* val = g_pConfigManager->getHyprlangConfigValuePtr("input:follow_mouse");
            // auto f = (Hyprlang::INT*)val->dataPtr();
            // //initial_value = *f;
            // *f = 2;
        }
    }));

    for (auto e : State::workspaceState()->workspaces()) {
        auto hs = new HyprWorkspaces;
        hs->w = e;
        hs->id = unique_id++;
        hs->buffer = g_pHyprRenderer->createFB();
        hs->is_tiling = workspace_tiling_state(mw_workspace_config_name(e.lock()));
        if (std::ranges::find(set->workspace_tiling, mw_workspace_config_name(e.lock()), &SWorkspaceTiling::workspace) == set->workspace_tiling.end())
            remember_workspace_tiling(mw_workspace_config_name(e.lock()), hs->is_tiling);
        hyprspaces.push_back(hs);
        if (hs->is_tiling && on_workspace_tiling_change)
            on_workspace_tiling_change(hs->id, true);
    }
    settings::load_save_settings(true, set);

    eventListeners.emplace_back(Event::bus()->m_events.workspace.createdLate.listen([this](PHLWORKSPACEREF sref) {
        auto s = sref.lock();
        if (!s)
            return;
        for (auto space : hyprspaces)
            if (space->w == s)
                return;
        auto hs = new HyprWorkspaces;
        hs->w = s;
        hs->id = unique_id++;
        hs->buffer = g_pHyprRenderer->createFB();
        hs->is_tiling = workspace_tiling_state(mw_workspace_config_name(s));
        if (std::ranges::find(set->workspace_tiling, mw_workspace_config_name(s), &SWorkspaceTiling::workspace) == set->workspace_tiling.end())
            remember_workspace_tiling(mw_workspace_config_name(s), hs->is_tiling);
        hyprspaces.push_back(hs);
        settings::load_save_settings(true, set);
    }));

    eventListeners.emplace_back(Event::bus()->m_events.workspace.removed.listen([this](PHLWORKSPACEREF sref) {
        // Hyprland drops persistence it didn't set itself (config reloads, monitor changes), which
        // destroys Mylar's fixed workspaces or workspace 1. Put them back once, after the removal settles.
        static bool restore_scheduled = false;
        const auto s = sref.get();
        const bool removed_workspace_one = s && s->numberedID() == 1;
        if ((!set->dynamic_workspaces || removed_workspace_one || !mw_find_workspace_by_raw_id(1)) &&
            !updating_workspace_persistence && !restore_scheduled) {
            restore_scheduled = true;
            main_thread([]() {
                restore_scheduled = false;
                hypriso->apply_workspace_settings();
            });
        }
        if (s)
            for (int i = hyprspaces.size() - 1; i >= 0; i--) {
                auto hs = hyprspaces[i];
                bool remove = false;
                if (!hs->w.lock()) {
                    remove = true;
                } else if (hs->w.get() == s) {
                    remove = true;
                }
                if (remove) {
                    delete hs;
                    hyprspaces.erase(hyprspaces.begin() + i);
                }
            }
    }));
    eventListeners.emplace_back(Event::bus()->m_events.workspace.active.listen([this](PHLWORKSPACE w) {
        if (w)
            w->ready();
        sync_monitor_workspaces(w);
        if (auto ws1 = mw_find_workspace_by_raw_id(1); !ws1 || !mw_workspace_is_persistent(ws1))
            update_workspace_persistence();
        if (hypriso->on_mouse_move) {
            auto mouse = g_pInputManager->getMouseCoordsInternal();
            auto m = State::monitorState()->query().vec(g_pInputManager->getMouseCoordsInternal()).run();
            hypriso->on_mouse_move(0, mouse.x * m->m_scale, mouse.y * m->m_scale);
        }
        if (hypriso->on_workspace_change) {
            for (auto space : hyprspaces) {
                if (space->w == w) {
                    hypriso->on_workspace_change(space->id);
                }
            }
        }
    }));

    eventListeners.emplace_back(Event::bus()->m_events.window.moveToWorkspace.listen([this](PHLWINDOW w, PHLWORKSPACE workspace) {
        // The event precedes monitor assignment and layout target attachment.
        // Do not retain a closed window or apply an obsolete intermediate move.
        main_thread([window_ref = PHLWINDOWREF(w), workspace_ref = PHLWORKSPACEREF(workspace)]() {
            const auto window = window_ref.lock();
            const auto destination = workspace_ref.lock();
            if (!window || !mw_is_mapped(window) || !destination || window->m_workspace != destination)
                return;
            const auto target = window->layoutTarget();
            if (!target || target->space() != destination->space())
                return;
            const int id = get_wid(window);
            if (id != -1 && hypriso->on_window_workspace_change)
                hypriso->on_window_workspace_change(id);
        });
        if (hypriso->on_workspace_windows_change)
            hypriso->on_workspace_windows_change();
    }));
    eventListeners.emplace_back(Event::bus()->m_events.workspace.moveToMonitor.listen([this](PHLWORKSPACE, PHLMONITOR) {
        if (hypriso->on_workspace_windows_change)
            hypriso->on_workspace_windows_change();
    }));

    eventListeners.emplace_back(Event::bus()->m_events.window.active.listen([this](PHLWINDOW p, Desktop::eFocusReason reason) {
        static int last_active_id = -1;
        int next_active_id = -1;
        for (auto h : hyprwindows) {
            if (h->id == last_active_id) {
                h->deco_dirty = true;
                h->thumb_dirty = true;
                h->min_dirty = true;
            }
            if (h->w == p) {
                h->deco_dirty = true;
                h->thumb_dirty = true;
                h->min_dirty = true;
                next_active_id = h->id;
                if (hypriso->on_activated)
                    hypriso->on_activated(h->id);
            }
        }
        if (next_active_id == -1 && last_active_id != -1 && hypriso->on_activated)
            hypriso->on_activated(-1);
        last_active_id = next_active_id;
    }));
    main_thread([]() {
        hypriso->apply_workspace_settings();
    });
}

inline CFunctionHook* g_pOnArrangeMonitors = nullptr;
typedef void (*origArrangeMonitors)(CCompositor *);
void hook_onArrangeMonitors(void* thisptr) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto spe = (CCompositor *) thisptr;
    (*(origArrangeMonitors) g_pOnArrangeMonitors->m_original)(spe);
    // Go through all and check any that no longer exist or that need to exist

    //return;
    for (const auto &m : State::monitorState()->monitors()) {
        bool already_in = false;
        for (auto hm : hyprmonitors) {
            if (hm->m == m) {
                already_in = true;
            }
        }

        if (!already_in) {
            on_open_monitor(m);
        }
    }
    for (int i = hyprmonitors.size() - 1; i >= 0; i--) {
        auto hm = hyprmonitors[i];
        bool in = false;
        for (const auto &m : State::monitorState()->monitors()) {
            if (hm->m == m) {
                in = true;
            }
        }

        if (!in) {
            on_close_monitor(hm->m);
        }
    }
}

void hook_monitor_arrange() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    return;
    static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "arrangeMonitors");
    for (auto m : METHODS) {
        if (m.signature.find("CCompositor") != std::string::npos) {
            g_pOnArrangeMonitors = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_onArrangeMonitors);
            g_pOnArrangeMonitors->hook();
            return;
        }
    }
}

// inline CFunctionHook* g_pOnArrangeLayers = nullptr;
// typedef void (*origArrangeLayers)(CHyprRenderer *, const MONITORID& monitor);
// void hook_onArrangeLayers(void* thisptr, const MONITORID& monitor) {
// #ifdef TRACY_ENABLE
//     ZoneScoped;
// #endif
//     auto spe = (CHyprRenderer *) thisptr;
//     (*(origArrangeLayers)g_pOnArrangeLayers->m_original)(spe, monitor);
// }

void hook_dock_change() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    //g_pHyprRenderer->arrangeLayersForMonitor(m_id);
    static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "arrangeLayersForMonitor");
    // TODO: check if m.address is same as set_rounding even though signature is SurfacePassElement
    for (auto m : METHODS) {
        if (m.signature.find("CHyprRenderer") != std::string::npos) {
            //g_pOnArrangeLayers = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_onArrangeLayers);
            //g_pOnArrangeLayers->hook();
            return;
        }
    }
}

//void CHyprDropShadowDecoration::render(PHLMONITOR pMonitor, float const& a) {
//const auto PWINDOW = m_window.lock();
inline CFunctionHook* g_pOnShadowRender = nullptr;
typedef void (*origShadowRender)(CHyprDropShadowDecoration*, Render::CRenderContext& ctx, PHLMONITOR pMonitor, float const& a, const Render::SWindowRenderPresentation& presentation);
void hook_onShadowRender(void* thisptr, Render::CRenderContext& ctx, PHLMONITOR pMonitor, float const& a, const Render::SWindowRenderPresentation& presentation) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto ptr = (CHyprDropShadowDecoration *) thisptr;
    
    static auto PSHADOWSIZE = CConfigValue<Hyprlang::INT>("decoration:shadow:range");
    // decoration:shadow:enabled is a Bool option: writing through an INT ptr() overflows the heap value
    static auto PSHADOWS = CConfigValue<Config::BOOL>("decoration:shadow:enabled");

    int before = *PSHADOWSIZE;
    bool before_shadows = *PSHADOWS;
    if (auto w = ptr->m_window.lock()) {
        bool has_focus = w == Desktop::focusState()->window();
        if (has_focus) {
            *PSHADOWSIZE.ptr() = (int) (before * 2.3);
        }
        if (hypriso->is_snapped) {
            for (auto h : hyprwindows) {
                if (h->w == w) {
                    if (hypriso->is_snapped(h->id)) {
                        *PSHADOWS.ptr() = false;
                    }
                    break;
                }
            }
        }
    }
    (*(origShadowRender)g_pOnShadowRender->m_original)(ptr, ctx, pMonitor, a, presentation);
    *PSHADOWSIZE.ptr() = before;
    *PSHADOWS.ptr() = before_shadows;
}
 
void hook_shadow_decorations() {
    TRACY_ZONE;
    static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "render");
    for (auto m : METHODS) {
        if (m.signature.find("CHyprDropShadowDecoration") != std::string::npos) {
            g_pOnShadowRender = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_onShadowRender);
            g_pOnShadowRender->hook();
            return;
        }
    }
    
}

void hook_popup_creation_and_destruction();

void onUpdateState(Desktop::View::CWindow *ptr) {
    TRACY_ZONE;
    // void CWindow::onUpdateState(const SBackendStateRequest& request) {
    //     requestClientFullscreen({
    //         .fullscreen        = request.fullscreen,
    //         .maximized         = request.maximized,
    //         .fullscreenMonitor = request.fullscreenMonitor,
    //         .origin            = SClientFullscreenRequest::ORIGIN_BACKEND,
    //     });
    // }


    // std::optional<bool>      requestsFS = ptr->m_xdgSurface ? ptr->m_xdgSurface->m_toplevel->m_state.requestsFullscreen : ptr->m_xwaylandSurface->m_state.requestsFullscreen;
    // std::optional<MONITORID> requestsID = ptr->m_xdgSurface ? ptr->m_xdgSurface->m_toplevel->m_state.requestsFullscreenMonitor : MONITOR_INVALID;
    // std::optional<bool>      requestsMX = ptr->m_xdgSurface ? ptr->m_xdgSurface->m_toplevel->m_state.requestsMaximize : ptr->m_xwaylandSurface->m_state.requestsMaximize;
    // std::optional<bool>      requestsMin = ptr->m_xdgSurface ? ptr->m_xdgSurface->m_toplevel->m_state.requestsMinimize : ptr->m_xwaylandSurface->m_state.requestsMinimize;
    //
    //
    // if (requestsFS.has_value() && !(ptr->m_suppressedEvents & Desktop::View::eSuppressEvents::SUPPRESS_FULLSCREEN)) {
    //     if (requestsID.has_value() && (requestsID.value() != MONITOR_INVALID) && !(ptr->m_suppressedEvents & Desktop::View::eSuppressEvents::SUPPRESS_FULLSCREEN_OUTPUT)) {
    //         if (ptr->m_isMapped) {
    //             const auto monitor = State::monitorState()->query().id(requestsID.value()).run();
    //             Desktop::globalWindowController()->moveWindowToWorkspace(ptr->m_self.lock(), monitor->m_activeWorkspace);
    //             Desktop::focusState()->rawMonitorFocus(monitor);
    //         }
    //
    //         if (!ptr->m_isMapped)
    //             ptr->m_wantsInitialFullscreenMonitor = requestsID.value();
    //     }
    //
    //     bool fs = requestsFS.value();
    //     if (ptr->m_isMapped) {
    //         Fullscreen::controller()->setFullscreenMode(ptr->m_self.lock(), std::nullopt, Fullscreen::FSMODE_FULLSCREEN);
    //         // g_pCompositor->changeWindowFullscreenModeClient(ptr->m_self.lock(), Fullscreen::FSMODE_FULLSCREEN, requestsFS.value());
    //     }
    //
    //     if (!ptr->m_isMapped)
    //         ptr->m_wantsInitialFullscreen = fs;
    // }
    //
    // if (requestsMX.has_value() && !(ptr->m_suppressedEvents & Desktop::View::eSuppressEvents::SUPPRESS_MAXIMIZE)) {
    //     if (ptr->m_isMapped) {
    //         //auto window    = ptr->m_self.lock();
    //         //auto state     = sc<int8_t>(window->m_fullscreenState.client);
    //         //bool maximized = (state & sc<uint8_t>(FSMODE_MAXIMIZED)) != 0;
    //         //g_pCompositor->changeWindowFullscreenModeClient(window, FSMODE_MAXIMIZED, !maximized);
    //     }
    // }
    //
    // if (requestsMX.has_value() || requestsMin.has_value()) {
    //     if (hypriso->on_requests_max_or_min) {
    //         for (auto hw : hyprwindows) {
    //             if (hw->w.get() == ptr) {
    //                 int want = 0; // max
    //                 if (requestsMin.has_value())
    //                     want = 1;
    //                 hypriso->on_requests_max_or_min(hw->id, want);
    //                 break;
    //             }
    //         }
    //     }
    // }
}

inline CFunctionHook* g_pOnUpdateStateHook = nullptr;
typedef void (*origUpdateState)(Desktop::View::CWindow *);
void hook_onUpdateState(void* thisptr) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
#ifdef FORK_WARN
    //void CWindow::onUpdateState() {
    static_assert(false, "[Function Body] Make sure our `onUpdateState` and Hyprland's are synced!");
#endif
    onUpdateState((Desktop::View::CWindow *) thisptr);
}

void hook_maximize_minimize() {
    TRACY_ZONE;
    return;
    {
        static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "onUpdateState");
        for (auto m : METHODS) {
            if (m.signature.find("CWindow") != std::string::npos) {
                g_pOnUpdateStateHook = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_onUpdateState);
                g_pOnUpdateStateHook->hook();
                break;
            }
        }
    }
}

// {"anchors":[{"x":0,"y":1},{"x":0.525,"y":0.4},{"x":1,"y":0}],"controls":[{"x":0.45237856557239087,"y":0.8590353902180988},{"x":0.7485689587985109,"y":0.05514647589789487}]}
static std::vector<float> fadein = { 0, 0.0050000000000000044, 0.01100000000000001, 0.017000000000000015, 0.02300000000000002, 0.030000000000000027, 0.03700000000000003, 0.04500000000000004, 0.052000000000000046, 0.061000000000000054, 0.06999999999999995, 0.07899999999999996, 0.08899999999999997, 0.09899999999999998, 0.10999999999999999, 0.122, 0.135, 0.14800000000000002, 0.16300000000000003, 0.17800000000000005, 0.19399999999999995, 0.21199999999999997, 0.23099999999999998, 0.252, 0.275, 0.30000000000000004, 0.32699999999999996, 0.359, 0.394, 0.43600000000000005, 0.487, 0.554, 0.613, 0.638, 0.661, 0.6839999999999999, 0.7070000000000001, 0.728, 0.748, 0.768, 0.786, 0.804, 0.821, 0.838, 0.853, 0.868, 0.882, 0.895, 0.907, 0.919, 0.9299999999999999, 0.94, 0.949, 0.958, 0.966, 0.973, 0.98, 0.986, 0.991, 0.996 };

float pull(std::vector<float>& fls, float scalar) {
    TRACY_ZONE;
    if (fls.empty())
        return 0.0f; // or throw an exception

    // Clamp scalar between 0 and 1
    scalar = std::clamp(scalar, 0.0f, 1.0f);

    float fIndex = scalar * (fls.size() - 1); // exact position
    int   i0     = static_cast<int>(std::floor(fIndex));
    int   i1     = static_cast<int>(std::ceil(fIndex));

    if (i0 == i1 || i1 >= (int) fls.size()) {
        return fls[i0];
    }

    float t = fIndex - i0; // fraction between the two indices
    return fls[i0] * (1.0f - t) + fls[i1] * t;
}

// {"anchors":[{"x":0,"y":1},{"x":1,"y":0}],"controls":[{"x":0.29521329248987305,"y":-0.027766935560437862}]}
static std::vector<float> zoomin = { 0, 0.05600000000000005, 0.10899999999999999, 0.15800000000000003, 0.20499999999999996, 0.249, 0.29000000000000004, 0.32899999999999996, 0.366, 0.402, 0.43500000000000005, 0.46699999999999997, 0.497, 0.526, 0.554, 0.5800000000000001, 0.605, 0.628, 0.651, 0.673, 0.6930000000000001, 0.7130000000000001, 0.732, 0.749, 0.766, 0.782, 0.798, 0.812, 0.8260000000000001, 0.84, 0.852, 0.864, 0.875, 0.886, 0.896, 0.906, 0.915, 0.923, 0.931, 0.938, 0.945, 0.952, 0.958, 0.963, 0.969, 0.973, 0.978, 0.982, 0.985, 0.988, 0.991, 0.993, 0.995, 0.997, 0.998, 1, 1, 1.001, 1.001, 1.001 };



bool rendered_splash_screen(CBox &monbox, PHLMONITORREF mon) {
    TRACY_ZONE;
    return false;
    // if (previously_seen_instance_signature == g_pCompositor->m_instanceSignature)
    //     return false;
    // for (auto h : hyprmonitors) {
    //     if (h->m == mon) {
    //         auto current = get_current_time_in_ms();
    //         long delta = current - h->creation_time;
    //         if (h->first && delta > 2000) {
    //             h->first = false;
    //             const char* home = std::getenv("HOME");
    //             if (home) {
    //                 std::filesystem::path filepath = std::filesystem::path(home) / ".config/mylar/chime.wav";
    //                 system(fz("mpv \"{}\" &", filepath.string()).c_str());
    //             }
    //         }
    //         float scalar = (delta - 3000.0f) / 1000.0f;
    //         if (scalar < 1.0) {
    //             CBox box = {0, 0, h->m->m_transformedSize.x, h->m->m_transformedSize.x};
    //             CHyprColor color = {1, 1, 1, .04f * (1.0f - pull(fadein, scalar))};
    //             CHyprOpenGLImpl::SRectRenderData rectdata;
    //             auto region = new CRegion(box);
    //             rectdata.damage = region;
    //             rectdata.blur = false;
    //             rectdata.blurA = 1.0;
    //             rectdata.round = 0;
    //             rectdata.roundingPower = 2.0f;
    //             rectdata.xray = false;
    //             color = {0, 0, 0, 1.0f * (1.0f - pull(fadein, scalar))};
    //             Render::GL::g_pHyprOpenGL->renderRect(box, color, rectdata);
    //             /*auto pancake_scalar = pull(zoomin, scalar * 3);
    //             auto sfactor = 200;
    //             monbox.y += sfactor * (1.0f - pancake_scalar);
    //             monbox.h -= sfactor * 2 * (1.0f - pancake_scalar);
    //             */
    //             monbox.scaleFromCenter(1.0 + (0.05 * (1.0 - pull(zoomin, scalar))));
    //             hypriso->damage_entire(h->id);
    //             return true;
    //         }
    //     }
    // }

    return false;
}

// void monitor_finish(CHyprOpenGLImpl *ptr) {
//     static auto PZOOMDISABLEAA = CConfigValue<Hyprlang::INT>("cursor:zoom_disable_aa");
//
//     TRACY_GPU_ZONE("RenderEnd");
//
//     // end the render, copy the data to the main framebuffer
//     if LIKELY (ptr->m_offloadedFramebuffer) {
//         ptr->context().m_data.damage = ptr->context().m_data.finalDamage;
//         ptr->pushMonitorTransformEnabled(true);
//
//         CBox monbox = {0, 0, ptr->context().m_data.pMonitor->m_transformedSize.x, ptr->context().m_data.pMonitor->m_transformedSize.y};
//
//         bool rendering_splash = false;
//         if (!rendered_splash_screen(monbox, ptr->context().m_data.pMonitor)) {
//             if LIKELY (g_pHyprRenderer->m_renderMode == RENDER_MODE_NORMAL && ptr->context().m_data.mouseZoomFactor == 1.0f)
//                 ptr->context().m_data.pMonitor->m_zoomController.m_resetCameraState = true;
//             ptr->context().m_data.pMonitor->m_zoomController.applyZoomTransform(monbox, ptr->context().m_data);
//         } else {
//             rendering_splash = true;
//         }
//
//         ptr->m_applyFinalShader = !ptr->context().m_data.blockScreenShader;
//         if UNLIKELY (ptr->context().m_data.mouseZoomFactor != 1.F && ptr->context().m_data.mouseZoomUseMouse && *PZOOMDISABLEAA)
//             ptr->context().m_data.useNearestNeighbor = true;
//
//         if (rendering_splash)
//             ptr->context().m_data.useNearestNeighbor = false;
//
//         // copy the damaged areas into the mirror buffer
//         // we can't use the offloadFB for mirroring, as it contains artifacts from blurring
//         if UNLIKELY (!ptr->context().m_data.pMonitor->m_mirrors.empty() && !ptr->m_fakeFrame)
//             ptr->saveBufferForMirror(monbox);
//
//         ptr->context().m_data.outFB->bind();
//         ptr->blend(false);
//
//         if LIKELY (ptr->m_finalScreenShader->program() < 1 && !g_pHyprRenderer->m_crashingInProgress)
//             ptr->renderTexturePrimitive(ptr->context().m_data.pCurrentMonData->offloadFB.getTexture(), monbox);
//         else
//             ptr->renderTexture(ptr->context().m_data.pCurrentMonData->offloadFB.getTexture(), monbox, {});
//
//         ptr->blend(true);
//
//         ptr->context().m_data.useNearestNeighbor = false;
//         ptr->m_applyFinalShader              = false;
//         ptr->popMonitorTransformEnabled();
//     }
//
//     // invalidate our render FBs to signal to the driver we don't need them anymore
//     ptr->context().m_data.pCurrentMonData->mirrorFB.bind();
//     ptr->context().m_data.pCurrentMonData->mirrorFB.invalidate({GL_STENCIL_ATTACHMENT, GL_COLOR_ATTACHMENT0});
//     ptr->context().m_data.pCurrentMonData->mirrorSwapFB.bind();
//     ptr->context().m_data.pCurrentMonData->mirrorSwapFB.invalidate({GL_STENCIL_ATTACHMENT, GL_COLOR_ATTACHMENT0});
//     ptr->context().m_data.pCurrentMonData->offloadFB.bind();
//     ptr->context().m_data.pCurrentMonData->offloadFB.invalidate({GL_STENCIL_ATTACHMENT, GL_COLOR_ATTACHMENT0});
//     ptr->context().m_data.pCurrentMonData->offMainFB.bind();
//     ptr->context().m_data.pCurrentMonData->offMainFB.invalidate({GL_STENCIL_ATTACHMENT, GL_COLOR_ATTACHMENT0});
//     // reset our data
//     ptr->context().m_data.pMonitor.reset();
//     ptr->context().m_data.mouseZoomFactor   = 1.f;
//     ptr->context().m_data.mouseZoomUseMouse = true;
//     ptr->context().m_data.blockScreenShader = false;
//     ptr->context().m_data.currentFB         = nullptr;
//     ptr->context().m_data.mainFB            = nullptr;
//     ptr->context().m_data.outFB             = nullptr;
//     ptr->popMonitorTransformEnabled();
//
//     // if we dropped to offMain, release it now.
//     // if there is a plugin constantly using it, this might be a bit slow,
//     // but I haven't seen a single plugin yet use these, so it's better to drop a bit of vram.
//     if UNLIKELY (ptr->context().m_data.pCurrentMonData->offMainFB.isAllocated())
//         ptr->context().m_data.pCurrentMonData->offMainFB.release();
//
//     static const auto GLDEBUG = CConfigValue<Hyprlang::INT>("debug:gl_debugging");
//
//     if (*GLDEBUG) {
//     // check for gl errors
//     const GLenum ERR = glGetError();
//
//         if UNLIKELY (ERR == GL_CONTEXT_LOST) /* We don't have infra to recover from this */
//         RASSERT(false, "glGetError at Opengl::end() returned GL_CONTEXT_LOST. Cannot continue until proper GPU reset handling is implemented.");
//     }
// }

// inline CFunctionHook* g_pOnMonitorEndHook = nullptr;
// typedef void (*origMonitorEnd)(CHyprOpenGLImpl *);
// void hook_onMonitorEnd(void* thisptr) {
// #ifdef TRACY_ENABLE
//     ZoneScoped;
// #endif
// #ifdef FORK_WARN
//     static_assert(false, "[Function Body] Make sure our `CHyprOpenGLImpl::end` and Hyprland's are synced!");
// #endif
//     monitor_finish((CHyprOpenGLImpl *) thisptr);
// }

// void hook_monitor_render() {
//     if (true) {
//         static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "end");
//         for (auto m : METHODS) {
//             if (m.demangled.find("CHyprOpenGLImpl::end") != std::string::npos) {
//                 g_pOnMonitorEndHook = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_onMonitorEnd);
//                 g_pOnMonitorEndHook->hook();
//                 break;
//             }
//         }
//     }
// }

std::string get_previous_instance_signature() {
    TRACY_ZONE;
    std::string previous = "";
    // Resolve $HOME
    const char* home = std::getenv("HOME");
    if (!home)
        return previous;

    std::filesystem::path filepath = std::filesystem::path(home) / ".config/mylar/last_seen_instance_signature.txt";
    std::filesystem::create_directories(filepath.parent_path());

    {
        std::ifstream file(filepath);
        if (file) {
            std::string line;
            std::getline(file, line);
            previous = line;
        }
    }

    {
        std::ofstream out(filepath, std::ios::trunc);
        if (!out)
            return previous;
        out << g_pCompositor->m_instanceSignature << "\n";
    }

    return previous; 
}

SBoxExtents screenshot_window_with_decos(SP<Render::IFramebuffer> buffer, PHLWINDOW w);

void HyprIso::set_animate_to_dock(int id, bool state) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            hw->animate_to_dock = state;
            return;
        }
    }
}

void HyprIso::screenshot_min(int id) {
    TRACY_ZONE;
    for (auto w : Desktop::windowState()->windows()) {
        for (auto hw : hyprwindows) {
            if (hw->id == id) {
                if (hw->w == w && hw->w->m_monitor) {
                    if (!hw->min_fb)
                        hw->min_fb = g_pHyprRenderer->createFB();
                    const auto snapshotExtents = screenshot_window_with_decos(hw->min_fb, hw->w);
                    auto snapshotBounds = w->getWindowMainSurfaceBox();
                    snapshotBounds.addExtents(snapshotExtents);
                    glActiveTexture(GL_TEXTURE0);
                    auto tex = hw->min_fb->getTexture();
                    tex->bind();
                    glGenerateMipmap(GL_TEXTURE_2D);
                    tex->unbind();
                    
                    hw->w_min_mon = {0, 0, hw->w->m_monitor->m_pixelSize.x, hw->w->m_monitor->m_pixelSize.y};
                    hw->w_min_size = tobounds(snapshotBounds);
                    hw->w_min_size.x -= hw->w->m_monitor->m_position.x;
                    hw->w_min_size.y -= hw->w->m_monitor->m_position.y;
                    hw->w_min_size.scale(w->m_monitor->m_scale);
                    hw->w_min_raw = tobounds(snapshotBounds);
                    hw->w_min_raw.x -= hw->w->m_monitor->m_position.x;
                    hw->w_min_raw.y -= hw->w->m_monitor->m_position.y;
                    hw->min_dirty = false;
                }
            }
        }
    }
}

inline CFunctionHook* g_pOnSetHiddenHook = nullptr;
typedef void (*origSetHidden)(Desktop::View::CWindow *, bool);
void hook_onSetHidden(void* thisptr, bool state) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
#ifdef FORK_WARN
    static_assert(false, "[Function Body] Make sure our `CHyprOpenGLImpl::end` and Hyprland's are synced!");
#endif
    auto w = (Desktop::View::CWindow *) thisptr;
    for (auto hw : hyprwindows) {
        if  (hw->w.get() == w) {
            if (state) {
                // set to hide
                if (!hw->min_fb)
                    hw->min_fb = g_pHyprRenderer->createFB();
                const auto snapshotExtents = screenshot_window_with_decos(hw->min_fb, hw->w);
                auto snapshotBounds = w->getWindowMainSurfaceBox();
                snapshotBounds.addExtents(snapshotExtents);
                glActiveTexture(GL_TEXTURE0);
                auto tex = hw->min_fb->getTexture();
                tex->bind();
                glGenerateMipmap(GL_TEXTURE_2D);
                tex->unbind();
 
                hw->w_min_mon = {0, 0, hw->w->m_monitor->m_pixelSize.x, hw->w->m_monitor->m_pixelSize.y};
                hw->w_min_size = tobounds(snapshotBounds);
                hw->w_min_size.x -= hw->w->m_monitor->m_position.x;
                hw->w_min_size.y -= hw->w->m_monitor->m_position.y;
                hw->w_min_size.scale(w->m_monitor->m_scale);
                hw->w_min_raw = tobounds(snapshotBounds);
                hw->w_min_raw.x -= hw->w->m_monitor->m_position.x;
                hw->w_min_raw.y -= hw->w->m_monitor->m_position.y;
                hw->min_dirty = false;
            } else {
                // set to show
                hw->unminize_start = get_current_time_in_ms();
            }
        }
    }
    (*(origSetHidden)g_pOnSetHiddenHook->m_original)(w, state);
}

void hook_hidden_state_change() {
    TRACY_ZONE;
#ifdef FORK_WARN
    static_assert(false, "[Function Body] Make sure our `CWindow::setHidden(bool)` and Hyprland's are synced!");
#endif

    static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "setHidden");
    for (auto m : METHODS) {
        if (m.demangled.find("CWindow::setHidden") != std::string::npos) {
            g_pOnSetHiddenHook = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_onSetHidden);
            g_pOnSetHiddenHook->hook();
            break;
        }
    }
}

// Only the toplevel surface's commits are listened to per window, but apps
// like Firefox present video through subsurfaces whose commits never touch
// the toplevel. Mark the owning window's thumbnails dirty for those too, so
// live captures (overview, alt-tab, ...) keep up with the video.
inline CFunctionHook* g_pOnSubsurfaceCommitHook = nullptr;
typedef void (*origSubsurfaceCommit)(Desktop::View::CSubsurface *);
void hook_onSubsurfaceCommit(void* thisptr) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto ss = (Desktop::View::CSubsurface *) thisptr;
    auto wl = ss->wlSurface();
    SP<CWLSurfaceResource> top = wl ? wl->resource() : nullptr;
    for (int depth = 0; depth < 32 && top && top->m_role && top->m_role->role() == SURFACE_ROLE_SUBSURFACE; depth++) {
        auto sub = ((CSubsurfaceRole *) top->m_role.get())->m_subsurface.lock();
        top = sub ? sub->m_parent.lock() : nullptr;
    }
    if (top) {
        for (auto hw : hyprwindows) {
            if (mw_backend_valid(hw->w) && mw_window_surface(hw->w) == top) {
                hw->deco_dirty = true;
                hw->thumb_dirty = true;
                hw->min_dirty = true;
                break;
            }
        }
    }
    (*(origSubsurfaceCommit)g_pOnSubsurfaceCommitHook->m_original)(ss);
}

void hook_subsurface_commit() {
    TRACY_ZONE;
    static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "onCommit");
    for (auto m : METHODS) {
        if (m.demangled.find("CSubsurface::onCommit") != std::string::npos && m.demangled.find("clone") == std::string::npos) {
            g_pOnSubsurfaceCommitHook = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_onSubsurfaceCommit);
            g_pOnSubsurfaceCommitHook->hook();
            break;
        }
    }
}

// Touchpad names the generated config has per-device rules for. Checked again
// when the pointer list changes so a touchpad plugged in later gets its speed.
static std::vector<std::string> written_touchpads;
static size_t seen_pointer_count = (size_t) -1;

static std::vector<std::string> current_touchpads() {
    TRACY_ZONE;
    std::vector<std::string> touchpads;
    if (!g_pInputManager)
        return touchpads;
    for (const auto &pointer : g_pInputManager->m_pointers) {
        if (!pointer || !pointer->m_isTouchpad || pointer->m_hlName.empty())
            continue;
        if (std::find(touchpads.begin(), touchpads.end(), pointer->m_hlName) == touchpads.end())
            touchpads.push_back(pointer->m_hlName);
    }
    return touchpads;
}

static void check_touchpads_changed() {
    TRACY_ZONE;
    if (!g_pInputManager || g_pInputManager->m_pointers.size() == seen_pointer_count)
        return;
    seen_pointer_count = g_pInputManager->m_pointers.size();
    if (current_touchpads() != written_touchpads)
        later(0, [](Timer *) { hypriso->generate_mylar_hyprland_config(); });
}

static std::string lua_string(const std::string& value) {
    TRACY_ZONE;
    std::string result = "\"";
    for (const unsigned char c : value) {
        if (c == '\\' || c == '"') {
            result += '\\';
            result += c;
        } else if (c < 32 || c == 127)
            result += std::format("\\{:03d}", c);
        else
            result += c;
    }
    return result + "\"";
}

static std::string monitor_lua(const MylarMonitor& monitor) {
    TRACY_ZONE;
    std::string out = "hl.monitor({\n";
    out += "    output = " + lua_string(monitor.output) + ",\n";
    out += std::format("    disabled = {},\n", monitor.disabled ? "true" : "false");
    out += "    mode = " + lua_string(monitor.mode) + ",\n";
    out += "    scale = " + lua_string(monitor.scale) + ",\n";
    out += std::format("    transform = {},\n", monitor.transform);
    out += "    position = " + lua_string(monitor.position) + ",\n";
    if (!monitor.mirror.empty())
        out += "    mirror = " + lua_string(monitor.mirror) + ",\n";
    out += std::format("    bitdepth = {},\n", monitor.bitdepth);
    out += "    cm = " + lua_string(monitor.cm) + ",\n";
    out += "    sdr_eotf = " + lua_string(monitor.sdr_eotf) + ",\n";
    out += std::format("    vrr = {},\n", monitor.vrr);
    if (!monitor.icc.empty())
        out += "    icc = " + lua_string(monitor.icc) + ",\n";
    out += std::format("    reserved_area = {},\n", monitor.reserved_area);
    out += std::format("    supports_wide_color = {},\n", monitor.supports_wide_color);
    out += std::format("    supports_hdr = {},\n", monitor.supports_hdr);
    out += std::format("    sdrbrightness = {},\n", monitor.sdrbrightness);
    out += std::format("    sdrsaturation = {},\n", monitor.sdrsaturation);
    out += std::format("    sdr_min_luminance = {},\n", monitor.sdr_min_luminance);
    out += std::format("    sdr_max_luminance = {},\n", monitor.sdr_max_luminance);
    out += std::format("    min_luminance = {},\n", monitor.min_luminance);
    out += std::format("    max_luminance = {},\n", monitor.max_luminance);
    out += std::format("    max_avg_luminance = {},\n", monitor.max_avg_luminance);
    out += "})\n";
    return out;
}

static std::string default_conf() {
    TRACY_ZONE;
std::string prefix = R"END(
-- THIS FILE IS AUTOGENERATED, DO NOT MODIFY
-- USE ~/.config/mylar/user.lua
                        
)END";

std::string base = prefix + R"END(

-- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- --
-- AUTOGENERATED HYPRLAND CONFIG.                        --
-- EDIT THIS CONFIG ACCORDING TO THE WIKI INSTRUCTIONS.  --
-- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- --

hl.config({ autogenerated = false }) -- remove this line to remove the warning

-- This is an example Hyprland Lua config file.
-- Refer to the wiki for more information.
-- https://wiki.hypr.land/Configuring/Start/

-- Please note not all available settings / options are set here.
-- For a full list, see the wiki

-- You can (and should!!) split this configuration into multiple files
-- Create your files separately and then require them like this:
-- require("myColors")


---------------------
---- MY PROGRAMS ----
---------------------

-- Set programs that you use
local terminal    = "alacritty"
local fileManager = "dolphin"
local menu        = "wofi --show run"


-------------------
---- AUTOSTART ----
-------------------

-- See https://wiki.hypr.land/Configuring/Basics/Autostart/

-- Autostart necessary processes (like notifications daemons, status bars, etc.)
-- Or execute your favorite apps at launch like this:
--
-- hl.on("hyprland.start", function () 
--   hl.exec_cmd(terminal)
--   hl.exec_cmd("nm-applet")
--   hl.exec_cmd("waybar & hyprpaper & firefox")
-- end)


-------------------------------
---- ENVIRONMENT VARIABLES ----
-------------------------------

-- See https://wiki.hypr.land/Configuring/Advanced-and-Cool/Environment-variables/

hl.env("XCURSOR_SIZE", "24")
hl.env("HYPRCURSOR_SIZE", "24")



-----------------------
----- PERMISSIONS -----
-----------------------

-- See https://wiki.hypr.land/Configuring/Advanced-and-Cool/Permissions/
-- Please note permission changes here require a Hyprland restart and are not applied on-the-fly
-- for security reasons

-- hl.permission("/usr/(bin|local/bin)/grim", "screencopy", "allow")
-- hl.permission("/usr/(lib|libexec|lib64)/xdg-desktop-portal-hyprland", "screencopy", "allow")
-- hl.permission("/usr/(bin|local/bin)/hyprpm", "plugin", "allow")


-----------------------
---- LOOK AND FEEL ----
-----------------------

-- Refer to https://wiki.hypr.land/Configuring/Basics/Variables/
hl.config({
    general = {
        border_size = 1,

        col = {
            active_border   = "rgba(a9a9a9aa)",
            inactive_border = "rgba(595959aa)",
        },

        -- Set to true to enable resizing windows by clicking and dragging on borders and gaps
        resize_on_border = false,

        -- Please see https://wiki.hypr.land/Configuring/Advanced-and-Cool/Tearing/ before you turn this on
        allow_tearing = false,
    },

    decoration = {
        rounding       = 6,
        rounding_power = 2,

        -- Change transparency of focused and unfocused windows
        active_opacity   = 1.0,
        inactive_opacity = 1.0,

        shadow = {
            enabled      = true,
            range        = 10,
            render_power = 2,
            color        = 0x38000000,
        },
    },

    animations = {
        enabled = true,
    },
})

-- Default curves and animations, see https://wiki.hypr.land/Configuring/Advanced-and-Cool/Animations/
hl.curve("easeOutQuint",   { type = "bezier", points = { {0.23, 1},    {0.32, 1}    } })
hl.curve("easeInOutCubic", { type = "bezier", points = { {0.65, 0.05}, {0.36, 1}    } })
hl.curve("linear",         { type = "bezier", points = { {0, 0},       {1, 1}       } })
hl.curve("almostLinear",   { type = "bezier", points = { {0.5, 0.5},   {0.75, 1}    } })
hl.curve("quick",          { type = "bezier", points = { {0.15, 0},    {0.1, 1}     } })

-- Default springs
hl.curve("easy",           { type = "spring", mass = 1, stiffness = 578.5, dampening = 67.9 })

hl.animation({ leaf = "global",        enabled = true,  speed = 10,   bezier = "default" })
hl.animation({ leaf = "border",        enabled = true,  speed = 5.39, bezier = "easeOutQuint" })
hl.animation({ leaf = "windows",       enabled = true,  speed = 4.79, spring = "easy" })
hl.animation({ leaf = "windowsIn",     enabled = true,  speed = 4.1,  spring = "easy",         style = "popin 87%" })
hl.animation({ leaf = "windowsOut",    enabled = true,  speed = 1.49, bezier = "linear",       style = "popin 87%" })
hl.animation({ leaf = "fadeIn",        enabled = true,  speed = 1.73, bezier = "almostLinear" })
hl.animation({ leaf = "fadeOut",       enabled = true,  speed = 1.46, bezier = "almostLinear" })
hl.animation({ leaf = "fade",          enabled = true,  speed = 3.03, bezier = "quick" })
hl.animation({ leaf = "layers",        enabled = true,  speed = 3.81, bezier = "easeOutQuint" })
hl.animation({ leaf = "layersIn",      enabled = true,  speed = 4,    bezier = "easeOutQuint", style = "fade" })
hl.animation({ leaf = "layersOut",     enabled = true,  speed = 1.5,  bezier = "linear",       style = "fade" })
hl.animation({ leaf = "fadeLayersIn",  enabled = true,  speed = 1.79, bezier = "almostLinear" })
hl.animation({ leaf = "fadeLayersOut", enabled = true,  speed = 1.39, bezier = "almostLinear" })
hl.animation({ leaf = "workspaces",    enabled = false,  speed = 1.94, bezier = "almostLinear", style = "fade" })
hl.animation({ leaf = "workspacesIn",  enabled = false,  speed = 1.21, bezier = "almostLinear", style = "fade" })
hl.animation({ leaf = "workspacesOut", enabled = false,  speed = 1.94, bezier = "almostLinear", style = "fade" })
hl.animation({ leaf = "zoomFactor",    enabled = true,  speed = 7,    bezier = "quick" })

-- Ref https://wiki.hypr.land/Configuring/Basics/Workspace-Rules/
-- "Smart gaps" / "No gaps when only"
-- uncomment all if you wish to use that.
-- hl.workspace_rule({ workspace = "w[tv1]", gaps_out = 0, gaps_in = 0 })
-- hl.workspace_rule({ workspace = "f[1]",   gaps_out = 0, gaps_in = 0 })
-- hl.window_rule({
--     name  = "no-gaps-wtv1",
--     match = { float = false, workspace = "w[tv1]" },
--     border_size = 0,
--     rounding    = 0,
-- })
-- hl.window_rule({
--     name  = "no-gaps-f1",
--     match = { float = false, workspace = "f[1]" },
--     border_size = 0,
--     rounding    = 0,
-- })

-- See https://wiki.hypr.land/Configuring/Layouts/Dwindle-Layout/ for more
hl.config({
    dwindle = {
        preserve_split = true, -- You probably want this
    },
})

-- See https://wiki.hypr.land/Configuring/Layouts/Master-Layout/ for more
-- Tuned to behave like dwm's tile layout: one master on the left taking 55%,
-- new windows become the master and push the old master to the top of the stack.
hl.config({
    master = {
        new_status = "master",
        new_on_top = true,
        new_on_active = "none",
        mfact = 0.55,
        orientation = "left",
        allow_small_split = false,
        smart_resizing = false,
        always_keep_position = false,
        focus_master_on_close = false,
    },
})


-- See https://wiki.hypr.land/Configuring/Layouts/Scrolling-Layout/ for more
hl.config({
    scrolling = {
        fullscreen_on_one_column = true,
    },
})

----------------
----  MISC  ----
----------------

hl.config({
    misc = {
        force_default_wallpaper = 1,    -- Set to 0 or 1 to disable the anime mascot wallpapers
        disable_hyprland_logo   = true, -- If true disables the random hyprland logo / anime girl background. :(
        disable_splash_rendering = true,
    },
})


---------------
---- INPUT ----
---------------

hl.config({
    input = {
        kb_layout  = "us",
        kb_variant = "",
        kb_model   = "",
        kb_options = "",
        kb_rules   = "",

        follow_mouse = 2,

        sensitivity = 0, -- -1.0 - 1.0, 0 means no modification.

        touchpad = {
            --natural_scroll = false,
        },
    },
})


hl.config({
    cursor = {
        zoom_disable_aa = true,
        no_warps = true,
        zoom_rigid = false,
        zoom_detached_camera = true,
    }
})

hl.config({
    ecosystem = {
		no_update_news = true,
		no_donation_nag = true,
    }
})

hl.config({
    debug = {
		disable_scale_checks = true,
		damage_blink = false,
    }
})

-- Example per-device config
-- See https://wiki.hypr.land/Configuring/Advanced-and-Cool/Devices/ for more
hl.device({
    name        = "epic-mouse-v1",
    sensitivity = -0.5,
})


---------------------
---- KEYBINDINGS ----
---------------------

local mainMod = "ALT" -- Sets "Windows" key as main modifier

-- Keyboard shortcuts are generated from the Shortcuts settings page (see shortcuts.cpp)

-- Scroll through existing workspaces with mainMod + scroll
hl.bind(mainMod .. " + mouse_down", hl.dsp.focus({ workspace = "e+1" }))
hl.bind(mainMod .. " + mouse_up",   hl.dsp.focus({ workspace = "e-1" }))

-- Move/resize windows with mainMod + LMB/RMB and dragging
hl.bind(mainMod .. " + mouse:272", hl.dsp.window.drag(),   { mouse = true })
hl.bind(mainMod .. " + mouse:273", hl.dsp.window.resize(), { mouse = true })



--------------------------------
---- WINDOWS AND WORKSPACES ----
--------------------------------

-- See https://wiki.hypr.land/Configuring/Basics/Window-Rules/
-- and https://wiki.hypr.land/Configuring/Basics/Workspace-Rules/

-- Example window rules that are useful

local suppressMaximizeRule = hl.window_rule({
    -- Ignore maximize requests from all apps. You'll probably like this.
    name  = "suppress-maximize-events",
    match = { class = ".*" },

    suppress_event = "maximize",
})
-- suppressMaximizeRule:set_enabled(false)

hl.window_rule({
    -- Fix some dragging issues with XWayland
    name  = "fix-xwayland-drags",
    match = {
        class      = "^$",
        title      = "^$",
        xwayland   = true,
        float      = true,
        fullscreen = false,
        pin        = false,
    },

    no_focus = true,
})

-- Layer rules also return a handle.
-- local overlayLayerRule = hl.layer_rule({
--     name  = "no-anim-overlay",
--     match = { namespace = "^my-overlay$" },
--     no_anim = true,
-- })
-- overlayLayerRule:set_enabled(false)

-- Hyprland-run windowrule
hl.window_rule({
    name  = "move-hyprland-run",
    match = { class = "hyprland-run" },

    move  = "20 monitor_h-120",
    float = true,
})

--hl.on("hyprland.start", function () 
    --hl.exec_cmd("xrdb -merge ~/.Xresources")
--end)

--hl.config({
--    plugin = {
--        mylardesktop = {
--            sel_border_color = "rgba(5fffe5aa)",
--            sel_color = "rgba(5fffe544)",
--        }
--    }
--})

hl.layer_rule({
    blur = true,

    hl.layer_rule({ match = { namespace = "Dock" }, blur = true })
})






hl.config({ input = { float_switch_override_focus = false } })

hl.gesture({ fingers = 3, direction = "pinch", action = "cursorZoom", zoom_level = 1.0, mode = "live" })




)END";



    const std::string cursor_theme = set->cursor_theme.empty() ? "rose-pine-hyprcursor" : set->cursor_theme;
    base += "hl.env(\"HYPRCURSOR_THEME\", " + lua_string(cursor_theme) + ")\n";
    base += "hl.env(\"XCURSOR_THEME\", " + lua_string(cursor_theme) + ")\n";
    base += "hl.config({ xwayland = { force_zero_scaling = " + std::string(set->xwayland_force_zero_scaling ? "true" : "false") + " } })\n\n";

    // Tiling workspaces paint the active border with Hyprland's default
    // cyan-to-green gradient so tiling mode is easy to spot; floating
    // workspaces keep the regular active border.
    const std::string floating_border = set->active_window_border_hint ? "\"rgba(a9a9a9aa)\"" : "\"rgba(595959aa)\"";
    const std::string tiling_border = "\"rgba(33ccffee) rgba(00ff99ee) 45deg\"";

    // The fallback covers workspaces that have not been created yet.
    const bool default_tiling = set->new_workspace_is_tiling;
    base += "hl.window_rule({ name = \"float-default\", match = { class = \".*\" }, float = ";
    base += default_tiling ? "false" : "true";
    if (default_tiling)
        base += ", border_color = " + tiling_border;
    base += " })\n\n";
    for (const auto& workspace : set->workspace_tiling) {
        const bool tiling = workspace.is_tiling;
        base += "hl.window_rule({\n    name = " + lua_string("float-" + workspace.workspace)
            + ",\n    match = { workspace = " + lua_string(workspace.workspace)
            + " },\n    float = " + (tiling ? "false" : "true") + ",\n";
        // A floating workspace only needs an explicit color to undo the
        // fallback rule's accent border.
        if (tiling)
            base += "    border_color = " + tiling_border + ",\n";
        else if (default_tiling)
            base += "    border_color = " + floating_border + ",\n";
        base += "})\n\n";
    }

    base += "hl.config({ general = { col = { active_border = " + floating_border + " } } })\n\n";

    const char *tiling_layout = set->tiling_layout == "Scrolling" ? "scrolling" : "master";
    base += std::string("hl.config({ general = { layout = \"") + tiling_layout + "\" } })\n\n";

    const int window_gap = std::clamp(set->tiling_window_gap, 0, 32);
    base += "hl.config({ general = { gaps_in = " + std::to_string(window_gap)
        + ", gaps_out = " + std::to_string(window_gap) + " } })\n\n";

    {
        auto fmt_float = [](float v) {
            std::ostringstream ss;
            ss.imbue(std::locale::classic());
            ss << std::fixed << std::setprecision(4) << v;
            return ss.str();
        };
        static const std::array<const char *, 11> valid_variants = {
            "kawase", "frost", "ripple", "drops", "water",
            "fluid_jar", "prism", "heat_shimmer", "acrylic", "aurora", "haze"
        };
        std::string variant = "kawase";
        for (const char *v : valid_variants) {
            if (set->blur_variant == v) {
                variant = v;
                break;
            }
        }
        base += "hl.config({\n"
                "    decoration = {\n"
                "        blur = {\n"
                "            enabled = " + std::string(set->blur_enabled ? "true" : "false") + ",\n"
                "            variant = " + lua_string(variant) + ",\n"
                "            size = " + std::to_string(std::clamp(set->blur_size, 0, 100)) + ",\n"
                "            passes = " + std::to_string(std::clamp(set->blur_passes, 0, 10)) + ",\n"
                "            noise = " + fmt_float(std::clamp(set->blur_noise, 0.0f, 1.0f)) + ",\n"
                "            contrast = " + fmt_float(std::clamp(set->blur_contrast, 0.0f, 2.0f)) + ",\n"
                "            brightness = " + fmt_float(std::clamp(set->blur_brightness, 0.0f, 2.0f)) + ",\n"
                "            vibrancy = " + fmt_float(std::clamp(set->blur_vibrancy, 0.0f, 1.0f)) + ",\n"
                "            vibrancy_darkness = " + fmt_float(std::clamp(set->blur_vibrancy_darkness, 0.0f, 1.0f)) + ",\n"
                "            ignore_opacity = " + std::string(set->blur_ignore_opacity ? "true" : "false") + ",\n"
                "            xray = " + std::string(set->blur_xray ? "true" : "false") + ",\n"
                "            popups = " + std::string(set->blur_popups ? "true" : "false") + ",\n"
                "            special = " + std::string(set->blur_special ? "true" : "false") + ",\n"
                "        },\n"
                "    },\n"
                "})\n\n";
    }

    // A nested session's output is named WAYLAND-<n> (or X11-<n>) and <n>
    // isn't stable between runs, so a rule saved for WAYLAND-1 would miss
    // WAYLAND-2 and fall back to auto. The latest saved nested config is
    // written for every likely name so the chosen scale always sticks.
    const MylarMonitor *nested = nullptr;
    for (const auto& hm : set->monitors)
        if (is_nested_output(hm.output))
            nested = &hm;
    for (const auto& hm : set->monitors) {
        if (hm.output.empty() || is_nested_output(hm.output))
            continue;
        base += monitor_lua(hm);
        base += "\n";
    }
    if (nested) {
        const std::string prefix = nested->output.substr(0, nested->output.find('-') + 1);
        for (int i = 1; i <= 9; i++) {
            MylarMonitor copy = *nested;
            copy.output       = prefix + std::to_string(i);
            base += monitor_lua(copy);
            base += "\n";
        }
    }

    // Mice use the global sensitivity. Touchpads get their own speed and
    // acceleration through per-device rules: the global accel_profile only
    // accepts the bare words adaptive/flat/custom, so a "custom <points>"
    // profile is a Lua config error there, while hl.device takes it as is.
    auto speed_to_sensitivity = [](float speed) {
        return std::to_string(std::clamp(std::max((speed * 2.0f) - 1.0f, -0.7f), -1.0f, 1.0f));
    };
    base += "hl.config({ input = { sensitivity = " + speed_to_sensitivity(set->mouse_speed) + " }})\n\n";

    std::string touchpad_accel;
    if (set->touchpad_acceleration_curve == "Custom")
        touchpad_accel = "custom 0.5351446139 0.000 0.252 0.503 0.824 1.203 1.581 1.960 2.338 2.888 3.463 4.038 4.613 5.187 5.762 6.337 6.912 7.487 8.061 8.636 9.211 13.786 18.360 27.935 33.123";
    else if (set->touchpad_acceleration_curve == "Flat")
        touchpad_accel = "flat";
    else
        touchpad_accel = "adaptive";
    {
        written_touchpads = current_touchpads();
        if (g_pInputManager)
            seen_pointer_count = g_pInputManager->m_pointers.size();
        for (const auto &name : written_touchpads) {
            base += "hl.device({ name = " + lua_string(name)
                + ", sensitivity = " + speed_to_sensitivity(set->touchpad_speed)
                + ", accel_profile = " + lua_string(touchpad_accel) + " })\n\n";
        }
    }

    if (set->primary_mouse_button == "Left") {
        base += "hl.config({ input = { left_handed = false }})\n\n";
    } else {
        base += "hl.config({ input = { left_handed = true }})\n\n";
    }

    if (set->natural_scrolling_mouse) {
        base += "hl.config({ input = { natural_scroll = true }})\n\n";
    } else {
        base += "hl.config({ input = { natural_scroll = false }})\n\n";
    }
    
    if (set->natural_scrolling_touchpad) {
        base += "hl.config({ input = { touchpad = { natural_scroll = true }}})\n\n";
    } else {
        base += "hl.config({ input = { touchpad = { natural_scroll = false }}})\n\n";
    }

    base += "hl.config({ input = { repeat_rate = "
         + std::to_string(set->repeat_rate)
         + " }})\n\n";

    base += "hl.config({ input = { repeat_delay = "
         + std::to_string(set->repeat_delay)
         + " }})\n\n";

    if (set->touchpad_disable_while_typing) {
        base += "hl.config({ input = { touchpad = { disable_while_typing = true }}})\n\n";
    } else {
        base += "hl.config({ input = { touchpad = { disable_while_typing = false }}})\n\n";
    }
    
    
    if (!set->keyboard_layouts.empty()) {
        // Only xkb names reach here, but keep the Lua strings well formed regardless.
        auto clean = [](const std::string &text) {
            std::string out;
            for (char ch : text)
                if (ch != '"' && ch != '\\' && ch != '\n' && ch != ',')
                    out += ch;
            return out;
        };
        std::string layouts, variants;
        for (size_t i = 0; i < set->keyboard_layouts.size(); i++) {
            layouts += (i ? "," : "") + clean(set->keyboard_layouts[i].layout);
            variants += (i ? "," : "") + clean(set->keyboard_layouts[i].variant);
        }
        base += "hl.config({ input = { kb_layout = \"" + layouts + "\", kb_variant = \"" + variants + "\" }})\n\n";
    }

    base += shortcuts::lua(set);

    base += "if hl.plugin.mylar ~= nil then\n";
#ifdef NDEBUG
        base += "    require(\"user\")\n";
#else
        base += "    require(\"debug_user\")\n";
#endif
    base += "end\n\n";

#ifdef NDEBUG
    base += R"END(
------------------
---- MONITORS ----
------------------

-- See https://wiki.hypr.land/Configuring/Basics/Monitors/
hl.monitor({
    output   = "",
    mode     = "highrr",
    position = "auto",
    scale    = "auto",
})

hl.config({
   render = {
      cm_auto_hdr = 0
   },
})

)END";
#else
    base += R"END(
------------------
---- MONITORS ----
------------------

-- See https://wiki.hypr.land/Configuring/Basics/Monitors/
hl.monitor({
    output   = "",
    mode     = "highrr",
    position = "auto",
    scale    = "auto",
})

hl.config({
   render = {
      cm_auto_hdr = 0
   },
})

)END";
#endif

    if (hypriso->on_config_generated)
        hypriso->on_config_generated();
    
    return base;
};

static bool return_default_config = false;

std::string conf_path() {
    TRACY_ZONE;
    #ifdef NDEBUG
        return ".config/mylar/default.lua";
    #else
        return ".config/mylar/debug_default.lua";
    #endif
}

inline CFunctionHook* g_pOnGetMainConfigPathHook = nullptr;
typedef std::expected<Config::Supplementary::Jeremy::SConfigStateReply, std::string> (*origGetMainConfigPath)();
std::expected<Config::Supplementary::Jeremy::SConfigStateReply, std::string> hook_onGetMainConfigPath() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
#ifdef FORK_WARN
    static_assert(false, "[Function Body] Make sure our `CConfigManager::getMainConfigPath` and Hyprland's are synced!");
#endif
    const char* home = std::getenv("HOME");
    if (!home || return_default_config)
        return (*(origGetMainConfigPath)g_pOnGetMainConfigPathHook->m_original)();
    
    //hypriso->generate_mylar_hyprland_config();
    
    std::filesystem::path filepath = std::filesystem::path(home) / conf_path();
       
    return Config::Supplementary::Jeremy::SConfigStateReply{.path = filepath.string(), .type = Config::Supplementary::Jeremy::CONFIG_TYPE_EXPLICIT};
}

void hook_default_config() {
    TRACY_ZONE;
    return_default_config = false;
    static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "getMainConfigPath");
    for (auto m : METHODS) {
        if (m.demangled.find("Jeremy::getMainConfigPath") != std::string::npos) {
            g_pOnGetMainConfigPathHook = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_onGetMainConfigPath);
            g_pOnGetMainConfigPathHook->hook();
            break;
        }
    }
}

void draw_colored_circ(float x, float y, float r, RGBA col, float edge, float fill) {
    TRACY_ZONE;
    auto rendering_monitor = current_rendering_monitor();
    auto dpi = scale(rendering_monitor);
    r *= dpi;
    rect({x - r * .5, y - r *.5, r, r}, col, 0, r * .43);
}

static void hook_use_shader() {
    TRACY_ZONE;
    {
        static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "useShader");
        for (auto m : METHODS) {
            if (m.demangled.find("CHyprOpenGLImpl") != std::string::npos) {
                g_pOnUseShader = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_onUseShader);
                g_pOnUseShader->hook();
            }
        }
    }
}

// Replacement for Hyprland's shadow.glsl (served through hook_LoadShader).
// Hyprland's version fades with pow(1 - d/range, power), which leaves a hard line
// at the window edge, different curves on edges vs corners, and 8-bit banding.
// This one is an analytic gaussian-blurred rounded rectangle (Evan Wallace's
// "fast rounded rectangle shadows", generalised to superellipse corners) with dithering.
// Same getShadow() signature/uniforms as upstream so shadow.frag works unchanged.
static const char *mylar_shadow_glsl = R"#(#ifndef ALLOW_INCLUDES
#define ALLOW_INCLUDES
#extension GL_ARB_shading_language_include : enable
#endif
#ifndef SHADOW_GLSL
#define SHADOW_GLSL

#include "defines.h"
#include "cm_helpers.glsl"
#include "gradient.glsl"

#define SHADOW_Y_SAMPLES   8
#define SHADOW_INV_SQRT2PI 0.3989422804014327
#define SHADOW_SQRT_HALF   0.7071067811865475

float shadowLength(vec2 a, float roundingPower) {
    if (roundingPower == 2.0)
        return length(a);
    return pow(pow(abs(a.x), roundingPower) + pow(abs(a.y), roundingPower), 1.0 / roundingPower);
}

vec2 shadowErf(vec2 x) {
    // Abramowitz & Stegun 7.1.27, max error ~5e-4
    vec2 s = sign(x);
    vec2 a = abs(x);
    x      = 1.0 + (0.278393 + (0.230389 + 0.078108 * (a * a)) * a) * a;
    x *= x;
    return s - s / (x * x);
}

// rows are integrated numerically along y with gaussian weights
float roundedBoxShadow(vec2 lower, vec2 upper, vec2 point, float sigma, float corner, float roundingPower) {
    vec2 center   = (lower + upper) * 0.5;
    vec2 halfSize = (upper - lower) * 0.5;
    point -= center;

    corner = clamp(corner, 0.0, min(halfSize.x, halfSize.y));

    float low   = point.y - halfSize.y;
    float high  = point.y + halfSize.y;
    float start = clamp(-3.0 * sigma, low, high);
    float end   = clamp(3.0 * sigma, low, high);

    float invSigma   = 1.0 / sigma;
    float erfScale   = SHADOW_SQRT_HALF * invSigma;
    float straightY  = halfSize.y - corner;

    // Fast path: when the entire y-integration window stays inside the straight vertical body,
    // every row has curved == halfSize.x, so the 2D Gaussian integral separates into erf(x) * erf(y).
    if (abs(point.y - start) <= straightY && abs(point.y - end) <= straightY) {
        vec2 ix = 0.5 + 0.5 * shadowErf((point.x + vec2(-halfSize.x, halfSize.x)) * erfScale);
        vec2 iy = 0.5 + 0.5 * shadowErf(vec2(start, end) * erfScale);
        return clamp((ix.y - ix.x) * (iy.y - iy.x), 0.0, 1.0);
    }

    float inv2Sigma2 = 0.5 * invSigma * invSigma;
    float step       = (end - start) / float(SHADOW_Y_SAMPLES);
    float y          = start + step * 0.5;
    float value      = 0.0;
    float invRp      = 1.0 / roundingPower;
    float invCorner  = corner > 0.0 ? (1.0 / corner) : 0.0;
    bool  isCircle   = (roundingPower == 2.0);

    for (int i = 0; i < SHADOW_Y_SAMPLES; i++) {
        float ry     = abs(point.y - y);
        float curved = halfSize.x;
        if (corner > 0.0 && ry > straightY) {
            float t = clamp((ry - straightY) * invCorner, 0.0, 1.0);
            float c = isCircle ? sqrt(max(1.0 - t * t, 0.0)) : pow(max(1.0 - pow(t, roundingPower), 0.0), invRp);
            curved  = halfSize.x - corner + corner * c;
        }
        vec2 integral = 0.5 + 0.5 * shadowErf((point.x + vec2(-curved, curved)) * erfScale);
        value += (integral.y - integral.x) * exp(-(y * y) * inv2Sigma2);
        y += step;
    }

    return clamp(value * (SHADOW_INV_SQRT2PI * invSigma * step), 0.0, 1.0);
}

// signed distance to a rounded rect (negative inside), superellipse corners
float shadowRoundedRectSDF(vec2 point, vec2 lower, vec2 upper, float radius, float roundingPower) {
    vec2 halfSize = (upper - lower) * 0.5;
    radius        = clamp(radius, 0.0, min(halfSize.x, halfSize.y));
    vec2 q        = abs(point - (lower + upper) * 0.5) - halfSize + radius;
    vec2 qp       = max(q, 0.0);
    float outside = (qp.x + qp.y > 0.0) ? shadowLength(qp, roundingPower) : 0.0;
    return outside + min(max(q.x, q.y), 0.0) - radius;
}

// per-pixel noise in [-0.5, 0.5] (interleaved gradient noise) to break up 8-bit banding
float shadowDither(vec2 fragCoord) {
    return fract(52.9829189 * fract(dot(fragCoord, vec2(0.06711056, 0.00583715)))) - 0.5;
}

#if USE_MIRROR
vec4[2]
#else
vec4
#endif
    getShadow(vec4 pixColor, vec4 colorSRGB, vec2 v_texcoord, float borderRadius, float roundingPower, vec2 topLeft, vec2 fullSize, float range, float shadowPower,
              vec2 bottomRight, vec2 windowTopLeft, vec2 windowBottomRight, float windowRadius, int gradientLength, vec4 gradient[10], float angle, int gradient2Length,
              vec4 gradient2[10], float angle2, float gradientLerp, float alpha
#if USE_CM
              ,
              int srcTF
#endif
    ) {
    vec2 pixCoord = fullSize * v_texcoord;

    // Early cutout of the window itself before running the Gaussian integral.
    float cutout = 1.0;
    if (windowBottomRight.x > windowTopLeft.x && windowBottomRight.y > windowTopLeft.y) {
        cutout = clamp(shadowRoundedRectSDF(pixCoord, windowTopLeft, windowBottomRight, windowRadius, roundingPower) + 0.5, 0.0, 1.0);
        if (cutout <= 0.0) {
            discard;
#if USE_MIRROR
            vec4[2] pixColors;
            pixColors[0] = vec4(0.0);
            pixColors[1] = vec4(0.0);
            return pixColors;
#else
            return vec4(0.0);
#endif
        }
    }

    // Fade the last bit of the tail to exactly 0 at the quad edge (and discard outside early).
    float edgeDist = -shadowRoundedRectSDF(pixCoord, vec2(0.0), fullSize, borderRadius + range, roundingPower);
    if (edgeDist <= 0.0) {
        discard;
#if USE_MIRROR
        vec4[2] pixColors;
        pixColors[0] = vec4(0.0);
        pixColors[1] = vec4(0.0);
        return pixColors;
#else
        return vec4(0.0);
#endif
    }

    if (gradientLength > 0 || gradient2Length > 0)
        pixColor = getColorForCoord(v_texcoord, gradientLength, gradient, angle, gradient2Length, gradient2, angle2, gradientLerp);

    pixColor.a *= alpha;

    // the caster (the window): the shadow box inset by range
    vec2  casterLower = topLeft - vec2(borderRadius);
    vec2  casterUpper = bottomRight + vec2(borderRadius);

    float safeRange = max(range, 1.0);

    // more power = faster falloff = tighter gaussian
    float sigma = safeRange / (2.5 + 0.5 * clamp(shadowPower, 1.0, 4.0));

    // grow the caster slightly so the shadow is still dense right at the window edge
    // (~70% instead of 50%); its tail (spread + 3 sigma) still fits inside range
    float spread = 0.5 * sigma;

    float shadow = roundedBoxShadow(casterLower - vec2(spread), casterUpper + vec2(spread), pixCoord, sigma, borderRadius + spread, roundingPower);
    shadow *= smoothstep(0.0, max(sigma, 1.0), edgeDist);

    pixColor.a *= shadow * cutout;

    if (pixColor.a <= 0.0) {
        discard;
#if USE_MIRROR
        vec4[2] pixColors;
        pixColors[0] = pixColor;
        pixColors[1] = pixColor;
        return pixColors;
#else
        return pixColor;
#endif
    }

    pixColor.a = clamp(pixColor.a + shadowDither(gl_FragCoord.xy) / 255.0, 0.0, 1.0);

    // premultiply
#if USE_CM
    pixColor.rgb = toLinearRGB(pixColor.rgb, srcTF);
    pixColor.rgb *= pixColor.a;
    pixColor.rgb = fromLinearRGB(pixColor.rgb, srcTF);
#else
    pixColor.rgb *= pixColor.a;
#endif

#if USE_MIRROR
    vec4[2] pixColors;
    pixColors[0]   = pixColor;
    pixColors[1]   = colorSRGB;
    pixColors[1].a = pixColor.a;
    pixColors[1].rgb *= pixColors[1].a;
    return pixColors;
#else
    return pixColor;
#endif
}
#endif
)#";

inline CFunctionHook* g_pLoadShader = nullptr;
typedef std::string (*orLoadShader)(Render::CShaderLoader *, const std::string& filename);
std::string hook_LoadShader(void *thisptr, const std::string& filename) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    if (filename == "shadow.glsl")
        return mylar_shadow_glsl;
    if (filename == "rounding.glsl") {
        return (*(orLoadShader)g_pLoadShader->m_original)((Render::CShaderLoader *) thisptr, "corner_rounding.glsl");
    }
    return (*(orLoadShader)g_pLoadShader->m_original)((Render::CShaderLoader *) thisptr, filename);
}

static void hook_load_shader() {
    TRACY_ZONE;
    {
        static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "loadShader");
        for (auto m : METHODS) {
            if (m.demangled.find("Render::CShaderLoader::loadShader") != std::string::npos) {
                g_pLoadShader = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_LoadShader);
                g_pLoadShader->hook();
            }
        }
    }
}

bool win_disabled(PHLWINDOW w) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->w == w) {
            for (auto cid : hypriso->render_whitelist) {
                if (hw->id == cid) {
                    return true;
                }
            }
            for (auto sw : slept_windows) {
                if (hw->id == sw.cid) {
                    return true;
                }
            }
        }
    }
    return false;
}

static PHLWINDOW interleavedWindowAt(const Desktop::CViewHitTester* thisptr, const Vector2D& pos, uint16_t properties, PHLWINDOW ignoreWindow) {
    TRACY_ZONE;
    using namespace Desktop;
    using namespace Desktop::View;
    const auto PMONITOR = State::monitorState()->query().vec(pos).run();
    if (!PMONITOR)
        return nullptr;

    static auto PRESIZEONBORDER       = CConfigValue<Config::INTEGER>("general:resize_on_border");
    static auto PBORDERSIZE           = CConfigValue<Config::INTEGER>("general:border_size");
    static auto PBORDERGRABEXTEND     = CConfigValue<Config::INTEGER>("general:extend_border_grab_area");
    static auto PSPECIALFALLTHRU      = CConfigValue<Config::INTEGER>("input:special_fallthrough");
    static auto PMODALPARENTBLOCKING  = CConfigValue<Config::INTEGER>("general:modal_parent_blocking");
    static auto PFOLLOWMOUSESHRINK    = CConfigValue<Config::INTEGER>("input:follow_mouse_shrink");
    const auto  BORDER_GRAB_AREA      = *PRESIZEONBORDER ? *PBORDERSIZE + *PBORDERGRABEXTEND : 0;
    const bool  ONLY_PRIORITY         = properties & FOCUS_PRIORITY;
    const bool  DO_FOLLOW_MOUSE_CHECK = properties & FOLLOW_MOUSE_CHECK;
    const auto  HITBOX_SHRINK         = DO_FOLLOW_MOUSE_CHECK ? *PFOLLOWMOUSESHRINK : 0;
    const auto  LASTFOCUSED           = focusState()->window();
    const auto& WINDOWS               = thisptr->m_tracker.windows();

    const auto  isShadowedByModal = [](PHLWINDOW w) -> bool { return *PMODALPARENTBLOCKING && !mw_is_x11(w) && mw_has_modal_child(w); };

    // Pinned windows stay above the regular window stack.
    if (properties & ALLOW_FLOATING) {
        for (auto const& w : WINDOWS | std::views::reverse) {
            if (ONLY_PRIORITY && !w->priorityFocus())
                continue;

            if (mw_is_floating(w) && mw_is_mapped(w) && w->acceptsInput() && !mw_shouldnt_focus(w) && mw_pinned(w) &&
                !w->m_ruleApplicator->noFocus().valueOrDefault() && w != ignoreWindow && !isShadowedByModal(w)) {
                const auto BB  = w->getWindowBoxUnified(properties);
                CBox       box = BB.copy().expand(!mw_override_redirect(w) ? BORDER_GRAB_AREA : 0);
                if (HITBOX_SHRINK > 0 && w != LASTFOCUSED)
                    box = box.copy().expand(-HITBOX_SHRINK);
                if (box.containsPoint(pos))
                    return w;

                if (!mw_is_x11(w)) {
                    if (w->hasPopupAt(pos))
                        return w;
                }
            }
        }
    }

    auto windowForWorkspace = [&](bool special) -> PHLWINDOW {
        const auto PWORKSPACE = special ? PMONITOR->m_activeSpecialWorkspace : PMONITOR->m_activeWorkspace;

        auto              floatingAt = [&](PHLWINDOW w, bool aboveFullscreen) -> PHLWINDOW {
            const auto PWINDOWMONITOR = w->m_monitor.lock();

            // to avoid focusing windows behind special workspaces from other monitors
            if (!*PSPECIALFALLTHRU && PWINDOWMONITOR && PWINDOWMONITOR->m_activeSpecialWorkspace && w->m_workspace != PWINDOWMONITOR->m_activeSpecialWorkspace) {
                const auto BB = w->getWindowBoxUnified(properties);
                if (BB.x >= PWINDOWMONITOR->m_position.x && BB.y >= PWINDOWMONITOR->m_position.y && BB.x + BB.width <= PWINDOWMONITOR->m_position.x + PWINDOWMONITOR->m_size.x &&
                    BB.y + BB.height <= PWINDOWMONITOR->m_position.y + PWINDOWMONITOR->m_size.y)
                    return nullptr;
            }

            if (mw_is_floating(w) && mw_is_mapped(w) && w->m_workspace->visible() && w->acceptsInput() && !mw_pinned(w) &&
                !w->m_ruleApplicator->noFocus().valueOrDefault() && w != ignoreWindow && (!aboveFullscreen || w->isAllowedOverFullscreen()) && !isShadowedByModal(w)) {
                // OR windows should add focus to parent
                if (mw_shouldnt_focus(w) && !mw_override_redirect(w))
                    return nullptr;

                const auto BB  = w->getWindowBoxUnified(properties);
                CBox       box = BB.copy().expand(!mw_override_redirect(w) ? BORDER_GRAB_AREA : 0);
                if (HITBOX_SHRINK > 0 && w != LASTFOCUSED)
                    box = box.copy().expand(-HITBOX_SHRINK);
                if (box.containsPoint(pos)) {
                    if (mw_is_x11(w)) {
                        if (mw_override_redirect(w) && !mw_wants_focus(w)) {
                            // Override Redirect
                            return focusState()->window(); // we kinda trick everything here.
                            // TODO: this is wrong, we should focus the parent, but idk how to get it considering it's nullptr in most cases.
                        }
                    }

                    return w;
                }

                if (!mw_is_x11(w)) {
                    if (w->hasPopupAt(pos))
                        return w;
                }
            }
            return nullptr;
        };

        auto tiledAt = [&](PHLWINDOW w) -> PHLWINDOW {
            if (special != w->onSpecialWorkspace() || w->m_workspace != PWORKSPACE || !mw_is_mapped(w) || !w->acceptsInput() || mw_shouldnt_focus(w) ||
                w->m_ruleApplicator->noFocus().valueOrDefault() || w == ignoreWindow || isShadowedByModal(w))
                return nullptr;

            if (!mw_is_x11(w) && w->hasPopupAt(pos))
                return w;

            CBox box = (properties & USE_PROP_TILED) ? w->getWindowBoxUnified(properties) : w->layoutBox();
            if ((properties & INPUT_EXTENTS) && BORDER_GRAB_AREA > 0 && !mw_override_redirect(w)) {
                const auto WORKAREA                    = PWORKSPACE->space()->workArea();
                auto       isWindowCloseToWorkAreaEdge = [&](const Math::eDirection dir) -> bool {
                    constexpr double STICK_THRESHOLD = 2.0; // This constant is taken from isAdjacent in CWindowQuery::inDirection
                    double           aEdge           = -1;
                    double           bEdge           = -1;

                    switch (dir) {
                        case Math::DIRECTION_LEFT:
                            aEdge = WORKAREA.x;
                            bEdge = box.x;
                            break;
                        case Math::DIRECTION_RIGHT:
                            aEdge = WORKAREA.x + WORKAREA.width;
                            bEdge = box.x + box.width;
                            break;
                        case Math::DIRECTION_UP:
                            aEdge = WORKAREA.y;
                            bEdge = box.y;
                            break;
                        case Math::DIRECTION_DOWN:
                            aEdge = WORKAREA.y + WORKAREA.height;
                            bEdge = box.y + box.height;
                            break;
                        default: break;
                    }
                    const double delta = aEdge - bEdge;
                    return std::abs(delta) < STICK_THRESHOLD;
                };

                if (isWindowCloseToWorkAreaEdge(Math::eDirection::DIRECTION_LEFT)) {
                    box.x -= BORDER_GRAB_AREA;
                    box.width += BORDER_GRAB_AREA;
                }

                if (isWindowCloseToWorkAreaEdge(Math::eDirection::DIRECTION_RIGHT))
                    box.width += BORDER_GRAB_AREA;

                if (isWindowCloseToWorkAreaEdge(Math::eDirection::DIRECTION_UP)) {
                    box.y -= BORDER_GRAB_AREA;
                    box.height += BORDER_GRAB_AREA;
                }

                if (isWindowCloseToWorkAreaEdge(Math::eDirection::DIRECTION_DOWN))
                    box.height += BORDER_GRAB_AREA;
            }
            if (HITBOX_SHRINK > 0 && w != LASTFOCUSED)
                box = box.copy().expand(-HITBOX_SHRINK);
            if (box.containsPoint(pos))
                return w;
            return nullptr;
        };

        const bool FULLSCREEN_PRIORITY =
            Fullscreen::controller()->hasFullscreen(PWORKSPACE) && !(properties & SKIP_FULLSCREEN_PRIORITY) && !ONLY_PRIORITY && !(properties & FLOATING_ONLY);

        const auto FS_WINDOW = FULLSCREEN_PRIORITY ? Fullscreen::controller()->getFullscreenWindow(PWORKSPACE) : nullptr;

        // Match the renderer's bottom-to-top list in reverse, including each owner's popups.
        for (auto const& w : WINDOWS | std::views::reverse) {
            if (!w->m_workspace || (ONLY_PRIORITY && !w->priorityFocus()))
                continue;

            if (w == FS_WINDOW) {
                if (!Fullscreen::controller()->isFullscreen(w, Fullscreen::FSMODE_MAXIMIZED) || w->getWindowBoxUnified(properties).containsPoint(pos))
                    return w;

                return nullptr;
            }

            if (mw_is_floating(w)) {
                if (FULLSCREEN_PRIORITY && !(properties & ALLOW_FLOATING))
                    continue;

                if (special && !w->onSpecialWorkspace())
                    continue;

                if (const auto FOUND = floatingAt(w, FULLSCREEN_PRIORITY); FOUND)
                    return FOUND;
            } else if (!FULLSCREEN_PRIORITY && !(properties & FLOATING_ONLY)) {
                if (const auto FOUND = tiledAt(w); FOUND)
                    return FOUND;
            }
        }

        return nullptr;
    };

    // special workspace
    if (PMONITOR->m_activeSpecialWorkspace && !*PSPECIALFALLTHRU)
        return windowForWorkspace(true);

    if (PMONITOR->m_activeSpecialWorkspace) {
        const auto PWINDOW = windowForWorkspace(true);

        if (PWINDOW)
            return PWINDOW;
    }

    return windowForWorkspace(false);
}

inline CFunctionHook* g_pOnVecToWin = nullptr;
PHLWINDOW hook_onVecToWin(void* thisptr, const Vector2D& pos, uint16_t properties, PHLWINDOW pIgnoreWindow) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto win = interleavedWindowAt(static_cast<Desktop::CViewHitTester*>(thisptr), pos, properties, pIgnoreWindow);
    if (!hypriso->input_bypass_whitelist)
        if (hypriso->whitelist_on || win_disabled(win))
            return nullptr;
    return win;
}

inline CFunctionHook* g_pOnVecToWinSurf = nullptr;
typedef SP<CWLSurfaceResource> (*origVecToWinSurf)(Desktop::CViewHitTester *, const Vector2D&, PHLWINDOW, Vector2D& sl);
SP<CWLSurfaceResource> hook_onVecToWinSurf(void* thisptr, const Vector2D& vc, PHLWINDOW m, Vector2D& sl) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto win = (*(origVecToWinSurf)g_pOnVecToWinSurf->m_original)((Desktop::CViewHitTester *) thisptr, vc, m, sl);
    bool disabled = false;
    for (auto hw : hyprwindows) {
        if (mw_backend_valid(hw->w)) {
            if (auto surface = mw_window_surface(hw->w)) {
                if (surface == win) {
                    // if (hw->w->m_xdgSurface == win) {
                    disabled = win_disabled(hw->w);
                    break;
                }
            }
        }
    }
    if (!hypriso->input_bypass_whitelist)
        if (hypriso->whitelist_on || disabled)
            return nullptr;
    return win;
}


static void hook_vec_to_win() {
    TRACY_ZONE;
    //return;
    {
        static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "windowAt");
        for (auto m : METHODS) {
            if (m.demangled.find("CViewHitTester") != std::string::npos) {
                g_pOnVecToWin = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_onVecToWin);
                g_pOnVecToWin->hook();
            }
        }
    }

    {
        static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "windowSurfaceAt");
        for (auto m : METHODS) {
            if (m.demangled.find("CViewHitTester") != std::string::npos) {
                g_pOnVecToWinSurf = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_onVecToWinSurf);
                g_pOnVecToWinSurf->hook();
            }
        }
    }
}

inline CFunctionHook *g_pProcessMouseDownKill = nullptr;

typedef void (*origProcessMouseDownKill)(CInputManager *,
                                         const IPointer::SButtonEvent &);

static void hook_processMouseDownKill(CInputManager *thisptr,
                                      const IPointer::SButtonEvent &e) {
    TRACY_ZONE;
    if (e.state == WL_POINTER_BUTTON_STATE_PRESSED) {
        const auto PWINDOW = Desktop::viewState()->hitTest().windowAt(
            thisptr->getMouseCoordsInternal(), Desktop::View::RESERVED_EXTENTS |
                                               Desktop::View::INPUT_EXTENTS |
                                               Desktop::View::ALLOW_FLOATING);

        // Mylar's client windows are created in-process. Never let kill mode send
        // SIGKILL to one of them (which would also kill the compositor/plugin).
        if (PWINDOW && mw_pid(PWINDOW) == getpid()) {
            PWINDOW->sendClose();

            auto release = e;
            release.state = WL_POINTER_BUTTON_STATE_RELEASED;
            (*(origProcessMouseDownKill) g_pProcessMouseDownKill->m_original)(thisptr,
                                                                              release);
            return;
        }
    }

    (*(origProcessMouseDownKill) g_pProcessMouseDownKill->m_original)(thisptr, e);
}

static void hook_mouse_down_kill() {
    TRACY_ZONE;
    static const auto METHODS =
            HyprlandAPI::findFunctionsByName(globals->api, "processMouseDownKill");
    for (const auto &m: METHODS) {
        if (m.demangled.find("CInputManager::processMouseDownKill") ==
            std::string::npos)
            continue;

        g_pProcessMouseDownKill = HyprlandAPI::createFunctionHook(
            globals->api, m.address, (void *) &hook_processMouseDownKill);
        g_pProcessMouseDownKill->hook();
        return;
    }

    notify("Couldn't hook processMouseDownKill");
}

// Keep these replacements in sync with the corresponding Hyprland functions.
// Focus, rendering and hit testing share a bottom-to-top stack for tiled and floating windows.
static CFunctionHook* g_pRawWindowFocusHook                   = nullptr;
static PHLWINDOWREF dnd_held_window;
static CFunctionHook* g_pRenderWorkspaceWindowsFullscreenHook = nullptr;

static void hook_rawWindowFocus(Desktop::CFocusState* thisptr, PHLWINDOW pWindow, Desktop::eFocusReason reason, SP<CWLSurfaceResource> surface) {
    TRACY_ZONE;
    // The dock raised a window for a drag-and-drop hovering its icon. While that
    // drag lasts, do not let focus-follows-mouse (always_follow_on_dnd) focus and
    // raise the windows the cursor crosses on its way to the raised window.
    // Pointer refocuses come in as FFM, or CLICK when forced; no real click can
    // happen while the drag holds the button.
    if (auto held = dnd_held_window.lock()) {
        if (!PROTO::data || !PROTO::data->dndActive() || !Desktop::View::validMapped(held))
            dnd_held_window.reset();
        else if ((reason == Desktop::FOCUS_REASON_FFM || (reason & Desktop::FOCUS_REASON_CLICK)) && pWindow != held)
            return;
    }

    // A drag-and-drop started from a window above a fullscreen window must not
    // hand focus to that fullscreen window as the cursor leaves its source:
    // that would raise the fullscreen window and hide the dock mid-drag.
    if (pWindow && pWindow != thisptr->m_focusWindow && PROTO::data && PROTO::data->dndActive() &&
        (reason == Desktop::FOCUS_REASON_FFM || (reason & Desktop::FOCUS_REASON_CLICK))) {
        const auto current = thisptr->m_focusWindow.lock();
        if (current && Desktop::View::validMapped(current) && current->m_workspace == pWindow->m_workspace &&
            Fullscreen::controller()->isFullscreen(pWindow, Fullscreen::FSMODE_FULLSCREEN) && !Fullscreen::controller()->isFullscreen(current))
            return;
    }

    // While Show Desktop has hidden windows behind the whitelist, do not let
    // passive refocus (e.g. ending a dock popup grab or closing an exclusive
    // layer surface) reactivate a hidden window and pull all windows back.
    if (pWindow && show_desktop::is_opened() && !show_desktop::is_closing() &&
        reason == Desktop::FOCUS_REASON_FFM)
        return;

    static auto PFOLLOWMOUSE        = CConfigValue<Config::INTEGER>("input:follow_mouse");
    static auto PSPECIALFALLTHROUGH = CConfigValue<Config::INTEGER>("input:special_fallthrough");

    if (pWindow == thisptr->m_focusWindow && surface == thisptr->m_focusSurface && thisptr->m_focusSurface)
        return;

    if (!pWindow || !pWindow->priorityFocus()) {
        if (g_pSessionLockManager->isSessionLocked()) {
            LOG(Log::DEBUG, "Refusing a keyboard focus to a window because of a sessionlock");
            return;
        }

        if (!MYLAR_EXCLUSIVE_LSES.empty()) {
            LOG(Log::DEBUG, "Refusing a keyboard focus to a window because of an exclusive ls");
            return;
        }
    }

    if (pWindow && mw_is_x11(pWindow) && mw_override_redirect(pWindow) && !mw_wants_focus(pWindow))
        return;

    // m_target on purpose, this avoids the group
    if (pWindow)
        g_layoutManager->bringTargetToTop(mw_window_target(pWindow));

    if (!pWindow || !Desktop::View::validMapped(pWindow)) {

        if (thisptr->m_focusWindow.expired() && !pWindow)
            return;

        const auto PLASTWINDOW = thisptr->m_focusWindow.lock();
        thisptr->m_focusWindow.reset();

        if (PLASTWINDOW && mw_is_mapped(PLASTWINDOW)) {
            PLASTWINDOW->m_ruleApplicator->propertiesChanged(Desktop::Rule::RULE_PROP_FOCUS);
            mw_refresh_values(PLASTWINDOW);

            g_pXWaylandManager->activateWindow(PLASTWINDOW, false);
        }

        g_pSeatManager->setKeyboardFocus(nullptr);

        mw_post_event("activewindow", ",");
        mw_post_event("activewindowv2", "");

        Event::bus()->m_events.window.active.emit(nullptr, reason);

        thisptr->m_focusSurface.reset();

        g_pInputManager->recheckIdleInhibitorStatus();
        return;
    }

    if (pWindow->m_ruleApplicator->noFocus().valueOrDefault()) {
        LOG(Log::DEBUG, "Ignoring focus to nofocus window!");
        return;
    }

    if (thisptr->m_focusWindow.lock() == pWindow && g_pSeatManager->m_state.keyboardFocus == surface && g_pSeatManager->m_state.keyboardFocus)
        return;

    if (mw_pinned(pWindow))
        pWindow->m_workspace = thisptr->m_focusMonitor->m_activeWorkspace;

    const auto PMONITOR = pWindow->m_monitor.lock();

    if (!pWindow->m_workspace || !pWindow->m_workspace->visible()) {
        const auto PWORKSPACE = pWindow->m_workspace;
        // This is to fix incorrect feedback on the focus history.
        PWORKSPACE->rememberFocusedWindow(pWindow);
        if (mw_workspace_is_special(PWORKSPACE))
            thisptr->m_focusMonitor->changeWorkspace(PWORKSPACE, false, true); // if special ws, open on current monitor
        else if (PMONITOR)
            PMONITOR->changeWorkspace(PWORKSPACE, false, true);
        // changeworkspace already calls focusWindow
        return;
    }

    if (PMONITOR && !mw_pinned(pWindow))
        thisptr->rawMonitorFocus(PMONITOR);

    const auto PLASTWINDOW                   = thisptr->m_focusWindow.lock();
    thisptr->m_focusWindow                   = pWindow;
    pWindow->m_workspace->rememberFocusedWindow(pWindow);

    /* If special fallthrough is enabled, this behavior will be disabled, as I have no better idea of nicely tracking which
       window focuses are "via keybinds" and which ones aren't. */
    if (PMONITOR && PMONITOR->m_activeSpecialWorkspace && PMONITOR->m_activeSpecialWorkspace != pWindow->m_workspace && !mw_pinned(pWindow) &&
        !*PSPECIALFALLTHROUGH)
        PMONITOR->setSpecialWorkspace(nullptr);

    // we need to make the PLASTWINDOW not equal to m_pLastWindow so that RENDERDATA is correct for an unfocused window
    if (PLASTWINDOW && mw_is_mapped(PLASTWINDOW)) {
        PLASTWINDOW->m_ruleApplicator->propertiesChanged(Desktop::Rule::RULE_PROP_FOCUS);
        mw_refresh_values(PLASTWINDOW);

        if (!mw_is_x11(pWindow) || !mw_override_redirect(pWindow))
            g_pXWaylandManager->activateWindow(PLASTWINDOW, false);
    }

    const auto PWINDOWSURFACE = surface ? surface : pWindow->wlSurface()->resource();
    thisptr->rawSurfaceFocus(PWINDOWSURFACE, pWindow);

    g_pXWaylandManager->activateWindow(pWindow, true); // sets the m_pLastWindow

    Desktop::windowState()->raise(pWindow);

    pWindow->m_ruleApplicator->propertiesChanged(Desktop::Rule::RULE_PROP_FOCUS);
    mw_on_focus_anim_update(pWindow);
    mw_refresh_values(pWindow);

    if (mw_urgent(pWindow))
        mw_set_urgent(pWindow, false);

    // Send an event
    mw_post_event("activewindow", std::format("{},{}", mw_appid(pWindow), mw_title(pWindow)));
    mw_post_event("activewindowv2", std::format("{:x}", rc<uintptr_t>(pWindow.get())));

    Event::bus()->m_events.window.active.emit(pWindow, reason);

    g_pInputManager->recheckIdleInhibitorStatus();

    if (*PFOLLOWMOUSE == 0)
        g_pInputManager->sendMotionEventsToFocused();

    if (mw_window_group(pWindow))
        pWindow->deactivateGroupMembers();
}

// Workspace passes can nest while rendering snapshots. Restore both the renderer and
// its blur state when returning to the enclosing pass.
static Render::IHyprRenderer* interleavedBlurRenderer = nullptr;
static bool interleavedAboveFloating = false;

// Window fadeouts keep the z-index the window had when it started closing. The
// regular renderer only groups them by plane, which paints every closing window
// above all live windows. Schedule them against the window list so a closing
// window stays between the same neighbours it had while it was alive. The index
// is captured before close refocusing can reorder the stack, so this is
// best-effort if the stack also changes while the fadeout is playing.
enum eWindowFadeoutBand : uint8_t {
    WINDOW_FADEOUT_BAND_REGULAR,
    WINDOW_FADEOUT_BAND_PINNED,
    WINDOW_FADEOUT_BAND_OVER_FULLSCREEN,
};

static bool windowFadeoutBelongsToBand(const SP<Desktop::IFadeout>& fadeout, Render::eSceneMode mode, PHLMONITOR monitor, PHLWORKSPACE workspace, Render::CRenderContext& ctx,
                                       eWindowFadeoutBand band) {
    TRACY_ZONE;
    if (!fadeout || fadeout->monitor() != monitor)
        return false;

    const auto SOURCE = fadeout->source();
    if (SOURCE.type != Desktop::eFadeoutSource::WINDOW || !ctx.shouldRenderContent(SOURCE.noScreenShare))
        return false;

    const auto PLANE = Render::sceneFadeoutPlane(mode, fadeout->plane(), SOURCE.pinned);
    switch (band) {
        case WINDOW_FADEOUT_BAND_REGULAR:
            if (SOURCE.pinned || (PLANE != Desktop::FADEOUT_PLANE_WINDOW_TILED && PLANE != Desktop::FADEOUT_PLANE_WINDOW_FLOATING))
                return false;
            break;
        case WINDOW_FADEOUT_BAND_PINNED:
            if (!SOURCE.pinned || (PLANE != Desktop::FADEOUT_PLANE_WINDOW_FLOATING && PLANE != Desktop::FADEOUT_PLANE_WINDOW_PINNED))
                return false;
            break;
        case WINDOW_FADEOUT_BAND_OVER_FULLSCREEN:
            if (PLANE != Desktop::FADEOUT_PLANE_WINDOW_OVER_FULLSCREEN)
                return false;
            break;
    }

    if (mode == Render::eSceneMode::MONITOR)
        return !fadeout->workspace() || fadeout->workspace() == workspace;

    return Render::sceneSelectsFadeout(mode, SOURCE.type, SOURCE.workspace && SOURCE.workspace == workspace, SOURCE.pinned);
}

static std::vector<SP<Desktop::IFadeout>> collectWindowFadeouts(Render::eSceneMode mode, PHLMONITOR monitor, PHLWORKSPACE workspace, Render::CRenderContext& ctx,
                                                                eWindowFadeoutBand band) {
    TRACY_ZONE;
    std::vector<SP<Desktop::IFadeout>> result;
    if (!ctx.m_renderingSnapshot && hypriso->whitelist_on)
        return result;

    for (auto const& fadeout : Desktop::fadingOutState()->fadeouts()) {
        if (windowFadeoutBelongsToBand(fadeout, mode, monitor, workspace, ctx, band))
            result.emplace_back(fadeout);
    }

    std::ranges::sort(result, {}, [](const auto& fadeout) { return fadeout->zIndex(); });
    return result;
}

// Mirrors IHyprRenderer::renderFadeouts for one fadeout, so its pass elements
// can be emitted at a specific point in the window stack.
static void renderWindowFadeout(Render::CRenderContext& ctx, PHLMONITOR monitor, Render::eSceneMode mode, const SP<Desktop::IFadeout>& fadeout) {
    TRACY_ZONE;
    if (!monitor || !fadeout)
        return;

    const auto FB = fadeout->framebuffer(mode);
    if (!FB || !FB->getTexture())
        return;

    const auto EFFECTS = fadeout->effects();

    if (EFFECTS.dimAroundAlpha > 0.F) {
        CRectPassElement::SRectData data;
        data.box   = {0, 0, monitor->m_transformedSize.x, monitor->m_transformedSize.y};
        data.color = CHyprColor(0, 0, 0, EFFECTS.dimAroundAlpha);
        Render::IHyprRenderer::addPassElement(ctx, makeUnique<CRectPassElement>(data));
    }

    if (EFFECTS.preBlur) {
        CRectPassElement::SRectData data;
        data.box           = EFFECTS.preBlur->box;
        data.color         = CHyprColor(0, 0, 0, 0);
        data.blur          = true;
        data.blurA         = EFFECTS.preBlur->alpha;
        data.round         = EFFECTS.preBlur->round;
        data.roundingPower = EFFECTS.preBlur->roundingPower;
        data.xray          = EFFECTS.preBlur->xray;
        Render::IHyprRenderer::addPassElement(ctx, makeUnique<CRectPassElement>(data));
    }

    CRegion                      fakeDamage{0, 0, monitor->m_transformedSize.x, monitor->m_transformedSize.y};

    CTexPassElement::SRenderData data;
    data.tex                   = FB->getTexture();
    data.box                   = fadeout->renderBox();
    data.a                     = fadeout->alpha();
    data.damage                = fakeDamage;
    data.blur                  = EFFECTS.textureBlur.enabled;
    data.blurA                 = EFFECTS.textureBlur.alpha;
    data.forceBlurBlend        = EFFECTS.textureBlur.forceBlend;
    data.blurShapeInvalid      = true;
    data.ignoreAlpha           = EFFECTS.textureBlur.ignoreAlpha;
    data.blockBlurOptimization = EFFECTS.textureBlur.blockBlurOptimization;

    Render::IHyprRenderer::addPassElement(ctx, makeUnique<CTexPassElement>(std::move(data)));
}

static void flushWindowFadeouts(const std::vector<SP<Desktop::IFadeout>>& fadeouts, size_t& next, int maxZ, Render::CRenderContext& ctx, PHLMONITOR monitor,
                                Render::eSceneMode mode) {
    while (next < fadeouts.size() && fadeouts[next]->zIndex() <= maxZ)
        renderWindowFadeout(ctx, monitor, mode, fadeouts[next++]);
}

static void hook_renderWorkspaceWindowsFullscreen(Render::IHyprRenderer* thisptr, Render::CRenderContext& ctx, PHLMONITOR pMonitor, PHLWORKSPACE pWorkspace,
                                                  const Time::steady_tp& time, Render::eSceneMode mode) {
    TRACY_ZONE;
    using namespace Desktop::View;
    using namespace Render;
    const bool                    SPECIAL            = pWorkspace->type() == Workspace::eWorkspaceType::SPECIAL;
    const auto                    PREVIOUS_RENDERER  = interleavedBlurRenderer;
    const bool                    WAS_ABOVE_FLOATING = interleavedAboveFloating;
    Hyprutils::Utils::CScopeGuard restoreBlurState([PREVIOUS_RENDERER, WAS_ABOVE_FLOATING] {
        interleavedBlurRenderer  = PREVIOUS_RENDERER;
        interleavedAboveFloating = WAS_ABOVE_FLOATING;
    });
    interleavedBlurRenderer  = thisptr;
    interleavedAboveFloating = false;

    Event::bus()->m_events.render.stage.emit({RENDER_PRE_WINDOWS, pMonitor, ctx});

    auto   regularFadeouts = collectWindowFadeouts(mode, pMonitor, pWorkspace, ctx, WINDOW_FADEOUT_BAND_REGULAR);
    auto   pinnedFadeouts = mode == eSceneMode::MONITOR ? collectWindowFadeouts(mode, pMonitor, pWorkspace, ctx, WINDOW_FADEOUT_BAND_PINNED) : std::vector<SP<Desktop::IFadeout>>{};
    auto   overFullscreenFadeouts = collectWindowFadeouts(mode, pMonitor, pWorkspace, ctx, WINDOW_FADEOUT_BAND_OVER_FULLSCREEN);
    size_t regularFadeoutIndex    = 0;
    size_t overFullscreenIndex    = 0;

    // Windows fading beneath fullscreen retain their regular stacking order.
    int windowIndex = 0;
    for (auto const& w : Desktop::windowState()->windows()) {
        flushWindowFadeouts(regularFadeouts, regularFadeoutIndex, windowIndex++, ctx, pMonitor, mode);

        if (!thisptr->shouldRenderWindowInScene(w, pMonitor, pWorkspace, mode))
            continue;

        if (mode != eSceneMode::MONITOR && w->isFloating() && mw_pinned(w))
            continue; // workspace scenes draw pinned windows exactly once, above fullscreen

        if (mw_alpha_value(w, WINDOW_ALPHA_FADE) * mw_alpha_value(w, WINDOW_ALPHA_FULLSCREEN) == 0.f)
            continue;

        if (Fullscreen::controller()->isFullscreen(w))
            continue;

        if (mw_is_floating(w)) {
            if (w->m_monitor == pWorkspace->m_monitor && SPECIAL != w->onSpecialWorkspace())
                continue;

            if (SPECIAL && w->m_monitor != pWorkspace->m_monitor)
                continue;

            if (w->m_workspace == pWorkspace && w->shouldRenderOverFullscreen() && mw_is_mapped(w))
                continue; // rendered together with fullscreen windows in stacking order

            if (w->isFadingOutUnderFullscreen())
                continue;
        } else if (SPECIAL != w->onSpecialWorkspace())
            continue;

        thisptr->renderWindow(ctx, w, pMonitor, w->presentation().renderPresentation(mode), time, true, RENDER_PASS_ALL);
        interleavedAboveFloating = interleavedAboveFloating || mw_is_floating(w);
    }
    flushWindowFadeouts(regularFadeouts, regularFadeoutIndex, std::numeric_limits<int>::max(), ctx, pMonitor, mode);
    for (auto const& fadeout : pinnedFadeouts)
        renderWindowFadeout(ctx, pMonitor, mode, fadeout);

    // Fullscreen windows and eligible floating windows share the regular stacking order.
    windowIndex = 0;
    for (auto const& w : Desktop::windowState()->windows()) {
        flushWindowFadeouts(overFullscreenFadeouts, overFullscreenIndex, windowIndex++, ctx, pMonitor, mode);

        if (mode != eSceneMode::MONITOR && w->isFloating() && mw_pinned(w))
            continue;

        if (Fullscreen::controller()->isFullscreen(w)) {
            const auto PWORKSPACE = w->m_workspace;

            if (PWORKSPACE != pWorkspace) {
                if (mode != eSceneMode::MONITOR)
                    continue;

                if (!(PWORKSPACE && (PWORKSPACE->m_renderOffset->isBeingAnimated() || PWORKSPACE->m_alpha->isBeingAnimated() || PWORKSPACE->m_forceRendering)))
                    continue;

                if (w->m_monitor != pMonitor)
                    continue;
            }

            if (w->m_monitor == pWorkspace->m_monitor && SPECIAL != w->onSpecialWorkspace())
                continue;

            if (thisptr->shouldRenderWindowInScene(w, pMonitor, pWorkspace, mode))
                thisptr->renderWindow(ctx, w, pMonitor, w->presentation().renderPresentation(mode), time,
                                      Fullscreen::controller()->getFullscreenModes(pWorkspace).internal != Fullscreen::FSMODE_FULLSCREEN, RENDER_PASS_ALL);

            continue;
        }

        if (w->m_workspace != pWorkspace || !mw_is_floating(w) || !w->shouldRenderOverFullscreen() || !mw_is_mapped(w))
            continue;

        if (mode != eSceneMode::MONITOR && !thisptr->shouldRenderWindowInScene(w, pMonitor, pWorkspace, mode))
            continue;

        const bool mismatchedSpecialWorkspace = w->m_monitor == pWorkspace->m_monitor && SPECIAL != w->onSpecialWorkspace();

        if (mismatchedSpecialWorkspace)
            continue;

        const bool specialWorkspaceOnDifferentMonitor = SPECIAL && w->m_monitor != pWorkspace->m_monitor;

        if (specialWorkspaceOnDifferentMonitor)
            continue; // special on another are rendered as a part of the base pass

        thisptr->renderWindow(ctx, w, pMonitor, w->presentation().renderPresentation(mode), time, true, RENDER_PASS_ALL);
        interleavedAboveFloating = interleavedAboveFloating || mw_is_floating(w);
    }
    flushWindowFadeouts(overFullscreenFadeouts, overFullscreenIndex, std::numeric_limits<int>::max(), ctx, pMonitor, mode);
}

static void hook_renderWorkspaceWindows(Render::IHyprRenderer* thisptr, Render::CRenderContext& ctx, PHLMONITOR pMonitor, PHLWORKSPACE pWorkspace, const Time::steady_tp& time,
                                        Render::eSceneMode mode) {
    TRACY_ZONE;
    using namespace Desktop::View;
    using namespace Render;
    const bool                    SPECIAL            = pWorkspace->type() == Workspace::eWorkspaceType::SPECIAL;
    const auto                    PREVIOUS_RENDERER  = interleavedBlurRenderer;
    const bool                    WAS_ABOVE_FLOATING = interleavedAboveFloating;
    Hyprutils::Utils::CScopeGuard restoreBlurState([PREVIOUS_RENDERER, WAS_ABOVE_FLOATING] {
        interleavedBlurRenderer  = PREVIOUS_RENDERER;
        interleavedAboveFloating = WAS_ABOVE_FLOATING;
    });
    interleavedBlurRenderer  = thisptr;
    interleavedAboveFloating = false;

    Event::bus()->m_events.render.stage.emit({RENDER_PRE_WINDOWS, pMonitor, ctx});

    auto   regularFadeouts = collectWindowFadeouts(mode, pMonitor, pWorkspace, ctx, WINDOW_FADEOUT_BAND_REGULAR);
    auto   pinnedFadeouts = mode == eSceneMode::MONITOR ? collectWindowFadeouts(mode, pMonitor, pWorkspace, ctx, WINDOW_FADEOUT_BAND_PINNED) : std::vector<SP<Desktop::IFadeout>>{};
    size_t regularFadeoutIndex = 0;

    // The window list is ordered bottom to top, regardless of layout mode.
    int windowIndex = 0;
    for (auto const& w : Desktop::windowState()->windows()) {
        flushWindowFadeouts(regularFadeouts, regularFadeoutIndex, windowIndex++, ctx, pMonitor, mode);

        if (w->isHidden() || !mw_is_mapped(w) || mw_pinned(w))
            continue;

        if (!thisptr->shouldRenderWindowInScene(w, pMonitor, pWorkspace, mode))
            continue;

        // some things may force us to ignore the special/not special disparity
        const bool IGNORE_SPECIAL_CHECK = mw_moving_from_monitor(w) && (w->m_workspace && !w->m_workspace->visible());

        if (!IGNORE_SPECIAL_CHECK && SPECIAL != w->onSpecialWorkspace())
            continue;

        if (SPECIAL && w->m_monitor != pWorkspace->m_monitor)
            continue; // special on another are rendered as a part of the base pass

        // Keep popups directly above their owner, below windows higher in the stack.
        thisptr->renderWindow(ctx, w, pMonitor, w->presentation().renderPresentation(mode), time, true, RENDER_PASS_ALL);
        interleavedAboveFloating = interleavedAboveFloating || mw_is_floating(w);
    }
    flushWindowFadeouts(regularFadeouts, regularFadeoutIndex, std::numeric_limits<int>::max(), ctx, pMonitor, mode);
    for (auto const& fadeout : pinnedFadeouts)
        renderWindowFadeout(ctx, pMonitor, mode, fadeout);
}

static CFunctionHook* g_pRenderWorkspaceWindowsHook = nullptr;
static CFunctionHook* g_pInterleavedBlurHook        = nullptr;
static CFunctionHook* g_pWindowFadeoutCreateHook    = nullptr;

static SP<Desktop::CWindowFadeout> hook_windowFadeoutCreate(PHLWINDOW window, SP<Render::IFramebuffer> snapshot, float sourceAlpha,
                                                           SP<Render::IFramebuffer> workspaceSnapshot) {
    TRACY_ZONE;
    using Original = SP<Desktop::CWindowFadeout> (*)(PHLWINDOW, SP<Render::IFramebuffer>, float, SP<Render::IFramebuffer>);
    auto fadeout   = rc<Original>(g_pWindowFadeoutCreateHook->m_original)(window, snapshot, sourceAlpha, workspaceSnapshot);

    if (!window)
        return fadeout;

    const auto IT = closingWindowZIndices.find(window.get());
    if (IT != closingWindowZIndices.end()) {
        if (fadeout && IT->second.window.lock() == window)
            fadeout->m_zIndex = IT->second.zIndex;
        closingWindowZIndices.erase(IT);
    }

    return fadeout;
}

static bool           hook_shouldUseNewBlurOptimizations(Render::IHyprRenderer* thisptr, Render::CRenderContext& ctx, PHLLS pLayer, PHLWINDOW pWindow) {
    TRACY_ZONE;
    static auto PBLURNEWOPTIMIZE = CConfigValue<Config::INTEGER>("decoration:blur:new_optimizations");
    static auto PBLURXRAY        = CConfigValue<Config::INTEGER>("decoration:blur:xray");

    if (ctx.readOnlyEffects() ? !ctx.sceneResources()->canPrecomputeBlur() : !thisptr->getBlurTexture(ctx))
        return false;

    if (thisptr->blurProviderRequiresLiveBlur())
        return false;

    if (pWindow && pWindow->m_ruleApplicator->xray().hasValue() && !pWindow->m_ruleApplicator->xray().valueOrDefault())
        return false;

    if (pLayer && pLayer->m_ruleApplicator->xray().valueOrDefault() == 0)
        return false;

    if ((*PBLURNEWOPTIMIZE && pWindow && !mw_is_floating(pWindow) && !pWindow->onSpecialWorkspace() && !(interleavedBlurRenderer == thisptr && interleavedAboveFloating)) || *PBLURXRAY)
        return true;

    if ((pLayer && pLayer->m_ruleApplicator->xray().valueOrDefault() == 1) || (pWindow && pWindow->m_ruleApplicator->xray().valueOrDefault()))
        return true;

    return false;
}

static CFunctionHook* create_interleaved_stacking_hook(const std::string& name, const std::string& signature, const void* replacement) {
    TRACY_ZONE;
    const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, name);
    for (const auto& method : METHODS) {
        if (method.demangled.find(signature) == std::string::npos)
            continue;

        auto hook = HyprlandAPI::createFunctionHook(globals->api, method.address, replacement);
        if (hook && hook->hook())
            return hook;
        if (hook)
            HyprlandAPI::removeFunctionHook(globals->api, hook);
        break;
    }
    notify("Couldn't hook " + signature + " for interleaved window stacking");
    return nullptr;
}

static void hook_interleaved_rendering() {
    TRACY_ZONE;
    g_pRenderWorkspaceWindowsHook = create_interleaved_stacking_hook(
        "renderWorkspaceWindows", ", Render::eSceneMode)", rc<const void*>(&hook_renderWorkspaceWindows));
    g_pInterleavedBlurHook = create_interleaved_stacking_hook(
        "shouldUseNewBlurOptimizations", "Render::IHyprRenderer::shouldUseNewBlurOptimizations(Render::CRenderContext&, ", rc<const void*>(&hook_shouldUseNewBlurOptimizations));
    g_pWindowFadeoutCreateHook = create_interleaved_stacking_hook("create", "Desktop::CWindowFadeout::create(", rc<const void*>(&hook_windowFadeoutCreate));
}

static void hook_fullscreen_focus() {
    TRACY_ZONE;
    const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "rawWindowFocus");
    for (const auto& m : METHODS) {
        if (m.demangled.find("Desktop::CFocusState::rawWindowFocus(") == std::string::npos)
            continue;

        g_pRawWindowFocusHook = HyprlandAPI::createFunctionHook(globals->api, m.address, rc<void*>(&hook_rawWindowFocus));
        if (g_pRawWindowFocusHook && g_pRawWindowFocusHook->hook())
            return;

        break;
    }

    notify("Couldn't hook rawWindowFocus");
}

static void hook_fullscreen_rendering() {
    TRACY_ZONE;
    const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "renderWorkspaceWindowsFullscreen");
    for (const auto& m : METHODS) {
        if (m.demangled.find("Render::IHyprRenderer::renderWorkspaceWindowsFullscreen(") == std::string::npos || m.demangled.find("Render::eSceneMode") == std::string::npos)
            continue;

        g_pRenderWorkspaceWindowsFullscreenHook = HyprlandAPI::createFunctionHook(globals->api, m.address, rc<void*>(&hook_renderWorkspaceWindowsFullscreen));
        if (g_pRenderWorkspaceWindowsFullscreenHook && g_pRenderWorkspaceWindowsFullscreenHook->hook())
            return;

        break;
    }

    notify("Couldn't hook renderWorkspaceWindowsFullscreen");
}

static CFunctionHook* toggle_floating_hook = nullptr;

static void on_toggle_floating(Layout::CSpace* space, SP<Layout::ITarget> target) {
    TRACY_ZONE;
    struct SavedPosition {
        WP<Layout::ITarget> target;
        WP<Layout::CSpace> space;
        Vector2D offset;
    };
    static std::vector<SavedPosition> positions;
    std::erase_if(positions, [](const auto& saved) { return saved.target.expired() || saved.space.expired(); });

    // Dragging temporarily floats tiles, including while dragEnd clears its target.
    const bool remember = target && g_layoutManager->dragController()->mode() == MBIND_INVALID;
    std::optional<Vector2D> restore;
    if (remember) {
        const auto saved = std::ranges::find_if(positions, [&](const auto& entry) { return entry.target == target; });
        if (target->floating()) {
            const SavedPosition position{target, target->space(), target->position().pos() - space->workArea(true).pos()};
            if (saved == positions.end())
                positions.push_back(position);
            else
                *saved = position;
        } else if (saved != positions.end() && saved->space == target->space())
            restore = space->workArea(true).pos() + saved->offset;
    }

    using Original = void (*)(Layout::CSpace*, SP<Layout::ITarget>);
    rc<Original>(toggle_floating_hook->m_original)(space, target);
    if (remember && target->floating() && target->space().get() == space) {
        // Keep Hyprland's restored size and update the floating layout's geometry too.
        const auto size = target->position().size();
        g_layoutManager->setTargetGeom(CBox{restore.value_or(space->workArea(true).middle() - size / 2.F), size}, target);
    }
}

static void hook_floating_position_restore() {
    TRACY_ZONE;
    for (const auto& method : HyprlandAPI::findFunctionsByName(globals->api, "toggleTargetFloating")) {
        if (!method.demangled.starts_with("Layout::CSpace::toggleTargetFloating("))
            continue;
        toggle_floating_hook = HyprlandAPI::createFunctionHook(globals->api, method.address, rc<void*>(&on_toggle_floating));
        if (toggle_floating_hook && toggle_floating_hook->hook())
            return;
        if (toggle_floating_hook)
            HyprlandAPI::removeFunctionHook(globals->api, toggle_floating_hook);
        toggle_floating_hook = nullptr;
        break;
    }
    notify("Couldn't hook floating-mode changes; previous floating positions will not be restored");
}

static CFunctionHook* native_drag_end_hook = nullptr;
static CFunctionHook* native_drag_begin_hook = nullptr;

static void on_native_drag_begin(Layout::Supplementary::CDragStateController* controller, SP<Layout::ITarget> target,
                                 eMouseBindMode mode, std::optional<Layout::eRectCorner> edge, bool exclusiveDeviceGrab) {
    TRACY_ZONE;
    // Capture tiling before Hyprland temporarily floats the window for dragging.
    const bool tiled_move = target && !target->floating() && mode == MBIND_MOVE;
    using Original = void (*)(Layout::Supplementary::CDragStateController*, SP<Layout::ITarget>, eMouseBindMode, std::optional<Layout::eRectCorner>, bool);
    rc<Original>(native_drag_begin_hook->m_original)(controller, target, mode, edge, exclusiveDeviceGrab);
    if (!tiled_move || controller->target() != target || !validMapped(target->window()))
        return;
    native_tiled_drag_id = get_wid(target->window());
    native_tiled_drag_released = false;
    if (native_tiled_drag_id != -1 && hypriso->on_tiled_drag_started)
        hypriso->on_tiled_drag_started(native_tiled_drag_id);
}

static bool on_native_drag_end(Layout::Supplementary::CDragStateController* controller) {
    TRACY_ZONE;
    const auto target = controller->target();
    const auto mode = controller->mode();
    const bool resizing = mode == MBIND_RESIZE || mode == MBIND_RESIZE_FORCE_RATIO || mode == MBIND_RESIZE_BLOCK_RATIO;
    const auto window = target ? target->window() : nullptr;
    const int tiled_drag_id = native_tiled_drag_id;
    const bool dropped = native_tiled_drag_released && controller->dragThresholdReached();
    native_tiled_drag_id = -1;
    native_tiled_drag_released = false;
    using Original = bool (*)(Layout::Supplementary::CDragStateController*);
    const bool ended = rc<Original>(native_drag_end_hook->m_original)(controller);
    if (tiled_drag_id != -1 && hypriso->on_tiled_drag_ended)
        hypriso->on_tiled_drag_ended(tiled_drag_id, ended && dropped && validMapped(window));
    if (ended && resizing && validMapped(window) && hypriso->on_resize_ended) {
        const int id = get_wid(window);
        if (id != -1)
            hypriso->on_resize_ended(id);
    }
    return ended;
}

static void hook_native_drag_end() {
    TRACY_ZONE;
    for (const auto& method : HyprlandAPI::findFunctionsByName(globals->api, "dragEnd")) {
        if (method.demangled != "Layout::Supplementary::CDragStateController::dragEnd()")
            continue;
        native_drag_end_hook = HyprlandAPI::createFunctionHook(globals->api, method.address, rc<void*>(&on_native_drag_end));
        if (native_drag_end_hook && native_drag_end_hook->hook())
            return;
        if (native_drag_end_hook)
            HyprlandAPI::removeFunctionHook(globals->api, native_drag_end_hook);
        native_drag_end_hook = nullptr;
        break;
    }
    notify("Couldn't hook native resize completion; resized window sizes will not be remembered");
}

static void hook_native_drag_begin() {
    TRACY_ZONE;
    // Opening the switcher also requires a working completion hook to close it.
    if (!native_drag_end_hook)
        return;
    for (const auto& method : HyprlandAPI::findFunctionsByName(globals->api, "dragBegin")) {
        if (!method.demangled.starts_with("Layout::Supplementary::CDragStateController::dragBegin("))
            continue;
        native_drag_begin_hook = HyprlandAPI::createFunctionHook(globals->api, method.address, rc<void*>(&on_native_drag_begin));
        if (native_drag_begin_hook && native_drag_begin_hook->hook())
            return;
        if (native_drag_begin_hook)
            HyprlandAPI::removeFunctionHook(globals->api, native_drag_begin_hook);
        native_drag_begin_hook = nullptr;
        break;
    }
    notify("Couldn't hook native tiled dragging; the drag workspace switcher will be unavailable for tiled windows");
}

struct PendingDesktopDrop {
    int read_fd = -1;
    wl_event_source* fd_source = nullptr;
    wl_event_source* timeout_source = nullptr;
    WP<IDataSource> source;
    std::string mime;
    std::string suggested_name;
    std::vector<std::string> fallback_uris;
    std::string buffer;
    float x = 0;
    float y = 0;
};

static CFunctionHook* dnd_pointer_focus_hook = nullptr;
static CFunctionHook* dnd_drop_drag_hook = nullptr;
static WP<IDataSource> desktop_dnd_source;
static std::vector<PendingDesktopDrop*> pending_desktop_drops;

static void cleanup_pending_desktop_drop(PendingDesktopDrop* drop, bool cancel_source) {
    TRACY_ZONE;
    if (!drop)
        return;
    std::erase(pending_desktop_drops, drop);
    if (drop->fd_source) {
        wl_event_source_remove(drop->fd_source);
        drop->fd_source = nullptr;
    }
    if (drop->timeout_source) {
        wl_event_source_remove(drop->timeout_source);
        drop->timeout_source = nullptr;
    }
    if (drop->read_fd != -1) {
        close(drop->read_fd);
        drop->read_fd = -1;
    }
    if (cancel_source) {
        if (auto src = drop->source.lock())
            src->cancelled();
    }
    delete drop;
}

static std::string mime_for_image_ext(std::string ext) {
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (ext == ".png") return "image/png";
    if (ext == ".webp") return "image/webp";
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".gif") return "image/gif";
    if (ext == ".bmp") return "image/bmp";
    if (ext == ".svg") return "image/svg+xml";
    if (ext == ".avif") return "image/avif";
    return {};
}

static std::string choose_dnd_image_mime(const SP<IDataSource>& source, const std::string& preferred_ext = {}) {
    TRACY_ZONE;
    if (!source)
        return {};
    const auto mimes = source->mimes();
    if (!preferred_ext.empty()) {
        const std::string want = mime_for_image_ext(preferred_ext);
        if (!want.empty() && std::ranges::find(mimes, want) != mimes.end())
            return want;
    }
    static constexpr const char* kPreferredImageMimes[] = {
        "image/png",
        "image/webp",
        "image/jpeg",
        "image/gif",
        "image/bmp",
        "image/svg+xml",
    };
    for (const char* m : kPreferredImageMimes) {
        if (std::ranges::find(mimes, m) != mimes.end())
            return m;
    }
    for (const auto& m : mimes) {
        if (m.starts_with("image/") && m != "image/x-icon" && m != "image/vnd.microsoft.icon")
            return m;
    }
    for (const auto& m : mimes) {
        if (m.starts_with("image/"))
            return m;
    }
    return {};
}

static std::string choose_desktop_dnd_mime(const SP<IDataSource>& source) {
    TRACY_ZONE;
    if (!source)
        return {};
    const auto mimes = source->mimes();
    if (std::ranges::find(mimes, "text/uri-list") != mimes.end())
        return "text/uri-list";
    return choose_dnd_image_mime(source);
}

static bool desktop_drop_target_available() {
    TRACY_ZONE;
    if (!hypriso || (!hypriso->on_desktop_files_dropped && !hypriso->on_desktop_image_dropped && !hypriso->on_desktop_uris_dropped))
        return false;
    if (hypriso->can_accept_desktop_drop && !hypriso->can_accept_desktop_drop())
        return false;
    const bool showing_desktop = show_desktop::is_opened() && !show_desktop::is_closing();
    if (overview::is_showing() || screenshot_tool::is_open() || (hypriso->whitelist_on && !showing_desktop) || g_pSessionLockManager->isSessionLocked())
        return false;
    if (!g_pSeatManager || !g_pSeatManager->m_state.dndPointerFocus.expired())
        return false;
    return true;
}

static std::vector<std::string> parse_uri_list_to_paths(const std::string& raw) {
    TRACY_ZONE;
    std::vector<std::string> paths;
    std::unordered_set<std::string> seen;
    std::istringstream stream(raw);
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty() || line[0] == '#')
            continue;
        gchar* filename = g_filename_from_uri(line.c_str(), nullptr, nullptr);
        if (!filename)
            continue;
        std::string path(filename);
        g_free(filename);
        if (!path.empty() && seen.insert(path).second)
            paths.push_back(std::move(path));
    }
    return paths;
}

static std::vector<std::string> parse_uri_list_raw_uris(const std::string& raw) {
    TRACY_ZONE;
    std::vector<std::string> uris;
    std::unordered_set<std::string> seen;
    std::istringstream stream(raw);
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty() || line[0] == '#')
            continue;
        if (seen.insert(line).second)
            uris.push_back(std::move(line));
    }
    return uris;
}

static std::string filename_hint_from_uri(const std::string& uri) {
    if (!uri.starts_with("http://") && !uri.starts_with("https://"))
        return {};
    std::string clean = uri;
    const auto qpos = clean.find_first_of("?#");
    if (qpos != std::string::npos)
        clean.resize(qpos);
    const auto slash = clean.find_last_of('/');
    if (slash == std::string::npos || slash + 1 >= clean.size())
        return {};
    std::string leaf = clean.substr(slash + 1);
    if (gchar* unescaped = g_uri_unescape_string(leaf.c_str(), nullptr)) {
        leaf = unescaped;
        g_free(unescaped);
    }
    return leaf;
}

static bool start_desktop_dnd_transfer(const SP<IDataSource>& src,
                                       const std::string& mime,
                                       float x,
                                       float y,
                                       const std::string& suggested_name = {},
                                       std::vector<std::string> fallback_uris = {});

static void finish_pending_desktop_drop(PendingDesktopDrop* drop) {
    auto raw = std::move(drop->buffer);
    auto mime = std::move(drop->mime);
    auto suggested_name = std::move(drop->suggested_name);
    auto fallback_uris = std::move(drop->fallback_uris);
    auto weak_src = drop->source;
    const float x = drop->x;
    const float y = drop->y;
    cleanup_pending_desktop_drop(drop, false);

    auto src = weak_src.lock();
    if (mime == "text/uri-list") {
        auto paths = parse_uri_list_to_paths(raw);
        if (!paths.empty()) {
            if (src)
                src->sendDndFinished();
            if (hypriso && hypriso->on_desktop_files_dropped)
                hypriso->on_desktop_files_dropped(paths, x, y);
            return;
        }
        auto uris = parse_uri_list_raw_uris(raw);
        const std::string hint = uris.empty() ? std::string{} : filename_hint_from_uri(uris[0]);
        const std::string ext_hint = hint.empty() ? std::string{} : std::filesystem::path(hint).extension().string();
        const std::string img_mime = src ? choose_dnd_image_mime(src, ext_hint) : std::string{};
        if (!img_mime.empty() && hypriso && hypriso->on_desktop_image_dropped) {
            if (start_desktop_dnd_transfer(src, img_mime, x, y, hint, std::move(uris)))
                return;
        }
        if (src)
            src->sendDndFinished();
        if (!uris.empty() && hypriso && hypriso->on_desktop_uris_dropped)
            hypriso->on_desktop_uris_dropped(uris, x, y);
        return;
    }

    if (src)
        src->sendDndFinished();
    if (!raw.empty() && hypriso && hypriso->on_desktop_image_dropped) {
        hypriso->on_desktop_image_dropped(mime, raw, suggested_name, x, y);
    } else if (!fallback_uris.empty() && hypriso && hypriso->on_desktop_uris_dropped) {
        hypriso->on_desktop_uris_dropped(fallback_uris, x, y);
    }
}

static bool start_desktop_dnd_transfer(const SP<IDataSource>& src,
                                       const std::string& mime,
                                       float x,
                                       float y,
                                       const std::string& suggested_name,
                                       std::vector<std::string> fallback_uris) {
    TRACY_ZONE;
    if (!src || mime.empty())
        return false;
    int fds[2] = {-1, -1};
    if (pipe2(fds, O_CLOEXEC | O_NONBLOCK) != 0)
        return false;

    src->send(mime, Hyprutils::OS::CFileDescriptor{fds[1]});

    auto* drop = new PendingDesktopDrop();
    drop->read_fd = fds[0];
    drop->source = src;
    drop->mime = mime;
    drop->suggested_name = suggested_name;
    drop->fallback_uris = std::move(fallback_uris);
    drop->x = x;
    drop->y = y;
    pending_desktop_drops.push_back(drop);

    drop->timeout_source = wl_event_loop_add_timer(
        g_pCompositor->m_wlEventLoop,
        [](void* data) -> int {
            cleanup_pending_desktop_drop(static_cast<PendingDesktopDrop*>(data), true);
            return 0;
        },
        drop);
    if (drop->timeout_source)
        wl_event_source_timer_update(drop->timeout_source, mime == "text/uri-list" ? 2000 : 5000);

    drop->fd_source = wl_event_loop_add_fd(
        g_pCompositor->m_wlEventLoop,
        drop->read_fd,
        WL_EVENT_READABLE | WL_EVENT_HANGUP | WL_EVENT_ERROR,
        [](int fd, uint32_t mask, void* data) -> int {
            auto* drop = static_cast<PendingDesktopDrop*>(data);
            const size_t max_bytes = drop->mime == "text/uri-list" ? (4 * 1024 * 1024) : (64 * 1024 * 1024);
            char buf[8192];
            while (true) {
                const ssize_t n = read(fd, buf, sizeof(buf));
                if (n > 0) {
                    if (drop->buffer.size() + static_cast<size_t>(n) > max_bytes) {
                        cleanup_pending_desktop_drop(drop, true);
                        return 0;
                    }
                    drop->buffer.append(buf, static_cast<size_t>(n));
                    continue;
                }
                if (n == 0) {
                    finish_pending_desktop_drop(drop);
                    return 0;
                }
                if (errno == EINTR)
                    continue;
                if (errno == EAGAIN || errno == EWOULDBLOCK)
                    break;
                cleanup_pending_desktop_drop(drop, true);
                return 0;
            }
            if (mask & (WL_EVENT_HANGUP | WL_EVENT_ERROR)) {
                finish_pending_desktop_drop(drop);
            }
            return 0;
        },
        drop);

    if (!drop->fd_source) {
        cleanup_pending_desktop_drop(drop, true);
        return false;
    }
    return true;
}

static void on_dnd_pointer_focus(CSeatManager* seat, SP<CWLSurfaceResource> surface, const Vector2D& local) {
    TRACY_ZONE;
    auto src = PROTO::data ? PROTO::data->m_dnd.currentSource.lock() : nullptr;
    if (surface && src && desktop_dnd_source == src) {
        desktop_dnd_source.reset();
        src->accepted("");
        src->sendDndAction(WL_DATA_DEVICE_MANAGER_DND_ACTION_NONE);
    }

    // Drag startup clears ordinary pointer focus while retaining the origin.
    // A later null-to-null focus request is a hit on the bare desktop.
    const bool bare_desktop = src && !surface && !seat->m_state.pointerFocus;
    using Original = void (*)(CSeatManager*, SP<CWLSurfaceResource>, const Vector2D&);
    rc<Original>(dnd_pointer_focus_hook->m_original)(seat, surface, local);
    const std::string mime = bare_desktop ? choose_desktop_dnd_mime(src) : std::string{};
    if (!bare_desktop || desktop_dnd_source == src || mime.empty())
        return;

    if (seat->m_state.dndPointerFocus) {
        seat->m_state.dndPointerFocus.reset();
        seat->m_events.dndPointerFocusChange.emit();
        PROTO::data->m_dnd.focusedDevice.reset();
    }
    if (!desktop_drop_target_available())
        return;

    src->accepted(mime);
    const uint32_t actions = src->actions();
    if (actions & WL_DATA_DEVICE_MANAGER_DND_ACTION_ASK)
        src->sendDndAction(WL_DATA_DEVICE_MANAGER_DND_ACTION_ASK);
    else if (actions & WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY)
        src->sendDndAction(WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY);
    else if (actions & WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE)
        src->sendDndAction(WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE);
    desktop_dnd_source = src;
}

static void on_dnd_drop_drag(CWLDataDeviceProtocol* thisptr) {
    TRACY_ZONE;
    desktop_dnd_source.reset();

    if (thisptr && thisptr == PROTO::data.get() && thisptr->dndActive() && desktop_drop_target_available()) {
        auto src = thisptr->m_dnd.currentSource.lock();
        const std::string mime = choose_desktop_dnd_mime(src);
        if (!mime.empty()) {
            const auto pos = g_pInputManager->getMouseCoordsInternal();
            src->accepted(mime);
            const uint32_t actions = src->actions();
            if (actions & WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY)
                src->sendDndAction(WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY);
            else if (actions & WL_DATA_DEVICE_MANAGER_DND_ACTION_ASK)
                src->sendDndAction(WL_DATA_DEVICE_MANAGER_DND_ACTION_ASK);
            else if (actions & WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE)
                src->sendDndAction(WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE);

            src->sendDndDropPerformed();
            const bool started = start_desktop_dnd_transfer(src, mime, static_cast<float>(pos.x), static_cast<float>(pos.y));

            if (thisptr->m_dnd.overriddenCursor)
                Pointer::Cursor::overrideController->unsetOverride(Pointer::Cursor::CURSOR_OVERRIDE_DND);
            thisptr->m_dnd.overriddenCursor = false;
            thisptr->cleanupDndState(true, true, true);
            if (!started)
                src->cancelled();
            return;
        }
    }

    using Original = void (*)(CWLDataDeviceProtocol*);
    rc<Original>(dnd_drop_drag_hook->m_original)(thisptr);
}

static void hook_desktop_dnd() {
    TRACY_ZONE;
    for (const auto& method : HyprlandAPI::findFunctionsByName(globals->api, "setPointerFocus")) {
        if (!method.demangled.starts_with("CSeatManager::setPointerFocus("))
            continue;
        dnd_pointer_focus_hook = HyprlandAPI::createFunctionHook(globals->api, method.address, rc<void*>(&on_dnd_pointer_focus));
        if (dnd_pointer_focus_hook && dnd_pointer_focus_hook->hook())
            break;
        if (dnd_pointer_focus_hook)
            HyprlandAPI::removeFunctionHook(globals->api, dnd_pointer_focus_hook);
        dnd_pointer_focus_hook = nullptr;
    }
    for (const auto& method : HyprlandAPI::findFunctionsByName(globals->api, "dropDrag")) {
        if (method.demangled != "CWLDataDeviceProtocol::dropDrag()")
            continue;
        dnd_drop_drag_hook = HyprlandAPI::createFunctionHook(globals->api, method.address, rc<void*>(&on_dnd_drop_drag));
        if (dnd_drop_drag_hook && dnd_drop_drag_hook->hook())
            break;
        if (dnd_drop_drag_hook)
            HyprlandAPI::removeFunctionHook(globals->api, dnd_drop_drag_hook);
        dnd_drop_drag_hook = nullptr;
    }
}

static CFunctionHook* g_pAddNotificationHook = nullptr;

static bool is_suppressed_startup_notification(const std::string& text) {
    TRACY_ZONE;
    const auto engine = I18n::i18nEngine();
    if (!engine)
        return false;
    return text == engine->localize(I18n::TXT_KEY_NOTIF_NO_GUIUTILS) ||
           text == engine->localize(I18n::TXT_KEY_NOTIF_NO_WATCHDOG);
}

static std::string hypr_icon_name(eIcons icon) {
    TRACY_ZONE;
    switch (icon) {
        case ICON_WARNING:  return "dialog-warning";
        case ICON_INFO:     return "dialog-information";
        case ICON_HINT:     return "dialog-information";
        case ICON_ERROR:    return "dialog-error";
        case ICON_CONFUSED: return "dialog-question";
        case ICON_OK:       return "emblem-default";
        default:            return "";
    }
}

static void forward_hyprland_notification(const std::string& text, float timeMs, eIcons icon) {
    TRACY_ZONE;
    NotificationInfo ni;
    ni.summary = text;
    ni.app_name = "Hyprland";
    ni.app_icon = hypr_icon_name(icon);
    ni.expire_timeout_in_milliseconds = timeMs > 0.f ? (dbus_int32_t) std::round(timeMs) : 5000;
    dock::show_notification(ni);
}

static SP<Notification::CNotification> hook_addNotification(
    Notification::CNotificationOverlay* thisptr,
    const std::string& text,
    const CHyprColor& color,
    const float timeMs,
    const eIcons icon,
    const float fontSize) {
    TRACY_ZONE;
    if (is_suppressed_startup_notification(text))
        return nullptr;
    forward_hyprland_notification(text, timeMs, icon);
    return makeShared<Notification::CNotification>(std::string{text}, timeMs, color, icon, fontSize);
}

static void suppress_startup_notifications() {
    TRACY_ZONE;
    if (auto& overlay = Notification::overlay()) {
        for (const auto& notif : overlay->getNotifications()) {
            if (!notif)
                continue;
            if (!is_suppressed_startup_notification(notif->text()))
                forward_hyprland_notification(notif->text(), notif->timeMs(), notif->icon());
            overlay->dismissNotification(notif);
        }
    }

    const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "addNotification");
    for (const auto& m : METHODS) {
        if (m.demangled.find("CNotificationOverlay::addNotification(") == std::string::npos)
            continue;

        g_pAddNotificationHook = HyprlandAPI::createFunctionHook(globals->api, m.address, rc<void*>(&hook_addNotification));
        if (g_pAddNotificationHook && g_pAddNotificationHook->hook())
            return;

        if (g_pAddNotificationHook) {
            HyprlandAPI::removeFunctionHook(globals->api, g_pAddNotificationHook);
            g_pAddNotificationHook = nullptr;
        }
        break;
    }
}

void HyprIso::create_hooks() {
#ifdef TRACY_ENABLE
  ZoneScoped;
#endif
    if (!early_render_initialized)
        previously_seen_instance_signature = get_previous_instance_signature();
    // detect_csd_request_change();
    fix_window_corner_rendering();
    hook_default_monitor_scale();
    hook_x11_read_prop();
    hook_snap_geometry();
    hook_shadow_decorations();
    //disable_default_alt_tab_behaviour();
    detect_x11_move_resize_requests();    
    overwrite_min();
    hook_render_functions();
    overwrite_defaults();
    hook_maximize_minimize();
    hook_dock_change();
    hook_monitor_arrange();
    hook_popup_creation_and_destruction();
    hook_use_shader();
    hook_load_shader();
    // hook_monitor_render();
    hook_hidden_state_change();
    hook_subsurface_commit();
    hook_default_config();
    hook_vec_to_win();
    hook_mouse_down_kill();
    hook_fullscreen_focus();
    hook_fullscreen_rendering();
    hook_interleaved_rendering();
    hook_floating_position_restore();
    hook_native_drag_end();
    hook_native_drag_begin();
    hook_desktop_dnd();
    suppress_startup_notifications();

    if (g_pXWayland->m_wm) {
        auto connection = g_pXWayland->m_wm->getConnection();
        xcb_intern_atom_cookie_t *c = xcb_ewmh_init_atoms(connection, &ewmh);
        xcb_ewmh_init_atoms_replies(&ewmh, c, NULL);
        xcb_flush(connection);
    }
    
    //create_custom_shaders();
}

bool xcb_get_transient_for(xcb_connection_t* conn, xcb_window_t window, xcb_window_t* out) {
    TRACY_ZONE;
    xcb_get_property_cookie_t cookie = xcb_get_property(conn, 0, window, XCB_ATOM_WM_TRANSIENT_FOR, XCB_ATOM_WINDOW, 0, 1);
    xcb_get_property_reply_t* reply = xcb_get_property_reply(conn, cookie, NULL);

    if (!reply)
        return false;

    bool ok = false;
    if (xcb_get_property_value_length(reply) == sizeof(xcb_window_t)) {
        if (out)
            *out = *(xcb_window_t*)xcb_get_property_value(reply);
        ok = true;
    }

    free(reply);
    return ok;
}

// Parses _MOTIF_WM_HINTS (flags, functions, decorations; Motif 2.0 has 5 longs, only the first 3 matter).
// Openbox accepts any property with at least those 3 elements, so we do too.
static ObMwmHints parse_mwm_hints(xcb_get_property_reply_t* reply) {
    TRACY_ZONE;
    ObMwmHints hints = {0, 0, 0};
    if (!reply || reply->format != 32 || xcb_get_property_value_length(reply) < (int)(OB_MWM_ELEMENTS * sizeof(uint32_t)))
        return hints;
    const auto values = (const uint32_t*)xcb_get_property_value(reply);
    hints.flags       = values[0];
    hints.functions   = values[1];
    hints.decorations = values[2];
    return hints;
}

// Atoms that aren't in HYPRATOMS, interned once each.
static uint32_t interned_atom(xcb_connection_t* conn, const std::string& name) {
    TRACY_ZONE;
    static std::unordered_map<std::string, uint32_t> cache;
    if (const auto it = cache.find(name); it != cache.end())
        return it->second;
    if (!conn)
        return XCB_ATOM_NONE;

    uint32_t atom   = XCB_ATOM_NONE;
    auto     cookie = xcb_intern_atom(conn, 0, name.size(), name.c_str());
    if (auto reply = xcb_intern_atom_reply(conn, cookie, nullptr)) {
        atom = reply->atom;
        free(reply);
    }
    cache[name] = atom;
    return atom;
}

static uint32_t wine_exstyle_atom(xcb_connection_t* conn) {
    return interned_atom(conn, "_WINE_HWND_EXSTYLE");
}

constexpr uint32_t WINE_WS_EX_LAYERED = 0x00080000;

// _WINE_HWND_EXSTYLE mirrors the Win32 extended window style as a single CARDINAL.
static uint32_t parse_wine_exstyle(xcb_get_property_reply_t* reply) {
    if (!reply || reply->format != 32 || xcb_get_property_value_length(reply) < (int)sizeof(uint32_t))
        return 0;
    return *(const uint32_t*)xcb_get_property_value(reply);
}

// Hyprland doesn't read _MOTIF_WM_HINTS or _WINE_HWND_EXSTYLE when a window maps. Both requests go out
// before waiting on either, so this is one blocking round-trip, once per window; after that
// hook_OnReadProp keeps them current from the property-change replies.
static void read_x11_props(HyprWindow* hw, xcb_connection_t* conn) {
    TRACY_ZONE;
    hw->x11_props_valid = true;
    const auto win      = mw_client_id(hw->w);
    const auto motif    = HYPRATOMS.find("_MOTIF_WM_HINTS");
    if (!conn || !win || motif == HYPRATOMS.end())
        return;

    const auto exstyle_atom   = wine_exstyle_atom(conn);
    auto       motif_cookie   = xcb_get_property(conn, 0, win, motif->second, XCB_GET_PROPERTY_TYPE_ANY, 0, 5);
    auto       exstyle_cookie = xcb_get_property(conn, 0, win, exstyle_atom, XCB_ATOM_CARDINAL, 0, 1);

    auto motif_reply = xcb_get_property_reply(conn, motif_cookie, nullptr);
    hw->mwm          = parse_mwm_hints(motif_reply);
    free(motif_reply);

    auto exstyle_reply = xcb_get_property_reply(conn, exstyle_cookie, nullptr);
    hw->wine_exstyle   = exstyle_atom == XCB_ATOM_NONE ? 0 : parse_wine_exstyle(exstyle_reply);
    free(exstyle_reply);
}

// _KDE_NET_WM_WINDOW_TYPE_OVERRIDE isn't in HYPRATOMS.
static uint32_t kde_override_atom(xcb_connection_t* conn) {
    return interned_atom(conn, "_KDE_NET_WM_WINDOW_TYPE_OVERRIDE");
}

// Openbox's client_get_type_and_transientness(), plus the transient window types Openbox predates
// (popup/dropdown menus, tooltips, notifications, combo boxes, DnD icons), which we never treat as
// windows: no titlebar, no functions, not in the dock or alt-tab.
static void x11_get_type_and_transientness(SX11Info& info, const SP<CXWaylandSurface>& surface, xcb_connection_t* conn) {
    TRACY_ZONE;
    // Atom ids are fixed once XWayland is up, so resolve them on first use instead of per lookup.
    static const auto TYPES = [] {
        const std::array<std::pair<const char*, ObClientType>, 8> NAMES = {{
            {"_NET_WM_WINDOW_TYPE_DESKTOP", OB_CLIENT_TYPE_DESKTOP},
            {"_NET_WM_WINDOW_TYPE_DOCK", OB_CLIENT_TYPE_DOCK},
            {"_NET_WM_WINDOW_TYPE_TOOLBAR", OB_CLIENT_TYPE_TOOLBAR},
            {"_NET_WM_WINDOW_TYPE_MENU", OB_CLIENT_TYPE_MENU},
            {"_NET_WM_WINDOW_TYPE_UTILITY", OB_CLIENT_TYPE_UTILITY},
            {"_NET_WM_WINDOW_TYPE_SPLASH", OB_CLIENT_TYPE_SPLASH},
            {"_NET_WM_WINDOW_TYPE_DIALOG", OB_CLIENT_TYPE_DIALOG},
            {"_NET_WM_WINDOW_TYPE_NORMAL", OB_CLIENT_TYPE_NORMAL},
        }};
        std::array<std::pair<uint32_t, ObClientType>, 8> resolved = {};
        for (size_t i = 0; i < NAMES.size(); i++) {
            const auto it = HYPRATOMS.find(NAMES[i].first);
            resolved[i]   = {it == HYPRATOMS.end() ? (uint32_t)XCB_ATOM_NONE : it->second, NAMES[i].second};
        }
        return resolved;
    }();
    static const auto POPUP_TYPES = [] {
        const std::array<const char*, 6> NAMES = {
            "_NET_WM_WINDOW_TYPE_POPUP_MENU", "_NET_WM_WINDOW_TYPE_DROPDOWN_MENU", "_NET_WM_WINDOW_TYPE_TOOLTIP",
            "_NET_WM_WINDOW_TYPE_NOTIFICATION", "_NET_WM_WINDOW_TYPE_COMBO", "_NET_WM_WINDOW_TYPE_DND",
        };
        std::array<uint32_t, 6> resolved = {};
        for (size_t i = 0; i < NAMES.size(); i++) {
            const auto it = HYPRATOMS.find(NAMES[i]);
            resolved[i]   = it == HYPRATOMS.end() ? (uint32_t)XCB_ATOM_NONE : it->second;
        }
        return resolved;
    }();

    const auto KDE_OVERRIDE = kde_override_atom(conn);
    bool       typed        = false;

    // _NET_WM_WINDOW_TYPE is ordered by preference: use the first value we know about.
    for (const auto atom : surface->m_atoms) {
        if (atom == XCB_ATOM_NONE)
            continue;
        for (const auto& [type_atom, type] : TYPES) {
            if (type_atom != atom)
                continue;
            info.type = type;
            typed     = true;
            break;
        }
        if (!typed && std::ranges::find(POPUP_TYPES, atom) != POPUP_TYPES.end()) {
            info.popup = true;
            typed      = true;
        }
        if (!typed && KDE_OVERRIDE != XCB_ATOM_NONE && atom == KDE_OVERRIDE) {
            // prevent this window from getting any decor or functionality
            info.mwm.flags &= (OB_MWM_FLAG_FUNCTIONS | OB_MWM_FLAG_DECORATIONS);
            info.mwm.decorations = 0;
            info.mwm.functions   = 0;
        }
        if (typed)
            break;
    }

    info.has_transient_for = surface->m_transient;
    info.has_parent        = !!surface->m_parent;
    info.transient         = info.has_transient_for;

    // No type hint: a transient is a dialog, anything else a normal window.
    if (!typed)
        info.type = info.transient ? OB_CLIENT_TYPE_DIALOG : OB_CLIENT_TYPE_NORMAL;

    if (info.popup || info.type == OB_CLIENT_TYPE_DIALOG || info.type == OB_CLIENT_TYPE_TOOLBAR || info.type == OB_CLIENT_TYPE_MENU ||
        info.type == OB_CLIENT_TYPE_UTILITY)
        info.transient = true;
}

// A window whose min and max size hints meet can't be resized. This is dwm's isfixed (max == min) widened
// to Openbox's rule (min never below max), which also catches bogus hints where min > max.
static bool x11_fixed_size(const SP<CXWaylandSurface>& surface) {
    TRACY_ZONE;
    const auto hints = surface->m_sizeHints.get();
    if (!hints)
        return false;
    if (hints->min_width <= 0 || hints->min_height <= 0 || hints->max_width <= 0 || hints->max_height <= 0)
        return false;
    return hints->min_width >= hints->max_width && hints->min_height >= hints->max_height;
}

// Openbox's client_setup_default_decor_and_functions(): start with everything, strip what the type
// doesn't allow, then apply the Motif hints subtractively.
static void x11_setup_decor_and_functions(SX11Info& info) {
    TRACY_ZONE;
    info.decorations = OB_FRAME_DECOR_TITLEBAR | OB_FRAME_DECOR_HANDLE | OB_FRAME_DECOR_GRIPS | OB_FRAME_DECOR_BORDER | OB_FRAME_DECOR_ICON | OB_FRAME_DECOR_ALLDESKTOPS |
        OB_FRAME_DECOR_ICONIFY | OB_FRAME_DECOR_MAXIMIZE | OB_FRAME_DECOR_SHADE | OB_FRAME_DECOR_CLOSE;
    info.functions = OB_CLIENT_FUNC_RESIZE | OB_CLIENT_FUNC_MOVE | OB_CLIENT_FUNC_ICONIFY | OB_CLIENT_FUNC_MAXIMIZE | OB_CLIENT_FUNC_SHADE | OB_CLIENT_FUNC_CLOSE |
        OB_CLIENT_FUNC_BELOW | OB_CLIENT_FUNC_ABOVE | OB_CLIENT_FUNC_UNDECORATE;

    if (info.fixed_size)
        info.functions &= ~OB_CLIENT_FUNC_RESIZE;

    if (info.popup) {
        info.decorations = 0;
        info.functions   = 0;
        return;
    }

    switch (info.type) {
        case OB_CLIENT_TYPE_NORMAL:
        case OB_CLIENT_TYPE_DIALOG: info.functions |= OB_CLIENT_FUNC_FULLSCREEN; break;
        case OB_CLIENT_TYPE_UTILITY: break;
        case OB_CLIENT_TYPE_MENU:
        case OB_CLIENT_TYPE_TOOLBAR:
            info.decorations &= ~(OB_FRAME_DECOR_ICONIFY | OB_FRAME_DECOR_MAXIMIZE);
            info.functions &= ~(OB_CLIENT_FUNC_ICONIFY | OB_CLIENT_FUNC_MAXIMIZE);
            break;
        case OB_CLIENT_TYPE_SPLASH:
            info.decorations = 0;
            info.functions   = OB_CLIENT_FUNC_MOVE;
            break;
        case OB_CLIENT_TYPE_DESKTOP:
            info.decorations = 0;
            info.functions   = 0;
            break;
        case OB_CLIENT_TYPE_DOCK:
            info.decorations = 0;
            info.functions   = OB_CLIENT_FUNC_BELOW;
            break;
    }

    if (info.decorations == 0)
        info.functions &= ~OB_CLIENT_FUNC_UNDECORATE;

    // No title and no handle means no decorations at all, but keep the border if asked for.
    if ((info.mwm.flags & OB_MWM_FLAG_DECORATIONS) && !(info.mwm.decorations & OB_MWM_DECOR_ALL) &&
        !(info.mwm.decorations & (OB_MWM_DECOR_HANDLE | OB_MWM_DECOR_TITLE)))
        info.decorations = (info.mwm.decorations & OB_MWM_DECOR_BORDER) ? OB_FRAME_DECOR_BORDER : 0;

    // Motif may only take away resize and move; like Openbox, never let it kill buttons or close.
    if (info.mwm.flags & OB_MWM_FLAG_FUNCTIONS) {
        // With ALL set, the listed functions are exclusions.
        const auto allowed = (info.mwm.functions & OB_MWM_FUNC_ALL) ? ~info.mwm.functions : info.mwm.functions;
        if (!(allowed & OB_MWM_FUNC_RESIZE))
            info.functions &= ~OB_CLIENT_FUNC_RESIZE;
        if (!(allowed & OB_MWM_FUNC_MOVE))
            info.functions &= ~OB_CLIENT_FUNC_MOVE;
    }

    if (!(info.functions & OB_CLIENT_FUNC_SHADE))
        info.decorations &= ~OB_FRAME_DECOR_SHADE;
    if (!(info.functions & OB_CLIENT_FUNC_ICONIFY))
        info.decorations &= ~OB_FRAME_DECOR_ICONIFY;
    if (!(info.functions & OB_CLIENT_FUNC_RESIZE))
        info.decorations &= ~(OB_FRAME_DECOR_GRIPS | OB_FRAME_DECOR_HANDLE);

    // can't maximize without moving/resizing
    if (!((info.functions & OB_CLIENT_FUNC_MAXIMIZE) && (info.functions & OB_CLIENT_FUNC_MOVE) && (info.functions & OB_CLIENT_FUNC_RESIZE))) {
        info.functions &= ~OB_CLIENT_FUNC_MAXIMIZE;
        info.decorations &= ~OB_FRAME_DECOR_MAXIMIZE;
    }
}

// Classification of an X11 window. Computed on first query, then cached until one of the properties it's
// built from changes (see hook_OnReadProp); recomputing is pure CPU work on data Hyprland already holds. Wayland windows get the default: a normal window that can do everything.
static const SX11Info& x11_info(HyprWindow* hw) {
    TRACY_ZONE;
    static const SX11Info DEFAULT_INFO = [] {
        SX11Info info;
        x11_setup_decor_and_functions(info);
        return info;
    }();

    if (!hw || !mw_is_x11(hw->w) || !mw_backend_valid(hw->w))
        return DEFAULT_INFO;
    if (hw->x11_info_valid)
        return hw->x11_info;

    const auto backend = dynamic_cast<Desktop::View::CX11Backend*>(&hw->w->backend());
    const auto surface = backend ? backend->m_xwaylandSurface.lock() : nullptr;
    if (!surface)
        return DEFAULT_INFO;

    xcb_connection_t* conn    = (g_pXWayland && g_pXWayland->m_wm) ? g_pXWayland->m_wm->getConnection() : nullptr;

    if (!hw->x11_props_valid)
        read_x11_props(hw, conn);

    SX11Info info;
    info.mwm     = hw->mwm;
    info.no_blur = hw->wine_exstyle & WINE_WS_EX_LAYERED;
    x11_get_type_and_transientness(info, surface, conn);
    info.fixed_size = x11_fixed_size(surface);
    x11_setup_decor_and_functions(info);

    hw->x11_info       = info;
    hw->x11_info_valid = true;
    return hw->x11_info;
}

static HyprWindow* hyprwindow_for(int id) {
    TRACY_ZONE;
    for (auto hw : hyprwindows)
        if (hw->id == id)
            return hw;
    return nullptr;
}

// Windows' layered windows (WS_EX_LAYERED) paint per-pixel alpha that is meant to show what's behind
// them as-is; Windows never blurs them, and blurring their whole box smears the transparent parts.
static bool x11_skip_blur(const PHLWINDOW& w) {
    TRACY_ZONE;
    if (!mw_is_x11(w))
        return false;
    for (auto hw : hyprwindows)
        if (hw->w == w)
            return x11_info(hw).no_blur;
    return false;
}

bool HyprIso::alt_tabbable(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto hw = hyprwindow_for(id);
    if (!hw)
        return false;

    if (mw_is_x11(hw->w)) {
        const auto& info = x11_info(hw);
        if (info.popup)
            return false;
        // Normal windows, plus dialogs that stand on their own (typed as a dialog but transient for nothing).
        const bool standalone_dialog = info.type == OB_CLIENT_TYPE_DIALOG && !info.has_transient_for;
        if (info.type != OB_CLIENT_TYPE_NORMAL && !standalone_dialog)
            return false;
    }

    for (const auto& w : Desktop::windowState()->windows())
        if (w == hw->w && w->m_isMapped)
            return true;
    return false;
}

static bool wayland_fixed_size(HyprWindow* hw) {
    TRACY_ZONE;
    const auto surface = mw_wayland_resource(hw->w);
    const auto toplevel = surface ? surface->m_toplevel.lock() : nullptr;
    if (!toplevel)
        return false;
    const auto& hints = toplevel->m_current;
    return hints.maxSize.x > 0 && hints.maxSize.y > 0 &&
        hints.minSize.x >= hints.maxSize.x && hints.minSize.y >= hints.maxSize.y;
}

bool HyprIso::resizable(int id) {
    TRACY_ZONE;
    const auto hw = hyprwindow_for(id);
    if (!hw || !hw->w)
        return false;
    if (!mw_is_x11(hw->w))
        return !wayland_fixed_size(hw);
    return x11_info(hw).functions & OB_CLIENT_FUNC_RESIZE;
}

bool HyprIso::can_maximize(int id) {
    TRACY_ZONE;
    const auto hw = hyprwindow_for(id);
    if (!hw || !hw->w)
        return false;
    if (!mw_is_x11(hw->w))
        return !wayland_fixed_size(hw);
    return x11_info(hw).functions & OB_CLIENT_FUNC_MAXIMIZE;
}

inline CFunctionHook* g_pOnReadProp = nullptr;
typedef void (*origOnReadProp)(void*, SP<CXWaylandSurface> XSURF, uint32_t atom, xcb_get_property_reply_t* reply);
// void CXWM::readProp(SP<CXWaylandSurface> XSURF, uint32_t atom, xcb_get_property_reply_t* reply)
// Runs for every X11 property change. When one that x11_info() is built from changes, drop the cached
// classification and let Mylar re-apply titlebar decisions (apps like Wine and Chromium flip their
// Motif hints after mapping, e.g. on entering fullscreen).
void hook_OnReadProp(void* thisptr, SP<CXWaylandSurface> XSURF, uint32_t atom, xcb_get_property_reply_t* reply) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    (*(origOnReadProp)g_pOnReadProp->m_original)(thisptr, XSURF, atom, reply);

    if (!XSURF)
        return;

    // Resolved once: this runs for every X11 property change, so keep the uninteresting ones cheap.
    static const uint32_t MOTIF       = HYPRATOMS["_MOTIF_WM_HINTS"];
    static const uint32_t TYPE        = HYPRATOMS["_NET_WM_WINDOW_TYPE"];
    static const uint32_t SIZE_HINTS  = HYPRATOMS["WM_NORMAL_HINTS"];
    static const uint32_t TRANSIENT   = XCB_ATOM_WM_TRANSIENT_FOR;
    static const uint32_t EXSTYLE     = wine_exstyle_atom(((CXWM*)thisptr)->getConnection());
    if (atom != MOTIF && atom != TYPE && atom != SIZE_HINTS && atom != TRANSIENT && (EXSTYLE == XCB_ATOM_NONE || atom != EXSTYLE))
        return;

    for (auto hw : hyprwindows) {
        if (!hw->w || !mw_is_x11(hw->w) || !mw_backend_valid(hw->w))
            continue;
        const auto backend = dynamic_cast<Desktop::View::CX11Backend*>(&hw->w->backend());
        if (!backend || backend->m_xwaylandSurface != XSURF)
            continue;

        // The reply already holds the new value; no need to ask the X server again. Until the first full
        // read, leave both alone so read_x11_props() still fetches the other one.
        if (hw->x11_props_valid && atom == MOTIF)
            hw->mwm = parse_mwm_hints(reply);
        if (hw->x11_props_valid && atom == EXSTYLE)
            hw->wine_exstyle = parse_wine_exstyle(reply);
        if (!hw->x11_info_valid)
            return; // never queried, so nothing to update: classify lazily on first use

        const auto old_decorations = hw->x11_info.decorations;
        const bool old_no_blur     = hw->x11_info.no_blur;
        hw->x11_info_valid         = false;
        if (!hw->w->m_isMapped)
            return;
        const auto& info = x11_info(hw);
        if (info.no_blur != old_no_blur)
            g_pHyprRenderer->damageWindow(hw->w);
        // Only a titlebar change needs Mylar to act; resize/maximize are read on demand.
        if (info.decorations == old_decorations)
            return;
        const int id = hw->id;
        main_thread([id]() {
            if (hypriso->on_x11_hints_changed)
                hypriso->on_x11_hints_changed(id);
        });
        return;
    }
}

static CFunctionHook* x11_snap_configure_hook = nullptr;
static CFunctionHook* snap_clamp_hook = nullptr;

static HyprWindow* snapped_window(Desktop::View::CWindow* window) {
    TRACY_ZONE;
    if (!window->m_isMapped || !hypriso->is_snapped || !window->layoutTarget()->floating())
        return nullptr;
    for (auto hw : hyprwindows) {
        if (hw->w.get() == window)
            return hypriso->is_snapped(hw->id) ? hw : nullptr;
    }
    return nullptr;
}

static void on_x11_snap_configure(Desktop::View::CWindow* window, const CBox& box) {
    TRACY_ZONE;
    // A floating X11 client can request its hinted size again after receiving the snap geometry.
    if (window->backend().isX11() && snapped_window(window)) {
        window->sendWindowSize(true);
        return;
    }
    using Original = void (*)(Desktop::View::CWindow*, const CBox&);
    rc<Original>(x11_snap_configure_hook->m_original)(window, box);
}

static bool on_snap_clamp(Desktop::View::CWindow* window, std::optional<Vector2D> minSize, std::optional<Vector2D> maxSize) {
    TRACY_ZONE;
    // Hyprland reapplies native Wayland size hints on every floating window commit.
    if (auto hw = snapped_window(window)) {
        if (auto xdg = mw_wayland_resource(hw->w)) {
            const auto goal = window->size(Desktop::View::IGeometric::GEOMETRIC_GOAL);
            const auto actual = xdg->m_current.geometry.size();
            // GTK can lower its minimum after each allocation (e.g. Lutris resizes its search entry).
            // Retry only after the client acknowledged this goal and its geometry can get closer.
            const auto possible = goal.clamp(minSize.value_or(Vector2D{1, 1}), maxSize.value_or(Vector2D{INFINITY, INFINITY}));
            const auto error = actual.distance(goal);
            if (hw->snap_configure_goal != goal || actual == goal) {
                hw->snap_configure_goal = goal;
                hw->snap_configure_error = INFINITY;
            }
            if (window->backend().reportedSize() == goal && possible.distance(goal) < error && error < hw->snap_configure_error) {
                hw->snap_configure_error = error;
                window->sendWindowSize(true);
            }
        }
        return false;
    }
    using Original = bool (*)(Desktop::View::CWindow*, std::optional<Vector2D>, std::optional<Vector2D>);
    return rc<Original>(snap_clamp_hook->m_original)(window, minSize, maxSize);
}

static void hook_snap_geometry() {
    TRACY_ZONE;
    auto hook_window_method = [](const std::string& name, void* replacement, CFunctionHook*& hook) {
        for (const auto& method : HyprlandAPI::findFunctionsByName(globals->api, name)) {
            if (!method.demangled.contains("CWindow::" + name + "("))
                continue;
            hook = HyprlandAPI::createFunctionHook(globals->api, method.address, replacement);
            if (hook && hook->hook())
                return;
            if (hook)
                HyprlandAPI::removeFunctionHook(globals->api, hook);
            hook = nullptr;
            break;
        }
        notify("Couldn't hook CWindow::" + name + " for snapped windows");
    };
    hook_window_method("onConfigureRequest", rc<void*>(&on_x11_snap_configure), x11_snap_configure_hook);
    hook_window_method("clampWindowSize", rc<void*>(&on_snap_clamp), snap_clamp_hook);
}

void hook_x11_read_prop() {
    TRACY_ZONE;
    static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "readProp");
    for (auto m : METHODS) {
        if (m.demangled.find("CXWM::readProp") == std::string::npos)
            continue;
        g_pOnReadProp = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_OnReadProp);
        g_pOnReadProp->hook();
        return;
    }
    notify("Couldn't hook CXWM::readProp; X11 windows won't react to hint changes after they open");
}

void change_root_config_path(std::string path, bool force = true) {
    TRACY_ZONE;
 //    return_default_config = true;
 //    auto default_path = g_pConfigManager->getMainConfigPath();
 //    return_default_config = false;
 //    if (!force) {
 //        if (default_path.find(conf_path()) != std::string::npos) {
 //            return;
 //        }
 //
 //        /*
 //        g_pConfigManager->m_firstExecRequests.clear();
 //        g_pConfigManager->m_firstExecDispatched = false;
 //        g_pConfigManager->m_isFirstLaunch = false;
 //
 //        later(1000, [](Timer *) {
 //            g_pConfigManager->m_firstExecDispatched = false;
 //            g_pConfigManager->m_isFirstLaunch = false;
 //            g_pConfigManager->dispatchExecOnce();
 //        });
 //        */
 //    }
 //
 //    g_pConfigManager->m_config->changeRootPath(path.c_str());
}

static std::vector<PF *> polled;
static std::mutex timers_mutex;
static std::unordered_set<Timer *> live_timers;
static int inotify_fd = -1;
static PF* inotify_poll_pf = nullptr;
static std::unordered_map<int, std::function<void(FileWatchUpdate, int)>> inotify_watchers;

struct PngWriterWorker {
    std::atomic<bool> done = false;
    std::thread thread;
};

static std::atomic<bool> png_writers_stopping = false;
static std::mutex png_writers_mutex;
static std::vector<std::shared_ptr<PngWriterWorker>> png_writers;

template <typename Fn>
static void spawn_png_writer(Fn &&fn) {
    TRACY_ZONE;
    std::lock_guard<std::mutex> lock(png_writers_mutex);
    for (int i = (int) png_writers.size() - 1; i >= 0; i--) {
        if (png_writers[i]->done.load()) {
            if (png_writers[i]->thread.joinable())
                png_writers[i]->thread.join();
            png_writers.erase(png_writers.begin() + i);
        }
    }
    if (png_writers_stopping.load())
        return;
    auto worker = std::make_shared<PngWriterWorker>();
    worker->thread = std::thread([worker, fn = std::forward<Fn>(fn)]() mutable {
        fn();
        worker->done = true;
    });
    png_writers.push_back(std::move(worker));
}

static void stop_png_writers() {
    TRACY_ZONE;
    std::vector<std::shared_ptr<PngWriterWorker>> workers;
    {
        std::lock_guard<std::mutex> lock(png_writers_mutex);
        png_writers_stopping = true;
        workers.swap(png_writers);
    }
    for (auto &worker : workers) {
        if (worker->thread.joinable())
            worker->thread.join();
    }
    png_writers_stopping = false;
}

static void cleanup_takeover_and_popups();
static void remove_desktop_fade_cursor_hooks();

void HyprIso::end() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    stop_png_writers();
    cleanup_takeover_and_popups();
    remove_desktop_fade_cursor_hooks();
    if (g_pSeatManager && g_pSeatManager->m_seatGrab)
        g_pSeatManager->setGrab(nullptr);
    eventListeners.clear();
    early_render_initialized = false;
    closingWindowZIndices.clear();
    while (!pending_desktop_drops.empty())
        cleanup_pending_desktop_drop(pending_desktop_drops.back(), true);
    desktop_dnd_source.reset();
    if (dnd_pointer_focus_hook) {
        HyprlandAPI::removeFunctionHook(globals->api, dnd_pointer_focus_hook);
        dnd_pointer_focus_hook = nullptr;
    }
    if (dnd_drop_drag_hook) {
        HyprlandAPI::removeFunctionHook(globals->api, dnd_drop_drag_hook);
        dnd_drop_drag_hook = nullptr;
    }
    if (g_pAddNotificationHook) {
        HyprlandAPI::removeFunctionHook(globals->api, g_pAddNotificationHook);
        g_pAddNotificationHook = nullptr;
    }
    // Without Mylar windows float freely, which stock Hyprland can't manage
    // well, so they go back to tiling. heart::end() has already saved their
    // positions and our listeners are gone, so the tiled geometry isn't saved.
    // Dialogs and popups keep floating like Hyprland would have them.
    std::vector<PHLWINDOWREF> to_tile;
    for (auto hw : hyprwindows)
        if (mw_is_floating(hw->w) && !mw_pinned(hw->w) && !mw_parent(hw->w) && !Fullscreen::controller()->isFullscreen(hw->w) && alt_tabbable(hw->id))
            to_tile.push_back(hw->w);
    for (auto window : hyprwindows)
        delete window;
    hyprwindows.clear();
    for (auto monitor : hyprmonitors)
        delete monitor;
    hyprmonitors.clear();
    for (auto layer : hyprlayers)
        delete layer;
    hyprlayers.clear();
    for (auto space : hyprspaces)
        delete space;
    hyprspaces.clear();
    for (auto tex : hyprtextures) {
        tex->texture.reset();
        delete tex;
    }
    hyprtextures.clear();
    stop_wake_main_thread();
    g_pHyprRenderer->context().m_pass.removeAllOfType("CRectPassElement");
    g_pHyprRenderer->context().m_pass.removeAllOfType("CBorderPassElement");
    g_pHyprRenderer->context().m_pass.removeAllOfType("CTexPassElement");
    g_pHyprRenderer->context().m_pass.removeAllOfType("CAnyPassElement");
    {
        std::lock_guard lock(timers_mutex);
        for (auto timer : live_timers) {
            wl_event_source_remove(timer->source);
            delete timer;
        }
        live_timers.clear();
    }
    for (auto pf : polled) {
        if (!pf)
            continue;
        if (pf->is_file_watcher) {
            if (inotify_fd != -1)
                inotify_rm_watch(inotify_fd, pf->fd);
        } else if (pf->source) {
            wl_event_source_remove(pf->source);
        }
        delete pf;
    }
    polled.clear();
    inotify_watchers.clear();
    inotify_poll_pf = nullptr;
    if (inotify_fd != -1) {
        close(inotify_fd);
        inotify_fd = -1;
    }
    
    remove_request_listeners(); 
    // reset to default config
    return_default_config = true;
    // change_root_config_path(g_pConfigManager->getMainConfigPath());
    Config::mgr()->reload();
    for (const auto& w : to_tile)
        if (auto window = w.lock(); window && window->m_isMapped)
            change_float_state(window, false);
    for (auto a : anims)
        delete a;
    anims.clear();

    for (auto g : gestures_created)
        g_pTrackpadGestures->removeGesture(g.fingerCount, g.direction, Input::ModifierMask{g.modMask}, g.deltaScale, g.disableInhibit);
    gestures_created.clear();

    xcb_ewmh_connection_wipe(&ewmh);

    // Compiled shaders keep our corner_rounding.glsl/shadow.glsl and the last
    // cornerDisableMask written to them, so windows would keep sharp corners after
    // unload. Drop the shader hooks now (Hyprland only removes them after
    // PLUGIN_EXIT) and rebuild Hyprland's stock shaders.
    if (g_pOnSurfacePassDraw)
        g_pOnSurfacePassDraw->unhook();
    if (g_pOnUseShader)
        g_pOnUseShader->unhook();
    if (g_pLoadShader)
        g_pLoadShader->unhook();
    surface_mask = 0;
    if (Render::GL::g_pHyprOpenGL)
        Render::GL::g_pHyprOpenGL->initShaders();
    invalidate_corner_mask_loc_cache();
}

CBox tocbox(Bounds b) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    return {b.x, b.y, b.w, b.h};
}

Bounds tobounds(CBox box) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    return {box.x, box.y, box.w, box.h};
}

// Use the renderer's current pass instead of ctx.m_pass directly: when a window is
// being rendered through a transformer, decorations are drawn into a redirected pass
// that is later transformed (wobble, motion blur). Adding to ctx.m_pass would put
// plugin-drawn decorations outside that pass, so they would not follow the window.
//
// The renderer applies renderModif to drawn geometry but not to clipBox. The
// transformed pass is rendered into a canvas offset by CANVASTRANSLATION, so a clip
// box left in layout coordinates would be offset from the geometry and clip it away.
// Transform the clip box exactly like the geometry it clips.
static CBox clip_box_for_current_pass(CBox box) {
    TRACY_ZONE;
    g_pHyprRenderer->context().m_data.renderModif.applyToBox(box);
    // Hyprland turns clipBox into a pixman region, which truncates x, y, w and
    // h separately. A fractional box would lose up to a pixel on its right and
    // bottom edges, so snap outward to whole pixels first.
    const double x1 = std::floor(box.x);
    const double y1 = std::floor(box.y);
    const double x2 = std::ceil(box.x + box.w);
    const double y2 = std::ceil(box.y + box.h);
    return CBox(x1, y1, x2 - x1, y2 - y1);
}

void rect(Bounds box, RGBA color, int cornermask, float round, float roundingPower, bool blur, float blurA) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    //return;
    if (box.h <= 0 || box.w <= 0)
        return;
    bool clip = hypriso->clip;
    Bounds clipbox = hypriso->clipbox;
    if (clip && !tocbox(clipbox).overlaps(tocbox(box))) {
        return;
    }
    if (cornermask == 16)
        round = 0;
    const bool liveBlur = blur && color.a < 1.0f;
    AnyPass::AnyData anydata([box, color, cornermask, round, roundingPower, liveBlur, blurA, clip, clipbox](AnyPass* pass, Render::CRenderContext& ctx) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif

        Render::GL::CHyprOpenGLImpl::SRectRenderData rectdata;
        rectdata.damage        = nullptr;
        rectdata.blur          = liveBlur;
        rectdata.blurA         = blurA;
        rectdata.round         = std::round(round);
        rectdata.roundingPower = roundingPower;

        if (clip)
            g_pHyprRenderer->context().m_data.clipBox = clip_box_for_current_pass(tocbox(clipbox));

        // TODO: who is responsible for cleaning up this damage?
        set_rounding(cornermask); // only top side
        Render::GL::g_pHyprOpenGL->renderRect(g_pHyprRenderer->context(), tocbox(box), CHyprColor(color.r, color.g, color.b, color.a), rectdata);
        set_rounding(0);
        if (clip)
            g_pHyprRenderer->context().m_data.clipBox = CBox();
    });
    if (liveBlur) {
        anydata.liveBlur = true;
        CBox bb = tocbox(box);
        if (clip)
            bb = bb.intersection(tocbox(clipbox));
        anydata.box = bb;
    } else if (!hypriso->rendering_snapshot() && !g_pHyprRenderer->context().m_data.renderModif.enabled) {
        CBox bb = tocbox(box);
        if (clip)
            bb = bb.intersection(tocbox(clipbox));
        bb.expand(2);
        anydata.box = bb;
    }
    Render::IHyprRenderer::addPassElement(g_pHyprRenderer->context(), makeUnique<AnyPass>(std::move(anydata)));
}

static std::unordered_map<int, SP<Render::ITexture>> g_silk_waves_textures;

void reset_silk_waves() {
    silk_waves::reset();
}

void cleanup_silk_waves() {
    TRACY_ZONE;
    if (Render::GL::g_pHyprOpenGL)
        Render::GL::g_pHyprOpenGL->makeEGLCurrent();
    silk_waves::cleanup_gl();
    g_silk_waves_textures.clear();
}

static inline void set_anypass_cull_box(AnyPass::AnyData &anydata, CBox bb, bool clip, const Bounds &clipbox, double expand = 2.0) {
    if (!hypriso->rendering_snapshot() && !g_pHyprRenderer->context().m_data.renderModif.enabled) {
        if (clip)
            bb = bb.intersection(tocbox(clipbox));
        if (expand > 0.0)
            bb.expand(expand);
        anydata.box = bb;
    }
}

void draw_silk_waves(int monitor, Bounds box, float alpha, float glitter_amount, bool show_wave_spline) {
    TRACY_ZONE;
    if (box.h <= 0 || box.w <= 0 || alpha <= 0.0f)
        return;

    const float clamped_alpha = std::clamp(alpha, 0.0f, 1.0f);
    const float clamped_glitter = std::clamp(glitter_amount, 0.0f, 1.0f);
    AnyPass::AnyData anydata([monitor, box, clamped_alpha, clamped_glitter, show_wave_spline](AnyPass* pass, Render::CRenderContext& ctx) {
        const int w = std::max(1, static_cast<int>(std::lround(box.w)));
        const int h = std::max(1, static_cast<int>(std::lround(box.h)));

        auto &tex = g_silk_waves_textures[monitor];
        if (!tex || static_cast<int>(tex->m_size.x) != w || static_cast<int>(tex->m_size.y) != h) {
            tex = g_pHyprRenderer->createTexture();
            tex->allocate({w, h});
            tex->bind();
            tex->setTexParameter(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            tex->setTexParameter(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            tex->setTexParameter(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            tex->setTexParameter(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            tex->unbind();
        }

        if (silk_waves::render_to_texture(monitor, tex->m_texID, w, h, clamped_glitter, show_wave_spline)) {
            Render::GL::CHyprOpenGLImpl::STextureRenderData data;
            data.a = clamped_alpha;
            Render::GL::g_pHyprOpenGL->renderTexture(g_pHyprRenderer->context(), tex, tocbox(box), data);
        } else {
            Render::GL::CHyprOpenGLImpl::SRectRenderData rectdata;
            rectdata.damage = nullptr;
            Render::GL::g_pHyprOpenGL->renderRect(g_pHyprRenderer->context(), tocbox(box), CHyprColor(0.0, 0.0, 0.0, clamped_alpha), rectdata);
        }
    });
    set_anypass_cull_box(anydata, tocbox(box), false, {});
    Render::IHyprRenderer::addPassElement(g_pHyprRenderer->context(), makeUnique<AnyPass>(std::move(anydata)));
}

void border(Bounds box, RGBA color, float size, int cornermask, float round, float roundingPower, bool blur, float blurA) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    //return;
    if (box.h <= 0 || box.w <= 0)
        return;
    bool clip = hypriso->clip;
    Bounds clipbox = hypriso->clipbox;
    if (clip && !tocbox(clipbox).overlaps(tocbox(box))) {
        return;
    }
    AnyPass::AnyData anydata([box, color, cornermask, round, roundingPower, blur, blurA, clip, clipbox, size](AnyPass* pass, Render::CRenderContext& ctx) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    Render::GL::CHyprOpenGLImpl::SBorderRenderData rectdata;
        rectdata.round         = round;
        rectdata.outerRound    = round;
        rectdata.borderSize    = size;
        rectdata.roundingPower = roundingPower;

        if (clip)
            g_pHyprRenderer->context().m_data.clipBox = clip_box_for_current_pass(tocbox(clipbox));

        set_rounding(cornermask); // only top side
        Render::GL::g_pHyprOpenGL->renderBorder(g_pHyprRenderer->context(), tocbox(box), CHyprColor(color.r, color.g, color.b, color.a), rectdata);
        set_rounding(0);
        if (clip)
            g_pHyprRenderer->context().m_data.clipBox = CBox();
    });
    set_anypass_cull_box(anydata, tocbox(box), clip, clipbox, std::ceil(size) + 2.0);
    Render::IHyprRenderer::addPassElement(g_pHyprRenderer->context(), makeUnique<AnyPass>(std::move(anydata)));
}

void shadow(Bounds box, RGBA color, float rounding, float roundingPower, float size) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
 
//     AnyPass::AnyData anydata([box, color, rounding, roundingPower, size](AnyPass* pass, Render::CRenderContext& ctx) {
// #ifdef TRACY_ENABLE
//     ZoneScoped;
// #endif
//
//         if (Desktop::focusState()->window().get()) {
//             auto current = g_pHyprRenderer->context().m_data.currentWindow;
//             g_pHyprRenderer->context().m_data.currentWindow = Desktop::focusState()->window();
//             Render::GL::g_pHyprOpenGL->renderRoundedShadow(g_pHyprRenderer->context(), tocbox(box), rounding, roundingPower, size, CHyprColor(color.r, color.g, color.b, color.a), 1.0);
//             g_pHyprRenderer->context().m_data.currentWindow = current;
//         }
//     });
//     g_pHyprRenderer->context().m_pass.add(makeUnique<AnyPass>(std::move(anydata)));
}

struct MylarBar : public IHyprWindowDecoration {
    PHLWINDOW m_window;
    int m_size;
    
    MylarBar(PHLWINDOW w, int size) : IHyprWindowDecoration(w) {
        m_window = w;
        m_size = size;
    }
    
    SDecorationPositioningInfo getPositioningInfo() { 
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
        
        SDecorationPositioningInfo info;
        info.policy         = DECORATION_POSITION_STICKY;
        info.edges          = DECORATION_EDGE_TOP;
        info.priority       = 10005;
        info.reserved       = true;
        info.desiredExtents = {{0, m_size}, {0, 0}};
        return info;
    }
    void onPositioningReply(const SDecorationPositioningReply& reply) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
        
        //g_pHyprRenderer->damageMonitor(m_window->m_monitor.lock());
        //draw(m_window->m_monitor.lock(), 1.0);
    }
    void draw(Render::CRenderContext& ctx, PHLMONITOR monitor, float const& a, const Render::SWindowRenderPresentation& presentation) { 
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
        
        if (!hypriso->on_draw_decos)
           return; 
        for (auto m : hyprmonitors) {
            if (m->m == monitor) {
                for (auto w : hyprwindows) {
                   if (w->w == m_window)  {
                       hypriso->on_draw_decos(getDisplayName(), m->id, w->id, a, deco_offset_x, deco_offset_y);
                       return;
                   }
                }
            }
        }
    }
    eDecorationType getDecorationType() { return eDecorationType::DECORATION_GROUPBAR; }
    void updateWindow(PHLWINDOW) { 
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
        
        //g_pHyprRenderer->damageMonitor(m_window->m_monitor.lock());
        //draw(m_window->m_monitor.lock(), 1.0);
    }
    void damageEntire() { 
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
        
        //g_pHyprRenderer->damageMonitor(m_window->m_monitor.lock());
        //hypriso->damage_entire(m_window->m_monitorMovedFrom);
        //draw(m_window->m_monitor.lock(), 1.0);
    } 
    // bool onInputOnDeco(const eInputType, const Vector2D&, std::any = {}) {
        // if (next_check) {
            // next_check = false;
            // return true;
        // }
        // return true;
    // }
    eDecorationLayer getDecorationLayer() { return eDecorationLayer::DECORATION_LAYER_BOTTOM; }
    uint64_t getDecorationFlags() { return DECORATION_ALLOWS_MOUSE_INPUT; }
    std::string getDisplayName() { return "MylarBar"; }
};

bool HyprIso::wants_titlebar(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hyprwindow : hyprwindows) {
        if (hyprwindow->id == id) {
            if (mw_suggests_no_border(hyprwindow->w)) {
                return false;
            }
        }
    }
    
    if (requested_client_side_decorations(id))
        return false;  

    return true;
}

void HyprIso::reserve_titlebar(int id, int size) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    
    for (auto hyprwindow : hyprwindows) {
        if (hyprwindow->id == id) {
            if (auto w = hyprwindow->w.get()) {
                for (auto& wd : MYLAR_WINDOW_DECORATIONS(w))
                    if (wd->getDisplayName() == "MylarBar")
                        return;

                HyprlandAPI::addWindowDecoration(globals->api, hyprwindow->w, makeShared<MylarBar>(hyprwindow->w, size));
            }
        }
    }
}

void request_refresh() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    
    for (auto m : State::monitorState()->monitors()) {
        g_pHyprRenderer->damageMonitor(m);
        m->scheduleFrame();
    }
}

void request_refresh_only() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    
    for (auto m : State::monitorState()->monitors()) {
        m->scheduleFrame();
    }
}

Bounds bounds_full(ThinClient *w) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    
    notify("deprecated(bounds_full): use bounds_full_client");
    return bounds_full_client(w->id);
}

Bounds bounds(ThinClient *w) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    
    notify("deprecated(bounds): use bounds_client");
    return bounds_client(w->id);
}

Bounds real_bounds(ThinClient *w) {
    notify("deprecated(real_bounds): use real_bounds_client");
    return real_bounds_client(w->id);
}

std::string class_name(ThinClient *w) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    
    for (auto hyprwindow : hyprwindows) {
        if (hyprwindow->id == w->id) {
            if (hyprwindow->w) {
                return mw_appid(hyprwindow->w);
            }
        }
    }
 
   return ""; 
}

std::string HyprIso::title_name(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    
    for (auto hyprwindow : hyprwindows) {
        if (hyprwindow->id == id) {
            if (hyprwindow->w) {
                auto title = mw_title(hyprwindow->w);
                std::replace(title.begin(), title.end(), '\n', ' ');
                std::replace(title.begin(), title.end(), '\r', ' ');
                return title;
            }
        }
    }
 
    return "";
}

std::string title_name(ThinClient *w) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    
    for (auto hyprwindow : hyprwindows) {
        if (hyprwindow->id == w->id) {
            if (hyprwindow->w) {
                auto title = mw_title(hyprwindow->w);
                std::replace(title.begin(), title.end(), '\n', ' ');
                std::replace(title.begin(), title.end(), '\r', ' ');
                return title;
            }
        }
    }
 
    return "";
}

Bounds bounds(ThinMonitor *m) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    
    notify("deprecated(bounds): use bounds_monitor");
    return bounds_monitor(m->id);
}

Bounds bounds_reserved(ThinMonitor *m) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    
    notify("deprecated(bounds_reserved): use bounds_reserved_monitor");
    return bounds_reserved_monitor(m->id);
}

void notify(std::string text) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    
    HyprlandAPI::addNotification(globals->api, text, {1, 1, 1, 1}, 4000);
}

int current_rendering_monitor() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif

    // if (auto m = g_pHyprRenderer->context().m_data.pMonitor.lock()) {
    if (auto m = rendering_monitor.lock()) {
        for (auto hyprmonitor : hyprmonitors) {
            if (hyprmonitor->m == m) {
                return hyprmonitor->id;
            }
        }
    }
    for (auto hyprmonitor : hyprmonitors) {
        if (auto m = hyprmonitor->m)
            return hyprmonitor->id;
        break;
    }
    return -1;
}

int current_rendering_window() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    
    if (auto c = g_pHyprRenderer->context().m_data.currentWindow.lock()) {
        for (auto hyprwindow : hyprwindows) {
            if (hyprwindow->w == c) {
                return hyprwindow->id;
            }
        }
    }
    return -1;
}

float scale(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hyprmonitor : hyprmonitors) {
        if (hyprmonitor->id == id) {
            return hyprmonitor->m->m_scale;
        }
    }
    return 1.0;
}

// TODO: this is wrong order
std::vector<int> HyprIso::get_workspace_ids(int monitor) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    struct Pair {
        int raw_id;
        int id;
    };
    std::vector<Pair> vec;
    for (auto hm : hyprmonitors) {
        if (hm->id == monitor) {
            for (auto e : State::workspaceState()->workspaces()) {
                if (hm->m == e->m_monitor) {
                    for (auto hs : hyprspaces) {
                        if (hs->w == e) {
                            vec.push_back({mw_workspace_raw_id(hs->w.lock()), hs->id});
                        }
                    }
                }
            }
        }
    }
    std::sort(vec.begin(), vec.end(), [](Pair a, Pair b) {
        return a.raw_id < b.raw_id; 
    });
    std::vector<int> vecint;
    for (auto v : vec)
        vecint.push_back(v.id);

    return vecint;
}

// TODO: this is wrong order
std::vector<int> HyprIso::get_workspaces(int monitor) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    struct Pair {
        int raw_id;
        int id;
    };
    std::vector<Pair> vec;
    for (auto hm : hyprmonitors) {
        if (hm->id == monitor) {
            for (auto e : State::workspaceState()->workspaces()) {
                if (hm->m == e->m_monitor) {
                    for (auto hs : hyprspaces) {
                        if (hs->w == e) {
                            vec.push_back({mw_workspace_raw_id(hs->w.lock()), hs->id});
                        }
                    }
                }
            }
        }
    }
    std::sort(vec.begin(), vec.end(), [](Pair a, Pair b) {
        return a.raw_id < b.raw_id; 
    });
    std::vector<int> vecint;
    for (auto v : vec)
        vecint.push_back(v.raw_id);

    return vecint;
}

int HyprIso::get_active_workspace(int monitor) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hm : hyprmonitors) {
        if (hm->id != monitor || !hm->m)
            continue;
        const auto workspace = hm->m->m_activeWorkspace;
        return workspace ? mw_workspace_raw_id(workspace) : -1;
    }
    return -1;
}

int HyprIso::get_active_workspace_id(int monitor) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hm : hyprmonitors) {
        if (hm->id != monitor || !hm->m)
            continue;
        const auto workspace = hm->m->m_activeWorkspace;
        if (!workspace)
            return -1;
        for (auto s : hyprspaces)
            if (s->w && s->w == workspace)
                return s->id;
        return -1;
    }
    return -1;
}

int HyprIso::get_active_workspace_id_client(int client) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    return get_client_workspace_id(client);
}

bool HyprIso::is_space_tiling_id(int space) {
    TRACY_ZONE;
    for (auto &hs : hyprspaces) {
        if (hs->id == space && hs->w) {
            return hs->is_tiling;
        }
    }
    return false;
}

void HyprIso::set_space_tiling_id(int space, bool state) {
    TRACY_ZONE;
    for (auto hs : hyprspaces) {
        if (hs->id != space || !hs->w)
            continue;
        if (set->tile_all_workspaces) {
            set->is_tiling = state;
            for (auto& workspace : set->workspace_tiling)
                workspace.is_tiling = state;
            for (auto workspace : hyprspaces) {
                if (!workspace->w)
                    continue;
                remember_workspace_tiling(mw_workspace_config_name(workspace->w.lock()), state);
            }
        } else
            remember_workspace_tiling(mw_workspace_config_name(hs->w.lock()), state);
        apply_tiling_settings();
        return;
    }
}

void HyprIso::set_new_workspace_tiling(bool state) {
    TRACY_ZONE;
    if (set->new_workspace_is_tiling == state)
        return;

    std::unordered_set<std::string> occupied;
    for (const auto& window : Desktop::windowState()->windows()) {
        // Hidden, minimized and inactive grouped windows still count as open.
        if (mw_is_mapped(window) && window->m_workspace)
            occupied.insert(mw_workspace_config_name(window->m_workspace));
    }
    set->new_workspace_is_tiling = state;
    // Empty and currently absent workspaces inherit the new default. Preserve
    // explicit modes only where windows are currently open.
    std::erase_if(set->workspace_tiling, [&occupied](const SWorkspaceTiling& workspace) {
        return !occupied.contains(workspace.workspace);
    });
    apply_tiling_settings();
}

void HyprIso::apply_tiling_settings() {
    TRACY_ZONE;
    std::vector<std::pair<int, bool>> changes;
    for (auto hs : hyprspaces) {
        if (!hs->w)
            continue;
        const bool state = workspace_tiling_state(mw_workspace_config_name(hs->w.lock()));
        if (hs->is_tiling == state)
            continue;
        hs->is_tiling = state;
        changes.emplace_back(hs->id, state);
    }
    // Publish all modes before changing windows; callbacks can emit workspace
    // events and must not invalidate an iteration over the workspace registry.
    for (const auto& [id, state] : changes)
        if (on_workspace_tiling_change)
            on_workspace_tiling_change(id, state);
    settings::load_save_settings(true, set);
    reload();
}

void HyprIso::pin(int id, bool state) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            mw_set_pinned(hw->w, state);
        }
    }
}

bool HyprIso::is_fake_fullscreen(int id) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            auto w = hw->w;
            if (Fullscreen::controller()->getFullscreenModes(w).internal == 0 && Fullscreen::controller()->getFullscreenModes(w).client == Fullscreen::FSMODE_FULLSCREEN) {
                return true;
            }
        }
    }

    return false;
}

// Fullscreen requests are synced by default, which forces the internal mode
// to follow the client mode. Unsync while applying the requested pair so a
// client-only (fake) fullscreen survives, then resync if the modes match.
static void apply_fullscreen_modes(PHLWINDOW w, Fullscreen::eFullscreenMode internal, Fullscreen::eFullscreenMode client) {
    TRACY_ZONE;
    if (!w)
        return;
    w->m_ruleApplicator->syncFullscreenOverride(Desktop::Types::COverridableVar(false, Desktop::Types::PRIORITY_SET_PROP));
    Fullscreen::controller()->setFullscreenMode(w, internal, client);
    const auto modes = Fullscreen::controller()->getFullscreenModes(w);
    w->m_ruleApplicator->syncFullscreenOverride(Desktop::Types::COverridableVar(modes.internal == modes.client, Desktop::Types::PRIORITY_SET_PROP));
    if (auto m = w->m_monitor.lock()) {
        g_layoutManager->recalculateMonitor(m, Layout::CLayoutManager::RECALCULATE_MONITOR_REASON_TOGGLE_FULLSCREEN);
        if (m->m_activeWorkspace && m->m_activeWorkspace->space())
            m->m_activeWorkspace->space()->recalculate();
    }
}

void HyprIso::set_fullscreen(int id, bool state) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            const auto mode = state ? Fullscreen::FSMODE_FULLSCREEN : Fullscreen::FSMODE_NONE;
            apply_fullscreen_modes(hw->w, mode, mode);
        }
    }
}

void HyprIso::fake_fullscreen(int id, bool state) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id == id)
            apply_fullscreen_modes(hw->w, Fullscreen::FSMODE_NONE, state ? Fullscreen::FSMODE_FULLSCREEN : Fullscreen::FSMODE_NONE);
    }
}


int HyprIso::get_client_workspace(int client) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id == client && hw->w && hw->w->m_workspace)
            return mw_workspace_raw_id(hw->w->m_workspace);
    }
    return -1;
}

bool HyprIso::is_window_workspace_visible(int client) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id != client || !hw->w)
            continue;
        // Regular workspaces and the currently shown special workspace are
        // both marked visible, so this works for either one.
        return hw->w->m_workspace && hw->w->m_workspace->visible();
    }
    return false;
}

bool HyprIso::is_window_in_magic_workspace(int client) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id != client || !hw->w || !hw->w->m_workspace)
            continue;
        return hw->w->m_workspace->type() == Workspace::eWorkspaceType::SPECIAL &&
            hw->w->m_workspace->addressableName() == "special:magic";
    }
    return false;
}

bool HyprIso::is_magic_workspace_active(int monitor) {
    TRACY_ZONE;
    for (auto hm : hyprmonitors) {
        if (hm->id != monitor || !hm->m || !hm->m->m_activeSpecialWorkspace)
            continue;
        const auto workspace = hm->m->m_activeSpecialWorkspace;
        return workspace->addressableName() == "special:magic";
    }
    return false;
}

void HyprIso::send_to_magic_workspace(int client) {
    TRACY_ZONE;
    PHLWINDOW window;
    for (auto hw : hyprwindows) {
        if (hw->id == client) {
            window = hw->w;
            break;
        }
    }
    if (!window || !window->m_monitor)
        return;

    const auto monitor = window->m_monitor.lock();
    const auto target = State::Workspace::resolver()->getWorkspaceTargetFromString("special:magic", monitor);
    if (!target.valid())
        return;

    auto workspace = State::Workspace::state()->find(target);
    if (!workspace)
        workspace = State::Workspace::state()->create(target, monitor);
    if (!workspace)
        return;

    Config::Actions::moveToWorkspace(workspace, false, window);
    workspace->ready();
}

void HyprIso::remove_from_magic_workspace(int client) {
    TRACY_ZONE;
    if (!is_window_in_magic_workspace(client))
        return;

    for (auto hw : hyprwindows) {
        if (hw->id != client || !hw->w || !hw->w->m_monitor)
            continue;
        const auto monitor = hw->w->m_monitor.lock();
        if (monitor && monitor->m_activeWorkspace)
            Config::Actions::moveToWorkspace(monitor->m_activeWorkspace, false, hw->w);
        return;
    }
}

void HyprIso::enter_magic_workspace(int monitor) {
    TRACY_ZONE;
    for (auto hm : hyprmonitors) {
        if (hm->id != monitor || !hm->m)
            continue;

        const auto target = State::Workspace::resolver()->getWorkspaceTargetFromString("special:magic", hm->m);
        if (!target.valid())
            return;

        auto workspace = State::Workspace::state()->find(target);
        if (!workspace)
            workspace = State::Workspace::state()->create(target, hm->m);
        if (!workspace)
            return;

        hm->m->setSpecialWorkspace(workspace);
        workspace->ready();
        return;
    }
}

void HyprIso::exit_magic_workspace(int monitor) {
    TRACY_ZONE;
    for (auto hm : hyprmonitors) {
        if (hm->id != monitor || !hm->m || !hm->m->m_activeSpecialWorkspace)
            continue;
        if (hm->m->m_activeSpecialWorkspace->addressableName() == "special:magic")
            hm->m->setSpecialWorkspace(nullptr);
        return;
    }
}

int HyprIso::get_client_workspace_id(int client) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id != client || !hw->w || !hw->w->m_workspace)
            continue;
        for (auto space : hyprspaces)
            if (space->w && space->w == hw->w->m_workspace)
                return space->id;
        return -1;
    }
    return -1;
}

std::vector<int> get_window_stacking_order() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    std::vector<int> vec;
    for (auto w : Desktop::windowState()->windows()) {
        for (auto hyprwindow : hyprwindows) {
            if (hyprwindow->w == w) {
                bool skip = false;
                for (auto sw : slept_windows) {
                    if (sw.cid == hyprwindow->id) {
                        skip = true;
                    }
                }
                if (!skip)
                    vec.push_back(hyprwindow->id);
            }
        }        
    }
    
    return vec;
}

void HyprIso::move(int id, int x, int y) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto c : hyprwindows) {
        if (c->id == id) {
            c->w->positionAnimation()->setValueAndWarp({x, y});
        }
    }
}

void HyprIso::move_resize(int id, int x, int y, int w, int h, bool instant, bool follow_monitor, bool notify_effects) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto c : hyprwindows) {
        if (c->id == id) {
            if (!c->w || !c->w->m_monitor || !c->w->m_workspace)
                continue;
            const auto target = c->w->layoutTarget();
            if (!target || !target->space())
                return;
            c->snap_configure_error = INFINITY;
            const CBox previous_full = notify_effects ? c->w->getFullWindowBoundingBox() : CBox{};

            {
                const Vector2D new_pos{static_cast<double>(x), static_cast<double>(y)};
                const Vector2D new_size{static_cast<double>(w), static_cast<double>(h)};
                auto &pos_anim = c->w->positionAnimation();
                auto &size_anim = c->w->sizeAnimation();
                const bool pos_changed = pos_anim->value() != new_pos || pos_anim->goal() != new_pos || pos_anim->isBeingAnimated();
                const bool size_changed = size_anim->value() != new_size || size_anim->goal() != new_size || size_anim->isBeingAnimated();
                if (instant) {
                    #ifdef TRACY_ENABLE
                        ZoneScopedN("Move warp");
                    #endif
                    if (pos_changed)
                        pos_anim->setValueAndWarp(new_pos);
                    if (size_changed)
                        size_anim->setValueAndWarp(new_size);
                } else {
                    #ifdef TRACY_ENABLE
                        ZoneScopedN("Move regular");
                    #endif
                    if (pos_changed)
                        *pos_anim = new_pos;
                    if (size_changed)
                        *size_anim = new_size;
                }
            }
            
            {
                #ifdef TRACY_ENABLE
                    ZoneScopedN("Move regular");
                #endif
                //c->w->sendWindowSize(false);
            }
            {
                #ifdef TRACY_ENABLE
                    ZoneScopedN("Update decos");
                #endif
                //c->w->updateWindowDecos();
            }
            //target->rememberFloatingSize({w, h});
            //target->setPositionGlobal(CBox(x, y, w, h));
            target->space()->setTargetGeom(CBox(x, y, w, h), target);

            if (follow_monitor && target->floating()) {
                const auto monitor = State::monitorState()->query().vec(target->position().middle()).run();
                if (monitor && monitor != c->w->m_monitor) {
                    const auto workspace = monitor->m_activeSpecialWorkspace ? monitor->m_activeSpecialWorkspace : monitor->m_activeWorkspace;
                    if (workspace && workspace->space())
                        target->assignToSpace(workspace->space());
                }
            }
            if (notify_effects)
                c->w->effects().onPositionUpdate(previous_full, c->w->getFullWindowBoundingBox(), Desktop::View::WINDOW_UPDATE_MOUSE);
            target->damageEntire();
        }
    }
}
void HyprIso::force_send_window_size(int id) {
    TRACY_ZONE;
    for (auto c : hyprwindows) {
        if (c->id == id && c->w && c->w->m_monitor)
            c->w->sendWindowSize(true);
    }
}

void HyprIso::move_resize(int id, Bounds b, bool instant, bool follow_monitor, bool notify_effects) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    move_resize(id, b.x, b.y, b.w, b.h, instant, follow_monitor, notify_effects);
}


bool paint_svg_to_surface(cairo_surface_t* surface, std::string path, int target_size) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    GFile* gfile = g_file_new_for_path(path.c_str());
    if (gfile == nullptr)
        return false;
    RsvgHandle* handle = rsvg_handle_new_from_gfile_sync(gfile, RSVG_HANDLE_FLAGS_NONE, NULL, NULL);

    // TODO: is this correct?
    if (handle == nullptr) {
        g_object_unref(gfile);
        return false;
    }

    auto* temp_context = cairo_create(surface);
    cairo_save(temp_context);
    cairo_set_operator(temp_context, CAIRO_OPERATOR_CLEAR);
    cairo_paint(temp_context);
    cairo_restore(temp_context);

    cairo_save(temp_context);
    const RsvgRectangle viewport{0, 0, (double)target_size, (double)target_size};
    rsvg_handle_render_layer(handle, temp_context, NULL, &viewport, nullptr);
    cairo_restore(temp_context);
    cairo_destroy(temp_context);

    g_object_unref(gfile);
    g_object_unref(handle);

    return true;
}

bool paint_png_to_surface(cairo_surface_t* surface, std::string path, int target_size) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto* png_surface = cairo_image_surface_create_from_png(path.c_str());

    if (cairo_surface_status(png_surface) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(png_surface);
        return false;
    }

    auto* temp_context = cairo_create(surface);
    int   w            = cairo_image_surface_get_width(png_surface);

    cairo_save(temp_context);
    cairo_set_operator(temp_context, CAIRO_OPERATOR_CLEAR);
    cairo_paint(temp_context);
    cairo_restore(temp_context);

    cairo_save(temp_context);
    if (target_size != w) {
        double scale = ((double)target_size) / ((double)w);
        cairo_scale(temp_context, scale, scale);
    }
    cairo_set_source_surface(temp_context, png_surface, 0, 0);
    cairo_paint(temp_context);
    cairo_restore(temp_context);
    cairo_destroy(temp_context);
    cairo_surface_destroy(png_surface);

    return true;
}

cairo_surface_t* cairo_image_surface_create_from_xpm(const std::string& path) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    std::ifstream file(path);
    if (!file) {
        std::cerr << "Failed to open XPM file: " << path << std::endl;
        return nullptr;
    }

    std::string              line;
    std::vector<std::string> lines;

    // Read lines into a buffer
    while (std::getline(file, line)) {
        size_t start = line.find('"');
        size_t end   = line.rfind('"');
        if (start != std::string::npos && end != std::string::npos && end > start) {
            lines.push_back(line.substr(start + 1, end - start - 1));
        }
    }

    if (lines.empty())
        return nullptr;

    // Parse header
    std::istringstream header(lines[0]);
    int                width = 0, height = 0, num_colors = 0, chars_per_pixel = 0;
    header >> width >> height >> num_colors >> chars_per_pixel;
    if (!header || width <= 0 || height <= 0 || num_colors <= 0 || chars_per_pixel <= 0 || width > 4096 || height > 4096)
        return nullptr;
    if (lines.size() < (size_t) 1 + num_colors + height)
        return nullptr;

    // Parse color map
    std::unordered_map<std::string, uint32_t> color_map;
    for (int i = 1; i <= num_colors; ++i) {
        std::string entry     = lines[i];
        if (entry.size() < (size_t) chars_per_pixel)
            continue;
        std::string key       = entry.substr(0, chars_per_pixel);
        auto        c_pos     = entry.find("c ", chars_per_pixel);
        std::string color_str = c_pos == std::string::npos ? "None" : entry.substr(c_pos + 2);
        while (!color_str.empty() && color_str.back() == ' ')
            color_str.pop_back();

        uint32_t    color = 0x00000000; // Default to transparent

        if (color_str == "None") {
            color = 0x00000000;
        } else if (color_str[0] == '#') {
            // Parse hex color
            color_str      = color_str.substr(1); // skip '#'
            unsigned int r = 0, g = 0, b = 0;

            // #RRGGBB, or #RRRRGGGGBBBB (keep the high byte of each channel)
            if (color_str.length() == 6 || color_str.length() == 12) {
                size_t step = color_str.length() / 3;
                std::istringstream(color_str.substr(0, 2)) >> std::hex >> r;
                std::istringstream(color_str.substr(step, 2)) >> std::hex >> g;
                std::istringstream(color_str.substr(step * 2, 2)) >> std::hex >> b;
            }

            color = (0xFF << 24) | (r << 16) | (g << 8) | b; // ARGB
        }

        color_map[key] = color;
    }

    // Create surface
    cairo_surface_t* surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(surface);
        return nullptr;
    }
    cairo_surface_flush(surface);
    unsigned char*   data    = cairo_image_surface_get_data(surface);
    int              stride  = cairo_image_surface_get_stride(surface);

    // Parse pixels
    for (int y = 0; y < height; ++y) {
        const std::string& row = lines[y + 1 + num_colors];
        for (int x = 0; x < width; ++x) {
            size_t         key_pos = (size_t) x * chars_per_pixel;
            std::string    key     = key_pos < row.size() ? row.substr(key_pos, chars_per_pixel) : std::string();
            auto           found   = color_map.find(key);
            uint32_t       color   = found != color_map.end() ? found->second : 0x00000000;

            unsigned char* pixel = data + y * stride + x * 4;
            pixel[0]             = (color >> 0) & 0xFF;  // B
            pixel[1]             = (color >> 8) & 0xFF;  // G
            pixel[2]             = (color >> 16) & 0xFF; // R
            pixel[3]             = (color >> 24) & 0xFF; // A
        }
    }

    cairo_surface_mark_dirty(surface);
    return surface;
}

bool paint_xpm_to_surface(cairo_surface_t* surface, std::string path, int target_size) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto* xpm_surface = cairo_image_surface_create_from_xpm(path.c_str());
    if (!xpm_surface)
        return false;

    if (cairo_surface_status(xpm_surface) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(xpm_surface);
        return false;
    }

    auto* temp_context = cairo_create(surface);
    int   w            = cairo_image_surface_get_width(xpm_surface);

    cairo_save(temp_context);
    cairo_set_operator(temp_context, CAIRO_OPERATOR_CLEAR);
    cairo_paint(temp_context);
    cairo_restore(temp_context);

    cairo_save(temp_context);
    if (target_size != w) {
        double scale = ((double)target_size) / ((double)w);
        cairo_scale(temp_context, scale, scale);
    }
    cairo_set_source_surface(temp_context, xpm_surface, 0, 0);
    cairo_paint(temp_context);
    cairo_restore(temp_context);
    cairo_destroy(temp_context);
    cairo_surface_destroy(xpm_surface);

    return true;
}

bool paint_surface_with_image(cairo_surface_t* surface, std::string path, int target_size, void (*upon_completion)(bool)) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    bool success = false;
    if (path.find(".svg") != std::string::npos) {
        success = paint_svg_to_surface(surface, path, target_size);
    } else if (path.find(".png") != std::string::npos) {
        success = paint_png_to_surface(surface, path, target_size);
    } else if (path.find(".xpm") != std::string::npos) {
        success = paint_xpm_to_surface(surface, path, target_size);
    }
    if (upon_completion != nullptr) {
        upon_completion(success);
    }
    return success;
}

cairo_surface_t* accelerated_surface(int w, int h) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif

    cairo_surface_t* raw_surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);

    /*
  cairo_surface_t *fast_surface = cairo_surface_create_similar_image(
          cairo_get_target(client_entity->cr), CAIRO_FORMAT_ARGB32, w, h);
          */

    if (cairo_surface_status(raw_surface) != CAIRO_STATUS_SUCCESS)
        return nullptr;

    return raw_surface;
}

void load_icon_full_path(cairo_surface_t** surface, std::string path, int target_size) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    std::string ext = std::filesystem::path(path).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return std::tolower(c); });
    if (ext == ".svg" || ext == ".svgz") {
        *surface = accelerated_surface(target_size, target_size);
        if (*surface && !paint_svg_to_surface(*surface, path, target_size)) {
            cairo_surface_destroy(*surface);
            *surface = nullptr;
        }
    } else if (ext == ".png") {
        *surface = accelerated_surface(target_size, target_size);
        if (*surface && !paint_png_to_surface(*surface, path, target_size)) {
            cairo_surface_destroy(*surface);
            *surface = nullptr;
        }
    } else if (ext == ".xpm") {
        *surface = accelerated_surface(target_size, target_size);
        if (*surface && !paint_xpm_to_surface(*surface, path, target_size)) {
            cairo_surface_destroy(*surface);
            *surface = nullptr;
        }
    } else {
        cairo_surface_t* raw = nullptr;
        load_icon_full_path(&raw, path);
        if (!raw) {
            *surface = nullptr;
            return;
        }
        int w = cairo_image_surface_get_width(raw);
        int h = cairo_image_surface_get_height(raw);
        if (w <= 0 || h <= 0 || target_size <= 0) {
            cairo_surface_destroy(raw);
            *surface = nullptr;
            return;
        }
        cairo_surface_t* scaled = accelerated_surface(target_size, target_size);
        if (!scaled) {
            cairo_surface_destroy(raw);
            *surface = nullptr;
            return;
        }
        cairo_t* cr = cairo_create(scaled);
        double scale = static_cast<double>(target_size) / std::max(w, h);
        cairo_translate(cr, (target_size - w * scale) / 2.0, (target_size - h * scale) / 2.0);
        cairo_scale(cr, scale, scale);
        cairo_set_source_surface(cr, raw, 0, 0);
        cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BEST);
        cairo_paint(cr);
        cairo_destroy(cr);
        cairo_surface_destroy(raw);
        *surface = scaled;
    }
}

static unsigned char* decode_webp_rgba(const std::string& path, int* out_w, int* out_h) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
        return nullptr;
    const std::streamsize size = file.tellg();
    if (size <= 12 || size > 64 * 1024 * 1024)
        return nullptr;
    file.seekg(0, std::ios::beg);
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    if (!file.read(reinterpret_cast<char*>(bytes.data()), size))
        return nullptr;
    WebPBitstreamFeatures features{};
    if (WebPGetFeatures(bytes.data(), bytes.size(), &features) != VP8_STATUS_OK || features.has_animation)
        return nullptr;
    return WebPDecodeRGBA(bytes.data(), bytes.size(), out_w, out_h);
}

bool can_load_image_file(const std::string& path) {
    TRACY_ZONE;
    int w = 0, h = 0, channels = 0;
    if (stbi_info(path.c_str(), &w, &h, &channels) && w > 0 && h > 0)
        return true;
    std::ifstream file(path, std::ios::binary);
    if (!file)
        return false;
    uint8_t header[64];
    file.read(reinterpret_cast<char*>(header), sizeof(header));
    const auto n = static_cast<size_t>(file.gcount());
    if (n >= 12) {
        WebPBitstreamFeatures features{};
        if (WebPGetFeatures(header, n, &features) == VP8_STATUS_OK && !features.has_animation &&
            features.width > 0 && features.height > 0)
            return true;
    }
    return false;
}

void load_icon_full_path(cairo_surface_t** surface, std::string path) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    int w = 0, h = 0, channels = 0;
    void (*free_pixels)(void*) = stbi_image_free;
    unsigned char* pixels = stbi_load(path.c_str(), &w, &h, &channels, STBI_rgb_alpha);
    if (!pixels) {
        pixels = decode_webp_rgba(path, &w, &h);
        free_pixels = WebPFree;
    }
    if (!pixels) {
        *surface = nullptr;
        return;
    }

    const int stride = cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32, w);
    if (stride == w * 4) {
        // Convert RGBA -> premultiplied BGRA in-place to avoid allocating a second full-res buffer.
        const size_t pixel_count = static_cast<size_t>(w) * static_cast<size_t>(h);
        unsigned char* p = pixels;
        for (size_t i = 0; i < pixel_count; ++i) {
            const unsigned char r = p[0];
            const unsigned char g = p[1];
            const unsigned char b = p[2];
            const unsigned char a = p[3];
            p[0] = (unsigned char)((b * a + 127) / 255);
            p[1] = (unsigned char)((g * a + 127) / 255);
            p[2] = (unsigned char)((r * a + 127) / 255);
            p[3] = a;
            p += 4;
        }
        static const cairo_user_data_key_t pixel_key{};
        cairo_surface_t* s = cairo_image_surface_create_for_data(pixels, CAIRO_FORMAT_ARGB32, w, h, stride);
        if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS ||
            cairo_surface_set_user_data(s, &pixel_key, pixels, free_pixels) != CAIRO_STATUS_SUCCESS) {
            cairo_surface_destroy(s);
            free_pixels(pixels);
            *surface = nullptr;
            return;
        }
        cairo_surface_mark_dirty(s);
        *surface = s;
        return;
    }

    cairo_surface_t* s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(s);
        free_pixels(pixels);
        *surface = nullptr;
        return;
    }

    unsigned char* data = cairo_image_surface_get_data(s);
    const int dst_stride = cairo_image_surface_get_stride(s);

    // stb/libwebp return RGBA; cairo ARGB32 is BGRA (little-endian) with premultiplied alpha
    for (int y = 0; y < h; ++y) {
        unsigned char* src = pixels + y * w * 4;
        unsigned char* dst = data + y * dst_stride;
        for (int x = 0; x < w; ++x) {
            const unsigned char r = src[0];
            const unsigned char g = src[1];
            const unsigned char b = src[2];
            const unsigned char a = src[3];
            dst[0] = (unsigned char)((b * a + 127) / 255);
            dst[1] = (unsigned char)((g * a + 127) / 255);
            dst[2] = (unsigned char)((r * a + 127) / 255);
            dst[3] = a;
            src += 4;
            dst += 4;
        }
    }

    cairo_surface_mark_dirty(s);
    free_pixels(pixels);
    *surface = s;
}

// SP<CTexture> missingTexure(int size) {
// #ifdef TRACY_ENABLE
//     ZoneScoped;
// #endif
//     SP<CTexture> tex = makeShared<CTexture>();
//     tex->allocate();
//
//     const auto CAIROSURFACE = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 512, 512);
//     const auto CAIRO        = cairo_create(CAIROSURFACE);
//
//     cairo_set_antialias(CAIRO, CAIRO_ANTIALIAS_NONE);
//     cairo_save(CAIRO);
//     cairo_set_source_rgba(CAIRO, 0, 0, 0, 1);
//     cairo_set_operator(CAIRO, CAIRO_OPERATOR_SOURCE);
//     cairo_paint(CAIRO);
//     cairo_set_source_rgba(CAIRO, 1, 0, 1, 1);
//     cairo_rectangle(CAIRO, 256, 0, 256, 256);
//     cairo_fill(CAIRO);
//     cairo_rectangle(CAIRO, 0, 256, 256, 256);
//     cairo_fill(CAIRO);
//     cairo_restore(CAIRO);
//
//     cairo_surface_flush(CAIROSURFACE);
//
//     tex->m_size = {512, 512};
//
//     // copy the data to an OpenGL texture we have
//     const GLint glFormat = GL_RGBA;
//     const GLint glType   = GL_UNSIGNED_BYTE;
//
//     const auto  DATA = cairo_image_surface_get_data(CAIROSURFACE);
//     tex->bind();
//     tex->setTexParameter(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
//     tex->setTexParameter(GL_TEXTURE_MIN_FILTER, GL_LINEAR);
//     tex->setTexParameter(GL_TEXTURE_SWIZZLE_R, GL_BLUE);
//     tex->setTexParameter(GL_TEXTURE_SWIZZLE_B, GL_RED);
//     glTexImage2D(GL_TEXTURE_2D, 0, glFormat, tex->m_size.x, tex->m_size.y, 0, glFormat, glType, DATA);
//
//     cairo_surface_destroy(CAIROSURFACE);
//     cairo_destroy(CAIRO);
//
//     return tex;
// }

void dye_surface(cairo_surface_t *surface, RGBA argb_color) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    if (surface == nullptr)
        return;
    cairo_surface_flush(surface);
    
    unsigned char *data = cairo_image_surface_get_data(surface);
    int width = cairo_image_surface_get_width(surface);
    int height = cairo_image_surface_get_height(surface);
    int stride = cairo_image_surface_get_stride(surface);
    
    for (int y = 0; y < height; y++) {
        auto row = (uint32_t *) data;
        data += stride;
        
        for (int x = 0; x < width; x++) {
            unsigned int color = *row;
            
            unsigned int alpha = ((color >> 24) & 0xFF);
            
            unsigned int red = std::floor(argb_color.r * 255);
            unsigned int green = std::floor(argb_color.g * 255);
            unsigned int blue = std::floor(argb_color.b * 255);
            
            // pre multiplied alpha
            // a r g b
            // unsigned int set_argb = (0x44 << 24) | (0x44 << 16) | (0x00 << 8) |
            // 0x44; https://microsoft.github.io/Win2D/html/PremultipliedAlpha.htm
            // https://www.cairographics.org/manual/cairo-Image-Surfaces.html#cairo-format-t
            unsigned int set_color = (alpha << 24) | ((red * alpha / 255) << 16) |
                                     (green * alpha / 255 << 8) | blue * alpha / 255;
            
            *row = set_color;
            row++;
        }
    }
}

void tint_surface(cairo_surface_t *surface, RGBA argb_color) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    if (surface == nullptr)
        return;
    cairo_surface_flush(surface);

    unsigned char *data = cairo_image_surface_get_data(surface);
    int width = cairo_image_surface_get_width(surface);
    int height = cairo_image_surface_get_height(surface);
    int stride = cairo_image_surface_get_stride(surface);

    for (int y = 0; y < height; y++) {
        auto row = (uint32_t *) data;
        data += stride;

        for (int x = 0; x < width; x++) {
            uint32_t color = *row;

            uint8_t a = (color >> 24) & 0xFF;
            uint8_t r = (color >> 16) & 0xFF;
            uint8_t g = (color >> 8)  & 0xFF;
            uint8_t b = (color)       & 0xFF;

            // Convert tint color to 0–255 range
            uint8_t tint_r = static_cast<uint8_t>(argb_color.r * 255);
            uint8_t tint_g = static_cast<uint8_t>(argb_color.g * 255);
            uint8_t tint_b = static_cast<uint8_t>(argb_color.b * 255);

            // Multiply source color by tint color (tinting)
            // Values are premultiplied by alpha already in Cairo
            uint8_t new_r = (r * tint_r) / 255;
            uint8_t new_g = (g * tint_g) / 255;
            uint8_t new_b = (b * tint_b) / 255;

            *row = (a << 24) | (new_r << 16) | (new_g << 8) | new_b;
            row++;
        }
    }

    cairo_surface_mark_dirty(surface);
}

SP<Render::ITexture> loadAsset(const std::string& filename, int target_size, RGBA *dye) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif

    cairo_surface_t* icon = nullptr;
    load_icon_full_path(&icon, filename, target_size);
    
    if (!icon)
        return {};
    
    if (dye)
        dye_surface(icon, *dye);

    auto tex = g_pHyprRenderer->createTexture(icon);

    cairo_surface_destroy(icon);

    return tex;
}

void free_text_texture(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    if (id == -1)
        return;
    for (int i = 0; i < (int) hyprtextures.size(); i++) {
        auto h = hyprtextures[i];
        if (h->info.id == id) {
            h->texture.reset();
            hyprtextures.erase(hyprtextures.begin() + i);
            delete h;
            break;
        }
    }
}

TextureInfo create_texture(int w, int h) {
    TextureInfo result;

    return result;
}

void draw_to_texture(TextureInfo info, std::function<void()> func) {
    TRACY_ZONE;
    for (int i = 0; i < (int) hyprtextures.size(); i++) {
        auto h = hyprtextures[i];
        if (h->info.id == info.id) {
        }
    }
}

TextureInfo gen_texture(std::string path, float h, RGBA *dye) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    //log("gen texture");
    auto tex = loadAsset(path, h, dye);
    if (tex) {
        auto t = new Texture;
        t->texture = tex;
        TextureInfo info;
        info.id = unique_id++;
        info.w = t->texture->m_size.x;
        info.h = t->texture->m_size.y;
        printf("generate pic: %d\n", info.id);
        t->info = info;
        hyprtextures.push_back(t);
        return t->info;
    }
    return {};
}

TextureInfo gen_texture(cairo_surface_t* surface) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    if (!surface || cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS)
        return {};

    auto tex = g_pHyprRenderer->createTexture(surface);
    if (!tex.get())
        return {};

    auto t = new Texture;
    t->texture = tex;
    TextureInfo info;
    info.id = unique_id++;
    info.w = t->texture->m_size.x;
    info.h = t->texture->m_size.y;
    t->info = info;
    hyprtextures.push_back(t);
    return info;
}

SP<Render::ITexture> loadAsset(const std::string& filename) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    cairo_surface_t* icon = nullptr;
    load_icon_full_path(&icon, filename);
    if (!icon)
        return {};

    const auto CAIROFORMAT = cairo_image_surface_get_format(icon);
    auto       tex         = g_pHyprRenderer->createTexture();
    tex->allocate({cairo_image_surface_get_width(icon), cairo_image_surface_get_height(icon)});

    const GLint glIFormat = CAIROFORMAT == CAIRO_FORMAT_RGB96F ? GL_RGB32F : GL_RGBA;
    const GLint glFormat  = CAIROFORMAT == CAIRO_FORMAT_RGB96F ? GL_RGB : GL_RGBA;
    const GLint glType    = CAIROFORMAT == CAIRO_FORMAT_RGB96F ? GL_FLOAT : GL_UNSIGNED_BYTE;

    const auto  DATA = cairo_image_surface_get_data(icon);
    tex->bind();
    tex->setTexParameter(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    tex->setTexParameter(GL_TEXTURE_MIN_FILTER, GL_LINEAR);

    if (CAIROFORMAT != CAIRO_FORMAT_RGB96F) {
        tex->setTexParameter(GL_TEXTURE_SWIZZLE_R, GL_BLUE);
        tex->setTexParameter(GL_TEXTURE_SWIZZLE_B, GL_RED);
    }

    glTexImage2D(GL_TEXTURE_2D, 0, glIFormat, tex->m_size.x, tex->m_size.y, 0, glFormat, glType, DATA);

    cairo_surface_destroy(icon);

    return tex;
}

TextureInfo gen_texture_png(std::string path) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto tex = loadAsset(path);
    if (tex.get()) {
        auto t = new Texture;
        t->texture = tex;
        TextureInfo info;
        info.id = unique_id++;
        info.w = t->texture->m_size.x;
        info.h = t->texture->m_size.y;
        printf("generate pic: %d\n", info.id);
        t->info = info;
        hyprtextures.push_back(t);
        return t->info;
    }
    return {};
}

TextureInfo gen_gradient_texture(RGBA center, RGBA edge, float wh) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    const int size = static_cast<int>(wh);
    if (size <= 0)
        return {};
    // Create Cairo surface
    cairo_surface_t* surface =
        cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
    cairo_t* cr = cairo_create(surface);
    // Clear surface
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    // Create radial gradient
    cairo_pattern_t* pattern = cairo_pattern_create_radial(
        size / 2.0, size / 2.0, 0.0,
        size / 2.0, size / 2.0, size / 2.0);
    cairo_pattern_add_color_stop_rgba(
        pattern, 0.0,
        center.r, center.g, center.b, center.a);
    cairo_pattern_add_color_stop_rgba(
        pattern, 1.0,
        edge.r, edge.g, edge.b, edge.a);
    // Draw gradient
    cairo_set_source(cr, pattern);
    cairo_arc(cr, size / 2.0, size / 2.0, size / 2.0, 0, 2 * M_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(pattern);
    cairo_destroy(cr);
    // Upload to OpenGL
    auto tex = g_pHyprRenderer->createTexture(surface);
    cairo_surface_destroy(surface);
    if (!tex.get())
        return {};
    auto t = new Texture;
    t->texture = tex;
    TextureInfo info;
    info.id = unique_id++;
    info.w = t->texture->m_size.x;
    info.h = t->texture->m_size.y;
    t->info = info;
    hyprtextures.push_back(t);

    return info;
}

TextureInfo gen_text_texture(std::string font, std::string text, float h, RGBA color) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    return gen_text_texture(font, text, h, color, -1, -1, 0);
}

TextureInfo generate_dropshadow_texture(int id, float size, float darken) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    if (!std::isfinite(size) || size < 0)
        return {};

    SP<Render::ITexture> source;
    for (auto t : hyprtextures) {
        if (t->info.id == id) {
            source = t->texture;
            break;
        }
    }
    if (!source || !source->m_texID || source->m_type != Render::TEXTURE_RGBA)
        return {};

    Render::GL::g_pHyprOpenGL->makeEGLCurrent();
    const int source_w = source->m_size.x;
    const int source_h = source->m_size.y;
    GLint max_size = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_size);
    if (source_w <= 0 || source_h <= 0 || source_w > max_size || source_h > max_size ||
        size > (max_size - std::max(source_w, source_h)) / 2)
        return {};

    const int radius = static_cast<int>(std::ceil(size));
    const int w = source_w + 2 * radius;
    const int h = source_h + 2 * radius;
    std::vector<uint8_t> pixels(static_cast<size_t>(w) * h * 4, 0);

    // This can run while building a render pass: leave its framebuffer, texture,
    // PBO bindings and pixel-store settings exactly as they were, even on failure.
    struct TransferState {
        GLint framebuffer = 0, texture = 0, pack_buffer = 0, unpack_buffer = 0;
        const GLenum stores[8] = {GL_PACK_ALIGNMENT, GL_PACK_ROW_LENGTH, GL_PACK_SKIP_PIXELS, GL_PACK_SKIP_ROWS,
                                  GL_UNPACK_ALIGNMENT, GL_UNPACK_ROW_LENGTH, GL_UNPACK_SKIP_PIXELS, GL_UNPACK_SKIP_ROWS};
        GLint values[8] = {};
        GLuint read_fb = 0;

        TransferState() {
            glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &framebuffer);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
            glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack_buffer);
            glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpack_buffer);
            for (int i = 0; i < 8; ++i) {
                glGetIntegerv(stores[i], &values[i]);
                glPixelStorei(stores[i], i % 4 == 0 ? 1 : 0);
            }
            glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
            glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
            glGenFramebuffers(1, &read_fb);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, read_fb);
        }

        ~TransferState() {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
            glDeleteFramebuffers(1, &read_fb);
            glBindTexture(GL_TEXTURE_2D, texture);
            glBindBuffer(GL_PIXEL_PACK_BUFFER, pack_buffer);
            glBindBuffer(GL_PIXEL_UNPACK_BUFFER, unpack_buffer);
            for (int i = 0; i < 8; ++i)
                glPixelStorei(stores[i], values[i]);
        }
    } transfer_state;

    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, source->m_texID, 0);
    if (glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        return {};

    // Read directly into the center of the padded image. Keep the source row
    // order: uploading these rows again preserves the original texture orientation.
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glPixelStorei(GL_PACK_ROW_LENGTH, w);
    glPixelStorei(GL_PACK_SKIP_PIXELS, radius);
    glPixelStorei(GL_PACK_SKIP_ROWS, radius);
    glReadPixels(0, 0, source_w, source_h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    if (glGetError() != GL_NO_ERROR)
        return {};

    // Black with the original coverage alpha, including antialiased edges.
    for (size_t i = 0; i < pixels.size(); i += 4)
        pixels[i] = pixels[i + 1] = pixels[i + 2] = 0;

    if (radius > 0) {
        // Truncate the Gaussian at three standard deviations, within the padding.
        const double sigma = static_cast<double>(size) / 3.0;
        std::vector<float> kernel(2 * radius + 1);
        float total = 0;
        for (int i = -radius; i <= radius; ++i) {
            const double distance = i / sigma;
            const float weight = std::exp(-0.5f * distance * distance);
            kernel[i + radius] = weight;
            total += weight;
        }
        for (auto& weight : kernel)
            weight /= total;

        std::vector<float> horizontal(static_cast<size_t>(w) * h, 0);
        for (int y = radius; y < radius + source_h; ++y) {
            for (int x = 0; x < w; ++x) {
                float alpha = 0;
                for (int i = std::max(-radius, -x); i <= std::min(radius, w - 1 - x); ++i)
                    alpha += pixels[(static_cast<size_t>(y) * w + x + i) * 4 + 3] * kernel[i + radius];
                horizontal[static_cast<size_t>(y) * w + x] = alpha;
            }
        }
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                float alpha = 0;
                for (int i = std::max(-radius, -y); i <= std::min(radius, h - 1 - y); ++i)
                    alpha += horizontal[static_cast<size_t>(y + i) * w + x] * kernel[i + radius];
                pixels[(static_cast<size_t>(y) * w + x) * 4 + 3] = static_cast<uint8_t>(std::clamp(std::lround(alpha * darken), 0L, 255L));
            }
        }
    }

    auto tex = g_pHyprRenderer->createTexture(w, h, pixels.data());
    if (!tex || !tex->ok())
        return {};
    tex->bind();
    tex->setTexParameter(GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    tex->setTexParameter(GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    auto t = new Texture;
    t->texture = tex;
    t->info.id = unique_id++;
    t->info.w = w;
    t->info.h = h;
    hyprtextures.push_back(t);
    return t->info;
}
static SP<Render::ITexture> draw_text(std::string text, int size = 10, std::string font = set->font, int wrap = -1, int h = -1, RGBA color = {1, 1, 1, 1}, int alignment = 0) {
    TRACY_ZONE;
    struct TextRenderer {
        PangoFontMap* fontMap = nullptr;
        PangoContext* context = nullptr;
        PangoLayout* layout = nullptr;
        PangoFontDescription* fontDesc = nullptr;

        std::string currentFont;
        int currentSize = -1;

        TextRenderer() {
            fontMap = pango_cairo_font_map_get_default();
            context = pango_font_map_create_context(fontMap);
            layout = pango_layout_new(context);
            fontDesc = pango_font_description_new();
        }

        ~TextRenderer() {
            if (layout) g_object_unref(layout);
            if (fontDesc) pango_font_description_free(fontDesc);
            if (context) g_object_unref(context);
        }

        void setFont(const std::string& font, int size) {
            if (currentFont == font && currentSize == size)
                return;

            currentFont = font;
            currentSize = size;

            pango_font_description_set_family(fontDesc, font.c_str());
            pango_font_description_set_absolute_size(fontDesc, std::max(1, size) * PANGO_SCALE);
            pango_font_description_set_style(fontDesc, PANGO_STYLE_NORMAL);
            pango_font_description_set_weight(fontDesc, PANGO_WEIGHT_NORMAL);

            pango_layout_set_font_description(layout, fontDesc);
        }
    };

    static TextRenderer renderer;
    auto* layout = renderer.layout;

    renderer.setFont(font, size);

    pango_layout_set_text(layout, text.data(), text.size());

    if (wrap == -1) {
        pango_layout_set_wrap(layout, PANGO_WRAP_NONE);
        pango_layout_set_width(layout, -1);
        pango_layout_set_height(layout, -1);
        pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_NONE);
    } else {
        pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
        pango_layout_set_width(layout, wrap);
        pango_layout_set_height(layout, h);
        pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
    }

    pango_layout_set_alignment(layout, (PangoAlignment)alignment);

    PangoRectangle rectInk = {}, rectLog = {};
    pango_layout_get_pixel_extents(layout, &rectInk, &rectLog);

    int textW = std::max(1, std::max(rectLog.width, rectInk.x + rectInk.width) - std::min(0, rectInk.x));
    int textH = std::max(1, std::max(rectLog.height, rectInk.y + rectInk.height) - std::min(0, rectInk.y));

    auto CAIROSURFACE = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, textW, textH);
    auto CAIRO = cairo_create(CAIROSURFACE);

    cairo_set_source_rgba(CAIRO, color.r, color.g, color.b, color.a);
    cairo_move_to(CAIRO, -std::min(0, rectInk.x), -std::min(0, rectInk.y));
    pango_cairo_show_layout(CAIRO, layout);

    cairo_surface_flush(CAIROSURFACE);
    auto tex = g_pHyprRenderer->createTexture(CAIROSURFACE);

    cairo_destroy(CAIRO);
    cairo_surface_destroy(CAIROSURFACE);

    return tex;
}

TextureInfo gen_text_texture(std::string font, std::string text, float h, RGBA color, float max_w, float max_h, int alignment) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    //auto tex = g_pHyprRenderer->renderText(text, CHyprColor(color.r, color.g, color.b, color.a), h, false, font, 0);
    auto tex = draw_text(text, h, font, max_w != -1 ? max_w * PANGO_SCALE : -1, max_h != -1 ? max_h * PANGO_SCALE : -1, color, alignment);
    if (tex.get()) {
        auto t = new Texture;
        t->texture = tex;
        TextureInfo info;
        info.id = unique_id++;
        info.w = t->texture->m_size.x;
        info.h = t->texture->m_size.y;
        t->info = info;
        hyprtextures.push_back(t);
        return t->info;
    }
    return {};
}

void draw_texture(TextureInfo info, Bounds b, float a, float clip_w, float rot) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    if (info.id == -1)
        return;
    bool clip = hypriso->clip;
    CBox clipbox = tocbox(hypriso->clipbox);
    CBox cb = tocbox(b);
    if (clip_w != 0.0) {
        cb.w = clip_w;
        if (!clip) {
            clip = true;
            clipbox = cb;
        }
        //clipbox.w = (cb.x - clipbox.x) + clip_w;
    }
    if (clip && !clipbox.overlaps(cb)) {
        return;
    }

    for (auto t : hyprtextures) {
        if (t->info.id == info.id && t->texture) {
            auto tex = t->texture;
            AnyPass::AnyData anydata([tex, b, a, clip_w, rot, clip, clipbox, cb](AnyPass* pass, Render::CRenderContext& ctx) {
                //g_pHyprOpenGL->renderTexturePrimitive(t->texture, tocbox(b));
                Render::GL::CHyprOpenGLImpl::STextureRenderData data;
                data.a = a;
                if (clip)
                    g_pHyprRenderer->context().m_data.clipBox = clip_box_for_current_pass(cb.intersection(clipbox));
                    //g_pHyprOpenGL->context().m_data.clipBox = clipbox.intersection(cb);
                CBox box = tocbox(b);
                box.rot = rot;
                Render::GL::g_pHyprOpenGL->renderTexture(g_pHyprRenderer->context(), tex, box, data);
                if (clip)
                    g_pHyprRenderer->context().m_data.clipBox = CBox();
            });
            if (rot == 0.0f && !hypriso->rendering_snapshot() && !g_pHyprRenderer->context().m_data.renderModif.enabled) {
                CBox bb = clip ? cb.intersection(clipbox) : cb;
                bb.expand(2);
                anydata.box = bb;
            }
            Render::IHyprRenderer::addPassElement(g_pHyprRenderer->context(), makeUnique<AnyPass>(std::move(anydata)));
            break;
        }
    }
}

void draw_texture(TextureInfo info, int x, int y, float a, float clip_w) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto t : hyprtextures) {
       if (t->info.id == info.id) {
           draw_texture(info, {(float) x, (float) y, t->texture->m_size.x, t->texture->m_size.y}, a, clip_w);
           return;
       }
    }
}

static bool cursor_hidden_for_desktop_fade = false;
static bool cursor_hidden_for_screenshot_draw = false;
static CFunctionHook* desktop_fade_cursor_mode_hook = nullptr;
static CFunctionHook* desktop_fade_cursor_animation_hook = nullptr;
static CFunctionHook* desktop_fade_cursor_name_hook = nullptr;
static CFunctionHook* desktop_fade_cursor_surface_hook = nullptr;

static bool cursor_should_be_hidden() {
    return cursor_hidden_for_desktop_fade || cursor_hidden_for_screenshot_draw;
}

static void hook_desktop_fade_cursor_mode(Render::IHyprRenderer* renderer) {
    TRACY_ZONE;
    if (cursor_should_be_hidden()) {
        renderer->setCursorHidden(true);
        Pointer::mgr()->resetCursorImage();
        return;
    }

    using Original = void (*)(Render::IHyprRenderer*);
    rc<Original>(desktop_fade_cursor_mode_hook->m_original)(renderer);
}

static void hook_desktop_fade_cursor_animation(Pointer::Cursor::CCursorManager* cursor) {
    TRACY_ZONE;
    // Animated cursor frames can otherwise reinstall a hidden hardware cursor.
    if (cursor_should_be_hidden())
        return;

    using Original = void (*)(Pointer::Cursor::CCursorManager*);
    rc<Original>(desktop_fade_cursor_animation_hook->m_original)(cursor);
}

static void hook_desktop_fade_cursor_name(Pointer::Cursor::CCursorManager* cursor, const std::string& name) {
    TRACY_ZONE;
    // Theme reloads and forced cursor updates can otherwise reinstall a hardware cursor during fade.
    if (cursor_should_be_hidden())
        return;

    using Original = void (*)(Pointer::Cursor::CCursorManager*, const std::string&);
    rc<Original>(desktop_fade_cursor_name_hook->m_original)(cursor, name);
}

static void hook_desktop_fade_cursor_surface(Pointer::Cursor::CCursorManager* cursor, SP<Desktop::View::CWLSurface> surf, const Vector2D& hotspot) {
    TRACY_ZONE;
    if (cursor_should_be_hidden())
        return;

    using Original = void (*)(Pointer::Cursor::CCursorManager*, SP<Desktop::View::CWLSurface>, const Vector2D&);
    rc<Original>(desktop_fade_cursor_surface_hook->m_original)(cursor, std::move(surf), hotspot);
}

static void remove_desktop_fade_cursor_hooks() {
    TRACY_ZONE;
    auto remove = [](CFunctionHook*& hook) {
        if (hook) {
            HyprlandAPI::removeFunctionHook(globals->api, hook);
            hook = nullptr;
        }
    };
    remove(desktop_fade_cursor_surface_hook);
    remove(desktop_fade_cursor_name_hook);
    remove(desktop_fade_cursor_animation_hook);
    remove(desktop_fade_cursor_mode_hook);
}

static CFunctionHook* create_desktop_fade_cursor_hook(const std::string& name, const std::string& signature, const void* replacement) {
    TRACY_ZONE;
    const auto methods = HyprlandAPI::findFunctionsByName(globals->api, name);
    for (const auto& method : methods) {
        if (method.demangled != signature)
            continue;

        auto hook = HyprlandAPI::createFunctionHook(globals->api, method.address, replacement);
        if (hook && hook->hook())
            return hook;

        if (hook)
            HyprlandAPI::removeFunctionHook(globals->api, hook);
        break;
    }

    notify("Couldn't hook " + signature + " for the desktop fade");
    return nullptr;
}

static bool ensure_desktop_fade_cursor_hooks() {
    TRACY_ZONE;
    if (desktop_fade_cursor_mode_hook)
        return true;

    desktop_fade_cursor_mode_hook = create_desktop_fade_cursor_hook(
        "ensureCursorRenderingMode", "Render::IHyprRenderer::ensureCursorRenderingMode()", rc<const void*>(&hook_desktop_fade_cursor_mode));
    if (!desktop_fade_cursor_mode_hook)
        return false;

    desktop_fade_cursor_animation_hook = create_desktop_fade_cursor_hook(
        "tickAnimatedCursor", "Pointer::Cursor::CCursorManager::tickAnimatedCursor()", rc<const void*>(&hook_desktop_fade_cursor_animation));
    if (!desktop_fade_cursor_animation_hook) {
        remove_desktop_fade_cursor_hooks();
        return false;
    }

    desktop_fade_cursor_name_hook = create_desktop_fade_cursor_hook(
        "setCursorFromName",
        "Pointer::Cursor::CCursorManager::setCursorFromName(std::__cxx11::basic_string<char, std::char_traits<char>, std::allocator<char> > const&)",
        rc<const void*>(&hook_desktop_fade_cursor_name));
    if (!desktop_fade_cursor_name_hook) {
        remove_desktop_fade_cursor_hooks();
        return false;
    }

    desktop_fade_cursor_surface_hook = create_desktop_fade_cursor_hook(
        "setCursorSurface",
        "Pointer::Cursor::CCursorManager::setCursorSurface(Hyprutils::Memory::CSharedPointer<Desktop::View::CWLSurface>, Hyprutils::Math::Vector2D const&)",
        rc<const void*>(&hook_desktop_fade_cursor_surface));
    if (!desktop_fade_cursor_surface_hook) {
        remove_desktop_fade_cursor_hooks();
        return false;
    }

    return true;
}

static void update_cursor_hidden_state() {
    TRACY_ZONE;
    // ensureCursorRenderingMode() can update the hardware cursor, which starts a
    // nested render pass and clears the renderer's current monitor. This is
    // called from the initial fade-in paint callback, so doing it inline leaves
    // the outer renderMonitor() with no monitor and crashes its endRender().
    // Defer it to after the frame in that case.
    if (g_pHyprRenderer->context().m_data.pMonitor.lock()) {
        later_immediate([](Timer *) {
            g_pHyprRenderer->ensureCursorRenderingMode();
        });
    } else
        g_pHyprRenderer->ensureCursorRenderingMode();

    // Repaint immediately when starting, finishing, or skipping the fade.
    for (const auto& monitor : State::monitorState()->monitors())
        g_pHyprRenderer->damageMonitor(monitor);
}

void set_cursor_hidden_for_desktop_fade(bool hidden) {
    TRACY_ZONE;
    if (cursor_hidden_for_desktop_fade == hidden)
        return;

    if (hidden && !ensure_desktop_fade_cursor_hooks())
        return;

    cursor_hidden_for_desktop_fade = hidden;
    update_cursor_hidden_state();
}

void set_cursor_hidden_for_screenshot_draw(bool hidden) {
    TRACY_ZONE;
    if (cursor_hidden_for_screenshot_draw == hidden)
        return;

    if (hidden && !ensure_desktop_fade_cursor_hooks())
        return;

    cursor_hidden_for_screenshot_draw = hidden;
    update_cursor_hidden_state();
}

void center_cursor_on_monitor(int monitor) {
    TRACY_ZONE;
    const auto bounds = bounds_monitor(monitor);
    if (bounds.w <= 0 || bounds.h <= 0)
        return;

    Pointer::mgr()->warpTo({bounds.x + bounds.w * 0.5, bounds.y + bounds.h * 0.5});
}

void setCursorImageUntilUnset(std::string cursor) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    if (hypriso->last_cursor_set == cursor) {
        return; 
    }
    hypriso->last_cursor_set = cursor;
    // pre 52
    //g_pInputManager->setCursorImageUntilUnset(cursor);
    Pointer::Cursor::overrideController->setOverride(cursor, Pointer::Cursor::CURSOR_OVERRIDE_SPECIAL_ACTION);
}

void unsetCursorImage(bool force) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    if (hypriso->last_cursor_set == "none" && !force)
        return;
    hypriso->last_cursor_set = "none";
    Pointer::Cursor::overrideController->unsetOverride(Pointer::Cursor::CURSOR_OVERRIDE_SPECIAL_ACTION);
    // pre 52
    //g_pInputManager->unsetCursorImage();
}

// Swallows key presses that no keybind consumed, so they never reach the
// focused client. The seat keeps routing each swallowed press's release here
// too, while keys held before the takeover still release to the client.
class CTakeoverKeyboardSink : public IKeyboardEventHandler {
  public:
    void onKeyboardKey(const IKeyboard::SKeyEvent &event, SP<IKeyboard> keyboard) override {
        ;
    }
};

static std::unordered_set<std::string> input_takeover_owners;
static bool zoom_active = false;
// Never freed: releases of swallowed presses may arrive after the takeover ends.
static SP<IKeyboardEventHandler> takeover_keyboard_sink;
static Hyprutils::Signal::CHyprSignalListener takeover_pointer_focus_listener;
static Hyprutils::Signal::CHyprSignalListener takeover_keyboard_focus_listener;
static Hyprutils::Signal::CHyprSignalListener zoom_fullscreen_listener;

static void update_cursor_visibility_override() {
    TRACY_ZONE;
    // A fullscreen client can hide its cursor. Use the lowest override group
    // so resize and screenshot cursors can still take precedence.
    if (zoom_active || (!input_takeover_owners.empty() && !g_pSeatManager->m_state.pointerFocus.lock()))
        Pointer::Cursor::overrideController->setOverride("left_ptr", Pointer::Cursor::CURSOR_OVERRIDE_UNKNOWN);
    else
        Pointer::Cursor::overrideController->unsetOverride(Pointer::Cursor::CURSOR_OVERRIDE_UNKNOWN);
}

// True for a toplevel window's surfaces (its subsurfaces and popups too).
// Layer surfaces, like the dock and its menus, are not windows.
static PHLWINDOW window_owning_surface(SP<CWLSurfaceResource> surface) {
    TRACY_ZONE;
    while (surface && surface->m_role && surface->m_role->role() == SURFACE_ROLE_SUBSURFACE) {
        const auto sub = sc<CSubsurfaceRole *>(surface->m_role.get())->m_subsurface.lock();
        surface = sub ? sub->m_parent.lock() : nullptr;
    }
    const auto hl = Desktop::View::CWLSurface::fromResource(surface);
    const auto view = hl ? hl->view() : nullptr;
    if (!view)
        return nullptr;
    if (const auto popup = Desktop::View::CPopup::fromView(view))
        return popup->windowOwner();
    return Desktop::View::CWindow::fromView(view);
}

static void update_input_takeover() {
    TRACY_ZONE;
    const bool overlay_active = !input_takeover_owners.empty();
    const auto window = window_owning_surface(g_pSeatManager->m_state.pointerFocus.lock());
    // A fullscreen game can lock the pointer. Clearing pointer focus releases
    // its constraint. The focus change re-enters this function with no window.
    if (window && (overlay_active || (zoom_active && Fullscreen::controller()->isFullscreen(window, Fullscreen::FSMODE_FULLSCREEN)))) {
        g_pSeatManager->setPointerFocus(nullptr, {});
        return;
    }
    update_cursor_visibility_override();
    // Keyboard focus itself stays on the window, because a fullscreen game
    // may minimize when it loses focus. Keybinds still run before the sink.
    if (overlay_active && window_owning_surface(g_pSeatManager->m_state.keyboardFocus.lock()))
        g_pSeatManager->m_keyboardEventHandlers.push(takeover_keyboard_sink);
    else if (takeover_keyboard_sink)
        g_pSeatManager->m_keyboardEventHandlers.remove(takeover_keyboard_sink);
}

static void sync_input_takeover(bool refocus_pointer) {
    TRACY_ZONE;
    const bool overlay_active = !input_takeover_owners.empty();
    takeover_pointer_focus_listener.reset();
    takeover_keyboard_focus_listener.reset();
    zoom_fullscreen_listener.reset();
    if (overlay_active || zoom_active)
        takeover_pointer_focus_listener = g_pSeatManager->m_events.pointerFocusChange.listen([] { update_input_takeover(); });
    if (overlay_active) {
        if (!takeover_keyboard_sink)
            takeover_keyboard_sink = makeShared<CTakeoverKeyboardSink>();
        takeover_keyboard_focus_listener = g_pSeatManager->m_events.keyboardFocusChange.listen([] { update_input_takeover(); });
    }
    if (zoom_active)
        zoom_fullscreen_listener = Event::bus()->m_events.window.fullscreen.listen([] (PHLWINDOW) {
            if (input_takeover_owners.empty() && !g_pSeatManager->m_state.pointerFocus.lock())
                g_pInputManager->refocusPointer();
            update_input_takeover();
        });

    update_input_takeover();
    if (refocus_pointer)
        g_pInputManager->refocusPointer();
}

void set_input_takeover(const std::string &owner, bool active) {
    TRACY_ZONE;
    const bool was_active = !input_takeover_owners.empty();
    if (active)
        input_takeover_owners.insert(owner);
    else
        input_takeover_owners.erase(owner);
    const bool is_active = !input_takeover_owners.empty();
    if (was_active != is_active)
        sync_input_takeover(!is_active);
}

// Key repeat runs in the client, which keeps repeating until it is told the
// key went up. Unloading the plugin stalls the compositor long enough for a
// held key (like the one that ran "make load") to repeat many times before its
// release gets through. A keyboard leave stops the client's repeat at once;
// entering again right after keeps focus where it was.
void stop_client_key_repeat() {
    TRACY_ZONE;
    if (!g_pSeatManager || !g_pInputManager || g_pInputManager->getKeysFromAllKBs().empty())
        return;
    const auto surface = g_pSeatManager->m_state.keyboardFocus.lock();
    if (!surface)
        return;
    g_pSeatManager->setKeyboardFocus(nullptr);
    g_pSeatManager->setKeyboardFocus(surface);
    wl_display_flush_clients(g_pCompositor->m_wlDisplay);
}

int get_monitor(int client) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
       if (hw->id == client) {
           for (auto hm : hyprmonitors) {
              if (hm->m == hw->w->m_monitor) {
                  return hm->id;
              } 
           }
       } 
    }
    return -1; 
}

Bounds mouse() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto mouse = g_pInputManager->getMouseCoordsInternal();
    return {mouse.x, mouse.y, mouse.x, mouse.y};
}

void wake_unfocused_slept_pid(int pid);

void close_window(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            if (overview::is_showing())
                hypriso->set_hidden(id, true);
            wake_unfocused_slept_pid(hypriso->get_pid(id));
            hw->w->sendClose();
            //closeWindow(hw->w);
            // g_pCompositor->closeWindow(hw->w);
        }
    }
}

int HyprIso::monitor_from_cursor() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto m = State::monitorState()->query().vec(g_pInputManager->getMouseCoordsInternal()).run();
    for (auto hm : hyprmonitors) {
        if (hm->m == m) {
            return hm->id;   
        }
    }
    return -1;
}

bool HyprIso::is_mapped(int id) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            return hw->w->m_isMapped;
        }
    }
    return false; 
}

bool HyprIso::dnd_active() {
    return PROTO::data && PROTO::data->dndActive();
}


void HyprIso::hold_focus_during_dnd(int id) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            dnd_held_window = hw->w;
            return;
        }
    }
}

bool HyprIso::is_hidden(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            return hw->is_hidden;
        }
    }
    return false; 
}

void HyprIso::set_hidden(int id, bool state, bool animate_to_dock) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    bool changed = false;
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            mw_update_decorations(hw->w);
            changed = hw->is_hidden != state;
            hw->w->setHidden(state);
            hw->animate_to_dock = animate_to_dock;
            hw->is_hidden = state;
        }
    }
    for (auto m : hyprmonitors) {
        hypriso->damage_entire(m->id);
    }
    if (changed)
        dock::on_hidden(id, state);
}

static void updateRelativeCursorCoords() {
    TRACY_ZONE;
    static auto PNOWARPS = CConfigValue<Config::INTEGER>("cursor:no_warps");

    if (*PNOWARPS)
        return;

    if (Desktop::focusState()->window())
        Desktop::focusState()->window()->m_relativeCursorCoordsOnLastWarp = g_pInputManager->getMouseCoordsInternal() - Desktop::focusState()->window()->position(Desktop::View::IGeometric::GEOMETRIC_CURRENT);
}

void HyprIso::bring_to_front(int id, bool focus) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            Desktop::windowState()->raise(hw->w);
            if (focus)
                Desktop::focusState()->fullWindowFocus(hw->w, Desktop::eFocusReason::FOCUS_REASON_SWITCH_TO_WINDOW_HARD);
        }
    }
}

Bounds HyprIso::min_size(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            if (auto w = hw->w.get()) {
                if (const auto size = w->minSize())
                    return {0, 0, size->x, size->y};
            }
            break;
        }
    }
    return {0, 0, 1, 1};
}

void HyprIso::remove_decorations(int id) {
    TRACY_ZONE;
    for (auto hyprwindow : hyprwindows) {
        if (hyprwindow->id == id) {
            if (auto w = hyprwindow->w.get()) {
                for (auto& wd : MYLAR_WINDOW_DECORATIONS(w)) {
                    if (wd->getDisplayName() == "MylarBar")  {
                        HyprlandAPI::removeWindowDecoration(globals->api, wd.get());
                        return;
                    }
                }
            }
        }
    }
    
}

bool HyprIso::has_decorations(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            for (const auto &decos : MYLAR_WINDOW_DECORATIONS(hw->w)) {
               if (decos->getDisplayName() == "MylarBar") {
                   return true;
               } 
            }
        }
    }
    return false;
}


bool HyprIso::is_x11(int cid) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id == cid) {
            return mw_is_x11(hw->w);
        }
    }
    return false;
}

int HyprIso::steam_id(int cid) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id != cid || !mw_is_x11(hw->w) || !mw_backend_valid(hw->w) ||
            !g_pXWayland || !g_pXWayland->m_wm)
            continue;

        const auto xid        = mw_client_id(hw->w);
        auto*      connection = g_pXWayland->m_wm->getConnection();
        if (!connection)
            return -1;

        constexpr char STEAM_GAME[] = "STEAM_GAME";
        const auto atomCookie = xcb_intern_atom(connection, 1, sizeof(STEAM_GAME) - 1, STEAM_GAME);
        auto*      atomReply  = xcb_intern_atom_reply(connection, atomCookie, nullptr);
        if (!atomReply)
            return -1;

        const auto steamGameAtom = atomReply->atom;
        free(atomReply);
        if (steamGameAtom == XCB_ATOM_NONE)
            return -1;

        const auto propertyCookie =
            xcb_get_property(connection, 0, xid, steamGameAtom, XCB_ATOM_CARDINAL, 0, 1);
        auto* propertyReply = xcb_get_property_reply(connection, propertyCookie, nullptr);
        if (!propertyReply)
            return -1;

        int steamID = -1;
        if (propertyReply->type == XCB_ATOM_CARDINAL && propertyReply->format == 32 &&
            xcb_get_property_value_length(propertyReply) >= (int) sizeof(uint32_t)) {
            uint32_t value = 0;
            memcpy(&value, xcb_get_property_value(propertyReply), sizeof(value));
            steamID = static_cast<int>(value);
        }
        free(propertyReply);
        return steamID;
    }
    return -1;
}

bool HyprIso::is_opaque(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            return mw_opaque(hw->w);
        }
    }
    return true;
}

void HyprIso::send_key(uint32_t key) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto k : g_pInputManager->m_keyboards) {
        IKeyboard::SKeyEvent event;
        event.timeMs     = get_current_time_in_ms();
        event.updateMods = false;
        event.keycode    = key;
        event.state      = WL_KEYBOARD_KEY_STATE_PRESSED;
        g_pInputManager->onKeyboardKey(event, k);
        event.timeMs = get_current_time_in_ms();
        event.state  = WL_KEYBOARD_KEY_STATE_RELEASED;
        g_pInputManager->onKeyboardKey(event, k);
    }
}

bool HyprIso::is_fullscreen(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            auto modes = Fullscreen::controller()->getFullscreenModes(hw->w);
            auto client = modes.client;
            auto internal = modes.internal;
            return (client == Fullscreen::FSMODE_FULLSCREEN && internal == Fullscreen::FSMODE_FULLSCREEN);
        }
    }
    return false;
}

void HyprIso::should_round(int id, bool state) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            hw->no_rounding = !state;
        }
    }
}

void HyprIso::damage_entire(int monitor) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hm : hyprmonitors) {
        if (hm->id == monitor) {
            g_pHyprRenderer->damageMonitor(hm->m);
        }
    }
}

void HyprIso::damage_box(Bounds b) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    g_pHyprRenderer->damageBox(b.x, b.y, b.w, b.h);
}

bool HyprIso::damage_intersects(int monitor, Bounds render_box) {
    TRACY_ZONE;
    if (rendering_snapshot() || render_box.w <= 0 || render_box.h <= 0)
        return true;
    auto& ctx = g_pHyprRenderer->context();
    if (!ctx.active())
        return true;
    CRegion dmg = ctx.m_data.damage.copy();
    g_pHyprRenderer->expandBlurDamage(dmg);
    g_pHyprRenderer->expandBlurDamage(dmg, 1.5F);
    CRegion boxReg(tocbox(render_box));
    return !dmg.intersect(boxReg).empty();
}

bool HyprIso::damage_contained_in(int monitor, Bounds render_box) {
    TRACY_ZONE;
    if (rendering_snapshot() || render_box.w <= 0 || render_box.h <= 0)
        return false;
    auto& ctx = g_pHyprRenderer->context();
    if (!ctx.active() || ctx.m_data.damage.empty())
        return false;
    CRegion dmg = ctx.m_data.damage.copy();
    g_pHyprRenderer->expandBlurDamage(dmg);
    g_pHyprRenderer->expandBlurDamage(dmg, 1.5F);
    CRegion boxReg(tocbox(render_box));
    return dmg.subtract(boxReg).empty();
}

double HyprIso::last_render_ms(int monitor) {
    TRACY_ZONE;
    for (auto hm : hyprmonitors) {
        if (hm->id == monitor)
            return hm->smoothed_render_ms;
    }
    return 0.0;
}

void cancel_timer(Timer *timer) {
    TRACY_ZONE;
    std::lock_guard lock(timers_mutex);
    live_timers.erase(timer);
    wl_event_source_remove(timer->source);
    delete timer;
}

int later_action(void* user_data) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto timer = (Timer*)user_data;
    if (timer->func)
        timer->func(timer);
    if (!timer->keep_running) {
        cancel_timer(timer);
    } else {
        wl_event_source_timer_update(timer->source, timer->delay);
    }
    return 0;
}

Timer* later(void* data, float time_ms, const std::function<void(Timer*)>& fn) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto timer    = new Timer;
    timer->func   = fn;
    timer->data   = data;
    timer->delay  = time_ms;
    std::lock_guard lock(timers_mutex);
    timer->source = wl_event_loop_add_timer(g_pCompositor->m_wlEventLoop, &later_action, timer);
    live_timers.insert(timer);
    wl_event_source_timer_update(timer->source, time_ms);
    return timer;
}

Timer* later(float time_ms, const std::function<void(Timer*)>& fn) {
    return later(nullptr, time_ms, fn);
}

Timer* later_immediate(const std::function<void(Timer*)>& fn) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    return later(1, fn);
}

void screenshot_monitor(SP<Render::IFramebuffer> buffer, PHLMONITOR m) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    if (!buffer || !m || !m->m_output || m->m_transformedSize.x <= 0 || m->m_transformedSize.y <= 0)
        return;

    const auto previousRenderingMonitor = rendering_monitor;
    rendering_monitor = m;
    defer(rendering_monitor = previousRenderingMonitor);

    Render::GL::g_pHyprOpenGL->makeEGLCurrent();
    const Vector2D targetSize = m->m_transformedSize;
    if (!buffer->isAllocated() || buffer->m_size != targetSize) {
        buffer->release();
        buffer->alloc(targetSize.x, targetSize.y, m->m_output->state->state().drmFormat);
    }

    // A render session cannot be nested, so snapshot the monitor scene directly
    // instead of re-entering renderMonitor() with an already active context.
    CRegion fakeDamage{0, 0, INT16_MAX, INT16_MAX};
    if (!g_pHyprRenderer->beginRender(m, fakeDamage, Render::RENDER_MODE_FULL_FAKE, nullptr, buffer))
        return;

    bool                                finishing = false;
    const Hyprutils::Utils::CScopeGuard cleanup([&] {
        if (!finishing)
            g_pHyprRenderer->abortRender();
    });

    // When neither overview nor show-desktop is intentionally hiding live windows,
    // suspend any stale whitelist so windows always appear in the capture (while
    // keeping m_renderingSnapshot false so live window blur is preserved).
    const bool previousWhitelistOn = hypriso->whitelist_on;
    const auto previousWhitelist = hypriso->render_whitelist;
    const bool suspendWhitelist = !overview::is_showing() && !show_desktop::is_opened();
    if (suspendWhitelist) {
        hypriso->whitelist_on = false;
        hypriso->render_whitelist.clear();
    }
    defer({
        if (suspendWhitelist) {
            hypriso->whitelist_on = previousWhitelistOn;
            hypriso->render_whitelist = previousWhitelist;
        }
    });

    auto&      ctx = g_pHyprRenderer->context();
    const auto NOW = Time::steadyNow();

    g_pHyprRenderer->draw(ctx, CClearPassElement::SClearData{CHyprColor(0, 0, 0, 1)});
    g_pHyprRenderer->startRenderPass(ctx);

    Render::CMonitorScene scene(m);
    scene.draw(ctx, NOW);

    Event::bus()->m_events.render.stage.emit({sc<eRenderStage>(STAGE::RENDER_PRE_CURSOR), m, ctx});
    Event::bus()->m_events.render.stage.emit({sc<eRenderStage>(STAGE::RENDER_POST_CURSOR), m, ctx});

    ctx.m_data.blockScreenShader = true;
    finishing = true;
    g_pHyprRenderer->endRender();
}


void render_wallpaper(PHLMONITOR pMonitor, const Time::steady_tp& time, const Vector2D& translate, const float& scale) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    static auto PDIMSPECIAL      = CConfigValue<Hyprlang::FLOAT>("decoration:dim_special");
    static auto PBLURSPECIAL     = CConfigValue<Hyprlang::INT>("decoration:blur:special");
    static auto PBLUR            = CConfigValue<Hyprlang::INT>("decoration:blur:enabled");
    static auto PXPMODE          = CConfigValue<Hyprlang::INT>("render:xp_mode");
    static auto PSESSIONLOCKXRAY = CConfigValue<Hyprlang::INT>("misc:session_lock_xray");

    //g_pHyprRenderer->renderBackground(pMonitor);
    //g_pHyprOpenGL->clearWithTex();

    for (auto const& ls : pMonitor->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND]) {
        g_pHyprRenderer->renderLayer(g_pHyprRenderer->context(), ls.lock(), pMonitor, time);
    }

    Event::bus()->m_events.render.stage.emit({RENDER_POST_WALLPAPER, pMonitor, g_pHyprRenderer->context()});

    /*
    for (auto const& ls : pMonitor->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM]) {
        g_pHyprRenderer->renderLayer(g_pHyprRenderer->context(), ls.lock(), pMonitor, time);
    }

    for (auto const& ls : pMonitor->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_TOP]) {
        g_pHyprRenderer->renderLayer(g_pHyprRenderer->context(), ls.lock(), pMonitor, time);
    }

    for (auto const& ls : pMonitor->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY]) {
        g_pHyprRenderer->renderLayer(g_pHyprRenderer->context(), ls.lock(), pMonitor, time);
    }
    */
}

void actual_screenshot_wallpaper(SP<Render::IFramebuffer> buffer, PHLMONITOR m) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    if (!buffer || !pRenderMonitor)
        return;
    if (!m || !m->m_output || m->m_pixelSize.x <= 0 || m->m_pixelSize.y <= 0)
        return;
    const auto previousMonitor = rendering_monitor;
    rendering_monitor = m;
    defer(rendering_monitor = previousMonitor);
    const auto previousCapture = capturing_wallpaper_background;
    capturing_wallpaper_background = true;
    defer(capturing_wallpaper_background = previousCapture);
    CRegion fakeDamage{0, 0, INT16_MAX, INT16_MAX};
    Render::GL::g_pHyprOpenGL->makeEGLCurrent();
    buffer->alloc(m->m_pixelSize.x, m->m_pixelSize.y, DRM_FORMAT_ABGR8888);
    g_pHyprRenderer->beginRender(m, fakeDamage, Render::RENDER_MODE_FULL_FAKE, nullptr, buffer);
    glClearColor(0, 0, 0, 1);

    const auto NOW = Time::steadyNow();
    render_wallpaper(m, NOW, {0.0, 0.0}, 1.0);

    g_pHyprRenderer->endRender();
}

HyprWindow *get_window(PHLWINDOW w) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->w == w) {
            return hw;
        }
    }
    return nullptr;
}

//
// Holy moly this function was hard to write. For some reason windows would be missing from the screenshot
// Looking at hyprexpo and copying their function it worked.
// The main difference being these functions 'g_pDesktopAnimationManager->startAnimation(PWORKSPACE, CDesktopAnimationManager::ANIMATION_TYPE_IN, true, true);'
// Don't know why they're required to make this work but oh well, it works now
//
void screenshot_workspace(SP<Render::IFramebuffer> buffer, PHLWORKSPACE startedOn, PHLWORKSPACEREF w, PHLMONITOR m, bool include_cursor) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto pMonitor = m;
    if (!pMonitor)
        return;

    if (!startedOn || !w || !m)
        return;

    overview::should_force_paint(true);
    defer(overview::should_force_paint(false));
    const auto previousRenderingMonitor = rendering_monitor;
    rendering_monitor = pMonitor;
    defer(rendering_monitor = previousRenderingMonitor);
    const auto previous_capture = capturing_workspace;
    capturing_workspace = true;
    defer(capturing_workspace = previous_capture);
    Render::GL::g_pHyprOpenGL->makeEGLCurrent();

    CBox monbox = {{0, 0}, pMonitor->m_pixelSize};

    auto image = buffer;

    if (image->m_size != monbox.size()) {
        image->release();
        image->alloc(monbox.w, monbox.h, pMonitor->m_output->state->state().drmFormat);
    }

    CRegion fakeDamage{0, 0, INT16_MAX, INT16_MAX};
    g_pHyprRenderer->beginRender(pMonitor, fakeDamage, Render::RENDER_MODE_FULL_FAKE, nullptr, image);

    glClearColor(0, 0, 0, 1.0);

    const auto   PWORKSPACE = w.lock();
    const bool   STARTED_ON_WAS_VISIBLE = startedOn->visible();
    const bool   WORKSPACE_WAS_VISIBLE = PWORKSPACE && PWORKSPACE->visible();

    PHLWORKSPACE openSpecial = pMonitor->m_activeSpecialWorkspace;
    if (openSpecial)
        pMonitor->m_activeSpecialWorkspace.reset();

    startedOn->setVisible(false);

    if (PWORKSPACE) {
        pMonitor->m_activeWorkspace = PWORKSPACE;
        Animation::Workspace::startAnimation(PWORKSPACE, Animation::Workspace::ANIMATION_TYPE_IN, true, true);
        PWORKSPACE->setVisible(true);

        if (PWORKSPACE == startedOn)
            pMonitor->m_activeSpecialWorkspace = openSpecial;

        g_pHyprRenderer->renderWorkspace(g_pHyprRenderer->context(), pMonitor, PWORKSPACE, Time::steadyNow(), monbox);
        
        Event::bus()->m_events.render.stage.emit({sc<eRenderStage>(STAGE::RENDER_PRE_CURSOR), pMonitor, g_pHyprRenderer->context()});
        Event::bus()->m_events.render.stage.emit({sc<eRenderStage>(STAGE::RENDER_POST_CURSOR), pMonitor, g_pHyprRenderer->context()});

        PWORKSPACE->setVisible(WORKSPACE_WAS_VISIBLE);
        if (WORKSPACE_WAS_VISIBLE)
            Animation::Workspace::startAnimation(PWORKSPACE, Animation::Workspace::ANIMATION_TYPE_IN, true, true);
        else
            Animation::Workspace::startAnimation(PWORKSPACE, Animation::Workspace::ANIMATION_TYPE_OUT, false, true);

        if (PWORKSPACE == startedOn)
            pMonitor->m_activeSpecialWorkspace.reset();
    } else {
        g_pHyprRenderer->renderWorkspace(g_pHyprRenderer->context(), pMonitor, PWORKSPACE, Time::steadyNow(), monbox);
        
        Event::bus()->m_events.render.stage.emit({sc<eRenderStage>(STAGE::RENDER_PRE_CURSOR), pMonitor, g_pHyprRenderer->context()});
        Event::bus()->m_events.render.stage.emit({sc<eRenderStage>(STAGE::RENDER_POST_CURSOR), pMonitor, g_pHyprRenderer->context()});
    }

    g_pHyprRenderer->context().m_data.blockScreenShader = true;
    g_pHyprRenderer->endRender();

    pMonitor->m_activeSpecialWorkspace = openSpecial;
    pMonitor->m_activeWorkspace        = startedOn;
    startedOn->setVisible(STARTED_ON_WAS_VISIBLE);

    Animation::Workspace::startAnimation(PWORKSPACE, Animation::Workspace::ANIMATION_TYPE_IN, true, true);
    
}

// Forces an animated variable to a value for the lifetime of this object, then puts the original state back.
//
// Assigning through operator= or setValue() restarts the curve, fires the begin callback and (re)registers the
// variable with the animation manager, which both starts an animation we never wanted and throws away whatever
// animation was already in flight. Writing the fields directly avoids all of that, and every piece of curve state
// is saved, so an in-flight animation resumes exactly where it was.
//
// Only safe while nothing else assigns to the variable and the animation manager cannot tick, i.e. inside a
// synchronous block such as a snapshot render.
template <typename AnimVar>
struct AnimVarOverride {
    using VarType = std::remove_cvref_t<decltype(std::declval<AnimVar &>().value())>;

    AnimVarOverride(AnimVar &var, const VarType &value, bool settle = false) : var(var), settled(settle) {
        saved_value           = var.m_Value;
        saved_goal            = var.m_Goal;
        saved_begun           = var.m_Begun;
        saved_animating       = var.m_bIsBeingAnimated;
        saved_begin           = var.animationBegin;
        saved_spring_step     = var.springLastStep;
        saved_spring_value    = var.m_fSpringValue;
        saved_spring_velocity = var.m_fSpringVelocity;

        // The goal and the begun value have to move too: readers use goal() to find where a window is headed, and
        // update() lerps from begun, so leaving them behind makes the variable look mid-flight between the real
        // position and the overridden one.
        var.m_Value = value;
        var.m_Goal  = value;
        var.m_Begun = value;

        if (settle)
            var.m_bIsBeingAnimated = false;
    }

    ~AnimVarOverride() {
    TRACY_ZONE;
        var.m_Value           = saved_value;
        var.m_Goal            = saved_goal;
        var.m_Begun           = saved_begun;
        var.animationBegin    = saved_begin;
        var.springLastStep    = saved_spring_step;
        var.m_fSpringValue    = saved_spring_value;
        var.m_fSpringVelocity = saved_spring_velocity;

        // m_bIsConnectedToActive is never touched: it mirrors membership of the manager's active list, so writing it
        // without touching that list would desync the two.
        if (settled)
            var.m_bIsBeingAnimated = saved_animating;
    }

    AnimVarOverride(const AnimVarOverride &)            = delete;
    AnimVarOverride &operator=(const AnimVarOverride &) = delete;

  private:
    AnimVar                              &var;
    bool                                  settled = false;

    VarType                               saved_value{};
    VarType                               saved_goal{};
    VarType                               saved_begun{};
    bool                                  saved_animating = false;
    std::chrono::steady_clock::time_point saved_begin{};
    std::chrono::steady_clock::time_point saved_spring_step{};
    float                                 saved_spring_value    = 1.F;
    float                                 saved_spring_velocity = 0.F;
};

void ourRenderWindow(Render::CRenderContext& ctx, PHLWINDOW pWindow, PHLMONITOR pMonitor, const Render::SWindowRenderPresentation& presentation, const Time::steady_tp& time,
                     bool decorate, Render::eRenderPassMode mode, bool ignorePosition, bool standalone) {
#ifdef FORK_WARN
//void IHyprRenderer::renderWindow(CRenderContext& ctx, PHLWINDOW pWindow, PHLMONITOR pMonitor, const SWindowRenderPresentation& presentation, const Time::steady_tp& time,
//                                 bool decorate, eRenderPassMode mode, bool ignorePosition, bool standalone) {
    static_assert(true, "[Function Body] Make sure our `IHyprRenderer::renderWindow` and Hyprland's are synced!");
#endif
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto tis = g_pHyprRenderer.get();
    if (!ctx.shouldRenderContent(pWindow->m_ruleApplicator->noScreenShare().valueOrDefault()))
        return;

    if (pWindow->isHidden() && !standalone)
        return;

    if (!standalone && !presentation.alphaVisible)
        return;

    if (!mw_is_mapped(pWindow))
        return;

    TRACY_GPU_ZONE("RenderWindow");

    // auto modes = Fullscreen::controller()->getFullscreenModes(pWindow);
    // auto client = modes.client;
    // auto internal = modes.internal;
    // auto fullscreen = (client == Fullscreen::FSMODE_FULLSCREEN && internal == Fullscreen::FSMODE_FULLSCREEN);
    // if (pWindow->metadata().appID() == "mpv" && fullscreen) {
    //     return;
    // }

    const auto  WORKSPACEOFFSET = presentation.workspaceOffset;
    const auto  FLOATINGOFFSET  = presentation.floatingOffset;
    const auto  REALPOS         = pWindow->position(Desktop::View::IGeometric::GEOMETRIC_CURRENT) + WORKSPACEOFFSET;
    static auto PDIMAROUND      = CConfigValue<Config::FLOAT>("decoration:dim_around");

    CSurfacePassElement::SRenderData renderdata = {pMonitor, time};
    renderdata.workspacePresentation            = presentation;
    const auto REALSIZE                         = pWindow->size(Desktop::View::IGeometric::GEOMETRIC_CURRENT);
    CBox       textureBox                       = {REALPOS.x, REALPOS.y, std::max(REALSIZE.x, 5.0), std::max(REALSIZE.y, 5.0)};

    renderdata.pos.x = textureBox.x;
    renderdata.pos.y = textureBox.y;
    renderdata.w     = textureBox.w;
    renderdata.h     = textureBox.h;

    if (ignorePosition) {
        renderdata.pos.x = pMonitor->m_position.x;
        renderdata.pos.y = pMonitor->m_position.y;
    } else if (!ctx.readOnlyEffects()) {
        pWindow->presentation().setNotResponding(pWindow->isNotResponding());
    }

    // Mylar keeps decorations for standalone renders (window snapshots). This is
    // the one deliberate difference from upstream, which forces decorate = false.
    // if (standalone)
        // decorate = false;

    renderdata.surface   = pWindow->wlSurface()->resource();
    renderdata.dontRound = Fullscreen::controller()->getFullscreenModes(pWindow).internal == Fullscreen::FSMODE_FULLSCREEN;
    renderdata.fadeAlpha = presentation.fadeAlpha;
    renderdata.alpha     = presentation.alpha;
    renderdata.decorate =
        decorate && !mw_suggests_no_border(pWindow) && Fullscreen::controller()->getFullscreenModes(pWindow).internal != Fullscreen::FSMODE_FULLSCREEN;
    renderdata.rounding      = standalone || renderdata.dontRound ? 0 : mw_rounding(pWindow) * pMonitor->m_scale;
    renderdata.roundingPower = standalone || renderdata.dontRound ? 2.0f : mw_rounding_power(pWindow);
    renderdata.blur          = !standalone && !ctx.m_renderingSnapshot && mw_window_should_blur(pWindow);
    renderdata.pWindow       = pWindow;

    if (standalone) {
        renderdata.alpha     = 1.f;
        renderdata.fadeAlpha = 1.f;
    }

    // apply opaque
    if (pWindow->m_ruleApplicator->opaque().valueOrDefault())
        renderdata.alpha = 1.f;

    renderdata.pWindow = pWindow;

    // for plugins
    ctx.m_data.currentWindow = pWindow;

    Event::bus()->m_events.render.stage.emit({RENDER_PRE_WINDOW, pMonitor, ctx});

    const auto fullAlpha = renderdata.alpha * renderdata.fadeAlpha;

    if (*PDIMAROUND && pWindow->m_ruleApplicator->dimAround().valueOrDefault() && !ctx.m_renderingSnapshot && mode != Render::RENDER_PASS_POPUP) {
        CBox                        monbox = {0, 0, ctx.m_data.pMonitor->m_transformedSize.x, ctx.m_data.pMonitor->m_transformedSize.y};
        CRectPassElement::SRectData data;
        data.color = CHyprColor(0, 0, 0, *PDIMAROUND * fullAlpha);
        data.box   = monbox;
        tis->addPassElement(ctx, makeUnique<CRectPassElement>(data));
    }

    renderdata.pos += FLOATINGOFFSET;

    // if window is floating and we have a slide animation, clip it to its full bb
    if (!ignorePosition && mw_is_floating(pWindow) && !Fullscreen::controller()->isFullscreen(pWindow) && presentation.workspaceOffsetAnimating && !mw_pinned(pWindow)) {
        CRegion rg         = pWindow->getFullWindowBoundingBox()
                                 .translate(-pMonitor->m_position + WORKSPACEOFFSET + FLOATINGOFFSET)
                                 .scale(pMonitor->m_scale)
                                 .round();
        renderdata.clipBox = rg.getExtents();
    }

    // render window decorations first, if not fullscreen full
    if (mode == Render::RENDER_PASS_ALL || mode == Render::RENDER_PASS_MAIN) {

        // Snapshots never apply the transforms themselves (drawTransformedWindow
        // disables them for standalone/renderingSnapshot). Routing the decorations
        // through the offscreen transformed canvas would still clip them to that
        // canvas, which made titlebars flicker when a transformer was active during
        // a capture. Render snapshots directly instead.
        const bool              TRANSFORMEDWINDOW = !standalone && !ctx.m_renderingSnapshot && mw_has_active_transformers(pWindow);
        UP<Render::CRenderPass> transformedPass;
        UP<Render::CScopeGuard> passRedirect;
        const bool              windowBlur         = renderdata.blur;
        const bool              windowBlurUsesLive = windowBlur && !tis->shouldUseNewBlurOptimizations(ctx, nullptr, pWindow);
        const auto              backdropScope      = makeShared<SBackdropScope>();

        tis->addPassElement(ctx, makeUnique<CBackdropScopePassElement>(CBackdropScopePassElement::eAction::BEGIN, backdropScope));

        if (TRANSFORMEDWINDOW) {
            transformedPass = makeUnique<Render::CRenderPass>();
            passRedirect    = tis->redirectPass(ctx, transformedPass.get());
            renderdata.blur = false;

            pWindow->effects().preWindowRender(ctx, &renderdata);
        }

        if (renderdata.decorate) {
            for (auto const& wd : MYLAR_WINDOW_DECORATIONS(pWindow)) {
                if (wd->getDecorationLayer() != DECORATION_LAYER_BOTTOM)
                    continue;

                wd->draw(ctx, pMonitor, fullAlpha, presentation);
            }

            for (auto const& wd : MYLAR_WINDOW_DECORATIONS(pWindow)) {
                if (wd->getDecorationLayer() != DECORATION_LAYER_UNDER)
                    continue;

                wd->draw(ctx, pMonitor, fullAlpha, presentation);
            }
        }

        static auto PXWLUSENN = CConfigValue<Config::INTEGER>("xwayland:use_nearest_neighbor");
        if ((mw_is_x11(pWindow) && *PXWLUSENN) || pWindow->m_ruleApplicator->nearestNeighbor().valueOrDefault())
            renderdata.useNearestNeighbor = true;

        if (!TRANSFORMEDWINDOW && pWindow->wlSurface()->small() && !pWindow->wlSurface()->m_fillIgnoreSmall && renderdata.blur) {
            CBox wb = {renderdata.pos.x - pMonitor->m_position.x, renderdata.pos.y - pMonitor->m_position.y, renderdata.w, renderdata.h};
            wb.scale(pMonitor->m_scale).round();
            CRectPassElement::SRectData data;
            data.color                 = CHyprColor(0, 0, 0, 0);
            data.box                   = wb;
            data.round                 = renderdata.dontRound ? 0 : renderdata.rounding - 1;
            data.blur                  = true;
            data.blurA                 = renderdata.fadeAlpha;
            data.xray                  = tis->shouldUseNewBlurOptimizations(ctx, nullptr, pWindow);
            data.blurPatternBox        = wb;
            data.blurOwner             = pWindow;
            data.workspacePresentation = presentation;
            tis->addPassElement(ctx, makeUnique<CRectPassElement>(data));
            renderdata.blur = false;
        }

        renderdata.surfaceCounter = 0;
        pWindow->wlSurface()->resource()->breadthfirst(
            [&tis, &ctx, &renderdata, &pWindow](SP<CWLSurfaceResource> s, const Vector2D& offset, void* data) {
                if (!s->m_current.texture)
                    return;

                if (s->m_current.size.x < 1 || s->m_current.size.y < 1)
                    return;

                renderdata.localPos    = offset;
                renderdata.texture     = s->m_current.texture;
                renderdata.surface     = s;
                renderdata.mainSurface = s == pWindow->wlSurface()->resource();
                tis->addPassElement(ctx, makeUnique<CSurfacePassElement>(renderdata));
                renderdata.surfaceCounter++;
            },
            nullptr);

        renderdata.useNearestNeighbor = false;

        if (renderdata.decorate) {
            for (auto const& wd : MYLAR_WINDOW_DECORATIONS(pWindow)) {
                if (wd->getDecorationLayer() != DECORATION_LAYER_OVER)
                    continue;

                wd->draw(ctx, pMonitor, fullAlpha, presentation);
            }
        }

        if (TRANSFORMEDWINDOW) {
            passRedirect.reset();

            CBox currentBox = pWindow->getFullWindowBoundingBox();
            currentBox.translate(WORKSPACEOFFSET + FLOATINGOFFSET - pMonitor->m_position);
            CBox transformedBox = pWindow->effects().transformedExtents(currentBox);

            SMotionBlurData windowMotionBlur;
            if (!standalone && !ctx.m_renderingSnapshot)
                pWindow->effects().amendTransformedRenderData(ctx, transformedBox, &windowMotionBlur, presentation);

            CBox blurBox = {renderdata.pos.x - pMonitor->m_position.x, renderdata.pos.y - pMonitor->m_position.y, renderdata.w, renderdata.h};
            blurBox.scale(pMonitor->m_scale).round();

            tis->addPassElement(ctx, makeUnique<CTransformedWindowPassElement>(CTransformedWindowPassElement::SData{
                .pass                  = std::move(transformedPass),
                .window                = pWindow,
                .currentBox            = currentBox,
                .blurBox               = blurBox,
                .blur                  = windowBlur,
                .blurUsesLive          = windowBlurUsesLive,
                .blurA                 = renderdata.fadeAlpha,
                .blurRound             = renderdata.dontRound ? 0 : std::max(renderdata.rounding - 1, 0),
                .blurRoundingPower     = renderdata.roundingPower,
                .transformedBox        = transformedBox,
                .motionBlur            = windowMotionBlur,
                .standalone            = standalone,
                .renderingSnapshot     = ctx.m_renderingSnapshot,
                .workspacePresentation = presentation,
            }));

            renderdata.blur = windowBlur;
        }

        tis->addPassElement(ctx, makeUnique<CBackdropScopePassElement>(CBackdropScopePassElement::eAction::END, backdropScope));
    }

    ctx.m_data.clipBox = CBox();

    if (mode == Render::RENDER_PASS_ALL || mode == Render::RENDER_PASS_POPUP) {
        if (!mw_is_x11(pWindow)) {
            const auto GEOM = mw_xdg_geometry(pWindow);

            renderdata.pos -= GEOM.pos();
            renderdata.dontRound       = true; // don't round popups
            renderdata.pMonitor        = pMonitor;
            renderdata.squishOversized = false; // don't squish popups
            renderdata.popup           = true;

            static CConfigValue PBLURIGNOREA = CConfigValue<Config::FLOAT>("decoration:blur:popups_ignorealpha");

            renderdata.blur = !ctx.m_renderingSnapshot && mw_popup_should_blur(pWindow);

            if (renderdata.blur) {
                renderdata.discardMode |= DISCARD_ALPHA;
                renderdata.discardOpacity = *PBLURIGNOREA;
            }

            if (pWindow->m_ruleApplicator->nearestNeighbor().valueOrDefault())
                renderdata.useNearestNeighbor = true;

            renderdata.surfaceCounter  = 0;
            const auto PARENTFADEALPHA = renderdata.fadeAlpha;

            mw_popup_head(pWindow)->breadthfirst(
                [&tis, &ctx, &renderdata, PARENTFADEALPHA, &presentation](WP<Desktop::View::CPopup> popup, void* data) {
                    if (!popup || !popup->mapped() || !popup->resource())
                        return;

                    if (!popup->alphaNonZero())
                        return;

                    if (presentation.workspaceScene ? popup->inert() : !popup->acceptsInput())
                        return;

                    const auto     pos    = popup->coordsRelativeToParent();
                    const Vector2D oldPos = renderdata.pos;
                    renderdata.pos += pos;
                    renderdata.fadeAlpha = PARENTFADEALPHA * popup->alpha()[Desktop::View::POPUP_ALPHA_FADE]->value();

                    popup->wlSurface()->resource()->breadthfirst(
                        [&tis, &ctx, &renderdata](SP<CWLSurfaceResource> s, const Vector2D& offset, void* data) {
                            if (!s->m_current.texture)
                                return;

                            if (s->m_current.size.x < 1 || s->m_current.size.y < 1)
                                return;

                            renderdata.localPos    = offset;
                            renderdata.texture     = s->m_current.texture;
                            renderdata.surface     = s;
                            renderdata.mainSurface = false;
                            tis->addPassElement(ctx, makeUnique<CSurfacePassElement>(renderdata));
                            renderdata.surfaceCounter++;
                        },
                        data);

                    renderdata.pos = oldPos;
                },
                &renderdata);

            renderdata.fadeAlpha = PARENTFADEALPHA;
            renderdata.alpha     = 1.F;
        }

        if (decorate) {
            for (auto const& wd : MYLAR_WINDOW_DECORATIONS(pWindow)) {
                if (wd->getDecorationLayer() != DECORATION_LAYER_OVERLAY)
                    continue;

                wd->draw(ctx, pMonitor, fullAlpha, presentation);
            }
        }
    }

    Event::bus()->m_events.render.stage.emit({RENDER_POST_WINDOW, pMonitor, ctx});

    ctx.m_data.currentWindow.reset();
}

static SBoxExtents snapshot_extents(PHLWINDOW w) {
    TRACY_ZONE;
    if (!w)
        return {};

    const auto noRounding = std::ranges::any_of(hyprwindows, [w](const auto* hw) { return hw->w == w && hw->no_rounding; });
    if (!noRounding)
        return w->getFullWindowExtents();

    SBoxExtents snapshotExtents = {};
    for (const auto& decoration : MYLAR_WINDOW_DECORATIONS(w)) {
        if (decoration->getDisplayName() != "MylarBar")
            continue;

        const auto extents = decoration->getPositioningInfo().desiredExtents;
        snapshotExtents.topLeft.x = std::max(snapshotExtents.topLeft.x, extents.topLeft.x);
        snapshotExtents.topLeft.y = std::max(snapshotExtents.topLeft.y, extents.topLeft.y);
        snapshotExtents.bottomRight.x = std::max(snapshotExtents.bottomRight.x, extents.bottomRight.x);
        snapshotExtents.bottomRight.y = std::max(snapshotExtents.bottomRight.y, extents.bottomRight.y);
    }
    return snapshotExtents;
}

SBoxExtents screenshot_window_with_decos(SP<Render::IFramebuffer> buffer, PHLWINDOW w) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    if (!buffer || !pRenderWindow || !w)
        return {};
    const auto m = w->m_monitor.lock();
    if (!m || !m->m_output || m->m_pixelSize.x <= 0 || m->m_pixelSize.y <= 0)
        return {};
    CRegion fakeDamage{0, 0, INT16_MAX, INT16_MAX};

    // beginRender() does not emit render.preChecks, so the plugin would otherwise
    // lay out the decorations using whichever monitor was last rendered live. A
    // capture of a window on another monitor (or with a different scale) would
    // then place its titlebar outside the snapshot framebuffer.
    const auto previousRenderingMonitor = rendering_monitor;
    rendering_monitor = m;
    defer(rendering_monitor = previousRenderingMonitor);

    Render::GL::g_pHyprOpenGL->makeEGLCurrent();

    const auto snapshotExtents = snapshot_extents(w);
    const auto REALSIZE = w->size(Desktop::View::IGeometric::GEOMETRIC_CURRENT);
    buffer->alloc(
        m->pixelSize().x,
        m->pixelSize().y,
        //snapshotExtents.bottomRight.x - snapshotExtents.topLeft.x,
        //snapshotExtents.bottomRight.y - snapshotExtents.topLeft.y,
        //m->m_pixelSize.x + ex.topLeft.x + ex.bottomRight.x + REALSIZE.x, 
        //(ex.topLeft.x + ex.bottomRight.x + REALSIZE.x) * w->m_monitor->m_scale, 
        //m->m_pixelSize.y + ex.topLeft.y + ex.bottomRight.y + REALSIZE.y, 
        //(ex.topLeft.y + ex.bottomRight.y + REALSIZE.y) * w->m_monitor->m_scale, 
        DRM_FORMAT_ABGR8888);
    g_pHyprRenderer->beginRender(m, fakeDamage, Render::RENDER_MODE_FULL_FAKE, nullptr, buffer);

    g_pHyprRenderer->context().m_renderingSnapshot = true;
    glClearColor(0, 0, 0, 0);

    // auto fo = w->presentation().floatingOffset();
    auto before = w->m_hidden;
    w->m_hidden = false;

    // auto r = w->m_workspace->m_renderOffset->value();

    const auto REALPOS = w->position(Desktop::View::IGeometric::GEOMETRIC_CURRENT);
    const auto snapshotPosition = m->position() + snapshotExtents.topLeft;
    const auto decorationOffset = snapshotPosition - REALPOS;
    capturing_window_decos = true;
    defer(capturing_window_decos = false);
    deco_offset_x = static_cast<int>(std::round(decorationOffset.x));
    deco_offset_y = static_cast<int>(std::round(decorationOffset.y));

    const auto beforePinned = mw_pinned(w);

    mw_set_pinned(w, false);
    // auto before_animated = w->m_workspace->m_renderOffset->isBeingAnimated();
    // w->m_workspace->m_renderOffset->m_bIsBeingAnimated = true;

    // The shadow renderer computes extents from its cached box and the current
    // window position. Keep both in the same coordinate space across the capture.
    auto updateShadowBox = [&] {
        for (const auto& decoration : MYLAR_WINDOW_DECORATIONS(w)) {
            if (decoration->getDecorationType() == DECORATION_SHADOW)
                decoration->updateWindow(w);
        }
    };

    {
        // The framebuffer begins at the outer edge of the window snapshot. Move
        // the main surface inward by its top-left extents so shadows and all other
        // decorations begin at (0, 0), rather than being clipped there.
        AnimVarOverride positionOverride(*w->m_realPosition, snapshotPosition);

        mw_refresh_values(w);
        updateShadowBox();

        // The snapshot places the window at its resting position at the framebuffer
        // origin, and the titlebar is positioned from that same resting position via
        // the decoration offset. Live workspace/floating animation offsets would move
        // the window body away from its titlebar and out of the snapshot canvas.
        auto presentation                     = w->presentation().renderPresentation();
        presentation.workspaceOffset          = {};
        presentation.floatingOffset           = {};
        presentation.workspaceOffsetAnimating = false;

        // Live renders go through hook_RenderWindow, which zeroes rounding and
        // border size for snapped (no_rounding) windows. This snapshot calls
        // ourRenderWindow directly, so apply the same override here, otherwise
        // the titlebar/border/shadow keep their rounded corners.
        const bool noRounding = std::ranges::any_of(hyprwindows, [w](const auto* hw) { return hw->w == w && hw->no_rounding; });
        static auto PROUNDING = CConfigValue<Config::INTEGER>("decoration:rounding");
        static auto PBORD     = CConfigValue<Config::INTEGER>("general:border_size");
        const auto initialRounding   = *PROUNDING;
        const auto initialBorderSize = *PBORD;
        if (noRounding) {
            *PROUNDING.ptr() = 0;
            *PBORD.ptr()     = 0;
        }
        defer({
            if (noRounding) {
                *PROUNDING.ptr() = initialRounding;
                *PBORD.ptr()     = initialBorderSize;
            }
        });

        ourRenderWindow(g_pHyprRenderer->context(), w, m, presentation, Time::steadyNow(), true, Render::RENDER_PASS_ALL, false, true);

        // Shadow passes resolve their geometry when the render pass is submitted.
        // Complete it while the window is still positioned at the snapshot origin.
        g_pHyprRenderer->endRender();
    }

    updateShadowBox();
    mw_set_pinned(w, beforePinned);
    // w->m_workspace->m_renderOffset->m_bIsBeingAnimated = before_animated;

    // w->m_workspace->m_renderOffset->m_Value = r;
    deco_offset_x = 0;
    deco_offset_y = 0;
    mw_refresh_values(w);

    w->m_hidden = before;

    // w->presentation().setFloatingOffset(fo);

    g_pHyprRenderer->context().m_renderingSnapshot = false;

    return snapshotExtents;
}

void screenshot_window(HyprWindow *hw, PHLWINDOW w, bool include_decorations) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
//return;
    if (!pRenderWindow || !w.get())
        return;
    const auto m = w->m_monitor.lock();
    if (!m || !m->m_output || m->m_pixelSize.x <= 0 || m->m_pixelSize.y <= 0)
        return;
    if (include_decorations) {
        bool h = w->m_hidden;
        w->m_hidden = false;
        const auto snapshotExtents = screenshot_window_with_decos(hw->deco_fb, w);
        auto       snapshotBounds  = w->getWindowMainSurfaceBox();
        hw->captured_body = {snapshotExtents.topLeft.x, snapshotExtents.topLeft.y, snapshotBounds.w, snapshotBounds.h};
        snapshotBounds.addExtents(snapshotExtents);
        hw->w_deco_raw   = tobounds(snapshotBounds);
        hw->w_decos_size = {0, 0, snapshotBounds.w * m->m_scale, snapshotBounds.h * m->m_scale};
        auto tex = hw->deco_fb->getTexture();
        if (tex) {
            glActiveTexture(GL_TEXTURE0);
            tex->bind();
            glGenerateMipmap(GL_TEXTURE_2D);
            tex->unbind();
        }
        hw->deco_dirty = false;
        w->m_hidden = h;
        return;
    }
    // we need to "damage" the entire monitor
    // so that we render the entire window
    // this is temporary, doesnt mess with the actual damage
    CRegion fakeDamage{0, 0, INT16_MAX, INT16_MAX};
    Render::GL::g_pHyprOpenGL->makeEGLCurrent();
    // hw->fb = g_pHyprRenderer->createTexture();
    // hw->fb = g_pHyprRenderer->createFB();
    hw->fb->alloc(m->m_pixelSize.x, m->m_pixelSize.y, DRM_FORMAT_ABGR8888);
    g_pHyprRenderer->beginRender(m, fakeDamage, Render::RENDER_MODE_FULL_FAKE, nullptr, hw->fb);
    g_pHyprRenderer->context().m_renderingSnapshot = true;
    glClearColor(0, 0, 0, 0);
    auto const NOW = Time::steadyNow();
    const auto beforePinned = mw_pinned(w);
    mw_set_pinned(w, false);

    g_pHyprRenderer->renderWindow(g_pHyprRenderer->context(), w, m, w->presentation().renderPresentation(), NOW, false, Render::RENDER_PASS_MAIN, true, true);

    mw_set_pinned(w, beforePinned);
    //(*(tRenderWindow)pRenderWindow)(g_pHyprRenderer.get(), w, m, NOW, false, Render::RENDER_PASS_MAIN, true, true);
    g_pHyprRenderer->endRender();
    g_pHyprRenderer->context().m_renderingSnapshot = false;
    hw->w_size = Bounds(0, 0, (w->sizeAnimation()->value().x * m->m_scale), (w->sizeAnimation()->value().y * m->m_scale));
    hw->w_bounds_raw = Bounds(0, 0, (w->sizeAnimation()->value().x), (w->sizeAnimation()->value().y));
    auto tex = hw->fb->getTexture();
    if (tex) {
        glActiveTexture(GL_TEXTURE0);
        tex->bind();
        glGenerateMipmap(GL_TEXTURE_2D);
        tex->unbind();
    }
    hw->thumb_dirty = false;
}

void HyprIso::screenshot_all() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto w : Desktop::windowState()->windows()) {
        if (true) {
            for (auto hw : hyprwindows) {
                if (hw->w == w) {
                    if (!hw->fb)
                        hw->fb = g_pHyprRenderer->createFB();
                    screenshot_window(hw, w, false);
                }
            }
        }
    }
}

void HyprIso::screenshot(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id == id && hw->w) {
            if (!hw->fb)
                hw->fb = g_pHyprRenderer->createFB();
            screenshot_window(hw, hw->w, false);
            return;
        }
    }
}

bool HyprIso::has_thumbnail(int id) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id == id)
            return hw->fb && hw->fb->isAllocated() && hw->fb->getTexture();
    }
    return false;
}

bool HyprIso::is_thumb_dirty(int id) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id == id)
            return hw->thumb_dirty || !hw->fb || !hw->fb->isAllocated() || !hw->fb->getTexture();
    }
    return false;
}

void HyprIso::draw_workspace(int mon, int id, Bounds b, int rounding, float alpha) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hs : hyprspaces) {
        if (hs->id == id) {
            if (!hs->buffer->isAllocated())
                continue;
            //notify("draw space " + std::to_string(id));
            bool clip = hypriso->clip;
            Bounds clipbox = hypriso->clipbox;
            if (clip && !tocbox(clipbox).overlaps(tocbox(b))) {
                return;
            }
            AnyPass::AnyData anydata([b, hs, rounding, alpha, clip, clipbox](AnyPass* pass, Render::CRenderContext& ctx) {
    #ifdef TRACY_ENABLE
        ZoneScoped;
    #endif

                //notify("draw");
                auto roundingPower = 2.0f;
                auto cornermask = 0;
                auto tex = hs->buffer->getTexture();
                //notify(std::to_string(mw_workspace_raw_id(hs->w.lock())) + " " + std::to_string((unsigned long long) hs->buffer));

                auto box = tocbox(b);

                Render::GL::CHyprOpenGLImpl::STextureRenderData data;
                data.allowCustomUV = true;

                data.round = rounding;
                data.a = alpha;
                data.noAA = true;
                data.roundingPower = roundingPower;
                data.primarySurfaceUVTopLeft     = Vector2D(0, 0);
                data.primarySurfaceUVBottomRight = Vector2D(
                    std::min(1.0, 1.0),
                    std::min(1.0, 1.0)
                );
                set_rounding(cornermask);
                if (clip)
                    g_pHyprRenderer->context().m_data.clipBox = clip_box_for_current_pass(tocbox(clipbox));

                auto before = g_pHyprRenderer->context().m_data.useNearestNeighbor;
                g_pHyprRenderer->context().m_data.useNearestNeighbor = false;
                tex->minFilter = GL_LINEAR_MIPMAP_LINEAR;

                Render::GL::g_pHyprOpenGL->renderTexture(g_pHyprRenderer->context(), tex, box, data);
                g_pHyprRenderer->context().m_data.useNearestNeighbor = before;

                if (clip)
                    g_pHyprRenderer->context().m_data.clipBox = CBox();
                set_rounding(0);
            });
            set_anypass_cull_box(anydata, tocbox(b), clip, clipbox);
            Render::IHyprRenderer::addPassElement(g_pHyprRenderer->context(), makeUnique<AnyPass>(std::move(anydata)));
        }
    }
};

void HyprIso::draw_wallpaper(int mon, Bounds b, int rounding, float alpha) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hm : hyprmonitors) {
        if (hm->id != mon)
            continue;
        if (!hm->wallfb)
            continue;
        if (!hm->wallfb->getTexture())
            return;
        bool clip = hypriso->clip;
        Bounds clipbox = hypriso->clipbox;
        if (clip && !tocbox(clipbox).overlaps(tocbox(b))) {
            return;
        }
        AnyPass::AnyData anydata([hm, mon, b, rounding, alpha, clip, clipbox](AnyPass* pass, Render::CRenderContext& ctx) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
             //notify("draw");
            auto roundingPower = 2.0f;
            auto cornermask = 0;
            if (!hm->wallfb)
                return;
            auto tex = hm->wallfb->getTexture();
            if (!tex)
                return;
            auto box = tocbox(b);

            Render::GL::CHyprOpenGLImpl::STextureRenderData data;
            data.allowCustomUV = true;

            data.round = rounding;
            data.roundingPower = roundingPower;
            data.a = alpha;

            data.primarySurfaceUVTopLeft     = Vector2D(0, 0);
            data.primarySurfaceUVBottomRight = Vector2D(
                std::min(1.0, 1.0),
                std::min(1.0, 1.0)
            );
            set_rounding(cornermask);
            if (clip)
                g_pHyprRenderer->context().m_data.clipBox = clip_box_for_current_pass(tocbox(clipbox));
            Render::GL::g_pHyprOpenGL->renderTexture(g_pHyprRenderer->context(), tex, box, data);
            set_rounding(0);

            if (clip)
                g_pHyprRenderer->context().m_data.clipBox = tocbox(Bounds());
        });
        set_anypass_cull_box(anydata, tocbox(b), clip, clipbox);
        Render::IHyprRenderer::addPassElement(g_pHyprRenderer->context(), makeUnique<AnyPass>(std::move(anydata)));
    }
};

void HyprIso::screenshot_wallpaper(int mon) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
   for (auto hm : hyprmonitors) {
       if (hm->id == mon) {
           if (!hm->wallfb)
               hm->wallfb = g_pHyprRenderer->createFB();
           actual_screenshot_wallpaper(hm->wallfb, hm->m);
           hm->wall_size = Bounds(hm->m->m_position.x, hm->m->m_position.y, 
               hm->m->m_pixelSize.x, hm->m->m_pixelSize.y);
       }
   }
}

bool HyprIso::has_wallpaper_thumbnail(int mon) {
    TRACY_ZONE;
    for (auto hm : hyprmonitors) {
        if (hm->id == mon)
            return hm->wallfb && hm->wallfb->isAllocated() && hm->wallfb->getTexture();
    }
    return false;
}

void HyprIso::screenshot_space(int mon, int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    PHLWORKSPACEREF startedOn;
    for (auto hs : hyprspaces) {
        if (hs->id == hypriso->get_active_workspace_id(mon)) {
            startedOn = hs->w;
            break;
        }
    }
    if (!startedOn.lock())
        return;
    
    for (auto hs : hyprspaces) {
        if (hs->id == id) {
            if (!hs->buffer)
                hs->buffer = g_pHyprRenderer->createFB();

            screenshot_workspace(hs->buffer, startedOn.lock(), hs->w, hs->w->m_monitor.lock(), false);
            auto tex = hs->buffer->getTexture();
            glActiveTexture(GL_TEXTURE0);
            tex->bind();
            glGenerateMipmap(GL_TEXTURE_2D);
            break;
        }
    }
}

bool HyprIso::capturing_wallpaper() {
    return capturing_wallpaper_background;
}

bool HyprIso::capturing_decos() {
    return capturing_window_decos;
}

bool HyprIso::rendering_snapshot() {
    return capturing_workspace || g_pHyprRenderer->context().m_renderingSnapshot;
}

bool HyprIso::is_session_locked() {
    return g_pSessionLockManager && g_pSessionLockManager->isSessionLocked();
}

bool HyprIso::screenshot_deco(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id == id && hw->w) {
            if (!hw->deco_fb)
                hw->deco_fb = g_pHyprRenderer->createFB();
            screenshot_window(hw, hw->w, true);
            return hw->deco_fb->getTexture() != nullptr;
        }
    }
    return false;
}

bool HyprIso::has_deco_thumbnail(int id) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id == id)
            return hw->deco_fb && hw->deco_fb->isAllocated() && hw->deco_fb->getTexture();
    }
    return false;
}

bool HyprIso::is_deco_dirty(int id) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            if (hw->deco_dirty || !hw->deco_fb || !hw->deco_fb->isAllocated() || !hw->deco_fb->getTexture())
                return true;
            if (hw->w) {
                auto &pres = hw->w->presentation();
                if ((pres.m_borderDecoration && pres.m_borderDecoration->m_gradient.m_fadeProgress &&
                     pres.m_borderDecoration->m_gradient.m_fadeProgress->isBeingAnimated()) ||
                    (pres.m_shadowDecoration && pres.m_shadowDecoration->m_gradient.m_fadeProgress &&
                     pres.m_shadowDecoration->m_gradient.m_fadeProgress->isBeingAnimated()) ||
                    (pres.m_glowDecoration && pres.m_glowDecoration->m_gradient.m_fadeProgress &&
                     pres.m_glowDecoration->m_gradient.m_fadeProgress->isBeingAnimated()))
                    return true;
            }
            return false;
        }
    }
    return false;
}

bool HyprIso::has_min_thumbnail(int id) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id == id)
            return hw->min_fb && hw->min_fb->isAllocated() && hw->min_fb->getTexture();
    }
    return false;
}

bool HyprIso::is_min_dirty(int id) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            if (hw->min_dirty || !hw->min_fb || !hw->min_fb->isAllocated() || !hw->min_fb->getTexture())
                return true;
            if (hw->w) {
                auto &pres = hw->w->presentation();
                if ((pres.m_borderDecoration && pres.m_borderDecoration->m_gradient.m_fadeProgress &&
                     pres.m_borderDecoration->m_gradient.m_fadeProgress->isBeingAnimated()) ||
                    (pres.m_shadowDecoration && pres.m_shadowDecoration->m_gradient.m_fadeProgress &&
                     pres.m_shadowDecoration->m_gradient.m_fadeProgress->isBeingAnimated()) ||
                    (pres.m_glowDecoration && pres.m_glowDecoration->m_gradient.m_fadeProgress &&
                     pres.m_glowDecoration->m_gradient.m_fadeProgress->isBeingAnimated()))
                    return true;
            }
            return false;
        }
    }
    return false;
}

void HyprIso::settle_focus_decorations(int id) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id != id || !hw->w)
            continue;
        auto &pres = hw->w->presentation();
        if (pres.m_borderDecoration && pres.m_borderDecoration->m_gradient.m_fadeProgress)
            pres.m_borderDecoration->m_gradient.m_fadeProgress->setValueAndWarp(1.F);
        if (pres.m_shadowDecoration && pres.m_shadowDecoration->m_gradient.m_fadeProgress)
            pres.m_shadowDecoration->m_gradient.m_fadeProgress->setValueAndWarp(1.F);
        if (pres.m_glowDecoration && pres.m_glowDecoration->m_gradient.m_fadeProgress)
            pres.m_glowDecoration->m_gradient.m_fadeProgress->setValueAndWarp(1.F);
        break;
    }
}

Bounds HyprIso::deco_thumbnail_desktop_bounds(int id, const Bounds &fallback) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id != id || !hw->w)
            continue;
        const auto &body = hw->captured_body;
        if (body.w <= 0 || body.h <= 0)
            break;
        // Focus changes the shadow extents. Align the body inside this particular
        // capture with the live surface, even while a newer capture is pending.
        const auto live = hw->w->getWindowMainSurfaceBox();
        const double sx = live.w / body.w;
        const double sy = live.h / body.h;
        return {live.x - body.x * sx, live.y - body.y * sy,
                hw->w_deco_raw.w * sx, hw->w_deco_raw.h * sy};
    }
    return fallback;
}

Bounds HyprIso::thumbnail_size_deco(int id) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id != id || !hw->deco_fb || !hw->w)
            continue;

        const auto mainSurfaceBounds = tobounds(hw->w->getWindowMainSurfaceBox());
        return {
            mainSurfaceBounds.x - hw->w_deco_raw.x,
            mainSurfaceBounds.y - hw->w_deco_raw.y,
            hw->w_deco_raw.w,
            hw->w_deco_raw.h,
        };
    }
    return {800, 600, 800, 600};
}

Bounds HyprIso::thumbnail_size(int id) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            if (hw->w_bounds_raw.w > 1 && hw->w_bounds_raw.h > 1)
                return hw->w_bounds_raw;
            // The window has not produced a screenshot yet. Use its live
            // geometry so callers can still preserve the real aspect ratio
            // instead of falling back to a generic 16:9 box.
            if (hw->w) {
                const auto current = tobounds(hw->w->getWindowMainSurfaceBox());
                if (current.w > 1 && current.h > 1)
                    return current;
            }
            return hw->w_bounds_raw;
        }
    }
    return {800, 600, 800, 600};
}

// Will stretch the thumbnail if the aspect ratio passed in is different from thumbnail
void HyprIso::draw_thumbnail(int id, Bounds b, int rounding, float roundingPower, int cornermask, float alpha) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            if (hw->fb && hw->fb->isAllocated()) {
                bool clip = this->clip;
                Bounds clipbox = this->clipbox;
                AnyPass::AnyData anydata([id, b, hw, rounding, roundingPower, cornermask, alpha, clip, clipbox](AnyPass* pass, Render::CRenderContext& ctx) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif

                    auto tex = hw->fb->getTexture();
                    auto box = tocbox(b);
                    Render::GL::CHyprOpenGLImpl::STextureRenderData data;
                    data.allowCustomUV = true;
                    data.round = rounding;
                    data.roundingPower = roundingPower;
                    data.a = alpha;
                    data.primarySurfaceUVTopLeft     = Vector2D(0, 0);
                    data.primarySurfaceUVBottomRight = Vector2D(
                        std::min(hw->w_size.w / hw->fb->m_size.x, 1.0),
                        std::min(hw->w_size.h / hw->fb->m_size.y, 1.0)
                    );
                    if (clip)
                        g_pHyprRenderer->context().m_data.clipBox = clip_box_for_current_pass(tocbox(clipbox));
                    g_pHyprRenderer->context().m_data.useNearestNeighbor = false;
                    tex->minFilter = GL_LINEAR_MIPMAP_LINEAR;

                    set_rounding(cornermask);
                    Render::GL::g_pHyprOpenGL->renderTexture(g_pHyprRenderer->context(), tex, box, data);
                    set_rounding(0);

                    if (clip)
                        g_pHyprRenderer->context().m_data.clipBox = tocbox(Bounds());
                });
                set_anypass_cull_box(anydata, tocbox(b), clip, clipbox);
                Render::IHyprRenderer::addPassElement(g_pHyprRenderer->context(), makeUnique<AnyPass>(std::move(anydata)));
            }
        }
    }
}

void HyprIso::draw_deco_thumbnail(int id, Bounds b, int rounding, float roundingPower, int cornermask, float alpha) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            if (hw->deco_fb && hw->deco_fb->isAllocated()) {
                const bool clip = this->clip;
                const Bounds clipbox = this->clipbox;
                if (clip && !tocbox(clipbox).overlaps(tocbox(b)))
                    return;
                AnyPass::AnyData anydata([id, b, hw, rounding, roundingPower, cornermask, clip, clipbox, alpha](AnyPass* pass, Render::CRenderContext& ctx) {
                    if (!hw->deco_fb || !hw->deco_fb->isAllocated())
                        return;
                    auto tex = hw->deco_fb->getTexture();

                    // Snap the destination origin and the texture crop to the
                    // physical pixel grid. A fractional origin makes GL blend
                    // adjacent texels across the whole thumbnail, even at 1:1.
                    Bounds dest = b;
                    dest.x = std::round(dest.x);
                    dest.y = std::round(dest.y);

                    const double rawW = std::round(hw->w_decos_size.w);
                    const double rawH = std::round(hw->w_decos_size.h);
                    const double cropW = std::min(rawW, tex->m_size.x);
                    const double cropH = std::min(rawH, tex->m_size.y);

                    // If the window + decoration extents exceeded the monitor-sized
                    // snapshot framebuffer, only the top-left [0, crop] portion was
                    // captured. Shrink dest proportionally so the captured portion
                    // renders at 1:1 scale instead of stretching across the clipped area.
                    if (rawW > 0.0 && cropW < rawW)
                        dest.w *= cropW / rawW;
                    if (rawH > 0.0 && cropH < rawH)
                        dest.h *= cropH / rawH;

                    // At native size the crop and destination must be exactly
                    // equal, otherwise even a sub-pixel size mismatch turns
                    // into a full-image resample.
                    if (std::abs(cropW - dest.w) <= 1.0)
                        dest.w = cropW;
                    if (std::abs(cropH - dest.h) <= 1.0)
                        dest.h = cropH;

                    tex->minFilter = GL_LINEAR_MIPMAP_LINEAR;
                    if (std::abs(cropW - dest.w) <= 1.0 && std::abs(cropH - dest.h) <= 1.0)
                        tex->minFilter = GL_NEAREST;
                    
                    auto box = tocbox(dest);
                    Render::GL::CHyprOpenGLImpl::STextureRenderData data;
                    data.a = alpha;
                    data.round = rounding;
                    data.roundingPower = roundingPower;
                    
                    data.allowCustomUV = true;
                    data.primarySurfaceUVTopLeft     = Vector2D(0, 0);
                    data.primarySurfaceUVBottomRight = Vector2D(
                        std::clamp(cropW / tex->m_size.x, 0.0, 1.0),
                        std::clamp(cropH / tex->m_size.y, 0.0, 1.0)
                    );
                    
                    set_rounding(cornermask);
                    const auto previousClip = g_pHyprRenderer->context().m_data.clipBox;
                    if (clip)
                        g_pHyprRenderer->context().m_data.clipBox = clip_box_for_current_pass(tocbox(clipbox));
                    Render::GL::g_pHyprOpenGL->renderTexture(g_pHyprRenderer->context(), tex, box, data);
                    if (clip)
                        g_pHyprRenderer->context().m_data.clipBox = previousClip;
                    set_rounding(0);
                });
                set_anypass_cull_box(anydata, tocbox(b), clip, clipbox);
                Render::IHyprRenderer::addPassElement(g_pHyprRenderer->context(), makeUnique<AnyPass>(std::move(anydata)));
            }
        }
    }
}

Bounds lerp(Bounds start, Bounds end, float scalar) {
    TRACY_ZONE;
    return {
        start.x + (end.x - start.x) * scalar,
        start.y + (end.y - start.y) * scalar,
        start.w + (end.w - start.w) * scalar,
        start.h + (end.h - start.h) * scalar
    };
    return end; 
}

double easeIn(double x) {
    return x * x;
}

double easeInExpo(double x) {
    return x == 1.0 ? 1.0 : 1.0 - std::pow(2, -10 * x);
}

static double lamp_smoothstep(double value) {
    value = std::clamp(value, 0.0, 1.0);
    return value * value * (3.0 - 2.0 * value);
}

static void draw_magic_lamp(SP<Render::ITexture> texture, const Bounds& source, const Bounds& target, float progress) {
    TRACY_ZONE;
    auto& renderData = g_pHyprRenderer->context().m_data;
    if (renderData.damage.empty() || progress >= 1.0f)
        return;

    const double pull = std::clamp<double>(progress, 0.0, 1.0);

    // 0.56.x has no mesh render entry point. Approximate the lamp with a
    // straight interpolation between the source and target rectangles.
    const Bounds current = {
        std::lerp(source.x, target.x, pull),
        std::lerp(source.y, target.y, pull),
        std::lerp(source.w, target.w, pull),
        std::lerp(source.h, target.h, pull),
    };

    Render::GL::CHyprOpenGLImpl::STextureRenderData data;
    data.damage = &renderData.damage;
    data.allowCustomUV = true;
    // The snapshot framebuffer spans the whole monitor, but the window is
    // rendered at its top-left corner (see screenshot_window_with_decos).
    // Sample only that crop so the preview starts at the window's real size
    // instead of squeezing the whole monitor snapshot into it.
    const auto texSize = texture->m_size;
    if (texSize.x > 0 && texSize.y > 0) {
        data.primarySurfaceUVTopLeft = Vector2D(0.0, 0.0);
        data.primarySurfaceUVBottomRight = Vector2D(
            std::clamp(source.w / texSize.x, 0.0, 1.0),
            std::clamp(source.h / texSize.y, 0.0, 1.0));
    }
    // Keep the window solid while it bends; fade only the final tail.
    data.a = sc<float>(1.0 - lamp_smoothstep((progress - 0.90) / 0.10));
    texture->minFilter = GL_LINEAR_MIPMAP_LINEAR;
    Render::GL::g_pHyprOpenGL->renderTexture(g_pHyprRenderer->context(), texture, tocbox(current), data);
}

void HyprIso::draw_raw_min_thumbnail(int id, Bounds b, float scalar) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    if (!std::isfinite(scalar) || b.w <= 0 || b.h <= 0)
        return;

    for (auto hw : hyprwindows) {
        if (hw->id != id)
            continue;
        if (!hw->w || !hw->animate_to_dock || !hw->min_fb || !hw->min_fb->isAllocated())
            return;

        // Hidden windows minimize as scalar increases; visible windows (also
        // used by show-desktop) restore as it increases. Clamp spring overshoot.
        const float progress = std::clamp(hw->w->m_hidden ? scalar : 1.0f - scalar, 0.0f, 1.0f);
        if (progress >= 1.0f)
            return;

        auto texture = hw->min_fb->getTexture();
        if (!texture || !texture->ok() || texture->m_size.x <= 0 || texture->m_size.y <= 0)
            return;

        // The snapshot occupies only the top-left portion of a monitor-sized
        // framebuffer. Preserve that UV crop, including window decorations.
        Bounds source = hw->w_min_size;
        source.w = std::min(source.w, texture->m_size.x);
        source.h = std::min(source.h, texture->m_size.y);
        if (source.w <= 0 || source.h <= 0)
            return;

        // Hyprland rounds window geometry to whole physical pixels when it
        // renders the snapshot (ElementRenderer: windowBox.scale(scale).round()),
        // but w_min_size comes from continuous logical geometry. Drawing with
        // those fractional values makes GL_LINEAR sample between texels, which
        // blurs the whole thumbnail even at 1:1. Snap the source rectangle to
        // the physical pixel grid so the native-size draw is an exact copy.
        source.x = std::round(source.x);
        source.y = std::round(source.y);
        source.w = std::min(std::round(source.w), texture->m_size.x);
        source.h = std::min(std::round(source.h), texture->m_size.y);
        if (source.w <= 0 || source.h <= 0)
            return;

        const double fit = std::min(b.w / source.w, b.h / source.h);
        const Bounds target = {
            b.x + (b.w - source.w * fit) / 2.0,
            b.y + (b.h - source.h * fit) / 2.0,
            source.w * fit,
            source.h * fit,
        };

        // Retain the texture, not the raw window wrapper, until the pass runs.
        AnyPass::AnyData anydata([texture, source, target, progress](AnyPass*, Render::CRenderContext&) {
            draw_magic_lamp(texture, source, target, progress);
        });
        Render::IHyprRenderer::addPassElement(g_pHyprRenderer->context(), makeUnique<AnyPass>(std::move(anydata)));
        return;
    }
}

void HyprIso::draw_raw_deco_thumbnail(int id, Bounds b, int rounding, float roundingPower, int cornermask) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            if (hw->deco_fb && hw->deco_fb->isAllocated()) {
                AnyPass::AnyData anydata([id, b, hw, rounding, roundingPower, cornermask](AnyPass* pass, Render::CRenderContext& ctx) {
                    auto tex = hw->deco_fb->getTexture();
                    tex->minFilter = GL_LINEAR_MIPMAP_LINEAR;

                    auto s = hw->w->m_monitor->m_scale;

                    auto off = Vector2D(0, 0);
                    if (hypriso->has_decorations(hw->id)) {
                        off.y += titlebar_h;
                    }
                    static auto PBORDERSIZE = CConfigValue<Config::INTEGER>("general:border_size");
                    static auto PSHADOWSIZE = CConfigValue<Config::INTEGER>("decoration:shadow:range");
                    static auto PSHADOWS = CConfigValue<Config::INTEGER>("decoration:shadow:enabled");
                    float shadow_range = *PSHADOWS ? *PSHADOWSIZE : 0;
                    float border_size = *PBORDERSIZE;
                    off.x += border_size + shadow_range;
                    off.y += border_size + shadow_range;
 
                    //Bounds bounds = {0.0f, 0.0f, sss.w + ex.topLeft.x + ex.bottomRight.x, sss.h + ex.bottomRight.y + ex.topLeft.y};
                    Bounds bounds = {b.x - off.x, b.y - off.y, tex->m_size.x * (1.0 / s), tex->m_size.y * (1.0 / s)};
                    bounds.scale(s);
                   
                    Render::GL::CHyprOpenGLImpl::STextureRenderData data;
                    data.allowCustomUV = true;
                    data.round = rounding;
                    data.roundingPower = roundingPower;
                    //g_pHyprOpenGL->context().m_data.primarySurfaceUVTopLeft     = Vector2D(0, 0);
                    //g_pHyprOpenGL->context().m_data.primarySurfaceUVBottomRight = Vector2D(
                        //std::min(hw->w_decos_size.w / hw->deco_fb->m_size.x, 1.0),
                        //std::min(hw->w_decos_size.h / hw->deco_fb->m_size.y, 1.0)
                    //);
                    set_rounding(cornermask);
                    Render::GL::g_pHyprOpenGL->renderTexture(g_pHyprRenderer->context(), tex, tocbox(bounds), data);
                    set_rounding(0);
                });
                Render::IHyprRenderer::addPassElement(g_pHyprRenderer->context(), makeUnique<AnyPass>(std::move(anydata)));
            }
        }
    }
}


void HyprIso::set_zoom_factor(float amount, bool instant) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    static auto PZOOMFACTOR = CConfigValue<Config::FLOAT>("cursor:zoom_factor");
    *(PZOOMFACTOR.ptr()) = amount;
    for (auto const& m : State::monitorState()->monitors()) {
        if (instant)
            m->m_cursorZoom->setValueAndWarp(amount);
        else
            *(m->m_cursorZoom) = amount;

        g_pHyprRenderer->damageMonitor(m);
        if (m->m_activeWorkspace)
            m->m_activeWorkspace->space()->recalculate();
    }
    if (zoom_active != (amount > 1.f)) {
        zoom_active = amount > 1.f;
        sync_input_takeover(!zoom_active && input_takeover_owners.empty());
    }
}

int HyprIso::parent(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            if (auto w = mw_parent(hw->w)) {
                for (auto hw : hyprwindows) {
                    if (hw->w == w) {
                        return hw->id;
                    }
                }
            }            
        }
    }
    return -1;
}

void HyprIso::show_desktop() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        hypriso->set_hidden(hw->id, hw->was_hidden);
    }
    for (auto r : hyprmonitors) {
        hypriso->damage_entire(r->id);
    }
}

void HyprIso::restore_focus_after_show_desktop() {
    TRACY_ZONE;
    if (whitelist_on || !g_pSeatManager || g_pSeatManager->m_seatGrab || !MYLAR_EXCLUSIVE_LSES.empty())
        return;
    if (g_pSessionLockManager && g_pSessionLockManager->isSessionLocked())
        return;
    if (!g_pSeatManager->m_state.keyboardFocus) {
        if (auto w = Desktop::focusState()->window()) {
            if (Desktop::View::validMapped(w) && !w->isHidden() && !win_disabled(w) &&
                w->m_workspace && w->m_workspace->isVisibleNotCovered()) {
                Desktop::focusState()->fullWindowFocus(w, Desktop::FOCUS_REASON_DESKTOP_STATE_CHANGE);
            }
        }
    }
    simulateMouseMovement();
}

void HyprIso::hide_desktop() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        hw->was_hidden = hw->is_hidden;
        hypriso->set_hidden(hw->id, true);
    }
    for (auto r : hyprmonitors) {
        hypriso->damage_entire(r->id);
    }
}

void HyprIso::move_to_workspace(int workspace, bool follow) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    // Desktop::focusState()->monitor()->changeWorkspace(std::to_string(workspace));
    // g_pKeybindManager->changeworkspace(std::to_string(workspace));
    const auto destination = mw_find_workspace_by_raw_id(workspace);

    if (!destination && workspace <= 0)
        return;

    if (destination)
        Config::Actions::changeWorkspace(destination);
    else
        Config::Actions::changeWorkspace(std::to_string(workspace));
}

void HyprIso::move_to_workspace_id(int workspace) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto s : hyprspaces) {
        if (s->id == workspace && s->w) {
            Config::Actions::changeWorkspace(s->w.lock());
            return;
        }
    }
}

void HyprIso::finish_workspace_animations() {
    TRACY_ZONE;
    for (auto s : hyprspaces) {
        const auto workspace = s->w.lock();
        if (!workspace)
            continue;
        if (workspace->m_renderOffset->isBeingAnimated())
            workspace->m_renderOffset->warp();
        if (workspace->m_alpha->isBeingAnimated())
            workspace->m_alpha->warp();
    }
}

int HyprIso::space_id_to_raw(int space_id) {
    TRACY_ZONE;
    for (auto s : hyprspaces) {
        if (s->id == space_id && s->w) {
            return mw_workspace_raw_id(s->w.lock());
        }
    }
    return -1;
}

int HyprIso::space_raw_to_id(int space_raw) {
    TRACY_ZONE;
    for (auto s : hyprspaces) {
        if (s->w && mw_workspace_raw_id(s->w.lock()) == space_raw) {
            return s->id;
        }
    }
    return -1;
}

void HyprIso::move_to_workspace(int id, int workspace, bool follow) {
#ifdef FORK_WARN
    static_assert(false, "[Function Body] Make sure our `CSurfacePassElement::getTexBox()` and Hyprland's are synced!");
#endif
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    PHLWINDOW PWINDOW;
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            PWINDOW = hw->w;
            break;
        }
    }

    if (!PWINDOW || !PWINDOW->m_workspace)
        return;

    // Negative native IDs identify named/special workspaces. Passing their
    // numeric spelling to the dispatcher would interpret them as relative moves.
    const auto destination = mw_find_workspace_by_raw_id(workspace);

    if (!destination && workspace <= 0)
        return;

    if (destination)
        Config::Actions::moveToWorkspace(destination, !follow, PWINDOW);
    else
        Config::Actions::moveToWorkspace(std::to_string(workspace), !follow, PWINDOW);
}

void HyprIso::reload() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    // const char* home = std::getenv("HOME");
    // if (home) {
    //     std::filesystem::path filepath = std::filesystem::path(home) / conf_path();
    //     change_root_config_path(filepath, false);
    // }
    hypriso->generate_mylar_hyprland_config();

    Config::mgr()->reload();
    for (auto w : Desktop::windowState()->windows())
        mw_refresh_values(w);

    
    Render::GL::g_pHyprOpenGL->initShaders();
    invalidate_corner_mask_loc_cache();
}

void HyprIso::add_float_rule() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    return;
    // g_pConfigManager->handleWindowrule("windowrule", "fmatch:class:.*, float on");
}

void HyprIso::overwrite_defaults() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    // Both options are Bool: writing them through a FLOAT/INTEGER ptr() overflows the heap value
    *(CConfigValue<Config::BOOL>("cursor:zoom_rigid").ptr()) = false;
    *(CConfigValue<Config::BOOL>("cursor:zoom_disable_aa").ptr()) = true;
    //g_pConfigManager->handleWindowRule("windowrulev2", "float, class:.*");
}

Bounds HyprIso::floating_offset(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            return {mw_floating_offset(hw->w).x, mw_floating_offset(hw->w).y, 0, 0};
        }
    }

    return {};
}

Bounds HyprIso::workspace_offset_space_id(int space) {
    TRACY_ZONE;
    for (auto hs : hyprspaces) {
        if (hs->id == space) {
            auto off = hs->w->m_renderOffset->value();
            return {off.x, off.y, 0, 0};
        }
    }
    return {};
}

Bounds HyprIso::workspace_offset(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw : hyprwindows) {
        if (hw->id == id) {
            if (hw->w->m_workspace) {
                if (!mw_pinned(hw->w)) {
                    auto off = hw->w->m_workspace->m_renderOffset->value();
                    return {off.x, off.y, 0, 0};
                }
            }
        }
    }
    return {};
}

int HyprIso::active_window() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto focused = Desktop::focusState()->window();
    if (!focused)
        return -1;
    return get_wid(focused);
}

bool HyprIso::has_focus(int client) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw: hyprwindows) {
        if (hw->id == client) {
            return hw->w == Desktop::focusState()->window();
        }
    }
    return false;
}

bool HyprIso::is_cursor_showing() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    if (!g_pHyprRenderer)
        return false;
    if (!g_pHyprRenderer->shouldRenderCursor())
        return false;
    if (g_pInputManager && g_pInputManager->pointerConstraints().locked())
        return false;
    return true;
}

bool HyprIso::has_top_or_overlay_layer_at_cursor() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    if (!g_pInputManager)
        return false;
    const auto pos = g_pInputManager->getMouseCoordsInternal();
    const auto mon = State::monitorState()->query().vec(pos).run();
    if (!mon)
        return false;

    Vector2D surfaceCoords;
    PHLLS    layerFound;
    if (Desktop::viewState()->hitTest().layerPopupSurfaceAt(pos, mon, &surfaceCoords, &layerFound))
        return true;
    if (Desktop::viewState()->hitTest().layerSurfaceAt(pos, &mon->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY], &surfaceCoords, &layerFound))
        return true;
    if (Desktop::viewState()->hitTest().layerSurfaceAt(pos, &mon->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_TOP], &surfaceCoords, &layerFound))
        return true;
    return false;
}

/*
PHLWINDOW vectorToWindowUnified(const Vector2D& pos, uint8_t properties, PHLWINDOW pIgnoreWindow) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    const auto  PMONITOR          = g_pCompositor->getMonitorFromVector(pos);
    static auto PRESIZEONBORDER   = CConfigValue<Hyprlang::INT>("general:resize_on_border");
    static auto PBORDERSIZE       = CConfigValue<Hyprlang::INT>("general:border_size");
    static auto PBORDERGRABEXTEND = CConfigValue<Hyprlang::INT>("general:extend_border_grab_area");
    static auto PSPECIALFALLTHRU  = CConfigValue<Hyprlang::INT>("input:special_fallthrough");
    const auto  BORDER_GRAB_AREA  = *PRESIZEONBORDER ? *PBORDERSIZE + *PBORDERGRABEXTEND : 0;
    const bool  ONLY_PRIORITY     = properties & FOCUS_PRIORITY;

    // pinned windows on top of floating regardless
    if (properties & ALLOW_FLOATING) {
        for (auto const& w : Desktop::windowState()->windows() | std::views::reverse) {
            if (ONLY_PRIORITY && !w->priorityFocus())
                continue;

            if (w->m_isFloating && w->m_isMapped && !w->isHidden() && !w->m_X11ShouldntFocus && w->m_pinned && !w->m_ruleApplicator->noFocus().valueOrDefault() && w != pIgnoreWindow) {
                const auto BB  = w->getWindowBoxUnified(properties);
                CBox       box = BB.copy().expand(!w->isX11OverrideRedirect() ? BORDER_GRAB_AREA : 0);
                if (box.containsPoint(g_pPointerManager->position()))
                    return w;

                if (!w->m_isX11) {
                    if (w->hasPopupAt(pos))
                        return w;
                }
            }
        }
    }

    auto windowForWorkspace = [&](bool special) -> PHLWINDOW {
        auto floating = [&](bool aboveFullscreen) -> PHLWINDOW {
            for (auto const& w : Desktop::windowState()->windows() | std::views::reverse) {

                if (special && !w->onSpecialWorkspace()) // because special floating may creep up into regular
                    continue;

                if (!w->m_workspace)
                    continue;

                if (ONLY_PRIORITY && !w->priorityFocus())
                    continue;

                const auto PWINDOWMONITOR = w->m_monitor.lock();

                // to avoid focusing windows behind special workspaces from other monitors
                if (!*PSPECIALFALLTHRU && PWINDOWMONITOR && PWINDOWMONITOR->m_activeSpecialWorkspace && w->m_workspace != PWINDOWMONITOR->m_activeSpecialWorkspace) {
                    const auto BB = w->getWindowBoxUnified(properties);
                    if (BB.x >= PWINDOWMONITOR->m_position.x && BB.y >= PWINDOWMONITOR->m_position.y &&
                        BB.x + BB.width <= PWINDOWMONITOR->m_position.x + PWINDOWMONITOR->m_size.x && BB.y + BB.height <= PWINDOWMONITOR->m_position.y + PWINDOWMONITOR->m_size.y)
                        continue;
                }

                if (w->m_isMapped && w->m_workspace->visible() && !w->isHidden() && !w->m_ruleApplicator->noFocus().valueOrDefault() &&
+                    w != pIgnoreWindow) {
                    // OR windows should add focus to parent
                    if (w->m_X11ShouldntFocus && !w->isX11OverrideRedirect())
                        continue;

                    const auto BB  = w->getWindowBoxUnified(properties);
                    CBox       box = BB.copy().expand(!w->isX11OverrideRedirect() ? BORDER_GRAB_AREA : 0);
                    if (box.containsPoint(g_pPointerManager->position())) {

                        if (w->m_isX11 && w->isX11OverrideRedirect() && !w->m_xwaylandSurface->wantsFocus()) {
                            // Override Redirect
                            return g_pCompositor->m_lastWindow.lock(); // we kinda trick everything here.
                            // TODO: this is wrong, we should focus the parent, but idk how to get it considering it's nullptr in most cases.
                        }

                        return w;
                    }

                    if (!w->m_isX11) {
                        if (w->hasPopupAt(pos))
                            return w;
                    }
                }
            }

            return nullptr;
        };

        if (properties & ALLOW_FLOATING) {
            // first loop over floating cuz they're above, m_lWindows should be sorted bottom->top, for tiled it doesn't matter.
            auto found = floating(true);
            if (found)
                return found;
        }

        if (properties & FLOATING_ONLY) {
            //return floating(false);
            return nullptr;
        }

        const WORKSPACEID WSPID      = special ? PMONITOR->activeSpecialWorkspaceID() : PMONITOR->activeWorkspaceID();
        const auto        PWORKSPACE = g_pCompositor->getWorkspaceByID(WSPID);

        if (PWORKSPACE->m_hasFullscreenWindow && !(properties & SKIP_FULLSCREEN_PRIORITY) && !ONLY_PRIORITY)
            return PWORKSPACE->getFullscreenWindow();

        auto found = floating(false);
        if (found)
            return found;

        // for windows, we need to check their extensions too, first.
        for (auto const& w : Desktop::windowState()->windows()) {
            if (ONLY_PRIORITY && !w->priorityFocus())
                continue;

            if (special != w->onSpecialWorkspace())
                continue;

            if (!w->m_workspace)
                continue;

            if (!w->m_isX11 && !w->m_isFloating && w->m_isMapped && w->workspaceID() == WSPID && !w->isHidden() && !w->m_X11ShouldntFocus &&
                !w->m_windowData->noFocus().valueOrDefault() && w != pIgnoreWindow) {
                if (w->hasPopupAt(pos))
                    return w;
            }
        }

        for (auto const& w : Desktop::windowState()->windows()) {
            if (ONLY_PRIORITY && !w->priorityFocus())
                continue;

            if (special != w->onSpecialWorkspace())
                continue;

            if (!w->m_workspace)
                continue;

            if (!w->m_isFloating && w->m_isMapped && w->workspaceID() == WSPID && !w->isHidden() && !w->m_X11ShouldntFocus && !w->m_windowData().noFocus.valueOrDefault() &&
                w != pIgnoreWindow) {
                CBox box = (properties & USE_PROP_TILED) ? w->getWindowBoxUnified(properties) : CBox{w->m_position, w->m_size};
                if (box.containsPoint(pos))
                    return w;
            }
        }

        return nullptr;
    };

    // special workspace
    if (PMONITOR->m_activeSpecialWorkspace && !*PSPECIALFALLTHRU)
        return windowForWorkspace(true);

    if (PMONITOR->m_activeSpecialWorkspace) {
        const auto PWINDOW = windowForWorkspace(true);

        if (PWINDOW)
            return PWINDOW;
    }

    return windowForWorkspace(false);
}

void mouseMoveUnified(uint32_t time, bool refocus, bool mouse, std::optional<Vector2D> overridePos) {
    assert(false && "Update to latest version 52");
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    g_pInputManager->m_lastInputMouse = mouse;

    if (!g_pCompositor->m_readyToProcess || g_pCompositor->m_isShuttingDown || g_pCompositor->m_unsafeState)
        return;

    Vector2D const mouseCoords        = overridePos.value_or(g_pInputManager->getMouseCoordsInternal());
    auto const     MOUSECOORDSFLOORED = mouseCoords.floor();

    if (MOUSECOORDSFLOORED == g_pInputManager->m_lastCursorPosFloored && !refocus)
        return;

    static auto PFOLLOWMOUSE          = CConfigValue<Hyprlang::INT>("input:follow_mouse");
    static auto PFOLLOWMOUSETHRESHOLD = CConfigValue<Hyprlang::FLOAT>("input:follow_mouse_threshold");
    static auto PMOUSEREFOCUS         = CConfigValue<Hyprlang::INT>("input:mouse_refocus");
    static auto PFOLLOWONDND          = CConfigValue<Hyprlang::INT>("misc:always_follow_on_dnd");
    static auto PFLOATBEHAVIOR        = CConfigValue<Hyprlang::INT>("input:float_switch_override_focus");
    static auto PMOUSEFOCUSMON        = CConfigValue<Hyprlang::INT>("misc:mouse_move_focuses_monitor");
    static auto PRESIZEONBORDER       = CConfigValue<Hyprlang::INT>("general:resize_on_border");
    static auto PRESIZECURSORICON     = CConfigValue<Hyprlang::INT>("general:hover_icon_on_border");

//CWLDataDeviceProtocol

    const auto  FOLLOWMOUSE = *PFOLLOWONDND && PROTO::data->dndActive() ? 1 : *PFOLLOWMOUSE;

    if (FOLLOWMOUSE == 1 && g_pInputManager->m_lastCursorMovement.getSeconds() < 0.5)
        g_pInputManager->m_mousePosDelta += MOUSECOORDSFLOORED.distance(g_pInputManager->m_lastCursorPosFloored);
    else
        g_pInputManager->m_mousePosDelta = 0;

    g_pInputManager->m_foundSurfaceToFocus.reset();
    g_pInputManager->m_foundLSToFocus.reset();
    g_pInputManager->m_foundWindowToFocus.reset();
    SP<CWLSurfaceResource> foundSurface;
    Vector2D               surfaceCoords;
    Vector2D               surfacePos = Vector2D(-1337, -1337);
    PHLWINDOW              pFoundWindow;
    PHLLS                  pFoundLayerSurface;

    EMIT_HOOK_EVENT_CANCELLABLE("mouseMove", MOUSECOORDSFLOORED);

    g_pInputManager->m_lastCursorPosFloored = MOUSECOORDSFLOORED;

    const auto PMONITOR = g_pInputManager->isLocked() && g_pCompositor->m_lastMonitor ? g_pCompositor->m_lastMonitor.lock() : State::monitorState()->query().vec(g_pInputManager->getMouseCoordsInternal()).run();

    // this can happen if there are no displays hooked up to Hyprland
    if (PMONITOR == nullptr)
        return;

    if (PMONITOR->m_cursorZoom->value() != 1.f)
        g_pHyprRenderer->damageMonitor(PMONITOR);

    bool skipFrameSchedule = PMONITOR->shouldSkipScheduleFrameOnMouseEvent();

    if (!PMONITOR->m_solitaryClient.lock() && g_pHyprRenderer->shouldRenderCursor() && g_pPointerManager->softwareLockedFor(PMONITOR->m_self.lock()) && !skipFrameSchedule)
        g_pCompositor->scheduleFrameForMonitor(PMONITOR, Aquamarine::IOutput::AQ_SCHEDULE_CURSOR_MOVE);

    // constraints
    if (!g_pSeatManager->m_mouse.expired() && g_pInputManager->isConstrained()) {
        const auto SURF       = CWLSurface::fromResource(g_pCompositor->m_lastFocus.lock());
        const auto CONSTRAINT = SURF ? SURF->constraint() : nullptr;

        if (CONSTRAINT) {
            if (CONSTRAINT->isLocked()) {
                const auto HINT = CONSTRAINT->logicPositionHint();
                g_pCompositor->warpCursorTo(HINT, true);
            } else {
                const auto RG           = CONSTRAINT->logicConstraintRegion();
                const auto CLOSEST      = RG.closestPoint(mouseCoords);
                const auto BOX          = SURF->getSurfaceBoxGlobal();
                const auto CLOSESTLOCAL = (CLOSEST - (BOX.has_value() ? BOX->pos() : Vector2D{})) * (SURF->getWindow() ? SURF->getWindow()->m_X11SurfaceScaledBy : 1.0);

                g_pCompositor->warpCursorTo(CLOSEST, true);
                g_pSeatManager->sendPointerMotion(time, CLOSESTLOCAL);
                PROTO::relativePointer->sendRelativeMotion(sc<uint64_t>(time) * 1000, {}, {});
            }

            return;

        } else
            Debug::log(ERR, "BUG THIS: Null SURF/CONSTRAINT in mouse refocus. Ignoring constraints. {:x} {:x}", rc<uintptr_t>(SURF.get()), rc<uintptr_t>(CONSTRAINT.get()));
    }

    if (PMONITOR != g_pCompositor->m_lastMonitor && (*PMOUSEFOCUSMON || refocus) && g_pInputManager->m_forcedFocus.expired())
        g_pCompositor->setActiveMonitor(PMONITOR);

    // check for windows that have focus priority like our permission popups
    pFoundWindow = g_pCompositor->vectorToWindowUnified(mouseCoords, FOCUS_PRIORITY);
    if (pFoundWindow)
        foundSurface = g_pCompositor->vectorWindowToSurface(mouseCoords, pFoundWindow, surfaceCoords);

    if (!foundSurface && g_pSessionLockManager->isSessionLocked()) {

        // set keyboard focus on session lock surface regardless of layers
        const auto PSESSIONLOCKSURFACE = g_pSessionLockManager->getSessionLockSurfaceForMonitor(PMONITOR->m_id);
        const auto foundLockSurface    = PSESSIONLOCKSURFACE ? PSESSIONLOCKSURFACE->surface->surface() : nullptr;

        g_pCompositor->focusSurface(foundLockSurface);

        // search for interactable abovelock surfaces for pointer focus, or use session lock surface if not found
        for (auto& lsl : PMONITOR->m_layerSurfaceLayers | std::views::reverse) {
            foundSurface = g_pCompositor->vectorToLayerSurface(mouseCoords, &lsl, &surfaceCoords, &pFoundLayerSurface, true);

            if (foundSurface)
                break;
        }

        if (!foundSurface) {
            surfaceCoords = mouseCoords - PMONITOR->m_position;
            foundSurface  = foundLockSurface;
        }

        if (refocus) {
            g_pInputManager->m_foundLSToFocus      = pFoundLayerSurface;
            g_pInputManager->m_foundWindowToFocus  = pFoundWindow;
            g_pInputManager->m_foundSurfaceToFocus = foundSurface;
        }

        g_pSeatManager->setPointerFocus(foundSurface, surfaceCoords);
        g_pSeatManager->sendPointerMotion(time, surfaceCoords);

        return;
    }

    PHLWINDOW forcedFocus = g_pInputManager->m_forcedFocus.lock();

    if (!forcedFocus)
        forcedFocus = g_pCompositor->getForceFocus();

    if (forcedFocus && !foundSurface) {
        pFoundWindow = forcedFocus;
        surfacePos   = pFoundWindow->positionAnimation()->value();
        foundSurface = pFoundWindow->m_wlSurface->resource();
    }

    // if we are holding a pointer button,
    // and we're not dnd-ing, don't refocus. Keep focus on last surface.
    if (!PROTO::data->dndActive() && !g_pInputManager->m_currentlyHeldButtons.empty() && g_pCompositor->m_lastFocus && g_pCompositor->m_lastFocus->m_mapped &&
        g_pSeatManager->m_state.pointerFocus && !g_pInputManager->m_hardInput) {
        foundSurface = g_pSeatManager->m_state.pointerFocus.lock();

        // IME popups aren't desktop-like elements
        // TODO: make them.
        CInputPopup* foundPopup = g_pInputManager->m_relay.popupFromSurface(foundSurface);
        if (foundPopup) {
            surfacePos             = foundPopup->globalBox().pos();
            g_pInputManager->m_focusHeldByButtons   = true;
            g_pInputManager->m_refocusHeldByButtons = refocus;
        } else {
            auto HLSurface = CWLSurface::fromResource(foundSurface);

            if (HLSurface) {
                const auto BOX = HLSurface->getSurfaceBoxGlobal();

                if (BOX) {
                    const auto PWINDOW = HLSurface->getWindow();
                    surfacePos         = BOX->pos();
                    pFoundLayerSurface = HLSurface->getLayer();
                    if (!pFoundLayerSurface)
                        pFoundWindow = !PWINDOW || PWINDOW->isHidden() ? g_pCompositor->m_lastWindow.lock() : PWINDOW;
                } else // reset foundSurface, find one normally
                    foundSurface = nullptr;
            } else // reset foundSurface, find one normally
                foundSurface = nullptr;
        }
    }

    g_pLayoutManager->getCurrentLayout()->onMouseMove(g_pInputManager->getMouseCoordsInternal());

    // forced above all
    if (!g_pInputManager->m_exclusiveLSes.empty()) {
        if (!foundSurface)
            foundSurface = g_pCompositor->vectorToLayerSurface(mouseCoords, &g_pInputManager->m_exclusiveLSes, &surfaceCoords, &pFoundLayerSurface);

        if (!foundSurface) {
            foundSurface = (*g_pInputManager->m_exclusiveLSes.begin())->m_surface->resource();
            surfacePos   = (*g_pInputManager->m_exclusiveLSes.begin())->m_realPosition->goal();
        }
    }

    if (!foundSurface)
        foundSurface = g_pCompositor->vectorToLayerPopupSurface(mouseCoords, PMONITOR, &surfaceCoords, &pFoundLayerSurface);

    // overlays are above fullscreen
    if (!foundSurface)
        foundSurface = g_pCompositor->vectorToLayerSurface(mouseCoords, &PMONITOR->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY], &surfaceCoords, &pFoundLayerSurface);

    // also IME popups
    if (!foundSurface) {
        auto popup = g_pInputManager->m_relay.popupFromCoords(mouseCoords);
        if (popup) {
            foundSurface = popup->getSurface();
            surfacePos   = popup->globalBox().pos();
        }
    }

    // also top layers
    if (!foundSurface)
        foundSurface = g_pCompositor->vectorToLayerSurface(mouseCoords, &PMONITOR->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_TOP], &surfaceCoords, &pFoundLayerSurface);

    // then, we check if the workspace doesn't have a fullscreen window
    const auto PWORKSPACE   = PMONITOR->m_activeSpecialWorkspace ? PMONITOR->m_activeSpecialWorkspace : PMONITOR->m_activeWorkspace;
    const auto PWINDOWIDEAL = g_pCompositor->vectorToWindowUnified(mouseCoords, RESERVED_EXTENTS | INPUT_EXTENTS | ALLOW_FLOATING);
    if (PWORKSPACE->m_hasFullscreenWindow && !foundSurface && PWORKSPACE->m_fullscreenMode == FSMODE_FULLSCREEN) {
        pFoundWindow = PWORKSPACE->getFullscreenWindow();

        if (!pFoundWindow) {
            // what the fuck, somehow happens occasionally??
            PWORKSPACE->m_hasFullscreenWindow = false;
            return;
        }

        if (PWINDOWIDEAL &&
            ((PWINDOWIDEAL->m_isFloating && (PWINDOWIDEAL->m_createdOverFullscreen || PWINDOWIDEAL->m_pinned))
             || (PMONITOR->m_activeSpecialWorkspace == PWINDOWIDEAL->m_workspace)))
            pFoundWindow = PWINDOWIDEAL;

        if (!pFoundWindow->m_isX11) {
            foundSurface = g_pCompositor->vectorWindowToSurface(mouseCoords, pFoundWindow, surfaceCoords);
            surfacePos   = Vector2D(-1337, -1337);
        } else {
            foundSurface = pFoundWindow->m_wlSurface->resource();
            surfacePos   = pFoundWindow->positionAnimation()->value();
        }
    }

    // then windows
    if (!foundSurface) {
        if (PWORKSPACE->m_hasFullscreenWindow && PWORKSPACE->m_fullscreenMode == FSMODE_MAXIMIZED) {
            if (!foundSurface) {
                if (PMONITOR->m_activeSpecialWorkspace) {
                    if (pFoundWindow != PWINDOWIDEAL)
                        pFoundWindow = g_pCompositor->vectorToWindowUnified(mouseCoords, RESERVED_EXTENTS | INPUT_EXTENTS | ALLOW_FLOATING);

                    if (pFoundWindow && !pFoundWindow->onSpecialWorkspace()) {
                        pFoundWindow = PWORKSPACE->getFullscreenWindow();
                    }
                } else {
                    // if we have a maximized window, allow focusing on a bar or something if in reserved area.
                    if (g_pCompositor->isPointOnReservedArea(mouseCoords, PMONITOR)) {
                        foundSurface = g_pCompositor->vectorToLayerSurface(mouseCoords, &PMONITOR->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM], &surfaceCoords,
                                                                           &pFoundLayerSurface);
                    }

                    if (!foundSurface) {
                        if (pFoundWindow != PWINDOWIDEAL)
                            pFoundWindow = g_pCompositor->vectorToWindowUnified(mouseCoords, RESERVED_EXTENTS | INPUT_EXTENTS | ALLOW_FLOATING);

                        if (!(pFoundWindow && (pFoundWindow->m_isFloating && (pFoundWindow->m_createdOverFullscreen || pFoundWindow->m_pinned))))
                            pFoundWindow = PWORKSPACE->getFullscreenWindow();
                    }
                }
            }

        } else {
            if (pFoundWindow != PWINDOWIDEAL)
                pFoundWindow = g_pCompositor->vectorToWindowUnified(mouseCoords, RESERVED_EXTENTS | INPUT_EXTENTS | ALLOW_FLOATING);
        }

        if (pFoundWindow) {
            if (!pFoundWindow->m_isX11) {
                foundSurface = g_pCompositor->vectorWindowToSurface(mouseCoords, pFoundWindow, surfaceCoords);
                if (!foundSurface) {
                    foundSurface = pFoundWindow->m_wlSurface->resource();
                    surfacePos   = pFoundWindow->positionAnimation()->value();
                }
            } else {
                foundSurface = pFoundWindow->m_wlSurface->resource();
                surfacePos   = pFoundWindow->positionAnimation()->value();
            }
        }
    }

    // then surfaces below
    if (!foundSurface)
        foundSurface = g_pCompositor->vectorToLayerSurface(mouseCoords, &PMONITOR->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM], &surfaceCoords, &pFoundLayerSurface);

    if (!foundSurface)
        foundSurface = g_pCompositor->vectorToLayerSurface(mouseCoords, &PMONITOR->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND], &surfaceCoords, &pFoundLayerSurface);

    if (g_pPointerManager->softwareLockedFor(PMONITOR->m_self.lock()) > 0 && !skipFrameSchedule)
        g_pCompositor->scheduleFrameForMonitor(g_pCompositor->m_lastMonitor.lock(), Aquamarine::IOutput::AQ_SCHEDULE_CURSOR_MOVE);

    // FIXME: This will be disabled during DnD operations because we do not exactly follow the spec
    // xdg-popup grabs should be keyboard-only, while they are absolute in our case...
    if (g_pSeatManager->m_seatGrab && !g_pSeatManager->m_seatGrab->accepts(foundSurface) && !PROTO::data->dndActive()) {
        if (g_pInputManager->m_hardInput || refocus) {
            g_pSeatManager->setGrab(nullptr);
            return; // setGrab will refocus
        } else {
            // we need to grab the last surface.
            foundSurface = g_pSeatManager->m_state.pointerFocus.lock();

            auto HLSurface = CWLSurface::fromResource(foundSurface);

            if (HLSurface) {
                const auto BOX = HLSurface->getSurfaceBoxGlobal();

                if (BOX.has_value())
                    surfacePos = BOX->pos();
            }
        }
    }

    if (!foundSurface) {
        if (!g_pInputManager->m_emptyFocusCursorSet) {
            if (*PRESIZEONBORDER && *PRESIZECURSORICON && g_pInputManager->m_borderIconDirection != BORDERICON_NONE) {
                g_pInputManager->m_borderIconDirection = BORDERICON_NONE;
                unsetCursorImage();
            }

            // TODO: maybe wrap?
            //if (g_pInputManager->m_clickBehavior == CLICKMODE_KILL)
                //g_pInputManager->setCursorImageOverride("crosshair");
            //else
                //g_pInputManager->setCursorImageOverride("left_ptr");

            g_pInputManager->m_emptyFocusCursorSet = true;
        }

        g_pSeatManager->setPointerFocus(nullptr, {});

        if (refocus || g_pCompositor->m_lastWindow.expired()) // if we are forcing a refocus, and we don't find a surface, clear the kb focus too!
            g_pCompositor->focusWindow(nullptr);

        return;
    }

    g_pInputManager->m_emptyFocusCursorSet = false;

    Vector2D surfaceLocal = surfacePos == Vector2D(-1337, -1337) ? surfaceCoords : mouseCoords - surfacePos;

    if (pFoundWindow && !pFoundWindow->m_isX11 && surfacePos != Vector2D(-1337, -1337)) {
        // calc for oversized windows... fucking bullshit.
        CBox geom = pFoundWindow->m_xdgSurface->m_current.geometry;

        surfaceLocal = mouseCoords - surfacePos + geom.pos();
    }

    if (pFoundWindow && pFoundWindow->m_isX11) // for x11 force scale zero
        surfaceLocal = surfaceLocal * pFoundWindow->m_X11SurfaceScaledBy;

    bool allowKeyboardRefocus = true;

    if (!refocus && g_pCompositor->m_lastFocus) {
        const auto PLS = g_pCompositor->getLayerSurfaceFromSurface(g_pCompositor->m_lastFocus.lock());

        if (PLS && PLS->m_layerSurface->m_current.interactivity == ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE)
            allowKeyboardRefocus = false;
    }

    // set the values for use
    if (refocus) {
        g_pInputManager->m_foundLSToFocus      = pFoundLayerSurface;
        g_pInputManager->m_foundWindowToFocus  = pFoundWindow;
        g_pInputManager->m_foundSurfaceToFocus = foundSurface;
    }

    if (g_pInputManager->m_currentlyDraggedWindow.lock() && pFoundWindow != g_pInputManager->m_currentlyDraggedWindow) {
        g_pSeatManager->setPointerFocus(foundSurface, surfaceLocal);
        return;
    }

    if (pFoundWindow && foundSurface == pFoundWindow->m_wlSurface->resource() && !g_pInputManager->m_cursorImageOverridden) {
        const auto BOX = pFoundWindow->getWindowMainSurfaceBox();
        //if (VECNOTINRECT(mouseCoords, BOX.x, BOX.y, BOX.x + BOX.width, BOX.y + BOX.height))
            //g_pInputManager->setCursorImageOverride("left_ptr");
        //else
            //g_pInputManager->restoreCursorIconToApp();
    }

    if (pFoundWindow) {
        // change cursor icon if hovering over border
        if (*PRESIZEONBORDER && *PRESIZECURSORICON) {
            if (!pFoundWindow->isFullscreen() && !pFoundWindow->hasPopupAt(mouseCoords)) {
                g_pInputManager->setCursorIconOnBorder(pFoundWindow);
            } else if (g_pInputManager->m_borderIconDirection != BORDERICON_NONE) {
                unsetCursorImage();
            }
        }

        if (FOLLOWMOUSE != 1 && !refocus) {
            if (pFoundWindow != g_pCompositor->m_lastWindow.lock() && g_pCompositor->m_lastWindow.lock() &&
                ((pFoundWindow->m_isFloating && *PFLOATBEHAVIOR == 2) || (g_pCompositor->m_lastWindow->m_isFloating != pFoundWindow->m_isFloating && *PFLOATBEHAVIOR != 0))) {
                // enter if change floating style
                if (FOLLOWMOUSE != 3 && allowKeyboardRefocus)
                    g_pCompositor->focusWindow(pFoundWindow, foundSurface);
                g_pSeatManager->setPointerFocus(foundSurface, surfaceLocal);
            } else if (FOLLOWMOUSE == 2 || FOLLOWMOUSE == 3)
                g_pSeatManager->setPointerFocus(foundSurface, surfaceLocal);

            if (pFoundWindow == g_pCompositor->m_lastWindow)
                g_pSeatManager->setPointerFocus(foundSurface, surfaceLocal);

            if (FOLLOWMOUSE != 0 || pFoundWindow == g_pCompositor->m_lastWindow)
                g_pSeatManager->setPointerFocus(foundSurface, surfaceLocal);

            if (g_pSeatManager->m_state.pointerFocus == foundSurface)
                g_pSeatManager->sendPointerMotion(time, surfaceLocal);

            g_pInputManager->m_lastFocusOnLS = false;
            return; // don't enter any new surfaces
        } else {
            if (time == 0 && refocus) {
                g_pInputManager->m_lastMouseFocus = pFoundWindow;

                // TODO: this looks wrong. When over a popup, it constantly is switching.
                // Temp fix until that's figured out. Otherwise spams windowrule lookups and other shit.
                if (g_pInputManager->m_lastMouseFocus.lock() != pFoundWindow || g_pCompositor->m_lastWindow.lock() != pFoundWindow) {
                    if (g_pInputManager->m_mousePosDelta > *PFOLLOWMOUSETHRESHOLD || refocus) {
                        const bool hasNoFollowMouse = pFoundWindow && pFoundWindow->m_windowData.noFollowMouse.valueOrDefault();

                        if (refocus || !hasNoFollowMouse)
                            g_pCompositor->focusWindow(pFoundWindow, foundSurface);
                    }
                } else
                    g_pCompositor->focusSurface(foundSurface, pFoundWindow);
            }
            if (allowKeyboardRefocus && ((FOLLOWMOUSE != 3 && (*PMOUSEREFOCUS || m_lastMouseFocus.lock() != pFoundWindow)) || refocus)) {
                if (m_lastMouseFocus.lock() != pFoundWindow || g_pCompositor->m_lastWindow.lock() != pFoundWindow || g_pCompositor->m_lastFocus != foundSurface || refocus) {
                    m_lastMouseFocus = pFoundWindow;

                    // TODO: this looks wrong. When over a popup, it constantly is switching.
                    // Temp fix until that's figured out. Otherwise spams windowrule lookups and other shit.
                    if (m_lastMouseFocus.lock() != pFoundWindow || g_pCompositor->m_lastWindow.lock() != pFoundWindow) {
                        if (m_mousePosDelta > *PFOLLOWMOUSETHRESHOLD || refocus) {
                            const bool hasNoFollowMouse = pFoundWindow && pFoundWindow->m_windowData.noFollowMouse.valueOrDefault();

                            if (refocus || !hasNoFollowMouse)
                                g_pCompositor->focusWindow(pFoundWindow, foundSurface);
                        }
                    } else
                        g_pCompositor->focusSurface(foundSurface, pFoundWindow);
                }
            }
        }

        if (g_pSeatManager->m_state.keyboardFocus == nullptr)
            g_pCompositor->focusWindow(pFoundWindow, foundSurface);

        g_pInputManager->m_lastFocusOnLS = false;
    } else {
        if (*PRESIZEONBORDER && *PRESIZECURSORICON && g_pInputManager->m_borderIconDirection != BORDERICON_NONE) {
            g_pInputManager->m_borderIconDirection = BORDERICON_NONE;
            unsetCursorImage();
        }

        if (pFoundLayerSurface && (pFoundLayerSurface->m_layerSurface->m_current.interactivity != ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE) && FOLLOWMOUSE != 3 &&
            (allowKeyboardRefocus || pFoundLayerSurface->m_layerSurface->m_current.interactivity == ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE)) {
            g_pCompositor->focusSurface(foundSurface);
        }

        if (pFoundLayerSurface)
            g_pInputManager->m_lastFocusOnLS = true;
    }

    g_pSeatManager->setPointerFocus(foundSurface, surfaceLocal);
    g_pSeatManager->sendPointerMotion(time, surfaceLocal);
}
*/


static PHLWINDOWREF prev;

void HyprIso::all_lose_focus() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    prev = Desktop::focusState()->window();
    // Only drop pointer focus if it belongs to a window; layer surfaces like
    // the dock keep pointer focus so clicking a dock icon can immediately toggle again.
    if (window_owning_surface(g_pSeatManager->m_state.pointerFocus.lock()))
        g_pSeatManager->setPointerFocus(nullptr, {});
    Desktop::focusState()->fullWindowFocus(nullptr, Desktop::eFocusReason::FOCUS_REASON_DESKTOP_STATE_CHANGE);
    if (on_activated)
        on_activated(-1);
}

void HyprIso::all_gain_focus() {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    if (auto p = prev.lock()) {
        //g_pSeatManager->setPointerFocus(p, {});
        Desktop::focusState()->fullWindowFocus(p, Desktop::eFocusReason::FOCUS_REASON_DESKTOP_STATE_CHANGE);
    }
}

void HyprIso::set_corner_rendering_mask_for_window(int id, int mask) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hw: hyprwindows)
        if (hw->id == id)
            hw->cornermask = mask;
}

Bounds bounds_monitor(int id);
Bounds bounds_reserved_monitor(int id);

Bounds bounds_full_client(int wid) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hyprwindow : hyprwindows) {
        if (hyprwindow->id == wid) {
            if (auto w = hyprwindow->w.get()) {
                return tobounds(w->getFullWindowBoundingBox());
            }
        }
    }    
    return {0, 0, 0, 0};
}

Bounds bounds_client(int wid) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hyprwindow : hyprwindows) {
        if (hyprwindow->id == wid) {
            if (auto w = hyprwindow->w.get()) {
                //return w->getFullWindowBoundingBox();
                return tobounds(w->getWindowMainSurfaceBox());
            }
        }
    }    
    return {0, 0, 0, 0};
}

Extents extents_client(int wid) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hyprwindow : hyprwindows) {
        if (hyprwindow->id != wid)
            continue;

        if (!hyprwindow->w.get())
            continue;

        const auto extents = snapshot_extents(hyprwindow->w);
        return {extents.topLeft.x, extents.topLeft.y, extents.bottomRight.x, extents.bottomRight.y};
    }
    return {};
}

Bounds bounds_client_final(int wid) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hyprwindow : hyprwindows) {
        if (hyprwindow->id == wid) {
            if (auto w = hyprwindow->w.get()) {
                return {w->positionAnimation()->goal().x, w->positionAnimation()->goal().y, w->sizeAnimation()->goal().x, w->sizeAnimation()->goal().y};
            }
        }
    }    
    return {0, 0, 0, 0};
}

Bounds bounds_layer(int wid) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hl : hyprlayers) {
        if (hl->id == wid) {
            if (auto w = hl->l.get()) {
                return tobounds(CBox(w->positionAnimation()->goal().x, w->positionAnimation()->goal().y, w->sizeAnimation()->goal().x, w->sizeAnimation()->goal().y));
            }
        }
    }    
    return {0, 0, 0, 0};
}

bool is_dock_layer(int id) {
    TRACY_ZONE;
    for (auto hl : hyprlayers) {
        if (hl->id == id) {
            if (auto layer = hl->l.get())
                return layer->m_namespace == "Dock" && layer->getPID() == getpid();
        }
    }
    return false;
}

bool is_notification_layer(int id) {
    TRACY_ZONE;
    for (auto hl : hyprlayers) {
        if (hl->id == id) {
            if (auto layer = hl->l.get())
                return layer->m_namespace == "Notification" && layer->getPID() == getpid();
        }
    }
    return false;
}

Bounds real_bounds_client(int wid) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hyprwindow : hyprwindows) {
        if (hyprwindow->id == wid) {
            if (auto w = hyprwindow->w.get()) {
                //return w->getFullWindowBoundingBox();
                return tobounds({
                    w->positionAnimation()->goal().x, w->positionAnimation()->goal().y,
                    w->sizeAnimation()->goal().x, w->sizeAnimation()->goal().y
                });
            }
        }
    }    
    return {0, 0, 0, 0};
}

Bounds bounds_monitor(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hyprmonitor : hyprmonitors) {
        if (hyprmonitor->id == id) {
            if (auto m = hyprmonitor->m.get()) {
                return tobounds(m->logicalBox());
            }
        }
    }    
    return {0, 0, 0, 0};
}

struct HyprPopup {
    int id;  
    int parent_id = -1; // Can be CWINDOW, LAYER, or POPUP
    bool owner_is_window = true;
    // Weak on purpose: a strong ref keeps the CPopup (and its backend listeners) alive after
    // Hyprland drops the owner's popup tree, so a later surface destroy calls onUnmap on a
    // popup with no owner and trips ASSERT(false) in CPopup::t1ParentCoords().
    WP<Desktop::View::CPopup> p;
};

std::vector<HyprPopup *> hyprpopus;

static void cleanup_takeover_and_popups() {
    TRACY_ZONE;
    input_takeover_owners.clear();
    zoom_active = false;
    takeover_pointer_focus_listener.reset();
    takeover_keyboard_focus_listener.reset();
    zoom_fullscreen_listener.reset();
    if (takeover_keyboard_sink && g_pSeatManager)
        g_pSeatManager->m_keyboardEventHandlers.remove(takeover_keyboard_sink);
    takeover_keyboard_sink.reset();
    for (auto hp : hyprpopus)
        delete hp;
    hyprpopus.clear();
}

Bounds bounds_popup(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hp : hyprpopus) {
        if (hp->id == id) {
            if (auto p = hp->p.lock()) {
                if (p->m_mapped && !(p->m_windowOwner.expired() && p->m_layerOwner.expired())) {
                    auto g = p->coordsGlobal();
                    auto s = p->size();
                    return tobounds({g, s});
                }
            }
        }
    }    
    return {0, 0, 0, 0};
}

// Fade-outs Hyprland starts when a popup unmaps (a snapshot of it fading away), by popup id.
// Kept past the popup's destruction so things drawn alongside it can follow the fade.
static std::unordered_map<int, WP<Desktop::IFadeout>> popup_fadeouts;

float alpha_popup(int id) {
    TRACY_ZONE;
    for (auto hp : hyprpopus) {
        if (hp->id != id)
            continue;
        auto p = hp->p.lock();
        if (!p || !p->m_mapped || (p->m_windowOwner.expired() && p->m_layerOwner.expired()))
            break;
        // The same checks Hyprland makes before it draws the popup.
        if (!p->alphaNonZero())
            return 0.0f;
        auto surf = p->wlSurface() ? p->wlSurface()->resource() : nullptr;
        if (!surf || !surf->m_current.texture || surf->m_current.size.x < 1 || surf->m_current.size.y < 1)
            return 0.0f;
        // renderLayer() draws layer popups with only the layer's fade; the popup's own fade isn't applied.
        if (auto ls = p->m_layerOwner.lock())
            return std::clamp(ls->alpha()[Desktop::View::LS_ALPHA_FADE]->value(), 0.0f, 1.0f);
        return std::clamp(p->alpha()[Desktop::View::POPUP_ALPHA_FADE]->value(), 0.0f, 1.0f);
    }
    // Unmapped or gone: what's on screen is Hyprland's fading snapshot of it.
    if (auto it = popup_fadeouts.find(id); it != popup_fadeouts.end()) {
        if (auto fadeout = it->second.lock(); fadeout && !fadeout->done())
            return std::clamp(fadeout->alpha(), 0.0f, 1.0f);
        popup_fadeouts.erase(it);
    }
    return 0.0f;
}

Bounds bounds_reserved_monitor(int id) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    for (auto hyprmonitor : hyprmonitors) {
        if (hyprmonitor->id == id) {
            if (auto m = hyprmonitor->m.get()) {
                auto b = m->logicalBox();
                b.x += m->m_reservedArea.left();
                b.y += m->m_reservedArea.top();
                b.w -= (m->m_reservedArea.left() + m->m_reservedArea.right());
                b.h -= (m->m_reservedArea.top() + m->m_reservedArea.bottom());
                return tobounds(b);
            }
        }
    }    
    return {0, 0, 0, 0};
}

bool HyprIso::being_animated(int cid) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id == cid) {
            return hw->w->positionAnimation()->isBeingAnimated() || hw->w->sizeAnimation()->isBeingAnimated() ;
        }
    }
    return false;
}

bool HyprIso::is_pinned(int id) {
    TRACY_ZONE;
   for (auto hw : hyprwindows) {
        if (hw->id == id) {
            return ((bool) mw_pinned(hw->w));
        }
   }
   return false;
}

void updateWindow(CHyprDropShadowDecoration *ds, PHLWINDOW pWindow) {
    TRACY_ZONE;
    const auto PWINDOW = ds->m_window.lock();

    ds->m_lastWindowPos  = PWINDOW->positionAnimation()->value();
    ds->m_lastWindowSize = PWINDOW->sizeAnimation()->value();

    ds->m_lastWindowBox          = {ds->m_lastWindowPos.x, ds->m_lastWindowPos.y, ds->m_lastWindowSize.x, ds->m_lastWindowSize.y};
    ds->m_lastWindowBoxWithDecos = g_pDecorationPositioner->getBoxWithIncludedDecos(pWindow);
}

void drawShadowInternal(const CBox& box, int round, float roundingPower, int range, CHyprColor color, float a, bool sharp) {
    TRACY_ZONE;
    static auto PSHADOWSHARP = sharp;

    if (box.w < 1 || box.h < 1)
        return;

    Render::GL::g_pHyprOpenGL->blend(true);

    color.a *= a;

    if (PSHADOWSHARP)
        Render::GL::g_pHyprOpenGL->renderRect(g_pHyprRenderer->context(), box, color, {.round = round, .roundingPower = roundingPower});
    else
        g_pHyprRenderer->drawShadow(g_pHyprRenderer->context(), box, round, roundingPower, range, Config::CGradientValueData{color}, 1.F, Render::SWindowRenderPresentation{});
}

void draw_texture_matted(TextureInfo info, int x, int y, const std::vector<MatteCommands>& commands, float alpha) {
    TRACY_ZONE;
    if (info.id == -1 || info.w <= 0 || info.h <= 0 || commands.empty() || alpha <= 0.0f)
        return;

    const bool clip = hypriso->clip;
    const auto clipbox = hypriso->clipbox;
    if (clip && (clipbox.empty() || !tocbox(clipbox).overlaps(CBox(x, y, info.w, info.h))))
        return;

    AnyPass::AnyData anydata([info, x, y, commands, alpha, clip, clipbox](AnyPass* pass, Render::CRenderContext& ctx) {
        SP<Render::ITexture> tex;
        for (auto t : hyprtextures) {
            if (t->info.id == info.id) {
                tex = t->texture;
                break;
            }
        }
        if (!tex || !tex->ok())
            return;

        static SP<Render::IFramebuffer> matteFB = g_pHyprRenderer->createFB();
        static SP<Render::IFramebuffer> alphaFB = g_pHyprRenderer->createFB();

        const int w = info.w;
        const int h = info.h;

        if (w == 0 || h == 0)
            return;

        const auto saved_render_data = g_pHyprRenderer->context().m_data;
        defer(g_pHyprRenderer->context().m_data = saved_render_data; saved_render_data.currentFB->bind());
        if (!matteFB->alloc(w, h, DRM_FORMAT_ABGR8888) || !alphaFB->alloc(w, h, DRM_FORMAT_ABGR8888))
            return;

        // Intermediate textures use their own coordinates, without monitor transforms or clipping.
        auto &render_data = g_pHyprRenderer->context().m_data;
        render_data.fbSize = Vector2D(w, h);
        g_pHyprRenderer->setProjectionType(g_pHyprRenderer->context(), Render::RPT_EXPORT);
        render_data.damage = CRegion(0, 0, w, h);
        render_data.transformDamage = false;
        render_data.renderModif.enabled = false;
        render_data.clipBox = CBox();

        // 1. Render matte
        g_pHyprRenderer->bindFB(g_pHyprRenderer->context(), matteFB);
        Render::GL::g_pHyprOpenGL->scissor(g_pHyprRenderer->context(), static_cast<const pixman_box32*>(nullptr));
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);

        for (const auto &cmd: commands) {
            CBox box = {
                cmd.bounds.x - x,
                cmd.bounds.y - y,
                cmd.bounds.w,
                cmd.bounds.h
            };
            if (cmd.bounds.w <= 0 || cmd.bounds.h <= 0)
                continue;

            if (cmd.type == 1) {
                Render::GL::CHyprOpenGLImpl::SBorderRenderData opts;
                opts.round = cmd.roundness;
                opts.borderSize = cmd.thickness;
                // border
                auto col = CHyprColor(1, 1, 1, 1);
                GLint prevSrcRGB, prevDstRGB;
                GLint prevSrcAlpha, prevDstAlpha;
                GLboolean prevBlendEnabled;
                if (cmd.invert) {
                    col = CHyprColor(0, 0, 0, 0);

                    glGetBooleanv(GL_BLEND, &prevBlendEnabled);

                    glGetIntegerv(GL_BLEND_SRC_RGB, &prevSrcRGB);
                    glGetIntegerv(GL_BLEND_DST_RGB, &prevDstRGB);
                    glGetIntegerv(GL_BLEND_SRC_ALPHA, &prevSrcAlpha);
                    glGetIntegerv(GL_BLEND_DST_ALPHA, &prevDstAlpha);
                    glBlendFunc(GL_ONE, GL_ZERO);
                }
                Render::GL::g_pHyprOpenGL->renderBorder(g_pHyprRenderer->context(), 
                    box,
                    col,
                    opts
                );
                if (cmd.invert) {
                    glBlendFuncSeparate(
                        prevSrcRGB,
                        prevDstRGB,
                        prevSrcAlpha,
                        prevDstAlpha
                    );
                }
            } else if (cmd.type == 2) {
                Render::GL::CHyprOpenGLImpl::SRectRenderData opts;
                opts.round = cmd.roundness;
                // rect
                auto col = CHyprColor(1, 1, 1, 1);
                GLint prevSrcRGB, prevDstRGB;
                GLint prevSrcAlpha, prevDstAlpha;
                GLboolean prevBlendEnabled;
                if (cmd.invert) {
                    col = CHyprColor(0, 0, 0, 0);

                    glGetBooleanv(GL_BLEND, &prevBlendEnabled);

                    glGetIntegerv(GL_BLEND_SRC_RGB, &prevSrcRGB);
                    glGetIntegerv(GL_BLEND_DST_RGB, &prevDstRGB);
                    glGetIntegerv(GL_BLEND_SRC_ALPHA, &prevSrcAlpha);
                    glGetIntegerv(GL_BLEND_DST_ALPHA, &prevDstAlpha);
                    glBlendFunc(GL_ONE, GL_ZERO);
                }
                Render::GL::g_pHyprOpenGL->renderRect(g_pHyprRenderer->context(), 
                    box,
                    col,
                    opts
                );
                if (cmd.invert) {
                    glBlendFuncSeparate(
                        prevSrcRGB,
                        prevDstRGB,
                        prevSrcAlpha,
                        prevDstAlpha
                    );
                }
            }
        }

        g_pHyprRenderer->bindFB(g_pHyprRenderer->context(), alphaFB);
        Render::GL::g_pHyprOpenGL->scissor(g_pHyprRenderer->context(), static_cast<const pixman_box32*>(nullptr));
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);

        // 2. Render texture using matte
        CBox outbox = CBox(0, 0, w, h);
        Render::GL::g_pHyprOpenGL->renderTextureMatte(g_pHyprRenderer->context(), 
            tex,
            outbox,
            matteFB
        );

        // Restore previous FB
        render_data = saved_render_data;
        saved_render_data.currentFB->bind();

        outbox = CBox(x, y, w, h);
        Render::GL::CHyprOpenGLImpl::STextureRenderData data;
        data.a = alpha;
        if (clip)
            g_pHyprRenderer->context().m_data.clipBox = clip_box_for_current_pass(tocbox(clipbox));
        Render::GL::g_pHyprOpenGL->renderTexture(g_pHyprRenderer->context(), 
            alphaFB->getTexture(),
            outbox,
            data
        );
    });
    Render::IHyprRenderer::addPassElement(g_pHyprRenderer->context(), makeUnique<AnyPass>(std::move(anydata)));
}

void drawDropShadow(PHLMONITOR pMonitor, float const& a, CHyprColor b, float ROUNDINGBASE, float ROUNDINGPOWER, CBox fullBox, int range, bool sharp) {
    TRACY_ZONE;
    bool clip = hypriso->clip;
    clip = false;
    Bounds clipbox = hypriso->clipbox;
    if (clip && !tocbox(clipbox).overlaps(fullBox)) {
        return;
    }
    AnyPass::AnyData anydata([pMonitor, a, b, ROUNDINGBASE, ROUNDINGPOWER, fullBox, range, sharp, clip, clipbox](AnyPass* pass, Render::CRenderContext& ctx) {
        set_rounding(0);
        CHyprColor m_realShadowColor = CHyprColor(b.r, b.g, b.b, b.a);
        const auto PSHADOWSIZE = range;
        const auto ROUNDING = ROUNDINGBASE;
        auto allBox = fullBox;
        allBox.expand(PSHADOWSIZE);
        allBox.round();

        if (fullBox.width < 1 || fullBox.height < 1)
            return; // don't draw invisible shadows

        Render::GL::g_pHyprOpenGL->scissor(g_pHyprRenderer->context(), static_cast<const pixman_box32*>(nullptr));

        CRegion saveDamage = g_pHyprRenderer->context().m_data.damage;

        g_pHyprRenderer->context().m_data.damage = allBox;
        g_pHyprRenderer->context().m_data.damage.subtract(fullBox.copy().expand(-ROUNDING)).intersect(saveDamage);
        g_pHyprRenderer->context().m_data.renderModif.applyToRegion(g_pHyprRenderer->context().m_data.damage);
        if (g_pHyprRenderer->context().m_data.damage.empty()) {
            g_pHyprRenderer->context().m_data.damage = saveDamage;
            return;
        }

        // we'll take the liberty of using this as it should not be used rn
        static auto alphaFB = g_pHyprRenderer->createFB();
        static auto alphaSwapFB = g_pHyprRenderer->createFB();
        alphaFB->alloc(pMonitor->m_pixelSize.x, pMonitor->m_pixelSize.y);
        alphaSwapFB->alloc(pMonitor->m_pixelSize.x, pMonitor->m_pixelSize.y);
        // auto alphaFB = g_pHyprRenderer->context().m_data.pMonitor->mirrorFB();
        // auto alphaSwapFB = g_pHyprRenderer->context().m_data.pMonitor->mirrorSwapFB();
        auto LASTFB = g_pHyprRenderer->context().m_data.currentFB;

        alphaFB->bind();

        // build the matte
        // 10-bit formats have dogshit alpha channels, so we have to use the matte to its fullest.
        // first, clear region of interest with black (fully transparent)
        Render::GL::g_pHyprOpenGL->renderRect(g_pHyprRenderer->context(), allBox, CHyprColor(0, 0, 0, 1), {.round = 0});

        // render white shadow with the alpha of the shadow color (otherwise we clear with alpha later and shit it to 2 bit)
        // Render::GL::g_pHyprOpenGL->renderRoundedShadow(g_pHyprRenderer->context(), allBox, ROUNDING, ROUNDINGPOWER, PSHADOWSIZE, CHyprColor(1, 1, 1, m_realShadowColor.a), a);
        drawShadowInternal(allBox, ROUNDING, ROUNDINGPOWER, PSHADOWSIZE, CHyprColor(1, 1, 1, m_realShadowColor.a), a, sharp);

        // render black window box ("clip")
        Render::GL::g_pHyprOpenGL->renderRect(g_pHyprRenderer->context(), fullBox, CHyprColor(0, 0, 0, 1.0), {.round = (int) (ROUNDING), .roundingPower = ROUNDINGPOWER});

        alphaSwapFB->bind();

        // alpha swap just has the shadow color. It will be the "texture" to render.
        Render::GL::g_pHyprOpenGL->renderRect(g_pHyprRenderer->context(), allBox, m_realShadowColor.stripA(), {.round = 0});

        LASTFB->bind();

        CBox monbox = {0, 0, pMonitor->m_transformedSize.x, pMonitor->m_transformedSize.y};

        // g_pHyprRenderer->pushMonitorTransformEnabled(true);
        g_pHyprRenderer->context().m_data.renderModif.enabled = false;

        Render::GL::g_pHyprOpenGL->renderTextureMatte(g_pHyprRenderer->context(), alphaSwapFB->getTexture(), monbox, alphaFB);

        g_pHyprRenderer->context().m_data.renderModif.enabled = true;
        // g_pHyprRenderer->popMonitorTransformEnabled();

        g_pHyprRenderer->context().m_data.damage = saveDamage;
    });
    set_anypass_cull_box(anydata, fullBox, false, {}, static_cast<double>(range) + 2.0);
    Render::IHyprRenderer::addPassElement(g_pHyprRenderer->context(), makeUnique<AnyPass>(std::move(anydata)));
}

void render_drop_shadow(int mon, float const& a, RGBA b, float ROUNDINGBASE, float ROUNDINGPOWER, Bounds fullB, float size) {
    TRACY_ZONE;
    PHLMONITOR pMonitor;
    for (auto hm : hyprmonitors) {
        if (hm->id == mon) {
            pMonitor = hm->m;
        }
    }
    if (!pMonitor)
        return;
    CHyprColor colorb = CHyprColor(b.r, b.g, b.b, std::clamp(b.a, 0.0, 1.0));
    if (colorb.a <= 0.0)
        return;
    const auto PSHADOWSIZE = size > 0 ? size : std::round(12 * scale(mon));

    drawDropShadow(pMonitor, a, colorb, ROUNDINGBASE, ROUNDINGPOWER, tocbox(fullB), PSHADOWSIZE, false);
}


void HyprIso::logout() {
    TRACY_ZONE;
    // getFromSocket("/dispatch hl.dsp.exit()");
    /*
    if (g_pKeybindManager->m_dispatchers.contains("exit")) {
       g_pKeybindManager->m_dispatchers["exit"]("");
    } else {
        notify("dispatch `exit` no longer exists, report this issue if encountered");
    }
    */
}

void HyprIso::dispatch(std::string command, std::string args) {
    TRACY_ZONE;
    /*
    if (g_pKeybindManager->m_dispatchers.contains(command)) {
       g_pKeybindManager->m_dispatchers[command](args);
    } else {
        //notify(fz("dispatch {} no longer exists, report this issue if encountered", command));
    }
    */
}

void HyprIso::send_false_position(int x, int y) {
    g_pSeatManager->sendPointerMotion(Time::millis(Time::steadyNow()), {x, y});
}

void HyprIso::send_false_click() {
    g_pSeatManager->sendPointerButton(Time::millis(Time::steadyNow()), BTN_LEFT, WL_POINTER_BUTTON_STATE_PRESSED);
    g_pSeatManager->sendPointerButton(Time::millis(Time::steadyNow()), BTN_LEFT, WL_POINTER_BUTTON_STATE_RELEASED);
}

// The name Hyprland's binds know a key by: its unshifted keysym, so SHIFT + 1 stays "1".
int HyprIso::active_keyboard_layout_index() {
    TRACY_ZONE;
    if (g_pSeatManager && g_pSeatManager->m_keyboard) {
        if (auto index = g_pSeatManager->m_keyboard->getActiveLayoutIndex())
            return (int) *index;
    }
    if (!g_pInputManager)
        return -1;
    for (const auto &keyboard : g_pInputManager->m_keyboards) {
        if (!keyboard || keyboard->isVirtual() || !keyboard->m_enabled)
            continue;
        if (auto index = keyboard->getActiveLayoutIndex())
            return (int) *index;
    }
    return -1;
}

std::string HyprIso::keycode_to_key_name(int keycode) {
    TRACY_ZONE;
    const auto xkb_keycode = static_cast<xkb_keycode_t>(keycode + 8);
    const std::string fallback = "code:" + std::to_string(xkb_keycode);
    if (!g_pInputManager)
        return fallback;

    for (const auto &keyboard : g_pInputManager->m_keyboards) {
        if (!keyboard)
            continue;
        const auto state = keyboard->m_xkbSymState ? keyboard->m_xkbSymState : keyboard->m_xkbState;
        if (!state)
            continue;
        const auto keysym = xkb_state_key_get_one_sym(state, xkb_keycode);
        if (keysym == XKB_KEY_NoSymbol)
            continue;
        char name[64] = {0};
        if (xkb_keysym_get_name(keysym, name, sizeof(name)) <= 0)
            continue;
        std::string result = name;
        if (result.size() == 1)
            result[0] = (char) std::toupper((unsigned char) result[0]);
        return result;
    }

    return fallback;
}

uint32_t HyprIso::keycode_to_keysym(int keycode) {
    TRACY_ZONE;
    if (!g_pInputManager)
        return XKB_KEY_NoSymbol;

    const auto xkb_keycode = static_cast<xkb_keycode_t>(keycode + 8);
    for (const auto &keyboard : g_pInputManager->m_keyboards) {
        if (!keyboard || !keyboard->m_xkbState)
            continue;

        const auto keysym = xkb_state_key_get_one_sym(keyboard->m_xkbState, xkb_keycode);
        if (keysym != XKB_KEY_NoSymbol)
            return keysym;
    }

    return XKB_KEY_NoSymbol;
}

void HyprIso::simulateMouseMovement() {
    g_pInputManager->simulateMouseMovement();
}

bool HyprIso::has_popup_at(int cid, Bounds b) {
    TRACY_ZONE;
    for (auto h : hyprwindows) {
        if (h->id == cid) {
            return h->w->hasPopupAt({b.x, b.y});
        }
    }
     
    return false; 
}

// Helper: resolve parent id from layer/window owners
static std::optional<uint64_t> resolve_parent_from_owner(
    Desktop::View::CPopup* popup
) {
    TRACY_ZONE;
    if (popup->m_layerOwner) {
        for (auto l : hyprlayers) {
            if (popup->m_layerOwner == l->l)
                return l->id;
        }
    }

    if (popup->m_windowOwner) {
        for (auto w : hyprwindows) {
            if (popup->m_windowOwner == w->w)
                return w->id;
        }
    }

    return std::nullopt;
}

bool get_owner(HyprPopup *hp, SP<Desktop::View::CPopup> popup) {
    TRACY_ZONE;
    if (popup->m_windowOwner) {
        for (auto hw : hyprwindows)
            if (hw->w == popup->m_windowOwner)
                hp->parent_id = hw->id;
        hp->owner_is_window = true;
        return true;
    }
    if (popup->m_layerOwner) {
        for (auto hl : hyprlayers)
            if (hl->l == popup->m_layerOwner)
                hp->parent_id = hl->id;
        hp->owner_is_window = false;
        return true;
    }
    return false;
}

void popup_destroyed(int id);

// Popups freed without going through CPopup::fullyDestroy (e.g. the whole tree being dropped
// when its window / layer goes away) leave expired entries behind; report and drop them.
void prune_expired_popups() {
    TRACY_ZONE;
    std::vector<int> dead;
    for (auto hp : hyprpopus)
        if (hp->p.expired())
            dead.push_back(hp->id);
    for (auto id : dead)
        popup_destroyed(id);
    std::erase_if(popup_fadeouts, [](const auto &entry) { return entry.second.expired(); });
}

void schedule_prune_expired_popups() {
    main_thread(prune_expired_popups);
}

void popup_created(SP<Desktop::View::CPopup> popup) {
    TRACY_ZONE;
    prune_expired_popups();

    auto* hp = new HyprPopup;
    hp->p = popup;
    hp->id = unique_id++;

    if (!get_owner(hp, popup))
        notify("no owner of popup, report this issue to github with program that generated this problem");

    hyprpopus.push_back(hp);

    if (hypriso->on_popup_open) {
        hypriso->on_popup_open(hp->id, hp->parent_id, hp->owner_is_window);
    }
}

void popup_destroyed(int id) {
    TRACY_ZONE;
    for (int i = 0; i < (int) hyprpopus.size(); i++) {
        auto hp = hyprpopus[i];
        if (hp->id == id) {
            if (hypriso->on_popup_closed) {
                hypriso->on_popup_closed(id);
            }
            delete hp;
            hyprpopus.erase(hyprpopus.begin() + i);
            return;
        }
    }
}
// src/desktop/Popup.cpp
// UP<CPopup> CPopup::create(PHLWINDOW pOwner) {
// UP<CPopup> CPopup::create(PHLLS pOwner) {
// child of other popup
// UP<CPopup> CPopup::create(SP<CXDGPopupResource> resource, WP<CPopup> pOwner) {
inline CFunctionHook* g_pOnPopupWindowCreate = nullptr;
typedef SP<Desktop::View::CPopup> (*origPopupWindowCreate)(PHLWINDOW pOwner);
SP<Desktop::View::CPopup> hook_onPopupWindowCreate(PHLWINDOW pOwner) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    //auto popup = (Desktop::View::CPopup *) thisptr;

    auto b = (*(origPopupWindowCreate)g_pOnPopupWindowCreate->m_original)(pOwner);
    if (b)
        popup_created(b);
    return b;
}
inline CFunctionHook* g_pOnPopupLayerCreate = nullptr;
typedef SP<Desktop::View::CPopup> (*origPopupLayerCreate)(PHLLS pOwner);
SP<Desktop::View::CPopup> hook_onPopupLayerCreate(PHLLS pOwner) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    //auto popup = (Desktop::View::CPopup *) thisptr;

    auto b = (*(origPopupLayerCreate)g_pOnPopupLayerCreate->m_original)(pOwner);
    if (b)
        popup_created(b);
    return b;
}
inline CFunctionHook* g_pOnPopupSubpopupCreate = nullptr;
typedef SP<Desktop::View::CPopup> (*origPopupSubpopupCreate)(SP<CXDGPopupResource> resource, WP<Desktop::View::CPopup> pOwner);
SP<Desktop::View::CPopup> hook_onPopupSubpopupCreate(SP<CXDGPopupResource> resource, WP<Desktop::View::CPopup> pOwner) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    //auto popup = (Desktop::View::CPopup *) thisptr;

    auto b = (*(origPopupSubpopupCreate)g_pOnPopupSubpopupCreate->m_original)(resource, pOwner);
    if (b)
        popup_created(b);
    return b;
}
// void CPopup::fullyDestroy() {
inline CFunctionHook* g_pOnPopupDestroy = nullptr;
typedef void (*origPopupDestroy)(Desktop::View::CPopup *);
void hook_onPopupDestroy(void* thisptr) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto popup = (Desktop::View::CPopup *) thisptr;
    // popup_destroyed erases from hyprpopus, so don't call it while range-iterating the vector.
    std::vector<int> ids;
    for (auto hp : hyprpopus)
        if (hp->p.get() == popup)
            ids.push_back(hp->id);
    for (auto id : ids)
        popup_destroyed(id);

    (*(origPopupDestroy)g_pOnPopupDestroy->m_original)((Desktop::View::CPopup *) thisptr);
}

// void CPopup::onUnmap() starts the popup's fade-out snapshot; remember it for alpha_popup().
inline CFunctionHook* g_pOnPopupUnmap = nullptr;
typedef void (*origPopupUnmap)(Desktop::View::CPopup *);
void hook_onPopupUnmap(void* thisptr) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto popup = (Desktop::View::CPopup *) thisptr;
    int id = -1;
    for (auto hp : hyprpopus)
        if (hp->p.get() == popup)
            id = hp->id;
    const auto before = Desktop::fadingOutState()->fadeouts().size();

    (*(origPopupUnmap)g_pOnPopupUnmap->m_original)(popup);

    const auto &fadeouts = Desktop::fadingOutState()->fadeouts();
    if (id != -1 && fadeouts.size() > before)
        popup_fadeouts[id] = fadeouts.back();
}

// CPopup::create(SP<IPopupBackend>, WP<CPopup>) creates nested popups.
inline CFunctionHook* g_pPopupCreate = nullptr;
typedef SP<Desktop::View::CPopup> (*origPopupCreate)(SP<Desktop::View::IPopupBackend>, WP<Desktop::View::CPopup>);
SP<Desktop::View::CPopup> hook_onPopupCreate(SP<Desktop::View::IPopupBackend> backend, WP<Desktop::View::CPopup> pOwner) {
#ifdef TRACY_ENABLE
    ZoneScoped;
#endif
    auto popup = (*(origPopupCreate)g_pPopupCreate->m_original)(backend, pOwner);
    if (popup)
        popup_created(popup);
    return popup;
}

void hook_popup_creation_and_destruction() {
    TRACY_ZONE;
    //return;
    int hooked = 0;
    {
        static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "create");
        for (auto m : METHODS) {
            if (m.demangled.find("CPopup::create") != std::string::npos) {
                if (m.demangled.find("CWindow") != std::string::npos) {
                    g_pOnPopupWindowCreate = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_onPopupWindowCreate);
                    g_pOnPopupWindowCreate->hook();
                    hooked++;
                } else if (m.demangled.find("CLayerSurface") != std::string::npos) {
                    g_pOnPopupLayerCreate = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_onPopupLayerCreate);
                    g_pOnPopupLayerCreate->hook();
                    hooked++;
                } else if (m.demangled.find("CXDGPopupResource") != std::string::npos) {
                    g_pOnPopupSubpopupCreate = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_onPopupSubpopupCreate);
                    g_pOnPopupSubpopupCreate->hook();
                    hooked++;
                } else if (m.demangled.find("IPopupBackend") != std::string::npos) {
                    g_pPopupCreate = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_onPopupCreate);
                    g_pPopupCreate->hook();
                    hooked++;
                }
            }
        }
    }
    {
        static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "fullyDestroy");
        for (auto m : METHODS) {
            if (m.demangled.find("CPopup::fullyDestroy") != std::string::npos) {
                g_pOnPopupDestroy = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_onPopupDestroy);
                g_pOnPopupDestroy->hook();

                hooked++;
            }
        }
    }
    {
        static const auto METHODS = HyprlandAPI::findFunctionsByName(globals->api, "onUnmap");
        for (auto m : METHODS) {
            if (m.demangled.find("CPopup::onUnmap") != std::string::npos) {
                g_pOnPopupUnmap = HyprlandAPI::createFunctionHook(globals->api, m.address, (void*)&hook_onPopupUnmap);
                g_pOnPopupUnmap->hook();
                hooked++;
            }
        }
    }

    constexpr int EXPECTED_HOOKS = 5;
    if (hooked != EXPECTED_HOOKS) {
        notify(std::format("{} failed to hook popup creation and destruction, report to fix", hooked));
    }
}

void HyprIso::do_default_drag(int cid) {
    TRACY_ZONE;
    for (auto hw : hyprwindows) {
        if (hw->id != cid || !validMapped(hw->w))
            continue;
        if (const auto target = hw->w->layoutTarget(); target && target->space())
            g_layoutManager->beginDragTarget(target, MBIND_MOVE);
        return;
    }
}

void HyprIso::do_default_resize(int cid, RESIZE_TYPE type) {
    TRACY_ZONE;
    std::optional<Layout::eRectCorner> edge;
    switch (type) {
        case RESIZE_TYPE::TOP: edge = Layout::CORNER_TOP; break;
        case RESIZE_TYPE::BOTTOM: edge = Layout::CORNER_BOTTOM; break;
        case RESIZE_TYPE::LEFT: edge = Layout::CORNER_LEFT; break;
        case RESIZE_TYPE::RIGHT: edge = Layout::CORNER_RIGHT; break;
        case RESIZE_TYPE::TOP_LEFT: edge = Layout::CORNER_TOPLEFT; break;
        case RESIZE_TYPE::TOP_RIGHT: edge = Layout::CORNER_TOPRIGHT; break;
        case RESIZE_TYPE::BOTTOM_LEFT: edge = Layout::CORNER_BOTTOMLEFT; break;
        case RESIZE_TYPE::BOTTOM_RIGHT: edge = Layout::CORNER_BOTTOMRIGHT; break;
        default: break;
    }
    for (auto hw : hyprwindows) {
        if (hw->id != cid || !validMapped(hw->w) || is_fullscreen(cid))
            continue;
        if (const auto target = hw->w->layoutTarget(); target && target->space())
            g_layoutManager->beginDragTarget(target, MBIND_RESIZE, edge);
        return;
    }
}

bool HyprIso::is_floating(int cid) {
    TRACY_ZONE;
    for (auto hw: hyprwindows)
        if (hw->id == cid)
            return mw_is_floating(hw->w);
    return false;
}

void HyprIso::add_hyprctl_dispatcher(const std::string& command, PLUGIN_LUA_FN func) {
    TRACY_ZONE;
    if (!HyprlandAPI::addLuaFunction(globals->api, "mylar", command, func))
        LOG(Log::ERR, "hyprtester plugin: failed to register hl.plugin.test.{}", command);

    /*HyprlandAPI::addDispatcherV2(globals->api, command, [func](std::string in) {
        SDispatchResult result;
        result.success = func(in);
        return result;
    });*/
}

std::string HyprIso::monitor_name(int id) {
    TRACY_ZONE;
    for (auto hm : hyprmonitors) {
        if (hm->id == id) {
            return hm->m->m_name;
        }
    }
    return "";
}

float HyprIso::zoom_progress(int monitor) {
    TRACY_ZONE;
    for (auto hm : hyprmonitors) {
        if (hm->id == monitor) {
            if (hm->m) {
                return hm->m->m_zoomAnimProgress->value();
            }
        }
    }

    return 1.0f;
}

int HyprIso::get_pid(int client) {
    TRACY_ZONE;
    for (auto h : hyprwindows) {
        if (h->id == client) {
            return mw_pid(h->w);
        }
    }
     
    return -1;
}

void HyprIso::login_animation() {
    TRACY_ZONE;
    for (auto mon : hyprmonitors) {
       if (mon->m) {
           mon->creation_time = get_current_time_in_ms();
           mon->first = true;
           get_previous_instance_signature();
           previously_seen_instance_signature = "";
       }
    }
}

void HyprIso::apply_cursor_theme() {
    TRACY_ZONE;
    std::string theme = (set && !set->cursor_theme.empty()) ? set->cursor_theme : "rose-pine-hyprcursor";
    setenv("HYPRCURSOR_THEME", theme.c_str(), 1);
    setenv("XCURSOR_THEME", theme.c_str(), 1);
    if (auto &mgr = Pointer::Cursor::mgr()) {
        mgr->changeTheme(theme, 24);
        if (cursor_should_be_hidden())
            Pointer::mgr()->resetCursorImage();
        else
            mgr->setCursorFromName("left_ptr");
    }
}

void HyprIso::generate_mylar_hyprland_config() {
    TRACY_ZONE;
    const char* home = std::getenv("HOME");
    if (!home) {
        notify("$HOME environment variable not set");
        return;
    }

    {
        std::filesystem::path filepath = std::filesystem::path(home) / conf_path();
        std::filesystem::create_directories(filepath.parent_path());
        
        std::ofstream out(filepath, std::ios::trunc);
        out << default_conf() << std::endl;
    }
    
    {
        std::filesystem::path f = std::filesystem::path(home) / ".config/mylar/user.lua";
        std::filesystem::create_directories(f.parent_path());
        if (!std::filesystem::exists(f)) {
            std::ofstream out(f, std::ios::trunc);
            out << std::endl << std::endl;
        }
    }

    {
        std::filesystem::path f = std::filesystem::path(home) / ".config/mylar/debug_user.lua";
        std::filesystem::create_directories(f.parent_path());
        if (!std::filesystem::exists(f)) {
            std::ofstream out(f, std::ios::trunc);
            out << std::endl << std::endl;
        }
    }
}

void animate(float *value, float target, float time_ms, std::shared_ptr<bool> lifetime, std::function<void(bool)> on_completion, std::function<float(float)> lerp_func, float delay) {
    TRACY_ZONE;
    
    for (auto anim : anims) {
        if (anim->value == value) {
            anim->start_value = *value;
            anim->target = target;
            anim->start_time = get_current_time_in_ms();
            anim->time_ms = time_ms;
            anim->lifetime = lifetime;
            anim->on_completion = on_completion;
            anim->lerp_func = lerp_func;
            anim->delay = delay;
            anim->spring = false;
            return;
        }
    }
    
    auto anim = new Anim;
    anim->value = value;
    anim->start_value = *value;
    anim->target = target;
    anim->start_time = get_current_time_in_ms();
    anim->time_ms = time_ms;
    anim->lifetime = lifetime;
    anim->on_completion = on_completion;
    anim->lerp_func = lerp_func;
    anim->delay = delay;
    anim->spring = false;
    
    anims.push_back(anim);

    start_anim_timer(anim);
}

static void start_spring_animation(float *value, float target, SpringParams params, float time_ms, bool finishes_on_time, std::shared_ptr<bool> lifetime,
                                   std::function<void(bool)> on_completion, std::function<float(float)> on_update_lerp) {
    TRACY_ZONE;
    params.response        = std::max(params.response, 0.001);
    params.dampingFraction = std::max(params.dampingFraction, 0.0);

    for (auto anim : anims) {
        if (anim->value != value)
            continue;

        anim->start_value             = *value;
        anim->target                  = target;
        anim->start_time              = get_current_time_in_ms();
        anim->time_ms                 = time_ms;
        anim->lifetime                = lifetime;
        anim->on_completion           = on_completion;
        anim->lerp_func               = on_update_lerp;
        anim->spring                  = true;
        anim->spring_finishes_on_time = finishes_on_time;
        anim->spring_params           = params;
        return;
    }

    auto anim                     = new Anim;
    anim->value                   = value;
    anim->start_value             = *value;
    anim->target                  = target;
    anim->start_time              = get_current_time_in_ms();
    anim->time_ms                 = time_ms;
    anim->lifetime                = lifetime;
    anim->on_completion           = on_completion;
    anim->lerp_func               = on_update_lerp;
    anim->spring                  = true;
    anim->spring_finishes_on_time = finishes_on_time;
    anim->spring_params           = params;

    anims.push_back(anim);
    start_anim_timer(anim);
}

void spring_animate(float *value, float target, float time_ms, std::shared_ptr<bool> lifetime, std::function<void(bool)> on_completion,
                    std::function<float(float)> on_update_lerp) {
    const float duration_ms = std::max(time_ms, 1.0f);
    start_spring_animation(value, target, {duration_ms / 2000.0, 0.8}, duration_ms, true, lifetime, on_completion, on_update_lerp);
}

void spring_animate(float *value, float target, SpringParams params, std::shared_ptr<bool> lifetime, std::function<void(bool)> on_completion,
                    std::function<float(float)> on_update_lerp) {
    start_spring_animation(value, target, params, 0.0f, false, lifetime, on_completion, on_update_lerp);
}

bool is_being_animating(float *value) {
    TRACY_ZONE;
    for (auto a : anims)
        if (value == a->value)
            return true;
    return false;
}

bool is_being_animating_to(float *value, float target) {
    TRACY_ZONE;
    for (auto a : anims)
        if (value == a->value && a->target == target)
            return true;
    return false;
}

static FileWatchUpdate to_file_watch_update(uint32_t mask) {
    TRACY_ZONE;
    if (mask & (IN_DELETE_SELF | IN_MOVE_SELF | IN_IGNORED))
        return FileWatchUpdate::REMOVED;
    if (mask & (IN_MODIFY | IN_CLOSE_WRITE))
        return FileWatchUpdate::UPDATED;
    return FileWatchUpdate::OTHER;
}

int watch_file(const std::string& path, const std::function<void(FileWatchUpdate, int)>& on_update) {
    TRACY_ZONE;
    if (path.empty() || !on_update)
        return -1;

    if (inotify_fd == -1) {
        inotify_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
        if (inotify_fd < 0)
            return -1;
    }

    if (!inotify_poll_pf) {
        const bool ok = poll_descriptor(inotify_fd, [](PF *f) {
            alignas(inotify_event) char buffer[4096];
            while (inotify_fd != -1) {
                const ssize_t len = read(inotify_fd, buffer, sizeof(buffer));
                if (len < 0) {
                    if (errno == EAGAIN || errno == EWOULDBLOCK)
                        break;
                    return;
                }
                if (len == 0)
                    break;

                std::vector<int> toRemove;
                ssize_t i = 0;
                while (i < len) {
                    auto* event = reinterpret_cast<inotify_event*>(&buffer[i]);
                    if (event->wd >= 0) {
                        const auto it = inotify_watchers.find(event->wd);
                        if (it != inotify_watchers.end()) {
                            const auto update = to_file_watch_update(event->mask);
                            auto cb = it->second;
                            cb(update, event->wd);
                            if (update == FileWatchUpdate::REMOVED)
                                toRemove.push_back(event->wd);
                        }
                    }
                    i += sizeof(inotify_event) + event->len;
                }

                for (const int wd : toRemove)
                    remove_watch(wd);
                if (inotify_fd == -1)
                    break;
            }
        }, nullptr, "inotify-file-watch");

        if (!ok) {
            close(inotify_fd);
            inotify_fd = -1;
            return -1;
        }

        inotify_poll_pf = polled.empty() ? nullptr : polled.back();
    }
    uint32_t mask = IN_CREATE | IN_DELETE | IN_DELETE_SELF | IN_MOVE_SELF | IN_MODIFY | IN_CLOSE_WRITE | IN_ATTRIB | IN_MOVED_FROM | IN_MOVED_TO;
    const int wd = inotify_add_watch(inotify_fd, path.c_str(), mask);
    if (wd < 0)
        return -1;

    inotify_watchers[wd] = on_update;

    bool found_existing = false;
    for (auto *existing : polled) {
        if (existing && existing->is_file_watcher && existing->fd == wd) {
            existing->name = path;
            found_existing = true;
            break;
        }
    }
    if (!found_existing) {
        auto* pf = new PF;
        pf->fd = wd;
        pf->name = path;
        pf->is_file_watcher = true;
        polled.push_back(pf);
    }

    return wd;
}

void remove_watch(int watch_descriptor) {
    TRACY_ZONE;
    if (watch_descriptor < 0)
        return;

    if (inotify_fd != -1)
        inotify_rm_watch(inotify_fd, watch_descriptor);

    inotify_watchers.erase(watch_descriptor);

    for (int i = static_cast<int>(polled.size()) - 1; i >= 0; --i) {
        if (polled[i] && polled[i]->is_file_watcher && polled[i]->fd == watch_descriptor) {
            delete polled[i];
            polled.erase(polled.begin() + i);
        }
    }

    if (inotify_watchers.empty()) {
        if (inotify_poll_pf) {
            if (inotify_poll_pf->source)
                wl_event_source_remove(inotify_poll_pf->source);

            for (int i = static_cast<int>(polled.size()) - 1; i >= 0; --i) {
                if (polled[i] == inotify_poll_pf) {
                    delete polled[i];
                    polled.erase(polled.begin() + i);
                    break;
                }
            }
            inotify_poll_pf = nullptr;
        }

        if (inotify_fd != -1) {
            close(inotify_fd);
            inotify_fd = -1;
        }
    }
}

bool poll_descriptor(int fd, std::function<void (PF *)> func, void *data, std::string name) {
    TRACY_ZONE;
    auto pf = new PF;
    pf->fd = fd;
    pf->name = name;
    pf->data = data;
    pf->func = func;
    pf->mask = WL_EVENT_READABLE;
    pf->source = wl_event_loop_add_fd(g_pCompositor->m_wlEventLoop, pf->fd, pf->mask, [](int fd, uint32_t mask, void *data){
        auto pf = (PF *) data;
        if (pf->func)
            pf->func(pf);
        if (pf->remove) {
            wl_event_source_remove(pf->source);
            std::erase(polled, pf);
            delete pf;
        }
        return 0;
    }, pf);
    
    if (!pf->source) {
        delete pf;
        return false;
    }
    
    polled.push_back(pf);

    return pf->source;
}

void remove_polled_descriptor(int fd) {
    TRACY_ZONE;
    for (int i = static_cast<int>(polled.size()) - 1; i >= 0; --i) {
        auto pf = polled[i];
        if (pf && !pf->is_file_watcher && pf->fd == fd) {
            if (pf->source)
                wl_event_source_remove(pf->source);
            delete pf;
            polled.erase(polled.begin() + i);
        }
    }
}

float HyprIso::fps(int monitor_id) {
    TRACY_ZONE;
    for (auto hm : hyprmonitors) {
        if (hm->id == monitor_id) {
            return hm->m->m_refreshRate;
        }
    }
    return 60;
}

void HyprIso::save_position_info(int id) {
    TRACY_ZONE;
    for (auto c : hyprwindows) {
        if (c->id == id) {
            auto target = c->w->layoutTarget();
            auto ccb = CBox(c->w->positionAnimation()->goal(), c->w->sizeAnimation()->goal());
            //target->rememberFloatingSize({ccb.w, ccb.h});
            //target->setPositionGlobal(CBox(ccb.x, ccb.y, ccb.w, ccb.h));
            target->space()->setTargetGeom(ccb, target);
        }
    }
}

class CExpoGesture : public ITrackpadGesture {
  public:
    std::function<void (Bounds delta)> start_func = nullptr;
    std::function<void (Bounds delta)> update_func = nullptr;
    std::function<void ()> end_func = nullptr;
      
    CExpoGesture(std::function<void (Bounds delta)> start, std::function<void (Bounds delta)> update, std::function<void ()> end) {
        this->start_func = start;
        this->update_func = update;
        this->end_func = end;
    };
    ~CExpoGesture() = default;

    void begin(const ITrackpadGesture::STrackpadGestureBegin& e) {
    TRACY_ZONE;
        ITrackpadGesture::begin(e);
        if (start_func)
            start_func({e.swipe->delta.x, e.swipe->delta.y, 0, 0});
        //notify(fz("begin {} {} {}", (int) e.direction, {e.swipe->delta.x, e.swipe->delta.x, 0, 0}, e.swipe->timeMs));
    }
    void update(const ITrackpadGesture::STrackpadGestureUpdate& e) {
    TRACY_ZONE;
        if (update_func)
            update_func({e.swipe->delta.x, e.swipe->delta.y, 0, 0});
        
        //notify(fz("begin {} {} {}", (int) e.direction, e.swipe->delta, e.swipe->timeMs));
    }
    void end(const ITrackpadGesture::STrackpadGestureEnd& e) {
        if (end_func)
            end_func();
        //notify(fz("begin {} {} {}", (int) e.direction, e.swipe->cancelled, e.swipe->timeMs));
    }

    bool isDirectionSensitive() {
        //notify("dir sens");
        return true;
    }
};

void gestures_reset() {
    gestures_created.clear();
}

/*
enum eTrackpadGestureDirection : uint8_t {
    TRACKPAD_GESTURE_DIR_NONE = 0,
    TRACKPAD_GESTURE_DIR_SWIPE,
    TRACKPAD_GESTURE_DIR_LEFT,
    TRACKPAD_GESTURE_DIR_RIGHT,
    TRACKPAD_GESTURE_DIR_UP,
    TRACKPAD_GESTURE_DIR_DOWN,
    TRACKPAD_GESTURE_DIR_VERTICAL,
    TRACKPAD_GESTURE_DIR_HORIZONTAL,
    TRACKPAD_GESTURE_DIR_PINCH,
    TRACKPAD_GESTURE_DIR_PINCH_OUT,
    TRACKPAD_GESTURE_DIR_PINCH_IN,
};
*/
void make_gesture(int fingerCount, int direction, uint32_t modMask, float deltaScale, bool disableInhibit, std::function<void (Bounds delta)> start, std::function<void (Bounds delta)> update, std::function<void ()> end) {
    TRACY_ZONE;
    std::expected<void, std::string> resultFromGesture = g_pTrackpadGestures->addGesture(makeUnique<CExpoGesture>(std::move(start), std::move(update), std::move(end)), fingerCount, (eTrackpadGestureDirection) direction, Input::ModifierMask{modMask}, deltaScale, disableInhibit);

    // so we can removeGesture when unloading plugin so a crash doesn't happen
    gestures_created.push_back(GestureHolding(fingerCount, (eTrackpadGestureDirection) direction, modMask, deltaScale, disableInhibit));
    
    if (!resultFromGesture) {
        //notify(fz("{}", resultFromGesture.error().c_str()));
    }
}


Hyprlang::CParseResult mylarGestureKeyword(const char* LHS, const char* RHS)
{
    TRACY_ZONE;
    Hyprlang::CParseResult result;

    Hyprutils::String::CConstVarList data(RHS);
    size_t fingerCount = 0;
    eTrackpadGestureDirection direction = TRACKPAD_GESTURE_DIR_NONE;

    try {
        fingerCount = std::stoul(std::string { data[0] });
    } catch (...) {
        result.setError(std::format("Invalid value {} for finger count", data[0]).c_str());
        return result;
    }

    if (fingerCount <= 1 || fingerCount >= 10) {
        result.setError(std::format("Invalid value {} for finger count", data[0]).c_str());
        return result;
    }

    int argIndex = 1;
    MylarModifierMask modMask = (MylarModifierMask) 0;
    float deltaScale = 1.F;

    for (; argIndex < (int) data.size(); ++argIndex) {
        const auto& arg = data[argIndex];
        if (arg.starts_with("mod:")) {
            modMask = mw_modmask_from_string(std::string { arg.substr(4) });
        } else if (arg.starts_with("scale:")) {
            try {
                deltaScale = std::clamp(std::stof(std::string { arg.substr(6) }), 0.1F, 10.F);
            } catch (...) {
                result.setError(std::format("Invalid delta scale: {}", std::string { arg.substr(6) }).c_str());
                return result;
            }
        } else {
            // Not a mod or scale, so it must be the gesture command (expo/unset)
            break;
        }
    }

    std::expected<void, std::string> resultFromGesture;

    if (data[argIndex] == "vertical"){
        direction = g_pTrackpadGestures->dirForString("vertical");
        if (direction == TRACKPAD_GESTURE_DIR_NONE) {
            result.setError(std::format("Invalid direction: {}", data[1]).c_str());
            return result;
        }
        resultFromGesture = g_pTrackpadGestures->addGesture(makeUnique<CExpoGesture>(nullptr, nullptr, nullptr), fingerCount, direction, Input::ModifierMask{modMask}, deltaScale, true);
    }
    else if (data[argIndex] == "horizontal"){
        direction = g_pTrackpadGestures->dirForString("horizontal");
        if (direction == TRACKPAD_GESTURE_DIR_NONE) {
            result.setError(std::format("Invalid direction: {}", data[1]).c_str());
            return result;
        }
        resultFromGesture = g_pTrackpadGestures->addGesture(makeUnique<CExpoGesture>(nullptr, nullptr, nullptr), fingerCount, direction, Input::ModifierMask{modMask}, deltaScale, true);
    }
    else if (data[argIndex] == "unset")
        resultFromGesture = g_pTrackpadGestures->removeGesture(fingerCount, direction, Input::ModifierMask{modMask}, deltaScale, true);
    else {
        result.setError(std::format("Invalid gesture: {}", data[argIndex]).c_str());
        return result;
    }

    if (!resultFromGesture) {
        result.setError(resultFromGesture.error().c_str());
        return result;
    }

    return result;
}

void add_mylar_gesture() {
    TRACY_ZONE;
    // No V2 replacement exists for config keywords yet.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    HyprlandAPI::addConfigKeyword(globals->api, "mylar-gesture", ::mylarGestureKeyword, {});
#pragma GCC diagnostic pop
}

// True while some other window on the monitor's fullscreen workspace holds
// focus, e.g. after alt-tabbing away from a fullscreen game. Focus on nothing
// (the dock itself was clicked) keeps the previous answer.
static bool window_focused_over_fullscreen(PHLMONITOR pMonitor) {
    TRACY_ZONE;
    static std::unordered_map<MONITORID, bool> previous;
    bool& over = previous[pMonitor->m_id];
    const auto fs = Fullscreen::controller()->getFullscreenWindow(pMonitor, true);
    if (!fs || Fullscreen::controller()->getFullscreenModes(fs).internal != Fullscreen::FSMODE_FULLSCREEN)
        return over = false;
    const auto focused = Desktop::focusState()->window();
    // A drag-and-drop in flight never changes the answer, whatever it hovers.
    if (!focused || (PROTO::data && PROTO::data->dndActive()))
        return over;
    if (focused == fs || focused->m_monitor != pMonitor)
        return over = false;
    return over = focused->m_workspace == fs->m_workspace || mw_pinned(focused);
}

// True while a top layer on the monitor has a popup open, e.g. the dock's
// applications menu opened from its shortcut over a fullscreen window.
static bool top_layer_popup_open(PHLMONITOR pMonitor) {
    TRACY_ZONE;
    for (auto const& ref : pMonitor->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_TOP]) {
        const auto ls = ref.lock();
        if (ls && ls->popupMappedTreeSize() > 0)
            return true;
    }
    return false;
}

// A fullscreen window fades the top layers (the dock) out and makes them
// unfocusable. Overview and show desktop hide that window, and a window
// focused above it or an open popup of a top layer means the user left it, so the top layers are lifted above
// fullscreen for as long as any of those hold. The core drops the flag
// whenever fullscreen state changes, so it is reapplied per frame.
static void sync_top_layers_over_fullscreen(PHLMONITOR pMonitor) {
    TRACY_ZONE;
    static std::vector<PHLLSREF> lifted;
    const bool over = window_focused_over_fullscreen(pMonitor);
    const bool want = over || overview::is_showing() || show_desktop::is_opened() || top_layer_popup_open(pMonitor);
    if (!want && lifted.empty())
        return;

    if (want) {
        for (auto const& ref : pMonitor->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_TOP]) {
            const auto ls = ref.lock();
            if (!ls)
                continue;
            const bool ours = std::ranges::any_of(lifted, [&](const auto& l) { return l.lock() == ls; });
            if (!ours && (ls->m_flags & Desktop::View::LAYER_FLAG_ABOVE_FULLSCREEN))
                continue; // already allowed above fullscreen by the compositor
            if (!ours)
                lifted.emplace_back(ls);
            ls->m_flags |= Desktop::View::LAYER_FLAG_ABOVE_FULLSCREEN;
            if (ls->alpha()[Desktop::View::LS_ALPHA_FADE]->goal() != 1.F)
                *ls->alpha()[Desktop::View::LS_ALPHA_FADE] = 1.F;
        }
        return;
    }

    // Release only this monitor's layers; other monitors decide for themselves.
    std::erase_if(lifted, [&](const auto& ref) {
        const auto ls = ref.lock();
        if (!ls)
            return true;
        const auto m = ls->m_monitor.lock();
        if (m && m != pMonitor)
            return false;
        ls->m_flags &= ~Desktop::View::LAYER_FLAG_ABOVE_FULLSCREEN;
        if (!m || ls->m_layer != ZWLR_LAYER_SHELL_V1_LAYER_TOP)
            return true;
        const bool covered = Fullscreen::controller()->hasFullscreen(m, true) && Fullscreen::controller()->getFullscreenModes(m, true).internal == Fullscreen::FSMODE_FULLSCREEN;
        *ls->alpha()[Desktop::View::LS_ALPHA_FADE] = covered ? 0.F : 1.F;
        return true;
    });
}

//  We add 2 more render stages
//     Event::bus()->m_events.render.stage.emit((eRenderStage) STAGE::RENDER_POST_CURSOR);
void ourRenderMonitor(PHLMONITOR pMonitor, bool commit) {
    TRACY_ZONE;
    auto tis = g_pHyprRenderer.get();
    if (tis->m_renderingMonitor || tis->context().active() || !pMonitor)
        return;

    sync_top_layers_over_fullscreen(pMonitor);

    // Hooks outside a render session must not re-enter monitor orchestration.
    tis->m_renderingMonitor = true;
    const Hyprutils::Utils::CScopeGuard                                     monitorRenderGuard([tis] { tis->m_renderingMonitor = false; });

    static std::chrono::high_resolution_clock::time_point renderStart        = std::chrono::high_resolution_clock::now();
    static std::chrono::high_resolution_clock::time_point renderStartOverlay = std::chrono::high_resolution_clock::now();
    static std::chrono::high_resolution_clock::time_point endRenderOverlay   = std::chrono::high_resolution_clock::now();

    static auto                                           PDEBUGOVERLAY       = CConfigValue<Config::INTEGER>("debug:overlay");
    static auto                                           PDAMAGETRACKINGMODE = CConfigValue<Config::INTEGER>("debug:damage_tracking");
    static auto                                           PDAMAGEBLINK        = CConfigValue<Config::INTEGER>("debug:damage_blink");
    static auto                                           PSOLDAMAGE          = CConfigValue<Config::INTEGER>("debug:render_solitary_wo_damage");
    static auto                                           PVFR                = CConfigValue<Config::INTEGER>("debug:vfr");

    static int                                            damageBlinkCleanup = 0; // because double-buffered

    const float                                           ZOOMFACTOR = pMonitor->m_cursorZoom->value();

    if (pMonitor->m_pixelSize.x < 1 || pMonitor->m_pixelSize.y < 1) {
        LOG(Log::ERR, "Refusing to render a monitor because of an invalid pixel size: {}", pMonitor->m_pixelSize);
        return;
    }

    if (!*PDAMAGEBLINK)
        damageBlinkCleanup = 0;

    if (*PDEBUGOVERLAY == 1) {
        renderStart = std::chrono::high_resolution_clock::now();
        Debug::overlay()->frameData(pMonitor);
    }

    if (!g_pCompositor->m_sessionActive)
        return;

    Event::bus()->m_events.render.preChecks.emit(pMonitor);

    if (Animation::mgr())
        Animation::mgr()->frameTick();

    {
        static bool once = true;
        if (once) {
            Event::bus()->m_events.start.emit();
            once = false;
        }
    }

    if (pMonitor->m_scheduledRecalc) {
        pMonitor->m_scheduledRecalc = false;
        if (pMonitor->m_activeWorkspace) // might be missing (mirror)
            pMonitor->m_activeWorkspace->space()->recalculate(Layout::RECALCULATE_REASON_RENDER_MONITOR);
    }

    // needsFrame can be cleared by commits that didnt consume our damage like a
    // commit while a pageflip was in flight, so pending damage must keep the frame alive.
    if (!pMonitor->m_output->needsFrame && pMonitor->m_forceFullFrames == 0 && !pMonitor->m_damage.hasChanged())
        return;

    if (!pMonitor->m_commitCoordinator->canBeginFrame()) {
        pMonitor->m_pendingFrame = true;
        return;
    }

    // tearing and DS first
    bool       shouldTear              = pMonitor->updateTearing();
    const bool canAttemptDirectScanout = pMonitor->canAttemptDirectScanoutFast();
    const auto presentationMode =
        shouldTear ? Aquamarine::eOutputPresentationMode::AQ_OUTPUT_PRESENTATION_IMMEDIATE : Aquamarine::eOutputPresentationMode::AQ_OUTPUT_PRESENTATION_VSYNC;
    if (pMonitor->m_output->state->state().presentationMode != presentationMode)
        pMonitor->m_output->state->setPresentationMode(presentationMode);

    if (canAttemptDirectScanout) {
        tis->handleFullscreenSettings(pMonitor);
        if (pMonitor->attemptDirectScanout()) {
            return;
        } else if (!pMonitor->m_lastScanout.expired() || pMonitor->m_directScanoutIsActive)
            pMonitor->handleDSleave();
    }

    Event::bus()->m_events.render.pre.emit(pMonitor);

    const auto NOW = Time::steadyNow();

    if (!tis->shouldRenderMonitor(pMonitor) && damageBlinkCleanup == 0)
        return;

    if (*PDAMAGETRACKINGMODE == -1) {
        LOG(Log::CRIT, "Damage tracking mode -1 ????");
        return;
    }

    Event::bus()->m_events.render.stage.emit({RENDER_PRE, pMonitor, std::nullopt});

    pMonitor->m_renderingActive = true;
    Hyprutils::Utils::CScopeGuard renderingGuard([pMonitor] { pMonitor->m_renderingActive = false; });

    // Most frames have no fading-out windows or layers for this monitor.
    if (!Desktop::fadingOutState()->fadeouts().empty())
        Desktop::fadingOutState()->cleanupForMonitor(pMonitor);

    // TODO: this is getting called with extents being 0,0,0,0 should it be?
    // potentially can save on resources.

    TRACY_GPU_ZONE("Render");

    static bool zoomLock = false;
    if (zoomLock && ZOOMFACTOR == 1.f) {
        Pointer::mgr()->unlockSoftwareAll();
        zoomLock = false;
    } else if (!zoomLock && ZOOMFACTOR != 1.f) {
        Pointer::mgr()->lockSoftwareAll();
        zoomLock = true;
    }

    Render::SRenderOptions renderOptions;
    renderOptions.mouseZoomFactor = Monitor::CMonitorZoomController::zoomFactor(ZOOMFACTOR, pMonitor->m_zoomAnimProgress->value(),
                                                                                pMonitor == State::monitorState()->query().vec(Pointer::mgr()->untransformedPosition()).run());

    if (pMonitor->m_zoomAnimProgress->value() != 1) {
        renderOptions.mouseZoomUseMouse  = false;
        renderOptions.useNearestNeighbor = false;
    }

    const bool                                        ZOOM_DAMAGE_ENTIRE = pMonitor->m_zoomController.shouldDamageEntire(renderOptions.mouseZoomFactor);

    CRegion                                           damage, finalDamage;
    std::optional<Monitor::CDamageRing::CTransaction> damageTransaction;
    if (!tis->beginRender(pMonitor, damage, Render::RENDER_MODE_NORMAL, {}, nullptr, false, renderOptions, &damageTransaction)) {
        LOG(Log::ERR, "renderer: couldn't beginRender()!");
        return;
    }
    const auto frameRenderStart = std::chrono::steady_clock::now();
    bool              finishing = false;
    const Hyprutils::Utils::CScopeGuard cleanup([&] {
        if (!finishing)
            tis->abortRender();
    });

    // if we have no tracking or full tracking, invalidate the entire monitor
    if (*PDAMAGETRACKINGMODE == Render::DAMAGE_TRACKING_NONE || *PDAMAGETRACKINGMODE == Render::DAMAGE_TRACKING_MONITOR || pMonitor->m_forceFullFrames > 0 || damageBlinkCleanup > 0 ||
        ZOOM_DAMAGE_ENTIRE)
        damage = {0, 0, sc<int>(pMonitor->m_transformedSize.x) * 10, sc<int>(pMonitor->m_transformedSize.y) * 10};

    finalDamage = damage;

    auto& ctx = tis->context();
    // update damage in renderdata as we modified it
    tis->setDamage(ctx, damage, finalDamage);

    if (pMonitor->m_forceFullFrames > 0) {
        pMonitor->m_forceFullFrames -= 1;
        if (pMonitor->m_forceFullFrames > 10)
            pMonitor->m_forceFullFrames = 0;
    }

    Event::bus()->m_events.render.stage.emit({RENDER_BEGIN, pMonitor, ctx});

    bool renderCursor = true;

    // The solitary shortcut renders only the fullscreen window and skips the
    // monitor scene. With the plugin's whitelisted rendering (overview, show
    // desktop, snap assist) the fullscreen window is hidden by the whitelist,
    // so the scene must still run or nothing paints on the monitor at all.
    if (pMonitor->m_solitaryClient && !hypriso->whitelist_on && (!finalDamage.empty() || *PSOLDAMAGE))
        tis->renderWindow(ctx, pMonitor->m_solitaryClient.lock(), pMonitor, pMonitor->m_solitaryClient->presentation().renderPresentation(), NOW, false,
                     Render::RENDER_PASS_MAIN /* solitary = no popups */);
    else if (!finalDamage.empty()) {
        const bool    IS_MIRROR = pMonitor->isMirror();
        Render::CMonitorScene scene(pMonitor);
        scene.draw(ctx, NOW);

        if (IS_MIRROR)
            renderCursor = false;
        else {
            if (pMonitor == Desktop::focusState()->monitor()) {
                Notification::overlay()->draw(ctx, pMonitor);
                ErrorOverlay::overlay()->draw(ctx);
            }

            // for drawing the debug overlay
            if (!State::monitorState()->monitors().empty() && pMonitor == State::monitorState()->monitors().front() && *PDEBUGOVERLAY == 1) {
                renderStartOverlay = std::chrono::high_resolution_clock::now();
                Debug::overlay()->draw(ctx);
                endRenderOverlay = std::chrono::high_resolution_clock::now();
            }

            if (*PDAMAGEBLINK && damageBlinkCleanup == 0) {
                CRectPassElement::SRectData data;
                data.box   = {0, 0, pMonitor->m_transformedSize.x, pMonitor->m_transformedSize.y};
                data.color = CHyprColor(1.0, 0.0, 1.0, 100.0 / 255.0);
                ctx.m_pass.add(makeUnique<CRectPassElement>(data));
                damageBlinkCleanup = 1;
            } else if (*PDAMAGEBLINK) {
                damageBlinkCleanup++;
                if (damageBlinkCleanup > 3)
                    damageBlinkCleanup = 0;
            }
        }
    } else if (!pMonitor->isMirror()) {
        if (pMonitor->m_activeWorkspace)
            tis->sendFrameEventsToWorkspace(pMonitor, pMonitor->m_activeWorkspace, NOW);
        if (pMonitor->m_activeSpecialWorkspace)
            tis->sendFrameEventsToWorkspace(pMonitor, pMonitor->m_activeSpecialWorkspace, NOW);
    }

    renderCursor = renderCursor && tis->shouldRenderCursor();

    Event::bus()->m_events.render.stage.emit({sc<eRenderStage>(STAGE::RENDER_PRE_CURSOR), pMonitor, ctx});

    if (renderCursor) {
        TRACY_GPU_ZONE("RenderCursor");
        Pointer::mgr()->renderSoftwareCursorsFor(ctx, pMonitor->m_self.lock(), NOW, ctx.m_data.damage);
    }

    Event::bus()->m_events.render.stage.emit({sc<eRenderStage>(STAGE::RENDER_POST_CURSOR), pMonitor, ctx});

    if (pMonitor->m_dpmsBlackOpacity->value() != 0.F) {
        // render the DPMS black if we are animating
        CRectPassElement::SRectData data;
        data.box   = {0, 0, pMonitor->m_transformedSize.x, pMonitor->m_transformedSize.y};
        data.color = Colors::BLACK.modifyA(pMonitor->m_dpmsBlackOpacity->value());
        ctx.m_pass.add(makeUnique<CRectPassElement>(data));
    }

    Event::bus()->m_events.render.stage.emit({RENDER_LAST_MOMENT, pMonitor, ctx});

    finishing               = true;
    const auto renderResult = tis->endRender();
    {
        const double frameMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - frameRenderStart).count();
        for (auto hm : hyprmonitors) {
            if (hm->m == pMonitor) {
                hm->smoothed_render_ms = hm->smoothed_render_ms <= 0.0
                    ? frameMs
                    : hm->smoothed_render_ms * 0.75 + frameMs * 0.25;
                break;
            }
        }
    }

    TRACY_GPU_COLLECT;

    CRegion    frameDamage{renderResult.finalDamage};

    const auto TRANSFORM = Math::invertTransform(pMonitor->m_transform);
    frameDamage.transform(Math::wlTransformToHyprutils(TRANSFORM), pMonitor->m_transformedSize.x, pMonitor->m_transformedSize.y);

    if (*PDAMAGETRACKINGMODE == Render::DAMAGE_TRACKING_NONE || *PDAMAGETRACKINGMODE == Render::DAMAGE_TRACKING_MONITOR)
        frameDamage.add(0, 0, sc<int>(pMonitor->m_transformedSize.x), sc<int>(pMonitor->m_transformedSize.y));

    if (*PDAMAGEBLINK)
        frameDamage.add(damage);

    Event::bus()->m_events.render.stage.emit({RENDER_POST, pMonitor, std::nullopt});

    pMonitor->m_output->state->addDamage(frameDamage);
    bool submitted = true;
    if (commit)
        submitted = tis->commitPendingAndDoExplicitSync(pMonitor, std::move(damageTransaction), renderResult.finalDamage);
    else {
        if (damageTransaction)
            damageTransaction->commit();
        pMonitor->m_commitCoordinator->stageRenderedDamage(renderResult.finalDamage, pMonitor->needsACopyFB());
    }

    if (shouldTear && submitted)
        pMonitor->m_tearingState.busy = true;

    if (*PDAMAGEBLINK || *PVFR == 0 || pMonitor->m_pendingFrame)
        pMonitor->scheduleFrame(Aquamarine::IOutput::AQ_SCHEDULE_RENDER_MONITOR);

    pMonitor->m_pendingFrame = false;

    if (*PDEBUGOVERLAY == 1) {
        const float durationUs = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::high_resolution_clock::now() - renderStart).count() / 1000.f;
        Debug::overlay()->renderData(pMonitor, durationUs);

        if (pMonitor == State::monitorState()->monitors().front()) {
            const float noOverlayUs = durationUs - std::chrono::duration_cast<std::chrono::nanoseconds>(endRenderOverlay - renderStartOverlay).count() / 1000.f;
            Debug::overlay()->renderDataNoOverlay(pMonitor, noOverlayUs);
        } else
            Debug::overlay()->renderDataNoOverlay(pMonitor, durationUs);
    }
}

void HyprIso::screenshot_monitor(int mon) {
    TRACY_ZONE;
    for (auto h : hyprmonitors) {
        if (h->id == mon) {
            if (!h->monfb)
                h->monfb = g_pHyprRenderer->createFB();
            ::screenshot_monitor(h->monfb, h->m);
            h->mon_size.x = h->m->m_transformedSize.x;
            h->mon_size.y = h->m->m_transformedSize.y;
        }
    }
}

void HyprIso::save_window_to_png(int cid, bool decorations, std::string output_path) {
    TRACY_ZONE;
    for (auto hm : hyprwindows) {
        if (!hm || hm->id != cid)
            continue;

        if (!hm->deco_fb || !hm->deco_fb->isAllocated()) {
            LOG(Log::ERR, "save_monitor_to_png: monitor {} has no framebuffer", cid);
            return;
        }

        const int w = static_cast<int>(hm->deco_fb->m_size.x);
        const int h = static_cast<int>(hm->deco_fb->m_size.y);
        if (w <= 0 || h <= 0) {
            LOG(Log::ERR, "save_monitor_to_png: monitor {} framebuffer has invalid size {}x{}", cid, w, h);
            return;
        }

        Render::GL::g_pHyprOpenGL->makeEGLCurrent();

        GLint previousReadFB = 0;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previousReadFB);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, ((Render::GL::CGLFramebuffer *)hm->deco_fb.get())->getFBID());

        const size_t rgbaPixelsSize = static_cast<size_t>(w) * h * 4;
        auto rgbaPixels = std::unique_ptr<uint8_t[]>(new uint8_t[rgbaPixelsSize]);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgbaPixels.get());
        glPixelStorei(GL_PACK_ALIGNMENT, 4);

        glBindFramebuffer(GL_READ_FRAMEBUFFER, previousReadFB);

        const GLenum glErr = glGetError();
        if (glErr != GL_NO_ERROR) {
            LOG(Log::ERR, "save_monitor_to_png: glReadPixels failed for monitor {} with GL error 0x{:x}", cid, static_cast<int>(glErr));
            return;
        }

        const int cairoStride = cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32, w);

        spawn_png_writer([rgbaPixels = std::move(rgbaPixels), w, h, cid, cairoStride, outputPath = std::move(output_path)]() mutable {
            const size_t cairoPixelsSize = static_cast<size_t>(cairoStride) * h;
            auto cairoPixels = std::unique_ptr<uint8_t[]>(new uint8_t[cairoPixelsSize]);
            std::memset(cairoPixels.get(), 0, cairoPixelsSize);

            // Convert + flip vertically in ONE pass.
            for (int y = 0; y < h; ++y) {
                auto* dst = reinterpret_cast<uint32_t*>(cairoPixels.get() + static_cast<size_t>(y) * cairoStride);
                const int srcY = y;

                for (int x = 0; x < w; ++x) {
                    const size_t src = (static_cast<size_t>(srcY) * w + x) * 4;

                    const uint8_t r = rgbaPixels[src + 0];
                    const uint8_t g = rgbaPixels[src + 1];
                    const uint8_t b = rgbaPixels[src + 2];
                    const uint8_t a = rgbaPixels[src + 3];

                    // Premultiply alpha for Cairo ARGB32.
                    const uint32_t pr = (static_cast<uint32_t>(r) * a + 127) / 255;
                    const uint32_t pg = (static_cast<uint32_t>(g) * a + 127) / 255;
                    const uint32_t pb = (static_cast<uint32_t>(b) * a + 127) / 255;

                    dst[x] = (static_cast<uint32_t>(a) << 24) |
                             (pr << 16) |
                             (pg << 8)  |
                             pb;
                }
            }

            cairo_surface_t* surface = cairo_image_surface_create_for_data(
                cairoPixels.get(),
                CAIRO_FORMAT_ARGB32,
                w,
                h,
                cairoStride
            );

            if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
                LOG(Log::ERR, "save_monitor_to_png: failed to create cairo surface for monitor {}", cid);
                cairo_surface_destroy(surface);
                return;
            }

            std::filesystem::path outPath(outputPath);
            std::error_code ec;

            if (outPath.has_parent_path())
                std::filesystem::create_directories(outPath.parent_path(), ec);

            if (ec) {
                LOG(Log::ERR, "save_monitor_to_png: failed to create parent directories for {}: {}", outputPath, ec.message());
                cairo_surface_destroy(surface);
                return;
            }

            const auto writeStatus = cairo_surface_write_to_png(surface, outputPath.c_str());
            cairo_surface_destroy(surface);

            if (writeStatus != CAIRO_STATUS_SUCCESS) {
                LOG(Log::ERR, "save_monitor_to_png: failed to write PNG to {} for monitor {}", outputPath, cid);
                return;
            }
        });

        return;
    }

    LOG(Log::ERR, "save_monitor_to_png: monitor {} not found", cid);
}

void HyprIso::save_monitor_to_png(int mon, std::string output_path, Bounds region, std::function<void()> on_saved) {
    TRACY_ZONE;
    for (auto hm : hyprmonitors) {
        if (!hm || hm->id != mon)
            continue;

        if (!hm->monfb || !hm->monfb->isAllocated()) {
            LOG(Log::ERR, "save_monitor_to_png: monitor {} has no framebuffer", mon);
            return;
        }

        const int framebufferW = static_cast<int>(hm->monfb->m_size.x);
        const int framebufferH = static_cast<int>(hm->monfb->m_size.y);
        if (framebufferW <= 0 || framebufferH <= 0) {
            LOG(Log::ERR, "save_monitor_to_png: monitor {} framebuffer has invalid size {}x{}", mon, framebufferW, framebufferH);
            return;
        }

        int readX = 0;
        int readY = 0;
        int readW = framebufferW;
        int readH = framebufferH;

        if (!(region.w == 0 && region.h == 0)) {
            if (region.w <= 0 || region.h <= 0) {
                LOG(Log::ERR, "save_monitor_to_png: monitor {} crop region has invalid size {}x{}", mon, region.w, region.h);
                return;
            }

            const int regionLeft   = static_cast<int>(std::floor(region.x));
            const int regionTop    = static_cast<int>(std::floor(region.y));
            const int regionRight  = static_cast<int>(std::ceil(region.x + region.w));
            const int regionBottom = static_cast<int>(std::ceil(region.y + region.h));

            readX = std::max(0, regionLeft);
            readY = std::max(0, regionTop);
            const int clampedRight  = std::min(framebufferW, regionRight);
            const int clampedBottom = std::min(framebufferH, regionBottom);

            readW = clampedRight - readX;
            readH = clampedBottom - readY;

            if (readW <= 0 || readH <= 0) {
                LOG(Log::ERR, "save_monitor_to_png: monitor {} crop region ({}, {}, {}, {}) is outside framebuffer {}x{}", mon, region.x, region.y, region.w, region.h,
                    framebufferW, framebufferH);
                return;
            }
        }

        Render::GL::g_pHyprOpenGL->makeEGLCurrent();

        GLint previousReadFB = 0;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previousReadFB);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, ((Render::GL::CGLFramebuffer *)hm->monfb.get())->getFBID());

        const size_t rgbaPixelsSize = static_cast<size_t>(readW) * readH * 4;
        auto rgbaPixels = std::unique_ptr<uint8_t[]>(new uint8_t[rgbaPixelsSize]);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(readX, readY, readW, readH, GL_RGBA, GL_UNSIGNED_BYTE, rgbaPixels.get());
        glPixelStorei(GL_PACK_ALIGNMENT, 4);

        glBindFramebuffer(GL_READ_FRAMEBUFFER, previousReadFB);

        const GLenum glErr = glGetError();
        if (glErr != GL_NO_ERROR) {
            LOG(Log::ERR, "save_monitor_to_png: glReadPixels failed for monitor {} with GL error 0x{:x}", mon, static_cast<int>(glErr));
            return;
        }

        const int cairoStride = cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32, readW);

        spawn_png_writer([rgbaPixels = std::move(rgbaPixels), readW, readH, mon, cairoStride, outputPath = std::move(output_path), on_saved = std::move(on_saved)]() mutable {
            const size_t cairoPixelsSize = static_cast<size_t>(cairoStride) * readH;
            auto cairoPixels = std::unique_ptr<uint8_t[]>(new uint8_t[cairoPixelsSize]);
            std::memset(cairoPixels.get(), 0, cairoPixelsSize);

            // Convert + flip vertically in ONE pass.
            for (int y = 0; y < readH; ++y) {
                auto* dst = reinterpret_cast<uint32_t*>(cairoPixels.get() + static_cast<size_t>(y) * cairoStride);
                const int srcY = y;

                for (int x = 0; x < readW; ++x) {
                    const size_t src = (static_cast<size_t>(srcY) * readW + x) * 4;

                    const uint8_t r = rgbaPixels[src + 0];
                    const uint8_t g = rgbaPixels[src + 1];
                    const uint8_t b = rgbaPixels[src + 2];
                    const uint8_t a = rgbaPixels[src + 3];

                    // Premultiply alpha for Cairo ARGB32.
                    const uint32_t pr = (static_cast<uint32_t>(r) * a + 127) / 255;
                    const uint32_t pg = (static_cast<uint32_t>(g) * a + 127) / 255;
                    const uint32_t pb = (static_cast<uint32_t>(b) * a + 127) / 255;

                    dst[x] = (static_cast<uint32_t>(a) << 24) |
                             (pr << 16) |
                             (pg << 8)  |
                             pb;
                }
            }

            cairo_surface_t* surface = cairo_image_surface_create_for_data(
                cairoPixels.get(),
                CAIRO_FORMAT_ARGB32,
                readW,
                readH,
                cairoStride
            );

            if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
                LOG(Log::ERR, "save_monitor_to_png: failed to create cairo surface for monitor {}", mon);
                cairo_surface_destroy(surface);
                return;
            }

            std::filesystem::path outPath(outputPath);
            std::error_code ec;

            if (outPath.has_parent_path())
                std::filesystem::create_directories(outPath.parent_path(), ec);

            if (ec) {
                LOG(Log::ERR, "save_monitor_to_png: failed to create parent directories for {}: {}", outputPath, ec.message());
                cairo_surface_destroy(surface);
                return;
            }

            const auto writeStatus = cairo_surface_write_to_png(surface, outputPath.c_str());
            cairo_surface_destroy(surface);

            if (writeStatus != CAIRO_STATUS_SUCCESS) {
                LOG(Log::ERR, "save_monitor_to_png: failed to write PNG to {} for monitor {}", outputPath, mon);
                return;
            }
            if (on_saved)
                on_saved();
        });

        return;
    }

    LOG(Log::ERR, "save_monitor_to_png: monitor {} not found", mon);
}

RGBA HyprIso::colorpick_monitor(int mon, Bounds mouse) {
    TRACY_ZONE;
    RGBA color = {0, 0, 0, 1};

    for (auto hm : hyprmonitors) {
        if (!hm || hm->id != mon)
            continue;

        if (!hm->monfb || !hm->monfb->isAllocated()) {
            LOG(Log::ERR, "colorpick_monitor: monitor {} has no framebuffer", mon);
            return color;
        }

        const int framebufferW = static_cast<int>(hm->monfb->m_size.x);
        const int framebufferH = static_cast<int>(hm->monfb->m_size.y);
        if (framebufferW <= 0 || framebufferH <= 0) {
            LOG(Log::ERR, "colorpick_monitor: monitor {} framebuffer has invalid size {}x{}", mon, framebufferW, framebufferH);
            return color;
        }

        const Bounds monitorBounds = bounds_monitor(mon);
        const float  sFactor       = scale(mon);
        int          readX         = static_cast<int>(std::round((mouse.x - monitorBounds.x) * sFactor));
        int          readY         = static_cast<int>(std::round((mouse.y - monitorBounds.y) * sFactor));

        readX = std::clamp(readX, 0, framebufferW - 1);
        readY = std::clamp(readY, 0, framebufferH - 1);

        Render::GL::g_pHyprOpenGL->makeEGLCurrent();

        GLint previousReadFB = 0;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previousReadFB);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, ((Render::GL::CGLFramebuffer *)hm->monfb.get())->getFBID());

        uint8_t pixel[4] = {0, 0, 0, 255};
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(readX, readY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);

        glBindFramebuffer(GL_READ_FRAMEBUFFER, previousReadFB);

        const GLenum glErr = glGetError();
        if (glErr != GL_NO_ERROR) {
            LOG(Log::ERR, "colorpick_monitor: glReadPixels failed for monitor {} with GL error 0x{:x}", mon, static_cast<int>(glErr));
            return color;
        }

        color.r = pixel[0] / 255.0;
        color.g = pixel[1] / 255.0;
        color.b = pixel[2] / 255.0;
        color.a = pixel[3] / 255.0;
        return color;
    }

    LOG(Log::ERR, "colorpick_monitor: monitor {} not found", mon);
    return color;
}

void HyprIso::draw_monitor(int mon, Bounds b, Bounds uvBounds) {
    TRACY_ZONE;
    for (auto hm : hyprmonitors) {
        if (hm->id != mon)
            continue;
        if (!hm->monfb)
            continue;
        if (!hm->monfb->getTexture())
            return;
        bool clip = hypriso->clip;
        Bounds clipbox = hypriso->clipbox;
        if (clip && !tocbox(clipbox).overlaps(tocbox(b))) {
            return;
        }
        AnyPass::AnyData anydata([hm, mon, b, clip, clipbox, uvBounds](AnyPass* pass, Render::CRenderContext& ctx) {
            auto roundingPower = 2.0f;
            auto cornermask = 0;
            if (!hm->monfb)
                return;
            auto tex = hm->monfb->getTexture();
            if (!tex)
                return;
            auto box = tocbox(b);

            Render::GL::CHyprOpenGLImpl::STextureRenderData data;
            data.allowCustomUV = true;

            data.round = 0.0;
            data.roundingPower = roundingPower;
            data.a = 1.0;
            data.noAA = true;

            bool useCustomUV = uvBounds.x != 0 || uvBounds.y != 0 || uvBounds.w != 0 || uvBounds.h != 0;
            if (useCustomUV) {
                const double framebufferW = hm->monfb->m_size.x;
                const double framebufferH = hm->monfb->m_size.y;
                if (framebufferW > 0.0 && framebufferH > 0.0) {
                    const double uvLeft   = std::clamp(uvBounds.x / framebufferW, 0.0, 1.0);
                    const double uvTop    = std::clamp(uvBounds.y / framebufferH, 0.0, 1.0);
                    const double uvRight  = std::clamp((uvBounds.x + uvBounds.w) / framebufferW, 0.0, 1.0);
                    const double uvBottom = std::clamp((uvBounds.y + uvBounds.h) / framebufferH, 0.0, 1.0);

                    data.primarySurfaceUVTopLeft                                  = Vector2D(uvLeft, uvTop);
                    data.primarySurfaceUVBottomRight                              = Vector2D(uvRight, uvBottom);
                    g_pHyprRenderer->context().m_data.primarySurfaceUVTopLeft     = Vector2D(uvLeft, uvTop);
                    g_pHyprRenderer->context().m_data.primarySurfaceUVBottomRight = Vector2D(uvRight, uvBottom);
                } else {
                    data.primarySurfaceUVTopLeft                                  = Vector2D(0, 0);
                    data.primarySurfaceUVBottomRight                              = Vector2D(1, 1);
                    g_pHyprRenderer->context().m_data.primarySurfaceUVTopLeft     = Vector2D(0, 0);
                    g_pHyprRenderer->context().m_data.primarySurfaceUVBottomRight = Vector2D(1, 1);
                }
            } else {
                data.primarySurfaceUVTopLeft                                  = Vector2D(0, 0);
                data.primarySurfaceUVBottomRight                              = Vector2D(1, 1);
                g_pHyprRenderer->context().m_data.primarySurfaceUVTopLeft     = Vector2D(0, 0);
                g_pHyprRenderer->context().m_data.primarySurfaceUVBottomRight = Vector2D(1, 1);
            }
            set_rounding(cornermask);
            if (clip)
                g_pHyprRenderer->context().m_data.clipBox = clip_box_for_current_pass(tocbox(clipbox));
            tex->bind();
            tex->setTexParameter(GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            tex->setTexParameter(GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            Render::GL::g_pHyprOpenGL->renderTexture(g_pHyprRenderer->context(), tex, box, data);
            set_rounding(0);
            g_pHyprRenderer->context().m_data.primarySurfaceUVTopLeft     = Vector2D(-1, -1);
            g_pHyprRenderer->context().m_data.primarySurfaceUVBottomRight = Vector2D(-1, -1);
            if (clip)
                g_pHyprRenderer->context().m_data.clipBox = tocbox(Bounds());
        });
        set_anypass_cull_box(anydata, tocbox(b), clip, clipbox);
        Render::IHyprRenderer::addPassElement(g_pHyprRenderer->context(), makeUnique<AnyPass>(std::move(anydata)));
    }
}

int HyprIso::window_from_mouse() {
    TRACY_ZONE;
    PHLWINDOW w = get_window_from_mouse();
    if (w) {
        for (auto h : hyprwindows)
            if (h->w == w)
                return h->id;
    }
    return -1;
};

static std::string monitor_mode_from_rule(const Config::CMonitorRule& rule) {
    TRACY_ZONE;
    if (rule.m_resolution.x == -1) {
        if (rule.m_resolution.y == -1)
            return "highrr";
        if (rule.m_resolution.y == -2)
            return "highres";
        if (rule.m_resolution.y == -3)
            return "maxwidth";
    }

    if (rule.m_resolution.x > 0 && rule.m_resolution.y > 0)
        return std::format("{}x{}@{:.2f}", sc<int>(rule.m_resolution.x), sc<int>(rule.m_resolution.y), rule.m_refreshRate);

    return "preferred";
}

// NTransferFunction::toString is backed by an unordered_map that contains
// multiple names per value, so it can return e.g. "3" instead of "srgb".
// Use an explicit mapping so generated configs keep their readable names.
static std::string monitor_sdr_eotf_name(NTransferFunction::eTF tf) {
    TRACY_ZONE;
    switch (tf) {
        case NTransferFunction::TF_DEFAULT: return "default";
        case NTransferFunction::TF_AUTO: return "auto";
        case NTransferFunction::TF_SRGB: return "srgb";
        case NTransferFunction::TF_GAMMA22: return "gamma22";
        case NTransferFunction::TF_FORCED_GAMMA22: return "gamma22force";
    }
    return "default";
}

// Builds a full monitor config from the currently active rule. This keeps a
// monitor's existing mode, layout and color settings intact when the dock
// only wants to toggle its mirror or disabled state.
static MylarMonitor monitor_config_for_output(const std::string& output) {
    TRACY_ZONE;
    auto existing = std::ranges::find(set->monitors, output, &MylarMonitor::output);
    if (existing != set->monitors.end())
        return *existing;

    MylarMonitor config;
    config.output = output;

    for (const auto& m : State::monitorState()->allMonitors()) {
        if (!m || m->m_name != output)
            continue;

        const auto& rule = m->m_activeMonitorRule;
        config.mode      = monitor_mode_from_rule(rule);
        config.scale     = rule.m_scale < 0 ? "auto" : std::format("{}", rule.m_scale);
        config.transform = sc<int>(rule.m_transform);

        if (rule.m_offset == Vector2D{-INT32_MAX, -INT32_MAX})
            config.position = "auto";
        else
            config.position = std::format("{}x{}", sc<int>(rule.m_offset.x), sc<int>(rule.m_offset.y));

        config.bitdepth            = rule.m_enable10bit ? 10 : 8;
        config.cm                  = NCMType::toString(rule.m_cmType);
        config.sdr_eotf            = monitor_sdr_eotf_name(rule.m_sdrEotf);
        // -1 means "not specified" and keeps Hyprland's global VRR behavior.
        config.vrr                 = rule.m_vrr.value_or(-1);
        config.icc                 = rule.m_iccFile;
        config.supports_wide_color = rule.m_supportsWideColor;
        config.supports_hdr        = rule.m_supportsHDR;
        config.sdrbrightness       = rule.m_sdrBrightness;
        config.sdrsaturation       = rule.m_sdrSaturation;
        config.sdr_min_luminance   = rule.m_sdrMinLuminance;
        config.sdr_max_luminance   = rule.m_sdrMaxLuminance;
        config.min_luminance       = rule.m_minLuminance;
        config.max_luminance       = rule.m_maxLuminance;
        config.max_avg_luminance   = rule.m_maxAvgLuminance;

        const int top    = sc<int>(rule.m_reservedArea.top());
        const int right  = sc<int>(rule.m_reservedArea.right());
        const int bottom = sc<int>(rule.m_reservedArea.bottom());
        const int left   = sc<int>(rule.m_reservedArea.left());
        if (top == right && right == bottom && bottom == left)
            config.reserved_area = top;

        break;
    }

    return config;
}

namespace heart {
    void remember_window_positions();
}

static void commit_monitor_change() {
    heart::remember_window_positions();
    settings::load_save_settings(true, set);
    later(100, [](Timer*) { hypriso->reload(); });
}

void monitor_rule_mirror_from_to_toggle(std::string from, std::string to) {
    TRACY_ZONE;
    if (from.empty() || to.empty() || from == to)
        return;

    auto target = std::ranges::find(set->monitors, to, &MylarMonitor::output);
    if (target == set->monitors.end()) {
        set->monitors.push_back(monitor_config_for_output(to));
        target = std::prev(set->monitors.end());
    }

    // Flatten mirror chains so the target mirrors the same output as the
    // source, and break a reverse mirror so we never create a loop.
    std::string mirror_source = from;
    auto        source        = std::ranges::find(set->monitors, from, &MylarMonitor::output);
    if (source != set->monitors.end()) {
        if (source->mirror == to)
            source->mirror.clear();
        else if (!source->mirror.empty())
            mirror_source = source->mirror;
    }

    if (target->mirror == mirror_source) {
        target->mirror.clear();
    } else {
        target->mirror   = mirror_source;
        target->disabled = false;
    }

    commit_monitor_change();
}

void monitor_rule_disable_toggle(std::string from, std::string to) {
    TRACY_ZONE;
    if (to.empty() || from == to)
        return;

    auto target = std::ranges::find(set->monitors, to, &MylarMonitor::output);
    if (target == set->monitors.end()) {
        set->monitors.push_back(monitor_config_for_output(to));
        target = std::prev(set->monitors.end());
    }

    if (target->disabled) {
        target->disabled = false;
    } else {
        target->disabled = true;
        target->mirror.clear();

        // Don't leave another monitor mirroring an output we just disabled.
        for (auto& monitor : set->monitors) {
            if (monitor.mirror == to)
                monitor.mirror.clear();
        }
    }

    commit_monitor_change();
}

int monitor_projection_mode(std::string from, std::string to) {
    TRACY_ZONE;
    auto target = std::ranges::find(set->monitors, to, &MylarMonitor::output);
    if (target == set->monitors.end()) {
        // No saved rule yet: report what the output is doing right now.
        for (auto m : State::monitorState()->allMonitors()) {
            if (m->m_name != to)
                continue;
            if (m->m_activeMonitorRule.m_disabled)
                return MONITOR_PROJECTION_OFF;
            if (m->m_activeMonitorRule.m_mirrorOf == from)
                return MONITOR_PROJECTION_MIRROR;
        }
        return MONITOR_PROJECTION_EXTEND;
    }
    if (target->disabled)
        return MONITOR_PROJECTION_OFF;
    if (!target->mirror.empty()) {
        std::string mirror_source = from;
        auto        source        = std::ranges::find(set->monitors, from, &MylarMonitor::output);
        if (source != set->monitors.end() && !source->mirror.empty())
            mirror_source = source->mirror;
        if (target->mirror == mirror_source)
            return MONITOR_PROJECTION_MIRROR;
    }
    return MONITOR_PROJECTION_EXTEND;
}

void monitor_set_projection_mode(std::string from, std::string to, int mode) {
    TRACY_ZONE;
    if (from.empty() || to.empty() || from == to)
        return;
    if (monitor_projection_mode(from, to) == mode)
        return;

    auto target = std::ranges::find(set->monitors, to, &MylarMonitor::output);
    if (target == set->monitors.end()) {
        set->monitors.push_back(monitor_config_for_output(to));
        target = std::prev(set->monitors.end());
    }

    if (mode == MONITOR_PROJECTION_MIRROR) {
        // Same chain flattening as monitor_rule_mirror_from_to_toggle.
        std::string mirror_source = from;
        auto        source        = std::ranges::find(set->monitors, from, &MylarMonitor::output);
        if (source != set->monitors.end()) {
            if (source->mirror == to)
                source->mirror.clear();
            else if (!source->mirror.empty())
                mirror_source = source->mirror;
        }
        target          = std::ranges::find(set->monitors, to, &MylarMonitor::output);
        target->mirror   = mirror_source;
        target->disabled = false;
    } else if (mode == MONITOR_PROJECTION_OFF) {
        target->disabled = true;
        target->mirror.clear();
        for (auto& monitor : set->monitors) {
            if (monitor.mirror == to)
                monitor.mirror.clear();
        }
    } else {
        target->disabled = false;
        target->mirror.clear();
    }

    commit_monitor_change();
}

std::vector<MylarMonitorRule> HyprIso::all_monitors() {
    TRACY_ZONE;
    std::vector<MylarMonitorRule> monitors;
    for (auto m : State::monitorState()->allMonitors()) {
        if (m->m_name == "FALLBACK")
            continue;
        MylarMonitorRule rule;
        rule.from = m->m_name;
        rule.to = m->m_name;
        rule.disabled = m->m_activeMonitorRule.m_disabled;
        rule.mirrors  = !m->m_activeMonitorRule.m_mirrorOf.empty();
        monitors.push_back(rule);
    }
    return monitors;
}

bool is_slept(int cid) {
    TRACY_ZONE;
    for (auto sw : slept_windows) {
        if (sw.cid == cid) {
            return true;
        }
    }
    return false;
}

SleptWindow::SleptWindow(int cid, int pid) {
    TRACY_ZONE;
    this->cid = cid;
    this->pid = pid;
    this->time_slept = get_current_time_in_ms();
    this->monitor_id = get_monitor(cid);
}

void set_api(void *api) {
    globals->api = api;
}

bool HyprIso::session_active() {
    return g_pCompositor->m_sessionActive;
}

std::string hyprland_instance_name() {
    return g_pCompositor->m_instanceSignature;
}

std::string last_hyprland_instance_name() {
    return previously_seen_instance_signature;
}

static bool g_nightlight_ctm_initialized = false;
static bool g_nightlight_ctm_enabled = false;
static int  g_nightlight_ctm_kelvin = 6500;

// Tanner Helland's Kelvin-to-RGB algorithm (same formula as hyprsunset).
static Mat3x3 matrix_for_kelvin(float temp) {
    TRACY_ZONE;
    float r = 255.F, g = 255.F, b = 255.F;

    temp = std::clamp(temp, 1000.F, 20000.F) / 100.F;

    if (temp <= 66.F) {
        r = 255.F;
        g = std::clamp(99.4708025861 * std::log(temp) - 161.1195681661, 0.0, 255.0);
        if (temp <= 19.F)
            b = 0.F;
        else
            b = std::clamp(std::log(temp - 10.F) * 138.5177312231 - 305.0447927307, 0.0, 255.0);
    } else {
        r = std::clamp(329.698727446 * std::pow(temp - 60.F, -0.1332047592), 0.0, 255.0);
        g = std::clamp(288.1221695283 * std::pow(temp - 60.F, -0.0755148492), 0.0, 255.0);
        b = 255.F;
    }

    return std::array<float, 9>{r / 255.F, 0.F, 0.F, 0.F, g / 255.F, 0.F, 0.F, 0.F, b / 255.F};
}

static void apply_ctm_to_output(PHLMONITOR m, const Mat3x3 &ctm) {
    TRACY_ZONE;
    if (!m)
        return;
    if (PROTO::ctm)
        PROTO::ctm->setCTM(m, ctm);
    else
        m->setCTM(ctm);
}

void apply_nightlight_ctm_to_monitor(PHLMONITOR m) {
    if (!g_nightlight_ctm_enabled)
        return;
    apply_ctm_to_output(m, matrix_for_kelvin((float) g_nightlight_ctm_kelvin));
}

void set_nightlight_ctm(bool enabled, int kelvin) {
    TRACY_ZONE;
    kelvin = std::clamp(kelvin, 1000, 20000);
    if (g_nightlight_ctm_initialized && g_nightlight_ctm_enabled == enabled && (!enabled || g_nightlight_ctm_kelvin == kelvin))
        return;

    g_nightlight_ctm_initialized = true;
    g_nightlight_ctm_enabled = enabled;
    g_nightlight_ctm_kelvin = kelvin;

    const Mat3x3 ctm = enabled ? matrix_for_kelvin((float) kelvin) : Mat3x3::identity();
    for (const auto &m : State::monitorState()->monitors()) {
        apply_ctm_to_output(m, ctm);
    }
}

bool nightlight_ctm_active() {
    TRACY_ZONE;
    for (const auto &m : State::monitorState()->monitors()) {
        if (m && m->m_ctm != Mat3x3::identity())
            return true;
    }
    return false;
}
