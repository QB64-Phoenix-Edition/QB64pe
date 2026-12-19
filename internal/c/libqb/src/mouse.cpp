#include "libqb-common.h"

#include "ascii.h"
#include "console.h"
#include "error_handle.h"
#include "game_controller.h"
#include "glut-emu.h"
#include "graphics.h"
#include "main-thread.h"
#include "mouse.h"
#include "qbs.h"
#include "ring-buffer.h"
#include "rounding.h"
#include "window.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <utility>

extern int32_t environment_2d__screen_width;
extern int32_t environment_2d__screen_height;
extern int32_t environment_2d__screen_x1;
extern int32_t environment_2d__screen_y1;
extern float environment_2d__screen_x_scale;
extern float environment_2d__screen_y_scale;

extern int32_t x_monitor;
extern int32_t y_monitor;

int32_t x_offset = 0;
int32_t y_offset = 0;
int32_t x_limit = 0;
int32_t y_limit = 0;

// Mouse event produced by the GUI/GLFW callbacks and consumed by _MOUSEINPUT.
// x/y are raw window pixel coordinates.
struct mouse_event {
    double x;
    double y;
    double movementx; // relative movement delta (for raw / disabled mouse mode)
    double movementy; // relative movement delta (for raw / disabled mouse mode)
    uint32_t buttons; // button N uses bit (N - 1): 1=left, 2=right, 3=middle, 4+=extra
    double wheelX;    // horizontal wheel delta since latest _MOUSEINPUT event
    double wheelY;    // vertical wheel delta since latest _MOUSEINPUT event
    int32_t screen;   // multiple windows: 0 = main window, >0 = image index of the extra window the event came from
};

static RingBuffer<mouse_event, 65536, true> mouse_event_queue;
// Last event popped by _MOUSEINPUT.
static mouse_event current_gui_state{};
// Latest pushed GUI event — used by mouse_get_int33_status without requiring _MOUSEINPUT.
static mouse_event last_gui_pushed{};

// Dedicated tracker for computing relative mouse movement.
static double g_lastRawMouseX = 0.0;
static double g_lastRawMouseY = 0.0;
static bool g_lastRawMouseValid = false;
static GLUTEnum_MouseCursorMode g_lastRawMouseMode = GLUTEnum_MouseCursorMode::Normal;
static int32_t g_lastRawMouseScreen = 0; // multiple windows: window the last position came from (0 = main window)

// _MOUSEMOVE uses glfwSetCursorPos, which would otherwise be reported as a large mouse movement on the next position callback.
static bool g_mouseWarpPending = false;
static double g_mouseWarpX = 0.0;
static double g_mouseWarpY = 0.0;
// Tracks whether the OS cursor is inside the GLFW client area. Used to ignore stray motion events when the cursor is outside the window.
static bool g_mouseInsideWindow = true;

static int32_t MouseCanonicalToDeviceButtonIndex(int32_t buttonNumber) {
    // _BUTTON mouse numbering: 1=left, 2=right, 3=middle.
    if (buttonNumber == 2)
        return 2; // right -> device index 2
    if (buttonNumber == 3)
        return 1; // middle -> device index 1
    return buttonNumber - 1;
}

void sub__mousehide(int32_t disable) {
#ifndef DEPENDENCY_CONSOLE_ONLY
    OPTIONAL_GLUT();
    if (disable == 2) {
        GLUTEmu_MouseSetCursorMode(GLUTEnum_MouseCursorMode::Disabled);
    } else {
        GLUTEmu_MouseSetCursorMode(GLUTEnum_MouseCursorMode::Hidden);
    }
#else
    (void)disable;
#endif
}

