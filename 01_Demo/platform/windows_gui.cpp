#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include "../core/platform_backend.hpp"

#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

namespace gui
{
namespace
{

constexpr wchar_t kWindowClassName[] = L"ModernGuiEngineWindowClass";
constexpr float kDefaultDpi = 96.0f;

// Runtime-resolved Win10+ DPI APIs so binaries stay clean across SDK/MinGW versions.
using SetProcessDpiAwarenessContextFn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
using AdjustWindowRectExForDpiFn = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);

struct DpiApi
{
    SetProcessDpiAwarenessContextFn setProcessDpiAwarenessContext = nullptr;
    GetDpiForWindowFn getDpiForWindow = nullptr;
    AdjustWindowRectExForDpiFn adjustWindowRectExForDpi = nullptr;

    template <typename Fn>
    static Fn loadProc(HMODULE module, const char* name) noexcept
    {
        return reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(module, name)));
    }

    void load() noexcept
    {
        if (HMODULE user32 = GetModuleHandleW(L"user32.dll"))
        {
            setProcessDpiAwarenessContext = loadProc<SetProcessDpiAwarenessContextFn>(user32, "SetProcessDpiAwarenessContext");
            getDpiForWindow = loadProc<GetDpiForWindowFn>(user32, "GetDpiForWindow");
            adjustWindowRectExForDpi = loadProc<AdjustWindowRectExForDpiFn>(user32, "AdjustWindowRectExForDpi");
        }
    }

    [[nodiscard]] UINT windowDpi(HWND hwnd) const noexcept
    {
        if (getDpiForWindow && hwnd)
        {
            const UINT dpi = getDpiForWindow(hwnd);
            if (dpi > 0)
                return dpi;
        }
        return static_cast<UINT>(kDefaultDpi);
    }

    void adjustRectForDpi(RECT* rect, DWORD style, DWORD exStyle, UINT dpi) const noexcept
    {
        if (adjustWindowRectExForDpi)
        {
            adjustWindowRectExForDpi(rect, style, FALSE, exStyle, dpi);
        }
        else
        {
            AdjustWindowRectEx(rect, style, FALSE, exStyle);
        }
    }
};

std::wstring utf8ToUtf16(std::string_view utf8)
{
    if (utf8.empty())
        return {};

    const int required = MultiByteToWideChar(
        CP_UTF8, 0,
        utf8.data(), static_cast<int>(utf8.size()),
        nullptr, 0);
    if (required <= 0)
        return {};

    std::wstring result(static_cast<size_t>(required), L'\0');
    MultiByteToWideChar(
        CP_UTF8, 0,
        utf8.data(), static_cast<int>(utf8.size()),
        result.data(), required);
    return result;
}

DWORD buildWin32Style(WindowStyle flags) noexcept
{
    DWORD style = 0;

    if (hasFlag(flags, WindowStyle::Decorated))
    {
        style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
        if (hasFlag(flags, WindowStyle::Resizable))
            style |= WS_THICKFRAME | WS_MAXIMIZEBOX;
    }
    else
    {
        style = WS_POPUP;
    }

    if (hasFlag(flags, WindowStyle::StartMaximized))
        style |= WS_MAXIMIZE;
    if (hasFlag(flags, WindowStyle::StartMinimized))
        style |= WS_MINIMIZE;

    return style;
}

DWORD buildWin32ExStyle(WindowStyle flags) noexcept
{
    DWORD exStyle = WS_EX_APPWINDOW;
    if (hasFlag(flags, WindowStyle::AlwaysOnTop))
        exStyle |= WS_EX_TOPMOST;
    return exStyle;
}

