#pragma once

#include <cstdint>
#include <string_view>

namespace gui
{

struct WindowHandle
{
    uint32_t index = 0;
    uint32_t generation = 0;

    [[nodiscard]] constexpr bool isValid() const noexcept
    {
        return generation != 0;
    }

    [[nodiscard]] constexpr explicit operator bool() const noexcept
    {
        return isValid();
    }

    constexpr bool operator==(const WindowHandle&) const noexcept = default;
};

constexpr WindowHandle kInvalidWindowHandle{};

enum class GraphicsApi : uint8_t
{
    None = 0,
    Vulkan,
    DirectX12,
    Metal,
};

#if defined(_WIN32)
inline constexpr GraphicsApi kDefaultGraphicsApi = GraphicsApi::DirectX12;
#elif defined(__APPLE__)
inline constexpr GraphicsApi kDefaultGraphicsApi = GraphicsApi::Metal;
#else
inline constexpr GraphicsApi kDefaultGraphicsApi = GraphicsApi::Vulkan;
#endif

enum class WindowMode : uint8_t
{
    Windowed = 0,
    BorderlessFullscreen,
};

enum class WindowStyle : uint32_t
{
    None           = 0,
    Resizable      = 1u << 0,
    Decorated      = 1u << 1,
    AlwaysOnTop    = 1u << 2,
    StartMaximized = 1u << 3,
    StartMinimized = 1u << 4,
    StartHidden    = 1u << 5,
    DarkTitleBar   = 1u << 6,

    Default = Resizable | Decorated | DarkTitleBar,
};

constexpr WindowStyle operator|(WindowStyle lhs, WindowStyle rhs) noexcept
{
    return static_cast<WindowStyle>(
        static_cast<uint32_t>(lhs) | static_cast<uint32_t>(rhs));
}

constexpr WindowStyle operator&(WindowStyle lhs, WindowStyle rhs) noexcept
{
    return static_cast<WindowStyle>(
        static_cast<uint32_t>(lhs) & static_cast<uint32_t>(rhs));
}

constexpr WindowStyle& operator|=(WindowStyle& lhs, WindowStyle rhs) noexcept
{
    lhs = lhs | rhs;
    return lhs;
}

constexpr bool hasFlag(WindowStyle value, WindowStyle flag) noexcept
{
    return (static_cast<uint32_t>(value) & static_cast<uint32_t>(flag)) != 0;
}

struct WindowExtent
{
    uint32_t width = 0;
    uint32_t height = 0;

    constexpr bool operator==(const WindowExtent&) const noexcept = default;
};

struct WindowPosition
{
    int32_t x = 0;
    int32_t y = 0;
};

struct WindowDesc
{
    std::string_view title = "Application";
    uint32_t width = 1280;
    uint32_t height = 720;
    uint32_t minWidth = 320;
    uint32_t minHeight = 240;
    bool hasPosition = false;
    WindowPosition position{};
    WindowMode mode = WindowMode::Windowed;
    WindowStyle style = WindowStyle::Default;
    GraphicsApi graphicsApi = kDefaultGraphicsApi;
};

enum class NativePlatform : uint8_t
{
    Unknown = 0,
    Win32,
    Wayland,
    X11,
    Cocoa,
    Android,
    UIKit,
};

// Opaque OS handles for Vulkan surface creation (VkWin32SurfaceCreateInfoKHR,
// VkWaylandSurfaceCreateInfoKHR, VkXlibSurfaceCreateInfoKHR, VkAndroidSurfaceCreateInfoKHR,
// VkMetalSurfaceCreateInfoEXT), DirectX 12 Ultimate swapchain creation (CreateSwapChainForHwnd),
// and Metal (CAMetalLayer) without leaking platform headers into engine or UI code.
struct NativeWindowHandle
{
    NativePlatform platform = NativePlatform::Unknown;
    void* window = nullptr;    // HWND (Win32), NSWindow* (Cocoa), UIWindow* (UIKit), wl_surface* (Wayland), ANativeWindow* (Android)
    void* display = nullptr;   // HINSTANCE (Win32), Display* (X11), wl_display* (Wayland), CAMetalLayer* (Cocoa/UIKit)
    uint64_t id = 0;           // X11 Window ID or auxiliary platform handle
};

enum class MouseButton : uint8_t
{
    Unknown = 0,
    Left,
    Right,
    Middle,
    X1,
    X2,
};

enum class KeyCode : uint16_t
{
    Unknown = 0,

    // Alphanumeric
    A, B, C, D, E, F, G, H, I, J, K, L, M,
    N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Digit0, Digit1, Digit2, Digit3, Digit4,
    Digit5, Digit6, Digit7, Digit8, Digit9,

    // Control & navigation
    Escape,
    Enter,
    Tab,
    Backspace,
    Space,
    Insert,
    Delete,
    Home,
    End,
    PageUp,
    PageDown,
    Left,
    Right,
    Up,
    Down,

    // Modifiers
    LeftShift,
    RightShift,
    LeftControl,
    RightControl,
    LeftAlt,
    RightAlt,
    LeftSuper,
    RightSuper,
    CapsLock,

    // Function keys
    F1, F2, F3, F4, F5, F6,
    F7, F8, F9, F10, F11, F12,
};

enum class EventType : uint8_t
{
    None = 0,

    // Window lifecycle
    CloseRequested,
    Destroyed,
    Focused,
    FocusLost,
    Minimized,
    Maximized,
    Restored,

    // Geometry & DPI (swapchain & enterprise UI scaling)
    ResizeBegin,
    Resized,
    ResizeEnd,
    Moved,
    DpiChanged,

    // Keyboard & text input
    KeyDown,
    KeyUp,
    CharInput,

    // Pointer & raw input (3D camera look)
    MouseMove,
    RawMouseDelta,
    MouseButtonDown,
    MouseButtonUp,
    MouseWheel,

    // Multi-touch input (Android / iOS / touchscreens)
    TouchDown,
    TouchMove,
    TouchUp,
    TouchCancel,
};

// Fixed-size, zero-allocation POD event record suited for high-frequency game loops
// and responsive enterprise desktop UIs.
struct WindowEvent
{
    EventType type = EventType::None;
    WindowHandle window{};
    bool consumed = false;

    union
    {
        struct
        {
            uint32_t width;
            uint32_t height;
        } resize;

        struct
        {
            int32_t x;
            int32_t y;
        } move;

        struct
        {
            float scale;
            uint32_t width;
            uint32_t height;
        } dpi;

        struct
        {
            KeyCode code;
            uint32_t scanCode;
            bool repeat;
        } key;

        struct
        {
            char32_t codepoint;
        } text;

        struct
        {
            float x;
            float y;
            MouseButton button;
        } mouse;

        struct
        {
            float dx;
            float dy;
        } rawMouse;

        struct
        {
            float deltaX;
            float deltaY;
        } wheel;

        struct
        {
            uint32_t id;
            float x;
            float y;
            float pressure;
        } touch;
    } data{};
};

} // namespace gui
