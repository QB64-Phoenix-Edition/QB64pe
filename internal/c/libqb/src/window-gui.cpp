#include "libqb-common.h"

#include "error_handle.h"
#include "glut-emu.h"
#include "graphics.h"
#include "main-thread.h"
#include "mutex.h"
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

static int32_t multiwin_id_from_handle(int32_t handle); // forward def

// Multiple windows: the extra window a _RESIZE / _RESIZEWIDTH / _RESIZEHEIGHT handle names,
// 0 for the main window (handle omitted or _DISPLAY), -1 (error raised) for anything else.
static int32_t multiwin_resize_target(int32_t handle, int32_t passed) {
    if (!passed)
        return 0;
    int32_t id = libqb_is_glut_up() ? multiwin_id_from_handle(handle) : -1;
    if (id < 0 || !GLUTEmu_MultiExists(id)) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return -1;
    }
    return id;
}

int32_t func__resize(int32_t handle, int32_t passed) {
    int32_t id = multiwin_resize_target(handle, passed);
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
    int32_t id = multiwin_resize_target(handle, passed);
    if (id < 0)
        return 0;
    if (id > 0)
        return GLUTEmu_MultiGetWindowSize(id).first;
    return resize_event_x;
}

int32_t func__resizeheight(int32_t handle, int32_t passed) {
    int32_t id = multiwin_resize_target(handle, passed);
    if (id < 0)
        return 0;
    if (id > 0)
        return GLUTEmu_MultiGetWindowSize(id).second;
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

// The extra window that shows _DEST (0 = none: the main window applies). Used by _MOUSEMOVE.
int32_t multiwin_dest_window() {
    if (!libqb_is_glut_up())
        return 0;
    int32_t dest = func__dest();
    if (dest < 0 && dest != func__display() && GLUTEmu_MultiExists(-dest))
        return -dest;
    return 0;
}

// _SCREENICON [windowHandle&]
// Without a handle: minimize the whole program as one group (restoring any window of the group from the
// taskbar restores the rest). With a handle: minimize just that window. Windows the user minimizes or
// restores on their own are not affected.
void sub_screenicon(int32_t handle, int32_t passed) {
    NEEDS_GLUT();
    if (is_error_pending())
        return;
    if (!passed) {
        GLUTEmu_MultiMinimizeProgram();
        return;
    }
    int32_t id = handle > 0 ? -1 : multiwin_id_from_handle(handle);
    if (id < 0 || !GLUTEmu_MultiExists(id)) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return;
    }
    GLUTEmu_MultiMinimizeOne(id);
}

// _SCREENICON[(windowHandle&)]: without a handle -1 while every open window is minimized; with a handle
// -1 while that window is minimized (0 for a closed window, error 5 for a positive handle)
int32_t func_screenicon(int32_t handle, int32_t passed) {
    if (passed && handle > 0) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return QB_FALSE;
    }
    OPTIONAL_GLUT(QB_FALSE);
    if (!passed)
        return QB_BOOL(GLUTEmu_MultiAllMinimized());
    int32_t id = multiwin_id_from_handle(handle);
    if (id < 0 || !GLUTEmu_MultiExists(id))
        return QB_FALSE;
    return QB_BOOL(GLUTEmu_MultiIsMinimized(id));
}

int32_t func__hasfocus() {
    OPTIONAL_GLUT(QB_FALSE);
    return QB_BOOL(GLUTEmu_WindowIsFocused());
}

// Multiple windows: which extra window the window commands (_TITLE, _SCREENMOVE, ...) act on.
// _DEST's window if _DEST is shown in an extra window; the main window if _DEST is the display page;
// otherwise the top window. Returns 0 for the main window.
static int32_t multiwin_target() {
    if (!libqb_is_glut_up())
        return 0;
    int32_t dest = -func__dest();
    if (dest == -func__display())
        return 0;
    if (GLUTEmu_MultiExists(dest))
        return dest;
    int32_t top = GLUTEmu_MultiTop();
    return top > 0 ? top : 0;
}

