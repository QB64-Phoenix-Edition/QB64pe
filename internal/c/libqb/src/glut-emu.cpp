//--------------------------------------------------------------------------------------------------------
// QB64-PE GLUT-like emulation layer
// This abstracts the underlying windowing library and provides a GLUT-like API for QB64-PE
//--------------------------------------------------------------------------------------------------------

#include "libqb-common.h"

#include "completion.h"
#include "graphics.h"
#include "logging.h"
#include "mutex.h"

#include "glut-emu.h"
#include "keyboard.h"
#include "mouse.h"
#if defined(QB64_WINDOWS)
#    define GLFW_EXPOSE_NATIVE_WIN32
#    define GLFW_EXPOSE_NATIVE_WGL
#elif defined(QB64_MACOSX)
#    include <CoreGraphics/CoreGraphics.h> // multi-window: CGWarpMouseCursorPosition (_MOUSEMOVE)
#    define GLFW_EXPOSE_NATIVE_COCOA
#    define GLFW_EXPOSE_NATIVE_NSGL
#elif defined(QB64_LINUX)
#    include <X11/XKBlib.h>
#    include <X11/Xatom.h>
#    define GLFW_EXPOSE_NATIVE_X11
#    define GLFW_EXPOSE_NATIVE_GLX
#endif
#include <GLFW/glfw3native.h>

#if defined(QB64_WINDOWS)
#    include "win-wgl-surface.h"
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <deque>
#include <map>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>
#include <string>
#include <thread>
#include <tuple>
#include <type_traits>
#include <vector>

#if defined(QB64_LINUX)
// Implemented in window-gui.cpp; only called by the owner thread.
bool qb64_x11_manual_resize_enabled();
void qb64_apply_deferred_frame_resize();
bool qb64_x11_center_frame_ready(int width, int height);
#endif

#if defined(QB64_WINDOWS)
// Owner-thread query implemented in window-gui.cpp.
bool qb64_win_center_frame_ready(int width, int height);
#endif

#if defined(QB64_MACOSX)
// Owner-thread query implemented in window-gui.cpp.
bool qb64_mac_center_frame_ready(int width, int height);
#endif

class GLUTEmu {
  public:
    class Message {
      public:
        void Finish() {
            if (finished != nullptr) {
                completion_finish(finished);
            } else {
                delete this;
            }
        }

        void WaitForResponse() {
            completion_wait(finished);
        }

        virtual ~Message() {
            if (finished != nullptr) {
                completion_wait(finished);
                completion_clear(finished);
                delete finished;
            }
        }

        virtual void Execute() = 0;

      protected:
        Message(bool withCompletion) {
            if (withCompletion) {
                InitCompletion();
            }
        }

      private:
        void InitCompletion() {
            finished = new completion();
            completion_init(finished);
        }

        completion *finished = nullptr;
    };

    class MessageWindowSetTitle : public Message {
      public:
        std::string newTitle;

        MessageWindowSetTitle(std::string_view title) : Message(false), newTitle(title) {}

        void Execute() override {
            GLUTEmu::Instance().WindowSetTitle(newTitle);
        }
    };

    class MessageWindowGetTitle : public Message {
      public:
        std::string title;

        MessageWindowGetTitle() : Message(true) {}

        void Execute() override {
            title = GLUTEmu::Instance().WindowGetTitle();
        }
    };

    class MessageWindowSetIcon : public Message {
      public:
        int32_t largeImageHandle;
        int32_t smallImageHandle;

        MessageWindowSetIcon(int32_t largeImageHandle, int32_t smallImageHandle)
            : Message(true), largeImageHandle(largeImageHandle), smallImageHandle(smallImageHandle) {}

        void Execute() override {
            GLUTEmu::Instance().WindowSetIcon(largeImageHandle, smallImageHandle);
        }
    };

    class MessageWindowFullscreen : public Message {
      public:
        bool fullscreen;

        MessageWindowFullscreen(bool fullscreen) : Message(false), fullscreen(fullscreen) {}

        void Execute() override {
            GLUTEmu::Instance().WindowFullscreen(fullscreen);
        }
    };

    class MessageWindowMaximize : public Message {
      public:
        MessageWindowMaximize() : Message(false) {}

        void Execute() override {
            GLUTEmu::Instance().WindowMaximize();
        }
    };

    class MessageWindowMinimize : public Message {
      public:
        MessageWindowMinimize() : Message(false) {}

        void Execute() override {
            GLUTEmu::Instance().WindowMinimize();
        }
    };

    class MessageWindowRestore : public Message {
      public:
        MessageWindowRestore() : Message(false) {}

        void Execute() override {
            GLUTEmu::Instance().WindowRestore();
        }
    };

    class MessageWindowHide : public Message {
      public:
        bool hide;

        MessageWindowHide(bool hide) : Message(false), hide(hide) {}

        void Execute() override {
            GLUTEmu::Instance().WindowHide(hide);
        }
    };

    class MessageWindowFocus : public Message {
      public:
        MessageWindowFocus() : Message(false) {}

        void Execute() override {
            GLUTEmu::Instance().WindowFocus();
        }
    };

    class MessageWindowSetFloating : public Message {
      public:
        bool floating;

        MessageWindowSetFloating(bool floating) : Message(false), floating(floating) {}

        void Execute() override {
            GLUTEmu::Instance().WindowSetFloating(floating);
        }
    };

    class MessageWindowSetOpacity : public Message {
      public:
        float opacity;

        MessageWindowSetOpacity(float opacity) : Message(false), opacity(opacity) {}

        void Execute() override {
            GLUTEmu::Instance().WindowSetOpacity(opacity);
        }
    };

    class MessageWindowSetBordered : public Message {
      public:
        bool bordered;

        MessageWindowSetBordered(bool bordered) : Message(false), bordered(bordered) {}

        void Execute() override {
            GLUTEmu::Instance().WindowSetBordered(bordered);
        }
    };

    class MessageWindowSetMousePassthrough : public Message {
      public:
        bool passthrough;

        MessageWindowSetMousePassthrough(bool passthrough) : Message(false), passthrough(passthrough) {}

        void Execute() override {
            GLUTEmu::Instance().WindowSetMousePassthrough(passthrough);
        }
    };

    class MessageWindowResize : public Message {
      public:
        int width, height;

        MessageWindowResize(int width, int height) : Message(false), width(width), height(height) {}

        void Execute() override {
            GLUTEmu::Instance().WindowResize(width, height);
        }
    };

    class MessageWindowMove : public Message {
      public:
        int x, y;

        MessageWindowMove(int x, int y) : Message(false), x(x), y(y) {}

        void Execute() override {
            GLUTEmu::Instance().WindowMove(x, y);
        }
    };

    class MessageWindowCenter : public Message {
      public:
        int frameWidth, frameHeight;

        MessageWindowCenter(int width, int height) : Message(false), frameWidth(width), frameHeight(height) {}

        void Execute() override {
            GLUTEmu::Instance().WindowCenter(frameWidth, frameHeight);
        }
    };

    class MessageWindowSetAspectRatio : public Message {
      public:
        int width, height;

        MessageWindowSetAspectRatio(int width, int height) : Message(false), width(width), height(height) {}

        void Execute() override {
            GLUTEmu::Instance().WindowSetAspectRatio(width, height);
        }
    };

    class MessageWindowSetSizeLimits : public Message {
      public:
        int minWidth, minHeight, maxWidth, maxHeight;

        MessageWindowSetSizeLimits(int minWidth, int minHeight, int maxWidth, int maxHeight)
            : Message(false), minWidth(minWidth), minHeight(minHeight), maxWidth(maxWidth), maxHeight(maxHeight) {}

        void Execute() override {
            GLUTEmu::Instance().WindowSetSizeLimits(minWidth, minHeight, maxWidth, maxHeight);
        }
    };

    class MessageWindowSetMinimumSizeLimits : public Message {
      public:
        int minWidth, minHeight;

        MessageWindowSetMinimumSizeLimits(int minWidth, int minHeight) : Message(false), minWidth(minWidth), minHeight(minHeight) {}

        void Execute() override {
            GLUTEmu::Instance().WindowSetMinimumSizeLimits(minWidth, minHeight);
        }
    };

    class MessageWindowSetMaximumSizeLimits : public Message {
      public:
        int maxWidth, maxHeight;

        MessageWindowSetMaximumSizeLimits(int maxWidth, int maxHeight) : Message(false), maxWidth(maxWidth), maxHeight(maxHeight) {}

        void Execute() override {
            GLUTEmu::Instance().WindowSetMaximumSizeLimits(maxWidth, maxHeight);
        }
    };

    class MessageWindowSetCloseFunction : public Message {
      public:
        GLUTEmu_CallbackWindowClose func;

        MessageWindowSetCloseFunction(GLUTEmu_CallbackWindowClose func) : Message(false), func(func) {}

        void Execute() override {
            GLUTEmu::Instance().WindowSetCloseFunction(func);
        }
    };

    class MessageWindowSetRefreshFunction : public Message {
      public:
        GLUTEmu_CallbackWindowRefresh func;

        MessageWindowSetRefreshFunction(GLUTEmu_CallbackWindowRefresh func) : Message(false), func(func) {}

        void Execute() override {
            GLUTEmu::Instance().WindowSetRefreshFunction(func);
        }
    };

    class MessageKeyboardSetCharacterFunction : public Message {
      public:
        GLUTEmu_CallbackKeyboardCharacter func;

        MessageKeyboardSetCharacterFunction(GLUTEmu_CallbackKeyboardCharacter func) : Message(false), func(func) {}

        void Execute() override {
            GLUTEmu::Instance().KeyboardSetCharacterFunction(func);
        }
    };

    class MessageKeyboardGetKeyName : public Message {
      public:
        GLUTEmu_KeyboardKey key;
        int scancode;
        const char *keyName;

        MessageKeyboardGetKeyName(GLUTEmu_KeyboardKey key, int scancode) : Message(true), key(key), scancode(scancode), keyName(nullptr) {}

        void Execute() override {
            keyName = GLUTEmu::Instance().KeyboardGetKeyName(key, scancode);
        }
    };

    class MessageMouseSetStandardCursor : public Message {
      public:
        GLUTEmu_MouseStandardCursor style;

        MessageMouseSetStandardCursor(GLUTEmu_MouseStandardCursor style) : Message(false), style(style) {}

        void Execute() override {
            GLUTEmu::Instance().MouseSetStandardCursor(style);
        }
    };

    class MessageMouseSetCustomCursor : public Message {
      public:
        int32_t imageHandle;
        int hotspotX, hotspotY;

        MessageMouseSetCustomCursor(int32_t imageHandle, int hotspotX, int hotspotY)
            : Message(false), imageHandle(imageHandle), hotspotX(hotspotX), hotspotY(hotspotY) {}

        void Execute() override {
            GLUTEmu::Instance().MouseSetCustomCursor(imageHandle, hotspotX, hotspotY);
        }
    };

    class MessageMouseSetCursorMode : public Message {
      public:
        GLUTEnum_MouseCursorMode mode;

        MessageMouseSetCursorMode(GLUTEnum_MouseCursorMode mode) : Message(false), mode(mode) {}

        void Execute() override {
            GLUTEmu::Instance().MouseSetCursorMode(mode);
        }
    };

    class MessageMouseMove : public Message {
      public:
        double x, y;

        MessageMouseMove(double x, double y) : Message(false), x(x), y(y) {}

        void Execute() override {
            GLUTEmu::Instance().MouseMove(x, y);
        }
    };

    class MessageMouseSetPositionFunction : public Message {
      public:
        GLUTEmu_CallbackMousePosition func;

        MessageMouseSetPositionFunction(GLUTEmu_CallbackMousePosition func) : Message(false), func(func) {}

        void Execute() override {
            GLUTEmu::Instance().MouseSetPositionFunction(func);
        }
    };

    class MessageMouseSetButtonFunction : public Message {
      public:
        GLUTEmu_CallbackMouseButton func;

        MessageMouseSetButtonFunction(GLUTEmu_CallbackMouseButton func) : Message(false), func(func) {}

        void Execute() override {
            GLUTEmu::Instance().MouseSetButtonFunction(func);
        }
    };

    class MessageMouseSetNotifyFunction : public Message {
      public:
        GLUTEmu_CallbackMouseNotify func;

        MessageMouseSetNotifyFunction(GLUTEmu_CallbackMouseNotify func) : Message(false), func(func) {}

        void Execute() override {
            GLUTEmu::Instance().MouseSetNotifyFunction(func);
        }
    };

    class MessageMouseSetScrollFunction : public Message {
      public:
        GLUTEmu_CallbackMouseScroll func;

        MessageMouseSetScrollFunction(GLUTEmu_CallbackMouseScroll func) : Message(false), func(func) {}

        void Execute() override {
            GLUTEmu::Instance().MouseSetScrollFunction(func);
        }
    };

    class MessageDropSetFilesFunction : public Message {
      public:
        GLUTEmu_CallbackDropFiles func;

        MessageDropSetFilesFunction(GLUTEmu_CallbackDropFiles func) : Message(false), func(func) {}

        void Execute() override {
            GLUTEmu::Instance().DropSetFilesFunction(func);
        }
    };

    // ---- multi-window messages ----
    class MessageMultiCreate : public Message {
      public:
        int32_t id, w, h;
        bool top;
        std::string title;
        bool result = false;

        MessageMultiCreate(int32_t id, int32_t w, int32_t h, bool top, std::string_view title) : Message(true), id(id), w(w), h(h), top(top), title(title) {}

        void Execute() override {
            result = GLUTEmu::Instance().MultiCreate(id, w, h, top, title);
        }
    };

    class MessageMultiDestroy : public Message {
      public:
        int32_t id;

        MessageMultiDestroy(int32_t id) : Message(true), id(id) {}

        void Execute() override {
            GLUTEmu::Instance().MultiDestroy(id);
        }
    };

    class MessageMultiRestack : public Message {
      public:
        MessageMultiRestack() : Message(false) {}

        void Execute() override {
            GLUTEmu::Instance().MultiRestack();
        }
    };

    class MessageMultiCall : public Message {
      public:
        std::function<void()> fn;

        MessageMultiCall(std::function<void()> f) : Message(true), fn(std::move(f)) {}

        void Execute() override {
            fn();
        }
    };

    class MessageMultiCallAsync : public Message {
      public:
        std::function<void()> fn;

        MessageMultiCallAsync(std::function<void()> f) : Message(false), fn(std::move(f)) {}

        void Execute() override {
            fn();
        }
    };

    class MessageProgramExit : public Message {
      public:
        int exitCode;

        MessageProgramExit(int exitCode) : Message(false), exitCode(exitCode) {
            libqb_log_trace("Program exit requested with code: %d", exitCode);
        }

        void Execute() override {
            libqb_log_trace("Program exiting with code %d", exitCode);
            GLUTEmu::Instance().WindowSetCloseFunction(nullptr);
            GLUTEmu::Instance().WindowSetShouldClose(true);
            exit(exitCode);
        }
    };

    std::tuple<int, int, int> ScreenGetMode() {
        return screenMode;
    }

    template <typename T> void WindowSetHint(GLUTEmu_WindowHint hint, T value) const {
        if (std::this_thread::get_id() == mainThreadId) {
            if constexpr (std::is_same_v<T, int> || std::is_same_v<T, unsigned int>) {
                glfwWindowHint(static_cast<int>(hint), value);
                libqb_log_trace("Window hint set: %X = %d", static_cast<int>(hint), value);
            } else if constexpr (std::is_same_v<T, bool>) {
                glfwWindowHint(static_cast<int>(hint), value ? GLFW_TRUE : GLFW_FALSE);
                libqb_log_trace("Window hint set: %X = %s", static_cast<int>(hint), value ? "true" : "false");
            } else if constexpr (std::is_same_v<T, const char *> || std::is_same_v<T, char *>) {
                glfwWindowHintString(static_cast<int>(hint), value);
                libqb_log_trace("Window hint set: %X = '%s'", static_cast<int>(hint), value);
            } else if constexpr (std::is_same_v<T, GLUTEmu_WindowHintValue>) {
                glfwWindowHint(static_cast<int>(hint), static_cast<int>(value));
                libqb_log_trace("Window hint set: %X = %d", static_cast<int>(hint), static_cast<int>(value));
            } else {
                static_assert(!sizeof(T), "Unsupported type");
            }
        } else {
            libqb_log_error("Window hints must be set from the main thread");
        }
    }

    [[nodiscard]] bool WindowCreate(int width, int height) {
        if (window != nullptr) {
            // GLFW_TODO: sure we can; maybe we'll use it in a future version of QB64-PE
            libqb_log_error("Window already created, cannot create another window");
        } else {
            if (std::this_thread::get_id() == mainThreadId) {
                window = glfwCreateWindow(width, height, windowTitle.empty() ? "Untitled" : windowTitle.c_str(), nullptr, nullptr);
                if (window != nullptr) {
                    glfwSetWindowUserPointer(window, this);
                    glfwMakeContextCurrent(window);

#if defined(QB64_WINDOWS)
                    // Keep the PR #785 drawable separate from GLFW's top-level HWND and HGLRC.
                    // In a native move/size loop the child or subclass can repaint a cached frame.
                    if (!winSurface.Create(
                            window,
                            [](GLFWwindow *win) {
                                auto *instance = static_cast<GLUTEmu *>(glfwGetWindowUserPointer(win));
                                instance->WindowRefresh(true);
                            },
                            [](GLFWwindow *win, bool beginning) {
                                auto *instance = static_cast<GLUTEmu *>(glfwGetWindowUserPointer(win));
                                instance->HandleWinDpiChange(beginning);
                            },
                            [](GLFWwindow *win, MINMAXINFO &limits) {
                                auto *instance = static_cast<GLUTEmu *>(glfwGetWindowUserPointer(win));
                                instance->AdjustWinTrackingLimits(limits);
                            })) {
                        glfwDestroyWindow(window);
                        window = nullptr;
                        return false;
                    }
#endif

                    auto version = gladLoadGL(glfwGetProcAddress);
                    if (version == 0) {
                        libqb_log_error("Failed to initialize OpenGL context");
#if defined(QB64_WINDOWS)
                        winSurface.Destroy();
#endif
                        glfwDestroyWindow(window);
                        window = nullptr;
                        return false;
                    }

                    libqb_log_trace("GLAD %s initialized", GLAD_GENERATOR_VERSION);
                    libqb_log_trace("GLAD loaded with OpenGL %d.%d", GLAD_VERSION_MAJOR(version), GLAD_VERSION_MINOR(version));
                    libqb_log_trace("OpenGL renderer: %s", glGetString(GL_RENDERER));
                    libqb_log_trace("OpenGL vendor: %s", glGetString(GL_VENDOR));
                    libqb_log_trace("OpenGL version: %s", glGetString(GL_VERSION));
                    libqb_log_trace("OpenGL shading language version: %s", glGetString(GL_SHADING_LANGUAGE_VERSION));

                    glfwSwapInterval(1);

                    // The window and framebuffer callbacks report different units.
                    // Capture both before exposing metrics to libqb for the first time.
                    // Only Win32 uses a DPI-scaled logical BASIC client here.
                    // On X11, GLFW window and pointer positions are already in physical
                    // screen pixels. The previous X11 inclusion multiplied all window
                    // resize requests by Xft.dpi / 96, making Mint windows too large.
                    usesDpiScaledClient = glfwGetPlatform() == GLFW_PLATFORM_WIN32;
#if defined(QB64_WINDOWS)
                    SyncWinDpiSize();
#else
                    float xScale = 1.0f, yScale = 1.0f;
                    glfwGetWindowContentScale(window, &xScale, &yScale);
                    StoreWindowContentScale(xScale, yScale);
                    ReadLogicalWindowSize();
                    glfwGetFramebufferSize(window, &framebufferWidth, &framebufferHeight);
#endif
                    const auto initialScale = WindowGetContentScale();
                    libqb_log_trace("Window content scale is (%f x %f)", initialScale.first, initialScale.second);
                    glfwSetWindowContentScaleCallback(window, [](GLFWwindow *win, float xScale, float yScale) {
                        auto *instance = static_cast<GLUTEmu *>(glfwGetWindowUserPointer(win));
                        instance->monitor = instance->WindowGetCurrentMonitorInfo();
#if defined(QB64_WINDOWS)
                        // The Win32 parent subclass completes the entire DPI
                        // transaction, including reapplying native limits. Do
                        // not reapply them or publish geometry inside it. The
                        // original callback path remains for windows without
                        // that hook and for other window modes.
                        if (!instance->winDpiChangeDepth) {
                            instance->SyncWinDpiSize();
                            instance->WindowSetSizeLimits(instance->windowMinWidth, instance->windowMinHeight, instance->windowMaxWidth,
                                                          instance->windowMaxHeight);
                        }
#else
                        instance->StoreWindowContentScale(xScale, yScale);
#endif
                        libqb_log_trace("Window content scale changed to (%f x %f)", xScale, yScale);
                    });

                    glfwSetWindowSizeCallback(window, [](GLFWwindow *win, [[maybe_unused]] int width, [[maybe_unused]] int height) {
                        auto *instance = static_cast<GLUTEmu *>(glfwGetWindowUserPointer(win));
#if defined(QB64_WINDOWS)
                        instance->SyncWinDpiSize();
#else
#    if defined(QB64_LINUX)
                        // Observe geometry before publishing the BASIC event.
                        instance->ObserveX11InteractiveResize(width, height);
                        if (width == instance->x11CenterResizeWidth && height == instance->x11CenterResizeHeight)
                            instance->x11CenterResizePending = false;
#    endif
                        const auto [sx, sy] = instance->WindowClientScale();
                        instance->windowWidth = ScaleClientDimension(width, 1.0 / sx);
                        instance->windowHeight = ScaleClientDimension(height, 1.0 / sy);
                        if (instance->windowResizedFunction)
                            instance->windowResizedFunction(instance->windowWidth, instance->windowHeight);
#    if defined(QB64_LINUX)
                        // X11 sends framebuffer and window-size callbacks for a
                        // ConfigureNotify. Defer presentation until glfwPollEvents
                        // has processed its pending events, so a drag burst cannot
                        // block on one vsynced swap for EVERY size notification.
                        // This also avoids rendering with half-updated geometry.
                        if (glfwGetPlatform() == GLFW_PLATFORM_X11)
                            instance->QueueX11Refresh(false);
                        else
                            instance->WindowRefresh();
#    endif
#endif
                    });

                    glfwSetFramebufferSizeCallback(window, [](GLFWwindow *win, [[maybe_unused]] int width, [[maybe_unused]] int height) {
                        auto *instance = static_cast<GLUTEmu *>(glfwGetWindowUserPointer(win));
#if defined(QB64_WINDOWS)
                        // GLFW reports the framebuffer first on Windows. Sync both
                        // caches without rendering inside the incomplete WM_SIZE.
                        instance->SyncWinDpiSize();
#else
                        instance->framebufferWidth = width;
                        instance->framebufferHeight = height;
                        libqb_log_trace("Window framebuffer resized to (%d x %d)", width, height);
                        if (instance->windowFramebufferResizedFunction)
                            instance->windowFramebufferResizedFunction(width, height);
#    if defined(QB64_LINUX)
                        // Also repaint a framebuffer-only resize at the end of
                        // the event batch, once its physical dimensions are known.
                        if (glfwGetPlatform() == GLFW_PLATFORM_X11)
                            instance->QueueX11Refresh(false);
#    else
                        // On Linux X11 we repaint after the *following* window
                        // callback instead. Rendering here mixes the new GLX
                        // framebuffer with stale logical dimensions and makes
                        // a stationary image jump during a live resize.
                        if (!instance->usesDpiScaledClient)
                            instance->WindowRefresh();
#    endif
#endif
                    });

                    // Desktop positions and monitor video modes stay in GLFW's native units.
                    glfwGetWindowPos(window, &windowX, &windowY);
                    monitor = WindowGetCurrentMonitorInfo();
                    glfwSetWindowPosCallback(window, [](GLFWwindow *win, int x, int y) {
                        auto *instance = static_cast<GLUTEmu *>(glfwGetWindowUserPointer(win));
                        instance->monitor = instance->WindowGetCurrentMonitorInfo();
                        instance->windowX = x;
                        instance->windowY = y;
                        libqb_log_trace("Window moved to (%d, %d)", x, y);
                    });

                    // Set a hook into the maximization callback to track restore events
                    glfwSetWindowMaximizeCallback(window, [](GLFWwindow *win, int maximized) {
                        auto *instance = reinterpret_cast<GLUTEmu *>(glfwGetWindowUserPointer(win));
                        instance->isWindowMaximized = (maximized == GLFW_TRUE);
#if defined(QB64_WINDOWS)
                        instance->SyncWinDpiSize();
#else
                        instance->ReadLogicalWindowSize();
#endif

                        libqb_log_trace("Window %s", maximized ? "maximized" : "restored");

                        if (instance->windowMaximizedFunction) {
                            instance->windowMaximizedFunction(instance->windowWidth, instance->windowHeight, (maximized == GLFW_TRUE));
                        }
                    });

                    // Set a hook into the minimization callback to track restore events
                    glfwSetWindowIconifyCallback(window, [](GLFWwindow *win, int iconified) {
                        auto *instance = reinterpret_cast<GLUTEmu *>(glfwGetWindowUserPointer(win));
                        instance->isWindowMinimized = (iconified == GLFW_TRUE);
                        if (!instance->isWindowMinimized)
                            instance->MultiIconGroupRestored(0); // multi-window: _SCREENICON group
#if defined(QB64_WINDOWS)
                        // The restore notification may precede the size callbacks.
                        if (!instance->isWindowMinimized)
                            instance->SyncWinDpiSize();
#endif

                        libqb_log_trace("Window %s", iconified == GLFW_TRUE ? "minimized" : "restored");

                        if (instance->windowMinimizedFunction) {
                            if (iconified == GLFW_TRUE) {
                                instance->windowMinimizedFunction(instance->windowWidth, instance->windowHeight, true);
                            } else {
#if !defined(QB64_WINDOWS)
                                instance->ReadLogicalWindowSize();
#endif
                                instance->windowMinimizedFunction(instance->windowWidth, instance->windowHeight, false);
                            }
                        }
                    });

                    // Get and save the window focus state and set a callback to track changes
                    isWindowFocused = (glfwGetWindowAttrib(window, GLFW_FOCUSED) == GLFW_TRUE);
                    glfwSetWindowFocusCallback(window, [](GLFWwindow *win, int focused) {
                        auto *instance = reinterpret_cast<GLUTEmu *>(glfwGetWindowUserPointer(win));
                        instance->isWindowFocused = (focused == GLFW_TRUE);
                        instance->MultiKeyFocus(0, focused == GLFW_TRUE);

                        libqb_log_trace("Window %s", focused == GLFW_TRUE ? "focused" : "unfocused");

                        if (focused == GLFW_TRUE) {
                            instance->keyboardModifiers = instance->KeyboardUpdateLockKeyModifier(GLUTEmu_KeyboardKey::CapsLock, instance->keyboardModifiers);
                            instance->keyboardModifiers = instance->KeyboardUpdateLockKeyModifier(GLUTEmu_KeyboardKey::NumLock, instance->keyboardModifiers);
                            instance->keyboardModifiers = instance->KeyboardUpdateLockKeyModifier(GLUTEmu_KeyboardKey::ScrollLock, instance->keyboardModifiers);

#ifdef QB64_MACOSX
                            // GLFW_HACK: macOS only reports cursor enter/leave while the window is focused. If the cursor came back over the
                            // window while another window had focus, no enter event arrives and mouse movement is ignored. Re-sync the hover
                            // state here.
                            if (instance->mouseNotifyFunction) {
                                double x, y;
                                glfwGetCursorPos(win, &x, &y);
                                auto isHovered = (glfwGetWindowAttrib(win, GLFW_HOVERED) == GLFW_TRUE) ||
                                                 (x >= 0.0 && x < instance->windowWidth && y >= 0.0 && y < instance->windowHeight);
                                libqb_log_trace("Firing mouse notify function on focus with current cursor position (%f, %f) and hover state %s", x, y,
                                                isHovered ? "true" : "false");
                                instance->mouseNotifyFunction(x, y, isHovered);
                            }
#endif
                        }

                        if (focused == GLFW_TRUE && !instance->mwRestacking) {
                            instance->MultiRaiseInOrder(0); // multi-window: clicking / focusing the main window makes it the top window (of its layer)
                            instance->MultiEnforceLayers(0);
                        }
                        instance->MultiReportFocus();
                    });

                    // Set a hook into the keyboard button callback to enable some backward compatibility
                    glfwSetInputMode(window, GLFW_LOCK_KEY_MODS, GLFW_TRUE);
                    keyboardModifiers = KeyboardUpdateLockKeyModifier(GLUTEmu_KeyboardKey::CapsLock, keyboardModifiers);
                    keyboardModifiers = KeyboardUpdateLockKeyModifier(GLUTEmu_KeyboardKey::NumLock, keyboardModifiers);
                    keyboardModifiers = KeyboardUpdateLockKeyModifier(GLUTEmu_KeyboardKey::ScrollLock, keyboardModifiers);
                    glfwSetKeyCallback(window, [](GLFWwindow *win, int key, int scancode, int action, int mods) {
                        auto *instance = reinterpret_cast<GLUTEmu *>(glfwGetWindowUserPointer(win));
#if defined(QB64_MACOSX) || defined(QB64_LINUX)
                        if (key == static_cast<int>(GLUTEmu_KeyboardKey::ScrollLock) && action == GLFW_RELEASE) {
                            instance->keyboardScrollLockState = !instance->keyboardScrollLockState;
                        }
#endif
#if defined(QB64_MACOSX)
                        if (key == static_cast<int>(GLUTEmu_KeyboardKey::NumLock) && action == GLFW_RELEASE) {
                            instance->keyboardNumLockState = !instance->keyboardNumLockState;
                        }
#endif
                        instance->keyboardModifiers = instance->KeyboardUpdateLockKeyModifier(GLUTEmu_KeyboardKey::ScrollLock, mods);
                        instance->MultiKeyEvent(0, false, GLUTEmu_KeyboardKey(key), scancode, GLUTEmu_ButtonAction(action), instance->keyboardModifiers, 0);
                    });

                    if (glfwRawMouseMotionSupported() == GLFW_TRUE) {
                        glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
                        libqb_log_trace("Raw mouse motion supported and enabled");
                    } else {
                        // GLFW_TODO: Currently this fails only on macOS. So, we'll need some kind of fallback (GCMouseInput?)
                        libqb_log_warn("Raw mouse motion not supported");
                    }

                    // Refresh state variables
                    isWindowFullscreen = (glfwGetWindowMonitor(window) != nullptr);
                    isWindowMaximized = (glfwGetWindowAttrib(window, GLFW_MAXIMIZED) == GLFW_TRUE);
                    isWindowMinimized = (glfwGetWindowAttrib(window, GLFW_ICONIFIED) == GLFW_TRUE);
                    isWindowFocused = (glfwGetWindowAttrib(window, GLFW_FOCUSED) == GLFW_TRUE);
                    isWindowHidden = (glfwGetWindowAttrib(window, GLFW_VISIBLE) == GLFW_FALSE);
                    isWindowFloating = (glfwGetWindowAttrib(window, GLFW_FLOATING) == GLFW_TRUE);
                    isWindowBordered = (glfwGetWindowAttrib(window, GLFW_DECORATED) == GLFW_TRUE);
                    isWindowMousePassthrough = (glfwGetWindowAttrib(window, GLFW_MOUSE_PASSTHROUGH) == GLFW_TRUE);
                    windowOpacity = glfwGetWindowOpacity(window);

                    if (pendingResourceIcon) {
                        pendingResourceIcon = false;
                        WindowSetIcon(0, 0);
                    }

                    WindowSetSizeLimits(windowMinWidth, windowMinHeight, windowMaxWidth, windowMaxHeight);

                    switch (std::get<0>(cachedWindowPosition)) {
                    case 1:
                        WindowMove(std::get<1>(cachedWindowPosition), std::get<2>(cachedWindowPosition));
                        break;
                    case -1:
                        WindowCenter(std::get<1>(cachedWindowPosition), std::get<2>(cachedWindowPosition));
                        break;
                    }

                    libqb_log_trace("Window created (%u x %u)", width, height);

                    return true;
                } else {
                    libqb_log_error("Failed to create window (%d x %d)", width, height);
                }
            } else {
                libqb_log_error("Window must be created from the main thread");
            }
        }

        return false;
    }