KeyCode translateVirtualKey(WPARAM vk, LPARAM lParam) noexcept
{
    const bool extended = (lParam & (1LL << 24)) != 0;
    const UINT scanCode = static_cast<UINT>((lParam >> 16) & 0xFF);

    if (vk >= 'A' && vk <= 'Z')
        return static_cast<KeyCode>(static_cast<uint16_t>(KeyCode::A) + (vk - 'A'));
    if (vk >= '0' && vk <= '9')
        return static_cast<KeyCode>(static_cast<uint16_t>(KeyCode::Digit0) + (vk - '0'));
    if (vk >= VK_F1 && vk <= VK_F12)
        return static_cast<KeyCode>(static_cast<uint16_t>(KeyCode::F1) + (vk - VK_F1));

    switch (vk)
    {
    case VK_ESCAPE:  return KeyCode::Escape;
    case VK_RETURN:  return KeyCode::Enter;
    case VK_TAB:     return KeyCode::Tab;
    case VK_BACK:    return KeyCode::Backspace;
    case VK_SPACE:   return KeyCode::Space;
    case VK_INSERT:  return KeyCode::Insert;
    case VK_DELETE:  return KeyCode::Delete;
    case VK_HOME:    return KeyCode::Home;
    case VK_END:     return KeyCode::End;
    case VK_PRIOR:   return KeyCode::PageUp;
    case VK_NEXT:    return KeyCode::PageDown;
    case VK_LEFT:    return KeyCode::Left;
    case VK_RIGHT:   return KeyCode::Right;
    case VK_UP:      return KeyCode::Up;
    case VK_DOWN:    return KeyCode::Down;
    case VK_CAPITAL: return KeyCode::CapsLock;
    case VK_LWIN:    return KeyCode::LeftSuper;
    case VK_RWIN:    return KeyCode::RightSuper;
    case VK_SHIFT:
        return (MapVirtualKeyW(scanCode, MAPVK_VSC_TO_VK_EX) == VK_RSHIFT)
            ? KeyCode::RightShift
            : KeyCode::LeftShift;
    case VK_CONTROL:
        return extended ? KeyCode::RightControl : KeyCode::LeftControl;
    case VK_MENU:
        return extended ? KeyCode::RightAlt : KeyCode::LeftAlt;
    default:
        return KeyCode::Unknown;
    }
}

void applyDarkTitleBar(HWND hwnd, bool enabled) noexcept
{
    const BOOL dark = enabled ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
}

class Win32Backend;

struct Win32Window
{
    Win32Backend* backend = nullptr;
    WindowHandle handle{};
    HWND hwnd = nullptr;
    GraphicsApi graphicsApi = kDefaultGraphicsApi;
    WindowMode mode = WindowMode::Windowed;

    uint32_t minWidth = 320;
    uint32_t minHeight = 240;
    float dpiScale = 1.0f;

    bool cursorLocked = false;
    bool inSizeMove = false;
    int captureCount = 0;
    wchar_t pendingHighSurrogate = 0;

    // Saved window state when toggling borderless fullscreen
    LONG savedStyle = 0;
    LONG savedExStyle = 0;
    WINDOWPLACEMENT savedPlacement{};
    bool hasSavedPlacement = false;
};

class Win32Backend final : public IPlatformBackend
{
public:
    Win32Backend() = default;
    ~Win32Backend() override { shutdown(); }

    bool initialize() override
    {
        if (m_initialized)
            return true;

        m_hinstance = GetModuleHandleW(nullptr);
        m_dpiApi.load();

        // Opt into Per-Monitor V2 DPI awareness for crisp 4K / multi-monitor enterprise UIs.
        if (m_dpiApi.setProcessDpiAwarenessContext)
        {
            m_dpiApi.setProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        }

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = &Win32Backend::windowProcThunk;
        wc.hInstance = m_hinstance;
        wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr; // Swapchain (DX12/Vulkan) owns background; avoids GDI flicker.
        wc.lpszClassName = kWindowClassName;
        wc.hIconSm = LoadIconW(nullptr, IDI_APPLICATION);

        if (!RegisterClassExW(&wc))
        {
            const DWORD err = GetLastError();
            if (err != ERROR_CLASS_ALREADY_EXISTS)
                return false;
        }

        m_rawInputBuffer.reserve(256);
        m_backgroundBrush = CreateSolidBrush(RGB(24, 24, 28));
        m_initialized = true;
        return true;
    }

