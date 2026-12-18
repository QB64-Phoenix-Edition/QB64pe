#include "libqb-common.h"

#include "error_handle.h"
#include "glut-emu.h"
#include "graphics.h"
#include "main-thread.h"
#include "window.h"
#include <cstring>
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

void sub__fullscreen(int32_t method, int32_t passed) {
    // ref: "[{_OFF|_STRETCH|_SQUAREPIXELS|OFF}][, _SMOOTH]"
    //          1      2           3        4         1
    int32_t x = 0;
    if (method == 0)
        x = 1;
    if (method == 1 || method == 4)
        x = 0;
    if (method == 2)
        x = 1;
    if (method == 3)
        x = 2;
    if (passed & 1)
        fullscreen_smooth = 1;
    else
        fullscreen_smooth = 0;
    if (full_screen != x)
        full_screen_set = x;
    force_display_update = 1;
}

void sub__allowfullscreen(int32_t method, int32_t smooth) {
    // ref: "[{_STRETCH|_SQUAREPIXELS|_OFF|_ALL|OFF}][, _SMOOTH|_OFF|_ALL|OFF]"
    //            1          2         3    4   5         1      2    3   4
    fullscreen_allowedmode = method;
    if (method == 3 || method == 5)
        fullscreen_allowedmode = -1;
    if (method == 4 || method == 0)
        fullscreen_allowedmode = 0;

    fullscreen_allowedsmooth = smooth;
    if (smooth == 2 || smooth == 4)
        fullscreen_allowedsmooth = -1;
    if (smooth == 3 || smooth == 0)
        fullscreen_allowedsmooth = 0;
}

int32_t func__fullscreen() {
    if (full_screen_set != -1)
        return full_screen_set;
    return full_screen;
}

int32_t func__fullscreensmooth() {
    return -fullscreen_smooth;
}