    [[nodiscard]] bool WindowIsCreated() const {
        return window != nullptr;
    }

    void WindowSetTitle(std::string_view title) {
        windowTitle = title;
        if (window != nullptr) {
            glfwSetWindowTitle(window, windowTitle.c_str());
            windowTitle = glfwGetWindowTitle(window);
        } else {
            libqb_log_warn("Window not created, cannot set title");
        }
    }

    [[nodiscard]] std::string_view WindowGetTitle() const {
        return {windowTitle.data(), windowTitle.size()};
    }

    void WindowSetIcon(int32_t largeImageHandle, int32_t smallImageHandle) {
        if (window != nullptr) {
            if (!Image_IsHandleValid(largeImageHandle) && !Image_IsHandleValid(smallImageHandle)) {
                libqb_log_warn("Neither large nor small icon handle is valid, attempting to load resource icons");

                if (WindowLoadResourceIconNative()) {
                    libqb_log_trace("Resource icons loaded successfully");
                } else {
                    libqb_log_warn("Failed to load resource icons, using default QB64-PE icons");

                    GLFWimage image[2];
                    image[0].pixels = const_cast<uint8_t *>(Icon32bppRGBA32x32);
                    image[0].width = 32;
                    image[0].height = 32;
                    image[1].pixels = const_cast<uint8_t *>(Icon32bppRGBA16x16);
                    image[1].width = 16;
                    image[1].height = 16;

                    glfwSetWindowIcon(window, 2, image);
                    MultiSetIconImages(2, image); // multi-window: program-wide icon
                }

                return;
            }

            if (!Image_IsHandleValid(largeImageHandle) && Image_IsHandleValid(smallImageHandle)) {
                largeImageHandle = smallImageHandle;
            }

            if (!Image_IsHandleValid(smallImageHandle) && Image_IsHandleValid(largeImageHandle)) {
                smallImageHandle = largeImageHandle;
            }

            auto imgSmall = Image_GetDescriptor(smallImageHandle);
            auto imgLarge = Image_GetDescriptor(largeImageHandle);

            if (imgLarge != nullptr && imgSmall != nullptr) {
                if (imgLarge->text || imgSmall->text || imgLarge->width <= 0 || imgLarge->height <= 0 || imgSmall->width <= 0 || imgSmall->height <= 0) {
                    libqb_log_error("Invalid image handles provided for window icon (large handle: %d, small handle: %d)", largeImageHandle, smallImageHandle);
                    error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
                    return;
                }

                libqb_log_trace("Setting window icons (large handle: %d, small handle: %d)", largeImageHandle, smallImageHandle);

                std::vector<uint32_t> imgLargeConvertedData(imgLarge->width * imgLarge->height);
                std::vector<uint32_t> imgSmallConvertedData(imgSmall->width * imgSmall->height);
                GLFWimage images[2];

                libqb_log_trace("Converting icons to 32bpp RGBA format");

                images[0].pixels = image_convert_to_32bpp_rgba(imgLarge, imgLargeConvertedData);
                images[0].width = imgLarge->width;
                images[0].height = imgLarge->height;
                images[1].pixels = image_convert_to_32bpp_rgba(imgSmall, imgSmallConvertedData);
                images[1].width = imgSmall->width;
                images[1].height = imgSmall->height;

                glfwSetWindowIcon(window, 2, images);
                MultiSetIconImages(2, images); // multi-window: program-wide icon
            }
        } else {
            if (!Image_IsHandleValid(largeImageHandle) && !Image_IsHandleValid(smallImageHandle)) {
                pendingResourceIcon = true;
                libqb_log_trace("Deferring resource icons until window creation");
            } else {
                libqb_log_error("Window not created, cannot set image icons");
            }
        }
    }

    void WindowFullscreen(bool fullscreen) {
        if (window != nullptr) {
#if defined(QB64_WINDOWS)
            if (fullscreen)
                winCenterPending = false;
#endif
#if defined(QB64_LINUX)
            if (fullscreen)
                x11CenterPending = false;
            ResetX11InteractiveResize();
#endif
            monitor = WindowGetCurrentMonitorInfo();
            if (monitor != nullptr) {
                if (fullscreen) {
                    if (isWindowFullscreen) {
                        libqb_log_trace("Window already in fullscreen mode, ignoring request");
                    } else {
                        libqb_log_trace("Entering fullscreen mode");

                        if (isWindowMaximized || isWindowMinimized) {
                            glfwRestoreWindow(window);
                        }

                        glfwGetWindowPos(window, &windowedX, &windowedY);
                        glfwGetWindowSize(window, &windowedWidth, &windowedHeight);
                        const auto *mode = glfwGetVideoMode(monitor);
                        if (mode == nullptr) {
                            libqb_log_error("Failed to query monitor video mode");
                            return;
                        }
                        glfwSetWindowMonitor(window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
                        isWindowFullscreen = glfwGetWindowMonitor(window) != nullptr;
                    }
                } else {
                    if (isWindowFullscreen) {
                        libqb_log_trace("Exiting fullscreen mode");

#if defined(QB64_WINDOWS)
                        // GLFW restores the saved native client after switching
                        // its monitor to null. Preserve that request across any
                        // intermediate style/size callbacks during the switch.
                        const int oldPendingWidth = winPendingTrackWidth;
                        const int oldPendingHeight = winPendingTrackHeight;
                        winPendingTrackWidth = windowedWidth;
                        winPendingTrackHeight = windowedHeight;
#endif
                        glfwSetWindowMonitor(window, nullptr, windowedX, windowedY, windowedWidth, windowedHeight, 0);
#if defined(QB64_WINDOWS)
                        winPendingTrackWidth = oldPendingWidth;
                        winPendingTrackHeight = oldPendingHeight;
#endif
                        isWindowFullscreen = glfwGetWindowMonitor(window) != nullptr;

                        if (!isWindowFullscreen && isWindowMaximized) {
                            glfwMaximizeWindow(window);
                        }
                    } else {
                        libqb_log_trace("Window already in windowed mode, ignoring request");
                    }
                }
            } else {
                libqb_log_error("No monitor available");
            }
        } else {
            libqb_log_error("Window not created, cannot set fullscreen");
        }
    }

    [[nodiscard]] bool WindowIsFullscreen() const {
        return isWindowFullscreen;
    }

    void WindowMaximize() {
        if (window != nullptr) {
#if defined(QB64_WINDOWS)
            winCenterPending = false;
#endif
#if defined(QB64_LINUX)
            x11CenterPending = false;
            ResetX11InteractiveResize();
#endif
            glfwMaximizeWindow(window);
            isWindowMaximized = (glfwGetWindowAttrib(window, GLFW_MAXIMIZED) == GLFW_TRUE);

            libqb_log_trace("Window maximized");
        } else {
            libqb_log_error("Window not created, cannot maximize");
        }
    }

    [[nodiscard]] bool WindowIsMaximized() const {
        return isWindowMaximized;
    }

    void WindowMinimize() {
        if (window != nullptr) {
#if defined(QB64_WINDOWS)
            winCenterPending = false;
#endif
#if defined(QB64_LINUX)
            x11CenterPending = false;
            ResetX11InteractiveResize();
#endif
            glfwIconifyWindow(window);
            isWindowMinimized = (glfwGetWindowAttrib(window, GLFW_ICONIFIED) == GLFW_TRUE);

            libqb_log_trace("Window minimized");
        } else {
            libqb_log_error("Window not created, cannot minimize");
        }
    }

    [[nodiscard]] bool WindowIsMinimized() const {
        return isWindowMinimized;
    }

    void WindowRestore() {
        if (window != nullptr) {
#if defined(QB64_LINUX)
            ResetX11InteractiveResize();
#endif
            glfwRestoreWindow(window);
            isWindowMaximized = (glfwGetWindowAttrib(window, GLFW_MAXIMIZED) == GLFW_TRUE);
            isWindowMinimized = (glfwGetWindowAttrib(window, GLFW_ICONIFIED) == GLFW_TRUE);

            libqb_log_trace("Window restored");
        } else {
            libqb_log_error("Window not created, cannot restore");
        }
    }

    [[nodiscard]] bool WindowIsRestored() const {
        return !isWindowMaximized && !isWindowMinimized;
    }

    void WindowHide(bool hide) {
        if (window != nullptr) {
#if defined(QB64_LINUX)
            ResetX11InteractiveResize();
#endif
            if (hide) {
                glfwHideWindow(window);
            } else {
                glfwShowWindow(window);
            }

            isWindowHidden = (glfwGetWindowAttrib(window, GLFW_VISIBLE) == GLFW_FALSE);

            libqb_log_trace("Window %s", isWindowHidden ? "hidden" : "shown");
        } else {
            libqb_log_error("Window not created, cannot hide");
        }
    }

    [[nodiscard]] bool WindowIsHidden() const {
        if (window != nullptr) {
            return isWindowHidden;
        } else {
            libqb_log_error("Window not created, cannot check visibility");
        }

        return false;
    }

    void WindowFocus() {
        if (window != nullptr) {
            glfwFocusWindow(window);
            isWindowFocused = (glfwGetWindowAttrib(window, GLFW_FOCUSED) == GLFW_TRUE);

            libqb_log_trace("Window focused");
        } else {
            libqb_log_error("Window not created, cannot focus");
        }
    }

    [[nodiscard]] bool WindowIsFocused() const {
        return isWindowFocused || mwAnyExtraFocused.load(); // multi-window: true if any of the program's windows has focus
    }

    void WindowSetFloating(bool floating) {
        if (window != nullptr) {
            glfwSetWindowAttrib(window, GLFW_FLOATING, floating ? GLFW_TRUE : GLFW_FALSE);
            isWindowFloating = (glfwGetWindowAttrib(window, GLFW_FLOATING) == GLFW_TRUE);

            libqb_log_trace("Window floating state set to %s", isWindowFloating ? "true" : "false");
        } else {
            libqb_log_error("Window not created, cannot set floating state");
        }
    }

    [[nodiscard]] bool WindowIsFloating() const {
        return isWindowFloating;
    }

    void WindowSetOpacity(float opacity) {
        if (window != nullptr) {
            glfwSetWindowOpacity(window, opacity);
            windowOpacity = glfwGetWindowOpacity(window);

            libqb_log_trace("Window opacity set to %f", windowOpacity);
        } else {
            libqb_log_error("Window not created, cannot set opacity");
        }
    }

    [[nodiscard]] float WindowGetOpacity() const {
        return windowOpacity;
    }

    void WindowSetBordered(bool bordered) {
        if (window != nullptr) {
            glfwSetWindowAttrib(window, GLFW_DECORATED, bordered ? GLFW_TRUE : GLFW_FALSE);
            isWindowBordered = (glfwGetWindowAttrib(window, GLFW_DECORATED) == GLFW_TRUE);

            libqb_log_trace("Window border state set to %s", isWindowBordered ? "true" : "false");
        } else {
            libqb_log_error("Window not created, cannot set border state");
        }
    }

    [[nodiscard]] bool WindowIsBordered() const {
        return isWindowBordered;
    }

    void WindowSetMousePassthrough(bool passthrough) {
        if (window != nullptr) {
            glfwSetWindowAttrib(window, GLFW_MOUSE_PASSTHROUGH, passthrough ? GLFW_TRUE : GLFW_FALSE);
            isWindowMousePassthrough = (glfwGetWindowAttrib(window, GLFW_MOUSE_PASSTHROUGH) == GLFW_TRUE);

            libqb_log_trace("Window mouse passthrough set to %s", isWindowMousePassthrough ? "true" : "false");
        } else {
            libqb_log_error("Window not created, cannot set mouse passthrough");
        }
    }

    [[nodiscard]] bool WindowAllowsMousePassthrough() const {
        return isWindowMousePassthrough;
    }

    void WindowResize(int width, int height) {
        if (window != nullptr) {
#if defined(QB64_LINUX)
            if (glfwGetPlatform() == GLFW_PLATFORM_X11) {
                // Any actual programmatic request supersedes a deferred frame.
                // Do not mistake its matching ConfigureNotify for a WM drag.
                ResetX11InteractiveResize();
                x11RequestedWidth = width;
                x11RequestedHeight = height;
                x11SizeRequestPending = width != windowWidth || height != windowHeight;
                // The X11 WM may not have applied this resize when glfwSetWindowSize returns.
                // Keep a separate geometry hint for centering; the interactive-resize hint
                // above can be consumed by an intermediate ConfigureNotify.
                x11CenterResizeWidth = width;
                x11CenterResizeHeight = height;
                x11CenterResizePending = true;
                x11CenterResizeDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
            }
#endif
            const auto [sx, sy] = WindowClientScale();
            // Apply the oversized tracking allowance to every native attempt,
            // including retries after a synchronous monitor DPI transition.
            const auto resizeNative = [this](int nativeWidth, int nativeHeight) {
#if defined(QB64_WINDOWS)
                const int oldPendingWidth = winPendingTrackWidth;
                const int oldPendingHeight = winPendingTrackHeight;
                if (!glfwGetWindowMonitor(window)) {
                    winPendingTrackWidth = nativeWidth;
                    winPendingTrackHeight = nativeHeight;
                }
#endif
                glfwSetWindowSize(window, nativeWidth, nativeHeight);
#if defined(QB64_WINDOWS)
                winPendingTrackWidth = oldPendingWidth;
                winPendingTrackHeight = oldPendingHeight;
#endif
            };
#if defined(QB64_WINDOWS)
            if (usesDpiScaledClient && winSurface.Active() && !winProgramResizeActive && !winDpiChangeDepth && !glfwGetWindowMonitor(window) &&
                glfwGetWindowAttrib(window, GLFW_MAXIMIZED) != GLFW_TRUE && glfwGetWindowAttrib(window, GLFW_ICONIFIED) != GLFW_TRUE) {
                // A programmatic resize can cross a monitor boundary before
                // Win32 sends WM_DPICHANGED. An intermediate WM_SIZE already
                // sees the destination monitor's scale through GLFW, even
                // though its native dimensions still use the previous scale.
                // Keep the requested logical dimensions on this stack and
                // suppress publication of intermediate geometry until the
                // synchronous native resize/DPI transaction has completed.
                winProgramResizeActive = true;
                double targetScaleX = sx, targetScaleY = sy;
                for (int attempt = 0; attempt < 3; ++attempt) {
                    winProgramResizeDpiChanged = false;
                    resizeNative(ScaleClientDimension(width, targetScaleX), ScaleClientDimension(height, targetScaleY));

                    float xScale = 1.0f, yScale = 1.0f;
                    glfwGetWindowContentScale(window, &xScale, &yScale);
                    const double finalScaleX = std::isfinite(xScale) && xScale > 0.0f ? xScale : 1.0f;
                    const double finalScaleY = std::isfinite(yScale) && yScale > 0.0f ? yScale : 1.0f;
                    if (!winProgramResizeDpiChanged && finalScaleX == targetScaleX && finalScaleY == targetScaleY)
                        break;
                    // The DPI handler has restored the logical size limits at
                    // the new scale. Reissue the original logical request now,
                    // rather than rescaling a rounded intermediate client.
                    // Retry only for a DPI transition, not for an OS-imposed
                    // size constraint. Bound retries if monitor selection
                    // oscillates; always publish the actual final geometry.
                    if (attempt == 2)
                        break;
                    libqb_log_trace("Windows program resize DPI correction: logical %dx%d, scale %gx%g -> %gx%g", width, height, targetScaleX, targetScaleY,
                                    finalScaleX, finalScaleY);
                    targetScaleX = finalScaleX;
                    targetScaleY = finalScaleY;
                }
                winProgramResizeActive = false;
                winProgramResizeDpiChanged = false;
                SyncWinDpiSize();
                if (isWindowRefreshPending)
                    winSurface.RequestRefresh();
            } else
#endif
            {
                resizeNative(ScaleClientDimension(width, sx), ScaleClientDimension(height, sy));
            }

            libqb_log_trace("Window resized to (%d x %d)", width, height);
        } else {
            libqb_log_error("Window not created, cannot resize");
        }
    }

    [[nodiscard]] std::pair<int, int> WindowGetSize() const {
        return {windowWidth, windowHeight};
    }

    [[nodiscard]] bool WindowUsesDpiScaledClient() const {
        return usesDpiScaledClient;
    }

    [[nodiscard]] std::pair<float, float> WindowGetContentScale() const {
        return {windowContentScaleX.load(), windowContentScaleY.load()};
    }

    [[nodiscard]] std::pair<int, int> WindowGetFramebufferSize() const {
        return {framebufferWidth, framebufferHeight};
    }

    void WindowMove(int x, int y) {
#if defined(QB64_WINDOWS)
        // A later explicit move supersedes an uncommitted center request.
        winCenterPending = false;
#endif
#if defined(QB64_MACOSX)
        macCenterPending = false;
#endif
#if defined(QB64_LINUX)
        // A later explicit move must win over an earlier deferred _MIDDLE.
        x11CenterPending = false;
#endif
        if (window != nullptr) {
            glfwSetWindowPos(window, x, y);

            libqb_log_trace("Window moved to (%d, %d)", x, y);
        } else {
            cachedWindowPosition = {1, x, y};
            libqb_log_info("Window not created, cached position (%d, %d)", x, y);
        }
    }

    [[nodiscard]] std::pair<int, int> WindowGetPosition() const {
        return {windowX, windowY};
    }

    void WindowCenter(int frameWidth, int frameHeight) {
#if defined(QB64_WINDOWS)
        if (window) {
            // SCREEN publishes a BASIC frame before the owner thread resizes
            // its native window. MessageProcess runs before the idle render.
            winCenterPending = true;
            winCenterFrameWidth = frameWidth;
            winCenterFrameHeight = frameHeight;
            winCenterDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
            libqb_log_trace("Windows center queued (frame %dx%d)", frameWidth, frameHeight);
            return;
        }
#endif
#if defined(QB64_MACOSX)
        if (window) {
            // Same race as Win32/X11: SCREEN publishes the BASIC frame before
            // the owner thread resizes the NSWindow. Center after that resize.
            macCenterPending = true;
            macCenterFrameWidth = frameWidth;
            macCenterFrameHeight = frameHeight;
            macCenterDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
            libqb_log_trace("macOS center queued (frame %dx%d)", frameWidth, frameHeight);
            return;
        }
#endif
#if defined(QB64_LINUX)
        if (window && glfwGetPlatform() == GLFW_PLATFORM_X11) {
            // SCREEN changes the BASIC image before the owner thread submits its
            // native resize. Process this one-shot request after frame processing,
            // and wait for the actual client geometry, not just _SCREENEXISTS.
            x11CenterPending = true;
            x11CenterFrameWidth = frameWidth;
            x11CenterFrameHeight = frameHeight;
            x11CenterDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
            libqb_log_trace("X11 center queued (frame %dx%d)", frameWidth, frameHeight);
            return;
        }
#endif
        if ((monitor != nullptr) && (window != nullptr)) {
            int mx, my;
            glfwGetMonitorPos(monitor, &mx, &my);

            int mw, mh;
            glfwGetMonitorWorkarea(monitor, nullptr, nullptr, &mw, &mh);

            int ww, wh;
            glfwGetWindowSize(window, &ww, &wh);

            auto x = mx + ((mw - ww) / 2);
            auto y = my + ((mh - wh) / 2);
            glfwSetWindowPos(window, x, y);

            libqb_log_trace("Window centered");
        } else {
            cachedWindowPosition = {-1, frameWidth, frameHeight};
            libqb_log_info("Window not created, cached center request");
        }
    }

    void WindowSetAspectRatio(int width, int height) {
        if (window != nullptr) {
            width = (width < 0 ? GLFW_DONT_CARE : width);
            height = (height < 0 ? GLFW_DONT_CARE : height);
            glfwSetWindowAspectRatio(window, width, height);

            libqb_log_trace("Window aspect ratio set to %d:%d", width, height);
        } else {
            libqb_log_error("Window not created, cannot set aspect ratio");
        }
    }

    void WindowSetSizeLimits(int minWidth, int minHeight, int maxWidth, int maxHeight) {
        windowMinWidth = minWidth;
        windowMinHeight = minHeight;
        windowMaxWidth = maxWidth;
        windowMaxHeight = maxHeight;

        if (window != nullptr) {
            // GLFW keeps native limits including those used when leaving fullscreen.
#if defined(QB64_WINDOWS)
            auto [sx, sy] = WindowedClientScale();
            if ((winDpiChangeDepth || winProgramResizeActive) && usesDpiScaledClient) {
                // Restore limits using the final native content scale, without
                // changing the published scale early: SyncWinDpiSize must still
                // detect a DPI-only change when it commits the new geometry.
                float xScale = 1.0f, yScale = 1.0f;
                glfwGetWindowContentScale(window, &xScale, &yScale);
                sx = std::isfinite(xScale) && xScale > 0.0f ? xScale : 1.0f;
                sy = std::isfinite(yScale) && yScale > 0.0f ? yScale : 1.0f;
            }
#else
            const auto [sx, sy] = WindowedClientScale();
#endif
            const auto minWidthScreen = (windowMinWidth < 0 ? GLFW_DONT_CARE : ScaleClientDimension(windowMinWidth, sx));
            const auto minHeightScreen = (windowMinHeight < 0 ? GLFW_DONT_CARE : ScaleClientDimension(windowMinHeight, sy));
            const auto maxWidthScreen = (windowMaxWidth < 0 ? GLFW_DONT_CARE : ScaleClientDimension(windowMaxWidth, sx));
            const auto maxHeightScreen = (windowMaxHeight < 0 ? GLFW_DONT_CARE : ScaleClientDimension(windowMaxHeight, sy));

            glfwSetWindowSizeLimits(window, minWidthScreen, minHeightScreen, maxWidthScreen, maxHeightScreen);

            libqb_log_trace("Window size limits set to (%d, %d) to (%d, %d)", minWidthScreen, minHeightScreen, maxWidthScreen, maxHeightScreen);
        } else {
            libqb_log_trace("Window not created; cached size limits (%d, %d) to (%d, %d)", windowMinWidth, windowMinHeight, windowMaxWidth, windowMaxHeight);
        }
    }

    void WindowSetMinimumSizeLimits(int minWidth, int minHeight) {
        WindowSetSizeLimits(minWidth, minHeight, windowMaxWidth, windowMaxHeight);
    }

    void WindowSetMaximumSizeLimits(int maxWidth, int maxHeight) {
        WindowSetSizeLimits(windowMinWidth, windowMinHeight, maxWidth, maxHeight);
    }

    void WindowSetShouldClose(bool shouldClose) const {
        if (window != nullptr) {
            glfwSetWindowShouldClose(window, static_cast<int>(shouldClose));

            libqb_log_trace("Window should close set to %s", shouldClose ? "true" : "false");
        } else {
            libqb_log_error("Window not created, cannot set should close");
        }
    }

    void WindowSwapBuffers() const {
        if (window != nullptr) {
#if defined(QB64_WINDOWS)
            // GLFW's unmodified swap function targets its parent DC. Present
            // the drawable actually used for rendering when libqb owns one.
            if (winSurface.Active()) {
                winSurface.Swap();
                return;
            }
#endif
            glfwSwapBuffers(window);
        } else {
            libqb_log_error("Window not created, cannot swap buffers");
        }
    }

    void WindowRefresh(bool damage = false) {
        if (!windowRefreshFunction || isWindowHidden || isWindowMinimized)
            return;

#if defined(QB64_WINDOWS)
        // Restoring native limits can synchronously cause paint notifications.
        // Keep the request, but do not render with half-committed DPI geometry.
        if (winDpiChangeDepth || winProgramResizeActive) {
            isWindowRefreshPending = true;
            return;
        }
#endif
        // Expose and resize notifications can be nested while rendering, e.g.
        // from a native modal loop. Do not draw recursively. Retain a nested
        // damage request for the next idle render or for Win32's move loop.
        if (isWindowRefreshing) {
            isWindowRefreshPending |= damage;
            return;
        }
#if defined(QB64_WINDOWS)
        if (!winSurface.Bind())
            return;
#endif
        isWindowRefreshing = true;
        isWindowDamageRefresh = damage || isWindowRefreshPending;
        isWindowRefreshPending = false;
        windowRefreshFunction();
        isWindowDamageRefresh = false;
        isWindowRefreshing = false;
#if defined(QB64_WINDOWS)
        if (isWindowRefreshPending)
            winSurface.RequestRefresh();
#endif
    }

#if defined(QB64_WINDOWS)
    void FlushWinCenter() {
        if (!winCenterPending)
            return;
        if (!window || glfwGetWindowMonitor(window) || glfwGetWindowAttrib(window, GLFW_MAXIMIZED) == GLFW_TRUE ||
            glfwGetWindowAttrib(window, GLFW_ICONIFIED) == GLFW_TRUE) {
            winCenterPending = false;
            return;
        }

        // Never move during a synchronous native resize/DPI transaction.
        if (winProgramResizeActive || winDpiChangeDepth || isWindowRefreshing)
            return;
        const bool expired = std::chrono::steady_clock::now() >= winCenterDeadline;
        if (!expired && !qb64_win_center_frame_ready(winCenterFrameWidth, winCenterFrameHeight))
            return;

        // One shot, including failure or a frame that never reaches display.
        winCenterPending = false;
        const HWND hwnd = glfwGetWin32Window(window);
        if (!hwnd)
            return;
        RECT frame = {};
        MONITORINFO info = {};
        info.cbSize = sizeof(info);
        const HMONITOR target = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        if (!target || !GetMonitorInfoW(target, &info) || !GetWindowRect(hwnd, &frame))
            return;

        // Use the real outer Win32 rectangle, not the logical BASIC client
        // or the framebuffer. Both native rectangles are in the same desktop
        // coordinate space (including negative monitor origins). No extra DPI
        // conversion is needed. The native frame includes the resize borders.
        const auto width = int64_t(frame.right) - frame.left;
        const auto height = int64_t(frame.bottom) - frame.top;
        const auto workWidth = int64_t(info.rcWork.right) - info.rcWork.left;
        const auto workHeight = int64_t(info.rcWork.bottom) - info.rcWork.top;
        if (width <= 0 || height <= 0 || workWidth <= 0 || workHeight <= 0)
            return;
        const int x = static_cast<int>(info.rcWork.left + (workWidth - width) / 2);
        const int y = static_cast<int>(info.rcWork.top + (workHeight - height) / 2);

        // Same move flags as GLFW's Win32 implementation, but the position is
        // already that of the native outer frame. Avoid converting it back to
        // a client origin using guessed decoration sizes. GLFW still receives
        // the normal WM_MOVE / WM_DPICHANGED notifications.
        const bool moved = SetWindowPos(hwnd, nullptr, x, y, 0, 0, SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOSIZE) != FALSE;
        libqb_log_trace("Windows center applied: workarea %ld,%ld %lldx%lld, frame %lldx%lld, target %d,%d, timeout=%d, moved=%d",
                        static_cast<long>(info.rcWork.left), static_cast<long>(info.rcWork.top), static_cast<long long>(workWidth),
                        static_cast<long long>(workHeight), static_cast<long long>(width), static_cast<long long>(height), x, y,
                        static_cast<int>(expired), static_cast<int>(moved));
    }
#endif

#if defined(QB64_MACOSX)
    void FlushMacCenter() {
        if (!macCenterPending)
            return;
        if (!window || glfwGetWindowMonitor(window) || glfwGetWindowAttrib(window, GLFW_MAXIMIZED) == GLFW_TRUE ||
            glfwGetWindowAttrib(window, GLFW_ICONIFIED) == GLFW_TRUE) {
            macCenterPending = false;
            return;
        }
        const bool expired = std::chrono::steady_clock::now() >= macCenterDeadline;
        if (!expired && !qb64_mac_center_frame_ready(macCenterFrameWidth, macCenterFrameHeight))
            return;
        macCenterPending = false;

        // Cocoa: GLFW screen coordinates are points on every display, so no DPI
        // conversion. The work area (NSScreen.visibleFrame) excludes the menu
        // bar and Dock, so its ORIGIN matters too, not only its size. Window
        // position/size are the content rect; add the title bar (frame top).
        monitor = WindowGetCurrentMonitorInfo();
        if (!monitor)
            return;
        int ax = 0, ay = 0, aw = 0, ah = 0;
        glfwGetMonitorWorkarea(monitor, &ax, &ay, &aw, &ah);
        int left = 0, top = 0, right = 0, bottom = 0;
        glfwGetWindowFrameSize(window, &left, &top, &right, &bottom);
        int ww = 0, wh = 0;
        glfwGetWindowSize(window, &ww, &wh);
        if (aw <= 0 || ah <= 0 || ww <= 0 || wh <= 0)
            return;
        const int x = ax + (aw - (ww + left + right)) / 2 + left;
        const int y = ay + (ah - (wh + top + bottom)) / 2 + top;
        glfwSetWindowPos(window, x, y);
        libqb_log_trace("macOS center applied: workarea %d,%d %dx%d, client %dx%d, frame LTRB %d,%d,%d,%d, target %d,%d, timeout=%d", ax, ay, aw,
                        ah, ww, wh, left, top, right, bottom, x, y, static_cast<int>(expired));
    }
#endif

#if defined(QB64_LINUX)
    struct X11CenterRect {
        int x = 0, y = 0, width = 0, height = 0;
    };

    // X11 coordinates are root-window pixels, not necessarily physical mode
    // pixels. In particular XRandR transforms can change the monitor extent
    // without changing either its mode or the Xft DPI/content-scale hint.
    static X11CenterRect X11CenterIntersection(const X11CenterRect &a, const X11CenterRect &b) {
        const int64_t left = std::max<int64_t>(a.x, b.x), top = std::max<int64_t>(a.y, b.y);
        const int64_t right = std::min(int64_t(a.x) + a.width, int64_t(b.x) + b.width);
        const int64_t bottom = std::min(int64_t(a.y) + a.height, int64_t(b.y) + b.height);
        if (right <= left || bottom <= top)
            return {};
        return {static_cast<int>(left), static_cast<int>(top), static_cast<int>(right - left), static_cast<int>(bottom - top)};
    }

    // Xlib represents format-32 property items as unsigned longs, even on LP64.
    // Fetch only the requested items, validate their type and always free data.
    static bool X11CenterReadCardinals(Display *display, Window root, const char *name, long offset, long count, unsigned long *values) {
        const Atom property = XInternAtom(display, name, True);
        if (property == None)
            return false;
        Atom type = None;
        int format = 0;
        unsigned long items = 0, remaining = 0;
        unsigned char *data = nullptr;
        const int status = XGetWindowProperty(display, root, property, offset, count, False, XA_CARDINAL, &type, &format, &items, &remaining, &data);
        const bool valid = status == Success && type == XA_CARDINAL && format == 32 && items == static_cast<unsigned long>(count) && data;
        if (valid) {
            const auto *words = reinterpret_cast<const unsigned long *>(data);
            for (long i = 0; i < count; ++i)
                values[i] = words[i] & 0xffffffffUL;
        }
        if (data)
            XFree(data);
        return valid;
    }

    // Query the current desktop's EWMH work area independently of GLFW: its
    // X11 implementation has already clipped the work area to the untransformed
    // video-mode rectangle, so scaling that result would also scale panel sizes.
    static X11CenterRect X11CenterWorkArea(Display *display, Window root, X11CenterRect area) {
        unsigned long desktop = 0, values[4] = {};
        if (X11CenterReadCardinals(display, root, "_NET_CURRENT_DESKTOP", 0, 1, &desktop) &&
            desktop <= static_cast<unsigned long>(std::numeric_limits<int32_t>::max() / 4) &&
            X11CenterReadCardinals(display, root, "_NET_WORKAREA", static_cast<long>(desktop * 4), 4, values) &&
            values[2] > 0 && values[2] <= static_cast<unsigned long>(std::numeric_limits<int>::max()) &&
            values[3] > 0 && values[3] <= static_cast<unsigned long>(std::numeric_limits<int>::max())) {
            const X11CenterRect work{static_cast<int32_t>(values[0]), static_cast<int32_t>(values[1]), static_cast<int>(values[2]),
                                     static_cast<int>(values[3])};
            const auto clipped = X11CenterIntersection(area, work);
            if (clipped.width > 0 && clipped.height > 0)
                return clipped;
        }
        // Non-EWMH WMs or invalid/stale properties: retain monitor geometry.
        return area;
    }

    X11CenterRect X11CenterGetWorkArea(int ww, int wh, GLFWwindow *forWindow = nullptr, GLFWmonitor *forMonitor = nullptr) {
        GLFWwindow *window = forWindow ? forWindow : this->window;    // multi-window: any window
        GLFWmonitor *monitor = forWindow ? forMonitor : this->monitor; // and its monitor
        X11CenterRect fallback;
        if (monitor)
            glfwGetMonitorWorkarea(monitor, &fallback.x, &fallback.y, &fallback.width, &fallback.height);
        auto *display = glfwGetX11Display();
        if (!display)
            return fallback;
        const Window root = DefaultRootWindow(display);
        X11CenterRect rootArea;
        XWindowAttributes rootAttrs{};
        if (XGetWindowAttributes(display, root, &rootAttrs))
            rootArea = {0, 0, rootAttrs.width, rootAttrs.height};

        int count = 0;
        auto **glfwMonitors = glfwGetMonitors(&count);
        X11CenterRect selected, best;
        int matched = 0;
        int64_t bestOverlap = 0;
        X11CenterRect client{0, 0, ww, wh};
        glfwGetWindowPos(window, &client.x, &client.y);
        int major = 0, minor = 0;
        if (glfwMonitors && count > 0 && XRRQueryVersion(display, &major, &minor) && (major > 1 || (major == 1 && minor >= 5))) {
            int nativeCount = 0;
            if (auto *native = XRRGetMonitors(display, root, True, &nativeCount)) {
                for (int i = 0; i < count; ++i) {
                    const RROutput output = glfwGetX11Monitor(glfwMonitors[i]);
                    if (output == None)
                        continue;
                    for (int j = 0; j < nativeCount; ++j) {
                        const auto &info = native[j];
                        // A manually grouped monitor may span several outputs.
                        // Do not mistake its rectangle for a single GLFW output.
                        if (info.noutput != 1 || !info.outputs || info.outputs[0] != output || info.width <= 0 || info.height <= 0)
                            continue;
                        X11CenterRect candidate{info.x, info.y, info.width, info.height};
                        if (rootArea.width > 0 && rootArea.height > 0) {
                            candidate = X11CenterIntersection(candidate, rootArea);
                            if (candidate.width <= 0 || candidate.height <= 0)
                                continue;
                        }
                        ++matched;
                        if (glfwMonitors[i] == monitor)
                            selected = candidate;
                        const auto overlap = X11CenterIntersection(client, candidate);
                        const int64_t pixels = int64_t(overlap.width) * overlap.height;
                        if (pixels > bestOverlap || (pixels > 0 && pixels == bestOverlap && glfwMonitors[i] == monitor)) {
                            best = candidate;
                            bestOverlap = pixels;
                        }
                        break;
                    }
                }
                XRRFreeMonitors(native);
            }
        }

        // Use the transformed rectangles to select the monitor only when every
        // GLFW output was resolved. Otherwise preserve Step 01's monitor choice.
        const char *source = "RandR";
        if (matched == count && bestOverlap > 0)
            selected = best;
        if (selected.width <= 0 || selected.height <= 0) {
            // With a single GLFW monitor the root extent is a useful fallback;
            // never center on the entire virtual desktop of a multi-monitor setup.
            if (count == 1 && rootArea.width > 0 && rootArea.height > 0) {
                selected = rootArea;
                source = "root";
            } else {
                libqb_log_trace("X11 center geometry: GLFW fallback %d,%d %dx%d (RandR matched %d/%d)", fallback.x, fallback.y, fallback.width,
                                fallback.height, matched, count);
                return fallback;
            }
        }
        const auto area = X11CenterWorkArea(display, root, selected);
        float sx = 1.0f, sy = 1.0f;
        glfwGetWindowContentScale(window, &sx, &sy);
        libqb_log_trace("X11 center geometry: %s %d,%d %dx%d, root %dx%d, GLFW %d,%d %dx%d, work %d,%d %dx%d, content scale %.3f,%.3f, matched %d/%d",
                        source, selected.x, selected.y, selected.width, selected.height, rootArea.width, rootArea.height, fallback.x, fallback.y,
                        fallback.width, fallback.height, area.x, area.y, area.width, area.height, sx, sy, matched, count);
        return area;
    }

    struct X11CenterFrame {
        int left = 0, top = 0, right = 0, bottom = 0;
    };

    // EWMH frame extents are distances from the client rectangle to the
    // outer window frame, in X11 root-coordinate units. Read the property
    // directly so an unmapped window cannot block the owner thread inside
    // GLFW's _NET_REQUEST_FRAME_EXTENTS wait. A missing property is distinct
    // from a valid zero-sized frame (e.g. a borderless window).
    bool X11CenterGetFrame(X11CenterFrame &frame, GLFWwindow *forWindow = nullptr) const {
        GLFWwindow *window = forWindow ? forWindow : this->window; // multi-window: any window
        frame = {};
        if (glfwGetWindowAttrib(window, GLFW_DECORATED) != GLFW_TRUE)
            return true;
        auto *display = glfwGetX11Display();
        if (!display)
            return false;
        const Window nativeWindow = glfwGetX11Window(window);
        unsigned long values[4] = {};
        if (!nativeWindow || !X11CenterReadCardinals(display, nativeWindow, "_NET_FRAME_EXTENTS", 0, 4, values))
            return false;
        for (auto extent : values) {
            if (extent > static_cast<unsigned long>(std::numeric_limits<int>::max()))
                return false;
        }
        // EWMH property order is left, right, top, bottom.
        frame = {static_cast<int>(values[0]), static_cast<int>(values[2]), static_cast<int>(values[1]), static_cast<int>(values[3])};
        return true;
    }

    // Center the complete decorated frame, then translate the result back to
    // the client origin expected by glfwSetWindowPos (X11 StaticGravity).
    // Keep the Step 02 monitor/work-area geometry unchanged. Frame extents
    // already use the same units; multiplying them by DPI would be incorrect.
    static std::pair<int, int> X11CenterClientPosition(const X11CenterRect &area, int ww, int wh, const X11CenterFrame &frame) {
        const int64_t outerWidth = int64_t(ww) + frame.left + frame.right;
        const int64_t outerHeight = int64_t(wh) + frame.top + frame.bottom;
        const int64_t x = int64_t(area.x) + (int64_t(area.width) - outerWidth) / 2 + frame.left;
        const int64_t y = int64_t(area.y) + (int64_t(area.height) - outerHeight) / 2 + frame.top;
        const auto clampCoordinate = [](int64_t value) {
            return static_cast<int>(std::clamp<int64_t>(value, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()));
        };
        return {clampCoordinate(x), clampCoordinate(y)};
    }

    void FlushX11Center() {
        if (!x11CenterPending)
            return;
        if (!window || glfwGetPlatform() != GLFW_PLATFORM_X11 || glfwGetWindowMonitor(window) ||
            glfwGetWindowAttrib(window, GLFW_MAXIMIZED) == GLFW_TRUE || glfwGetWindowAttrib(window, GLFW_ICONIFIED) == GLFW_TRUE) {
            x11CenterPending = false;
            return;
        }

        const auto now = std::chrono::steady_clock::now();
        const bool expired = now >= x11CenterDeadline;
        // The frame dimensions are captured by BASIC when _MIDDLE is issued.
        // They are not the window dimensions in manual-resize modes. Only wait
        // for the frame to be consumed; do not force a native resize here.
        if (!expired && !qb64_x11_center_frame_ready(x11CenterFrameWidth, x11CenterFrameHeight))
            return;

        int ww = 0, wh = 0;
        glfwGetWindowSize(window, &ww, &wh);
        if (x11CenterResizePending) {
            if ((ww == x11CenterResizeWidth && wh == x11CenterResizeHeight) || now >= x11CenterResizeDeadline)
                x11CenterResizePending = false;
            else if (!expired)
                return;
        }

        if (ww <= 0 || wh <= 0) {
            x11CenterPending = false;
            return;
        }

        X11CenterFrame frame;
        const bool frameKnown = X11CenterGetFrame(frame);
        // A visible decorated window may not yet have received its frame
        // extents from the WM. Reuse the existing bounded one-shot deadline,
        // without blocking event processing or extending the timeout. A hidden
        // window or a WM without EWMH support retains client-only centering
        // if no frame geometry is available.
        if (!frameKnown && !expired && glfwGetWindowAttrib(window, GLFW_VISIBLE) == GLFW_TRUE)
            return;

        // Do not turn _MIDDLE into a persistent window-centering policy. The
        // timeout is a bounded fallback for WM-adjusted or unpresented sizes.
        x11CenterPending = false;
        const auto area = X11CenterGetWorkArea(ww, wh);
        const int mx = area.x, my = area.y, mw = area.width, mh = area.height;
        if (mw <= 0 || mh <= 0)
            return;
        const auto [x, y] = X11CenterClientPosition(area, ww, wh, frame);
        glfwSetWindowPos(window, x, y);
        libqb_log_trace("X11 center applied: workarea %d,%d %dx%d, client %dx%d, target %d,%d, timeout=%d, frame LTRB %d,%d,%d,%d, known=%d",
                        mx, my, mw, mh, ww, wh, x, y, static_cast<int>(expired), frame.left, frame.top, frame.right, frame.bottom,
                        static_cast<int>(frameKnown));
    }

    // A decoration drag is handled by the window manager, not by GLFW's
    // client-area mouse callback. XQueryPointer sees the physical button even
    // during the WM's grab. Combine it with a real size notification and the
    // absence of a client press; a held button alone is not a resize gesture.
    bool X11CanTrackResize() const {
        return window && glfwGetPlatform() == GLFW_PLATFORM_X11 && qb64_x11_manual_resize_enabled() && !glfwGetWindowMonitor(window) &&
               glfwGetWindowAttrib(window, GLFW_VISIBLE) == GLFW_TRUE && glfwGetWindowAttrib(window, GLFW_RESIZABLE) == GLFW_TRUE &&
               glfwGetWindowAttrib(window, GLFW_MAXIMIZED) == GLFW_FALSE && glfwGetWindowAttrib(window, GLFW_ICONIFIED) == GLFW_FALSE;
    }

    bool X11ExternalButtonHeld() const {
        // GLFW tracks presses delivered to this client (including a drag that
        // started inside and then crossed its edge). Those must not delay WIDTH
        // or SCREEN. Sticky mouse buttons are not enabled by libqb.
        if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS)
            return false;
        auto *dpy = glfwGetX11Display();
        const auto xid = glfwGetX11Window(window);
        if (!dpy || !xid)
            return false;
        ::Window root = 0, child = 0;
        int rootX = 0, rootY = 0, localX = 0, localY = 0;
        unsigned int mask = 0;
        // Fail open if X11 cannot report the pointer (e.g. another X screen).
        return XQueryPointer(dpy, xid, &root, &child, &rootX, &rootY, &localX, &localY, &mask) != 0 && (mask & Button1Mask) != 0;
    }

