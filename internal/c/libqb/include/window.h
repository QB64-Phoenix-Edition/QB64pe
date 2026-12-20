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

void sub__fullscreen(int32_t method, int32_t passed);
void sub__allowfullscreen(int32_t method, int32_t smooth);
int32_t func__fullscreen();
int32_t func__fullscreensmooth();

void sub__resize(int32_t on_off, int32_t stretch_smooth);
int32_t func__resize(int32_t handle = 0, int32_t passed = 0);
int32_t func__resizewidth(int32_t handle = 0, int32_t passed = 0);
int32_t func__resizeheight(int32_t handle = 0, int32_t passed = 0);
int32_t multiwin_dest_window();
int32_t multiwin_exit(int32_t handle);
int32_t func__scaledwidth();
int32_t func__scaledheight();

int32_t func__desktopwidth();
int32_t func__desktopheight();
int32_t func__desktoprefreshrate();
void sub_screenicon(int32_t handle = 0, int32_t passed = 0);
int32_t func_screenicon(int32_t handle = 0, int32_t passed = 0);
int32_t func__hasfocus(int32_t handle = 0, int32_t passed = 0);
int32_t func__screenx();
int32_t func__screeny();
void sub__screenmove(int32_t x, int32_t y, int32_t passed);
void sub__windowsizelimit(int32_t minX, int32_t minY, int32_t maxX, int32_t maxY, int32_t passed);
void sub__screenshow();
void sub__screenhide();
int32_t func__screenhide();
void sub__title(qbs *title);
qbs *func__title();
void sub__filedrop(int32_t on_off);
int32_t func__filedrop();
void sub__finishdrop();
int32_t func__totaldroppedfiles();
qbs *func__droppedfile(int32_t fileIndex, int32_t passed);

uintptr_t func__windowhandle(int32_t type = 0, int32_t passed = 0);
int32_t func_windowexists(int32_t handle = 0, int32_t passed = 0);

// Multiple windows
#define MULTIWIN_UP 1
#define MULTIWIN_DOWN 2
#define MULTIWIN_TOP 3
#define MULTIWIN_BOTTOM 4
#define MULTIWIN_FOLLOWFOCUS 1 // _KEYSOURCE _FOLLOWFOCUS (positive: never a screen handle)
#define MULTIWIN_NOSCREEN 1    // _MOUSESCREEN when the pointer is outside every window
int32_t func__newscreen(int32_t handle, int32_t position, int32_t flags, int32_t opacity, int32_t passed);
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
void sub__closescreen(int32_t handle);
void sub__screenorder(int32_t handle, int32_t op);
int32_t func__screentop();
int32_t func__mousescreen();
int32_t func__multiwin_up();
int32_t func__multiwin_down();
int32_t func__multiwin_top();
int32_t func__multiwin_bottom();
int32_t multiwin_image_handle(int32_t handle);
int32_t multiwin_key_screen(int32_t handle);
int32_t multiwin_screen_image_index(int32_t id);
int32_t multiwin_screen_handle(int32_t id);
bool multiwin_keyboard_unavailable();
void multiwin_reopen_main();
void sub__screensurface(int32_t handle, int32_t image);
int32_t func__screensurface(int32_t handle);
void sub__keysource(int32_t handle);
int32_t func__keysource();
int32_t func__followfocus();
void multiwin_build_frames();
bool multiwin_release_image(int32_t index);
