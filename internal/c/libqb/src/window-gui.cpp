#include "libqb-common.h"

#include "error_handle.h"
#include "glut-emu.h"
#include "graphics.h"
#include "main-thread.h"
#include "mutex.h"
#include "window.h"
#include <algorithm>
#include <cstring>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#if defined(QB64_LINUX)
// Internal handshake with the X11 backend; no public BASIC/API change.
bool GLUTEmu_DeferInteractiveFrameResize();
extern int32_t autodisplay;
#endif
#if defined(QB64_WINDOWS) || defined(QB64_MACOSX)
extern int32_t autodisplay;
#endif

// GLFW_TODO: Cleanup the naming conventions in this file

int32_t func__exit(int32_t handle, int32_t passed);
void sub__display();
void sub__autodisplay();
int32_t func__autodisplay();
void multiwin_surface_changed(int32_t id, int32_t oldIndex);
void multiwin_screen_freed(int32_t id);
void qbg_screen(int32_t mode, int32_t color_switch, int32_t active_page, int32_t visual_page, int32_t refresh, int32_t passed);

extern int32_t force_display_update;
extern int32_t environment_2d__screen_scaled_width;
extern int32_t environment_2d__screen_scaled_height;

int32_t environment__window_width = 0;
int32_t environment__window_height = 0;
int32_t os_resize_event = 0;
int32_t resize_auto = 0; // 1=_STRETCH, 2=_SMOOTH
int32_t fullscreen_allowedmode = 0;
int32_t fullscreen_allowedsmooth = 0;
int32_t fullscreen_smooth = 0;
bool resize_snapback = true;
int32_t ScreenResizeScale = 0;
int32_t ScreenResize = 0;
int32_t full_screen = 0;      // 0,1(stretched/closest),2(1:1)
int32_t full_screen_set = -1; // 0(windowed),1(stretched/closest),2(1:1)

static int32_t display_x = Window_DefaultWidth;
static int32_t display_y = Window_DefaultHeight;
static bool resize_pending = false;
static int32_t resize_snapback_x = Window_DefaultWidth;
static int32_t resize_snapback_y = Window_DefaultHeight;
static bool resize_event = false;
static int32_t resize_event_x = 0;
static int32_t resize_event_y = 0;
static int32_t display_required_x = Window_DefaultWidth;
static int32_t display_required_y = Window_DefaultHeight;
static bool acceptFileDrop = false;
static int32_t droppedFileIndex = -1;
static std::vector<std::string> droppedFiles;
static int Window_FramebufferWidth = Window_DefaultWidth;
static int Window_FramebufferHeight = Window_DefaultHeight;

static std::pair<int32_t, int32_t> window_size_for_frame(int32_t frame_width, int32_t frame_height) {
    // Every backend already sizes the window in DPI-correct units:
    // - Win32 translates logical client units to native pixels for each resize request.
    // - macOS (Cocoa) client sizes are in points, which the system scales to the display.
    // - Linux (X11) client sizes are physical pixels by design.
    // Multiplying by the content scale here as well scaled $RESIZE:STRETCH/SMOOTH windows twice
    // on macOS Retina displays (a 640x480 screen opened at 1280x960 points = 2560x1920 pixels).
    // A future native Wayland backend may need its own logical-unit policy here.
    return {frame_width, frame_height};
}

static void sync_resize_auto_aspect_constraint() {
    static int32_t last_constraint_enabled = -1;
    static int32_t last_constraint_w = 0;
    static int32_t last_constraint_h = 0;

    const int32_t should_enable = (resize_auto && full_screen == 0 && full_screen_set == -1) ? 1 : 0;
    if (should_enable) {
        const int32_t target_w = display_required_x;
        const int32_t target_h = display_required_y;
        if (target_w > 0 && target_h > 0) {
            if (!last_constraint_enabled || target_w != last_constraint_w || target_h != last_constraint_h) {
                GLUTEmu_WindowSetAspectRatio(target_w, target_h);
                last_constraint_enabled = 1;
                last_constraint_w = target_w;
                last_constraint_h = target_h;
            }
        }
    } else if (last_constraint_enabled != 0) {
        GLUTEmu_WindowSetAspectRatio(-1, -1);
        last_constraint_enabled = 0;
        last_constraint_w = 0;
        last_constraint_h = 0;
    }
}

void GLUT_RESIZE_FUNC(int width, int height) {
    resize_pending = false;

    if ((display_x != width) || (display_y != height)) {
        resize_event_x = width;
        resize_event_y = height;
        resize_event = true;
        display_x = width;
        display_y = height;
        os_resize_event = 1;
        sync_resize_auto_aspect_constraint();
        set_view(VIEW_MODE__UNKNOWN);
    }
}

void GLUT_FRAMEBUFFER_RESIZE_FUNC(int width, int height) {
    Window_FramebufferWidth = width;
    Window_FramebufferHeight = height;
    // A physical-only resize still needs a fresh viewport and presentation
    // of the last frame. Only the window callback produces BASIC resize events.
    os_resize_event = 1;
    set_view(VIEW_MODE__UNKNOWN);
}

#if defined(QB64_LINUX)
// Limit the workaround to manual $RESIZE:ON, where BASIC can react to size events.
// Snapback,
// automatic scaling and fullscreen retain their existing geometry policies.
bool qb64_x11_manual_resize_enabled() {
    return !resize_snapback && !resize_auto && full_screen == 0 && full_screen_set == -1;
}
#endif

void window_update_for_frame(int32_t frame_width, int32_t frame_height) {
    os_resize_event = 0;
    const auto [target_window_width, target_window_height] = window_size_for_frame(frame_width, frame_height);

    if ((full_screen == 0) && (full_screen_set == -1)) {
        display_required_x = frame_width;
        display_required_y = frame_height;

        int32_t framesize_changed = 0;
        if ((display_required_x != resize_snapback_x) || (display_required_y != resize_snapback_y))
            framesize_changed = 1;

        resize_snapback_x = display_required_x;
        resize_snapback_y = display_required_y;

        sync_resize_auto_aspect_constraint();

        if ((target_window_width != display_x) || (target_window_height != display_y)) {
            if (resize_snapback || framesize_changed) {
#if defined(QB64_LINUX)
                // The BASIC frame is already updated. Only defer the native
                // size request while the X11 window manager owns the drag.
                if (!qb64_x11_manual_resize_enabled() || !GLUTEmu_DeferInteractiveFrameResize())
#endif
                {
                    GLUTEmu_WindowResize(target_window_width, target_window_height);
                    GLUTEmu_WindowRefresh();
                    resize_pending = true;
                }
            }
        }
    }

    if (full_screen_set != -1) {
        if (full_screen_set == 0) {
            if (full_screen != 0) {
                GLUTEmu_WindowFullScreen(false);
                GLUTEmu_WindowRefresh();
            }
            full_screen = 0;
            full_screen_set = -1;
        } else {
            if (full_screen == 0) {
                GLUTEmu_WindowFullScreen(true);
            }
            full_screen = full_screen_set;
            full_screen_set = -1;
            resize_pending = false;
        }
    }
}

