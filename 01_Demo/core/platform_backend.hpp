#pragma once

#include "window_types.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>

namespace gui
{

using EventSink = std::function<void(WindowEvent&)>;

// Internal boundary implemented once per operating system (Win32, Wayland/X11, Cocoa).
// WindowManager talks exclusively to this interface, keeping application and renderer
// code completely free of platform headers and #ifdef branches.
class IPlatformBackend
{
public:
    virtual ~IPlatformBackend() = default;

    [[nodiscard]] virtual bool initialize() = 0;
    virtual void shutdown() noexcept = 0;

    [[nodiscard]] virtual void* createWindow(const WindowDesc& desc, WindowHandle handle) = 0;
    virtual void destroyWindow(void* platformWindow) noexcept = 0;

    // Non-blocking pump for real-time 3D rendering loops (Vulkan / DX12 Ultimate).
    virtual void pollEvents(const EventSink& sink) = 0;

    // Blocking wait for event-driven enterprise desktop UIs (near-zero idle CPU).
    // If timeoutMs is UINT32_MAX, waits indefinitely until an OS event arrives.
    virtual void waitEvents(const EventSink& sink, uint32_t timeoutMs) = 0;

    virtual void showWindow(void* platformWindow, bool visible) = 0;
    virtual void setTitle(void* platformWindow, std::string_view titleUtf8) = 0;
    virtual void setSize(void* platformWindow, uint32_t width, uint32_t height) = 0;
    virtual void setMode(void* platformWindow, WindowMode mode) = 0;
    virtual void setCursorVisible(void* platformWindow, bool visible) = 0;
    virtual void setCursorLocked(void* platformWindow, bool locked) = 0;

    [[nodiscard]] virtual WindowExtent getClientExtent(const void* platformWindow) const noexcept = 0;
    [[nodiscard]] virtual float getDpiScale(const void* platformWindow) const noexcept = 0;
    [[nodiscard]] virtual NativeWindowHandle getNativeHandle(const void* platformWindow) const noexcept = 0;
    [[nodiscard]] virtual bool isMinimized(const void* platformWindow) const noexcept = 0;
    [[nodiscard]] virtual bool isFocused(const void* platformWindow) const noexcept = 0;
};

// Implemented in the active platform backend translation unit (e.g. platform/windows_gui.cpp).
[[nodiscard]] std::unique_ptr<IPlatformBackend> createPlatformBackend();

} // namespace gui