    void ResetX11InteractiveResize() {
        x11InteractiveResize = false;
        x11DeferredFrameResize = false;
        x11SizeRequestPending = false;
    }

    void ObserveX11InteractiveResize(int width, int height) {
        if (glfwGetPlatform() != GLFW_PLATFORM_X11 || (width == windowWidth && height == windowHeight))
            return;
        // A matching native reply to the last explicit request is not evidence
        // of a user drag. Consume this hint on the first real size notification;
        // WM-adjusted sizes need not match the requested geometry exactly.
        const bool requested = x11SizeRequestPending && width == x11RequestedWidth && height == x11RequestedHeight;
        x11SizeRequestPending = false;
        if (!X11CanTrackResize()) {
            ResetX11InteractiveResize();
            return;
        }
        if (!requested && !x11InteractiveResize && X11ExternalButtonHeld())
            x11InteractiveResize = true;
    }

    bool DeferX11InteractiveFrameResize() {
        if (!x11InteractiveResize || !X11CanTrackResize() || !X11ExternalButtonHeld())
            return false;
        x11DeferredFrameResize = true;
        return true;
    }

    void FlushX11DeferredFrameResize() {
        if (!x11InteractiveResize)
            return;
        if (!X11CanTrackResize()) {
            ResetX11InteractiveResize();
            return;
        }
        if (X11ExternalButtonHeld())
            return;
        // Clear before applying: refresh may re-enter frame handling. The
        // release handler uses current frame geometry, not an old request.
        const bool apply = x11DeferredFrameResize;
        ResetX11InteractiveResize();
        if (apply)
            qb64_apply_deferred_frame_resize();
    }

    // Step 5: one X11 refresh request collector for size, framebuffer and Expose.
    // Only the Expose path supplies damage=true; resize must not clear it.
    void QueueX11Refresh(bool damage) {
        x11ResizeRefreshPending = true;
        if (damage)
            x11DamageRefreshPending = true;
    }

    // Step 5: keep the Step 4 event-batch boundary and clear-before-repaint order.
    void FlushX11Refresh() {
        if (!x11ResizeRefreshPending)
            return;

        const bool damage = x11DamageRefreshPending;
        x11ResizeRefreshPending = false;
        x11DamageRefreshPending = false;
        WindowRefresh(damage);
    }
#endif

    bool WindowIsDamageRefresh() const {
        return isWindowDamageRefresh;
    }

    [[nodiscard]] const void *WindowGetNativeHandle(int32_t type) const {
        if (window != nullptr) {
            return NativeHandleOf(window, type);
        } else {
            libqb_log_error("Window not created, cannot get handle");
        }

        return nullptr;
    }

    static const void *NativeHandleOf(GLFWwindow *window, int32_t type) {
        {
            switch (type) {
            case 1:
#if defined(QB64_WINDOWS)
                return reinterpret_cast<const void *>(GetDC(glfwGetWin32Window(window)));
#elif defined(QB64_MACOSX)
                return reinterpret_cast<const void *>(glfwGetCocoaView(window));
#else
                return reinterpret_cast<const void *>(glfwGetX11Display());
#endif

            case 2:
#if defined(QB64_WINDOWS)
                return reinterpret_cast<const void *>(glfwGetWGLContext(window));
#elif defined(QB64_MACOSX)
                return reinterpret_cast<const void *>(glfwGetNSGLContext(window));
#else
                return reinterpret_cast<const void *>(glfwGetGLXContext(window));
#endif

            case 3:
#if defined(QB64_LINUX)
                return reinterpret_cast<const void *>(glfwGetGLXWindow(window));
#else
                return nullptr;
#endif

            default:
#if defined(QB64_WINDOWS)
                return reinterpret_cast<const void *>(glfwGetWin32Window(window));
#elif defined(QB64_MACOSX)
                return reinterpret_cast<const void *>(glfwGetCocoaWindow(window));
#else
                return reinterpret_cast<const void *>(glfwGetX11Window(window));
#endif
            }
        }
    }

    void WindowSetCloseFunction(GLUTEmu_CallbackWindowClose function) {
        if (window != nullptr) {
            windowCloseFunction = function;

            glfwSetWindowCloseCallback(window, [](GLFWwindow *win) {
                auto *instance = reinterpret_cast<GLUTEmu *>(glfwGetWindowUserPointer(win));
                // multi-window: the main window's close box works as in a program with one window (plain _EXIT = _EXIT(0)),
                // even while other windows are open
                if (instance->windowCloseFunction) {
                    instance->windowCloseFunction();
                }
            });

            libqb_log_trace("Window close function set: %p", function);
        } else {
            libqb_log_error("Window not created, cannot set close function");
        }
    }

    void WindowSetResizedFunction(GLUTEmu_CallbackWindowResized function) {
        if (window != nullptr) {
            windowResizedFunction = function;

            // We are already listening for window size changes, but send the new size to the callback immediately
            if (windowResizedFunction != nullptr) {
                windowResizedFunction(windowWidth, windowHeight);
            }

            libqb_log_trace("Window resize function set: %p", function);
        } else {
            libqb_log_error("Window not created, cannot set resize function");
        }
    }

    void WindowSetFramebufferResizedFunction(GLUTEmu_CallbackWindowFramebufferResized function) {
        if (window != nullptr) {
            windowFramebufferResizedFunction = function;

            // We are already listening for framebuffer size changes, but send the new size to the callback immediately
            if (windowFramebufferResizedFunction != nullptr) {
                windowFramebufferResizedFunction(framebufferWidth, framebufferHeight);
            }

            libqb_log_trace("Window framebuffer resize function set: %p", function);
        } else {
            libqb_log_error("Window not created, cannot set framebuffer resize function");
        }
    }

    void WindowSetMaximizedFunction(GLUTEmu_CallbackWindowMaximized function) {
        if (window != nullptr) {
            windowMaximizedFunction = function;

            // We are already listening for window maximization changes

            libqb_log_trace("Window maximized function set: %p", function);
        } else {
            libqb_log_error("Window not created, cannot set maximized function");
        }
    }

    void WindowSetMinimizedFunction(GLUTEmu_CallbackWindowMinimized function) {
        if (window != nullptr) {
            windowMinimizedFunction = function;

            // We are already listening for window minimization changes

            libqb_log_trace("Window minimized function set: %p", function);
        } else {
            libqb_log_error("Window not created, cannot set minimized function");
        }
    }

    void WindowSetFocusedFunction(GLUTEmu_CallbackWindowFocused function) {
        if (window != nullptr) {
            windowFocusedFunction = function;

            // We are already listening for window focus changes

            libqb_log_trace("Window focused function set: %p", function);

            mwReportedFocus = WindowIsFocused();
            if (windowFocusedFunction) {
                windowFocusedFunction(mwReportedFocus);
            }
        } else {
            libqb_log_error("Window not created, cannot set focused function");
        }
    }

    void WindowSetRefreshFunction(GLUTEmu_CallbackWindowRefresh function) {
        if (window != nullptr) {
            windowRefreshFunction = function;

            glfwSetWindowRefreshCallback(window, [](GLFWwindow *win) {
                auto *instance = reinterpret_cast<GLUTEmu *>(glfwGetWindowUserPointer(win));
#if defined(QB64_LINUX)
                if (glfwGetPlatform() == GLFW_PLATFORM_X11) {
                    // Coalesce X11 Expose with ConfigureNotify too. Both can
                    // otherwise synchronously swap inside the same event batch.
                    instance->QueueX11Refresh(true);
                    return;
                }
#endif
                instance->WindowRefresh(true);
            });

            libqb_log_trace("Display function set: %p", function);
        } else {
            libqb_log_error("Window not created, cannot set refresh function");
        }
    }

    void WindowSetIdleFunction(GLUTEmu_CallbackWindowIdle function) {
        if (window != nullptr) {
            windowIdleFunction = function;

            libqb_log_trace("Idle function set: %p", function);
        } else {
            libqb_log_error("Window not created, cannot set idle function");
        }
    }

    void SystemSetPollFunction(GLUTEmu_CallbackSystemPoll callback) {
        systemPollFunction = callback;
    }

    void KeyboardSetButtonFunction(GLUTEmu_CallbackKeyboardButton function) {
        if (window != nullptr) {
            keyboardButtonFunction = function;

            // We are already listening for keyboard events

            libqb_log_trace("Keyboard function set: %p", function);
        } else {
            libqb_log_error("Window not created, cannot set keyboard function");
        }
    }

    void KeyboardSetCharacterFunction(GLUTEmu_CallbackKeyboardCharacter function) {
        if (window != nullptr) {
            keyboardCharacterFunction = function;

            glfwSetCharModsCallback(window, [](GLFWwindow *win, unsigned int codepoint, int mods) {
                auto *instance = reinterpret_cast<GLUTEmu *>(glfwGetWindowUserPointer(win));
                instance->MultiKeyEvent(0, true, GLUTEmu_KeyboardKey::Unknown, 0, GLUTEmu_ButtonAction::Pressed, mods, static_cast<char32_t>(codepoint));
            });

            libqb_log_trace("Keyboard char function set: %p", function);
        } else {
            libqb_log_error("Window not created, cannot set keyboard char function");
        }
    }

    [[nodiscard]] bool KeyboardIsKeyModifierSet(GLUTEmu_KeyboardKeyModifier modifier) const {
        return (keyboardModifiers & modifier) != 0;
    }

    bool KeyboardToggleLockKeyState(GLUTEmu_KeyboardKeyModifier lockKey) {
#ifdef QB64_WINDOWS
        static constexpr uint8_t KeyboardLockScanCode = 0x45;

        switch (lockKey) {
        case GLUTEmu_KeyboardKeyModifier::CapsLock:
            keybd_event(VK_CAPITAL, KeyboardLockScanCode, KEYEVENTF_EXTENDEDKEY | 0, 0);
            keybd_event(VK_CAPITAL, KeyboardLockScanCode, KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP, 0);
            break;
        case GLUTEmu_KeyboardKeyModifier::NumLock:
            keybd_event(VK_NUMLOCK, KeyboardLockScanCode, KEYEVENTF_EXTENDEDKEY | 0, 0);
            keybd_event(VK_NUMLOCK, KeyboardLockScanCode, KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP, 0);
            break;
        case GLUTEmu_KeyboardKeyModifier::ScrollLock:
            keybd_event(VK_SCROLL, KeyboardLockScanCode, KEYEVENTF_EXTENDEDKEY | 0, 0);
            keybd_event(VK_SCROLL, KeyboardLockScanCode, KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP, 0);
            break;
        default:
            libqb_log_warn("Invalid lock key specified for toggling: %d", int(lockKey));
            return false;
        }

        return true;

#else

        if (lockKey != GLUTEmu_KeyboardKeyModifier::CapsLock && lockKey != GLUTEmu_KeyboardKeyModifier::NumLock &&
            lockKey != GLUTEmu_KeyboardKeyModifier::ScrollLock) {
            libqb_log_warn("Invalid lock key specified for toggling: %d", int(lockKey));
            return false;
        }

        libqb_log_warn("Toggling lock key state is not supported on this platform");

#endif

        return false;
    }

    const char *KeyboardGetKeyName(GLUTEmu_KeyboardKey key, int scancode) const {
        if (window != nullptr) {
            return glfwGetKeyName(static_cast<int>(key), scancode);
        } else {
            libqb_log_error("Window not created, cannot get key name");
        }

        return nullptr;
    }

    bool MouseSetStandardCursor(GLUTEmu_MouseStandardCursor style) {
        if (window != nullptr) {
            if (cursor != nullptr) {
                glfwDestroyCursor(cursor);
                cursor = nullptr;
                libqb_log_trace("Mouse cursor freed");
            }

            cursor = glfwCreateStandardCursor(static_cast<int>(style));
            if (cursor != nullptr) {
                glfwSetCursor(window, cursor);

                libqb_log_trace("Mouse cursor set to standard style %d", int(style));

                return true;
            } else {
                libqb_log_error("Failed to set standard cursor of style %d", int(style));
            }
        } else {
            libqb_log_error("Window not created, cannot set mouse cursor");
        }

        return false;
    }

    bool MouseSetCustomCursor(int32_t imageHandle, int hotspotX, int hotspotY) {
        if (window != nullptr) {
            if (!Image_IsHandleValid(imageHandle)) {
                libqb_log_warn("Invalid image handle provided, attempting to set default cursor");
                return MouseSetStandardCursor(GLUTEmu_MouseStandardCursor::Arrow);
            }

            auto img = Image_GetDescriptor(imageHandle);
            if (img == nullptr || img->text || img->width <= 0 || img->height <= 0) {
                libqb_log_error("Invalid image handle provided for custom cursor: %d", imageHandle);
                error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
                return false;
            }

            if (hotspotX < 0 || hotspotY < 0 || hotspotX >= img->width || hotspotY >= img->height) {
                libqb_log_error("Invalid cursor hotspot (%d, %d) for image dimensions (%d, %d)", hotspotX, hotspotY, int(img->width), int(img->height));
                error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
                return false;
            }

            std::vector<uint32_t> imgConvertedData(img->width * img->height);
            GLFWimage cursorImage;

            libqb_log_trace("Converting custom cursor image to 32bpp RGBA format");
            cursorImage.pixels = image_convert_to_32bpp_rgba(img, imgConvertedData);
            cursorImage.width = img->width;
            cursorImage.height = img->height;

            if (cursor != nullptr) {
                glfwDestroyCursor(cursor);
                cursor = nullptr;
                libqb_log_trace("Mouse cursor freed");
            }

            cursor = glfwCreateCursor(&cursorImage, hotspotX, hotspotY);
            if (cursor != nullptr) {
                glfwSetCursor(window, cursor);

                libqb_log_trace("Mouse cursor set to custom image (handle: %d, hotspot: (%d, %d))", imageHandle, hotspotX, hotspotY);

                return true;
            } else {
                libqb_log_error("Failed to set custom cursor with image handle %d", imageHandle);
            }
        } else {
            libqb_log_error("Window not created, cannot set custom mouse cursor");
        }

        return false;
    }

    void MouseSetCursorMode(GLUTEnum_MouseCursorMode mode) {
        if (window != nullptr) {
            glfwSetInputMode(window, GLFW_CURSOR, static_cast<int>(mode));
            cursorMode = GLUTEnum_MouseCursorMode(glfwGetInputMode(window, GLFW_CURSOR));

            libqb_log_trace("Mouse cursor mode set to %d", int(mode));
        } else {
            libqb_log_error("Window not created, cannot set mouse cursor mode");
        }
    }

    [[nodiscard]] GLUTEnum_MouseCursorMode MouseGetCursorMode() const {
        return cursorMode;
    }

    void MouseMove(double x, double y) {
        if (window != nullptr) {
            // Disabled mode has a virtual/raw cursor. Keep its units, including
            // warp suppression, independent of screen DPI.
            if (glfwGetInputMode(window, GLFW_CURSOR) != GLFW_CURSOR_DISABLED) {
                const auto [sx, sy] = WindowClientScale();
                x *= sx;
                y *= sy;
            }
            glfwSetCursorPos(window, x, y);

            libqb_log_trace("Mouse moved to (%f, %f)", x, y);
        } else {
            libqb_log_error("Window not created, cannot move mouse");
        }
    }

    void MouseSetPositionFunction(GLUTEmu_CallbackMousePosition function) {
        if (window != nullptr) {
            mousePositionFunction = function;

            glfwSetCursorPosCallback(window, [](GLFWwindow *win, double xPos, double yPos) {
                auto *instance = reinterpret_cast<GLUTEmu *>(glfwGetWindowUserPointer(win));

#ifdef QB64_MACOSX
                // GLFW_HACK: macOS misses "cursor entered" events: on startup, when the cursor moved in while another
                // window had focus, and when the window grows or moves under a cursor that had left it (for example,
                // a program resizing its own window). Without that event, mouse movement inside the window is ignored.
                // So whenever the cursor moves inside the window, report it as inside.
                if (instance->mouseNotifyFunction && xPos >= 0.0 && xPos < instance->windowWidth && yPos >= 0.0 && yPos < instance->windowHeight &&
                    glfwGetWindowAttrib(win, GLFW_HOVERED) == GLFW_TRUE) {
                    instance->mouseNotifyFunction(xPos, yPos, true);
                }
#endif

                if (instance->mousePositionFunction) {
                    instance->cursorMode = GLUTEnum_MouseCursorMode(glfwGetInputMode(win, GLFW_CURSOR));
                    const auto [x, y] = instance->LogicalCursorPosition(xPos, yPos);
                    instance->mousePositionFunction(x, y, instance->cursorMode);
                }
            });

            libqb_log_trace("Mouse position function set: %p", function);
        } else {
            libqb_log_error("Window not created, cannot set mouse position function");
        }
    }

    void MouseSetButtonFunction(GLUTEmu_CallbackMouseButton function) {
        if (window != nullptr) {
            mouseButtonFunction = function;

            glfwSetMouseButtonCallback(window, [](GLFWwindow *win, int button, int action, [[maybe_unused]] int mods) {
                auto *instance = reinterpret_cast<GLUTEmu *>(glfwGetWindowUserPointer(win));
                if (action == GLFW_PRESS)
                    instance->MultiClickRaise(0); // multi-window: a click raises the window even without a window manager
                if (instance->mouseButtonFunction) {
                    const auto [x, y] = instance->ReadLogicalCursorPosition();
                    instance->mouseButtonFunction(x, y, GLUTEmu_MouseButton(button), GLUTEmu_ButtonAction(action));
                }
            });

            libqb_log_trace("Mouse button function set: %p", function);
        } else {
            libqb_log_error("Window not created, cannot set mouse button function");
        }
    }