    void shutdown() noexcept override
    {
        if (!m_initialized)
            return;

        if (m_rawInputRegistered)
        {
            RAWINPUTDEVICE rid{};
            rid.usUsagePage = 0x01; // HID_USAGE_PAGE_GENERIC
            rid.usUsage = 0x02;     // HID_USAGE_GENERIC_MOUSE
            rid.dwFlags = RIDEV_REMOVE;
            rid.hwndTarget = nullptr;
            RegisterRawInputDevices(&rid, 1, sizeof(rid));
            m_rawInputRegistered = false;
        }

        if (m_backgroundBrush)
        {
            DeleteObject(m_backgroundBrush);
            m_backgroundBrush = nullptr;
        }

        ClipCursor(nullptr);
        setGlobalCursorVisible(true);
        UnregisterClassW(kWindowClassName, m_hinstance);
        m_initialized = false;
    }

    void* createWindow(const WindowDesc& desc, WindowHandle handle) override
    {
        if (!m_initialized)
            return nullptr;

        auto win = std::make_unique<Win32Window>();
        win->backend = this;
        win->handle = handle;
        win->graphicsApi = desc.graphicsApi;
        win->minWidth = desc.minWidth;
        win->minHeight = desc.minHeight;
        win->mode = WindowMode::Windowed;

        const DWORD style = buildWin32Style(desc.style);
        const DWORD exStyle = buildWin32ExStyle(desc.style);

        // Compute outer window dimensions so the client/swapchain area matches desc.width x desc.height.
        RECT rect{ 0, 0, static_cast<LONG>(desc.width), static_cast<LONG>(desc.height) };
        const UINT initialDpi = static_cast<UINT>(kDefaultDpi);
        m_dpiApi.adjustRectForDpi(&rect, style, exStyle, initialDpi);

        const int outerW = rect.right - rect.left;
        const int outerH = rect.bottom - rect.top;
        const int posX = desc.hasPosition ? desc.position.x : CW_USEDEFAULT;
        const int posY = desc.hasPosition ? desc.position.y : CW_USEDEFAULT;

        const std::wstring titleW = utf8ToUtf16(desc.title);

        HWND hwnd = CreateWindowExW(
            exStyle,
            kWindowClassName,
            titleW.c_str(),
            style,
            posX, posY,
            outerW, outerH,
            nullptr,
            nullptr,
            m_hinstance,
            win.get());

        if (!hwnd)
            return nullptr;

        win->hwnd = hwnd;
        win->dpiScale = static_cast<float>(m_dpiApi.windowDpi(hwnd)) / kDefaultDpi;

        if (hasFlag(desc.style, WindowStyle::DarkTitleBar))
            applyDarkTitleBar(hwnd, true);

        if (desc.mode == WindowMode::BorderlessFullscreen)
            setMode(win.get(), WindowMode::BorderlessFullscreen);

        if (!hasFlag(desc.style, WindowStyle::StartHidden))
        {
            int showCmd = SW_SHOW;
            if (desc.mode != WindowMode::BorderlessFullscreen)
            {
                if (hasFlag(desc.style, WindowStyle::StartMaximized))
                    showCmd = SW_SHOWMAXIMIZED;
                else if (hasFlag(desc.style, WindowStyle::StartMinimized))
                    showCmd = SW_SHOWMINIMIZED;
            }
            ShowWindow(hwnd, showCmd);
        }

        // Register raw mouse input once for low-latency 3D camera look.
        if (!m_rawInputRegistered)
        {
            RAWINPUTDEVICE rid{};
            rid.usUsagePage = 0x01; // Generic desktop controls
            rid.usUsage = 0x02;     // Mouse
            rid.dwFlags = 0;
            rid.hwndTarget = nullptr;
            if (RegisterRawInputDevices(&rid, 1, sizeof(rid)))
                m_rawInputRegistered = true;
        }

        return win.release();
    }

