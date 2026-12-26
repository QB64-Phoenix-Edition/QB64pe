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
#include <map>
#include <memory>
#include <mutex>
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
// x/y are raw window pixel coordinates (main window) or image pixel coordinates (extra windows).
struct mouse_event {
    double x;
    double y;
    double movementx; // relative movement delta (for raw / disabled mouse mode)
    double movementy; // relative movement delta (for raw / disabled mouse mode)
    uint32_t buttons; // button N uses bit (N - 1): 1=left, 2=right, 3=middle, 4+=extra
    double wheelX;    // horizontal wheel delta since latest _MOUSEINPUT event
    double wheelY;    // vertical wheel delta since latest _MOUSEINPUT event
};

// The mouse state of one window. Multiple windows: every window has its own queue (_MOUSEINPUT(handle&)) and
// its own last event; a program with one window uses only the main window's. Events stay with the window
// where a button press started (the desktop keeps sending a drag to that window).
struct MouseState {
    std::unique_ptr<RingBuffer<mouse_event, 65536, true>> mainQueue; // main window
    std::unique_ptr<RingBuffer<mouse_event, 16384, true>> extraQueue; // extra windows
    mouse_event current{};    // last event popped by _MOUSEINPUT
    mouse_event lastPushed{}; // latest pushed GUI event (mouse_get_int33_status, button state of new events)
    // relative movement tracker
    double lastRawX = 0.0;
    double lastRawY = 0.0;
    bool lastRawValid = false;
    GLUTEnum_MouseCursorMode lastRawMode = GLUTEnum_MouseCursorMode::Normal;
    // _MOUSEMOVE uses glfwSetCursorPos, which would otherwise be reported as a large mouse movement on the next position callback.
    bool warpPending = false;
    double warpX = 0.0;
    double warpY = 0.0;

    explicit MouseState(bool isMain) {
        if (isMain)
            mainQueue = std::make_unique<RingBuffer<mouse_event, 65536, true>>();
        else
            extraQueue = std::make_unique<RingBuffer<mouse_event, 16384, true>>();
    }

    void Push(const mouse_event &e) {
        if (mainQueue)
            mainQueue->Push(e);
        else
            extraQueue->Push(e);
        lastPushed = e;
    }

    bool Pop(mouse_event &e) {
        return mainQueue ? mainQueue->Pop(e) : extraQueue->Pop(e);
    }
};

static MouseState ms_main(true);
static std::map<int32_t, std::unique_ptr<MouseState>> ms_screens; // extra windows (glut-emu window id > 0)
static std::mutex ms_mutex;                                       // guards ms_screens

static MouseState *mouse_state_of(int32_t id) {
    if (id <= 0)
        return &ms_main;
    std::lock_guard<std::mutex> lock(ms_mutex);
    auto &st = ms_screens[id];
    if (!st)
        st = std::make_unique<MouseState>(false);
    return st.get();
}

// The window a mouse keyword reads: the main window without a handle, else the screen handle's window
// (error 258 and nullptr for a closed screen or a number that is not a screen handle)
static MouseState *mouse_state_for(int32_t handle, int32_t passed, int32_t *idOut = nullptr) {
    int32_t id = passed ? multiwin_check_screen(handle) : 0;
    if (idOut)
        *idOut = id;
    if (id < 0)
        return nullptr;
    return mouse_state_of(id);
}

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

// _MOUSEHIDE [_DISABLE][, screenHandle&]: the pointer settings belong to each window
void sub__mousehide(int32_t disable, int32_t handle, int32_t passed) {
#ifndef DEPENDENCY_CONSOLE_ONLY
    if (is_error_pending())
        return;
    int32_t id = (passed & 1) ? multiwin_check_screen(handle) : 0;
    if (id < 0)
        return;
    OPTIONAL_GLUT();
    const auto mode = disable == 2 ? GLUTEnum_MouseCursorMode::Disabled : GLUTEnum_MouseCursorMode::Hidden;
    if (id > 0)
        GLUTEmu_MultiSetCursorMode(id, mode);
    else
        GLUTEmu_MouseSetCursorMode(mode);
#else
    (void)disable;
    if ((passed & 1) && multiwin_check_screen(handle) < 0)
        return;
#endif
}