#if defined(QB64_MACOSX)
bool qb64_mac_center_frame_ready(int width, int height) {
    return width <= 0 || height <= 0 || (display_required_x == width && display_required_y == height);
}
#endif

#if defined(QB64_WINDOWS)
// Like the X11 handshake, this checks the consumed BASIC frame, not the
// native window size. Manual resizing and OS-imposed limits are legitimate.
bool qb64_win_center_frame_ready(int width, int height) {
    return width <= 0 || height <= 0 || (display_required_x == width && display_required_y == height);
}
#endif

#if defined(QB64_LINUX)
// Owner-thread query: the current BASIC frame has reached window_update_for_frame.
// A zero hint means manual display/no frame expectation. Native size completion
// is checked separately by the X11 backend.
bool qb64_x11_center_frame_ready(int width, int height) {
    return width <= 0 || height <= 0 || (display_required_x == width && display_required_y == height);
}

// Main-thread release handler. Recompute from the latest BASIC frame rather
// than retaining an obsolete width/height from the first deferred request.
// A frame that already fits the native window requires no correction.
void qb64_apply_deferred_frame_resize() {
    if (!qb64_x11_manual_resize_enabled())
        return;
    const auto [width, height] = window_size_for_frame(display_required_x, display_required_y);
    if (width == display_x && height == display_y)
        return;
    GLUTEmu_WindowResize(width, height);
    GLUTEmu_WindowRefresh();
    resize_pending = true;
}
#endif

void window_update_environment_size() {
    environment__window_width = display_x;
    environment__window_height = display_y;
}

//----------------------------------------------------------------------------------------------------
// Multiple windows: screen handles
// Every window is a "screen" with a handle of its own, separate from the image it shows:
//   0 = the main window (it shows the display page),
//   extra screens (_NEWSCREEN) = odd numbers from -16777217 down (-16777217, -16777219, ...).
// They are below every image handle (software and hardware images), so _DEST, _SOURCE, _WIDTH and
// _HEIGHT can tell them apart. Only odd numbers are used: a handle stored in a SINGLE by mistake becomes
// an even number, which is never a screen (error 258 instead of another screen). Screen ids (the window
// ids of glut-emu) count up from 1 and are never reused, so a stale handle never names a new screen.
//
// The window keywords (_TITLE, _SCREENMOVE, _FULLSCREEN, INKEY$, _MOUSEX, ...) take an optional screen handle
// as their last argument. Without it they act on the main window, exactly as in a program with one window.
// A number that is not a screen handle, or the handle of a freed screen, is error 258 (Invalid handle).
//----------------------------------------------------------------------------------------------------

static constexpr int64_t MULTIWIN_SCREEN_HANDLE_FIRST = -16777217;
static std::vector<int32_t> multiwin_screen_image = {0}; // screen id -> image index it shows (0 = none / freed)
static std::vector<uint8_t> multiwin_screen_auto = {1};  // screen id -> _AUTODISPLAY on (guarded by multiwin_mutex())
static int32_t multiwin_next_screen_id = 1;

static libqb_mutex *multiwin_mutex() {
    static libqb_mutex *m = libqb_mutex_new();
    return m;
}

// screen handle -> screen id (0 = main window); -1 if the number is not a screen handle
static int32_t multiwin_id_from_handle(int32_t handle) {
    if (handle == 0)
        return 0;
    int64_t d = MULTIWIN_SCREEN_HANDLE_FIRST - int64_t(handle);
    if (d < 0 || (d & 1))
        return -1;
    int64_t id = d / 2 + 1;
    if (id >= int64_t(multiwin_screen_image.size()))
        return -1; // never handed out
    return int32_t(id);
}

// screen id -> screen handle (0 = main window)
static int32_t multiwin_handle_from_id(int32_t id) {
    if (id <= 0)
        return 0;
    return int32_t(MULTIWIN_SCREEN_HANDLE_FIRST - 2 * (int64_t(id) - 1));
}

static bool multiwin_screen_open(int32_t id) {
    return id >= 0 && libqb_is_glut_up() && GLUTEmu_MultiExists(id);
}

// the window a screen handle names: 0 = main window, >0 = extra screen id;
// -1 with error 258 for a number that is not a screen handle or a screen that was freed
int32_t multiwin_check_screen(int32_t handle) {
    int32_t id = multiwin_id_from_handle(handle);
    if (id < 0 || (id > 0 && !multiwin_screen_open(id))) {
        error(QB_ERROR_INVALID_HANDLE);
        return -1;
    }
    return id;
}

// the optional last argument of a window keyword: no handle = the main window
static inline int32_t multiwin_arg(int32_t handle, bool passed) {
    return passed ? multiwin_check_screen(handle) : 0;
}

// the open extra screen that shows image index i, 0 if none
static int32_t multiwin_screen_of_image(int32_t i) {
    if (i <= 0 || !libqb_is_glut_up())
        return 0;
    for (size_t id = 1; id < multiwin_screen_image.size(); id++)
        if (multiwin_screen_image[id] == i && GLUTEmu_MultiExists(int32_t(id)))
            return int32_t(id);
    return 0;
}

// image index shown by extra screen id (0 if none)
int32_t multiwin_screen_image_index(int32_t id) {
    if (id <= 0 || id >= int32_t(multiwin_screen_image.size()))
        return 0;
    int32_t i = multiwin_screen_image[id];
    return (i > 0 && i < nextimg && img[i].valid) ? i : 0;
}

