#if defined(__ANDROID__)

#include "../core/platform_backend.hpp"

#include <android/configuration.h>
#include <android/input.h>
#include <android/keycodes.h>
#include <android/log.h>
#include <android/looper.h>
#include <android/native_window.h>
#include <android_native_app_glue.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <string_view>

extern int guiAppMain();

namespace gui
{
namespace
{

android_app* g_androidApp = nullptr;

constexpr float kDefaultAndroidDpi = 160.0f; // mdpi baseline

KeyCode translateAndroidKeyCode(int32_t keyCode) noexcept
{
    if (keyCode >= AKEYCODE_A && keyCode <= AKEYCODE_Z)
        return static_cast<KeyCode>(static_cast<uint16_t>(KeyCode::A) + (keyCode - AKEYCODE_A));
    if (keyCode >= AKEYCODE_0 && keyCode <= AKEYCODE_9)
        return static_cast<KeyCode>(static_cast<uint16_t>(KeyCode::Digit0) + (keyCode - AKEYCODE_0));
    if (keyCode >= AKEYCODE_F1 && keyCode <= AKEYCODE_F12)
        return static_cast<KeyCode>(static_cast<uint16_t>(KeyCode::F1) + (keyCode - AKEYCODE_F1));

    switch (keyCode)
    {
    case AKEYCODE_ESCAPE:
    case AKEYCODE_BACK:       return KeyCode::Escape;
    case AKEYCODE_ENTER:
    case AKEYCODE_NUMPAD_ENTER: return KeyCode::Enter;
    case AKEYCODE_TAB:        return KeyCode::Tab;
    case AKEYCODE_DEL:        return KeyCode::Backspace;
    case AKEYCODE_FORWARD_DEL: return KeyCode::Delete;
    case AKEYCODE_SPACE:      return KeyCode::Space;
    case AKEYCODE_INSERT:     return KeyCode::Insert;
    case AKEYCODE_MOVE_HOME:  return KeyCode::Home;
    case AKEYCODE_MOVE_END:   return KeyCode::End;
    case AKEYCODE_PAGE_UP:    return KeyCode::PageUp;
    case AKEYCODE_PAGE_DOWN:  return KeyCode::PageDown;
    case AKEYCODE_DPAD_LEFT:  return KeyCode::Left;
    case AKEYCODE_DPAD_RIGHT: return KeyCode::Right;
    case AKEYCODE_DPAD_UP:    return KeyCode::Up;
    case AKEYCODE_DPAD_DOWN:  return KeyCode::Down;
    case AKEYCODE_SHIFT_LEFT: return KeyCode::LeftShift;
    case AKEYCODE_SHIFT_RIGHT: return KeyCode::RightShift;
    case AKEYCODE_CTRL_LEFT:  return KeyCode::LeftControl;
    case AKEYCODE_CTRL_RIGHT: return KeyCode::RightControl;
    case AKEYCODE_ALT_LEFT:   return KeyCode::LeftAlt;
    case AKEYCODE_ALT_RIGHT:  return KeyCode::RightAlt;
    case AKEYCODE_META_LEFT:  return KeyCode::LeftSuper;
    case AKEYCODE_META_RIGHT: return KeyCode::RightSuper;
    case AKEYCODE_CAPS_LOCK:  return KeyCode::CapsLock;
    default:                  return KeyCode::Unknown;
    }
}

struct AndroidWindow
{
    WindowHandle handle{};
    ANativeWindow* nativeWindow = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;
    float dpiScale = 1.0f;
    bool focused = false;
    bool minimized = false;
};

class AndroidBackend final : public IPlatformBackend
{
public:
    AndroidBackend() = default;
    ~AndroidBackend() override { shutdown(); }

    bool initialize() override
    {
        if (m_initialized)
            return true;

        m_app = g_androidApp;
        if (!m_app)
            return false;

        m_app->userData = this;
        m_app->onAppCmd = &AndroidBackend::onAppCommandThunk;
        m_app->onInputEvent = &AndroidBackend::onInputEventThunk;

        // Wait until Android creates the initial ANativeWindow (or activity requests destroy).
        while (!m_app->window && !m_app->destroyRequested)
        {
            pumpLooper(16);
        }

        m_initialized = (m_app->window != nullptr);
        return m_initialized;
    }