void sub__mouseshow(qbs *qbsStyle, int32_t handle, int32_t passed) {
    if (is_error_pending())
        return;

#ifndef DEPENDENCY_CONSOLE_ONLY
    int32_t id = (passed & 2) ? multiwin_check_screen(handle) : 0;
    if (id < 0)
        return;
    OPTIONAL_GLUT();

    if (passed & 1) {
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
                if (id > 0)
                    GLUTEmu_MultiSetStandardCursor(id, cursor);
                else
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

    if (id > 0)
        GLUTEmu_MultiSetCursorMode(id, GLUTEnum_MouseCursorMode::Normal);
    else
        GLUTEmu_MouseSetCursorMode(GLUTEnum_MouseCursorMode::Normal);
#else
    (void)qbsStyle;
    if ((passed & 2) && multiwin_check_screen(handle) < 0)
        return;
#endif
}

void sub__mousecursor(int32_t imageHandle, int32_t hotspotX, int32_t hotspotY, int32_t handle, int32_t passed) {
    if (is_error_pending())
        return;

#ifndef DEPENDENCY_CONSOLE_ONLY
    int32_t id = (passed & 2) ? multiwin_check_screen(handle) : 0;
    if (id < 0)
        return;
    OPTIONAL_GLUT();

    if (!(passed & 1)) {
        hotspotX = 0;
        hotspotY = 0;
    }

    if (id > 0)
        GLUTEmu_MultiSetCustomCursor(id, imageHandle, hotspotX, hotspotY);
    else
        GLUTEmu_MouseSetCustomCursor(imageHandle, hotspotX, hotspotY);
#else
    (void)imageHandle;
    (void)hotspotX;
    (void)hotspotY;
    if ((passed & 2) && multiwin_check_screen(handle) < 0)
        return;
#endif
}

static GLUTEnum_MouseCursorMode mouse_cursor_mode_of(int32_t handle, int32_t passed, bool *ok) {
    int32_t id = passed ? multiwin_check_screen(handle) : 0;
    *ok = id >= 0;
    if (id < 0)
        return GLUTEnum_MouseCursorMode::Normal;
#ifndef DEPENDENCY_CONSOLE_ONLY
    if (!libqb_is_glut_up())
        return GLUTEnum_MouseCursorMode::Normal;
    return id > 0 ? GLUTEmu_MultiGetCursorMode(id) : GLUTEmu_MouseGetCursorMode();
#else
    return GLUTEnum_MouseCursorMode::Normal;
#endif
}

int32_t func__mousehidden(int32_t handle, int32_t passed) {
    bool ok;
    auto mode = mouse_cursor_mode_of(handle, passed, &ok);
    return QB_BOOL(ok && mode == GLUTEnum_MouseCursorMode::Hidden);
}

int32_t func__mousedisabled(int32_t handle, int32_t passed) {
    bool ok;
    auto mode = mouse_cursor_mode_of(handle, passed, &ok);
    return QB_BOOL(ok && mode == GLUTEnum_MouseCursorMode::Disabled);
}

double func__mousemovementx(int32_t handle, int32_t passed) {
    if (!passed && Image_IsSourceConsolePage()) {
        return (double)func__console_mouse_movementx();
    }
    auto *st = mouse_state_for(handle, passed);
    return st ? st->current.movementx : 0;
}

double func__mousemovementy(int32_t handle, int32_t passed) {
    if (!passed && Image_IsSourceConsolePage()) {
        return (double)func__console_mouse_movementy();
    }
    auto *st = mouse_state_for(handle, passed);
    return st ? st->current.movementy : 0;
}

// _MOUSEMOVE x, y[, screenHandle&]: without a handle the main window; with one, x, y are that window's image pixels
void sub__mousemove(double x, double y, int32_t handle, int32_t passed) {
    if (is_error_pending())
        return;
    int32_t mwId = passed ? multiwin_check_screen(handle) : 0;
    if (mwId < 0)
        return;
    OPTIONAL_GLUT();

    if (mwId > 0) {
        const int32_t si = multiwin_screen_image_index(mwId);
        if (!si || x < 0.0 || y < 0.0 || x > img[si].width - 1.0 || y > img[si].height - 1.0) {
            error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
            return;
        }
        auto *st = mouse_state_of(mwId);
        st->warpPending = true; // _MOUSEX/_MOUSEY of that window are image pixels too
        st->warpX = x;
        st->warpY = y;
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

        ms_main.warpPending = true;
        ms_main.warpX = x2;
        ms_main.warpY = y2;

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
    ms_main.warpPending = true;
    ms_main.warpX = x2;
    ms_main.warpY = y2;

    return;

error:
    error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
}

// an extra window's coordinate: its events are already in image pixels
static double mouse_extra_coord(double v, int32_t id, bool isX) {
    int32_t p = (int32_t)std::floor(v);
    int32_t si = multiwin_screen_image_index(id);
    int32_t lim = si ? (isX ? img[si].width : img[si].height) : 1;
    return p < 0 ? 0 : (p >= lim ? lim - 1 : p);
}

static double mouse_main_x(const mouse_event &ev) {
    if (display_page->text) {
        int32_t pixelX = (int32_t)ev.x;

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

    double x = (((ev.x - environment_2d__screen_x1) + 0.5) / environment_2d__screen_x_scale) - 0.5;
    x = std::clamp(x, 0.0, static_cast<double>(environment_2d__screen_width - 1));
    x = std::min(x, static_cast<double>(display_page->width - 1));
    return x;
}

static double mouse_main_y(const mouse_event &ev) {
    if (display_page->text) {
        int32_t pixelY = (int32_t)ev.y;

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

    double y = (((ev.y - environment_2d__screen_y1) + 0.5) / environment_2d__screen_y_scale) - 0.5;
    y = std::clamp(y, 0.0, static_cast<double>(environment_2d__screen_height - 1));
    y = std::min(y, static_cast<double>(display_page->height - 1));
    return y;
}

double func__mousex(int32_t handle, int32_t passed) {
    if (!passed && Image_IsSourceConsolePage()) {
        return func__console_mouse_x();
    }
    int32_t id;
    auto *st = mouse_state_for(handle, passed, &id);
    if (!st)
        return 0;
    if (id > 0)
        return mouse_extra_coord(st->current.x, id, true);
    return mouse_main_x(st->current);
}

double func__mousey(int32_t handle, int32_t passed) {
    if (!passed && Image_IsSourceConsolePage()) {
        return func__console_mouse_y();
    }
    int32_t id;
    auto *st = mouse_state_for(handle, passed, &id);
    if (!st)
        return 0;
    if (id > 0)
        return mouse_extra_coord(st->current.y, id, false);
    return mouse_main_y(st->current);
}

// _MOUSEINPUT[(screenHandle&)]: the next event of the main window (no handle) or of that window
int32_t func__mouseinput(int32_t handle, int32_t passed) {
    auto *st = mouse_state_for(handle, passed);
    if (!st)
        return QB_FALSE;
    mouse_event evt;
    if (st->Pop(evt)) {
        st->current = evt;
        return QB_TRUE;
    }

    return QB_FALSE;
}

int32_t func__mousebutton(int32_t i, int32_t handle, int32_t passed) {
    if (i < 1 || i > Mouse_MaxSupportedButtons) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return 0;
    }

    if (!passed && Image_IsSourceConsolePage()) {
        // Windows console button state is in the low bits of g_consoleMouseButtons.
        // It can report up to 5 buttons; buttons beyond that simply read as 0.
        return (func__console_mouse_buttons() & (1u << (i - 1))) ? -1 : 0;
    }

    auto *st = mouse_state_for(handle, passed);
    if (!st)
        return 0;
    // 1=left, 2=right, 3=middle, 4+=extra.
    // bit 0=left, bit 1=right, bit 2=middle, bit 3+=extra — no swap needed.
    return (st->current.buttons & (1u << (i - 1))) ? -1 : 0;
}

// _MOUSEWHEEL[([axis][, screenHandle&])]
double func__mousewheel(int32_t axis, int32_t handle, int32_t passed) {
    if (!(passed & 2) && Image_IsSourceConsolePage()) {
        if (func__console_mouse_buttons() < -0x100)
            return -1;
        if (func__console_mouse_buttons() > 0x100)
            return 1;
        return 0;
    }

    auto *st = mouse_state_for(handle, passed & 2);
    if (!st)
        return 0;
    // With no argument (or axis==0): return Y delta. With any non-zero axis: return X delta.
    if ((passed & 1) && axis != 0) {
        return st->current.wheelX;
    }

    return st->current.wheelY;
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
    *buttons = (uint16_t)(ms_main.lastPushed.buttons & 7);
    *x = mouse_main_x(ms_main.lastPushed);
    *y = mouse_main_y(ms_main.lastPushed);
}

static void mouse_queue_button_up(MouseState *st, int button, double x, double y) {
    mouse_event event{};
    event.x = x;
    event.y = y;
    event.buttons = st->lastPushed.buttons;
    if (event.buttons & (1u << (button - 1)))
        event.buttons ^= (1u << (button - 1));
    st->Push(event);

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

void Mouse_QueueButtonUpEvent(int button, double x, double y) {
    mouse_queue_button_up(mouse_state_of(GLUTEmu_MultiEventWindow()), button, x, y);
}

void Mouse_QueueButtonDownEvent(int button, double x, double y) {
    auto *st = mouse_state_of(GLUTEmu_MultiEventWindow());
    mouse_event event{};
    event.x = x;
    event.y = y;
    event.buttons = st->lastPushed.buttons;
    event.buttons |= (1u << (button - 1));
    st->Push(event);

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
    const int32_t eventScreen = GLUTEmu_MultiEventWindow();
    auto *st = mouse_state_of(eventScreen);
    // the main window's disabled (raw) pointer is in unscaled units; extra windows report their own units
    const bool scaleRaw = mode == GLUTEnum_MouseCursorMode::Disabled && eventScreen == 0;
    const double currentPixelX = scaleRaw ? x * (double)environment_2d__screen_x_scale : x;
    const double currentPixelY = scaleRaw ? y * (double)environment_2d__screen_y_scale : y;

    if (st->warpPending) {
        if (mode == GLUTEnum_MouseCursorMode::Disabled) {
            st->lastRawValid = false;
            st->warpPending = false;
        } else if (std::abs(currentPixelX - st->warpX) < 2.0 && std::abs(currentPixelY - st->warpY) < 2.0) {
            st->lastRawX = currentPixelX;
            st->lastRawY = currentPixelY;
            st->lastRawValid = true;
            st->lastRawMode = mode;
            st->warpPending = false;
        } else {
            st->warpPending = false;
        }
    }

    if (mode != st->lastRawMode) {
        st->lastRawValid = false;
        st->lastRawMode = mode;
    }

    double movementx = 0.0;
    double movementy = 0.0;
    if (st->lastRawValid) {
        movementx = currentPixelX - st->lastRawX;
        movementy = currentPixelY - st->lastRawY;
    } else {
        st->lastRawValid = true;
    }
    st->lastRawX = currentPixelX;
    st->lastRawY = currentPixelY;

    mouse_event event{};
    if (mode == GLUTEnum_MouseCursorMode::Disabled) {
        event.x = 0.0;
        event.y = 0.0;
    } else {
        event.x = x;
        event.y = y;
    }
    event.movementx = movementx;
    event.movementy = movementy;
    event.buttons = st->lastPushed.buttons;
    st->Push(event);

    // Push a second event to clear movement values, matching the old behavior.
    mouse_event reset{};
    reset.x = event.x;
    reset.y = event.y;
    reset.buttons = event.buttons;
    st->Push(reset);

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
    auto *st = mouse_state_of(GLUTEmu_MultiEventWindow());
    mouse_event event{};
    event.x = x;
    event.y = y;
    event.buttons = st->lastPushed.buttons;
    event.wheelX = xOffset;
    event.wheelY = -yOffset;
    st->Push(event);

    // Reset wheel so _MOUSEWHEEL returns 0 on the following _MOUSEINPUT call.
    mouse_event reset{};
    reset.x = x;
    reset.y = y;
    reset.buttons = st->lastPushed.buttons;
    st->Push(reset);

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

// releases the buttons still held in a window, as after a focus loss
static void mouse_release_buttons(MouseState *st) {
    const double x = st->lastPushed.x;
    const double y = st->lastPushed.y;
    const uint32_t heldButtons = st->lastPushed.buttons;
    for (int i = 0; i < Mouse_MaxSupportedButtons; ++i) {
        if (heldButtons & (1u << i))
            mouse_queue_button_up(st, i + 1, x, y);
    }
    st->lastRawValid = false;
}

void GLUT_MOUSE_FOCUS_FUNC(bool focused) {
    if (focused) {
        // Reset the raw-mouse delta baseline after a focus change to avoid a
        // jump when the cursor/warp state may have changed while unfocused.
        ms_main.lastRawValid = false;
        return;
    }

    // The window lost focus. Release any mouse buttons that are still held so
    // they don't stick when the user Alt-Tabs away or clicks in another window.
    mouse_release_buttons(&ms_main);
}

// Multiple windows: extra window id got or lost the focus (main thread)
void mouse_screen_focus(int32_t id, bool focused) {
    auto *st = mouse_state_of(id);
    if (focused)
        st->lastRawValid = false;
    else
        mouse_release_buttons(st);
}

// extra window id was closed: its events are dropped
void mouse_forget_screen(int32_t id) {
    if (id <= 0)
        return;
    std::lock_guard<std::mutex> lock(ms_mutex);
    ms_screens.erase(id);
}