// _WIDTH / _HEIGHT and the image keywords: a screen handle stands for the image that screen shows.
// Returns the image handle, the handle unchanged if it is not in the screen range, or 0 for a screen
// handle that is not open (the caller raises error 258, as for a freed image).
int32_t multiwin_image_handle(int32_t handle) {
    if (handle > MULTIWIN_SCREEN_HANDLE_FIRST)
        return handle;
    int32_t id = multiwin_id_from_handle(handle);
    if (id <= 0 || !multiwin_screen_open(id))
        return 0;
    int32_t i = multiwin_screen_image_index(id);
    return i ? -i : 0;
}

bool multiwin_map_image(int32_t &handle) {
    if (handle > MULTIWIN_SCREEN_HANDLE_FIRST)
        return true;
    int32_t h = multiwin_image_handle(handle);
    if (!h) {
        error(QB_ERROR_INVALID_HANDLE);
        return false;
    }
    handle = h;
    return true;
}

// handle of screen id (0 = main window)
int32_t multiwin_screen_handle(int32_t id) {
    return multiwin_handle_from_id(id);
}

//----------------------------------------------------------------------------------------------------
// Full screen and resizing
//----------------------------------------------------------------------------------------------------

// _FULLSCREEN [{_OFF|_STRETCH|_SQUAREPIXELS|OFF}][, [_SMOOTH][, screenHandle&]]
void sub__fullscreen(int32_t method, int32_t handle, int32_t passed) {
    // ref: "[{_OFF|_STRETCH|_SQUAREPIXELS|OFF}][, [_SMOOTH][, screenHandle&]]"
    //          1      2           3        4         1           2
    if (is_error_pending())
        return;
    int32_t id = multiwin_arg(handle, passed & 2);
    if (id < 0)
        return;
    int32_t x = 0;
    if (method == 0)
        x = 1;
    if (method == 1 || method == 4)
        x = 0;
    if (method == 2)
        x = 1;
    if (method == 3)
        x = 2;
    if (id > 0) {
        GLUTEmu_MultiSetFullscreen(id, x, (passed & 1) != 0);
        return;
    }
    if (passed & 1)
        fullscreen_smooth = 1;
    else
        fullscreen_smooth = 0;
    if (full_screen != x)
        full_screen_set = x;
    force_display_update = 1;
}

// _ALLOWFULLSCREEN [{_STRETCH|_SQUAREPIXELS|_OFF|_ALL|OFF}][, [{_SMOOTH|_OFF|_ALL|OFF}][, screenHandle&]]
void sub__allowfullscreen(int32_t method, int32_t smooth, int32_t handle, int32_t passed) {
    // ref: "[{_STRETCH|_SQUAREPIXELS|_OFF|_ALL|OFF}][, _SMOOTH|_OFF|_ALL|OFF]"
    //            1          2         3    4   5         1      2    3   4
    if (is_error_pending())
        return;
    int32_t id = multiwin_arg(handle, passed & 1);
    if (id < 0)
        return;
    int32_t allowedmode = method;
    if (method == 3 || method == 5)
        allowedmode = -1;
    if (method == 4 || method == 0)
        allowedmode = 0;

    int32_t allowedsmooth = smooth;
    if (smooth == 2 || smooth == 4)
        allowedsmooth = -1;
    if (smooth == 3 || smooth == 0)
        allowedsmooth = 0;

    if (id > 0) {
        GLUTEmu_MultiSetAllowFullscreen(id, allowedmode, allowedsmooth);
        return;
    }
    fullscreen_allowedmode = allowedmode;
    fullscreen_allowedsmooth = allowedsmooth;
}

// _FULLSCREEN[(screenHandle&)]: 0 = window, 1 = _STRETCH, 2 = _SQUAREPIXELS
int32_t func__fullscreen(int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return 0;
    if (id > 0)
        return GLUTEmu_MultiGetFullscreen(id);
    if (full_screen_set != -1)
        return full_screen_set;
    return full_screen;
}

// _SMOOTH[(screenHandle&)]: -1 when the window is in full screen mode with _SMOOTH
int32_t func__fullscreensmooth(int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return 0;
    if (id > 0) {
        bool smooth = false;
        GLUTEmu_MultiGetFullscreen(id, &smooth);
        return QB_BOOL(smooth);
    }
    return -fullscreen_smooth;
}

// _RESIZE [{ON|OFF}][, [{_STRETCH|_SMOOTH}][, screenHandle&]]
// For an extra window ON lets the user resize it (the image is stretched to the window, _SMOOTH filters it),
// OFF gives it a fixed size again.
void sub__resize(int32_t on_off, int32_t stretch_smooth, int32_t handle, int32_t passed) {
    //                   0 1  2          0 1       2
    if (is_error_pending())
        return;
    int32_t id = multiwin_arg(handle, passed & 1);
    if (id < 0)
        return;
    if (id > 0) {
        GLUTEmu_MultiSetResizeMode(id, on_off, stretch_smooth == 2 ? 1 : 0);
        return;
    }

    if (on_off == 1)
        resize_snapback = false;
    if (on_off == 2)
        resize_snapback = true;
    // no change if omitted

    if (stretch_smooth) {
        resize_auto = stretch_smooth;
    } else {
        resize_auto = 0; // revert if omitted
    }

    sync_resize_auto_aspect_constraint();
}

int32_t func__resize(int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return QB_FALSE;
    if (id > 0)
        return QB_BOOL(GLUTEmu_MultiTakeResize(id));

    if (resize_snapback)
        return QB_FALSE; // resize must be enabled

    if (resize_event) {
        resize_event = false;
        return QB_TRUE;
    }
    return QB_FALSE;
}

int32_t func__resizewidth(int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return 0;
    if (id > 0)
        return GLUTEmu_MultiGetWindowSize(id).first;
    return resize_event_x;
}

int32_t func__resizeheight(int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return 0;
    if (id > 0)
        return GLUTEmu_MultiGetWindowSize(id).second;
    return resize_event_y;
}

int32_t func__scaledwidth(int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return 0;
    if (id > 0)
        return GLUTEmu_MultiGetFramebufferSize(id).first;
    return Window_FramebufferWidth;
}

int32_t func__scaledheight(int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return 0;
    if (id > 0)
        return GLUTEmu_MultiGetFramebufferSize(id).second;
    return Window_FramebufferHeight;
}

int32_t func__desktopwidth() {
    return std::get<0>(GLUTEmu_ScreenGetMode());
}

int32_t func__desktopheight() {
    return std::get<1>(GLUTEmu_ScreenGetMode());
}