void sub__mouseshow(qbs *qbsStyle, int32_t passed) {
    if (is_error_pending())
        return;

#ifndef DEPENDENCY_CONSOLE_ONLY
    OPTIONAL_GLUT();

    if (passed) {
        static constexpr std::pair<std::string_view, GLUTEmu_MouseStandardCursor> kStyleMap[] = {
            {"DEFAULT", GLUTEmu_MouseStandardCursor::Arrow},
            {"ARROW", GLUTEmu_MouseStandardCursor::Arrow},
            {"LINK", GLUTEmu_MouseStandardCursor::PointingHand},
            {"HELP", GLUTEmu_MouseStandardCursor::PointingHand},
            {"POINTINGHAND", GLUTEmu_MouseStandardCursor::PointingHand},
            {"TEXT", GLUTEmu_MouseStandardCursor::IBeam},
            {"IBEAM", GLUTEmu_MouseStandardCursor::IBeam},
            {"CROSSHAIR", GLUTEmu_MouseStandardCursor::Crosshair},
            {"VERTICAL", GLUTEmu_MouseStandardCursor::ResizeNS},
            {"RESIZENS", GLUTEmu_MouseStandardCursor::ResizeNS},
            {"HORIZONTAL", GLUTEmu_MouseStandardCursor::ResizeEW},
            {"RESIZEEW", GLUTEmu_MouseStandardCursor::ResizeEW},
            {"TOPLEFT_BOTTOMRIGHT", GLUTEmu_MouseStandardCursor::ResizeNWSE},
            {"RESIZENWSE", GLUTEmu_MouseStandardCursor::ResizeNWSE},
            {"TOPRIGHT_BOTTOMLEFT", GLUTEmu_MouseStandardCursor::ResizeNESW},
            {"RESIZENESW", GLUTEmu_MouseStandardCursor::ResizeNESW},
            {"WAIT", GLUTEmu_MouseStandardCursor::NotAllowed},
            {"NOTALLOWED", GLUTEmu_MouseStandardCursor::NotAllowed},
            {"CYCLE", GLUTEmu_MouseStandardCursor::ResizeAll},
            {"MOVE", GLUTEmu_MouseStandardCursor::ResizeAll},
            {"RESIZEALL", GLUTEmu_MouseStandardCursor::ResizeAll},
        };

        const std::string_view style = LibQB::QBS::ToStringView(qbsStyle);

        bool found = false;

        for (const auto &[name, cursor] : kStyleMap) {
            if (LibQB::ASCII::StringEqualsIgnoreCase(style, name)) {
                GLUTEmu_MouseSetStandardCursor(cursor);
                found = true;
                break;
            }
        }

        if (!found) {
            error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
            return;
        }
    }

    GLUTEmu_MouseSetCursorMode(GLUTEnum_MouseCursorMode::Normal);
#else
    (void)qbsStyle;
    (void)passed;
#endif
}

void sub__mousecursor(int32_t imageHandle, int32_t hotspotX, int32_t hotspotY, int32_t passed) {
    if (is_error_pending())
        return;

#ifndef DEPENDENCY_CONSOLE_ONLY
    OPTIONAL_GLUT();

    if (!(passed & 1)) {
        hotspotX = 0;
        hotspotY = 0;
    }

    GLUTEmu_MouseSetCustomCursor(imageHandle, hotspotX, hotspotY);
#else
    (void)imageHandle;
    (void)hotspotX;
    (void)hotspotY;
    (void)passed;
#endif
}

int32_t func__mousehidden() {
#ifndef DEPENDENCY_CONSOLE_ONLY
    OPTIONAL_GLUT(QB_FALSE);
    return QB_BOOL(GLUTEmu_MouseGetCursorMode() == GLUTEnum_MouseCursorMode::Hidden);
#else
    return QB_FALSE;
#endif
}

int32_t func__mousedisabled() {
#ifndef DEPENDENCY_CONSOLE_ONLY
    OPTIONAL_GLUT(QB_FALSE);
    return QB_BOOL(GLUTEmu_MouseGetCursorMode() == GLUTEnum_MouseCursorMode::Disabled);
#else
    return QB_FALSE;
#endif
}

double func__mousemovementx() {
    if (Image_IsSourceConsolePage()) {
        return (double)func__console_mouse_movementx();
    }

    return current_gui_state.movementx;
}

double func__mousemovementy() {
    if (Image_IsSourceConsolePage()) {
        return (double)func__console_mouse_movementy();
    }

    return current_gui_state.movementy;
}

