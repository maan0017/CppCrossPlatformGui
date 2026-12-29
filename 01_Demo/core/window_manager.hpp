#pragma once

#include "platform_backend.hpp"
#include "window_types.hpp"

#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <string_view>
#include <vector>

namespace gui
{

struct WindowManagerConfig
{
    bool autoDestroyOnClose = true;
    bool quitWhenLastWindowCloses = true;
};

// High-level, platform-agnostic window orchestrator.
//
// Owns the active OS backend (Win32, future Wayland/X11/Cocoa), tracks multiple
// windows via generational handles (O(1) lookup, dangling-handle safe), caches
// hot-path state (client extent, DPI scale, focus, minimized) to avoid syscalls
// in real-time DX12/Vulkan loops, and routes zero-allocation events.
class WindowManager
{
public:
    using EventCallback = std::function<void(WindowEvent&)>;

    explicit WindowManager(WindowManagerConfig config = {});
    explicit WindowManager(std::unique_ptr<IPlatformBackend> backend, WindowManagerConfig config = {});
    ~WindowManager();

    WindowManager(const WindowManager&) = delete;
    WindowManager& operator=(const WindowManager&) = delete;
    WindowManager(WindowManager&&) noexcept = default;
    WindowManager& operator=(WindowManager&&) noexcept = default;

    [[nodiscard]] bool initialize();
    void shutdown() noexcept;
    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }

    [[nodiscard]] WindowHandle createWindow(const WindowDesc& desc);
    void destroyWindow(WindowHandle handle);

    [[nodiscard]] bool isValid(WindowHandle handle) const noexcept;
    [[nodiscard]] uint32_t windowCount() const noexcept { return m_activeCount; }
    [[nodiscard]] bool hasOpenWindows() const noexcept { return m_activeCount > 0; }

    // Non-blocking event pump (3D games / continuous swapchain loops).
    void pollEvents();

    // Blocking event wait (enterprise desktop apps with event-driven UI updates).
    void waitEvents(uint32_t timeoutMs = std::numeric_limits<uint32_t>::max());

    void setEventCallback(EventCallback callback);

    [[nodiscard]] bool shouldQuit() const noexcept { return m_shouldQuit; }
    void requestQuit() noexcept { m_shouldQuit = true; }
    void clearQuitRequest() noexcept { m_shouldQuit = false; }

    // Window control
    void showWindow(WindowHandle handle, bool visible);
    void setTitle(WindowHandle handle, std::string_view titleUtf8);
    void setSize(WindowHandle handle, uint32_t width, uint32_t height);
    void setMode(WindowHandle handle, WindowMode mode);
    void toggleBorderlessFullscreen(WindowHandle handle);
    void setCursorVisible(WindowHandle handle, bool visible);
    void setCursorLocked(WindowHandle handle, bool locked);

    // Hot-path queries (O(1) cached reads — zero OS calls during rendering)
    [[nodiscard]] WindowExtent getClientExtent(WindowHandle handle) const noexcept;
    [[nodiscard]] float getDpiScale(WindowHandle handle) const noexcept;
    [[nodiscard]] WindowMode getMode(WindowHandle handle) const noexcept;
    [[nodiscard]] NativeWindowHandle getNativeHandle(WindowHandle handle) const noexcept;
    [[nodiscard]] bool isMinimized(WindowHandle handle) const noexcept;
    [[nodiscard]] bool isFocused(WindowHandle handle) const noexcept;
    [[nodiscard]] bool isCursorLocked(WindowHandle handle) const noexcept;

private:
    struct WindowEntry
    {
        void* platformWindow = nullptr;
        NativeWindowHandle nativeHandle{};
        uint32_t generation = 1;
        bool alive = false;

        WindowExtent clientExtent{};
        float dpiScale = 1.0f;
        WindowMode mode = WindowMode::Windowed;
        bool minimized = false;
        bool focused = false;
        bool cursorLocked = false;
    };

    [[nodiscard]] WindowEntry* findEntry(WindowHandle handle) noexcept;
    [[nodiscard]] const WindowEntry* findEntry(WindowHandle handle) const noexcept;
    void dispatchEvent(WindowEvent& event);

    std::unique_ptr<IPlatformBackend> m_backend;
    WindowManagerConfig m_config{};
    std::vector<WindowEntry> m_entries;
    std::vector<uint32_t> m_freeSlots;
    EventCallback m_callback;
    uint32_t m_activeCount = 0;
    bool m_initialized = false;
    bool m_shouldQuit = false;
};

} // namespace gui