    void MouseSetNotifyFunction(GLUTEmu_CallbackMouseNotify function) {
        if (window != nullptr) {
            mouseNotifyFunction = function;

            glfwSetCursorEnterCallback(window, [](GLFWwindow *win, int entered) {
                libqb_log_trace("Mouse notify callback triggered, entered: %d", entered);
                auto *instance = reinterpret_cast<GLUTEmu *>(glfwGetWindowUserPointer(win));
                instance->MultiSetHover(0, entered == GLFW_TRUE);
                if (instance->mouseNotifyFunction) {
                    const auto [x, y] = instance->ReadLogicalCursorPosition();
                    instance->mouseNotifyFunction(x, y, bool(entered));
                }
            });

            // Fire the notify function immediately with the current cursor position and hover state
            if (mouseNotifyFunction) {
                const auto [x, y] = ReadLogicalCursorPosition();
                // GLFW_HACK: The position check is needed on macOS because macOS does not report the hover state on startup
                auto isHovered = (glfwGetWindowAttrib(window, GLFW_HOVERED) == GLFW_TRUE) || (x >= 0.0 && x < windowWidth && y >= 0.0 && y < windowHeight);
                libqb_log_trace("Firing mouse notify function immediately with current cursor position (%f, %f) and hover state %s", x, y,
                                isHovered ? "true" : "false");
                mouseNotifyFunction(x, y, isHovered);
            }

            libqb_log_trace("Mouse notify function set: %p", function);
        } else {
            libqb_log_error("Window not created, cannot set mouse notify function");
        }
    }

    void MouseSetScrollFunction(GLUTEmu_CallbackMouseScroll function) {
        if (window != nullptr) {
            mouseScrollFunction = function;

            glfwSetScrollCallback(window, [](GLFWwindow *win, double scrollX, double scrollY) {
                auto *instance = reinterpret_cast<GLUTEmu *>(glfwGetWindowUserPointer(win));
                if (instance->mouseScrollFunction) {
                    const auto [x, y] = instance->ReadLogicalCursorPosition();
                    instance->mouseScrollFunction(x, y, scrollX, scrollY);
                }
            });

            libqb_log_trace("Mouse scroll function set: %p", function);
        } else {
            libqb_log_error("Window not created, cannot set mouse scroll function");
        }
    }

    void DropSetFilesFunction(GLUTEmu_CallbackDropFiles function) {
        if (window != nullptr) {
            dropFilesFunction = function;

            glfwSetDropCallback(window, [](GLFWwindow *win, int count, const char *paths[]) {
                auto *instance = reinterpret_cast<GLUTEmu *>(glfwGetWindowUserPointer(win));
                if (instance->dropFilesFunction) {
                    instance->dropFilesFunction(count, paths);
                }
            });

            libqb_log_trace("Drop files function set: %p", function);
        } else {
            libqb_log_error("Window not created, cannot set drop files function");
        }
    }

    void MainLoop() {
        libqb_log_trace("Entering main loop");

        if (std::this_thread::get_id() == mainThreadId) {
            if (window != nullptr) {
                if (!isMainLoopRunning) {
                    isMainLoopRunning = true;

                    while (glfwWindowShouldClose(window) == GLFW_FALSE) {
                        if (windowIdleFunction != nullptr) {
                            glfwPollEvents();
                        } else {
                            glfwWaitEventsTimeout(1.0);
                        }

#if defined(QB64_LINUX)
                        // Present only after GLFW has processed the event batch.
                        FlushX11Refresh();
#endif
                        if (systemPollFunction != nullptr)
                            systemPollFunction();

                        MessageProcess();

                        if (windowIdleFunction != nullptr) {
#if defined(QB64_WINDOWS)
                            // Native interop may have rebound the HGLRC. Select
                            // our drawable before any frame rendering begins.
                            if (!winSurface.Bind()) {
                                glfwWaitEventsTimeout(0.01);
                                continue;
                            }
#endif
                            windowIdleFunction();
                        }
                        MultiFlushFocus(); // multi-window: a focus loss that lasted the whole event batch
                        MultiRender();     // multi-window: draw any extra windows that have a new frame
                        MultiFlushCenter(); // multi-window: deferred _SCREENMOVE _MIDDLE of extra windows (X11)
#if defined(QB64_WINDOWS)
                        // The current BASIC frame has now had a chance to
                        // submit and complete its synchronous Win32 resize.
                        FlushWinCenter();
#endif
#if defined(QB64_MACOSX)
                        FlushMacCenter();
#endif
#if defined(QB64_LINUX)
                        // Finish only after the current event batch and frame
                        // update, so the latest BASIC frame wins on release.
                        FlushX11DeferredFrameResize();
                        FlushX11Center();
#endif
                    }

                    isMainLoopRunning = false;
                } else {
                    libqb_log_warn("Main loop is already running");
                }
            } else {
                libqb_log_error("Window not created, cannot enter main loop");
            }
        } else {
            libqb_log_error("Main loop must be called from the main thread");
        }

        libqb_log_trace("Exiting main loop");
    }

    struct ExtraWindow {
        int32_t id = 0;            // screen id (1, 2, ...; window-gui.cpp maps it to the screen handle and the image it shows)
        GLFWwindow *win = nullptr; // GLFW window (main thread only)
        int imgW = 0, imgH = 0;    // image size the window shows
        bool focused = false;
        bool needsRedraw = true; // expose / first draw
        GLuint tex = 0;          // texture in the window's own context
        int texW = 0, texH = 0;
        std::vector<uint32_t> pending; // newest frame from the program (guarded by mwMutex)
        int pendW = 0, pendH = 0;
        bool hasPending = false;
        std::vector<uint32_t> front; // frame being drawn (main thread only)
        std::string title;
        bool hidden = false;
        int32_t layer = 128;    // _SETSCREENORDER position: 0 = top layer, 255 = bottom layer
        int32_t flags = 0;      // MULTIWIN_STYLE_* flags
        int32_t opacity = 255;  // 0 - 255
        int posX = 0, posY = 0; // last known position (screen coordinates), kept up to date by the position callback
        int winW = 0, winH = 0;   // client size (screen coordinates), kept up to date by the size callback
        bool resizeEvent = false; // the user resized the window to a size other than the image's (read by _RESIZE(handle))
        bool minimized = false;   // iconified (mwMutex)
        bool inIconGroup = false; // minimized by _SCREENICON (no handle) together with the program (main thread)
        bool exitRequest = false; // close box clicked since the last _EXIT(handle)
        // _SCREENMOVE _MIDDLE (main thread only). X11: the WM may apply a resize, and report the frame
        // extents of a new window, after glfwSetWindowSize / glfwShowWindow return, so the center waits.
        bool centerPending = false;
        std::chrono::steady_clock::time_point centerDeadline;
        bool sizeRequestPending = false; // X11: glfwSetWindowSize sent, size not reported yet
        int sizeRequestW = 0, sizeRequestH = 0;
        // per-window pointer (_MOUSESHOW / _MOUSEHIDE / _MOUSECURSOR with a screen handle)
        GLFWcursor *cursor = nullptr; // nullptr = the standard arrow
        GLUTEnum_MouseCursorMode cursorMode = GLUTEnum_MouseCursorMode::Normal;
        // per-window display settings
        bool smooth = false;   // _RESIZE ..., _SMOOTH: linear filtering when the image is stretched
        int fullMode = 0;      // _FULLSCREEN: 0 = window, 1 = _STRETCH, 2 = _SQUAREPIXELS
        bool fullSmooth = false;
        int allowMode = 0;     // _ALLOWFULLSCREEN (Alt+Enter): 0 = all, -1 = none, 1 = _STRETCH, 2 = _SQUAREPIXELS
        int allowSmooth = 0;   // 0 = both, -1 = never smooth, 1 = smooth only
        int savedX = 0, savedY = 0, savedW = 0, savedH = 0; // window geometry before _FULLSCREEN
    };

    //------------------------------------------------------------------------------------------------
    // Multi-window support (_NEWSCREEN / _CLOSESCREEN / _SCREENORDER ...)
    // Extra windows show a QB64 image. The program thread hands each window a BGRA frame
    // (MultiSubmitFrame); the main thread uploads it to a texture in the window's own (shared)
    // OpenGL context and draws it stretched to the window. Window id 0 is the main window.
    //------------------------------------------------------------------------------------------------

    ExtraWindow *MultiFindLocked(int32_t id) {
        for (auto *ew : mwWindows)
            if (ew->id == id)
                return ew;
        return nullptr;
    }

    static ExtraWindow *MultiFromGLFW(GLFWwindow *win) {
        return reinterpret_cast<ExtraWindow *>(glfwGetWindowUserPointer(win));
    }

    int32_t MultiLayerLocked(int32_t id) {
        if (id == 0)
            return mwMainLayer;
        auto *ew = MultiFindLocked(id);
        return ew ? ew->layer : 128;
    }

    // keeps the Z order list grouped by layer (lower layer numbers nearer the top), order within a layer unchanged
    void MultiSortLocked() {
        std::stable_sort(mwOrder.begin(), mwOrder.end(), [this](int32_t a, int32_t b) { return MultiLayerLocked(a) < MultiLayerLocked(b); });
    }

    // moves a window to the top of its layer in the Z order list (does not touch the OS stacking)
    void MultiRaiseInOrder(int32_t id) {
        libqb_mutex_guard guard(mwMutex);
        auto it = std::find(mwOrder.begin(), mwOrder.end(), id);
        if (it == mwOrder.end())
            return;
        mwOrder.erase(it);
        mwOrder.insert(mwOrder.begin(), id);
        MultiSortLocked();
    }

    bool MultiIsFrontLocked(int32_t id) {
        return !mwOrder.empty() && mwOrder.front() == id;
    }

    // focus a window without raising it (keyboard goes to the clicked window even when a higher layer covers it)
    void MultiFocusNoRaise(GLFWwindow *w) {
#if defined(QB64_LINUX)
        if (glfwGetPlatform() == GLFW_PLATFORM_X11) {
            XSetInputFocus(glfwGetX11Display(), glfwGetX11Window(w), RevertToParent, CurrentTime);
            XFlush(glfwGetX11Display());
        }
#else
        (void)w; // Windows / macOS: the click already gave the window focus
#endif
    }

    GLFWwindow *MultiGLFWLocked(int32_t id) {
        if (id == 0)
            return mwMainClosed ? nullptr : window;
        auto *ew = MultiFindLocked(id);
        return ew ? ew->win : nullptr;
    }

    // main thread: a mouse click raises (and focuses) the clicked window if it is not already the top one
    void MultiClickRaise(int32_t id) {
        bool wasFront, isFront;
        GLFWwindow *w;
        {
            libqb_mutex_guard guard(mwMutex);
            if (mwWindows.empty())
                return;
            wasFront = MultiIsFrontLocked(id);
        }
        if (wasFront)
            return;
        MultiRaiseInOrder(id);
        {
            libqb_mutex_guard guard(mwMutex);
            isFront = MultiIsFrontLocked(id);
            w = MultiGLFWLocked(id);
        }
        if (isFront) {
            MultiRestack();
        } else {
            // a higher layer stays above the clicked window, but the clicked window gets the keyboard
            MultiRestack(false);
            if (w)
                MultiFocusNoRaise(w);
        }
    }

    void MultiSetHover(int32_t id, bool entered) {
        if (entered) {
            mwHover = id;
        } else {
            int32_t expected = id;
            mwHover.compare_exchange_strong(expected, -1);
        }
    }

    void MultiUpdateFocusFlag() {
        bool any = false;
        {
            libqb_mutex_guard guard(mwMutex);
            for (auto *ew : mwWindows)
                any |= ew->focused;
        }
        mwAnyExtraFocused = any;
    }

    // tells libqb about focus changes of the program as a whole (any window focused or none)
    void MultiReportFocus() {
        bool now = WindowIsFocused();
        if (!now && mwReportedFocus) {
            // Moving the focus between two program windows briefly leaves none of them focused (the old
            // window loses focus before the new one gets it). Decide after the event batch, so a click
            // into another program window does not look like a focus loss (which releases held buttons).
            mwFocusLossPending = true;
            return;
        }
        mwFocusLossPending = false;
        if (now != mwReportedFocus) {
            mwReportedFocus = now;
            if (windowFocusedFunction)
                windowFocusedFunction(now);
        }
    }

    // main thread, after each event batch: report a focus loss that was not followed by a focus gain
    void MultiFlushFocus() {
        if (!mwFocusLossPending)
            return;
        mwFocusLossPending = false;
        bool now = WindowIsFocused();
        if (now != mwReportedFocus) {
            mwReportedFocus = now;
            if (windowFocusedFunction)
                windowFocusedFunction(now);
        }
    }

    int32_t MultiOpenCountLocked() {
        return int32_t(mwWindows.size()) + (mwMainClosed ? 0 : 1);
    }

    int32_t MultiOpenCount() {
        libqb_mutex_guard guard(mwMutex);
        return MultiOpenCountLocked();
    }


    static void MultiRaiseNative(GLFWwindow *w) {
#if defined(QB64_WINDOWS)
        SetWindowPos(glfwGetWin32Window(w), HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
#elif defined(QB64_LINUX)
        if (glfwGetPlatform() == GLFW_PLATFORM_X11) {
            XRaiseWindow(glfwGetX11Display(), glfwGetX11Window(w));
        } else {
            glfwFocusWindow(w);
        }
#else
        glfwFocusWindow(w);
#endif
    }

    // main thread: makes the OS stacking match mwOrder and focuses the top window
    void MultiRestack(bool focusTop = true) {
        std::vector<GLFWwindow *> stack; // top first
        {
            libqb_mutex_guard guard(mwMutex);
            // hidden and minimized windows are left out: on macOS raising (glfwFocusWindow = makeKeyAndOrderFront)
            // would show a hidden window and restore a minimized one
            for (auto id : mwOrder) {
                if (id == 0) {
                    if (window != nullptr && !mwMainClosed && !isWindowHidden && !isWindowMinimized)
                        stack.push_back(window);
                } else if (auto *ew = MultiFindLocked(id)) {
                    if (!ew->hidden && !ew->minimized)
                        stack.push_back(ew->win);
                }
            }
        }
        if (stack.empty())
            return;
        mwRestacking = true;
#if defined(QB64_MACOSX)
        if (focusTop) // macOS has no raise-without-focus here, so only reorder when focus may move
#endif
            for (auto it = stack.rbegin(); it != stack.rend(); ++it) // bottom to top
                MultiRaiseNative(*it);
#if defined(QB64_LINUX)
        if (glfwGetPlatform() == GLFW_PLATFORM_X11)
            XFlush(glfwGetX11Display());
#endif
        if (focusTop)
            glfwFocusWindow(stack.front());
        mwRestacking = false;
    }

    // after the desktop raised or focused a window: put higher layers back above it
    void MultiEnforceLayers(int32_t id) {
        bool front;
        {
            libqb_mutex_guard guard(mwMutex);
            if (mwWindows.empty())
                return;
            front = MultiIsFrontLocked(id);
        }
        if (!front)
            MultiRestack(false);
    }

    // main thread
    // createFlags: MULTIWIN_CREATE_HIDDEN / _NOFOCUS / _MINIMIZED (_NEWSCREEN options$)
    bool MultiCreate(int32_t id, int32_t w, int32_t h, bool top, std::string_view title, int32_t flags = 0, int32_t opacity = 255, int32_t createFlags = 0) {
        const bool hidden = (createFlags & MULTIWIN_CREATE_HIDDEN) != 0;
        const bool minimized = (createFlags & MULTIWIN_CREATE_MINIMIZED) != 0;
        const bool takeFocus = top && !hidden && !minimized && !(createFlags & MULTIWIN_CREATE_NOFOCUS);
        if (window == nullptr || w < 1 || h < 1)
            return false;
        {
            libqb_mutex_guard guard(mwMutex);
            if (MultiFindLocked(id))
                return false;
        }

        glfwWindowHint(GLFW_RESIZABLE, (flags & MULTIWIN_STYLE_SIZEABLE) ? GLFW_TRUE : GLFW_FALSE);
        glfwWindowHint(GLFW_DECORATED, (flags & MULTIWIN_STYLE_BORDERLESS) ? GLFW_FALSE : GLFW_TRUE);
        glfwWindowHint(GLFW_FLOATING, (flags & MULTIWIN_STYLE_ALWAYSONTOP) ? GLFW_TRUE : GLFW_FALSE);
        glfwWindowHint(GLFW_MOUSE_PASSTHROUGH, (flags & MULTIWIN_STYLE_MOUSEPASS) ? GLFW_TRUE : GLFW_FALSE);
        glfwWindowHint(GLFW_TRANSPARENT_FRAMEBUFFER, (flags & MULTIWIN_STYLE_TRANSPARENT) ? GLFW_TRUE : GLFW_FALSE);
        glfwWindowHint(GLFW_VISIBLE, hidden ? GLFW_FALSE : GLFW_TRUE);
        glfwWindowHint(GLFW_FOCUSED, takeFocus ? GLFW_TRUE : GLFW_FALSE);
        glfwWindowHint(GLFW_FOCUS_ON_SHOW, takeFocus ? GLFW_TRUE : GLFW_FALSE);
        glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_FALSE);
        glfwWindowHint(GLFW_POSITION_X, GLFW_ANY_POSITION);
        glfwWindowHint(GLFW_POSITION_Y, GLFW_ANY_POSITION);

        auto *gw =
            glfwCreateWindow(w, h, title.empty() ? (windowTitle.empty() ? "Untitled" : windowTitle.c_str()) : std::string(title).c_str(), nullptr, window);

        // restore the hints QB64 relies on for anything created later
        glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);
        glfwWindowHint(GLFW_FOCUSED, GLFW_TRUE);
        glfwWindowHint(GLFW_FOCUS_ON_SHOW, GLFW_TRUE);
        glfwWindowHint(GLFW_DECORATED, GLFW_TRUE);
        glfwWindowHint(GLFW_FLOATING, GLFW_FALSE);
        glfwWindowHint(GLFW_MOUSE_PASSTHROUGH, GLFW_FALSE);
        glfwWindowHint(GLFW_TRANSPARENT_FRAMEBUFFER, GLFW_FALSE);
        glfwWindowHint(GLFW_VISIBLE, GLFW_TRUE);

        if (gw == nullptr) {
            libqb_log_error("Failed to create extra window (%d x %d)", w, h);
            return false;
        }

        // the window has been shown (and focused, if it takes the focus) by now: from here on showing it
        // again (_SCREENSHOW h&, glfwShowWindow) must not take the focus; GLFW keeps FOCUS_ON_SHOW per window
        glfwSetWindowAttrib(gw, GLFW_FOCUS_ON_SHOW, GLFW_FALSE);

        auto *ew = new ExtraWindow();
        ew->id = id;
        ew->win = gw;
        ew->imgW = w;
        ew->imgH = h;
        ew->title = title.empty() ? (windowTitle.empty() ? "Untitled" : windowTitle) : std::string(title);
        ew->hidden = hidden;
        ew->flags = flags & MULTIWIN_STYLE_ALL;
        if ((flags & MULTIWIN_STYLE_TRANSPARENT) && glfwGetWindowAttrib(gw, GLFW_TRANSPARENT_FRAMEBUFFER) != GLFW_TRUE)
            ew->flags &= ~MULTIWIN_STYLE_TRANSPARENT; // no compositor / not supported
        ew->opacity = opacity < 0 ? 0 : (opacity > 255 ? 255 : opacity);
        if (ew->opacity < 255)
            glfwSetWindowOpacity(gw, ew->opacity / 255.0f);
        glfwSetWindowUserPointer(gw, ew);

        glfwMakeContextCurrent(gw);
        glfwSwapInterval(0); // only the main window waits for vsync
        MultiRestoreMainContext();

        glfwSetInputMode(gw, GLFW_LOCK_KEY_MODS, GLFW_TRUE);

        glfwSetKeyCallback(gw, [](GLFWwindow *win, int key, int scancode, int action, int mods) {
            (void)win;
            auto &instance = GLUTEmu::Instance();
#if defined(QB64_MACOSX) || defined(QB64_LINUX)
            if (key == static_cast<int>(GLUTEmu_KeyboardKey::ScrollLock) && action == GLFW_RELEASE) {
                instance.keyboardScrollLockState = !instance.keyboardScrollLockState;
            }
#endif
#if defined(QB64_MACOSX)
            if (key == static_cast<int>(GLUTEmu_KeyboardKey::NumLock) && action == GLFW_RELEASE) {
                instance.keyboardNumLockState = !instance.keyboardNumLockState;
            }
#endif
            instance.keyboardModifiers = instance.KeyboardUpdateLockKeyModifier(GLUTEmu_KeyboardKey::ScrollLock, mods);
            if ((key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) && action == GLFW_PRESS && (mods & GLFW_MOD_ALT) &&
                instance.MultiAltEnter(MultiFromGLFW(win)))
                return; // _ALLOWFULLSCREEN: Alt+Enter toggles this window's full screen mode
            instance.MultiKeyEvent(MultiFromGLFW(win)->id, false, GLUTEmu_KeyboardKey(key), scancode, GLUTEmu_ButtonAction(action), instance.keyboardModifiers, 0);
        });

        glfwSetCharModsCallback(gw, [](GLFWwindow *win, unsigned int codepoint, int mods) {
            auto &instance = GLUTEmu::Instance();
            instance.MultiKeyEvent(MultiFromGLFW(win)->id, true, GLUTEmu_KeyboardKey::Unknown, 0, GLUTEmu_ButtonAction::Pressed, mods, static_cast<char32_t>(codepoint));
        });

        glfwSetCursorPosCallback(gw, [](GLFWwindow *win, double xPos, double yPos) {
            auto &instance = GLUTEmu::Instance();
            auto *ew = MultiFromGLFW(win);
            if (instance.mousePositionFunction) {
                if (ew->cursorMode != GLUTEnum_MouseCursorMode::Disabled)
                    MultiToImage(win, ew, xPos, yPos);
                instance.mwEventWindow = ew->id;
                instance.mousePositionFunction(xPos, yPos, ew->cursorMode);
                instance.mwEventWindow = 0;
            }
        });

        glfwSetMouseButtonCallback(gw, [](GLFWwindow *win, int button, int action, [[maybe_unused]] int mods) {
            auto &instance = GLUTEmu::Instance();
            auto *ew = MultiFromGLFW(win);
            if (action == GLFW_PRESS)
                instance.MultiClickRaise(ew->id);
            if (instance.mouseButtonFunction) {
                double xPos, yPos;
                glfwGetCursorPos(win, &xPos, &yPos);
                MultiToImage(win, ew, xPos, yPos);
                instance.mwEventWindow = ew->id;
                instance.mouseButtonFunction(xPos, yPos, GLUTEmu_MouseButton(button), GLUTEmu_ButtonAction(action));
                instance.mwEventWindow = 0;
            }
        });

        glfwSetScrollCallback(gw, [](GLFWwindow *win, double scrollX, double scrollY) {
            auto &instance = GLUTEmu::Instance();
            auto *ew = MultiFromGLFW(win);
            if (instance.mouseScrollFunction) {
                double xPos, yPos;
                glfwGetCursorPos(win, &xPos, &yPos);
                MultiToImage(win, ew, xPos, yPos);
                instance.mwEventWindow = ew->id;
                instance.mouseScrollFunction(xPos, yPos, scrollX, scrollY);
                instance.mwEventWindow = 0;
            }
        });

        glfwSetCursorEnterCallback(gw, [](GLFWwindow *win, int entered) { GLUTEmu::Instance().MultiSetHover(MultiFromGLFW(win)->id, entered == GLFW_TRUE); });

        glfwSetWindowFocusCallback(gw, [](GLFWwindow *win, int focused) {
            auto &instance = GLUTEmu::Instance();
            auto *ew = MultiFromGLFW(win);
            {
                libqb_mutex_guard guard(instance.mwMutex);
                ew->focused = (focused == GLFW_TRUE);
            }
            instance.MultiKeyFocus(ew->id, focused == GLFW_TRUE);
            mouse_screen_focus(ew->id, focused == GLFW_TRUE);
            if (focused == GLFW_TRUE && !instance.mwRestacking) {
                instance.MultiRaiseInOrder(ew->id); // clicking a window makes it the top window (of its layer)
                instance.MultiEnforceLayers(ew->id);
            }
            instance.MultiUpdateFocusFlag();
            instance.MultiReportFocus();
        });

        glfwSetWindowCloseCallback(gw, [](GLFWwindow *win) {
            auto &instance = GLUTEmu::Instance();
            auto *ew = MultiFromGLFW(win);
            glfwSetWindowShouldClose(win, GLFW_FALSE);
            instance.MultiTakeCloseRequest(ew->id); // never closes the window: _EXIT(handle) reports it, the program decides
        });

        glfwSetDropCallback(gw, [](GLFWwindow *win, int count, const char *paths[]) {
            auto &instance = GLUTEmu::Instance();
            if (instance.dropFilesFunction) {
                instance.mwEventWindow = MultiFromGLFW(win)->id; // _ACCEPTFILEDROP per window
                instance.dropFilesFunction(count, paths);
                instance.mwEventWindow = 0;
            }
        });

        glfwSetWindowRefreshCallback(gw, [](GLFWwindow *win) { MultiFromGLFW(win)->needsRedraw = true; });
        glfwSetFramebufferSizeCallback(gw, [](GLFWwindow *win, int, int) { MultiFromGLFW(win)->needsRedraw = true; }); // _SIZEABLE: stretch to the new size
        glfwSetWindowSizeCallback(gw, [](GLFWwindow *win, int width, int height) {
            if (width <= 0 || height <= 0)
                return; // minimized
            auto &instance = GLUTEmu::Instance();
            libqb_mutex_guard guard(instance.mwMutex);
            auto *ew = MultiFromGLFW(win);
            ew->winW = width;
            ew->winH = height;
            if (width == ew->sizeRequestW && height == ew->sizeRequestH)
                ew->sizeRequestPending = false;
            // A size that matches the image needs nothing from the program (this is also what
            // _SCREENSURFACE's own window resize reports), so only other sizes become _RESIZE events.
            if ((width != ew->imgW || height != ew->imgH) && ew->fullMode == 0)
                ew->resizeEvent = true;
        });
        glfwGetWindowSize(gw, &ew->winW, &ew->winH);
        glfwSetWindowPosCallback(gw, [](GLFWwindow *win, int x, int y) {
            auto &instance = GLUTEmu::Instance();
            libqb_mutex_guard guard(instance.mwMutex);
            auto *ew = MultiFromGLFW(win);
            ew->posX = x;
            ew->posY = y;
        });
        glfwGetWindowPos(gw, &ew->posX, &ew->posY);
        glfwSetWindowIconifyCallback(gw, [](GLFWwindow *win, int iconified) {
            auto &instance = GLUTEmu::Instance();
            auto *ew = MultiFromGLFW(win);
            {
                libqb_mutex_guard guard(instance.mwMutex);
                ew->minimized = (iconified == GLFW_TRUE);
            }
            if (iconified != GLFW_TRUE)
                instance.MultiIconGroupRestored(ew->id);
        });
        MultiApplyLook(gw); // the main window's icon
        if (minimized)
            glfwIconifyWindow(gw);