    void destroyWindow(void* platformWindow) noexcept override
    {
        auto* win = static_cast<Win32Window*>(platformWindow);
        if (!win)
            return;

        if (win->cursorLocked)
            applyCursorLock(win, false);

        if (win->hwnd)
        {
            SetWindowLongPtrW(win->hwnd, GWLP_USERDATA, 0);
            DestroyWindow(win->hwnd);
            win->hwnd = nullptr;
        }

        delete win;
    }

    void pollEvents(const EventSink& sink) override
    {
        SinkScope scope(m_activeSink, &sink);
        drainMessageQueue();
    }

    void waitEvents(const EventSink& sink, uint32_t timeoutMs) override
    {
        SinkScope scope(m_activeSink, &sink);

        // Sleep cleanly with ~0% CPU until input/window messages arrive (enterprise desktop mode).
        const DWORD waitTime = (timeoutMs == UINT32_MAX) ? INFINITE : timeoutMs;
        MsgWaitForMultipleObjectsEx(0, nullptr, waitTime, QS_ALLINPUT, MWMO_INPUTAVAILABLE);

        drainMessageQueue();
    }

    void showWindow(void* platformWindow, bool visible) override
    {
        auto* win = static_cast<Win32Window*>(platformWindow);
        if (win && win->hwnd)
            ShowWindow(win->hwnd, visible ? SW_SHOW : SW_HIDE);
    }

    void setTitle(void* platformWindow, std::string_view titleUtf8) override
    {
        auto* win = static_cast<Win32Window*>(platformWindow);
        if (win && win->hwnd)
        {
            const std::wstring titleW = utf8ToUtf16(titleUtf8);
            SetWindowTextW(win->hwnd, titleW.c_str());
        }
    }

    void setSize(void* platformWindow, uint32_t width, uint32_t height) override
    {
        auto* win = static_cast<Win32Window*>(platformWindow);
        if (!win || !win->hwnd || win->mode == WindowMode::BorderlessFullscreen)
            return;

        const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(win->hwnd, GWL_STYLE));
        const DWORD exStyle = static_cast<DWORD>(GetWindowLongPtrW(win->hwnd, GWL_EXSTYLE));
        RECT rect{ 0, 0, static_cast<LONG>(width), static_cast<LONG>(height) };
        m_dpiApi.adjustRectForDpi(&rect, style, exStyle, m_dpiApi.windowDpi(win->hwnd));