    void shutdown() noexcept override
    {
        if (m_app)
        {
            if (m_app->userData == this)
            {
                m_app->userData = nullptr;
                m_app->onAppCmd = nullptr;
                m_app->onInputEvent = nullptr;
            }
            m_app = nullptr;
        }
        m_activeWindow = nullptr;
        m_initialized = false;
    }

    void* createWindow(const WindowDesc& /*desc*/, WindowHandle handle) override
    {
        if (!m_initialized || !m_app || !m_app->window)
            return nullptr;

        auto win = std::make_unique<AndroidWindow>();
        win->handle = handle;
        win->nativeWindow = m_app->window;
        win->width = static_cast<uint32_t>(std::max(0, ANativeWindow_getWidth(win->nativeWindow)));
        win->height = static_cast<uint32_t>(std::max(0, ANativeWindow_getHeight(win->nativeWindow)));
        win->dpiScale = queryDpiScale();
        win->focused = true;
        win->minimized = false;

        m_activeWindow = win.get();
        return win.release();
    }

    void destroyWindow(void* platformWindow) noexcept override
    {
        auto* win = static_cast<AndroidWindow*>(platformWindow);
        if (!win)
            return;

        if (m_activeWindow == win)
            m_activeWindow = nullptr;
        delete win;
    }

    void pollEvents(const EventSink& sink) override
    {
        SinkScope scope(m_activeSink, &sink);
        pumpLooper(0);
    }

    void waitEvents(const EventSink& sink, uint32_t timeoutMs) override
    {
        SinkScope scope(m_activeSink, &sink);
        const int waitMs = (timeoutMs == std::numeric_limits<uint32_t>::max())
            ? -1
            : static_cast<int>(std::min<uint32_t>(timeoutMs, static_cast<uint32_t>(std::numeric_limits<int>::max())));
        pumpLooper(waitMs);
    }

    void showWindow(void* /*platformWindow*/, bool /*visible*/) override {}
    void setTitle(void* /*platformWindow*/, std::string_view /*titleUtf8*/) override {}
    void setSize(void* /*platformWindow*/, uint32_t /*width*/, uint32_t /*height*/) override {}
    void setMode(void* /*platformWindow*/, WindowMode /*mode*/) override {}
    void setCursorVisible(void* /*platformWindow*/, bool /*visible*/) override {}
    void setCursorLocked(void* /*platformWindow*/, bool /*locked*/) override {}

    WindowExtent getClientExtent(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const AndroidWindow*>(platformWindow);
        return win ? WindowExtent{ win->width, win->height } : WindowExtent{};
    }

    float getDpiScale(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const AndroidWindow*>(platformWindow);
        return win ? win->dpiScale : 1.0f;
    }

    NativeWindowHandle getNativeHandle(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const AndroidWindow*>(platformWindow);
        if (!win || !win->nativeWindow)
            return {};

        NativeWindowHandle native{};
        native.platform = NativePlatform::Android;
        native.window = win->nativeWindow;
        native.display = m_app ? m_app->activity : nullptr;
        native.id = 0;
        return native;
    }

    bool isMinimized(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const AndroidWindow*>(platformWindow);
        return win ? win->minimized : false;
    }

    bool isFocused(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const AndroidWindow*>(platformWindow);
        return win ? win->focused : false;
    }

private:
    struct SinkScope
    {
        const EventSink*& target;
        const EventSink* previous;
        SinkScope(const EventSink*& tgt, const EventSink* next) noexcept : target(tgt), previous(tgt) { target = next; }
        ~SinkScope() noexcept { target = previous; }
    };

    void emit(WindowEvent& event) const noexcept
    {
        if (m_activeSink && *m_activeSink)
        {
            try { (*m_activeSink)(event); }
            catch (...) {}
        }
    }

    float queryDpiScale() const noexcept
    {
        if (m_app && m_app->config)
        {
            const int32_t density = AConfiguration_getDensity(m_app->config);
            if (density > 0 && density != ACONFIGURATION_DENSITY_DEFAULT && density != ACONFIGURATION_DENSITY_ANY)
                return static_cast<float>(density) / kDefaultAndroidDpi;
        }
        return 1.0f;
    }