        {
            libqb_mutex_guard guard(mwMutex);
            mwWindows.push_back(ew);
            if (mwOrder.empty() && !mwMainClosed)
                mwOrder.push_back(0);
            if (top)
                mwOrder.insert(mwOrder.begin(), id);
            else
                mwOrder.push_back(id);
            MultiSortLocked();
        }
        MultiRestack(takeFocus);
        return true;
    }

    // where the image is drawn in a window area of W x H: the whole area, or (full screen) the largest
    // rectangle with the image's shape (_STRETCH) or a whole-number scale of it (_SQUAREPIXELS), centered
    static void MultiImageRect(const ExtraWindow *ew, int W, int H, double &rx, double &ry, double &rw, double &rh) {
        rx = 0;
        ry = 0;
        rw = W;
        rh = H;
        if (ew->fullMode == 0 || ew->imgW <= 0 || ew->imgH <= 0 || W <= 0 || H <= 0)
            return;
        double scale = std::min(double(W) / ew->imgW, double(H) / ew->imgH);
        if (ew->fullMode == 2 && scale >= 1.0)
            scale = std::floor(scale);
        rw = ew->imgW * scale;
        rh = ew->imgH * scale;
        rx = std::floor((W - rw) / 2);
        ry = std::floor((H - rh) / 2);
    }

    // window coordinates -> image pixel coordinates (the image is stretched to the window)
    static void MultiToImage(GLFWwindow *win, ExtraWindow *ew, double &x, double &y) {
        int ww, wh;
        glfwGetWindowSize(win, &ww, &wh);
        double rx, ry, rw, rh;
        MultiImageRect(ew, ww, wh, rx, ry, rw, rh);
        if (rw > 0)
            x = (x - rx) * ew->imgW / rw;
        if (rh > 0)
            y = (y - ry) * ew->imgH / rh;
    }

    // main thread
    void MultiDestroy(int32_t id) {
        ExtraWindow *ew = nullptr;
        {
            libqb_mutex_guard guard(mwMutex);
            for (auto it = mwWindows.begin(); it != mwWindows.end(); ++it) {
                if ((*it)->id == id) {
                    ew = *it;
                    mwWindows.erase(it);
                    break;
                }
            }
            auto it = std::find(mwOrder.begin(), mwOrder.end(), id);
            if (it != mwOrder.end())
                mwOrder.erase(it);
        }
        if (!ew)
            return;
        if (ew->tex) {
            glfwMakeContextCurrent(ew->win);
            glDeleteTextures(1, &ew->tex);
            MultiRestoreMainContext();
        }
        glfwDestroyWindow(ew->win);
        if (ew->cursor)
            glfwDestroyCursor(ew->cursor);
        MultiSetHover(id, false);
        delete ew;
        mouse_forget_screen(id);
        MultiKeyWindowClosed(id);
        MultiUpdateFocusFlag();
        MultiRestack();
        MultiReportFocus();
    }

    // any thread: the newest picture for an extra window (BGRA, 0xAARRGGBB)
    void MultiSubmitFrame(int32_t id, const uint32_t *pixels, int32_t w, int32_t h) {
        libqb_mutex_guard guard(mwMutex);
        auto *ew = MultiFindLocked(id);
        if (!ew)
            return;
        ew->pending.assign(pixels, pixels + size_t(w) * size_t(h));
        ew->pendW = w;
        ew->pendH = h;
        ew->hasPending = true;
    }

    // main thread: draws extra windows that have a new frame or were exposed
    void MultiRender() {
        std::vector<ExtraWindow *> list;
        {
            libqb_mutex_guard guard(mwMutex);
            if (mwWindows.empty())
                return;
            list = mwWindows;
        }

        bool switched = false;
        for (auto *ew : list) {
            bool upload = false;
            {
                libqb_mutex_guard guard(mwMutex);
                if (ew->hasPending) {
                    std::swap(ew->front, ew->pending);
                    ew->texW = ew->pendW;
                    ew->texH = ew->pendH;
                    ew->hasPending = false;
                    upload = true;
                }
            }
            if (!upload && !ew->needsRedraw)
                continue;
            if (ew->front.empty())
                continue;

            glfwMakeContextCurrent(ew->win);
            switched = true;

            if (!ew->tex) {
                glGenTextures(1, &ew->tex);
                glBindTexture(GL_TEXTURE_2D, ew->tex);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                upload = true;
            }
            glBindTexture(GL_TEXTURE_2D, ew->tex);
            {
                const GLint filter = (ew->fullMode ? ew->fullSmooth : ew->smooth) ? GL_LINEAR : GL_NEAREST;
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
            }
            if (upload) {
                glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
                glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, ew->texW, ew->texH, 0, GL_BGRA, GL_UNSIGNED_BYTE, ew->front.data());
            }

            int fbw, fbh;
            glfwGetFramebufferSize(ew->win, &fbw, &fbh);
            glViewport(0, 0, fbw, fbh);
            glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            if (ew->fullMode) {
                double rx, ry, rw, rh;
                MultiImageRect(ew, fbw, fbh, rx, ry, rw, rh);
                glViewport(GLint(rx), GLint(fbh - ry - rh), GLsizei(rw), GLsizei(rh));
            }
            glDisable(GL_BLEND);
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_LIGHTING);
            glDisable(GL_SCISSOR_TEST);
            glMatrixMode(GL_PROJECTION);
            glLoadIdentity();
            glOrtho(0.0, 1.0, 1.0, 0.0, -1.0, 1.0);
            glMatrixMode(GL_MODELVIEW);
            glLoadIdentity();
            glEnable(GL_TEXTURE_2D);
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

            static const GLfloat verts[] = {0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 0, 1};
            glEnableClientState(GL_VERTEX_ARRAY);
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
            glVertexPointer(2, GL_FLOAT, 0, verts);
            glTexCoordPointer(2, GL_FLOAT, 0, verts);
            glDrawArrays(GL_TRIANGLES, 0, 6);
            glDisableClientState(GL_TEXTURE_COORD_ARRAY);
            glDisableClientState(GL_VERTEX_ARRAY);

            glfwSwapBuffers(ew->win);
            ew->needsRedraw = false;
        }
        if (switched)
            MultiRestoreMainContext();
    }

    // Make the main window's GL context current again after working with an extra window's context
    void MultiRestoreMainContext() {
        glfwMakeContextCurrent(window);
#if defined(QB64_WINDOWS)
        if (winSurface.Active())
            winSurface.Bind(); // the main window renders into libqb's own WGL drawable
#endif
    }

    std::vector<GLUTEmu_MultiInfo> MultiList() {
        std::vector<GLUTEmu_MultiInfo> out;
        libqb_mutex_guard guard(mwMutex);
        for (auto *ew : mwWindows)
            out.push_back({ew->id, ew->imgW, ew->imgH, (ew->flags & MULTIWIN_STYLE_TRANSPARENT) != 0});
        return out;
    }

    // main thread, close box (or Alt+F4) of extra window id: recorded for _EXIT(handle); the window stays open
    void MultiTakeCloseRequest(int32_t id) {
        libqb_mutex_guard guard(mwMutex);
        if (auto *ew = MultiFindLocked(id))
            ew->exitRequest = true;
    }

    // any thread: _EXIT(handle) of extra window id: 1 once per close-box click since the last call, 0 otherwise;
    // -1 if the window is not open. (_EXIT(0) is plain _EXIT.)
    int32_t MultiWindowExit(int32_t id) {
        libqb_mutex_guard guard(mwMutex);
        auto *ew = MultiFindLocked(id);
        if (!ew)
            return -1;
        bool r = ew->exitRequest;
        ew->exitRequest = false;
        return r ? 1 : 0;
    }

    // ---- _MOUSEMOVE (main thread) ----

    // id 0: the main window, x, y as for MouseMove(). Extra window: x, y in its image pixels.
    void MultiMouseMove(int32_t id, double x, double y) {
        GLFWwindow *w = nullptr;
        if (id == 0) {
            if (!window)
                return;
            if (isWindowFocused) { // the usual case: exactly what MouseMove() does
                MouseMove(x, y);
                return;
            }
            w = window;
            const auto [sx, sy] = WindowClientScale();
            x *= sx;
            y *= sy;
        } else {
            auto *ew = MultiFindMain(id);
            if (!ew || !ew->win)
                return;
            w = ew->win;
            int ww = 0, wh = 0;
            glfwGetWindowSize(w, &ww, &wh);
            if (ew->imgW > 0) // image pixels -> window units (the inverse of MultiToImage)
                x = x * ww / ew->imgW;
            if (ew->imgH > 0)
                y = y * wh / ew->imgH;
        }
        MultiWarpPointer(w, x, y);
    }

    // glfwSetCursorPos() does nothing for a window without the input focus. While another of the
    // program's windows has it, move the pointer with the platform's own call (as a single-window
    // program, nothing happens while the program does not have the focus at all).
    void MultiWarpPointer(GLFWwindow *w, double x, double y) {
        if (glfwGetWindowAttrib(w, GLFW_FOCUSED) == GLFW_TRUE || !WindowIsFocused()) {
            glfwSetCursorPos(w, x, y);
            return;
        }
#if defined(QB64_WINDOWS)
        if (const HWND hwnd = glfwGetWin32Window(w)) {
            POINT p = {LONG(x), LONG(y)};
            ClientToScreen(hwnd, &p);
            SetCursorPos(p.x, p.y);
        }
#elif defined(QB64_MACOSX)
        int px = 0, py = 0; // content origin, global display coordinates (points, top-left origin)
        glfwGetWindowPos(w, &px, &py);
        CGWarpMouseCursorPosition(CGPointMake(px + x, py + y));
        CGAssociateMouseAndMouseCursorPosition(true);
#elif defined(QB64_LINUX)
        if (glfwGetPlatform() == GLFW_PLATFORM_X11) {
            auto *display = glfwGetX11Display();
            XWarpPointer(display, None, glfwGetX11Window(w), 0, 0, 0, 0, int(x), int(y));
            XFlush(display);
        } else {
            glfwSetCursorPos(w, x, y);
        }
#else
        glfwSetCursorPos(w, x, y);
#endif
    }

    // ---- program-wide look and _SCREENICON (all main thread) ----

    std::vector<GLFWwindow *> MultiNativeWindows() {
        std::vector<GLFWwindow *> list;
        libqb_mutex_guard guard(mwMutex);
        for (auto *ew : mwWindows)
            if (ew->win)
                list.push_back(ew->win);
        return list;
    }

    // _ICON (images or QB64's default icon): keep a copy for windows opened later, apply to the open ones
    void MultiSetIconImages(int count, const GLFWimage *images) {
        mwIconCount = std::min(count, 2);
        for (int i = 0; i < mwIconCount; i++) {
            mwIconW[i] = images[i].width;
            mwIconH[i] = images[i].height;
            mwIconPixels[i].assign(images[i].pixels, images[i].pixels + size_t(images[i].width) * images[i].height * 4);
        }
#if defined(QB64_WINDOWS)
        mwIconNativeSet = false;
#endif
    }

#if defined(QB64_WINDOWS)
    // _ICON with the EXE's resource icon
    void MultiSetIconNative(HICON big, HICON small) {
        mwIconNative[0] = big;
        mwIconNative[1] = small;
        mwIconNativeSet = true;
        mwIconCount = 0;
    }

    void MultiApplyIconNative(GLFWwindow *w) {
        if (auto hWnd = glfwGetWin32Window(w)) {
            if (mwIconNative[0])
                SendMessage(hWnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(mwIconNative[0]));
            if (mwIconNative[1])
                SendMessage(hWnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(mwIconNative[1]));
        }
    }
#endif

    // a new extra window: the main window's icon (copied when the window opens; _ICON ..., handle& changes it later)
    void MultiApplyLook(GLFWwindow *w) {
        if (mwIconCount > 0) {
            GLFWimage images[2];
            for (int i = 0; i < mwIconCount; i++)
                images[i] = {mwIconW[i], mwIconH[i], reinterpret_cast<unsigned char *>(mwIconPixels[i].data())};
            glfwSetWindowIcon(w, mwIconCount, images);
        }
#if defined(QB64_WINDOWS)
        if (mwIconNativeSet)
            MultiApplyIconNative(w);
#endif
    }

    // _SCREENICON without a handle: minimize every open, visible, not yet minimized window as one group.
    // Restoring any window of the group restores the rest of it (MultiIconGroupRestored); windows the
    // user had minimized on their own are not part of the group.
    void MultiMinimizeProgram() {
        std::vector<GLFWwindow *> extra;
        {
            libqb_mutex_guard guard(mwMutex);
            for (auto *ew : mwWindows) {
                ew->inIconGroup = false;
                if (ew->win && !ew->hidden && !ew->minimized) {
                    ew->inIconGroup = true;
                    extra.push_back(ew->win);
                }
            }
        }
        const bool mainToo = window && !mwMainClosed && !isWindowHidden && !isWindowMinimized;
        mwMainInIconGroup = mainToo;
        for (auto *w : extra)
            glfwIconifyWindow(w);
        if (mainToo)
            WindowMinimize();
    }

    // _SCREENICON screenHandle&: just that window (not a group)
    void MultiMinimizeOne(int32_t id) {
        if (id == 0) {
            WindowMinimize();
            return;
        }
        GLFWwindow *w = nullptr;
        {
            libqb_mutex_guard guard(mwMutex);
            if (auto *ew = MultiFindLocked(id))
                w = ew->win;
        }
        if (w)
            glfwIconifyWindow(w);
    }

    // a window was restored (id 0 = main): if it belonged to the _SCREENICON group, restore the others too
    void MultiIconGroupRestored(int32_t id) {
        std::vector<GLFWwindow *> others;
        bool member = false, mainToo = false;
        {
            libqb_mutex_guard guard(mwMutex);
            if (id == 0) {
                member = mwMainInIconGroup;
            } else if (auto *ew = MultiFindLocked(id)) {
                member = ew->inIconGroup;
            }
            if (!member)
                return;
            // end the group first, so the windows restored below do not start this again
            for (auto *ew : mwWindows) {
                if (ew->inIconGroup && ew->id != id && ew->win)
                    others.push_back(ew->win);
                ew->inIconGroup = false;
            }
            mainToo = mwMainInIconGroup && id != 0;
            mwMainInIconGroup = false;
        }
        for (auto *w : others)
            glfwRestoreWindow(w);
        if (mainToo)
            WindowRestore();
    }

    // any thread: _SCREENICON(screenHandle&)
    bool MultiIsMinimized(int32_t id) {
        if (id == 0)
            return isWindowMinimized;
        libqb_mutex_guard guard(mwMutex);
        auto *ew = MultiFindLocked(id);
        return ew && ew->minimized;
    }

    // any thread: _SCREENICON without a handle: every open, visible window is minimized
    bool MultiAllMinimized() {
        bool any = false;
        if (window && !mwMainClosed && !isWindowHidden) {
            if (!isWindowMinimized)
                return false;
            any = true;
        }
        libqb_mutex_guard guard(mwMutex);
        for (auto *ew : mwWindows) {
            if (ew->hidden)
                continue;
            if (!ew->minimized)
                return false;
            any = true;
        }
        return any || isWindowMinimized;
    }

    bool MultiExists(int32_t id) {
        if (id == 0)
            return window != nullptr && !mwMainClosed;
        libqb_mutex_guard guard(mwMutex);
        return MultiFindLocked(id) != nullptr;
    }

    int32_t MultiTop() {
        libqb_mutex_guard guard(mwMutex);
        if (mwOrder.empty())
            return mwMainClosed ? -1 : 0;
        return mwOrder.front();
    }

    // op: 1 up, 2 down, 3 top, 4 bottom. Returns false if the window is not open.
    bool MultiOrder(int32_t id, int32_t op) {
        {
            libqb_mutex_guard guard(mwMutex);
            if (mwOrder.empty() && !mwMainClosed)
                mwOrder.push_back(0);
            auto it = std::find(mwOrder.begin(), mwOrder.end(), id);
            if (it == mwOrder.end())
                return false;
            auto pos = size_t(it - mwOrder.begin());
            auto layer = MultiLayerLocked(id);
            switch (op) { // all moves stay within the window's layer
            case 1:
                if (pos > 0 && MultiLayerLocked(mwOrder[pos - 1]) == layer)
                    std::swap(mwOrder[pos], mwOrder[pos - 1]);
                break;
            case 2:
                if (pos + 1 < mwOrder.size() && MultiLayerLocked(mwOrder[pos + 1]) == layer)
                    std::swap(mwOrder[pos], mwOrder[pos + 1]);
                break;
            case 3:
                mwOrder.erase(it);
                mwOrder.insert(mwOrder.begin(), id);
                break;
            case 4:
                mwOrder.erase(it);
                mwOrder.push_back(id);
                break;
            }
            MultiSortLocked();
        }
        MessageQueue(new MessageMultiRestack());
        return true;
    }

    // runs fn on the main thread and waits for it
    void MultiRunOnMain(std::function<void()> fn) {
        if (MessageIsMainThread()) {
            fn();
            return;
        }
        MessageMultiCall msg(std::move(fn));
        MessageQueue(&msg);
        msg.WaitForResponse();
    }

    // ---- per-window versions of the window commands (main thread) ----
    void MultiSetTitle(int32_t id, const std::string &title) {
        libqb_mutex_guard guard(mwMutex);
        if (auto *ew = MultiFindLocked(id)) {
            ew->title = title;
            glfwSetWindowTitle(ew->win, title.c_str());
        }
    }

    std::string MultiGetTitle(int32_t id) {
        libqb_mutex_guard guard(mwMutex);
        auto *ew = MultiFindLocked(id);
        return ew ? ew->title : std::string();
    }

    // ---- per-window icon, pointer, full screen, size limits (main thread) ----

    // _ICON [large&[, small&]], handle&: 0 / invalid handles = the main window's current icon
    void MultiSetIcon(int32_t id, int32_t largeImageHandle, int32_t smallImageHandle) {
        auto *ew = MultiFindMain(id);
        if (!ew || !ew->win)
            return;
        if (!Image_IsHandleValid(largeImageHandle) && !Image_IsHandleValid(smallImageHandle)) {
            MultiApplyLook(ew->win);
            return;
        }
        if (!Image_IsHandleValid(largeImageHandle))
            largeImageHandle = smallImageHandle;
        if (!Image_IsHandleValid(smallImageHandle))
            smallImageHandle = largeImageHandle;
        auto imgSmall = Image_GetDescriptor(smallImageHandle);
        auto imgLarge = Image_GetDescriptor(largeImageHandle);
        if (!imgLarge || !imgSmall || imgLarge->text || imgSmall->text || imgLarge->width <= 0 || imgLarge->height <= 0 || imgSmall->width <= 0 ||
            imgSmall->height <= 0) {
            error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
            return;
        }
        std::vector<uint32_t> large(imgLarge->width * imgLarge->height), small(imgSmall->width * imgSmall->height);
        GLFWimage images[2];
        images[0].pixels = image_convert_to_32bpp_rgba(imgLarge, large);
        images[0].width = imgLarge->width;
        images[0].height = imgLarge->height;
        images[1].pixels = image_convert_to_32bpp_rgba(imgSmall, small);
        images[1].width = imgSmall->width;
        images[1].height = imgSmall->height;
        glfwSetWindowIcon(ew->win, 2, images);
    }

    void MultiSetCursorMode(int32_t id, GLUTEnum_MouseCursorMode mode) {
        auto *ew = MultiFindMain(id);
        if (!ew || !ew->win)
            return;
        glfwSetInputMode(ew->win, GLFW_CURSOR, static_cast<int>(mode));
        ew->cursorMode = GLUTEnum_MouseCursorMode(glfwGetInputMode(ew->win, GLFW_CURSOR));
    }

    GLUTEnum_MouseCursorMode MultiGetCursorMode(int32_t id) {
        libqb_mutex_guard guard(mwMutex);
        auto *ew = MultiFindLocked(id);
        return ew ? ew->cursorMode : GLUTEnum_MouseCursorMode::Normal;
    }

    void MultiSetCursorShape(ExtraWindow *ew, GLFWcursor *c) {
        if (ew->cursor)
            glfwDestroyCursor(ew->cursor);
        ew->cursor = c;
        glfwSetCursor(ew->win, c);
    }

    void MultiSetStandardCursor(int32_t id, GLUTEmu_MouseStandardCursor style) {
        auto *ew = MultiFindMain(id);
        if (!ew || !ew->win)
            return;
        MultiSetCursorShape(ew, glfwCreateStandardCursor(static_cast<int>(style)));
    }

    void MultiSetCustomCursor(int32_t id, int32_t imageHandle, int hotspotX, int hotspotY) {
        auto *ew = MultiFindMain(id);
        if (!ew || !ew->win)
            return;
        if (!Image_IsHandleValid(imageHandle)) {
            MultiSetStandardCursor(id, GLUTEmu_MouseStandardCursor::Arrow);
            return;
        }
        auto img = Image_GetDescriptor(imageHandle);
        if (img == nullptr || img->text || img->width <= 0 || img->height <= 0 || hotspotX < 0 || hotspotY < 0 || hotspotX >= img->width ||
            hotspotY >= img->height) {
            error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
            return;
        }
        std::vector<uint32_t> data(img->width * img->height);
        GLFWimage cursorImage;
        cursorImage.pixels = image_convert_to_32bpp_rgba(img, data);
        cursorImage.width = img->width;
        cursorImage.height = img->height;
        MultiSetCursorShape(ew, glfwCreateCursor(&cursorImage, hotspotX, hotspotY));
    }

    // _FULLSCREEN [mode][, _SMOOTH], handle&: mode 0 = window, 1 = _STRETCH, 2 = _SQUAREPIXELS. Full screen uses the
    // desktop mode of the monitor the window is on; the image keeps its shape (black bars), the window its image.
    void MultiSetFullscreen(int32_t id, int mode, bool smooth) {
        auto *ew = MultiFindMain(id);
        if (!ew || !ew->win)
            return;
        ew->fullSmooth = smooth;
        ew->needsRedraw = true;
        if ((mode != 0) == (ew->fullMode != 0)) {
            ew->fullMode = mode;
            return;
        }
        if (mode != 0) {
            GLFWmonitor *monitor = WindowGetCurrentMonitorInfo(ew->win);
            const GLFWvidmode *vm = monitor ? glfwGetVideoMode(monitor) : nullptr;
            if (!vm)
                return;
            glfwGetWindowPos(ew->win, &ew->savedX, &ew->savedY);
            glfwGetWindowSize(ew->win, &ew->savedW, &ew->savedH);
            ew->fullMode = mode;
            glfwSetWindowMonitor(ew->win, monitor, 0, 0, vm->width, vm->height, vm->refreshRate);
        } else {
            glfwSetWindowMonitor(ew->win, nullptr, ew->savedX, ew->savedY, ew->savedW, ew->savedH, 0);
            ew->fullMode = 0;
            libqb_mutex_guard guard(mwMutex);
            ew->resizeEvent = false;
        }
    }

    int MultiGetFullscreen(int32_t id, bool *smooth) {
        libqb_mutex_guard guard(mwMutex);
        auto *ew = MultiFindLocked(id);
        if (smooth)
            *smooth = ew && ew->fullMode && ew->fullSmooth;
        return ew ? ew->fullMode : 0;
    }

    void MultiSetAllowFullscreen(int32_t id, int mode, int smooth) {
        libqb_mutex_guard guard(mwMutex);
        if (auto *ew = MultiFindLocked(id)) {
            ew->allowMode = mode;
            ew->allowSmooth = smooth;
        }
    }

    // Alt+Enter in an extra window: true when it was used (full screen toggled)
    bool MultiAltEnter(ExtraWindow *ew) {
        if (ew->allowMode < 0)
            return false;
        int mode = ew->fullMode ? 0 : (ew->allowMode == 2 ? 2 : 1);
        bool smooth = ew->allowSmooth == 1;
        MultiSetFullscreen(ew->id, mode, smooth);
        return true;
    }

    // _RESIZE ON|OFF[, _STRETCH|_SMOOTH], handle&: on_off 1 = on, 2 = off, 0 = unchanged; smooth -1 = unchanged
    void MultiSetResizeMode(int32_t id, int on_off, int smooth) {
        auto *ew = MultiFindMain(id);
        if (!ew || !ew->win)
            return;
        if (smooth >= 0)
            ew->smooth = smooth != 0;
        ew->needsRedraw = true;
        if (on_off) {
            int32_t flags;
            {
                libqb_mutex_guard guard(mwMutex);
                flags = ew->flags;
            }
            flags = on_off == 1 ? (flags | MULTIWIN_STYLE_SIZEABLE) : (flags & ~MULTIWIN_STYLE_SIZEABLE);
            MultiSetStyle(id, flags);
        }
    }

    bool MultiGetSmooth(int32_t id) {
        libqb_mutex_guard guard(mwMutex);
        auto *ew = MultiFindLocked(id);
        return ew && ew->smooth;
    }

    // _WINDOWSIZELIMIT ..., handle& (-1 = no limit)
    void MultiSetSizeLimits(int32_t id, int minW, int minH, int maxW, int maxH) {
        auto *ew = MultiFindMain(id);
        if (!ew || !ew->win)
            return;
        auto lim = [](int v) { return v <= 0 ? GLFW_DONT_CARE : v; };
        glfwSetWindowSizeLimits(ew->win, lim(minW), lim(minH), lim(maxW), lim(maxH));
    }

    std::pair<int, int> MultiGetFramebufferSize(int32_t id) {
        auto *ew = MultiFindMain(id);
        int w = 0, h = 0;
        if (ew && ew->win)
            glfwGetFramebufferSize(ew->win, &w, &h);
        return {w, h};
    }

    const void *MultiGetNativeHandle(int32_t id, int32_t type) {
        auto *ew = MultiFindMain(id);
        if (!ew || !ew->win)
            return nullptr;
        return NativeHandleOf(ew->win, type);
    }

    // main thread. Extra windows are created, resized and destroyed on the main thread, so an ExtraWindow
    // found here stays valid until this function returns; mwMutex is not held while calling GLFW / Win32
    // (a synchronous WM_MOVE would re-enter the position callback, which takes mwMutex).
    ExtraWindow *MultiFindMain(int32_t id) {
        libqb_mutex_guard guard(mwMutex);
        return MultiFindLocked(id);
    }

    void MultiMove(int32_t id, int x, int y, bool center) {
        auto *ew = MultiFindMain(id);
        if (!ew || !ew->win)
            return;
        if (center) {
            // Like the main window's _MIDDLE: center the outer frame (title bar and borders included)
            // in the work area of the monitor the window is on.
            ew->centerPending = true;
            ew->centerDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
            MultiTryCenter(ew);
            return;
        }
        ew->centerPending = false; // an explicit move supersedes an uncommitted _MIDDLE
        glfwSetWindowPos(ew->win, x, y);
        libqb_mutex_guard guard(mwMutex);
        ew->posX = x;
        ew->posY = y;
    }

    // main thread, after each event batch: deferred _MIDDLE of extra windows (X11)
    void MultiFlushCenter() {
        std::vector<int32_t> ids;
        {
            libqb_mutex_guard guard(mwMutex);
            for (auto *ew : mwWindows)
                if (ew->centerPending)
                    ids.push_back(ew->id);
        }
        for (auto id : ids)
            if (auto *ew = MultiFindMain(id))
                MultiTryCenter(ew);
    }

    // main thread: center now if the geometry is known (or the deadline passed); else keep it pending
    void MultiTryCenter(ExtraWindow *ew) {
        GLFWwindow *w = ew->win;
        if (glfwGetWindowAttrib(w, GLFW_MAXIMIZED) == GLFW_TRUE || glfwGetWindowAttrib(w, GLFW_ICONIFIED) == GLFW_TRUE) {
            ew->centerPending = false;
            return;
        }
        const bool expired = std::chrono::steady_clock::now() >= ew->centerDeadline;
        int x = 0, y = 0;
#if defined(QB64_WINDOWS)
        (void)expired;
        ew->centerPending = false;
        const HWND hwnd = glfwGetWin32Window(w);
        RECT frame = {};
        MONITORINFO info = {};
        info.cbSize = sizeof(info);
        const HMONITOR target = hwnd ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST) : nullptr;
        if (!target || !GetMonitorInfoW(target, &info) || !GetWindowRect(hwnd, &frame))
            return;
        // Native outer rectangle and work area, both in desktop coordinates (see FlushWinCenter)
        const auto width = int64_t(frame.right) - frame.left, height = int64_t(frame.bottom) - frame.top;
        const auto workWidth = int64_t(info.rcWork.right) - info.rcWork.left, workHeight = int64_t(info.rcWork.bottom) - info.rcWork.top;
        if (width <= 0 || height <= 0 || workWidth <= 0 || workHeight <= 0)
            return;
        SetWindowPos(hwnd, nullptr, static_cast<int>(info.rcWork.left + (workWidth - width) / 2), static_cast<int>(info.rcWork.top + (workHeight - height) / 2),
                     0, 0, SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOSIZE);
        glfwGetWindowPos(w, &x, &y); // client origin after the move
#elif defined(QB64_LINUX)
        if (glfwGetPlatform() != GLFW_PLATFORM_X11) {
            ew->centerPending = false;
            return;
        }
        int ww = 0, wh = 0;
        glfwGetWindowSize(w, &ww, &wh);
        if (ew->sizeRequestPending) { // _SCREENSURFACE not applied by the WM yet
            if (!expired)
                return;
            ew->sizeRequestPending = false;
        }
        X11CenterFrame frame;
        const bool frameKnown = X11CenterGetFrame(frame, w);
        if (!frameKnown && !expired && glfwGetWindowAttrib(w, GLFW_VISIBLE) == GLFW_TRUE)
            return; // the WM has not reported the frame extents of a new window yet
        ew->centerPending = false;
        if (ww <= 0 || wh <= 0)
            return;
        const auto area = X11CenterGetWorkArea(ww, wh, w, WindowGetCurrentMonitorInfo(w));
        if (area.width <= 0 || area.height <= 0)
            return;
        std::tie(x, y) = X11CenterClientPosition(area, ww, wh, frame);
        glfwSetWindowPos(w, x, y);
#else
        (void)expired;
        ew->centerPending = false;
        // macOS: positions, sizes and work areas are all in points (see FlushMacCenter)
        auto *mon = WindowGetCurrentMonitorInfo(w);
        if (!mon)
            return;
        int ax = 0, ay = 0, aw = 0, ah = 0, ww = 0, wh = 0;
        glfwGetMonitorWorkarea(mon, &ax, &ay, &aw, &ah);
        int left = 0, top = 0, right = 0, bottom = 0;
        glfwGetWindowFrameSize(w, &left, &top, &right, &bottom);
        glfwGetWindowSize(w, &ww, &wh);
        if (aw <= 0 || ah <= 0 || ww <= 0 || wh <= 0)
            return;
        x = ax + (aw - (ww + left + right)) / 2 + left;
        y = ay + (ah - (wh + top + bottom)) / 2 + top;
        glfwSetWindowPos(w, x, y);