        SetWindowPos(
            win->hwnd, nullptr, 0, 0,
            rect.right - rect.left,
            rect.bottom - rect.top,
            SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    void setMode(void* platformWindow, WindowMode mode) override
    {
        auto* win = static_cast<Win32Window*>(platformWindow);
        if (!win || !win->hwnd || win->mode == mode)
            return;

        HWND hwnd = win->hwnd;
        if (mode == WindowMode::BorderlessFullscreen)
        {
            win->savedStyle = static_cast<LONG>(GetWindowLongPtrW(hwnd, GWL_STYLE));
            win->savedExStyle = static_cast<LONG>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE));
            win->savedPlacement.length = sizeof(WINDOWPLACEMENT);
            win->hasSavedPlacement = (GetWindowPlacement(hwnd, &win->savedPlacement) != FALSE);

            MONITORINFO mi{};
            mi.cbSize = sizeof(MONITORINFO);
            HMONITOR monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
            if (!GetMonitorInfoW(monitor, &mi))
                return;

            const LONG borderlessStyle = win->savedStyle & ~(WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU);
            SetWindowLongPtrW(hwnd, GWL_STYLE, borderlessStyle | WS_POPUP);
            SetWindowPos(
                hwnd, HWND_TOP,
                mi.rcMonitor.left, mi.rcMonitor.top,
                mi.rcMonitor.right - mi.rcMonitor.left,
                mi.rcMonitor.bottom - mi.rcMonitor.top,
                SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            win->mode = WindowMode::BorderlessFullscreen;
        }
        else
        {
            const LONG restoreStyle = (win->savedStyle != 0)
                ? win->savedStyle
                : static_cast<LONG>(buildWin32Style(WindowStyle::Default));
            const LONG restoreExStyle = (win->savedStyle != 0)
                ? win->savedExStyle
                : static_cast<LONG>(buildWin32ExStyle(WindowStyle::Default));
            SetWindowLongPtrW(hwnd, GWL_STYLE, restoreStyle);
            SetWindowLongPtrW(hwnd, GWL_EXSTYLE, restoreExStyle);
            if (win->hasSavedPlacement)
                SetWindowPlacement(hwnd, &win->savedPlacement);
            SetWindowPos(
                hwnd, nullptr, 0, 0, 0, 0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            win->mode = WindowMode::Windowed;
        }
    }

    void setCursorVisible(void* /*platformWindow*/, bool visible) override
    {
        setGlobalCursorVisible(visible);
    }

    void setCursorLocked(void* platformWindow, bool locked) override
    {
        auto* win = static_cast<Win32Window*>(platformWindow);
        if (win)
            applyCursorLock(win, locked);
    }

    WindowExtent getClientExtent(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const Win32Window*>(platformWindow);
        if (!win || !win->hwnd)
            return {};

        RECT rc{};
        if (!GetClientRect(win->hwnd, &rc))
            return {};

        return {
            static_cast<uint32_t>(std::max<LONG>(0, rc.right - rc.left)),
            static_cast<uint32_t>(std::max<LONG>(0, rc.bottom - rc.top))
        };
    }

    float getDpiScale(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const Win32Window*>(platformWindow);
        return win ? win->dpiScale : 1.0f;
    }

    NativeWindowHandle getNativeHandle(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const Win32Window*>(platformWindow);
        if (!win || !win->hwnd)
            return {};

        NativeWindowHandle native{};
        native.platform = NativePlatform::Win32;
        native.window = win->hwnd;
        native.display = m_hinstance;
        return native;
    }

    bool isMinimized(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const Win32Window*>(platformWindow);
        return (win && win->hwnd) ? (IsIconic(win->hwnd) != FALSE) : false;
    }

    bool isFocused(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const Win32Window*>(platformWindow);
        return (win && win->hwnd) ? (GetForegroundWindow() == win->hwnd) : false;
    }

private:
    struct SinkScope
    {
        const EventSink*& target;
        const EventSink* previous;

        SinkScope(const EventSink*& tgt, const EventSink* next) noexcept
            : target(tgt), previous(tgt)
        {
            target = next;
        }

        ~SinkScope() noexcept
        {
            target = previous;
        }
    };

    void emit(WindowEvent& event) const noexcept
    {
        if (m_activeSink && *m_activeSink)
        {
            try
            {
                (*m_activeSink)(event);
            }
            catch (...)
            {
                // Never allow C++ exceptions to unwind across Win32 callbacks.
            }
        }
    }

    void drainMessageQueue() noexcept
    {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
                break;

            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    void setGlobalCursorVisible(bool visible) noexcept
    {
        if (m_cursorVisible == visible)
            return;

        m_cursorVisible = visible;
        ShowCursor(visible ? TRUE : FALSE);
    }

    void applyCursorLock(Win32Window* win, bool locked) noexcept
    {
        win->cursorLocked = locked;
        if (locked && win->hwnd)
        {
            RECT clip{};
            GetClientRect(win->hwnd, &clip);
            POINT topLeft{ clip.left, clip.top };
            POINT bottomRight{ clip.right, clip.bottom };
            ClientToScreen(win->hwnd, &topLeft);
            ClientToScreen(win->hwnd, &bottomRight);
            clip = { topLeft.x, topLeft.y, bottomRight.x, bottomRight.y };
            ClipCursor(&clip);
        }
        else
        {
            ClipCursor(nullptr);
        }
    }

    static LRESULT CALLBACK windowProcThunk(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) noexcept
    {
        Win32Window* win = nullptr;

        if (msg == WM_NCCREATE)
        {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            win = static_cast<Win32Window*>(cs->lpCreateParams);
            if (win)
            {
                win->hwnd = hwnd;
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(win));
            }
        }
        else
        {
            win = reinterpret_cast<Win32Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }

        if (win && win->backend)
            return win->backend->handleMessage(win, hwnd, msg, wParam, lParam);

        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    LRESULT handleMessage(Win32Window* win, HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) noexcept
    {
        WindowEvent event{};
        event.window = win->handle;

        switch (msg)
        {
        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT:
        {
            PAINTSTRUCT ps{};
            if (HDC hdc = BeginPaint(hwnd, &ps))
            {
                if (m_backgroundBrush)
                    FillRect(hdc, &ps.rcPaint, m_backgroundBrush);
                EndPaint(hwnd, &ps);
            }
            return 0;
        }

        case WM_CLOSE:
            event.type = EventType::CloseRequested;
            emit(event);
            return 0; // WindowManager owns destruction (allows unsaved-work interception).

        case WM_DESTROY:
            event.type = EventType::Destroyed;
            emit(event);
            return 0;

        case WM_SETFOCUS:
            event.type = EventType::Focused;
            emit(event);
            return 0;

        case WM_KILLFOCUS:
            win->captureCount = 0;
            if (win->cursorLocked)
                applyCursorLock(win, false);
            event.type = EventType::FocusLost;
            emit(event);
            return 0;

        case WM_CAPTURECHANGED:
            win->captureCount = 0;
            return 0;

        case WM_GETMINMAXINFO:
        {
            if (win->mode == WindowMode::Windowed && (win->minWidth > 0 || win->minHeight > 0))
            {
                auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
                const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE));
                const DWORD exStyle = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE));
                RECT minRect{ 0, 0, static_cast<LONG>(win->minWidth), static_cast<LONG>(win->minHeight) };
                m_dpiApi.adjustRectForDpi(&minRect, style, exStyle, m_dpiApi.windowDpi(hwnd));
                mmi->ptMinTrackSize.x = minRect.right - minRect.left;
                mmi->ptMinTrackSize.y = minRect.bottom - minRect.top;
                return 0;
            }
            break;
        }