int32_t func__screenx() {
    NEEDS_GLUT(0);
    if (auto id = multiwin_target())
        return GLUTEmu_MultiGetPosition(id).first;
    return GLUTEmu_WindowGetPosition().first;
}

int32_t func__screeny() {
    NEEDS_GLUT(0);
    if (auto id = multiwin_target())
        return GLUTEmu_MultiGetPosition(id).second;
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

    if (auto id = multiwin_target()) {
        GLUTEmu_MultiMove(id, x, y, passed != 2);
        return;
    }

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
    if (auto id = multiwin_target()) {
        GLUTEmu_MultiSetHidden(id, false);
        return;
    }
    libqb_start_glut_thread();

    screen_hide = 0;

    GLUTEmu_WindowHide(false);
}

void sub__screenhide() {
    if (auto id = multiwin_target()) {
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

int32_t func__screenhide() {
    if (auto id = multiwin_target())
        return GLUTEmu_MultiIsHidden(id) ? -1 : 0;
    return -screen_hide;
}

void sub__title(qbs *title) {
    if (auto id = multiwin_target()) {
        GLUTEmu_MultiSetTitle(id, std::string_view(reinterpret_cast<const char *>(title->chr), title->len));
        return;
    }
    GLUTEmu_WindowSetTitle(std::string_view(reinterpret_cast<const char *>(title->chr), title->len));
}

qbs *func__title() {
    std::string title = multiwin_target() ? GLUTEmu_MultiGetTitle(multiwin_target()) : std::string(GLUTEmu_WindowGetTitle());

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

//----------------------------------------------------------------------------------------------------
// Multiple windows: _NEWSCREEN, _CLOSESCREEN, _SCREENORDER, _SCREENTOP, _MOUSESCREEN, _SCREENEXISTS(h&)
// Window id 0 = the main window (it shows the display page); extra windows use the image index.
//----------------------------------------------------------------------------------------------------

static libqb_mutex *multiwin_mutex() {
    static libqb_mutex *m = libqb_mutex_new();
    return m;
}

// QB64 handle -> window id (0 = main, >0 = extra image index), -1 = not a window handle. 0 means the top window.
static int32_t multiwin_id_from_handle(int32_t handle) {
    if (handle == 0)
        return GLUTEmu_MultiTop();
    if (handle > 0)
        return -1;
    if (handle == func__display())
        return 0;
    return -handle;
}

static int32_t multiwin_handle_from_id(int32_t id) {
    if (id < 0)
        return 0;
    if (id == 0)
        return func__display();
    return -id;
}

// image index of the top window if it is an extra window, else 0 (used by _DEST 0 / _SOURCE 0)
int32_t multiwin_top_image() {
    if (!libqb_is_glut_up())
        return 0;
    auto top = GLUTEmu_MultiTop();
    if (top > 0 && top < nextimg && img[top].valid)
        return top;
    return 0;
}

// Converts every extra window's image to a BGRA frame and hands it to the window. Called by display().
void multiwin_build_frames() {
    if (!libqb_is_glut_up())
        return;
    libqb_mutex_guard guard(multiwin_mutex());
    auto list = GLUTEmu_MultiList();
    if (list.empty())
        return;
    static std::vector<uint32_t> buf;
    for (auto &entry : list) {
        int32_t i = entry.id;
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
            // _TRANSPARENT: keep the alpha channel (premultiplied for the desktop compositor);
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
        GLUTEmu_MultiSubmitFrame(i, buf.data(), w, h);
    }
}

// _EXIT(windowHandle&) (plain _EXIT is func__exit() in libqb.cpp and is unchanged)
// The first call for a window opts it in: from then on its close box (or Alt+F4) no longer closes the
// window or sets plain _EXIT, it only makes _EXIT(windowHandle&) return 1 (once per click).
// A closed (or freed) window returns 0; only a positive handle (never a window) is an error.
int32_t multiwin_exit(int32_t handle) {
    if (is_error_pending())
        return 0;
    if (handle > 0) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL); // never a window handle
        return 0;
    }
    if (!libqb_is_glut_up())
        return 0;
    int32_t id = multiwin_id_from_handle(handle);
    if (id < 0 || !GLUTEmu_MultiExists(id))
        return 0; // closed (or freed) window: no close requests, no error
    int32_t r = GLUTEmu_MultiWindowExit(id);
    return r > 0 ? r : 0;
}

// _SCREENRESIZE imageHandle&, width&, height&
// Changes the size of a graphics image in place (same handle). If the image is shown in an extra
// window, the window is resized to match, unless the user is resizing it (see MultiResizeImage).
void sub__screenresize(int32_t handle, int32_t width, int32_t height) {
    if (is_error_pending())
        return;
    if (handle >= 0 || handle == func__display()) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL); // use SCREEN _NEWIMAGE for the main window
        return;
    }
    int32_t i = -handle;
    if (i >= nextimg || !img[i].valid) {
        error(QB_ERROR_INVALID_HANDLE);
        return;
    }
    int32_t err;
    {
        libqb_mutex_guard guard(multiwin_mutex()); // multiwin_build_frames() may be reading the pixels
        err = image_resize_in_place(i, width, height);
    }
    if (err) {
        error(err);
        return;
    }
    if (libqb_is_glut_up() && GLUTEmu_MultiExists(i)) {
        GLUTEmu_MultiResizeImage(i, width, height);
        multiwin_build_frames();
    }
}