#endif
        libqb_mutex_guard guard(mwMutex);
        ew->posX = x;
        ew->posY = y;
    }

    // any thread: last known position (never waits for the window thread, e.g. while Windows is dragging a window)
    std::pair<int, int> MultiGetPos(int32_t id) {
        libqb_mutex_guard guard(mwMutex);
        if (auto *ew = MultiFindLocked(id))
            return {ew->posX, ew->posY};
        return {0, 0};
    }

    // any thread: remember the target at once (so _SCREENX reads it back) and move without waiting
    void MultiMoveAsync(int32_t id, int x, int y, bool center) {
        if (!center) {
            libqb_mutex_guard guard(mwMutex);
            if (auto *ew = MultiFindLocked(id)) {
                ew->posX = x;
                ew->posY = y;
            }
        }
        if (MessageIsMainThread())
            MultiMove(id, x, y, center);
        else
            MessageQueue(new MessageMultiCallAsync([id, x, y, center]() { GLUTEmu::Instance().MultiMove(id, x, y, center); }));
    }

    void MultiSetHidden(int32_t id, bool hide) {
        GLFWwindow *gw = nullptr;
        {
            libqb_mutex_guard guard(mwMutex);
            if (auto *ew = MultiFindLocked(id)) {
                ew->hidden = hide;
                ew->needsRedraw = true;
                gw = ew->win;
                if (!hide) { // _SCREENSHOW: back on top of its layer, like a window that was just opened
                    auto it = std::find(mwOrder.begin(), mwOrder.end(), id);
                    if (it != mwOrder.end()) {
                        mwOrder.erase(it);
                        mwOrder.insert(mwOrder.begin(), id);
                        MultiSortLocked();
                    }
                }
            }
        }
        // outside mwMutex: on macOS, showing a minimized window runs the focus / iconify callbacks
        // synchronously, and they lock mwMutex (extra windows are only destroyed on this thread)
        if (gw) {
            if (hide) {
                glfwHideWindow(gw);
            } else {
                glfwShowWindow(gw);
                MultiRestack(false); // the OS stacking follows (layers kept), without taking the focus
            }
        }
    }

    bool MultiIsHidden(int32_t id) {
        libqb_mutex_guard guard(mwMutex);
        auto *ew = MultiFindLocked(id);
        return ew ? ew->hidden : false;
    }

    // _SCREENORDER handleArray(): listed windows first (top first), the rest keep their order below; then by layer
    void MultiOrderList(const std::vector<int32_t> &ids) {
        {
            libqb_mutex_guard guard(mwMutex);
            if (mwOrder.empty() && !mwMainClosed)
                mwOrder.push_back(0);
            std::vector<int32_t> out;
            for (auto id : ids)
                if (std::find(mwOrder.begin(), mwOrder.end(), id) != mwOrder.end() && std::find(out.begin(), out.end(), id) == out.end())
                    out.push_back(id);
            if (out.empty())
                return;
            for (auto id : mwOrder)
                if (std::find(out.begin(), out.end(), id) == out.end())
                    out.push_back(id);
            mwOrder = out;
            MultiSortLocked();
        }
        MessageQueue(new MessageMultiRestack());
    }

    bool MultiSetLayer(int32_t id, int32_t layer) {
        layer = layer < 0 ? 0 : (layer > 255 ? 255 : layer);
        {
            libqb_mutex_guard guard(mwMutex);
            if (id == 0) {
                if (window == nullptr)
                    return false;
                mwMainLayer = layer;
            } else {
                auto *ew = MultiFindLocked(id);
                if (!ew)
                    return false;
                ew->layer = layer;
            }
            if (mwOrder.empty() && !mwMainClosed)
                mwOrder.push_back(0);
            MultiSortLocked();
        }
        MultiRunOnMain([this]() { MultiRestack(false); });
        return true;
    }

    int32_t MultiGetLayer(int32_t id) {
        libqb_mutex_guard guard(mwMutex);
        return MultiLayerLocked(id);
    }

    // main thread: window style flags (MULTIWIN_STYLE_*). _TRANSPARENT can only be chosen when a window is created.
    void MultiSetStyle(int32_t id, int32_t flags) {
        GLFWwindow *w = nullptr;
        {
            libqb_mutex_guard guard(mwMutex);
            if (id == 0) {
                w = window;
            } else if (auto *ew = MultiFindLocked(id)) {
                w = ew->win;
                ew->flags = (flags & ~MULTIWIN_STYLE_TRANSPARENT & MULTIWIN_STYLE_ALL) | (ew->flags & MULTIWIN_STYLE_TRANSPARENT);
                ew->needsRedraw = true;
            }
        }
        if (!w)
            return;
        if (id == 0) {
            WindowSetBordered(!(flags & MULTIWIN_STYLE_BORDERLESS));
            WindowSetFloating(flags & MULTIWIN_STYLE_ALWAYSONTOP);
            WindowSetMousePassthrough(flags & MULTIWIN_STYLE_MOUSEPASS);
        } else {
            glfwSetWindowAttrib(w, GLFW_DECORATED, (flags & MULTIWIN_STYLE_BORDERLESS) ? GLFW_FALSE : GLFW_TRUE);
            glfwSetWindowAttrib(w, GLFW_FLOATING, (flags & MULTIWIN_STYLE_ALWAYSONTOP) ? GLFW_TRUE : GLFW_FALSE);
            glfwSetWindowAttrib(w, GLFW_MOUSE_PASSTHROUGH, (flags & MULTIWIN_STYLE_MOUSEPASS) ? GLFW_TRUE : GLFW_FALSE);
        }
        glfwSetWindowAttrib(w, GLFW_RESIZABLE, (flags & MULTIWIN_STYLE_SIZEABLE) ? GLFW_TRUE : GLFW_FALSE);
    }

    // main thread
    int32_t MultiGetStyle(int32_t id) {
        GLFWwindow *w = nullptr;
        {
            libqb_mutex_guard guard(mwMutex);
            if (id == 0)
                w = window;
            else if (auto *ew = MultiFindLocked(id))
                return ew->flags;
        }
        if (!w)
            return 0;
        int32_t f = 0;
        if (glfwGetWindowAttrib(w, GLFW_DECORATED) != GLFW_TRUE)
            f |= MULTIWIN_STYLE_BORDERLESS;
        if (glfwGetWindowAttrib(w, GLFW_FLOATING) == GLFW_TRUE)
            f |= MULTIWIN_STYLE_ALWAYSONTOP;
        if (glfwGetWindowAttrib(w, GLFW_MOUSE_PASSTHROUGH) == GLFW_TRUE)
            f |= MULTIWIN_STYLE_MOUSEPASS;
        if (glfwGetWindowAttrib(w, GLFW_RESIZABLE) == GLFW_TRUE)
            f |= MULTIWIN_STYLE_SIZEABLE;
        if (glfwGetWindowAttrib(w, GLFW_TRANSPARENT_FRAMEBUFFER) == GLFW_TRUE)
            f |= MULTIWIN_STYLE_TRANSPARENT;
        return f;
    }

    // main thread
    void MultiSetOpacity(int32_t id, int32_t opacity) {
        opacity = opacity < 0 ? 0 : (opacity > 255 ? 255 : opacity);
        if (id == 0) {
            mwMainOpacity = opacity;
            WindowSetOpacity(opacity / 255.0f);
            return;
        }
        libqb_mutex_guard guard(mwMutex);
        if (auto *ew = MultiFindLocked(id)) {
            ew->opacity = opacity;
            glfwSetWindowOpacity(ew->win, opacity / 255.0f);
        }
    }

    // main thread
    int32_t MultiGetOpacity(int32_t id) {
        if (id == 0)
            return mwMainOpacity;
        libqb_mutex_guard guard(mwMutex);
        auto *ew = MultiFindLocked(id);
        return ew ? ew->opacity : 255;
    }

    // any thread: true once after the user resized the window (_RESIZE(handle))
    bool MultiTakeResize(int32_t id) {
        libqb_mutex_guard guard(mwMutex);
        auto *ew = MultiFindLocked(id);
        if (!ew || !ew->resizeEvent)
            return false;
        ew->resizeEvent = false;
        return true;
    }

    // any thread: client size of the window in screen coordinates (_RESIZEWIDTH/_RESIZEHEIGHT(handle))
    std::pair<int, int> MultiGetWindowSize(int32_t id) {
        libqb_mutex_guard guard(mwMutex);
        if (auto *ew = MultiFindLocked(id))
            return {ew->winW, ew->winH};
        return {0, 0};
    }

    // any thread: the window's image changed size (_SCREENSURFACE). The window is resized to match,
    // unless the user has resized it again since the program last checked _RESIZE(handle):
    // the program will answer that newer size itself, and resizing now would fight the user's drag.
    void MultiResizeImage(int32_t id, int32_t w, int32_t h) {
        {
            libqb_mutex_guard guard(mwMutex);
            auto *ew = MultiFindLocked(id);
            if (!ew)
                return;
            ew->imgW = w;
            ew->imgH = h;
            ew->hasPending = false; // a frame of the old size is never shown
            ew->needsRedraw = true;
        }
        auto apply = [id, w, h]() {
            auto &instance = GLUTEmu::Instance();
            GLFWwindow *gw = nullptr;
            {
                libqb_mutex_guard guard(instance.mwMutex);
                auto *ew = instance.MultiFindLocked(id);
                if (!ew || ew->resizeEvent || (ew->winW == w && ew->winH == h) || ew->imgW != w || ew->imgH != h)
                    return;
                gw = ew->win;
                ew->sizeRequestPending = true; // for a deferred _MIDDLE (X11)
                ew->sizeRequestW = w;
                ew->sizeRequestH = h;
            }
            glfwSetWindowSize(gw, w, h);
        };
        if (MessageIsMainThread())
            apply();
        else
            MessageQueue(new MessageMultiCallAsync(apply));
    }

    // ---- keyboard per screen, _KEYSOURCE (main thread) ----
    // Every key event goes to the keyboard state of the window it came from (keyboard.cpp keeps one per screen);
    // INKEY$, _KEYHIT, INPUT... read the key source's state, _KEYHIT(h&) / _KEYDOWN(k&, h&) read any screen's.
    void MultiKeyEvent(int32_t id, bool isChar, GLUTEmu_KeyboardKey key, int scancode, GLUTEmu_ButtonAction action, int mods, char32_t codepoint) {
        keyboard_select_target(id);
        if (isChar) {
            if (keyboardCharacterFunction)
                keyboardCharacterFunction(codepoint, mods);
        } else if (keyboardButtonFunction) {
            keyboardButtonFunction(key, scancode, action, mods);
        }
        keyboard_reset_target();
    }

    // a program window got or lost the focus
    void MultiKeyFocus(int32_t id, bool focused) {
        if (!focused)
            keyboard_release_screen(id); // its held keys are released (_KEYDOWN(k, h&) is true only while h& has the focus)
    }

    // a window was closed: its keys are dropped
    void MultiKeyWindowClosed(int32_t id) {
        keyboard_forget_screen(id);
    }

    // _WINDOWHASFOCUS(h&): window id (0 = main) has the focus
    bool MultiHasFocus(int32_t id) {
        if (id == 0)
            return isWindowFocused;
        libqb_mutex_guard guard(mwMutex);
        auto *ew = MultiFindLocked(id);
        return ew && ew->focused;
    }


    bool MultiFindWindow(int32_t id) {
        libqb_mutex_guard guard(mwMutex);
        return MultiFindLocked(id) != nullptr;
    }

    int32_t MultiHover() const {
        return mwHover;
    }

    int32_t MultiEventWindow() const {
        return mwEventWindow;
    }

    [[nodiscard]] bool MainLoopIsRunning() const {
        return isMainLoopRunning;
    }

    [[nodiscard]] bool MessageIsMainThread() const {
        return std::this_thread::get_id() == mainThreadId;
    }

    void MessageQueue(Message *msg) {
        {
            libqb_mutex_guard guard(msgQueueMutex);
            msgQueue.push(msg);
        }
        glfwPostEmptyEvent();
    }

    [[nodiscard]] double TimeGet() const {
        return glfwGetTime();
    }

    void TimeSet(double time) const {
        glfwSetTime(time);
    }

    static GLUTEmu &Instance() {
        static GLUTEmu instance;
        return instance;
    }

    GLUTEmu(const GLUTEmu &) = delete;
    GLUTEmu &operator=(const GLUTEmu &) = delete;
    GLUTEmu(GLUTEmu &&) = delete;
    GLUTEmu &operator=(GLUTEmu &&) = delete;

  private:
    GLUTEmu() {
        mainThreadId = std::this_thread::get_id();
        msgQueueMutex = libqb_mutex_new();
        mwMutex = libqb_mutex_new();

#ifdef QB64_WINDOWS
        // Set the Windows multimedia timer resolution to 1ms, matching FreeGLUT's behavior.
        auto result = timeBeginPeriod(1);
        if (result == TIMERR_NOERROR) {
            libqb_log_trace("Windows timer resolution set to 1ms");
        } else {
            libqb_log_warn("Failed to set Windows timer resolution, result code: %d", result);
        }
#endif

        // Listen for GLFW error messages and route them to libqb logging
        glfwSetErrorCallback([](int error_code, const char *description) { libqb_log_error("GLFW error %d: %s", error_code, description); });

#ifdef QB64_LINUX
        if (glfwPlatformSupported(GLFW_PLATFORM_X11) == GLFW_TRUE) {
            glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
            libqb_log_trace("Forcing GLFW to use X11 platform");
        } else {
            libqb_log_warn("X11 platform not supported by GLFW, some features may not work correctly");
        }
#endif

        if (glfwInit() == GLFW_TRUE) {
            libqb_log_trace("GLFW %s initialized", glfwGetVersionString());
            monitor = WindowGetCurrentMonitorInfo();
        } else {
            // This will get caught outside because the window creation will fail
            libqb_log_error("Failed to initialize GLFW");
        }
    }

    ~GLUTEmu() {
        if (cursor != nullptr) {
            glfwDestroyCursor(cursor);
            cursor = nullptr;
            libqb_log_trace("Mouse cursor destroyed");
        }

        if (window != nullptr) {
#if defined(QB64_WINDOWS)
            // Detach the subclass and unbind/release the child DC while the
            // GLFW parent/context are still alive. GLFW destroys its HGLRC.
            winSurface.Destroy();
#endif
            glfwDestroyWindow(window);
            window = nullptr;
            libqb_log_trace("Window closed");
        }

        glfwTerminate();
        libqb_log_trace("GLFW terminated");

#ifdef QB64_WINDOWS
        auto result = timeEndPeriod(1);
        if (result == TIMERR_NOERROR) {
            libqb_log_trace("Windows timer resolution reset to default");
        } else {
            libqb_log_warn("Failed to reset Windows timer resolution, result code: %d", result);
        }
#endif

        if (msgQueueMutex != nullptr) {
            libqb_mutex_free(msgQueueMutex);
            msgQueueMutex = nullptr;
        }
    }

    void StoreWindowContentScale(float x, float y) {
        windowContentScaleX.store(std::isfinite(x) && x > 0.0f ? x : 1.0f);
        windowContentScaleY.store(std::isfinite(y) && y > 0.0f ? y : 1.0f);
    }

    [[nodiscard]] std::pair<double, double> WindowedClientScale() const {
        // Win32 uses DPI-adjusted client dimensions in this compatibility layer.
        // X11 reports sizes and cursor positions directly in physical pixels;
        // do not reinterpret them as logical DPI-scaled units.
        // Cocoa/Wayland already use logical screen coordinates.
        if (usesDpiScaledClient)
            return WindowGetContentScale();
        return {1.0, 1.0};
    }

    [[nodiscard]] std::pair<double, double> WindowClientScale() const {
        // Exclusive fullscreen uses the native monitor mode, preserving Main's
        // fullscreen geometry and pointer mapping. Scale only windowed clients.
        return glfwGetWindowMonitor(window) ? std::pair{1.0, 1.0} : WindowedClientScale();
    }

    static int ScaleClientDimension(int dimension, double factor) {
        const auto scaled = std::round(dimension * factor);
        return static_cast<int>(std::clamp(scaled, dimension > 0 ? 1.0 : 0.0, static_cast<double>(std::numeric_limits<int>::max())));
    }

    void ReadLogicalWindowSize() {
        int width, height;
        glfwGetWindowSize(window, &width, &height);
        const auto [sx, sy] = WindowClientScale();
        windowWidth = ScaleClientDimension(width, 1.0 / sx);
        windowHeight = ScaleClientDimension(height, 1.0 / sy);
    }

    [[nodiscard]] std::pair<double, double> LogicalCursorPosition(double x, double y) const {
        if (glfwGetInputMode(window, GLFW_CURSOR) == GLFW_CURSOR_DISABLED)
            return {x, y};
        const auto [sx, sy] = WindowClientScale();
        return {x / sx, y / sy};
    }

    [[nodiscard]] std::pair<double, double> ReadLogicalCursorPosition() const {
        double x, y;
        glfwGetCursorPos(window, &x, &y);
        return LogicalCursorPosition(x, y);
    }

#if defined(QB64_WINDOWS)
    void AdjustWinTrackingLimits(MINMAXINFO &limits) {
        // GLFW/DefWindowProc have already supplied the native defaults and
        // explicit limits. The default maximum tracking rectangle is normally
        // tied to the desktop, even for a programmatic SCREEN resize. Raising
        // that default to at least the requested or actual client size lets
        // oversized windows survive both the resize and subsequent moves.
        // Never replace an explicit BASIC maximum, a minimum tracking size,
        // or the maximized rectangle (ptMaxSize / ptMaxPosition).
        if (!window || glfwGetWindowMonitor(window) || (windowMaxWidth >= 0 && windowMaxHeight >= 0))
            return;

        auto [sx, sy] = WindowedClientScale();
        if ((winDpiChangeDepth || winProgramResizeActive) && usesDpiScaledClient) {
            // Match the native limit conversion in WindowSetSizeLimits while
            // the published scale still describes the previous monitor.
            float xScale = 1.0f, yScale = 1.0f;
            glfwGetWindowContentScale(window, &xScale, &yScale);
            sx = std::isfinite(xScale) && xScale > 0.0f ? xScale : 1.0f;
            sy = std::isfinite(yScale) && yScale > 0.0f ? yScale : 1.0f;
        }

        // MINMAXINFO measures the outer HWND, not the BASIC client. Use the
        // same DPI-aware frame calculation as GLFW's own Win32 resize path.
        int left = 0, top = 0, right = 0, bottom = 0;
        glfwGetWindowFrameSize(window, &left, &top, &right, &bottom);
        int clientWidth = std::max(ScaleClientDimension(winTrackClientWidth, sx), winPendingTrackWidth);
        int clientHeight = std::max(ScaleClientDimension(winTrackClientHeight, sy), winPendingTrackHeight);
        if (glfwGetWindowAttrib(window, GLFW_MAXIMIZED) != GLFW_TRUE && glfwGetWindowAttrib(window, GLFW_ICONIFIED) != GLFW_TRUE) {
            // Preserve an exact native client even when DPI rounding means the
            // cached logical size converts back to one pixel less.
            int actualWidth = 0, actualHeight = 0;
            glfwGetWindowSize(window, &actualWidth, &actualHeight);
            clientWidth = std::max(clientWidth, actualWidth);
            clientHeight = std::max(clientHeight, actualHeight);
        }
        const auto outerWidth = static_cast<int64_t>(clientWidth) + left + right;
        const auto outerHeight = static_cast<int64_t>(clientHeight) + top + bottom;
        const auto raiseDefault = [](LONG &nativeLimit, int64_t outer) {
            // Do not overflow the signed Win32 tracking coordinate, and do
            // not lower a larger native default (including the other axis).
            if (outer > nativeLimit && outer <= std::numeric_limits<LONG>::max())
                nativeLimit = static_cast<LONG>(outer);
        };
        if (windowMaxWidth < 0)
            raiseDefault(limits.ptMaxTrackSize.x, outerWidth);
        if (windowMaxHeight < 0)
            raiseDefault(limits.ptMaxTrackSize.y, outerHeight);
    }

    void HandleWinDpiChange(bool beginning) {
        // The parent HWND and all GLFW callbacks are on the owner thread.
        // Preserve the outer transaction across any nested DPI messages.
        if (!usesDpiScaledClient)
            return;
        if (beginning) {
            if (winProgramResizeActive)
                winProgramResizeDpiChanged = true;
            if (winDpiChangeDepth++ == 0) {
                // GLFW stores size limits in native client pixels. A minimum
                // of 640 logical pixels becomes 960 at 150% DPI. Leaving that
                // limit installed while returning to 100% can prevent the
                // suggested rectangle from shrinking to 640. Clear only the
                // native limits; keep the logical limits in our window state.
                if (windowMinWidth >= 0 || windowMinHeight >= 0 || windowMaxWidth >= 0 || windowMaxHeight >= 0)
                    glfwSetWindowSizeLimits(window, GLFW_DONT_CARE, GLFW_DONT_CARE, GLFW_DONT_CARE, GLFW_DONT_CARE);
            }
            return;
        }
        if (winDpiChangeDepth > 1) {
            --winDpiChangeDepth;
            return;
        }
        if (!winDpiChangeDepth)
            return;

        // Reinstall the logical limits at the new DPI while the guard is
        // still active: GLFW may synchronously resize/repaint when doing so.
        WindowSetSizeLimits(windowMinWidth, windowMinHeight, windowMaxWidth, windowMaxHeight);

        // The published windowWidth/windowHeight still describe the logical
        // client before WM_DPICHANGED: SyncWinDpiSize has been guarded for the
        // entire transaction. Windows' suggested OUTER rectangle can produce
        // a client size off by several pixels after non-client DPI rounding.
        // Converting that size back to logical units would make a DPI-only
        // move look like a BASIC resize. In the text IDE, even a small height
        // deficit can remove a whole row and accumulate on every round trip.
        // Derive the new native CLIENT size from the unchanged logical size,
        // not from the rounded suggested rectangle. Keep the native position
        // chosen by GLFW/Windows and use GLFW's existing client-size API.
        // A single correction is sufficient; do not loop or fabricate a size
        // if the OS constrains the request. The final sync reports the actual
        // result, and ordinary user/programmatic resizes outside this DPI
        // transaction continue to follow the normal callback path.
        float xScale = 1.0f, yScale = 1.0f;
        glfwGetWindowContentScale(window, &xScale, &yScale);
        const double sx = std::isfinite(xScale) && xScale > 0.0f ? xScale : 1.0f;
        const double sy = std::isfinite(yScale) && yScale > 0.0f ? yScale : 1.0f;
        const auto oldScale = WindowGetContentScale();
        // During a programmatic resize the caller owns the new logical size.
        // Its final correction runs after the outer SetWindowPos returns;
        // preserving the old logical client here would undo that request.
        if (!winProgramResizeActive && (sx != oldScale.first || sy != oldScale.second) && windowWidth > 0 && windowHeight > 0 &&
            !glfwGetWindowMonitor(window) && glfwGetWindowAttrib(window, GLFW_MAXIMIZED) != GLFW_TRUE &&
            glfwGetWindowAttrib(window, GLFW_ICONIFIED) != GLFW_TRUE) {
            const int targetWidth = ScaleClientDimension(windowWidth, sx);
            const int targetHeight = ScaleClientDimension(windowHeight, sy);
            int actualWidth = 0, actualHeight = 0;
            glfwGetWindowSize(window, &actualWidth, &actualHeight);
            if (actualWidth > 0 && actualHeight > 0 && (actualWidth != targetWidth || actualHeight != targetHeight)) {
                libqb_log_trace("Windows DPI client correction: %dx%d -> %dx%d (logical %dx%d)", actualWidth, actualHeight, targetWidth, targetHeight,
                                windowWidth, windowHeight);
                glfwSetWindowSize(window, targetWidth, targetHeight);
            }
        }

        // Commit only after native limits and client geometry are coherent.
        // Both resize callbacks and repaint stay guarded until this point.
        --winDpiChangeDepth;
        if (!winProgramResizeActive) {
            SyncWinDpiSize();
            if (isWindowRefreshPending)
                winSurface.RequestRefresh();
        }
    }

    void SyncWinDpiSize() {
        if (winDpiChangeDepth || winProgramResizeActive)
            return; // A nested WM_SIZE/content-scale callback is not the final geometry.
        if (glfwGetWindowAttrib(window, GLFW_ICONIFIED) == GLFW_TRUE)
            return; // Keep the last usable geometry while minimized.
        if (!winSurface.Resize()) {
            libqb_log_error("Windows WGL surface: cannot synchronize the drawable");
            // Track the GLFW geometry even if resizing the child failed. A
            // later notification can retry resizing the drawable.
        }

        int width = 0, height = 0, fbWidth = 0, fbHeight = 0;
        glfwGetWindowSize(window, &width, &height);
        glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
        if (width <= 0 || height <= 0 || fbWidth <= 0 || fbHeight <= 0)
            return;

        const auto oldScale = WindowGetContentScale();
        float xScale = 1.0f, yScale = 1.0f;
        glfwGetWindowContentScale(window, &xScale, &yScale);
        StoreWindowContentScale(xScale, yScale);
        const bool scaleChanged = oldScale != WindowGetContentScale();
        const bool fullscreen = glfwGetWindowMonitor(window) != nullptr;
        const bool modeChanged = fullscreen != metricsFullscreen;
        const auto [sx, sy] = WindowClientScale();
        const auto logicalSize = [&](int native, int previousNative, int previousLogical, double scale) {
            // Windows can round the suggested DPI rectangle differently than
            // the client conversion. Keep a one-pixel discrepancy at the DPI
            // boundary from becoming a resize event or cumulative size drift.
            if (!modeChanged && ((!scaleChanged && native == previousNative) ||
                                 (scaleChanged && previousLogical > 0 && std::abs(native - ScaleClientDimension(previousLogical, scale)) <= 1)))
                return previousLogical;
            return ScaleClientDimension(native, 1.0 / scale);
        };
        const int logicalWidth = logicalSize(width, nativeWindowWidth, windowWidth, sx);
        const int logicalHeight = logicalSize(height, nativeWindowHeight, windowHeight, sy);
        const bool windowChanged = windowWidth != logicalWidth || windowHeight != logicalHeight;
        const bool framebufferChanged = framebufferWidth != fbWidth || framebufferHeight != fbHeight;
        nativeWindowWidth = width;
        nativeWindowHeight = height;
        metricsFullscreen = fullscreen;
        windowWidth = logicalWidth;
        windowHeight = logicalHeight;
        framebufferWidth = fbWidth;
        framebufferHeight = fbHeight;

        // Track the actual normal client, not the fullscreen/maximized size.
        // In particular a smaller SCREEN or manual resize must release the
        // previous oversized allowance. Keep the saved normal size through
        // fullscreen/maximize so that restoring it cannot be desktop-clamped.
        if (!fullscreen && glfwGetWindowAttrib(window, GLFW_MAXIMIZED) != GLFW_TRUE) {
            winTrackClientWidth = logicalWidth;
            winTrackClientHeight = logicalHeight;
        }

        // Update both caches before either callback can observe them. A DPI-only
        // change invalidates the framebuffer, but is not a logical BASIC resize.
        if (windowChanged || framebufferChanged || scaleChanged || modeChanged)
            libqb_log_trace("Windows client %dx%d, logical %dx%d, framebuffer %dx%d, scale %gx%g", width, height, logicalWidth, logicalHeight, fbWidth,
                            fbHeight, xScale, yScale);
        if (windowChanged && windowResizedFunction)
            windowResizedFunction(logicalWidth, logicalHeight);
        if ((framebufferChanged || scaleChanged || modeChanged) && windowFramebufferResizedFunction)
            windowFramebufferResizedFunction(fbWidth, fbHeight);
        if (windowChanged || framebufferChanged || scaleChanged || modeChanged)
            winSurface.RequestRefresh();
    }
#endif

    /// @brief Get the monitor that the window is currently on, or the primary monitor if the window is not created or not on any monitor.
    /// See the discussion at https://github.com/glfw/glfw/issues/1699
    GLFWmonitor *WindowGetCurrentMonitorInfo(GLFWwindow *forWindow = nullptr) {
        GLFWwindow *window = forWindow ? forWindow : this->window; // multi-window: any window
        GLFWmonitor *best = nullptr;

        if (window != nullptr) {
            best = glfwGetWindowMonitor(window);
            if (best == nullptr) {
                int wx, wy, ww, wh;
                glfwGetWindowPos(window, &wx, &wy);
                glfwGetWindowSize(window, &ww, &wh);

                int count = 0;
                auto *monitors = glfwGetMonitors(&count);
                int bestOverlap = 0;

                for (int i = 0; i < count; i++) {
                    int mx, my, mw, mh;
                    glfwGetMonitorPos(monitors[i], &mx, &my);
                    auto mode = glfwGetVideoMode(monitors[i]);
                    if (mode == nullptr) {
                        continue;
                    }
                    mw = mode->width;
                    mh = mode->height;

                    // Cocoa video modes are already in points (CGDisplayModeGetWidth),
                    // the same units as window positions: no content-scale division.

                    auto overlapW = std::max(0, std::min(wx + ww, mx + mw) - std::max(wx, mx));
                    auto overlapH = std::max(0, std::min(wy + wh, my + mh) - std::max(wy, my));
                    auto overlap = overlapW * overlapH;

                    if (overlap > bestOverlap) {
                        bestOverlap = overlap;
                        best = monitors[i];
                    }
                }
            }
        } else {
            libqb_log_warn("Window not created, using primary monitor");
        }

        if (best == nullptr) {
            best = glfwGetPrimaryMonitor();
        }

        if (best != nullptr) {
            const auto *mode = glfwGetVideoMode(best);
            if (mode != nullptr) {
                int desktopWidth = mode->width;
                int desktopHeight = mode->height;
                const int refreshRate = mode->refreshRate;
#if defined(QB64_WINDOWS)
                // The legacy BASIC desktop dimensions describe the primary monitor
                // in 96-DPI logical units, independent of the window's monitor.
                // Keep the selected monitor and its native video mode for fullscreen,
                // and preserve the existing _DESKTOPREFRESHRATE semantics.
                if (auto *primary = glfwGetPrimaryMonitor()) {
                    if (const auto *primaryMode = glfwGetVideoMode(primary)) {
                        float xScale = 1.0f, yScale = 1.0f;
                        glfwGetMonitorContentScale(primary, &xScale, &yScale);
                        const double sx = std::isfinite(xScale) && xScale > 0.0f ? xScale : 1.0;
                        const double sy = std::isfinite(yScale) && yScale > 0.0f ? yScale : 1.0;
                        desktopWidth = ScaleClientDimension(primaryMode->width, 1.0 / sx);
                        desktopHeight = ScaleClientDimension(primaryMode->height, 1.0 / sy);
                    }
                }
#elif defined(QB64_LINUX)
                // Use the primary monitor's desktop coordinate extent, not its
                // physical video mode. XRandR monitor geometry includes output
                // transforms (e.g. 1920x1080 at 150% occupies 1280x720).
                if (auto *primary = glfwGetPrimaryMonitor()) {
                    if (const auto *primaryMode = glfwGetVideoMode(primary)) {
                        if (primaryMode->width > 0 && primaryMode->height > 0) {
                            desktopWidth = primaryMode->width;
                            desktopHeight = primaryMode->height;
                        }
                    }
                    if (glfwGetPlatform() == GLFW_PLATFORM_X11) {
                        if (auto *display = glfwGetX11Display()) {
                            int major = 0, minor = 0;
                            const RROutput output = glfwGetX11Monitor(primary);
                            if (output != None && XRRQueryVersion(display, &major, &minor) && (major > 1 || (major == 1 && minor >= 5))) {
                                int count = 0;
                                if (auto *monitors = XRRGetMonitors(display, DefaultRootWindow(display), True, &count)) {
                                    for (int i = 0; i < count; ++i) {
                                        const auto &info = monitors[i];
                                        // Do not mistake a user-defined monitor grouping
                                        // spanning several outputs for one physical output.
                                        if (info.noutput == 1 && info.outputs && info.outputs[0] == output && info.width > 0 && info.height > 0) {
                                            desktopWidth = info.width;
                                            desktopHeight = info.height;
                                            break;
                                        }
                                    }
                                    XRRFreeMonitors(monitors);
                                }
                            }
                        }
                    }
                }
#endif
                screenMode = {desktopWidth, desktopHeight, refreshRate};
            }
        }

        return best;
    }

    int KeyboardUpdateLockKeyModifier(GLUTEmu_KeyboardKey key, int mods) {
#if defined(QB64_WINDOWS)

        switch (key) {
        case GLUTEmu_KeyboardKey::ScrollLock:
            mods = (GetKeyState(VK_SCROLL) & 0x0001) ? (mods | GLUTEmu_KeyboardKeyModifier::ScrollLock) : (mods & ~GLUTEmu_KeyboardKeyModifier::ScrollLock);
            break;

        case GLUTEmu_KeyboardKey::CapsLock:
            mods = (GetKeyState(VK_CAPITAL) & 0x0001) ? (mods | GLUTEmu_KeyboardKeyModifier::CapsLock) : (mods & ~GLUTEmu_KeyboardKeyModifier::CapsLock);
            break;

        case GLUTEmu_KeyboardKey::NumLock:
            mods = (GetKeyState(VK_NUMLOCK) & 0x0001) ? (mods | GLUTEmu_KeyboardKeyModifier::NumLock) : (mods & ~GLUTEmu_KeyboardKeyModifier::NumLock);
            break;

        default:
            break;
        }

#elif defined(QB64_LINUX)

        auto dpy = glfwGetX11Display();
        if (dpy) {
            static bool initialized = false;
            static unsigned int capsMask = 0;
            static unsigned int numMask = 0;

            if (!initialized) {
                auto get_mask = [dpy](const char *name) -> unsigned int {
                    auto atom = XInternAtom(dpy, name, True);
                    if (atom == None)
                        return 0;
                    int ndx;
                    Bool state;
                    XkbIndicatorMapRec map;
                    Bool real;
                    if (XkbGetNamedIndicator(dpy, atom, &ndx, &state, &map, &real)) {
                        return 1u << ndx;
                    }
                    return 0;
                };
                capsMask = get_mask("Caps Lock");
                numMask = get_mask("Num Lock");
                initialized = true;
            }

            unsigned int n = 0;
            if (XkbGetIndicatorState(dpy, XkbUseCoreKbd, &n) == Success) {
                if (capsMask) {
                    mods = (n & capsMask) ? (mods | GLUTEmu_KeyboardKeyModifier::CapsLock) : (mods & ~GLUTEmu_KeyboardKeyModifier::CapsLock);
                }
                if (numMask) {
                    mods = (n & numMask) ? (mods | GLUTEmu_KeyboardKeyModifier::NumLock) : (mods & ~GLUTEmu_KeyboardKeyModifier::NumLock);
                }

                mods = keyboardScrollLockState ? (mods | GLUTEmu_KeyboardKeyModifier::ScrollLock) : (mods & ~GLUTEmu_KeyboardKeyModifier::ScrollLock);
            }
        } else {
            // No indicator API, toggle manually
            if (key == GLUTEmu_KeyboardKey::ScrollLock) {
                // We need this for scroll lock only since GLFW supports caps lock and num lock natively
                mods = keyboardScrollLockState ? (mods | GLUTEmu_KeyboardKeyModifier::ScrollLock) : (mods & ~GLUTEmu_KeyboardKeyModifier::ScrollLock);
            } else {
                libqb_log_warn("Lock key modifier query not available for key = %d on this platform", int(key));
            }
        }

#elif defined(QB64_MACOSX)

        // Only Caps Lock is detectable via public API on macOS
        CGEventFlags flags = CGEventSourceFlagsState(kCGEventSourceStateCombinedSessionState);
        mods = (flags & kCGEventFlagMaskAlphaShift) != 0 ? (mods | GLUTEmu_KeyboardKeyModifier::CapsLock) : (mods & ~GLUTEmu_KeyboardKeyModifier::CapsLock);

        // GLFW on macOS does not support NumLock or ScrollLock natively, so we emulate them both
        mods = keyboardNumLockState ? (mods | GLUTEmu_KeyboardKeyModifier::NumLock) : (mods & ~GLUTEmu_KeyboardKeyModifier::NumLock);
        mods = keyboardScrollLockState ? (mods | GLUTEmu_KeyboardKeyModifier::ScrollLock) : (mods & ~GLUTEmu_KeyboardKeyModifier::ScrollLock);

#endif

        return mods;
    }