        case WM_ENTERSIZEMOVE:
            win->inSizeMove = true;
            event.type = EventType::ResizeBegin;
            emit(event);
            return 0;

        case WM_EXITSIZEMOVE:
            win->inSizeMove = false;
            if (win->cursorLocked)
                applyCursorLock(win, true);
            event.type = EventType::ResizeEnd;
            emit(event);
            return 0;

        case WM_SIZE:
        {
            const uint32_t width = LOWORD(lParam);
            const uint32_t height = HIWORD(lParam);

            if (wParam == SIZE_MINIMIZED)
            {
                event.type = EventType::Minimized;
                emit(event);
            }
            else if (wParam == SIZE_MAXIMIZED)
            {
                event.type = EventType::Maximized;
                emit(event);
            }
            else if (wParam == SIZE_RESTORED)
            {
                event.type = EventType::Restored;
                emit(event);
            }

            WindowEvent resizeEvent{};
            resizeEvent.window = win->handle;
            resizeEvent.type = EventType::Resized;
            resizeEvent.data.resize.width = width;
            resizeEvent.data.resize.height = height;
            emit(resizeEvent);

            if (win->cursorLocked)
                applyCursorLock(win, true);
            return 0;
        }

        case WM_MOVE:
            event.type = EventType::Moved;
            event.data.move.x = static_cast<int32_t>(static_cast<short>(LOWORD(lParam)));
            event.data.move.y = static_cast<int32_t>(static_cast<short>(HIWORD(lParam)));
            emit(event);
            return 0;