void sub__mousemove(double x, double y) {
    OPTIONAL_GLUT();

    // multi-window: when _DEST is shown in an extra window, the pointer moves into that window
    // (x, y in its image pixels); otherwise into the main window as before
    if (const int32_t mwId = multiwin_dest_window()) {
        if (x < 0.0 || y < 0.0 || x > img[mwId].width - 1.0 || y > img[mwId].height - 1.0) {
            error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
            return;
        }
        g_mouseWarpPending = true; // _MOUSEX/_MOUSEY of that window are image pixels too
        g_mouseWarpX = x;
        g_mouseWarpY = y;
        GLUTEmu_MultiMouseMove(mwId, x, y);
        return;
    }

    int32_t sx, sy;
    double x2, y2;
    auto textMode = display_page->text;
    if (textMode) {
        int32_t pixelX, pixelY;
        sx = fontwidth[display_page->font] * display_page->width;
        sy = fontheight[display_page->font] * display_page->height;
        if (x < 0.5)
            goto error;
        if (y < 0.5)
            goto error;
        if (x > ((double)display_page->width) + 0.5)
            goto error;
        if (y > ((double)display_page->height) + 0.5)
            goto error;
        x -= 0.5;
        y -= 0.5;
        x = x * (double)fontwidth[display_page->font];
        y = y * (double)fontheight[display_page->font];
        pixelX = qbr_double_to_long(x);
        pixelY = qbr_double_to_long(y);
        if (pixelX < 0)
            pixelX = 0;
        if (pixelY < 0)
            pixelY = 0;
        if (pixelX > sx - 1)
            pixelX = sx - 1;
        if (pixelY > sy - 1)
            pixelY = sy - 1;
        x2 = pixelX;
        y2 = pixelY;
    } else {
        sx = display_page->width;
        sy = display_page->height;
        if (x < 0.0 || y < 0.0 || x > sx - 1.0 || y > sy - 1.0) {
            goto error;
        }

        x2 = x;
        y2 = y;
    }

    if (GLUTEmu_MouseGetCursorMode() == GLUTEnum_MouseCursorMode::Disabled) {
        // In disabled mode there is no visible cursor.
        GLUTEmu_MouseMove(x2, y2);

        g_mouseWarpPending = true;
        g_mouseWarpX = x2;
        g_mouseWarpY = y2;

        return;
    }

    // adjust for fullscreen position as necessary:
    if (textMode) {
        x2 = static_cast<int32_t>(static_cast<float>(x2) * environment_2d__screen_x_scale);
        y2 = static_cast<int32_t>(static_cast<float>(y2) * environment_2d__screen_y_scale);
    } else {
        x2 *= static_cast<double>(environment_2d__screen_x_scale);
        y2 *= static_cast<double>(environment_2d__screen_y_scale);
    }
    x2 += environment_2d__screen_x1;
    y2 += environment_2d__screen_y1;

    GLUTEmu_MultiMouseMove(0, x2, y2); // = GLUTEmu_MouseMove(), also while another program window has the focus

    // Remember the warp destination so the resulting position callback is not reported as mouse movement.
    g_mouseWarpPending = true;
    g_mouseWarpX = x2;
    g_mouseWarpY = y2;

    return;

error:
    error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
}