#if defined(QB64_WINDOWS)
    bool WindowLoadResourceIconNative(int resourceId = 0) {
        static HICON hBigIcon = nullptr;
        static HICON hSmallIcon = nullptr;

        auto hWnd = glfwGetWin32Window(window);
        if (hWnd == nullptr) {
            libqb_log_error("Failed to get native window handle for setting icon");
            return false;
        }

        if (hBigIcon != nullptr) {
            DestroyIcon(hBigIcon);
            hBigIcon = nullptr;
        }

        if (hSmallIcon != nullptr) {
            DestroyIcon(hSmallIcon);
            hSmallIcon = nullptr;
        }

        if (hBigIcon == nullptr && hSmallIcon == nullptr) {
            auto hInst = GetModuleHandle(nullptr);

            hBigIcon = reinterpret_cast<HICON>(
                LoadImageA(hInst, MAKEINTRESOURCEA(resourceId), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));

            if (hBigIcon == nullptr) {
                hBigIcon = reinterpret_cast<HICON>(LoadImageA(hInst, MAKEINTRESOURCEA(resourceId), IMAGE_ICON, 0, 0, LR_DEFAULTCOLOR | LR_DEFAULTSIZE));
            }

            if (hBigIcon == nullptr) {
                hBigIcon = reinterpret_cast<HICON>(LoadImageA(hInst, MAKEINTRESOURCEA(resourceId), IMAGE_ICON, 0, 0, LR_DEFAULTCOLOR));
            }

            hSmallIcon = reinterpret_cast<HICON>(
                LoadImageA(hInst, MAKEINTRESOURCEA(resourceId), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));

            if (hSmallIcon == nullptr) {
                hSmallIcon = reinterpret_cast<HICON>(LoadImageA(hInst, MAKEINTRESOURCEA(resourceId), IMAGE_ICON, 0, 0, LR_DEFAULTCOLOR | LR_DEFAULTSIZE));
            }

            if (hSmallIcon == nullptr) {
                hSmallIcon = reinterpret_cast<HICON>(LoadImageA(hInst, MAKEINTRESOURCEA(resourceId), IMAGE_ICON, 0, 0, LR_DEFAULTCOLOR));
            }
        }

        if (hBigIcon != nullptr) {
            SendMessage(hWnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hBigIcon));
            libqb_log_trace("Big resource icon loaded successfully");
        } else {
            libqb_log_warn("Failed to load big resource icon");
        }

        if (hSmallIcon != nullptr) {
            SendMessage(hWnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hSmallIcon));
            libqb_log_trace("Small resource icon loaded successfully");
        } else {
            libqb_log_warn("Failed to load small resource icon");
        }

        MultiSetIconNative(hBigIcon, hSmallIcon); // multi-window: program-wide icon
        return hBigIcon != nullptr && hSmallIcon != nullptr;
    }
#elif defined(QB64_LINUX)
    bool WindowLoadResourceIconNative(int resourceId = 0) {
        (void)resourceId;
        libqb_log_warn("WindowLoadResourceIconNative is not implemented on Linux, using default icon");
        return false;
    }
#elif defined(QB64_MACOSX)
    bool WindowLoadResourceIconNative(int resourceId = 0) {
        (void)resourceId;
        libqb_log_warn("WindowLoadResourceIconNative is not implemented on macOS, using default icon");
        return false;
    }
#endif

    void MessageProcess() {
        std::queue<Message *> localQueue;
        {
            libqb_mutex_guard guard(msgQueueMutex);
            std::swap(msgQueue, localQueue);
        }

        while (!localQueue.empty()) {
            auto *msg = localQueue.front();
            localQueue.pop();
            msg->Execute();
            msg->Finish();
        }
    }

    static constexpr uint8_t Icon32bppRGBA16x16[] = {
        0,   0,   0,  0,   0,   0,   0,   0,   1,   1,   1,   5,   56,  7,  7,  85,  86,  18, 18, 150, 49,  81,  89,  190, 37,  71,  79,  139, 3,   4,  5,  15,
        6,   8,   25, 48,  17,  28,  110, 153, 27,  36,  111, 189, 79,  18, 23, 154, 55,  7,  7,  84,  1,   1,   1,   3,   0,   0,   0,   0,   0,   0,  0,  0,
        0,   0,   0,  0,   2,   2,   2,   9,   163, 9,   9,   201, 195, 6,  6,  219, 34,  53, 58, 121, 39,  75,  82,  147, 38,  74,  82,  146, 27,  50, 56, 103,
        10,  14,  50, 82,  25,  43,  170, 226, 25,  43,  173, 226, 14,  16, 46, 93,  190, 7,  7,  215, 150, 10,  10,  187, 2,   2,   2,   9,   0,   0,  0,  0,
        26,  5,   5,  45,  108, 11,  11,  151, 224, 7,   7,   252, 85,  7,  7,  113, 15,  27, 30, 63,  56,  111, 122, 206, 59,  120, 133, 210, 18,  32, 35, 77,
        10,  14,  48, 82,  24,  42,  167, 223, 25,  40,  156, 218, 10,  14, 49, 82,  94,  7,  7,  122, 226, 7,   7,   253, 113, 10,  10,  156, 27,  5,  5,  47,
        138, 7,   7,  167, 213, 6,   6,   234, 200, 9,   9,   238, 96,  7,  7,  125, 0,   0,  0,  0,   34,  26,  8,   71,  88,  78,  35,  180, 7,   12, 13, 35,
        1,   1,   1,  7,   77,  35,  13,  133, 85,  38,  13,  139, 0,   0,  0,  0,   114, 7,  7,  143, 196, 10,  10,  237, 218, 5,   5,   238, 137, 7,  7,  166,
        107, 12,  12, 156, 255, 0,   0,   255, 247, 2,   2,   255, 155, 8,  8,  187, 12,  9,  3,  27,  181, 133, 15,  224, 151, 112, 16,  205, 23,  18, 4,  43,
        67,  29,  9,  101, 156, 68,  19,  230, 148, 61,  13,  190, 2,   1,  1,  7,   157, 7,  7,  187, 246, 2,   2,   255, 255, 0,   0,   255, 117, 12, 12, 166,
        150, 15,  15, 207, 156, 14,  14,  211, 254, 0,   0,   255, 109, 15, 15, 170, 27,  20, 7,  58,  163, 120, 16,  214, 158, 116, 16,  209, 40,  30, 6,  66,
        65,  29,  9,  99,  126, 56,  18,  193, 169, 69,  15,  216, 10,  6,  5,  33,  107, 15, 15, 168, 253, 0,   0,   255, 172, 14,  14,  229, 164, 15, 15, 222,
        170, 7,   7,  200, 242, 3,   3,   254, 236, 5,   5,   255, 155, 13, 13, 207, 143, 10, 10, 184, 9,   4,   4,   29,  2,   2,   2,   14,  88,  8,  8,  120,
        157, 8,   8,  191, 51,  9,   9,   89,  5,   3,   3,   16,  130, 11, 11, 175, 142, 12, 12, 191, 233, 6,   6,   255, 246, 2,   2,   255, 176, 7,  7,  206,
        24,  4,   4,  41,  146, 14,  14,  205, 202, 9,   9,   239, 241, 4,  4,  255, 182, 15, 15, 242, 195, 11,  11,  238, 59,  14,  14,  116, 154, 11, 11, 198,
        231, 5,   5,  252, 29,  7,   7,   56,  190, 11,  11,  234, 174, 15, 15, 234, 239, 4,  4,  255, 200, 9,   9,   235, 140, 15,  15,  200, 21,  4,  4,  38,
        0,   0,   0,  0,   48,  6,   6,   73,  192, 10,  10,  233, 222, 8,  8,  255, 230, 6,  6,  254, 187, 125, 16,  255, 155, 149, 18,  236, 185, 68, 10, 246,
        231, 10,  4,  255, 168, 167, 18,  240, 164, 146, 20,  255, 189, 9,  7,  255, 225, 8,  8,  255, 176, 11,  11,  222, 39,  6,   6,   64,  0,   0,  0,  0,
        0,   0,   0,  0,   0,   0,   0,   0,   4,   2,   2,   14,  83,  7,  7,  112, 94,  17, 17, 164, 182, 189, 18,  252, 169, 130, 13,  255, 163, 98, 11, 255,
        217, 55,  8,  255, 190, 191, 15,  255, 125, 102, 16,  242, 94,  15, 15, 171, 71,  8,  8,  101, 1,   1,   1,   7,   0,   0,   0,   0,   0,   0,  0,  0,
        0,   0,   0,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,  0,  0,   19,  20, 6,  50,  149, 157, 14,  231, 75,  40,  11,  175, 218, 1,  1,  255,
        214, 104, 10, 255, 138, 145, 16,  234, 63,  66,  12,  176, 0,   0,  0,  5,   0,   0,  0,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,  0,  0,
        0,   0,   0,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,  0,  0,   8,   8,  2,  27,  29,  23,  7,   106, 172, 12,  12,  223, 255, 0,  0,  255,
        211, 23,  5,  255, 135, 51,  15,  247, 28,  25,  7,   108, 0,   0,  0,  2,   0,   0,  0,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,  0,  0,
        0,   0,   0,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,  0,  0,   0,   0,  0,  0,   12,  5,   5,   32,  139, 13,  13,  189, 217, 9,  9,  254,
        204, 11,  11, 247, 146, 13,  13,  199, 8,   4,   4,   25,  0,   0,  0,  0,   0,   0,  0,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,  0,  0,
        0,   0,   0,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,  0,  0,   0,   0,  0,  0,   0,   0,   0,   0,   173, 9,   9,   208, 157, 14, 14, 212,
        139, 14,  14, 194, 181, 8,   8,   215, 0,   0,   0,   2,   0,   0,  0,  0,   0,   0,  0,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,  0,  0,
        0,   0,   0,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,  0,  0,   0,   0,  0,  0,   0,   0,   0,   0,   18,  4,   4,   36,  77,  16, 16, 143,
        81,  16,  16, 144, 25,  5,   5,   45,  0,   0,   0,   0,   0,   0,  0,  0,   0,   0,  0,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,  0,  0,
        0,   0,   0,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,  0,  0,   0,   0,  0,  0,   0,   0,   0,   0,   0,   0,   0,   0,   5,   4,  4,  21,
        14,  8,   8,  45,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,  0,  0,   0,   0,  0,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,  0,  0};

    static constexpr uint8_t Icon32bppRGBA32x32[] = {
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   11,  9,   9,   47,  60,  15,  15,  123, 38,  28,  28,  154, 20,  20,  21,  111, 9,   10,  10,  58,  1,   1,   1,   9,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   4,   4,   4,   27,  8,   8,   8,   51,  8,   8,   8,   51,  16,  16,  16,  95,  34,  30,  30,  157, 66,  18,
        18,  137, 16,  11,  11,  58,  0,   0,   0,   1,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   4,   4,
        4,   18,  62,  15,  15,  121, 161, 15,  15,  218, 202, 13,  13,  251, 70,  32,  34,  179, 63,  121, 133, 238, 75,  155, 172, 255, 75,  155, 172, 255,
        63,  121, 134, 235, 12,  18,  19,  61,  0,   0,   0,   0,   0,   0,   0,   0,   20,  29,  95,  164, 27,  49,  220, 255, 27,  49,  208, 255, 27,  49,
        211, 255, 27,  47,  187, 250, 49,  28,  51,  179, 186, 13,  13,  241, 162, 15,  15,  220, 55,  15,  15,  113, 2,   2,   2,   11,  0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   44,  12,  12,  92,  193, 11,  11,  240, 255, 0,   0,   255, 218, 8,   8,   249, 29,  11,  11,  74,  49,  93,  102, 194, 73,  148, 164, 255,
        14,  19,  20,  78,  14,  18,  19,  77,  73,  147, 164, 255, 50,  94,  103, 196, 0,   0,   0,   0,   0,   0,   0,   0,   20,  29,  99,  164, 26,  50,
        224, 255, 21,  21,  21,  140, 20,  21,  27,  139, 27,  49,  221, 255, 22,  31,  110, 178, 16,  8,   8,   50,  203, 9,   9,   242, 253, 0,   0,   255,
        178, 14,  14,  231, 28,  10,  10,  67,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   4,   4,   4,   20,  3,   3,   3,   17,  162, 14,  14,  217, 255, 0,   0,   255, 252, 1,   1,   255, 55,  15,  15,  116, 0,   0,   0,   0,
        56,  107, 118, 215, 67,  131, 145, 253, 0,   0,   0,   0,   0,   0,   0,   0,   67,  130, 144, 252, 56,  109, 120, 217, 0,   0,   0,   0,   0,   0,
        0,   0,   20,  29,  99,  164, 26,  50,  230, 255, 27,  49,  207, 255, 27,  49,  212, 255, 26,  50,  230, 255, 19,  24,  65,  145, 0,   0,   0,   0,
        48,  15,  15,  107, 252, 1,   1,   255, 255, 0,   0,   255, 138, 15,  15,  195, 2,   2,   2,   10,  5,   5,   5,   27,  0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   3,   3,   3,   15,  134, 19,  19,  209, 10,  10,  10,  52,  194, 14,  14,  248, 255, 0,   0,   255, 192, 12,  12,  243,
        2,   2,   2,   8,   0,   0,   0,   0,   49,  93,  102, 194, 73,  148, 164, 255, 14,  19,  20,  78,  14,  18,  19,  77,  73,  148, 164, 255, 50,  94,
        103, 196, 0,   0,   0,   0,   0,   0,   0,   0,   20,  29,  99,  164, 26,  50,  224, 255, 19,  19,  19,  129, 16,  16,  17,  109, 28,  48,  201, 255,
        25,  38,  141, 211, 0,   0,   0,   0,   2,   2,   2,   11,  202, 12,  12,  250, 255, 0,   0,   255, 194, 14,  14,  248, 10,  10,  10,  49,  147, 18,
        18,  220, 4,   4,   4,   20,  0,   0,   0,   0,   0,   0,   0,   0,   99,  16,  16,  164, 254, 0,   0,   255, 32,  14,  14,  87,  194, 14,  14,  249,
        255, 0,   0,   255, 147, 13,  13,  202, 0,   0,   0,   0,   0,   0,   0,   0,   12,  17,  19,  60,  62,  121, 133, 235, 75,  155, 172, 255, 75,  156,
        173, 255, 77,  160, 178, 255, 23,  35,  38,  113, 0,   0,   0,   0,   0,   0,   0,   0,   20,  29,  95,  164, 27,  49,  219, 255, 27,  49,  208, 255,
        27,  49,  210, 255, 28,  48,  197, 254, 15,  20,  55,  117, 0,   0,   0,   0,   0,   0,   0,   0,   173, 13,  13,  228, 255, 0,   0,   255, 200, 13,
        13,  253, 42,  15,  15,  100, 255, 0,   0,   255, 103, 16,  16,  167, 0,   0,   0,   0,   10,  8,   8,   42,  227, 7,   7,   254, 255, 0,   0,   255,
        111, 15,  15,  171, 163, 14,  14,  219, 255, 0,   0,   255, 156, 14,  14,  212, 0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   1,   1,
        1,   9,   11,  12,  12,  73,  27,  27,  23,  142, 51,  83,  89,  217, 29,  49,  53,  139, 0,   0,   0,   0,   0,   0,   0,   0,   4,   4,   4,   26,
        8,   8,   8,   51,  33,  22,  17,  124, 50,  30,  19,  150, 11,  9,   8,   57,  0,   0,   0,   0,   0,   0,   0,   0,   1,   1,   1,   4,   195, 13,
        13,  247, 255, 0,   0,   255, 160, 14,  14,  216, 126, 15,  15,  186, 255, 0,   0,   255, 224, 7,   7,   254, 8,   7,   7,   38,  60,  14,  14,  116,
        255, 0,   0,   255, 255, 0,   0,   255, 230, 6,   6,   254, 126, 25,  25,  224, 255, 0,   0,   255, 221, 8,   8,   253, 8,   7,   7,   36,  0,   0,
        0,   0,   0,   0,   0,   0,   1,   1,   1,   8,   122, 92,  18,  195, 228, 166, 15,  255, 49,  38,  12,  108, 0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   45,  23,  12,  103, 222, 89,  15,  254, 242, 94,  13,  255, 37,  20,  11,  94,  0,   0,   0,   0,   0,   0,
        0,   0,   20,  12,  12,  67,  244, 3,   3,   255, 255, 0,   0,   255, 113, 27,  27,  221, 237, 5,   5,   255, 255, 0,   0,   255, 255, 0,   0,   255,
        62,  14,  14,  118, 38,  13,  13,  90,  246, 2,   2,   255, 255, 0,   0,   255, 255, 0,   0,   255, 224, 8,   8,   255, 255, 0,   0,   255, 255, 0,
        0,   255, 94,  16,  16,  159, 0,   0,   0,   0,   0,   0,   0,   1,   95,  72,  17,  170, 241, 174, 13,  255, 178, 132, 19,  243, 59,  45,  13,  122,
        1,   1,   1,   9,   0,   0,   0,   0,   0,   0,   0,   0,   37,  20,  11,  90,  216, 86,  16,  253, 165, 71,  21,  246, 242, 94,  13,  255, 37,  20,
        11,  94,  0,   0,   0,   0,   0,   0,   0,   0,   98,  15,  15,  159, 255, 0,   0,   255, 249, 2,   2,   255, 227, 7,   7,   255, 255, 0,   0,   255,
        255, 0,   0,   255, 251, 1,   1,   255, 39,  14,  14,  94,  21,  17,  17,  89,  122, 17,  17,  188, 255, 0,   0,   255, 255, 0,   0,   255, 255, 0,
        0,   255, 255, 0,   0,   255, 243, 3,   3,   255, 28,  12,  12,  77,  0,   0,   0,   0,   46,  36,  12,  105, 235, 170, 14,  255, 154, 114, 17,  217,
        133, 100, 17,  200, 235, 170, 14,  255, 92,  69,  16,  161, 0,   0,   0,   0,   23,  14,  8,   65,  210, 84,  16,  250, 158, 70,  21,  243, 87,  44,
        20,  179, 242, 94,  13,  255, 68,  35,  18,  154, 6,   5,   4,   27,  0,   0,   0,   0,   29,  13,  13,  79,  245, 2,   2,   255, 255, 0,   0,   255,
        255, 0,   0,   255, 255, 0,   0,   255, 255, 0,   0,   255, 152, 15,  15,  213, 26,  19,  19,  101, 159, 21,  21,  245, 36,  16,  16,  98,  153, 15,
        15,  213, 255, 0,   0,   255, 255, 0,   0,   255, 255, 0,   0,   255, 178, 14,  14,  233, 12,  12,  12,  59,  0,   0,   0,   0,   85,  65,  14,  147,
        242, 175, 13,  255, 53,  42,  16,  135, 29,  24,  12,  94,  217, 159, 16,  255, 136, 101, 17,  200, 0,   0,   0,   0,   54,  28,  14,  119, 202, 83,
        18,  255, 202, 83,  18,  255, 213, 86,  17,  255, 242, 94,  13,  255, 208, 85,  17,  255, 29,  17,  11,  87,  0,   0,   0,   0,   12,  12,  12,  58,
        183, 14,  14,  237, 255, 0,   0,   255, 255, 0,   0,   255, 255, 0,   0,   255, 182, 13,  13,  231, 60,  21,  21,  144, 171, 20,  20,  251, 178, 14,
        14,  233, 228, 6,   6,   253, 84,  20,  20,  164, 131, 21,  21,  213, 250, 1,   1,   255, 255, 0,   0,   255, 150, 14,  14,  205, 100, 21,  21,  184,
        17,  9,   9,   53,  7,   6,   5,   32,  139, 104, 18,  210, 217, 158, 16,  255, 222, 162, 15,  255, 166, 122, 18,  231, 23,  19,  8,   64,  0,   0,
        0,   0,   1,   1,   1,   4,   2,   2,   2,   16,  18,  12,  12,  69,  69,  42,  27,  191, 192, 80,  19,  255, 32,  19,  13,  98,  0,   0,   0,   2,
        12,  8,   8,   43,  82,  22,  22,  172, 150, 14,  14,  205, 255, 0,   0,   255, 249, 2,   2,   255, 143, 22,  22,  231, 111, 22,  22,  199, 240, 4,
        4,   255, 185, 14,  14,  239, 133, 14,  14,  189, 255, 0,   0,   255, 255, 0,   0,   255, 205, 12,  12,  251, 177, 19,  19,  255, 255, 0,   0,   255,
        194, 12,  12,  243, 85,  17,  17,  153, 177, 12,  12,  227, 9,   7,   7,   36,  0,   0,   0,   1,   5,   5,   5,   35,  6,   6,   6,   42,  1,   1,
        1,   4,   0,   0,   0,   0,   14,  10,  10,  53,  59,  14,  14,  114, 86,  15,  15,  143, 154, 20,  20,  235, 4,   4,   4,   22,  0,   0,   0,   2,
        0,   0,   0,   0,   5,   5,   5,   25,  163, 14,  14,  218, 64,  16,  16,  127, 186, 13,  13,  238, 250, 1,   1,   255, 172, 21,  21,  255, 216, 10,
        10,  254, 255, 0,   0,   255, 255, 0,   0,   255, 144, 14,  14,  200, 44,  14,  14,  99,  249, 2,   2,   255, 255, 0,   0,   255, 255, 0,   0,   255,
        255, 0,   0,   255, 255, 0,   0,   255, 254, 0,   0,   255, 87,  22,  22,  176, 194, 11,  11,  239, 190, 11,  11,  235, 32,  12,  12,  80,  0,   0,
        0,   0,   0,   0,   0,   0,   2,   2,   2,   12,  105, 17,  17,  171, 235, 5,   5,   255, 255, 0,   0,   255, 227, 6,   6,   252, 47,  13,  13,  98,
        0,   0,   0,   0,   0,   0,   0,   0,   21,  10,  10,  61,  173, 13,  13,  225, 181, 13,  13,  232, 66,  19,  19,  144, 251, 1,   1,   255, 255, 0,
        0,   255, 255, 0,   0,   255, 255, 0,   0,   255, 255, 0,   0,   255, 251, 1,   1,   255, 56,  14,  14,  114, 1,   1,   1,   3,   94,  17,  17,  161,
        222, 8,   8,   254, 255, 0,   0,   255, 255, 0,   0,   255, 255, 0,   0,   255, 255, 0,   0,   255, 241, 3,   3,   255, 104, 26,  26,  211, 202, 12,
        12,  249, 239, 4,   4,   255, 125, 15,  15,  187, 16,  8,   8,   46,  79,  18,  18,  151, 131, 16,  16,  196, 201, 13,  13,  253, 255, 0,   0,   255,
        190, 13,  13,  244, 0,   0,   0,   1,   11,  6,   6,   37,  113, 15,  15,  173, 230, 6,   6,   254, 201, 11,  11,  245, 87,  25,  25,  187, 233, 5,
        5,   254, 255, 0,   0,   255, 255, 0,   0,   255, 255, 0,   0,   255, 255, 0,   0,   255, 210, 10,  10,  250, 85,  16,  16,  149, 1,   1,   1,   4,
        0,   0,   0,   0,   0,   0,   0,   0,   35,  23,  23,  127, 74,  27,  27,  184, 124, 21,  21,  208, 175, 15,  15,  236, 218, 9,   9,   255, 249, 2,
        2,   255, 253, 1,   1,   255, 170, 21,  21,  254, 167, 22,  22,  255, 248, 2,   2,   255, 119, 15,  15,  178, 21,  17,  17,  89,  34,  13,  13,  88,
        249, 2,   2,   255, 255, 0,   0,   255, 224, 8,   8,   255, 6,   6,   6,   31,  97,  15,  15,  156, 250, 1,   1,   255, 169, 21,  21,  255, 162, 22,
        22,  250, 250, 1,   1,   255, 251, 1,   1,   255, 218, 9,   9,   255, 171, 14,  14,  231, 118, 20,  20,  199, 64,  27,  27,  172, 32,  22,  22,  122,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   13,  8,   8,   44,  173, 13,  13,  228, 228, 7,   7,   255, 205, 12,
        12,  254, 192, 16,  16,  255, 189, 16,  16,  255, 246, 2,   2,   255, 255, 0,   0,   255, 195, 38,  12,  255, 153, 130, 23,  255, 165, 126, 20,  253,
        108, 113, 16,  182, 119, 43,  18,  218, 247, 0,   0,   255, 255, 0,   0,   255, 224, 5,   5,   255, 115, 120, 20,  202, 159, 125, 19,  248, 155, 129,
        23,  255, 172, 125, 18,  255, 183, 14,  8,   255, 252, 0,   0,   255, 197, 14,  14,  255, 191, 16,  16,  254, 203, 13,  13,  254, 223, 8,   8,   255,
        146, 17,  17,  211, 10,  7,   7,   37,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   4,   4,
        4,   22,  104, 16,  16,  168, 232, 6,   6,   255, 255, 0,   0,   255, 252, 1,   1,   255, 181, 18,  18,  251, 237, 4,   4,   255, 184, 108, 15,  255,
        214, 226, 15,  255, 159, 159, 18,  255, 192, 200, 17,  255, 208, 219, 16,  255, 165, 9,   7,   255, 253, 0,   0,   255, 192, 36,  11,  255, 229, 242,
        13,  255, 171, 177, 19,  255, 167, 169, 18,  255, 160, 161, 19,  255, 118, 9,   9,   255, 204, 12,  12,  255, 255, 0,   0,   255, 255, 0,   0,   255,
        207, 10,  10,  247, 69,  15,  15,  131, 2,   2,   2,   8,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   17,  9,   9,   55,  113, 15,  15,  173, 213, 10,  10,  251, 187, 12,  12,  234,
        34,  20,  20,  115, 159, 159, 20,  243, 164, 169, 19,  255, 126, 1,   1,   255, 146, 90,  16,  255, 222, 235, 14,  255, 122, 12,  9,   255, 249, 0,
        0,   255, 187, 85,  14,  255, 223, 236, 14,  255, 89,  55,  17,  255, 121, 48,  12,  255, 63,  32,  16,  218, 32,  17,  17,  140, 205, 10,  10,  245,
        195, 11,  11,  243, 86,  15,  15,  146, 6,   5,   5,   28,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        5,   5,   5,   25,  54,  14,  14,  111, 99,  21,  21,  194, 193, 204, 18,  255, 209, 221, 16,  255, 186, 196, 19,  255, 220, 232, 14,  255, 147, 143,
        19,  255, 161, 1,   1,   255, 252, 0,   0,   255, 182, 135, 17,  255, 227, 240, 13,  255, 222, 235, 14,  255, 222, 235, 14,  255, 93,  92,  20,  240,
        93,  18,  18,  196, 47,  14,  14,  104, 3,   3,   3,   15,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   17,  18,  10,  75,  226, 238, 13,  255, 119, 125, 18,  240, 82,  86,
        14,  210, 71,  61,  17,  227, 135, 3,   3,   255, 233, 0,   0,   255, 248, 1,   1,   255, 183, 183, 19,  255, 137, 144, 18,  247, 11,  11,  11,  179,
        14,  14,  14,  175, 4,   4,   4,   116, 0,   0,   0,   12,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   61,  63,  13,  127, 227, 240,
        13,  255, 22,  23,  10,  174, 1,   1,   1,   41,  148, 13,  13,  222, 248, 0,   0,   255, 255, 0,   0,   255, 211, 7,   7,   255, 214, 226, 15,  255,
        210, 222, 16,  255, 194, 204, 18,  255, 194, 204, 18,  255, 38,  40,  13,  158, 0,   0,   0,   9,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   33,  34,  10,  103, 74,  77,  14,  201, 2,   2,   2,   104, 69,  16,  16,  137, 247, 2,   2,   255, 255, 0,   0,   255, 255, 0,   0,   255,
        214, 9,   6,   255, 141, 84,  14,  255, 126, 85,  14,  255, 101, 88,  17,  240, 79,  83,  14,  206, 7,   7,   5,   124, 0,   0,   0,   7,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   6,   0,   0,   0,   23,  38,  12,  12,  98,  225, 7,   7,   254, 145, 25,  25,  245,
        255, 0,   0,   255, 255, 0,   0,   255, 253, 0,   0,   255, 235, 0,   0,   255, 114, 25,  25,  239, 198, 7,   7,   252, 25,  10,  10,  89,  0,   0,
        0,   14,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   41,  14,  14,  98,
        111, 18,  18,  181, 166, 14,  14,  224, 221, 9,   9,   255, 243, 3,   3,   255, 216, 10,  10,  255, 233, 6,   6,   255, 166, 15,  15,  224, 119, 18,
        18,  189, 29,  13,  13,  83,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   6,   6,   6,   29,  33,  16,  16,  97,  245, 3,   3,   255, 192, 15,  15,  250, 209, 11,  11,  254, 184, 14,  14,  239, 186, 13,
        13,  241, 249, 2,   2,   255, 49,  19,  19,  128, 3,   3,   3,   17,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   2,   149, 16,  16,  212, 255, 0,   0,   255, 173, 13,  13,  227, 171, 14,
        14,  226, 156, 14,  14,  211, 149, 14,  14,  204, 255, 0,   0,   255, 170, 15,  15,  231, 1,   1,   1,   7,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   52,  15,  15,  110, 234, 5,
        5,   254, 154, 14,  14,  209, 130, 14,  14,  185, 129, 14,  14,  184, 124, 13,  13,  179, 242, 3,   3,   255, 59,  15,  15,  120, 0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   72,  16,  16,  137, 133, 14,  14,  190, 88,  14,  14,  143, 102, 13,  13,  156, 108, 13,  13,  163, 96,  17,  17,  163,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   1,   1,   1,   6,   41,  23,  23,  136, 47,  14,  14,  102, 74,  14,  14,  129,
        40,  22,  22,  129, 3,   3,   3,   16,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   1,   1,   1,   4,
        14,  12,  12,  61,  40,  16,  16,  102, 1,   1,   1,   4,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   4,   4,   4,   19,  15,  15,  15,  73,  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
        0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0};

    // GLFW_TODO: we will need to move all of these to an std::vector or similar if we want to support multiple windows in the future
    GLFWmonitor *monitor = nullptr; // current monitor
    GLFWwindow *window = nullptr;   // current window