        case WM_DPICHANGED:
        {
            const UINT newDpi = LOWORD(wParam);
            win->dpiScale = static_cast<float>(newDpi) / kDefaultDpi;

            const auto* suggested = reinterpret_cast<const RECT*>(lParam);
            if (suggested)
            {
                SetWindowPos(
                    hwnd, nullptr,
                    suggested->left, suggested->top,
                    suggested->right - suggested->left,
                    suggested->bottom - suggested->top,
                    SWP_NOZORDER | SWP_NOACTIVATE);
            }

            const WindowExtent extent = getClientExtent(win);
            event.type = EventType::DpiChanged;
            event.data.dpi.scale = win->dpiScale;
            event.data.dpi.width = extent.width;
            event.data.dpi.height = extent.height;
            emit(event);
            return 0;
        }

        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            event.type = EventType::KeyDown;
            event.data.key.code = translateVirtualKey(wParam, lParam);
            event.data.key.scanCode = static_cast<uint32_t>((lParam >> 16) & 0xFF);
            event.data.key.repeat = (lParam & (1LL << 30)) != 0;
            emit(event);
            break;

        case WM_KEYUP:
        case WM_SYSKEYUP:
            event.type = EventType::KeyUp;
            event.data.key.code = translateVirtualKey(wParam, lParam);
            event.data.key.scanCode = static_cast<uint32_t>((lParam >> 16) & 0xFF);
            event.data.key.repeat = false;
            emit(event);
            break;

        case WM_CHAR:
        {
            const wchar_t ch = static_cast<wchar_t>(wParam);
            if (ch >= 0xD800 && ch <= 0xDBFF)
            {
                win->pendingHighSurrogate = ch;
                return 0;
            }

            char32_t codepoint = 0;
            if (ch >= 0xDC00 && ch <= 0xDFFF)
            {
                if (win->pendingHighSurrogate != 0)
                {
                    codepoint = 0x10000u
                        + ((static_cast<char32_t>(win->pendingHighSurrogate) - 0xD800u) << 10)
                        + (static_cast<char32_t>(ch) - 0xDC00u);
                    win->pendingHighSurrogate = 0;
                }
                else
                {
                    return 0;
                }
            }
            else
            {
                win->pendingHighSurrogate = 0;
                codepoint = static_cast<char32_t>(ch);
            }

            event.type = EventType::CharInput;
            event.data.text.codepoint = codepoint;
            emit(event);
            return 0;
        }

        case WM_MOUSEMOVE:
            event.type = EventType::MouseMove;
            event.data.mouse.x = static_cast<float>(GET_X_LPARAM(lParam));
            event.data.mouse.y = static_cast<float>(GET_Y_LPARAM(lParam));
            event.data.mouse.button = MouseButton::Unknown;
            emit(event);
            return 0;