int32_t func__desktoprefreshrate() {
    return std::get<2>(GLUTEmu_ScreenGetMode());
}

// _DISPLAYORDER ..., screenHandle&: extra windows show their software image only, so for them the order is
// checked and accepted, but there is nothing to reorder (yet). Returns true when the caller (main window) applies it.
bool multiwin_displayorder(int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed);
    return id == 0;
}

//----------------------------------------------------------------------------------------------------
// _SCREENICON, _WINDOWHASFOCUS
//----------------------------------------------------------------------------------------------------

// _SCREENICON [screenHandle&]
// Without a handle: minimize the whole program as one group (restoring any window of the group from the
// taskbar restores the rest). With a handle: minimize just that window. Windows the user minimizes or
// restores on their own are not affected.
void sub_screenicon(int32_t handle, int32_t passed) {
    if (is_error_pending())
        return;
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return;
    NEEDS_GLUT();
    if (!passed) {
        GLUTEmu_MultiMinimizeProgram();
        return;
    }
    GLUTEmu_MultiMinimizeOne(id);
}

// _SCREENICON[(screenHandle&)]: without a handle -1 while every open window is minimized; with a handle
// -1 while that screen is minimized
int32_t func_screenicon(int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return QB_FALSE;
    OPTIONAL_GLUT(QB_FALSE);
    if (!passed)
        return QB_BOOL(GLUTEmu_MultiAllMinimized());
    return QB_BOOL(GLUTEmu_MultiIsMinimized(id));
}

// _WINDOWHASFOCUS: any program window has the focus; _WINDOWHASFOCUS(screenHandle&): that screen has it
int32_t func__hasfocus(int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return QB_FALSE;
    OPTIONAL_GLUT(QB_FALSE);
    if (!passed)
        return QB_BOOL(GLUTEmu_WindowIsFocused());
    return QB_BOOL(GLUTEmu_MultiHasFocus(id));
}

//----------------------------------------------------------------------------------------------------
// Position, size limits, show / hide, title, icon, native handle
//----------------------------------------------------------------------------------------------------

int32_t func__screenx(int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return 0;
    NEEDS_GLUT(0);
    if (id > 0)
        return GLUTEmu_MultiGetPosition(id).first;
    return GLUTEmu_WindowGetPosition().first;
}

int32_t func__screeny(int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return 0;
    NEEDS_GLUT(0);
    if (id > 0)
        return GLUTEmu_MultiGetPosition(id).second;
    return GLUTEmu_WindowGetPosition().second;
}

// _SCREENMOVE x, y[, screenHandle&] / _SCREENMOVE _MIDDLE[, screenHandle&]
void sub__screenmove(int32_t x, int32_t y, int32_t handle, int32_t passed) {
    if (is_error_pending())
        return;

    const int32_t form = passed & 3; // 1 = _MIDDLE, 2 = x, y
    if (!form || form == 3) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return;
    }

    int32_t id = multiwin_arg(handle, passed & 4);
    if (id < 0)
        return;

    if (id > 0) {
        GLUTEmu_MultiMove(id, x, y, form != 2);
        return;
    }

    if (full_screen)
        return;

    // We will allow this to pass through even if GLUTEmu is not ready, so that the window position can be cached and applied when GLUTEmu creates the window.

    if (form == 2) {
        GLUTEmu_WindowMove(x, y);
    } else {
#if defined(QB64_LINUX) || defined(QB64_WINDOWS) || defined(QB64_MACOSX)
        // SCREEN can return before the new image reaches the presentation thread.
        // Capture the visual page's pixel dimensions, using the same conversion
        // as display(). With manual display, preserve the displayed frame policy.
        int width = 0, height = 0;
        if (autodisplay && display_page) {
            width = display_page->width;
            height = display_page->height;
            if (display_page->compatible_mode == 0) {
                width *= fontwidth[display_page->font];
                height *= fontheight[display_page->font];
            }
        }
        GLUTEmu_WindowCenter(width, height);
#else
        GLUTEmu_WindowCenter();
#endif
    }
}

// _WINDOWSIZELIMIT [(minWidth, minHeight)] [- (maxWidth, maxHeight)][, screenHandle&]
void sub__windowsizelimit(int32_t minX, int32_t minY, int32_t maxX, int32_t maxY, int32_t handle, int32_t passed) {
    if (is_error_pending())
        return;

    int32_t id = multiwin_arg(handle, passed & 4);
    if (id < 0)
        return;

    if (id > 0) { // extra windows: image pixels (graphics images only)
        if (!(passed & 1))
            minX = minY = -1;
        if (!(passed & 2))
            maxX = maxY = -1;
        GLUTEmu_MultiSetSizeLimits(id, minX, minY, maxX, maxY);
        return;
    }

    if (full_screen)
        return;

    // We will allow this to pass through even if GLUTEmu is not ready, so that the window limits can be cached and applied when GLUTEmu creates the window.

    if (display_page && display_page->text) {
        int32_t fw = fontwidth[display_page->font];
        int32_t fh = fontheight[display_page->font];
        minX *= fw;
        maxX *= fw;
        minY *= fh;
        maxY *= fh;
    }

    if (!(passed & 3)) {
        GLUTEmu_WindowSetSizeLimits(-1, -1, -1, -1);
    } else if ((passed & 1) && (passed & 2)) {
        GLUTEmu_WindowSetSizeLimits(minX, minY, maxX, maxY);
    } else if (passed & 1) {
        GLUTEmu_WindowSetMinimumSizeLimits(minX, minY);
    } else if (passed & 2) {
        GLUTEmu_WindowSetMaximumSizeLimits(maxX, maxY);
    }
}

void sub__screenshow(int32_t handle, int32_t passed) {
    if (is_error_pending())
        return;
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return;
    if (id > 0) {
        GLUTEmu_MultiSetHidden(id, false);
        return;
    }
    libqb_start_glut_thread();

    screen_hide = 0;

    GLUTEmu_WindowHide(false);
}

void sub__screenhide(int32_t handle, int32_t passed) {
    if (is_error_pending())
        return;
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return;
    if (id > 0) {
        GLUTEmu_MultiSetHidden(id, true);
        return;
    }
    if (screen_hide)
        return;

    // This is probably unnecessary, no conditions allow for screen_hide==0 without GLUT running, but it doesn't hurt anything.
    libqb_start_glut_thread();

    GLUTEmu_WindowHide(true);

    screen_hide = 1;
}