double func__mousex() {
    if (Image_IsSourceConsolePage()) {
        return func__console_mouse_x();
    }

    if (current_gui_state.screen > 0) { // event from an extra window: already in that image's pixel coordinates
        int32_t p = (int32_t)std::floor(current_gui_state.x);
        int32_t lim = (current_gui_state.screen < nextimg && img[current_gui_state.screen].valid) ? img[current_gui_state.screen].width : 1;
        return p < 0 ? 0 : (p >= lim ? lim - 1 : p);
    }

    if (display_page->text) {
        int32_t pixelX = (int32_t)current_gui_state.x;

        // Text-mode mouse coordinates are character cells, so preserve their pixel rounding.
        pixelX -= environment_2d__screen_x1;
        pixelX = qbr_double_to_long((((double)pixelX + 0.5) / environment_2d__screen_x_scale) - 0.5);
        if (pixelX < 0)
            pixelX = 0;
        if (pixelX >= environment_2d__screen_width)
            pixelX = environment_2d__screen_width - 1;

        // restrict range to the current display page's range to avoid causing errors
        int32_t x2 = display_page->width * fontwidth[display_page->font];
        if (pixelX >= x2)
            pixelX = x2 - 1;

        double f = pixelX;
        x2 = fontwidth[display_page->font];
        f = f / (double)x2 + 0.5;
        x2 = qbr_double_to_long(f);
        if (x2 > pixelX)
            f -= 0.001;
        if (x2 < pixelX)
            f += 0.001;
        return std::floor(f + 0.5);
    }

    double x = (((current_gui_state.x - environment_2d__screen_x1) + 0.5) / environment_2d__screen_x_scale) - 0.5;
    x = std::clamp(x, 0.0, static_cast<double>(environment_2d__screen_width - 1));
    x = std::min(x, static_cast<double>(display_page->width - 1));
    return x;
}

double func__mousey() {
    if (Image_IsSourceConsolePage()) {
        return func__console_mouse_y();
    }

    if (current_gui_state.screen > 0) { // event from an extra window: already in that image's pixel coordinates
        int32_t p = (int32_t)std::floor(current_gui_state.y);
        int32_t lim = (current_gui_state.screen < nextimg && img[current_gui_state.screen].valid) ? img[current_gui_state.screen].height : 1;
        return p < 0 ? 0 : (p >= lim ? lim - 1 : p);
    }

    if (display_page->text) {
        int32_t pixelY = (int32_t)current_gui_state.y;

        // Text-mode mouse coordinates are character cells, so preserve their pixel rounding.
        pixelY -= environment_2d__screen_y1;
        pixelY = qbr_double_to_long((((double)pixelY + 0.5) / environment_2d__screen_y_scale) - 0.5);
        if (pixelY < 0)
            pixelY = 0;
        if (pixelY >= environment_2d__screen_height)
            pixelY = environment_2d__screen_height - 1;

        // restrict range to the current display page's range to avoid causing errors
        int32_t y2 = display_page->height * fontheight[display_page->font];
        if (pixelY >= y2)
            pixelY = y2 - 1;

        double f = pixelY;
        y2 = fontheight[display_page->font];
        f = f / (double)y2 + 0.5;
        y2 = qbr_double_to_long(f);
        if (y2 > pixelY)
            f -= 0.001;
        if (y2 < pixelY)
            f += 0.001;
        return std::floor(f + 0.5);
    }

    double y = (((current_gui_state.y - environment_2d__screen_y1) + 0.5) / environment_2d__screen_y_scale) - 0.5;
    y = std::clamp(y, 0.0, static_cast<double>(environment_2d__screen_height - 1));
    y = std::min(y, static_cast<double>(display_page->height - 1));
    return y;
}

int32_t func__mouseinput() {
    mouse_event evt;
    if (mouse_event_queue.Pop(evt)) {
        current_gui_state = evt;
        return QB_TRUE;
    }

    return QB_FALSE;
}

// Multiple windows: handle of the window that produced the event read by the latest _MOUSEINPUT
// (_DISPLAY for the main window, the extra window's handle otherwise)
int32_t func__mouseeventscreen() {
    if (current_gui_state.screen > 0)
        return -current_gui_state.screen;
    return func__display();
}

int32_t func__mousebutton(int32_t i) {
    if (i < 1 || i > Mouse_MaxSupportedButtons) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return 0;
    }

    if (Image_IsSourceConsolePage()) {
        // Windows console button state is in the low bits of g_consoleMouseButtons.
        // It can report up to 5 buttons; buttons beyond that simply read as 0.
        return (func__console_mouse_buttons() & (1u << (i - 1))) ? -1 : 0;
    }

    // 1=left, 2=right, 3=middle, 4+=extra.
    // bit 0=left, bit 1=right, bit 2=middle, bit 3+=extra — no swap needed.
    return (current_gui_state.buttons & (1u << (i - 1))) ? -1 : 0;
}