// Called by _FREEIMAGE before an image is freed. Closes its window; returns false (error raised) when it is the last window.
bool multiwin_release_image(int32_t index) {
    if (!libqb_is_glut_up() || index <= 0 || !GLUTEmu_MultiExists(index))
        return true;
    if (GLUTEmu_MultiOpenCount() <= 1) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return false;
    }
    libqb_mutex_guard guard(multiwin_mutex());
    GLUTEmu_MultiDestroy(index);
    return true;
}

// h& = _NEWSCREEN(imageHandle&[, [_TOP|_BOTTOM][, [style&][, opacity%]]])
// Shows an existing image (made with _NEWIMAGE, _LOADIMAGE, _COPYIMAGE...) in a window of its own.
// Returns the window's handle (the same value as the image handle, so _DEST/_SOURCE work with it),
// or 0 if no window was opened (text-mode image, image already in a window).
int32_t func__newscreen(int32_t handle, int32_t position, int32_t flags, int32_t opacity, int32_t passed) {
    if (is_error_pending())
        return 0;
    bool top = true;
    if (!(passed & 2))
        flags = 0;
    if (!(passed & 4))
        opacity = 255;
    if (flags & ~MULTIWIN_STYLE_ALL) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return 0;
    }
    if (passed & 1) {
        if (position != MULTIWIN_TOP && position != MULTIWIN_BOTTOM) {
            error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
            return 0;
        }
        top = (position == MULTIWIN_TOP);
    }
    if (handle >= 0) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return 0;
    }
    int32_t i = -handle;
    if (i >= nextimg || !img[i].valid) {
        error(QB_ERROR_INVALID_HANDLE);
        return 0;
    }
    OPTIONAL_GLUT(0);

    if (handle == func__display()) { // reopen the main window
        if (GLUTEmu_MultiExists(0))
            return 0;
        GLUTEmu_MultiShowMain(true);
        if (!top)
            GLUTEmu_MultiOrder(0, MULTIWIN_BOTTOM);
        if (passed & 2)
            GLUTEmu_MultiSetStyle(0, flags);
        if (passed & 4)
            GLUTEmu_MultiSetOpacity(0, opacity);
        return handle;
    }

    if (img[i].text || (img[i].bytes_per_pixel != 1 && img[i].bytes_per_pixel != 4))
        return 0; // text-mode images can not be shown in an extra window (yet)
    if (GLUTEmu_MultiExists(i))
        return 0; // already in a window

    if (!GLUTEmu_MultiCreate(i, img[i].width, img[i].height, top, "", flags, opacity))
        return 0;
    multiwin_build_frames();
    return handle;
}