int32_t func__screenhide(int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return 0;
    if (id > 0)
        return GLUTEmu_MultiIsHidden(id) ? -1 : 0;
    return -screen_hide;
}

// _TITLE text$[, screenHandle&]
void sub__title(qbs *title, int32_t handle, int32_t passed) {
    if (is_error_pending())
        return;
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return;
    std::string_view text(reinterpret_cast<const char *>(title->chr), title->len);
    if (id > 0) {
        GLUTEmu_MultiSetTitle(id, text);
        return;
    }
    GLUTEmu_WindowSetTitle(text);
}

// _TITLE$[(screenHandle&)]
qbs *func__title(int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return qbs_new(0, 1);
    std::string title = id > 0 ? GLUTEmu_MultiGetTitle(id) : std::string(GLUTEmu_WindowGetTitle());

    // qbs_new_txt_len() only points at the text, and title is gone once we return, so copy it
    auto tqbs = qbs_new(title.length(), 1);
    if (!title.empty()) {
        memcpy(tqbs->chr, title.data(), title.length());
    }

    return tqbs;
}

// _ICON [mainImageHandle&][, [smallImageHandle&][, screenHandle&]]: with a handle, the icon of that window only
// (a new window starts with the main window's icon)
bool multiwin_icon(int32_t large, int32_t small, int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed & 4);
    if (id <= 0)
        return id == 0; // the caller sets the main window's icon
    if (!(passed & 1))
        large = 0;
    if (!(passed & 2))
        small = 0;
    if (!multiwin_map_image(large) || !multiwin_map_image(small))
        return false;
    GLUTEmu_MultiSetIcon(id, large, small);
    return false;
}

// _WINDOWHANDLE[([handleType&][, screenHandle&])]
uintptr_t func__windowhandle(int32_t type, int32_t handle, int32_t passed) {
    if (!(passed & 1)) {
        type = 0;
    }
    int32_t id = multiwin_arg(handle, passed & 2);
    if (id < 0)
        return 0;
    if (id > 0)
        return reinterpret_cast<uintptr_t>(GLUTEmu_MultiGetNativeHandle(id, type));

    return reinterpret_cast<uintptr_t>(GLUTEmu_WindowGetNativeHandle(type));
}

//----------------------------------------------------------------------------------------------------
// File drops (_ACCEPTFILEDROP, _TOTALDROPPEDFILES, _DROPPEDFILE$, _FINISHDROP): one list per window
//----------------------------------------------------------------------------------------------------

struct multiwin_drop_state {
    bool accept = false;
    int32_t index = -1;
    std::vector<std::string> files;
};
static std::map<int32_t, multiwin_drop_state> multiwin_drops; // extra windows (guarded by multiwin_mutex())

// the file drop state of window id (0 = main window); call with multiwin_mutex() held for extra windows
static void multiwin_drop_refs(int32_t id, bool *&accept, int32_t *&index, std::vector<std::string> *&files) {
    if (id == 0) {
        accept = &acceptFileDrop;
        index = &droppedFileIndex;
        files = &droppedFiles;
        return;
    }
    auto &st = multiwin_drops[id];
    accept = &st.accept;
    index = &st.index;
    files = &st.files;
}

void GLUT_DROPFILES_FUNC(int count, const char *paths[]) {
    const int32_t id = GLUTEmu_MultiEventWindow(); // 0 = main window
    libqb_mutex_guard guard(multiwin_mutex());
    bool *accept;
    int32_t *index;
    std::vector<std::string> *files;
    multiwin_drop_refs(id, accept, index, files);

    if (!*accept) {
        return;
    }

    files->clear();
    *index = -1;

    if (count <= 0 || !paths) {
        return;
    }

    files->reserve(static_cast<std::size_t>(count));

    for (int i = 0; i < count; ++i) {
        if (paths[i]) {
            files->emplace_back(paths[i]);
        }
    }
}

// _ACCEPTFILEDROP [{ON|OFF}][, screenHandle&]
void sub__filedrop(int32_t on_off, int32_t handle, int32_t passed) {
    if (is_error_pending())
        return;
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return;
    libqb_mutex_guard guard(multiwin_mutex());
    bool *accept;
    int32_t *index;
    std::vector<std::string> *files;
    multiwin_drop_refs(id, accept, index, files);

    if (on_off == 2) {
        *accept = false;
        files->clear();
        *index = -1;
        return;
    }

    if ((on_off == 0) || (on_off == 1)) {
        *accept = true;
    }
}

int32_t func__filedrop(int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return QB_FALSE;
    libqb_mutex_guard guard(multiwin_mutex());
    bool *accept;
    int32_t *index;
    std::vector<std::string> *files;
    multiwin_drop_refs(id, accept, index, files);
    return QB_BOOL(*accept);
}

void sub__finishdrop(int32_t handle, int32_t passed) {
    if (is_error_pending())
        return;
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return;
    libqb_mutex_guard guard(multiwin_mutex());
    bool *accept;
    int32_t *index;
    std::vector<std::string> *files;
    multiwin_drop_refs(id, accept, index, files);
    files->clear();
    *index = -1;
}

int32_t func__totaldroppedfiles(int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return 0;
    libqb_mutex_guard guard(multiwin_mutex());
    bool *accept;
    int32_t *index;
    std::vector<std::string> *files;
    multiwin_drop_refs(id, accept, index, files);
    return static_cast<int32_t>(files->size());
}

// _DROPPEDFILE$[([index&][, screenHandle&])]
qbs *func__droppedfile(int32_t fileIndex, int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed & 2);
    if (id < 0)
        return qbs_new_txt("");
    const bool indexPassed = passed & 1;
    libqb_mutex_guard guard(multiwin_mutex());
    bool *accept;
    int32_t *index;
    std::vector<std::string> *files;
    multiwin_drop_refs(id, accept, index, files);

    if (files->empty()) {
        *index = -1;
        return qbs_new_txt("");
    }

    if (indexPassed) {
        *index = fileIndex - 1;
    } else {
        ++*index;
    }

    int32_t size = static_cast<int32_t>(files->size());

    if ((*index < 0) || (*index >= size)) {
        if (!indexPassed) {
            files->clear();
        }

        *index = -1;
        return qbs_new_txt("");
    }

    const std::string &name = (*files)[static_cast<std::size_t>(*index)];
    int32_t length = static_cast<int32_t>(name.length());
    auto result = qbs_new(length, 1);
    std::memcpy(result->chr, name.data(), length);

    if (!indexPassed && *index == size - 1) {
        files->clear();
        *index = -1;
    }

    return result;
}