#if defined(QB64_WINDOWS)
    WinWglSurface winSurface;                                // libqb owns the drawable, GLFW owns the context
    int nativeWindowWidth = 0, nativeWindowHeight = 0;       // last Win32 client pixels
    bool metricsFullscreen = false;                          // units used by cached Win32 geometry
    unsigned int winDpiChangeDepth = 0;                      // owner-thread WM_DPICHANGED transaction
    bool winProgramResizeActive = false;                     // owner-thread logical resize transaction
    bool winProgramResizeDpiChanged = false;                 // native DPI transition during the current attempt
    int winTrackClientWidth = 0, winTrackClientHeight = 0;   // last normal logical client
    int winPendingTrackWidth = 0, winPendingTrackHeight = 0; // scoped native resize/restore request
    // Owner-thread one-shot request. Never changes the native resize policy.
    bool winCenterPending = false;
    int winCenterFrameWidth = 0, winCenterFrameHeight = 0;
    std::chrono::steady_clock::time_point winCenterDeadline{};
#endif
#if defined(QB64_MACOSX)
    bool macCenterPending = false;
    int macCenterFrameWidth = 0, macCenterFrameHeight = 0;
    std::chrono::steady_clock::time_point macCenterDeadline{};
#endif
    bool usesDpiScaledClient = false;    // set once at window creation
    bool isWindowRefreshing = false;     // owner-thread guard against nested paint
    bool isWindowRefreshPending = false; // retain native damage during an active render
    bool isWindowDamageRefresh = false;  // marks expose versus ordinary idle refresh
#if defined(QB64_LINUX)
    // One-shot center request and the most recent asynchronous native resize.
    // All fields are owned by the GLFW thread, including the monotonic deadlines.
    bool x11CenterPending = false;
    int x11CenterFrameWidth = 0, x11CenterFrameHeight = 0;
    std::chrono::steady_clock::time_point x11CenterDeadline{};
    bool x11CenterResizePending = false;
    int x11CenterResizeWidth = 0, x11CenterResizeHeight = 0;
    std::chrono::steady_clock::time_point x11CenterResizeDeadline{};
    bool x11ResizeRefreshPending = false; // batched size/expose needs one swap
    bool x11DamageRefreshPending = false; // damage forces replay of last frame
    // Owner-thread state. No native pointer polling in ordinary idle frames.
    bool x11InteractiveResize = false;
    bool x11DeferredFrameResize = false;
    bool x11SizeRequestPending = false;
    int x11RequestedWidth = 0, x11RequestedHeight = 0;
#endif
    std::string windowTitle;                                                   // current window title
    int windowX = 0, windowY = 0;                                              // current window position (in GLFW screen coordinates)
    int windowWidth = 0, windowHeight = 0;                                     // current window size (in logical client units)
    bool isWindowFullscreen = false;                                           // whether the window is in fullscreen mode
    bool isWindowMaximized = false;                                            // whether the window is currently maximized
    bool isWindowMinimized = false;                                            // whether the window is currently minimized
    bool isWindowFocused = false;                                              // whether the window is currently focused
    bool isWindowHidden = false;                                               // whether the window is currently hidden
    bool isWindowFloating = false;                                             // whether the window is currently floating
    float windowOpacity = 1.0f;                                                // current window opacity
    bool isWindowBordered = true;                                              // whether the window is currently bordered
    bool isWindowMousePassthrough = false;                                     // whether the window is currently allowing mouse passthrough
    int windowedX = 0, windowedY = 0;                                          // windowed mode position for restoring from fullscreen (in screen coordinates)
    int windowedWidth = 0, windowedHeight = 0;                                 // windowed mode size for restoring from fullscreen (in screen coordinates)
    int windowMinWidth = -1, windowMinHeight = -1;                             // current window size limits (in logical units, -1 for no limit)
    int windowMaxWidth = -1, windowMaxHeight = -1;                             // current window size limits (in logical units, -1 for no limit)
    int framebufferWidth = 0, framebufferHeight = 0;                           // current framebuffer size (in pixel coordinates)
    std::atomic<float> windowContentScaleX = 1.0f, windowContentScaleY = 1.0f; // current window content scale (for high-DPI displays)
    std::tuple<int, int, int> screenMode = {0, 0, 0};                          // BASIC desktop dimensions and selected monitor refresh rate
    std::tuple<int, int, int> cachedWindowPosition = {0, 0, 0};                // GLFW screen coordinates, {0,0,0}: default, {1,x,y}: user, {-1,w,h}: centered (optional frame dimensions)
    GLFWcursor *cursor = nullptr;                                              // current mouse cursor
    GLUTEnum_MouseCursorMode cursorMode = GLUTEnum_MouseCursorMode::Normal;    // current mouse cursor mode (normal, hidden, disabled, captured)
    int keyboardModifiers = 0;                                                 // current keyboard modifiers
#if defined(QB64_MACOSX) || defined(QB64_LINUX)
    bool keyboardScrollLockState = false; // scroll Lock state for macOS and Linux
#endif
#if defined(QB64_MACOSX)
    bool keyboardNumLockState = false; // num Lock state for macOS
#endif
    GLUTEmu_CallbackWindowClose windowCloseFunction = nullptr;
    GLUTEmu_CallbackWindowResized windowResizedFunction = nullptr;
    GLUTEmu_CallbackWindowFramebufferResized windowFramebufferResizedFunction = nullptr;
    GLUTEmu_CallbackWindowMaximized windowMaximizedFunction = nullptr;
    GLUTEmu_CallbackWindowMinimized windowMinimizedFunction = nullptr;
    GLUTEmu_CallbackWindowFocused windowFocusedFunction = nullptr;
    GLUTEmu_CallbackWindowRefresh windowRefreshFunction = nullptr;
    GLUTEmu_CallbackWindowIdle windowIdleFunction = nullptr;
    GLUTEmu_CallbackSystemPoll systemPollFunction = nullptr;
    GLUTEmu_CallbackKeyboardButton keyboardButtonFunction = nullptr;
    GLUTEmu_CallbackKeyboardCharacter keyboardCharacterFunction = nullptr;
    GLUTEmu_CallbackMousePosition mousePositionFunction = nullptr;
    GLUTEmu_CallbackMouseButton mouseButtonFunction = nullptr;
    GLUTEmu_CallbackMouseNotify mouseNotifyFunction = nullptr;
    GLUTEmu_CallbackMouseScroll mouseScrollFunction = nullptr;
    GLUTEmu_CallbackDropFiles dropFilesFunction = nullptr;
    std::atomic_bool isMainLoopRunning = false;
    bool pendingResourceIcon = false;
    std::thread::id mainThreadId;
    libqb_mutex *msgQueueMutex;
    std::queue<Message *> msgQueue;

    // ---- multi-window state (extra windows opened with _NEWSCREEN) ----
    libqb_mutex *mwMutex = nullptr;
    std::vector<ExtraWindow *> mwWindows;  // guarded by mwMutex
    std::vector<int32_t> mwOrder;          // Z order, top first; 0 = main window (guarded by mwMutex)
    std::atomic_bool mwMainClosed = false; // main window closed by its close box / _CLOSESCREEN
    bool mwMainInIconGroup = false;        // main window minimized by _SCREENICON (no handle) (main thread)
    // program-wide icon (_ICON) for extra windows (main thread)
    std::vector<uint32_t> mwIconPixels[2];
    int mwIconW[2] = {}, mwIconH[2] = {}, mwIconCount = 0;
#if defined(QB64_WINDOWS)
    HICON mwIconNative[2] = {}; // resource icons (owned by WindowLoadResourceIconNative)
    bool mwIconNativeSet = false;
#endif
    std::atomic_bool mwAnyExtraFocused = false;
    std::atomic<int32_t> mwHover = -1;      // window under the mouse: -1 none, 0 main, >0 extra id
    std::atomic<int32_t> mwEventWindow = 0; // window that produced the mouse event being delivered (main thread)
    bool mwReportedFocus = false;
    bool mwFocusLossPending = false; // main thread: see MultiReportFocus()
    int32_t mwMainLayer = 128;             // layer of the main window
    int32_t mwMainOpacity = 255;           // opacity last set for the main window (read back from here: X11 only reports it with a compositor)
    std::atomic_bool mwRestacking = false; // set while the program restacks its windows (ignore focus side effects)
};

std::tuple<int, int, int> GLUTEmu_ScreenGetMode() {
    return GLUTEmu::Instance().ScreenGetMode();
}

template <typename T> void GLUTEmu_WindowSetHint(GLUTEmu_WindowHint hint, const T value) {
    GLUTEmu::Instance().WindowSetHint<T>(hint, value);
}

// We only need to instantiate the template for the types we need
template void GLUTEmu_WindowSetHint<bool>(GLUTEmu_WindowHint, bool);
template void GLUTEmu_WindowSetHint<int>(GLUTEmu_WindowHint, int);
template void GLUTEmu_WindowSetHint<char *>(GLUTEmu_WindowHint, char *);
template void GLUTEmu_WindowSetHint<const char *>(GLUTEmu_WindowHint, const char *);
template void GLUTEmu_WindowSetHint<GLUTEmu_WindowHintValue>(GLUTEmu_WindowHint, GLUTEmu_WindowHintValue);

bool GLUTEmu_WindowCreate(int width, int height) {
    return GLUTEmu::Instance().WindowCreate(width, height);
}

bool GLUTEmu_WindowIsCreated() {
    return GLUTEmu::Instance().WindowIsCreated();
}

void GLUTEmu_WindowSetTitle(std::string_view title) {
    if (GLUTEmu::Instance().MessageIsMainThread() || (!GLUTEmu::Instance().WindowIsCreated() && !GLUTEmu::Instance().MainLoopIsRunning())) {
        GLUTEmu::Instance().WindowSetTitle(title);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowSetTitle(title));
    }
}

std::string GLUTEmu_WindowGetTitle() {
    if (GLUTEmu::Instance().MessageIsMainThread() || (!GLUTEmu::Instance().WindowIsCreated() && !GLUTEmu::Instance().MainLoopIsRunning())) {
        return std::string(GLUTEmu::Instance().WindowGetTitle());
    } else {
        GLUTEmu::MessageWindowGetTitle msg;
        GLUTEmu::Instance().MessageQueue(&msg);
        msg.WaitForResponse();
        return msg.title;
    }
}

void GLUTEmu_WindowSetIcon(int32_t largeImageHandle, int32_t smallImageHandle) {
    if (GLUTEmu::Instance().MessageIsMainThread() || (!GLUTEmu::Instance().WindowIsCreated() && !GLUTEmu::Instance().MainLoopIsRunning())) {
        GLUTEmu::Instance().WindowSetIcon(largeImageHandle, smallImageHandle);
    } else {
        GLUTEmu::MessageWindowSetIcon msg(largeImageHandle, smallImageHandle);
        GLUTEmu::Instance().MessageQueue(&msg);
        msg.WaitForResponse();
    }
}

void GLUTEmu_WindowFullScreen(bool fullscreen) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().WindowFullscreen(fullscreen);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowFullscreen(fullscreen));
    }
}

bool GLUTEmu_WindowIsFullscreen() {
    return GLUTEmu::Instance().WindowIsFullscreen();
}

void GLUTEmu_WindowMaximize() {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().WindowMaximize();
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowMaximize());
    }
}

bool GLUTEmu_WindowIsMaximized() {
    return GLUTEmu::Instance().WindowIsMaximized();
}

void GLUTEmu_WindowMinimize() {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().WindowMinimize();
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowMinimize());
    }
}

bool GLUTEmu_WindowIsMinimized() {
    return GLUTEmu::Instance().WindowIsMinimized();
}

void GLUTEmu_WindowRestore() {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().WindowRestore();
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowRestore());
    }
}

bool GLUTEmu_WindowIsRestored() {
    return GLUTEmu::Instance().WindowIsRestored();
}

void GLUTEmu_WindowHide(bool hide) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().WindowHide(hide);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowHide(hide));
    }
}

bool GLUTEmu_WindowIsHidden() {
    return GLUTEmu::Instance().WindowIsHidden();
}

void GLUTEmu_WindowFocus() {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().WindowFocus();
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowFocus());
    }
}

bool GLUTEmu_WindowIsFocused() {
    return GLUTEmu::Instance().WindowIsFocused();
}

void GLUTEmu_WindowSetFloating(bool floating) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().WindowSetFloating(floating);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowSetFloating(floating));
    }
}

bool GLUTEmu_WindowIsFloating() {
    return GLUTEmu::Instance().WindowIsFloating();
}

void GLUTEmu_WindowSetOpacity(float opacity) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().WindowSetOpacity(opacity);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowSetOpacity(opacity));
    }
}

float GLUTEmu_WindowGetOpacity() {
    return GLUTEmu::Instance().WindowGetOpacity();
}

void GLUTEmu_WindowSetBordered(bool bordered) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().WindowSetBordered(bordered);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowSetBordered(bordered));
    }
}

bool GLUTEmu_WindowIsBordered() {
    return GLUTEmu::Instance().WindowIsBordered();
}

void GLUTEmu_WindowSetMousePassthrough(bool passthrough) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().WindowSetMousePassthrough(passthrough);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowSetMousePassthrough(passthrough));
    }
}

bool GLUTEmu_WindowAllowsMousePassthrough() {
    return GLUTEmu::Instance().WindowAllowsMousePassthrough();
}

#if defined(QB64_LINUX)
bool GLUTEmu_DeferInteractiveFrameResize() {
    auto &instance = GLUTEmu::Instance();
    return instance.MessageIsMainThread() && instance.DeferX11InteractiveFrameResize();
}
#endif

void GLUTEmu_WindowResize(int width, int height) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().WindowResize(width, height);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowResize(width, height));
    }
}

std::pair<int, int> GLUTEmu_WindowGetSize() {
    return GLUTEmu::Instance().WindowGetSize();
}

bool GLUTEmu_WindowUsesDpiScaledClient() {
    return GLUTEmu::Instance().WindowUsesDpiScaledClient();
}

std::pair<float, float> GLUTEmu_WindowGetContentScale() {
    return GLUTEmu::Instance().WindowGetContentScale();
}

std::pair<int, int> GLUTEmu_WindowGetFramebufferSize() {
    return GLUTEmu::Instance().WindowGetFramebufferSize();
}

void GLUTEmu_WindowMove(int x, int y) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().WindowMove(x, y);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowMove(x, y));
    }
}

std::pair<int, int> GLUTEmu_WindowGetPosition() {
    return GLUTEmu::Instance().WindowGetPosition();
}

void GLUTEmu_WindowCenter(int frameWidth, int frameHeight) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().WindowCenter(frameWidth, frameHeight);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowCenter(frameWidth, frameHeight));
    }
}

void GLUTEmu_WindowSetAspectRatio(int width, int height) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().WindowSetAspectRatio(width, height);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowSetAspectRatio(width, height));
    }
}

void GLUTEmu_WindowSetSizeLimits(int minWidth, int minHeight, int maxWidth, int maxHeight) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().WindowSetSizeLimits(minWidth, minHeight, maxWidth, maxHeight);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowSetSizeLimits(minWidth, minHeight, maxWidth, maxHeight));
    }
}

void GLUTEmu_WindowSetMinimumSizeLimits(int minWidth, int minHeight) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().WindowSetMinimumSizeLimits(minWidth, minHeight);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowSetMinimumSizeLimits(minWidth, minHeight));
    }
}

void GLUTEmu_WindowSetMaximumSizeLimits(int maxWidth, int maxHeight) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().WindowSetMaximumSizeLimits(maxWidth, maxHeight);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowSetMaximumSizeLimits(maxWidth, maxHeight));
    }
}

void GLUTEmu_WindowSetShouldClose(bool shouldClose) {
    GLUTEmu::Instance().WindowSetShouldClose(shouldClose);
}

void GLUTEmu_WindowSwapBuffers() {
    GLUTEmu::Instance().WindowSwapBuffers();
}

void GLUTEmu_WindowRefresh() {
    GLUTEmu::Instance().WindowRefresh();
}

bool GLUTEmu_WindowIsDamageRefresh() {
    return GLUTEmu::Instance().WindowIsDamageRefresh();
}

const void *GLUTEmu_WindowGetNativeHandle(int32_t type) {
    return GLUTEmu::Instance().WindowGetNativeHandle(type);
}

void GLUTEmu_WindowSetCloseFunction(GLUTEmu_CallbackWindowClose func) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().WindowSetCloseFunction(func);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowSetCloseFunction(func));
    }
}

void GLUTEmu_WindowSetResizedFunction(GLUTEmu_CallbackWindowResized func) {
    GLUTEmu::Instance().WindowSetResizedFunction(func);
}

void GLUTEmu_WindowSetFramebufferResizedFunction(GLUTEmu_CallbackWindowFramebufferResized func) {
    GLUTEmu::Instance().WindowSetFramebufferResizedFunction(func);
}

void GLUTEmu_WindowSetMaximizedFunction(GLUTEmu_CallbackWindowMaximized func) {
    GLUTEmu::Instance().WindowSetMaximizedFunction(func);
}

void GLUTEmu_WindowSetMinimizedFunction(GLUTEmu_CallbackWindowMinimized func) {
    GLUTEmu::Instance().WindowSetMinimizedFunction(func);
}

void GLUTEmu_WindowSetFocusedFunction(GLUTEmu_CallbackWindowFocused func) {
    GLUTEmu::Instance().WindowSetFocusedFunction(func);
}

void GLUTEmu_WindowSetRefreshFunction(GLUTEmu_CallbackWindowRefresh func) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().WindowSetRefreshFunction(func);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageWindowSetRefreshFunction(func));
    }
}

void GLUTEmu_WindowSetIdleFunction(GLUTEmu_CallbackWindowIdle func) {
    GLUTEmu::Instance().WindowSetIdleFunction(func);
}

void GLUTEmu_SystemSetPollFunction(GLUTEmu_CallbackSystemPoll func) {
    GLUTEmu::Instance().SystemSetPollFunction(func);
}

void GLUTEmu_KeyboardSetButtonFunction(GLUTEmu_CallbackKeyboardButton func) {
    GLUTEmu::Instance().KeyboardSetButtonFunction(func);
}

void GLUTEmu_KeyboardSetCharacterFunction(GLUTEmu_CallbackKeyboardCharacter func) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().KeyboardSetCharacterFunction(func);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageKeyboardSetCharacterFunction(func));
    }
}

bool GLUTEmu_KeyboardIsKeyModifierSet(GLUTEmu_KeyboardKeyModifier modifier) {
    return GLUTEmu::Instance().KeyboardIsKeyModifierSet(modifier);
}

bool GLUTEmu_KeyboardToggleLockKeyState(GLUTEmu_KeyboardKeyModifier lockKey) {
    return GLUTEmu::Instance().KeyboardToggleLockKeyState(lockKey);
}

const char *GLUTEmu_KeyboardGetKeyName(GLUTEmu_KeyboardKey key, int scancode) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        return GLUTEmu::Instance().KeyboardGetKeyName(key, scancode);
    } else {
        GLUTEmu::MessageKeyboardGetKeyName msg(key, scancode);
        GLUTEmu::Instance().MessageQueue(&msg);
        msg.WaitForResponse();
        return msg.keyName;
    }
}

bool GLUTEmu_MouseSetStandardCursor(GLUTEmu_MouseStandardCursor style) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        return GLUTEmu::Instance().MouseSetStandardCursor(style);
    }
    GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageMouseSetStandardCursor(style));
    return true;
}

bool GLUTEmu_MouseSetCustomCursor(int32_t imageHandle, int hotspotX, int hotspotY) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        return GLUTEmu::Instance().MouseSetCustomCursor(imageHandle, hotspotX, hotspotY);
    }
    GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageMouseSetCustomCursor(imageHandle, hotspotX, hotspotY));
    return true;
}

void GLUTEmu_MouseSetCursorMode(GLUTEnum_MouseCursorMode mode) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().MouseSetCursorMode(mode);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageMouseSetCursorMode(mode));
    }
}

GLUTEnum_MouseCursorMode GLUTEmu_MouseGetCursorMode() {
    return GLUTEmu::Instance().MouseGetCursorMode();
}

void GLUTEmu_MouseMove(double x, double y) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().MouseMove(x, y);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageMouseMove(x, y));
    }
}

void GLUTEmu_MouseSetPositionFunction(GLUTEmu_CallbackMousePosition func) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().MouseSetPositionFunction(func);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageMouseSetPositionFunction(func));
    }
}

void GLUTEmu_MouseSetButtonFunction(GLUTEmu_CallbackMouseButton func) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().MouseSetButtonFunction(func);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageMouseSetButtonFunction(func));
    }
}

void GLUTEmu_MouseSetNotifyFunction(GLUTEmu_CallbackMouseNotify func) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().MouseSetNotifyFunction(func);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageMouseSetNotifyFunction(func));
    }
}

void GLUTEmu_MouseSetScrollFunction(GLUTEmu_CallbackMouseScroll func) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().MouseSetScrollFunction(func);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageMouseSetScrollFunction(func));
    }
}

void GLUTEmu_DropSetFilesFunction(GLUTEmu_CallbackDropFiles func) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        GLUTEmu::Instance().DropSetFilesFunction(func);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageDropSetFilesFunction(func));
    }
}

void GLUTEmu_MainLoop() {
    GLUTEmu::Instance().MainLoop();
}

double GLUTEmu_TimeGet() {
    return GLUTEmu::Instance().TimeGet();
}

void GLUTEmu_TimeSet(double time) {
    GLUTEmu::Instance().TimeSet(time);
}

void GLUTEmu_ProgramExit(int exitCode) {
    if (GLUTEmu::Instance().MessageIsMainThread()) {
        libqb_log_trace("Program exiting with code %d", exitCode);
        GLUTEmu::Instance().WindowSetCloseFunction(nullptr);
        GLUTEmu::Instance().WindowSetShouldClose(true);
        exit(exitCode);
    } else if (!GLUTEmu::Instance().MainLoopIsRunning()) {
        libqb_log_trace("Program exiting with code %d before main loop start", exitCode);
        exit(exitCode);
    } else {
        GLUTEmu::Instance().MessageQueue(new GLUTEmu::MessageProgramExit(exitCode));
    }
}

//----------------------------------------------------------------------------------------------------
// Multi-window C API (used by window-gui.cpp)
//----------------------------------------------------------------------------------------------------

bool GLUTEmu_MultiCreate(int32_t id, int32_t width, int32_t height, bool top, std::string_view title, int32_t flags, int32_t opacity, int32_t createFlags) {
    auto &e = GLUTEmu::Instance();
    if (!e.WindowIsCreated())
        return false;
    bool result = false;
    std::string t(title);
    e.MultiRunOnMain([&]() { result = GLUTEmu::Instance().MultiCreate(id, width, height, top, t, flags, opacity, createFlags); });
    return result;
}

void GLUTEmu_MultiDestroy(int32_t id) {
    auto &e = GLUTEmu::Instance();
    if (e.MessageIsMainThread()) {
        e.MultiDestroy(id);
        return;
    }
    GLUTEmu::MessageMultiDestroy msg(id);
    e.MessageQueue(&msg);
    msg.WaitForResponse();
}

bool GLUTEmu_MultiHasFocus(int32_t id) {
    auto &e = GLUTEmu::Instance();
    if (!e.WindowIsCreated())
        return false;
    return e.MultiHasFocus(id);
}

void GLUTEmu_MultiSubmitFrame(int32_t id, const uint32_t *pixels, int32_t width, int32_t height) {
    GLUTEmu::Instance().MultiSubmitFrame(id, pixels, width, height);
}

std::vector<GLUTEmu_MultiInfo> GLUTEmu_MultiList() {
    return GLUTEmu::Instance().MultiList();
}

bool GLUTEmu_MultiExists(int32_t id) {
    return GLUTEmu::Instance().MultiExists(id);
}

int32_t GLUTEmu_MultiOpenCount() {
    return GLUTEmu::Instance().MultiOpenCount();
}

int32_t GLUTEmu_MultiTop() {
    return GLUTEmu::Instance().MultiTop();
}

bool GLUTEmu_MultiOrder(int32_t id, int32_t op) {
    return GLUTEmu::Instance().MultiOrder(id, op);
}

int32_t GLUTEmu_MultiHover() {
    return GLUTEmu::Instance().MultiHover();
}

int32_t GLUTEmu_MultiEventWindow() {
    return GLUTEmu::Instance().MultiEventWindow();
}

void GLUTEmu_MultiSetTitle(int32_t id, std::string_view title) {
    std::string t(title);
    GLUTEmu::Instance().MultiRunOnMain([id, t]() { GLUTEmu::Instance().MultiSetTitle(id, t); });
}

std::string GLUTEmu_MultiGetTitle(int32_t id) {
    return GLUTEmu::Instance().MultiGetTitle(id);
}

void GLUTEmu_MultiMove(int32_t id, int x, int y, bool center) {
    GLUTEmu::Instance().MultiMoveAsync(id, x, y, center);
}

std::pair<int, int> GLUTEmu_MultiGetPosition(int32_t id) {
    return GLUTEmu::Instance().MultiGetPos(id);
}

void GLUTEmu_MultiSetHidden(int32_t id, bool hide) {
    GLUTEmu::Instance().MultiRunOnMain([id, hide]() { GLUTEmu::Instance().MultiSetHidden(id, hide); });
}

bool GLUTEmu_MultiIsHidden(int32_t id) {
    return GLUTEmu::Instance().MultiIsHidden(id);
}

void GLUTEmu_MultiOrderList(const std::vector<int32_t> &ids) {
    GLUTEmu::Instance().MultiOrderList(ids);
}

bool GLUTEmu_MultiSetLayer(int32_t id, int32_t layer) {
    return GLUTEmu::Instance().MultiSetLayer(id, layer);
}

int32_t GLUTEmu_MultiGetLayer(int32_t id) {
    return GLUTEmu::Instance().MultiGetLayer(id);
}

void GLUTEmu_MultiSetStyle(int32_t id, int32_t flags) {
    GLUTEmu::Instance().MultiRunOnMain([id, flags]() { GLUTEmu::Instance().MultiSetStyle(id, flags); });
}

int32_t GLUTEmu_MultiGetStyle(int32_t id) {
    int32_t r = 0;
    GLUTEmu::Instance().MultiRunOnMain([id, &r]() { r = GLUTEmu::Instance().MultiGetStyle(id); });
    return r;
}

void GLUTEmu_MultiSetOpacity(int32_t id, int32_t opacity) {
    GLUTEmu::Instance().MultiRunOnMain([id, opacity]() { GLUTEmu::Instance().MultiSetOpacity(id, opacity); });
}

void GLUTEmu_MultiMouseMove(int32_t id, double x, double y) {
    GLUTEmu::Instance().MultiRunOnMain([id, x, y]() { GLUTEmu::Instance().MultiMouseMove(id, x, y); });
}

void GLUTEmu_MultiMinimizeProgram() {
    GLUTEmu::Instance().MultiRunOnMain([]() { GLUTEmu::Instance().MultiMinimizeProgram(); });
}

void GLUTEmu_MultiMinimizeOne(int32_t id) {
    GLUTEmu::Instance().MultiRunOnMain([id]() { GLUTEmu::Instance().MultiMinimizeOne(id); });
}

bool GLUTEmu_MultiIsMinimized(int32_t id) {
    return GLUTEmu::Instance().MultiIsMinimized(id);
}

bool GLUTEmu_MultiAllMinimized() {
    return GLUTEmu::Instance().MultiAllMinimized();
}

int32_t GLUTEmu_MultiWindowExit(int32_t id) {
    return GLUTEmu::Instance().MultiWindowExit(id);
}

bool GLUTEmu_MultiTakeResize(int32_t id) {
    return GLUTEmu::Instance().MultiTakeResize(id);
}

std::pair<int, int> GLUTEmu_MultiGetWindowSize(int32_t id) {
    return GLUTEmu::Instance().MultiGetWindowSize(id);
}

void GLUTEmu_MultiResizeImage(int32_t id, int32_t width, int32_t height) {
    GLUTEmu::Instance().MultiResizeImage(id, width, height);
}

int32_t GLUTEmu_MultiGetOpacity(int32_t id) {
    int32_t r = 255;
    GLUTEmu::Instance().MultiRunOnMain([id, &r]() { r = GLUTEmu::Instance().MultiGetOpacity(id); });
    return r;
}

void GLUTEmu_MultiSetIcon(int32_t id, int32_t largeImageHandle, int32_t smallImageHandle) {
    GLUTEmu::Instance().MultiRunOnMain([=]() { GLUTEmu::Instance().MultiSetIcon(id, largeImageHandle, smallImageHandle); });
}

void GLUTEmu_MultiSetCursorMode(int32_t id, GLUTEnum_MouseCursorMode mode) {
    GLUTEmu::Instance().MultiRunOnMain([=]() { GLUTEmu::Instance().MultiSetCursorMode(id, mode); });
}

GLUTEnum_MouseCursorMode GLUTEmu_MultiGetCursorMode(int32_t id) {
    return GLUTEmu::Instance().MultiGetCursorMode(id);
}

void GLUTEmu_MultiSetStandardCursor(int32_t id, GLUTEmu_MouseStandardCursor style) {
    GLUTEmu::Instance().MultiRunOnMain([=]() { GLUTEmu::Instance().MultiSetStandardCursor(id, style); });
}

void GLUTEmu_MultiSetCustomCursor(int32_t id, int32_t imageHandle, int hotspotX, int hotspotY) {
    GLUTEmu::Instance().MultiRunOnMain([=]() { GLUTEmu::Instance().MultiSetCustomCursor(id, imageHandle, hotspotX, hotspotY); });
}

void GLUTEmu_MultiSetFullscreen(int32_t id, int mode, bool smooth) {
    GLUTEmu::Instance().MultiRunOnMain([=]() { GLUTEmu::Instance().MultiSetFullscreen(id, mode, smooth); });
}

int GLUTEmu_MultiGetFullscreen(int32_t id, bool *smooth) {
    return GLUTEmu::Instance().MultiGetFullscreen(id, smooth);
}

void GLUTEmu_MultiSetAllowFullscreen(int32_t id, int mode, int smooth) {
    GLUTEmu::Instance().MultiSetAllowFullscreen(id, mode, smooth);
}

void GLUTEmu_MultiSetResizeMode(int32_t id, int on_off, int smooth) {
    GLUTEmu::Instance().MultiRunOnMain([=]() { GLUTEmu::Instance().MultiSetResizeMode(id, on_off, smooth); });
}

bool GLUTEmu_MultiGetSmooth(int32_t id) {
    return GLUTEmu::Instance().MultiGetSmooth(id);
}

void GLUTEmu_MultiSetSizeLimits(int32_t id, int minW, int minH, int maxW, int maxH) {
    GLUTEmu::Instance().MultiRunOnMain([=]() { GLUTEmu::Instance().MultiSetSizeLimits(id, minW, minH, maxW, maxH); });
}

std::pair<int, int> GLUTEmu_MultiGetFramebufferSize(int32_t id) {
    std::pair<int, int> r;
    GLUTEmu::Instance().MultiRunOnMain([&]() { r = GLUTEmu::Instance().MultiGetFramebufferSize(id); });
    return r;
}

const void *GLUTEmu_MultiGetNativeHandle(int32_t id, int32_t type) {
    const void *r = nullptr;
    GLUTEmu::Instance().MultiRunOnMain([&]() { r = GLUTEmu::Instance().MultiGetNativeHandle(id, type); });
    return r;
}