double func__mousewheel(int32_t axis, int32_t passed) {
    if (Image_IsSourceConsolePage()) {
        if (func__console_mouse_buttons() < -0x100)
            return -1;
        if (func__console_mouse_buttons() > 0x100)
            return 1;
        return 0;
    }

    // With no argument (or axis==0): return Y delta. With any non-zero axis: return X delta.
    if (passed && axis != 0) {
        return current_gui_state.wheelX;
    }

    return current_gui_state.wheelY;
}

void mouse_get_int33_status(uint16_t *buttons, double *x, double *y) {
    if (Image_IsSourceConsolePage()) {
        // bit 0=left, bit 1=right, bit 2=middle.
        *buttons = (uint16_t)(func__console_mouse_buttons() & 7);
        *x = func__console_mouse_x();
        *y = func__console_mouse_y();
        return;
    }

    // Use the latest pushed GUI event so callers don't need _MOUSEINPUT first.
    // bit 0=left, bit 1=right, bit 2=middle.
    *buttons = (uint16_t)(last_gui_pushed.buttons & 7);

    // Temporarily install the latest push as the "current" event so that
    // func__mousex/y apply the correct coordinate transform.
    const mouse_event savedState = current_gui_state;
    current_gui_state = last_gui_pushed;
    *x = func__mousex();
    *y = func__mousey();
    current_gui_state = savedState;
}

void Mouse_QueueButtonUpEvent(int button, double x, double y) {
    mouse_event event{};
    event.screen = GLUTEmu_MultiEventWindow();
    event.x = x;
    event.y = y;
    event.buttons = last_gui_pushed.buttons;
    if (event.buttons & (1u << (button - 1)))
        event.buttons ^= (1u << (button - 1));
    mouse_event_queue.Push(event);
    last_gui_pushed = event;

    if (device_last && button >= 1 && button <= Mouse_MaxSupportedButtons) {
        device_struct *d = &devices[2];
        if (button <= d->lastbutton) {
            const int32_t deviceIdx = MouseCanonicalToDeviceButtonIndex(button);
            int32_t eventIndex = createDeviceEvent(d);
            setDeviceEventButtonValue(d, eventIndex, deviceIdx, 0);
            commitDeviceEvent(d);
        }
    }
}

void Mouse_QueueButtonDownEvent(int button, double x, double y) {
    mouse_event event{};
    event.screen = GLUTEmu_MultiEventWindow();
    event.x = x;
    event.y = y;
    event.buttons = last_gui_pushed.buttons;
    event.buttons |= (1u << (button - 1));
    mouse_event_queue.Push(event);
    last_gui_pushed = event;

    if (device_last && button >= 1 && button <= Mouse_MaxSupportedButtons) {
        device_struct *d = &devices[2];
        if (button <= d->lastbutton) {
            const int32_t deviceIdx = MouseCanonicalToDeviceButtonIndex(button);
            int32_t eventIndex = createDeviceEvent(d);
            setDeviceEventButtonValue(d, eventIndex, deviceIdx, 1);
            commitDeviceEvent(d);
        }
    }
}