//----------------------------------------------------------------------------------------------------
// Multiple windows: _NEWSCREEN, _FREESCREEN, _SCREENSURFACE, per-window _DISPLAY / _AUTODISPLAY,
// _SCREENORDER, _SCREENTOP, _MOUSESCREEN, _SCREENEXISTS(h&)
//----------------------------------------------------------------------------------------------------

// Converts the image of each extra window to a BGRA frame and hands it to the window.
// onlyId > 0: just that window (_DISPLAY screenHandle&). onlyId == 0: every window with _AUTODISPLAY on
// (called by display() and, while the main window uses _DISPLAY, by the display timer).
void multiwin_build_frames(int32_t onlyId) {
    if (!libqb_is_glut_up())
        return;
    libqb_mutex_guard guard(multiwin_mutex());
    auto list = GLUTEmu_MultiList();
    if (list.empty())
        return;
    static std::vector<uint32_t> buf;
    for (auto &entry : list) {
        if (entry.id <= 0 || entry.id >= int32_t(multiwin_screen_image.size()))
            continue;
        if (onlyId > 0 ? entry.id != onlyId : !multiwin_screen_auto[entry.id])
            continue;
        int32_t i = multiwin_screen_image[entry.id];
        if (i <= 0 || i >= nextimg)
            continue;
        img_struct *im = &img[i];
        if (!im->valid || im->text)
            continue;
        int32_t w = im->width, h = im->height;
        if (w != entry.width || h != entry.height)
            continue;
        size_t n = size_t(w) * size_t(h);
        buf.resize(n);
        if (!entry.transparent) {
            if (im->bytes_per_pixel == 4) {
                const uint32_t *src = im->offset32;
                for (size_t k = 0; k < n; k++)
                    buf[k] = src[k] | 0xFF000000u;
            } else if (im->bytes_per_pixel == 1 && im->pal) {
                const uint8_t *src = im->offset;
                const uint32_t *pal = im->pal;
                for (size_t k = 0; k < n; k++)
                    buf[k] = pal[src[k]] | 0xFF000000u;
            } else {
                continue;
            }
        } else {
            // TRANSPARENT: keep the alpha channel (premultiplied for the desktop compositor);
            // 256-colour images: the _CLEARCOLOR index is see-through
            auto premul = [](uint32_t c) -> uint32_t {
                uint32_t a = c >> 24;
                if (a == 255)
                    return c;
                if (a == 0)
                    return 0;
                uint32_t r = ((c >> 16) & 255) * a / 255, g = ((c >> 8) & 255) * a / 255, b = (c & 255) * a / 255;
                return (a << 24) | (r << 16) | (g << 8) | b;
            };
            if (im->bytes_per_pixel == 4) {
                const uint32_t *src = im->offset32;
                for (size_t k = 0; k < n; k++)
                    buf[k] = premul(src[k]);
            } else if (im->bytes_per_pixel == 1 && im->pal) {
                const uint8_t *src = im->offset;
                const uint32_t *pal = im->pal;
                int32_t clear = im->transparent_color;
                for (size_t k = 0; k < n; k++)
                    buf[k] = (int32_t(src[k]) == clear) ? 0u : premul(pal[src[k]]);
            } else {
                continue;
            }
        }
        GLUTEmu_MultiSubmitFrame(entry.id, buf.data(), w, h);
    }
}

// _DISPLAY [screenHandle&]: without a handle the main window, exactly as before. With a handle: that window
// shows its image now and stops updating by itself (until _AUTODISPLAY screenHandle&).
void sub__display_screen(int32_t handle, int32_t passed) {
    if (is_error_pending())
        return;
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return;
    if (id == 0) {
        sub__display();
        return;
    }
    {
        libqb_mutex_guard guard(multiwin_mutex());
        multiwin_screen_auto[id] = 0;
    }
    multiwin_build_frames(id);
}

// _AUTODISPLAY [screenHandle&]
void sub__autodisplay_screen(int32_t handle, int32_t passed) {
    if (is_error_pending())
        return;
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return;
    if (id == 0) {
        sub__autodisplay();
        return;
    }
    {
        libqb_mutex_guard guard(multiwin_mutex());
        multiwin_screen_auto[id] = 1;
    }
    multiwin_build_frames(id);
}

// _AUTODISPLAY[(screenHandle&)]: -1 while the window updates by itself
int32_t func__autodisplay_screen(int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return QB_FALSE;
    if (id == 0)
        return func__autodisplay();
    libqb_mutex_guard guard(multiwin_mutex());
    return QB_BOOL(multiwin_screen_auto[id]);
}

// _DISPLAY[(screenHandle&)]: the image the window shows (the display page for the main window)
int32_t func__display_screen(int32_t handle, int32_t passed) {
    int32_t id = multiwin_arg(handle, passed);
    if (id < 0)
        return 0;
    if (id == 0)
        return func__display();
    return -multiwin_screen_image[id];
}

// _EXIT(screenHandle&) (plain _EXIT is func__exit() in libqb.cpp and is unchanged)
// _EXIT(0) is plain _EXIT: the main window's close box works as in a program with one window.
// An extra window's close box (or Alt+F4) never closes it: _EXIT(screenHandle&) returns 1 once per click,
// and the program decides (usually _FREESCREEN). A freed screen returns 0; a number that is not a screen
// handle is error 258.
int32_t multiwin_exit(int32_t handle) {
    if (is_error_pending())
        return 0;
    int32_t id = multiwin_id_from_handle(handle);
    if (id < 0) {
        error(QB_ERROR_INVALID_HANDLE); // not a screen handle
        return 0;
    }
    if (id == 0)
        return func__exit(0, 0);
    if (!libqb_is_glut_up())
        return 0;
    if (!GLUTEmu_MultiExists(id))
        return 0; // freed screen: no close requests, no error
    int32_t r = GLUTEmu_MultiWindowExit(id);
    return r > 0 ? r : 0;
}

