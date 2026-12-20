#include "libqb-common.h"

#include "error_handle.h"
#include "graphics.h"
#include "window.h"
#ifdef QB64_WINDOWS
#    include <windows.h>
#endif

// Most of these are stubs, but we could wire these up to to a library to do something useful in the future

#if defined(QB64_LINUX)
// glut-emu is also linked by console-only programs. They have no GUI frame
// to resize, so interactive X11 frame deferral must always remain disabled.
bool qb64_x11_manual_resize_enabled() {
    return false;
}

void qb64_apply_deferred_frame_resize() {}

// Console-only programs have no graphical frame to wait for.
bool qb64_x11_center_frame_ready(int, int) {
    return true;
}
#endif

#if defined(QB64_MACOSX)
bool qb64_mac_center_frame_ready(int, int) {
    return true;
}
#endif

#if defined(QB64_WINDOWS)
// The shared window backend also needs this symbol in console-only builds.
bool qb64_win_center_frame_ready(int, int) {
    return true;
}
#endif

extern void sub__consoletitle(qbs *);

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

void GLUT_RESIZE_FUNC(int width, int height) {
    resize_pending = false;

    if ((display_x != width) || (display_y != height)) {
        resize_event_x = width;
        resize_event_y = height;
        resize_event = true;
        display_x = width;
        display_y = height;
        os_resize_event = 1;
    }
}

void GLUT_FRAMEBUFFER_RESIZE_FUNC([[maybe_unused]] int width, [[maybe_unused]] int height) {}

void window_update_for_frame(int32_t frame_width, int32_t frame_height) {
    os_resize_event = 0;
    display_required_x = frame_width;
    display_required_y = frame_height;
    resize_snapback_x = display_required_x;
    resize_snapback_y = display_required_y;
    display_x = frame_width;
    display_y = frame_height;

    if (full_screen_set != -1) {
        full_screen = full_screen_set;
        full_screen_set = -1;
    }
}

void window_update_environment_size() {
    environment__window_width = display_x;
    environment__window_height = display_y;
}

void sub__fullscreen(int32_t method, int32_t passed) {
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
    if (on_off == 1)
        resize_snapback = false;
    if (on_off == 2)
        resize_snapback = true;

    if (stretch_smooth) {
        resize_auto = stretch_smooth;
    } else {
        resize_auto = 0;
    }
}

int32_t func__resize(int32_t handle, int32_t passed) {
    if (passed && handle != 0) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL); // no extra windows in a console program
        return QB_FALSE;
    }

    if (resize_snapback)
        return QB_FALSE; // resize must be enabled

    if (resize_event) {
        resize_event = false;
        return QB_TRUE;
    }

    return QB_FALSE;
}

int32_t func__resizewidth(int32_t handle, int32_t passed) {
    if (passed && handle != 0) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return 0;
    }
    return resize_event_x;
}

int32_t func__resizeheight(int32_t handle, int32_t passed) {
    if (passed && handle != 0) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return 0;
    }
    return resize_event_y;
}

// no extra windows in a console program
int32_t multiwin_dest_window() {
    return 0;
}

// a number that could be a screen handle: 0 (main window) or an odd number from -16777217 down
static bool multiwin_handle_form(int32_t handle) {
    return handle == 0 || (handle <= -16777217 && ((int64_t(-16777217) - handle) & 1) == 0);
}

// _KEYHIT(screenHandle&) / _KEYDOWN(code&, screenHandle&): only the main window (0) exists here
int32_t multiwin_key_screen(int32_t handle) {
    if (handle != 0) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return -1;
    }
    return 0;
}

int32_t func__exit(int32_t handle, int32_t passed);

// _EXIT(screenHandle&): there are no windows (and no close boxes) in a console program
int32_t multiwin_exit(int32_t handle) {
    if (!multiwin_handle_form(handle))
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
    else if (handle == 0)
        return func__exit(0, 0); // _EXIT(0) is plain _EXIT
    return 0;
}

int32_t func__scaledwidth() {
    return environment_2d__screen_scaled_width;
}

int32_t func__scaledheight() {
    return environment_2d__screen_scaled_height;
}

int32_t func__desktopwidth() {
    return 0;
}

int32_t func__desktopheight() {
    return 0;
}

int32_t func__desktoprefreshrate() {
    return 0;
}

void sub_screenicon(int32_t handle, int32_t passed) {
    if (passed && !multiwin_handle_form(handle))
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
}

int32_t func_screenicon(int32_t handle, int32_t passed) {
    if (passed && !multiwin_handle_form(handle))
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
    return QB_FALSE;
}

int32_t func__hasfocus(int32_t handle, int32_t passed) {
    if (passed && !multiwin_handle_form(handle))
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
    return QB_FALSE;
}

int32_t func__screenx() {
    return 0;
}

int32_t func__screeny() {
    return 0;
}