        case WM_INPUT:
        {
            UINT dataSize = 0;
            GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, nullptr, &dataSize, sizeof(RAWINPUTHEADER));
            if (dataSize > 0)
            {
                if (m_rawInputBuffer.size() < dataSize)
                    m_rawInputBuffer.resize(dataSize);

                if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, m_rawInputBuffer.data(), &dataSize, sizeof(RAWINPUTHEADER)) == dataSize)
                {
                    const auto* raw = reinterpret_cast<const RAWINPUT*>(m_rawInputBuffer.data());
                    if (raw->header.dwType == RIM_TYPEMOUSE && (raw->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE) == 0)
                    {
                        const LONG dx = raw->data.mouse.lLastX;
                        const LONG dy = raw->data.mouse.lLastY;
                        if (dx != 0 || dy != 0)
                        {
                            event.type = EventType::RawMouseDelta;
                            event.data.rawMouse.dx = static_cast<float>(dx);
                            event.data.rawMouse.dy = static_cast<float>(dy);
                            emit(event);
                        }
                    }
                }
            }
            break;
        }

        case WM_LBUTTONDOWN:
            beginCapture(win, hwnd);
            emitMouseButton(win, EventType::MouseButtonDown, MouseButton::Left, lParam);
            return 0;
        case WM_LBUTTONUP:
            endCapture(win);
            emitMouseButton(win, EventType::MouseButtonUp, MouseButton::Left, lParam);
            return 0;
        case WM_RBUTTONDOWN:
            beginCapture(win, hwnd);
            emitMouseButton(win, EventType::MouseButtonDown, MouseButton::Right, lParam);
            return 0;
        case WM_RBUTTONUP:
            endCapture(win);
            emitMouseButton(win, EventType::MouseButtonUp, MouseButton::Right, lParam);
            return 0;
        case WM_MBUTTONDOWN:
            beginCapture(win, hwnd);
            emitMouseButton(win, EventType::MouseButtonDown, MouseButton::Middle, lParam);
            return 0;
        case WM_MBUTTONUP:
            endCapture(win);
            emitMouseButton(win, EventType::MouseButtonUp, MouseButton::Middle, lParam);
            return 0;
        case WM_XBUTTONDOWN:
            beginCapture(win, hwnd);
            emitMouseButton(win, EventType::MouseButtonDown,
                GET_XBUTTON_WPARAM(wParam) == XBUTTON1 ? MouseButton::X1 : MouseButton::X2, lParam);
            return TRUE;
        case WM_XBUTTONUP:
            endCapture(win);
            emitMouseButton(win, EventType::MouseButtonUp,
                GET_XBUTTON_WPARAM(wParam) == XBUTTON1 ? MouseButton::X1 : MouseButton::X2, lParam);
            return TRUE;

        case WM_MOUSEWHEEL:
            event.type = EventType::MouseWheel;
            event.data.wheel.deltaX = 0.0f;
            event.data.wheel.deltaY = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / static_cast<float>(WHEEL_DELTA);
            emit(event);
            return 0;

        case WM_MOUSEHWHEEL:
            event.type = EventType::MouseWheel;
            event.data.wheel.deltaX = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / static_cast<float>(WHEEL_DELTA);
            event.data.wheel.deltaY = 0.0f;
            emit(event);
            return 0;

        default:
            break;
        }

        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    static void beginCapture(Win32Window* win, HWND hwnd) noexcept
    {
        if (win->captureCount++ == 0)
            SetCapture(hwnd);
    }

    static void endCapture(Win32Window* win) noexcept
    {
        if (win->captureCount > 0 && --win->captureCount == 0)
            ReleaseCapture();
    }

    void emitMouseButton(Win32Window* win, EventType type, MouseButton button, LPARAM lParam) noexcept
    {
        WindowEvent event{};
        event.type = type;
        event.window = win->handle;
        event.data.mouse.x = static_cast<float>(GET_X_LPARAM(lParam));
        event.data.mouse.y = static_cast<float>(GET_Y_LPARAM(lParam));
        event.data.mouse.button = button;
        emit(event);
    }

    HINSTANCE m_hinstance = nullptr;
    HBRUSH m_backgroundBrush = nullptr;
    DpiApi m_dpiApi{};
    const EventSink* m_activeSink = nullptr;
    std::vector<std::byte> m_rawInputBuffer;
    bool m_initialized = false;
    bool m_rawInputRegistered = false;
    bool m_cursorVisible = true;
};

} // namespace

std::unique_ptr<IPlatformBackend> createPlatformBackend()
{
    return std::make_unique<Win32Backend>();
}

} // namespace gui

#endif // defined(_WIN32)