// Called by _FREEIMAGE before an image is freed: an image that a screen shows can not be freed (error 5, as
// for the main window's image). Free the screen or show another image with _SCREENSURFACE first.
bool multiwin_release_image(int32_t index) {
    if (!multiwin_screen_of_image(index))
        return true;
    error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
    return false;
}

// _NEWSCREEN options$: words separated by spaces, commas or "|", any case
static bool multiwin_parse_options(qbs *options, int32_t &style, int32_t &create, bool &top) {
    static const struct {
        const char *word;
        int32_t style, create;
        bool bottom;
    } kWords[] = {
        {"HIDDEN", 0, MULTIWIN_CREATE_HIDDEN, false},
        {"TRANSPARENT", MULTIWIN_STYLE_TRANSPARENT, 0, false},
        {"BORDERLESS", MULTIWIN_STYLE_BORDERLESS, 0, false},
        {"ALWAYSONTOP", MULTIWIN_STYLE_ALWAYSONTOP, 0, false},
        {"MOUSEPASS", MULTIWIN_STYLE_MOUSEPASS, 0, false},
        {"SIZEABLE", MULTIWIN_STYLE_SIZEABLE, 0, false},
        {"BOTTOM", 0, 0, true},
        {"NOFOCUS", 0, MULTIWIN_CREATE_NOFOCUS, false},
        {"MINIMIZED", 0, MULTIWIN_CREATE_MINIMIZED, false},
    };
    std::string text(reinterpret_cast<const char *>(options->chr), options->len);
    size_t pos = 0;
    while (pos < text.size()) {
        auto isSep = [](char c) { return c == ' ' || c == ',' || c == '|' || c == '\t'; };
        while (pos < text.size() && isSep(text[pos]))
            pos++;
        size_t end = pos;
        while (end < text.size() && !isSep(text[end]))
            end++;
        if (end == pos)
            break;
        std::string word = text.substr(pos, end - pos);
        for (auto &c : word)
            c = (c >= 'a' && c <= 'z') ? char(c - 32) : c;
        bool found = false;
        for (auto &w : kWords) {
            if (word == w.word) {
                style |= w.style;
                create |= w.create;
                if (w.bottom)
                    top = false;
                found = true;
                break;
            }
        }
        if (!found)
            return false;
        pos = end;
    }
    return true;
}

// scr& = _NEWSCREEN(imageHandle&[, [options$][, opacity%]])
// Shows an existing image (made with _NEWIMAGE, _LOADIMAGE, _COPYIMAGE...) in a window of its own and returns
// the new screen's handle (see "screen handles" above), or -1 if no window can be created (a $CONSOLE:ONLY
// program, or the desktop refused the window). The window starts with the main window's title and icon,
// _AUTODISPLAY on and a fixed size, on top (BOTTOM: below the other windows) where the desktop places it.
// options$: HIDDEN TRANSPARENT BORDERLESS ALWAYSONTOP MOUSEPASS SIZEABLE BOTTOM NOFOCUS MINIMIZED.
// opacity% (0 - 255, default 255) is the whole window's opacity, as _SCREENOPACITY.
int32_t func__newscreen(int32_t handle, qbs *options, int32_t opacity, int32_t passed) {
    if (is_error_pending())
        return -1;
    int32_t style = 0, create = 0;
    bool top = true;
    if ((passed & 1) && !multiwin_parse_options(options, style, create, top)) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL); // unknown word
        return -1;
    }
    if (!(passed & 2))
        opacity = 255;
    if (opacity < 0 || opacity > 255) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return -1;
    }
    if (handle >= 0 || handle <= MULTIWIN_SCREEN_HANDLE_FIRST || handle == func__display()) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL); // a page, a screen handle, or the main window's image
        return -1;
    }
    int32_t i = -handle;
    if (i >= nextimg || !img[i].valid) {
        error(QB_ERROR_INVALID_HANDLE);
        return -1;
    }
    if (img[i].text || (img[i].bytes_per_pixel != 1 && img[i].bytes_per_pixel != 4) || (img[i].flags & IMG_SCREEN) ||
        multiwin_screen_of_image(i)) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL); // text image, a page of the main window, or shown by another screen
        return -1;
    }
    libqb_start_glut_thread(); // $SCREENHIDE: the window system is not started yet (the main window stays hidden)
    OPTIONAL_GLUT(-1);

    int32_t id = multiwin_next_screen_id;
    std::string title(GLUTEmu_WindowGetTitle());
    if (!GLUTEmu_MultiCreate(id, img[i].width, img[i].height, top, title, style, opacity, create))
        return -1;
    {
        libqb_mutex_guard guard(multiwin_mutex());
        multiwin_next_screen_id++;
        multiwin_screen_image.push_back(i);
        multiwin_screen_auto.push_back(1);
    }
    multiwin_build_frames(id);
    return multiwin_handle_from_id(id);
}

// _SCREENSURFACE screenHandle&, imageHandle&
// Shows another image in a screen; the window takes the image's size (unless the user is resizing it).
// The image shown before is not changed or freed. _DEST / _SOURCE bound to the screen follow it.
// Screen 0 (the main window): the same as SCREEN imageHandle&.
void sub__screensurface(int32_t handle, int32_t image) {
    if (is_error_pending())
        return;
    int32_t id = multiwin_check_screen(handle);
    if (id < 0)
        return;
    if (image >= 0 || image <= MULTIWIN_SCREEN_HANDLE_FIRST) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return;
    }
    int32_t i = -image;
    if (i >= nextimg || !img[i].valid) {
        error(QB_ERROR_INVALID_HANDLE);
        return;
    }
    if (id == 0) {
        if (multiwin_screen_of_image(i)) {
            error(QB_ERROR_ILLEGAL_FUNCTION_CALL); // shown by an extra screen
            return;
        }
        qbg_screen(image, 0, 0, 0, 0, 1);
        return;
    }
    if (multiwin_screen_image[id] == i)
        return;
    if (img[i].text || (img[i].bytes_per_pixel != 1 && img[i].bytes_per_pixel != 4) || i == -func__display() || (img[i].flags & IMG_SCREEN) ||
        multiwin_screen_of_image(i)) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL); // text image, the main window's image or a page, or shown by another screen
        return;
    }
    int32_t old;
    {
        libqb_mutex_guard guard(multiwin_mutex()); // multiwin_build_frames() may be reading the old image
        old = multiwin_screen_image[id];
        multiwin_screen_image[id] = i;
        GLUTEmu_MultiResizeImage(id, img[i].width, img[i].height);
    }
    multiwin_surface_changed(id, old);
    multiwin_build_frames(id);
}