void sub__screenmove([[maybe_unused]] int32_t x, [[maybe_unused]] int32_t y, int32_t passed) {
    if (is_error_pending() || full_screen) {
        return;
    }

    if (!passed || passed == 3) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
    }
}

void sub__windowsizelimit([[maybe_unused]] int32_t minX, [[maybe_unused]] int32_t minY, [[maybe_unused]] int32_t maxX, [[maybe_unused]] int32_t maxY,
                          [[maybe_unused]] int32_t passed) {
    if (is_error_pending() || full_screen) {
        return;
    }
}

void sub__screenshow() {
    screen_hide = 0;
}

void sub__screenhide() {
    if (screen_hide)
        return;

    screen_hide = 1;
}

int32_t func__screenhide() {
    return -screen_hide;
}

void sub__title(qbs *title) {
    sub__consoletitle(title);
}

qbs *func__title() {
    return qbs_new_txt("");
}

void GLUT_DROPFILES_FUNC([[maybe_unused]] int count, [[maybe_unused]] const char *paths[]) {}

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

void sub__finishdrop() {}

int32_t func__totaldroppedfiles() {
    return 0;
}

qbs *func__droppedfile([[maybe_unused]] int32_t fileIndex, [[maybe_unused]] int32_t passed) {
    return qbs_new_txt("");
}

uintptr_t func__windowhandle([[maybe_unused]] int32_t type, [[maybe_unused]] int32_t passed) {
#ifdef QB64_WINDOWS
    static const void *generic_window_handle = nullptr;

    if (!generic_window_handle) {
        char pszConsoleTitle[1024];
        GetConsoleTitleA(pszConsoleTitle, 1024);
        generic_window_handle = FindWindowA(NULL, pszConsoleTitle);
    }

    return reinterpret_cast<uintptr_t>(generic_window_handle);
#else
    return 0;
#endif
}

int32_t func_windowexists(int32_t handle, int32_t passed) {
    return (passed && handle != 0) ? QB_FALSE : QB_TRUE;
}

// Multiple windows are not available in console-only programs
int32_t multiwin_image_handle(int32_t handle) {
    return handle > -16777217 ? handle : 0; // no screens: a screen handle is not open
}

int32_t multiwin_screen_image_index(int32_t id) {
    (void)id;
    return 0;
}

int32_t multiwin_screen_handle(int32_t id) {
    (void)id;
    return 0;
}

bool multiwin_keyboard_unavailable() {
    return false;
}

void multiwin_reopen_main() {}

void sub__screensurface(int32_t handle, int32_t image) {
    (void)handle;
    (void)image;
    error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
}

int32_t func__screensurface(int32_t handle) {
    if (handle == 0)
        return func__display();
    error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
    return 0;
}

static int32_t console_keysource = 0;

void sub__keysource(int32_t handle) {
    if (handle != 0 && handle != MULTIWIN_FOLLOWFOCUS) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return;
    }
    console_keysource = handle;
}

int32_t func__keysource() {
    return console_keysource;
}

int32_t func__followfocus() {
    return MULTIWIN_FOLLOWFOCUS;
}

void multiwin_build_frames() {}

bool multiwin_release_image(int32_t index) {
    (void)index;
    return true;
}

int32_t func__newscreen(int32_t handle, int32_t position, int32_t flags, int32_t opacity, int32_t passed) {
    (void)handle;
    (void)position;
    (void)flags;
    (void)opacity;
    (void)passed;
    return 0;
}

void sub__screenorder_array(void *arrayRef) {
    (void)arrayRef;
}

void sub__setscreenorder(int32_t handle, int32_t position) {
    (void)handle;
    (void)position;
    error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
}

int32_t func__setscreenorder(int32_t handle) {
    (void)handle;
    return 0;
}

void sub__screenstyle(int32_t handle, int32_t flags) {
    (void)handle;
    (void)flags;
    error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
}

int32_t func__screenstyle(int32_t handle) {
    (void)handle;
    return 0;
}

void sub__screenopacity(int32_t handle, int32_t opacity) {
    (void)handle;
    (void)opacity;
    error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
}

int32_t func__screenopacity(int32_t handle) {
    (void)handle;
    return 0;
}

int32_t func__multiwin_borderless() {
    return 1;
}

int32_t func__multiwin_alwaysontop() {
    return 2;
}

int32_t func__multiwin_mousepass() {
    return 4;
}

int32_t func__multiwin_sizeable() {
    return 8;
}

int32_t func__multiwin_transparent() {
    return 16;
}

void sub__closescreen(int32_t handle) {
    (void)handle;
    error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
}

void sub__screenorder(int32_t handle, int32_t op) {
    (void)handle;
    (void)op;
    error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
}

int32_t func__screentop() {
    return 0;
}

int32_t func__mousescreen() {
    return MULTIWIN_NOSCREEN;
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