void sub__closescreen(int32_t handle) {
    if (is_error_pending())
        return;
    if (!libqb_is_glut_up()) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return;
    }
    int32_t id = multiwin_id_from_handle(handle);
    if (id < 0 || !GLUTEmu_MultiExists(id) || GLUTEmu_MultiOpenCount() <= 1) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL); // not a window, or the last open window
        return;
    }
    if (id == 0) {
        GLUTEmu_MultiShowMain(false);
    } else {
        libqb_mutex_guard guard(multiwin_mutex());
        GLUTEmu_MultiDestroy(id);
    }
}

void sub__screenorder(int32_t handle, int32_t op) {
    if (is_error_pending())
        return;
    if (op < MULTIWIN_UP || op > MULTIWIN_BOTTOM || !libqb_is_glut_up()) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return;
    }
    int32_t id = multiwin_id_from_handle(handle);
    if (id < 0 || !GLUTEmu_MultiOrder(id, op))
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
}

// _SCREENORDER handleArray(): lowest index = top window; entries that are not open windows are skipped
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
        int32_t h = handles[k];
        if (h >= 0) // 0 = empty slot, positive numbers are not window handles
            continue;
        int32_t id = multiwin_id_from_handle(h);
        if (id >= 0 && GLUTEmu_MultiExists(id))
            ids.push_back(id);
    }
    if (!ids.empty())
        GLUTEmu_MultiOrderList(ids);
}

// layers: 0 = top layer ... 255 = bottom layer, new windows start at 128
void sub__setscreenorder(int32_t handle, int32_t position) {
    if (is_error_pending())
        return;
    if (!libqb_is_glut_up()) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return;
    }
    int32_t id = multiwin_id_from_handle(handle);
    if (id < 0 || !GLUTEmu_MultiExists(id) || !GLUTEmu_MultiSetLayer(id, position))
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
}

int32_t func__setscreenorder(int32_t handle) {
    if (!libqb_is_glut_up())
        return 128;
    int32_t id = multiwin_id_from_handle(handle);
    if (id < 0 || !GLUTEmu_MultiExists(id)) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return 0;
    }
    return GLUTEmu_MultiGetLayer(id);
}

void sub__screenstyle(int32_t handle, int32_t flags) {
    if (is_error_pending())
        return;
    int32_t id = libqb_is_glut_up() ? multiwin_id_from_handle(handle) : -1;
    if (id < 0 || !GLUTEmu_MultiExists(id) || (flags & ~MULTIWIN_STYLE_ALL)) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return;
    }
    GLUTEmu_MultiSetStyle(id, flags);
}

int32_t func__screenstyle(int32_t handle) {
    int32_t id = libqb_is_glut_up() ? multiwin_id_from_handle(handle) : -1;
    if (id < 0 || !GLUTEmu_MultiExists(id)) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return 0;
    }
    return GLUTEmu_MultiGetStyle(id);
}

void sub__screenopacity(int32_t handle, int32_t opacity) {
    if (is_error_pending())
        return;
    int32_t id = libqb_is_glut_up() ? multiwin_id_from_handle(handle) : -1;
    if (id < 0 || !GLUTEmu_MultiExists(id)) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return;
    }
    GLUTEmu_MultiSetOpacity(id, opacity);
}

int32_t func__screenopacity(int32_t handle) {
    int32_t id = libqb_is_glut_up() ? multiwin_id_from_handle(handle) : -1;
    if (id < 0 || !GLUTEmu_MultiExists(id)) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return 0;
    }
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
        return func__display();
    return multiwin_handle_from_id(GLUTEmu_MultiTop());
}

int32_t func__mousescreen() {
    if (!libqb_is_glut_up())
        return 0;
    return multiwin_handle_from_id(GLUTEmu_MultiHover());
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

int32_t func_windowexists(int32_t handle, int32_t passed) {
    if (!passed)
        return QB_BOOL(libqb_is_glut_up());
    if (!libqb_is_glut_up())
        return QB_FALSE;
    int32_t id = multiwin_id_from_handle(handle);
    return QB_BOOL(id >= 0 && GLUTEmu_MultiExists(id));
}
