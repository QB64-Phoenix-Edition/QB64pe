#pragma once

#include "glut-emu.h"
#include "qbs.h"
#include <cstdint>

inline constexpr auto Mouse_MaxSupportedButtons = 8;
enum class Mouse_Button { None = 0, Left = 1, Right = 2, Middle = 3, Four = 4, Five = 5, Six = 6, Seven = 7, Eight = 8 };

void GLUT_MOUSE_POSITION_FUNC(double x, double y, GLUTEnum_MouseCursorMode mode);
void GLUT_MOUSE_BUTTON_FUNC(double x, double y, GLUTEmu_MouseButton button, GLUTEmu_ButtonAction action);
void GLUT_MOUSE_SCROLL_FUNC(double x, double y, double xOffset, double yOffset);
void GLUT_MOUSE_NOTIFY_FUNC(double x, double y, bool entered);
void GLUT_MOUSE_FOCUS_FUNC(bool focused);

void Mouse_QueueButtonDownEvent(int button, double x, double y);
void Mouse_QueueButtonUpEvent(int button, double x, double y);
void Mouse_QueuePositionEvent(double x, double y, GLUTEnum_MouseCursorMode mode);
void Mouse_QueueScrollEvent(double x, double y, double xOffset, double yOffset);

void mouse_get_int33_status(uint16_t *buttons, double *x, double *y);

void mouse_screen_focus(int32_t id, bool focused);
void mouse_forget_screen(int32_t id);

void sub__mousehide(int32_t disable = 0, int32_t handle = 0, int32_t passed = 0);
void sub__mouseshow(qbs *qbsStyle, int32_t handle, int32_t passed);
void sub__mousecursor(int32_t imageHandle, int32_t hotspotX, int32_t hotspotY, int32_t handle, int32_t passed);
int32_t func__mousehidden(int32_t handle = 0, int32_t passed = 0);
int32_t func__mousedisabled(int32_t handle = 0, int32_t passed = 0);
double func__mousemovementx(int32_t handle = 0, int32_t passed = 0);
double func__mousemovementy(int32_t handle = 0, int32_t passed = 0);
void sub__mousemove(double x, double y, int32_t handle = 0, int32_t passed = 0);
double func__mousex(int32_t handle = 0, int32_t passed = 0);
double func__mousey(int32_t handle = 0, int32_t passed = 0);
int32_t func__mouseinput(int32_t handle = 0, int32_t passed = 0);
int32_t func__mousebutton(int32_t i, int32_t handle = 0, int32_t passed = 0);
double func__mousewheel(int32_t axis, int32_t handle, int32_t passed);
// older compilers (the generated C++ in internal/source that bootstraps the IDE) pass no screen handle
inline double func__mousewheel(int32_t axis, int32_t passed) {
    return func__mousewheel(axis, 0, passed);
}