void Mouse_QueuePositionEvent(double x, double y, GLUTEnum_MouseCursorMode mode) {
    const double currentPixelX = (mode == GLUTEnum_MouseCursorMode::Disabled) ? x * (double)environment_2d__screen_x_scale : x;
    const double currentPixelY = (mode == GLUTEnum_MouseCursorMode::Disabled) ? y * (double)environment_2d__screen_y_scale : y;

    if (g_mouseWarpPending) {
        if (mode == GLUTEnum_MouseCursorMode::Disabled) {
            g_lastRawMouseValid = false;
            g_mouseWarpPending = false;
        } else if (std::abs(currentPixelX - g_mouseWarpX) < 2.0 && std::abs(currentPixelY - g_mouseWarpY) < 2.0) {
            g_lastRawMouseX = currentPixelX;
            g_lastRawMouseY = currentPixelY;
            g_lastRawMouseValid = true;
            g_lastRawMouseMode = mode;
            g_mouseWarpPending = false;
        } else {
            g_mouseWarpPending = false;
        }
    }

    if (mode != g_lastRawMouseMode) {
        g_lastRawMouseValid = false;
        g_lastRawMouseMode = mode;
    }

    // Multiple windows: each window has its own coordinate system, so the first position
    // from another window starts a new movement sequence instead of reporting a jump.
    const int32_t eventScreen = GLUTEmu_MultiEventWindow();
    if (eventScreen != g_lastRawMouseScreen) {
        g_lastRawMouseValid = false;
        g_lastRawMouseScreen = eventScreen;
    }

    double movementx = 0.0;
    double movementy = 0.0;
    if (g_lastRawMouseValid) {
        movementx = currentPixelX - g_lastRawMouseX;
        movementy = currentPixelY - g_lastRawMouseY;
    } else {
        g_lastRawMouseValid = true;
    }
    g_lastRawMouseX = currentPixelX;
    g_lastRawMouseY = currentPixelY;

    mouse_event event{};
    event.screen = eventScreen;
    if (mode == GLUTEnum_MouseCursorMode::Disabled) {
        event.x = 0.0;
        event.y = 0.0;
    } else {
        event.x = x;
        event.y = y;
    }
    event.movementx = movementx;
    event.movementy = movementy;
    event.buttons = last_gui_pushed.buttons;
    mouse_event_queue.Push(event);
    last_gui_pushed = event;

    // Push a second event to clear movement values, matching the old behavior.
    mouse_event reset{};
    reset.screen = event.screen;
    reset.x = event.x;
    reset.y = event.y;
    reset.buttons = event.buttons;
    mouse_event_queue.Push(reset);
    last_gui_pushed = reset;

    if (device_last) {
        device_struct *d = &devices[2]; // mouse

        // Report cursor position on axes, and relative movement on wheels only when disabled.
        int32_t eventIndex = createDeviceEvent(d);
        if (mode != GLUTEnum_MouseCursorMode::Disabled) {
            double fx = x;
            fx -= x_offset;
            int32_t z = x_monitor - x_offset * 2;
            if (fx < 0)
                fx = 0;
            if (fx >= z)
                fx = z - 1;
            fx = fx / (double)(z - 1); // 0 to 1
            fx *= 2.0;                 // 0 to 2
            fx -= 1.0;                 // -1 to 1

            double fy = y;
            fy -= y_offset;
            z = y_monitor - y_offset * 2;
            if (fy < 0)
                fy = 0;
            if (fy >= z)
                fy = z - 1;
            fy = fy / (double)(z - 1); // 0 to 1
            fy *= 2.0;                 // 0 to 2
            fy -= 1.0;                 // -1 to 1

            setDeviceEventAxisValue(d, eventIndex, 0, fx);
            setDeviceEventAxisValue(d, eventIndex, 1, fy);
        } else {
            setDeviceEventWheelValue(d, eventIndex, 0, movementx);
            setDeviceEventWheelValue(d, eventIndex, 1, movementy);
        }
        commitDeviceEvent(d);

        if (mode == GLUTEnum_MouseCursorMode::Disabled) {
            // Reset event: keep the movement event visible once, then clear its wheels.
            eventIndex = createDeviceEvent(d);
            setDeviceEventWheelValue(d, eventIndex, 0, 0.0);
            setDeviceEventWheelValue(d, eventIndex, 1, 0.0);
            commitDeviceEvent(d);
        }
    }
}

