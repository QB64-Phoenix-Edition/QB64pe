#pragma once

#include "qbs.h"
#include <cstdint>

inline constexpr auto Window_DefaultWidth = 640;
inline constexpr auto Window_DefaultHeight = 400;

extern int32_t environment__window_width;
extern int32_t environment__window_height;
extern int32_t os_resize_event;
extern int32_t resize_auto;
extern int32_t fullscreen_allowedmode;
extern int32_t fullscreen_allowedsmooth;
extern int32_t fullscreen_smooth;
extern bool resize_snapback;
extern int32_t ScreenResizeScale;
extern int32_t ScreenResize;
extern int32_t full_screen;
extern int32_t full_screen_set;
extern int32_t screen_hide;

void window_update_for_frame(int32_t frame_width, int32_t frame_height);
void window_update_environment_size();
void GLUT_RESIZE_FUNC(int width, int height);
void GLUT_FRAMEBUFFER_RESIZE_FUNC(int width, int height);
void GLUT_DROPFILES_FUNC(int count, const char *paths[]);

// Multiple windows: the window keywords take an optional screen handle as their last argument (none = main window)
void sub__fullscreen(int32_t method, int32_t handle, int32_t passed);
void sub__allowfullscreen(int32_t method, int32_t smooth, int32_t handle, int32_t passed);
int32_t func__fullscreen(int32_t handle = 0, int32_t passed = 0);
int32_t func__fullscreensmooth(int32_t handle = 0, int32_t passed = 0);

void sub__resize(int32_t on_off, int32_t stretch_smooth, int32_t handle = 0, int32_t passed = 0);
int32_t func__resize(int32_t handle = 0, int32_t passed = 0);
int32_t func__resizewidth(int32_t handle = 0, int32_t passed = 0);
int32_t func__resizeheight(int32_t handle = 0, int32_t passed = 0);
int32_t multiwin_exit(int32_t handle);
int32_t func__scaledwidth(int32_t handle = 0, int32_t passed = 0);
int32_t func__scaledheight(int32_t handle = 0, int32_t passed = 0);
bool multiwin_displayorder(int32_t handle, int32_t passed);

int32_t func__desktopwidth();
int32_t func__desktopheight();
int32_t func__desktoprefreshrate();
void sub_screenicon(int32_t handle = 0, int32_t passed = 0);
int32_t func_screenicon(int32_t handle = 0, int32_t passed = 0);
int32_t func__hasfocus(int32_t handle = 0, int32_t passed = 0);
int32_t func__screenx(int32_t handle = 0, int32_t passed = 0);
int32_t func__screeny(int32_t handle = 0, int32_t passed = 0);
void sub__screenmove(int32_t x, int32_t y, int32_t handle, int32_t passed);
// older compilers (the generated C++ in internal/source that bootstraps the IDE) pass no screen handle
inline void sub__screenmove(int32_t x, int32_t y, int32_t passed) {
    sub__screenmove(x, y, 0, passed);
}
void sub__windowsizelimit(int32_t minX, int32_t minY, int32_t maxX, int32_t maxY, int32_t handle, int32_t passed);
// older compilers (the generated C++ in internal/source that bootstraps the IDE) pass no screen handle
inline void sub__windowsizelimit(int32_t minX, int32_t minY, int32_t maxX, int32_t maxY, int32_t passed) {
    sub__windowsizelimit(minX, minY, maxX, maxY, 0, passed);
}
void sub__screenshow(int32_t handle = 0, int32_t passed = 0);
void sub__screenhide(int32_t handle = 0, int32_t passed = 0);
int32_t func__screenhide(int32_t handle = 0, int32_t passed = 0);
void sub__title(qbs *title, int32_t handle = 0, int32_t passed = 0);
qbs *func__title(int32_t handle = 0, int32_t passed = 0);
bool multiwin_icon(int32_t large, int32_t small, int32_t handle, int32_t passed);
void sub__filedrop(int32_t on_off, int32_t handle = 0, int32_t passed = 0);
int32_t func__filedrop(int32_t handle = 0, int32_t passed = 0);
void sub__finishdrop(int32_t handle = 0, int32_t passed = 0);
int32_t func__totaldroppedfiles(int32_t handle = 0, int32_t passed = 0);
qbs *func__droppedfile(int32_t fileIndex, int32_t handle, int32_t passed);
// older compilers (the generated C++ in internal/source that bootstraps the IDE) pass no screen handle
inline qbs *func__droppedfile(int32_t fileIndex, int32_t passed) {
    return func__droppedfile(fileIndex, 0, passed);
}

uintptr_t func__windowhandle(int32_t type, int32_t handle, int32_t passed);
// older compilers (the generated C++ in internal/source that bootstraps the IDE) pass no screen handle
inline uintptr_t func__windowhandle(int32_t type, int32_t passed) {
    return func__windowhandle(type, 0, passed);
}
int32_t func_windowexists(int32_t handle = 0, int32_t passed = 0);

// Multiple windows
#define MULTIWIN_UP 1
#define MULTIWIN_DOWN 2
#define MULTIWIN_TOP 3
#define MULTIWIN_BOTTOM 4

// _NEWSCREEN options& bits beyond the _SCREENSTYLE bits (1 - 16): only when the window opens
#define MULTIWIN_NEW_HIDDEN 32
#define MULTIWIN_NEW_ONBOTTOM 64
#define MULTIWIN_NEW_NOFOCUS 128
#define MULTIWIN_NEW_MINIMIZED 256
#define MULTIWIN_NEW_ALL 511
#define MULTIWIN_NOSCREEN 1 // _MOUSESCREEN when the pointer is outside every window
int32_t func__newscreen(int32_t handle, int32_t options, int32_t opacity, int32_t passed);
void sub__screenorder_array(void *arrayRef);
void sub__setscreenorder(int32_t handle, int32_t position);
int32_t func__setscreenorder(int32_t handle);
void sub__screenstyle(int32_t handle, int32_t flags);
int32_t func__screenstyle(int32_t handle);
void sub__screenopacity(int32_t handle, int32_t opacity);
int32_t func__screenopacity(int32_t handle);
int32_t func__multiwin_borderless();
int32_t func__multiwin_alwaysontop();
int32_t func__multiwin_mousepass();
int32_t func__multiwin_sizeable();
int32_t func__multiwin_transparent();
int32_t func__multiwin_hidden();
int32_t func__multiwin_onbottom();
int32_t func__multiwin_nofocus();
int32_t func__multiwin_minimized();
void sub__freescreen(int32_t handle);
void sub__screenorder(int32_t handle, int32_t op);
int32_t func__screentop();
int32_t func__mousescreen();
int32_t func__multiwin_up();
int32_t func__multiwin_down();
int32_t func__multiwin_top();
int32_t func__multiwin_bottom();
int32_t multiwin_check_screen(int32_t handle); // screen id (0 = main window), -1 with error 258
int32_t multiwin_image_handle(int32_t handle);
int32_t multiwin_screen_image_index(int32_t id);
int32_t multiwin_screen_handle(int32_t id);
int32_t multiwin_source_window();
void sub__screensurface(int32_t handle, int32_t image);
int32_t func__screensurface(int32_t handle);
void sub__display_screen(int32_t handle, int32_t passed);
void sub__autodisplay_screen(int32_t handle, int32_t passed);
int32_t func__autodisplay_screen(int32_t handle, int32_t passed);
int32_t func__display_screen(int32_t handle, int32_t passed);
void multiwin_build_frames(int32_t onlyId = 0);
bool multiwin_release_image(int32_t index);