void sub__resize(int32_t on_off, int32_t stretch_smooth) {
    //                   0 1  2          0 1       2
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

int32_t func__resize() {
    if (resize_snapback)
        return QB_FALSE; // resize must be enabled

    if (resize_event) {
        resize_event = false;
        return QB_TRUE;
    }
    return QB_FALSE;
}

int32_t func__resizewidth() {
    return resize_event_x;
}

int32_t func__resizeheight() {
    return resize_event_y;
}

int32_t func__scaledwidth() {
    return Window_FramebufferWidth;
}

int32_t func__scaledheight() {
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

void sub_screenicon() {
    NEEDS_GLUT();
    GLUTEmu_WindowMinimize();
}

int32_t func_screenicon() {
    OPTIONAL_GLUT(QB_FALSE);
    return QB_BOOL(GLUTEmu_WindowIsMinimized());
}

int32_t func__hasfocus() {
    OPTIONAL_GLUT(QB_FALSE);
    return QB_BOOL(GLUTEmu_WindowIsFocused());
}

int32_t func__screenx() {
    NEEDS_GLUT(0);
    return GLUTEmu_WindowGetPosition().first;
}

int32_t func__screeny() {
    NEEDS_GLUT(0);
    return GLUTEmu_WindowGetPosition().second;
}

void sub__screenmove(int32_t x, int32_t y, int32_t passed) {
    if (is_error_pending() || full_screen) {
        return;
    }

    if (!passed || passed == 3) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return;
    }

    // We will allow this to pass through even if GLUTEmu is not ready, so that the window position can be cached and applied when GLUTEmu creates the window.

    if (passed == 2) {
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

void sub__windowsizelimit(int32_t minX, int32_t minY, int32_t maxX, int32_t maxY, int32_t passed) {
    if (is_error_pending() || full_screen) {
        return;
    }

    // We will allow this to pass through even if GLUTEmu is not ready, so that the window limits can be cached and applied when GLUTEmu creates the window.

    if (display_page && display_page->text) {
        int32_t fw = fontwidth[display_page->font];
        int32_t fh = fontheight[display_page->font];
        minX *= fw;
        maxX *= fw;
        minY *= fh;
        maxY *= fh;
    }

    if (!passed) {
        GLUTEmu_WindowSetSizeLimits(-1, -1, -1, -1);
    } else if ((passed & 1) && (passed & 2)) {
        GLUTEmu_WindowSetSizeLimits(minX, minY, maxX, maxY);
    } else if (passed & 1) {
        GLUTEmu_WindowSetMinimumSizeLimits(minX, minY);
    } else if (passed & 2) {
        GLUTEmu_WindowSetMaximumSizeLimits(maxX, maxY);
    }
}

void sub__screenshow() {
    libqb_start_glut_thread();

    screen_hide = 0;

    GLUTEmu_WindowHide(false);
}

void sub__screenhide() {
    if (screen_hide)
        return;

    // This is probably unnecessary, no conditions allow for screen_hide==0 without GLUT running, but it doesn't hurt anything.
    libqb_start_glut_thread();

    GLUTEmu_WindowHide(true);

    screen_hide = 1;
}

int32_t func__screenhide() {
    return -screen_hide;
}

void sub__title(qbs *title) {
    GLUTEmu_WindowSetTitle(std::string_view(reinterpret_cast<const char *>(title->chr), title->len));
}

qbs *func__title() {
    auto title = GLUTEmu_WindowGetTitle();

    // qbs_new_txt_len() only points at the text, and title is gone once we return, so copy it
    auto tqbs = qbs_new(title.length(), 1);
    if (!title.empty()) {
        memcpy(tqbs->chr, title.data(), title.length());
    }

    return tqbs;
}

void GLUT_DROPFILES_FUNC(int count, const char *paths[]) {
    if (!acceptFileDrop) {
        return;
    }

    droppedFiles.clear();
    droppedFileIndex = -1;

    if (count <= 0 || !paths) {
        return;
    }

    droppedFiles.reserve(static_cast<std::size_t>(count));

    for (int index = 0; index < count; ++index) {
        if (paths[index]) {
            droppedFiles.emplace_back(paths[index]);
        }
    }
}

void sub__filedrop(int32_t on_off) {
    if (on_off == 2) {
        acceptFileDrop = false;
        sub__finishdrop();
        return;
    }

    if ((on_off == 0) || (on_off == 1)) {
        acceptFileDrop = true;
    }
}

int32_t func__filedrop() {
    return QB_BOOL(acceptFileDrop);
}

void sub__finishdrop() {
    droppedFiles.clear();
    droppedFileIndex = -1;
}

int32_t func__totaldroppedfiles() {
    return static_cast<int32_t>(droppedFiles.size());
}

qbs *func__droppedfile(int32_t fileIndex, int32_t passed) {
    if (droppedFiles.empty()) {
        droppedFileIndex = -1;
        return qbs_new_txt("");
    }

    if (passed) {
        droppedFileIndex = fileIndex - 1;
    } else {
        ++droppedFileIndex;
    }

    int32_t size = static_cast<int32_t>(droppedFiles.size());

    if ((droppedFileIndex < 0) || (droppedFileIndex >= size)) {
        if (!passed) {
            sub__finishdrop();
        }

        droppedFileIndex = -1;
        return qbs_new_txt("");
    }

    size_t index = static_cast<std::size_t>(droppedFileIndex);
    int32_t length = static_cast<int32_t>(droppedFiles[index].length());
    auto result = qbs_new(length, 1);
    std::memcpy(result->chr, droppedFiles[index].data(), length);

    if (!passed && droppedFileIndex == size - 1) {
        sub__finishdrop();
    }

    return result;
}

uintptr_t func__windowhandle(int32_t type, int32_t passed) {
    if (!passed) {
        type = 0;
    }

    return reinterpret_cast<uintptr_t>(GLUTEmu_WindowGetNativeHandle(type));
}

int32_t func_windowexists() {
    return QB_BOOL(libqb_is_glut_up());
}