// _SCREENSURFACE(screenHandle&): the image a screen shows (_DISPLAY for the main window)
int32_t func__screensurface(int32_t handle) {
    int32_t id = multiwin_check_screen(handle);
    if (id < 0)
        return 0;
    if (id == 0)
        return func__display();
    return -multiwin_screen_image[id];
}

// _FREESCREEN screenHandle&: closes an extra window. Its image is not freed. The main window (0) can not be freed.
void sub__freescreen(int32_t handle) {
    if (is_error_pending())
        return;
    int32_t id = multiwin_check_screen(handle);
    if (id < 0)
        return;
    if (id == 0) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL); // the main window: END the program instead
        return;
    }
    multiwin_screen_freed(id); // bound _DEST / _SOURCE go back to page 0
    {
        libqb_mutex_guard guard(multiwin_mutex());
        GLUTEmu_MultiDestroy(id);
        multiwin_screen_image[id] = 0;
        multiwin_screen_auto[id] = 0;
        multiwin_drops.erase(id);
    }
}

void sub__screenorder(int32_t handle, int32_t op) {
    if (is_error_pending())
        return;
    if (op < MULTIWIN_UP || op > MULTIWIN_BOTTOM) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return;
    }
    int32_t id = multiwin_check_screen(handle);
    if (id < 0)
        return;
    if (!libqb_is_glut_up() || !GLUTEmu_MultiOrder(id, op))
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
}

// _SCREENORDER handleArray(): lowest index = top window; 0 = the main window; entries that are not open
// screens, and repeats of a screen, are skipped
struct multiwin_array_ref {
    uint64_t offset;
    int32_t length;
};

void sub__screenorder_array(void *arrayRef) {
    if (is_error_pending() || !arrayRef || !libqb_is_glut_up())
        return;
    auto *ref = reinterpret_cast<multiwin_array_ref *>(arrayRef);
    auto *handles = reinterpret_cast<const int32_t *>(uintptr_t(ref->offset));
    size_t count = size_t(ref->length) / sizeof(int32_t);
    std::vector<int32_t> ids;
    for (size_t k = 0; k < count; k++) {
        int32_t id = multiwin_id_from_handle(handles[k]);
        if (id >= 0 && GLUTEmu_MultiExists(id) && std::find(ids.begin(), ids.end(), id) == ids.end())
            ids.push_back(id);
    }
    if (!ids.empty())
        GLUTEmu_MultiOrderList(ids);
}

// layers: 0 = top layer ... 255 = bottom layer, new windows start at 128
void sub__setscreenorder(int32_t handle, int32_t position) {
    if (is_error_pending())
        return;
    int32_t id = multiwin_check_screen(handle);
    if (id < 0)
        return;
    if (!libqb_is_glut_up() || !GLUTEmu_MultiSetLayer(id, position))
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
}

int32_t func__setscreenorder(int32_t handle) {
    int32_t id = multiwin_check_screen(handle);
    if (id < 0)
        return 0;
    if (!libqb_is_glut_up())
        return 128;
    return GLUTEmu_MultiGetLayer(id);
}

void sub__screenstyle(int32_t handle, int32_t flags) {
    if (is_error_pending())
        return;
    int32_t id = multiwin_check_screen(handle);
    if (id < 0)
        return;
    if (!libqb_is_glut_up() || (flags & ~MULTIWIN_STYLE_ALL)) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return;
    }
    GLUTEmu_MultiSetStyle(id, flags);
}

int32_t func__screenstyle(int32_t handle) {
    int32_t id = multiwin_check_screen(handle);
    if (id < 0)
        return 0;
    if (!libqb_is_glut_up())
        return 0;
    return GLUTEmu_MultiGetStyle(id);
}

void sub__screenopacity(int32_t handle, int32_t opacity) {
    if (is_error_pending())
        return;
    int32_t id = multiwin_check_screen(handle);
    if (id < 0)
        return;
    if (!libqb_is_glut_up()) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return;
    }
    GLUTEmu_MultiSetOpacity(id, opacity);
}

int32_t func__screenopacity(int32_t handle) {
    int32_t id = multiwin_check_screen(handle);
    if (id < 0)
        return 0;
    if (!libqb_is_glut_up())
        return 255;
    return GLUTEmu_MultiGetOpacity(id);
}

int32_t func__multiwin_borderless() {
    return MULTIWIN_STYLE_BORDERLESS;
}

int32_t func__multiwin_alwaysontop() {
    return MULTIWIN_STYLE_ALWAYSONTOP;
}

int32_t func__multiwin_mousepass() {
    return MULTIWIN_STYLE_MOUSEPASS;
}

int32_t func__multiwin_sizeable() {
    return MULTIWIN_STYLE_SIZEABLE;
}

int32_t func__multiwin_transparent() {
    return MULTIWIN_STYLE_TRANSPARENT;
}

int32_t func__screentop() {
    if (!libqb_is_glut_up())
        return 0;
    int32_t top = GLUTEmu_MultiTop();
    return multiwin_handle_from_id(top < 0 ? 0 : top);
}

// the screen under the mouse pointer now; MULTIWIN_NOSCREEN (1, never a screen handle) when it is outside all of them
int32_t func__mousescreen() {
    if (!libqb_is_glut_up())
        return MULTIWIN_NOSCREEN;
    int32_t id = GLUTEmu_MultiHover();
    return id < 0 ? MULTIWIN_NOSCREEN : multiwin_handle_from_id(id);
}

int32_t func__multiwin_up() {
    return MULTIWIN_UP;
}

int32_t func__multiwin_down() {
    return MULTIWIN_DOWN;
}

int32_t func__multiwin_top() {
    return MULTIWIN_TOP;
}

int32_t func__multiwin_bottom() {
    return MULTIWIN_BOTTOM;
}

// _SCREENEXISTS: the main window is open; _SCREENEXISTS(screenHandle&): that screen is open (0 = main window).
// Never an error: any number that is not an open screen's handle returns 0.
int32_t func_windowexists(int32_t handle, int32_t passed) {
    if (!libqb_is_glut_up())
        return QB_FALSE;
    int32_t id = passed ? multiwin_id_from_handle(handle) : 0;
    return QB_BOOL(id >= 0 && GLUTEmu_MultiExists(id));
}