    void pumpLooper(int timeoutMs) noexcept
    {
        int events = 0;
        android_poll_source* source = nullptr;

        while (ALooper_pollOnce(timeoutMs, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0)
        {
            if (source)
                source->process(m_app, source);

            if (m_app && m_app->destroyRequested)
            {
                if (m_activeWindow)
                {
                    WindowEvent ev{};
                    ev.type = EventType::CloseRequested;
                    ev.window = m_activeWindow->handle;
                    emit(ev);
                }
                break;
            }

            timeoutMs = 0; // Drain any remaining queued events non-blockingly.
        }
    }

    static void onAppCommandThunk(android_app* app, int32_t cmd) noexcept
    {
        if (auto* self = static_cast<AndroidBackend*>(app->userData))
            self->handleAppCommand(cmd);
    }

    void handleAppCommand(int32_t cmd) noexcept
    {
        AndroidWindow* win = m_activeWindow;
        if (!win)
            return;

        WindowEvent ev{};
        ev.window = win->handle;

        switch (cmd)
        {
        case APP_CMD_INIT_WINDOW:
            win->nativeWindow = m_app ? m_app->window : nullptr;
            win->minimized = (win->nativeWindow == nullptr);
            if (win->nativeWindow)
            {
                win->width = static_cast<uint32_t>(std::max(0, ANativeWindow_getWidth(win->nativeWindow)));
                win->height = static_cast<uint32_t>(std::max(0, ANativeWindow_getHeight(win->nativeWindow)));
                ev.type = EventType::Restored;
                emit(ev);

                WindowEvent resizeEv{};
                resizeEv.type = EventType::Resized;
                resizeEv.window = win->handle;
                resizeEv.data.resize.width = win->width;
                resizeEv.data.resize.height = win->height;
                emit(resizeEv);
            }
            break;

        case APP_CMD_TERM_WINDOW:
            win->nativeWindow = nullptr;
            win->width = 0;
            win->height = 0;
            win->minimized = true;
            ev.type = EventType::Minimized;
            emit(ev);
            break;

        case APP_CMD_WINDOW_RESIZED:
            if (win->nativeWindow)
            {
                win->width = static_cast<uint32_t>(std::max(0, ANativeWindow_getWidth(win->nativeWindow)));
                win->height = static_cast<uint32_t>(std::max(0, ANativeWindow_getHeight(win->nativeWindow)));
                ev.type = EventType::Resized;
                ev.data.resize.width = win->width;
                ev.data.resize.height = win->height;
                emit(ev);
            }
            break;

        case APP_CMD_CONFIG_CHANGED:
        {
            const float scale = queryDpiScale();
            if (scale != win->dpiScale)
            {
                win->dpiScale = scale;
                ev.type = EventType::DpiChanged;
                ev.data.dpi.scale = scale;
                ev.data.dpi.width = win->width;
                ev.data.dpi.height = win->height;
                emit(ev);
            }
            break;
        }

        case APP_CMD_GAINED_FOCUS:
            win->focused = true;
            ev.type = EventType::Focused;
            emit(ev);
            break;

        case APP_CMD_LOST_FOCUS:
            win->focused = false;
            ev.type = EventType::FocusLost;
            emit(ev);
            break;

        case APP_CMD_PAUSE:
            win->minimized = true;
            ev.type = EventType::Minimized;
            emit(ev);
            break;

        case APP_CMD_RESUME:
            win->minimized = false;
            ev.type = EventType::Restored;
            emit(ev);
            break;

        case APP_CMD_DESTROY:
            ev.type = EventType::Destroyed;
            emit(ev);
            break;

        default:
            break;
        }
    }

    static int32_t onInputEventThunk(android_app* app, AInputEvent* event) noexcept
    {
        if (auto* self = static_cast<AndroidBackend*>(app->userData))
            return self->handleInputEvent(event);
        return 0;
    }

    int32_t handleInputEvent(AInputEvent* inputEvent) noexcept
    {
        AndroidWindow* win = m_activeWindow;
        if (!win || !inputEvent)
            return 0;

        const int32_t type = AInputEvent_getType(inputEvent);
        if (type == AINPUT_EVENT_TYPE_MOTION)
        {
            const int32_t action = AMotionEvent_getAction(inputEvent);
            const int32_t masked = action & AMOTION_EVENT_ACTION_MASK;
            const size_t pointerIndex = static_cast<size_t>(
                (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
            const size_t pointerCount = AMotionEvent_getPointerCount(inputEvent);

            auto emitTouch = [&](EventType evType, size_t idx) noexcept {
                WindowEvent ev{};
                ev.type = evType;
                ev.window = win->handle;
                ev.data.touch.id = static_cast<uint32_t>(AMotionEvent_getPointerId(inputEvent, idx));
                ev.data.touch.x = AMotionEvent_getX(inputEvent, idx);
                ev.data.touch.y = AMotionEvent_getY(inputEvent, idx);
                ev.data.touch.pressure = AMotionEvent_getPressure(inputEvent, idx);
                emit(ev);

                if (idx == 0)
                {
                    WindowEvent mouseEv{};
                    mouseEv.window = win->handle;
                    mouseEv.data.mouse.x = ev.data.touch.x;
                    mouseEv.data.mouse.y = ev.data.touch.y;
                    mouseEv.data.mouse.button = (evType == EventType::TouchMove) ? MouseButton::Unknown : MouseButton::Left;
                    mouseEv.type = (evType == EventType::TouchDown) ? EventType::MouseButtonDown
                        : (evType == EventType::TouchMove ? EventType::MouseMove : EventType::MouseButtonUp);
                    emit(mouseEv);
                }
            };

            switch (masked)
            {
            case AMOTION_EVENT_ACTION_DOWN:
                emitTouch(EventType::TouchDown, 0);
                return 1;
            case AMOTION_EVENT_ACTION_POINTER_DOWN:
                if (pointerIndex < pointerCount)
                    emitTouch(EventType::TouchDown, pointerIndex);
                return 1;
            case AMOTION_EVENT_ACTION_MOVE:
                for (size_t i = 0; i < pointerCount; ++i)
                    emitTouch(EventType::TouchMove, i);
                return 1;
            case AMOTION_EVENT_ACTION_UP:
                emitTouch(EventType::TouchUp, 0);
                return 1;
            case AMOTION_EVENT_ACTION_POINTER_UP:
                if (pointerIndex < pointerCount)
                    emitTouch(EventType::TouchUp, pointerIndex);
                return 1;
            case AMOTION_EVENT_ACTION_CANCEL:
                for (size_t i = 0; i < pointerCount; ++i)
                    emitTouch(EventType::TouchCancel, i);
                return 1;
            default:
                break;
            }
        }
        else if (type == AINPUT_EVENT_TYPE_KEY)
        {
            const int32_t action = AKeyEvent_getAction(inputEvent);
            const int32_t keyCode = AKeyEvent_getKeyCode(inputEvent);
            const bool isDown = (action == AKEY_EVENT_ACTION_DOWN);

            WindowEvent ev{};
            ev.type = isDown ? EventType::KeyDown : EventType::KeyUp;
            ev.window = win->handle;
            ev.data.key.code = translateAndroidKeyCode(keyCode);
            ev.data.key.scanCode = static_cast<uint32_t>(AKeyEvent_getScanCode(inputEvent));
            ev.data.key.repeat = (AKeyEvent_getRepeatCount(inputEvent) > 0);
            emit(ev);

            if (keyCode == AKEYCODE_BACK && !isDown)
            {
                WindowEvent closeEv{};
                closeEv.type = EventType::CloseRequested;
                closeEv.window = win->handle;
                emit(closeEv);
            }
            return 1;
        }

        return 0;
    }

    android_app* m_app = nullptr;
    AndroidWindow* m_activeWindow = nullptr;
    const EventSink* m_activeSink = nullptr;
    bool m_initialized = false;
};

} // namespace

std::unique_ptr<IPlatformBackend> createPlatformBackend()
{
    return std::make_unique<AndroidBackend>();
}

} // namespace gui

// Android NativeActivity entry point: forwards cleanly into the portable main().
extern "C" void android_main(struct android_app* app)
{
    gui::g_androidApp = app;
    (void)guiAppMain();
    gui::g_androidApp = nullptr;
}

#endif // defined(__ANDROID__)