void Mouse_QueueScrollEvent(double x, double y, double xOffset, double yOffset) {
    // GLFW convention: positive yOffset = scroll up, positive xOffset = scroll right.
    // QB64 convention for _MOUSEWHEEL: negative = up, positive = down.
    // negate Y so that scrolling up gives a negative value as expected.
    mouse_event event{};
    event.screen = GLUTEmu_MultiEventWindow();
    event.x = x;
    event.y = y;
    event.buttons = last_gui_pushed.buttons;
    event.wheelX = xOffset;
    event.wheelY = -yOffset;
    mouse_event_queue.Push(event);
    last_gui_pushed = event;

    // Reset wheel so _MOUSEWHEEL returns 0 on the following _MOUSEINPUT call.
    mouse_event reset{};
    reset.screen = event.screen;
    reset.x = x;
    reset.y = y;
    reset.buttons = last_gui_pushed.buttons;
    mouse_event_queue.Push(reset);
    last_gui_pushed = reset;

    if (device_last) {
        device_struct *d = &devices[2];
        int32_t eventIndex = createDeviceEvent(d);
        setDeviceEventWheelValue(d, eventIndex, 2, -yOffset); // _WHEEL(3) = Y
        setDeviceEventWheelValue(d, eventIndex, 3, xOffset);  // _WHEEL(4) = X
        commitDeviceEvent(d);
        eventIndex = createDeviceEvent(d);
        setDeviceEventWheelValue(d, eventIndex, 2, 0.0f);
        setDeviceEventWheelValue(d, eventIndex, 3, 0.0f);
        commitDeviceEvent(d);
    }
}

void GLUT_MOUSE_BUTTON_FUNC(double x, double y, GLUTEmu_MouseButton button, GLUTEmu_ButtonAction action) {
    Mouse_Button mouseButton;
    switch (button) {
    case GLUTEmu_MouseButton::Left:
        mouseButton = Mouse_Button::Left;
        break;
    case GLUTEmu_MouseButton::Right:
        mouseButton = Mouse_Button::Right;
        break;
    case GLUTEmu_MouseButton::Middle:
        mouseButton = Mouse_Button::Middle;
        break;
    case GLUTEmu_MouseButton::Four:
        mouseButton = Mouse_Button::Four;
        break;
    case GLUTEmu_MouseButton::Five:
        mouseButton = Mouse_Button::Five;
        break;
    case GLUTEmu_MouseButton::Six:
        mouseButton = Mouse_Button::Six;
        break;
    case GLUTEmu_MouseButton::Seven:
        mouseButton = Mouse_Button::Seven;
        break;
    case GLUTEmu_MouseButton::Eight:
        mouseButton = Mouse_Button::Eight;
        break;
    default:
        mouseButton = Mouse_Button::None;
    }

    if (mouseButton == Mouse_Button::None)
        return;

    switch (action) {
    case GLUTEmu_ButtonAction::Pressed:
    case GLUTEmu_ButtonAction::Repeated:
        Mouse_QueueButtonDownEvent(static_cast<int>(mouseButton), x, y);
        break;

    case GLUTEmu_ButtonAction::Released:
        Mouse_QueueButtonUpEvent(static_cast<int>(mouseButton), x, y);
        break;
    }
}

void GLUT_MOUSE_SCROLL_FUNC(double x, double y, double xOffset, double yOffset) {
    Mouse_QueueScrollEvent(x, y, xOffset, yOffset);
}

void GLUT_MOUSE_POSITION_FUNC(double x, double y, GLUTEnum_MouseCursorMode mode) {
    if (g_mouseInsideWindow || mode == GLUTEnum_MouseCursorMode::Disabled || GLUTEmu_MultiEventWindow() != 0) {
        Mouse_QueuePositionEvent(x, y, mode);
    }
}

void GLUT_MOUSE_NOTIFY_FUNC([[maybe_unused]] double x, [[maybe_unused]] double y, bool entered) {
    g_mouseInsideWindow = entered;
}

void GLUT_MOUSE_FOCUS_FUNC(bool focused) {
    if (focused) {
        // Reset the raw-mouse delta baseline after a focus change to avoid a
        // jump when the cursor/warp state may have changed while unfocused.
        g_lastRawMouseValid = false;
        return;
    }

    // The window lost focus. Release any mouse buttons that are still held so
    // they don't stick when the user Alt-Tabs away or clicks in another window.
    const double x = last_gui_pushed.x;
    const double y = last_gui_pushed.y;
    const uint32_t heldButtons = last_gui_pushed.buttons;
    for (int i = 0; i < Mouse_MaxSupportedButtons; ++i) {
        if (heldButtons & (1u << i))
            Mouse_QueueButtonUpEvent(i + 1, x, y);
    }

    g_lastRawMouseValid = false;
}
