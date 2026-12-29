#if defined(__linux__) && !defined(__ANDROID__)

#include "../core/platform_backend.hpp"

#include <wayland-client.h>
#include <xdg-shell-client-protocol.h>
#include <xkbcommon/xkbcommon.h>

#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <poll.h>
#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace gui
{
namespace
{

constexpr uint32_t kDefaultBackgroundArgb = 0xFF18181Cu;

KeyCode translateXkbKeySym(xkb_keysym_t sym) noexcept
{
    if (sym >= XKB_KEY_a && sym <= XKB_KEY_z)
        return static_cast<KeyCode>(static_cast<uint16_t>(KeyCode::A) + (sym - XKB_KEY_a));
    if (sym >= XKB_KEY_A && sym <= XKB_KEY_Z)
        return static_cast<KeyCode>(static_cast<uint16_t>(KeyCode::A) + (sym - XKB_KEY_A));
    if (sym >= XKB_KEY_0 && sym <= XKB_KEY_9)
        return static_cast<KeyCode>(static_cast<uint16_t>(KeyCode::Digit0) + (sym - XKB_KEY_0));
    if (sym >= XKB_KEY_F1 && sym <= XKB_KEY_F12)
        return static_cast<KeyCode>(static_cast<uint16_t>(KeyCode::F1) + (sym - XKB_KEY_F1));

    switch (sym)
    {
    case XKB_KEY_Escape:    return KeyCode::Escape;
    case XKB_KEY_Return:
    case XKB_KEY_KP_Enter:  return KeyCode::Enter;
    case XKB_KEY_Tab:       return KeyCode::Tab;
    case XKB_KEY_BackSpace: return KeyCode::Backspace;
    case XKB_KEY_space:     return KeyCode::Space;
    case XKB_KEY_Insert:    return KeyCode::Insert;
    case XKB_KEY_Delete:    return KeyCode::Delete;
    case XKB_KEY_Home:      return KeyCode::Home;
    case XKB_KEY_End:       return KeyCode::End;
    case XKB_KEY_Page_Up:   return KeyCode::PageUp;
    case XKB_KEY_Page_Down: return KeyCode::PageDown;
    case XKB_KEY_Left:      return KeyCode::Left;
    case XKB_KEY_Right:     return KeyCode::Right;
    case XKB_KEY_Up:        return KeyCode::Up;
    case XKB_KEY_Down:      return KeyCode::Down;
    case XKB_KEY_Shift_L:   return KeyCode::LeftShift;
    case XKB_KEY_Shift_R:   return KeyCode::RightShift;
    case XKB_KEY_Control_L: return KeyCode::LeftControl;
    case XKB_KEY_Control_R: return KeyCode::RightControl;
    case XKB_KEY_Alt_L:     return KeyCode::LeftAlt;
    case XKB_KEY_Alt_R:     return KeyCode::RightAlt;
    case XKB_KEY_Super_L:   return KeyCode::LeftSuper;
    case XKB_KEY_Super_R:   return KeyCode::RightSuper;
    case XKB_KEY_Caps_Lock: return KeyCode::CapsLock;
    default:                return KeyCode::Unknown;
    }
}

MouseButton translateLinuxButton(uint32_t button) noexcept
{
    switch (button)
    {
    case BTN_LEFT:   return MouseButton::Left;
    case BTN_RIGHT:  return MouseButton::Right;
    case BTN_MIDDLE: return MouseButton::Middle;
    case BTN_SIDE:   return MouseButton::X1;
    case BTN_EXTRA:  return MouseButton::X2;
    default:         return MouseButton::Unknown;
    }
}

int createAnonymousShmFile(size_t size) noexcept
{
    int fd = -1;
#if defined(__linux__) && defined(MFD_CLOEXEC)
    fd = memfd_create("gui-wayland-shm", MFD_CLOEXEC);
#endif
    if (fd < 0)
    {
        char tmpl[] = "/tmp/gui-wl-XXXXXX";
        fd = mkstemp(tmpl);
        if (fd >= 0)
            unlink(tmpl);
    }
    if (fd < 0)
        return -1;

    if (ftruncate(fd, static_cast<off_t>(size)) < 0)
    {
        close(fd);
        return -1;
    }
    return fd;
}

class WaylandBackend;

struct WaylandWindow
{
    WaylandBackend* backend = nullptr;
    WindowHandle handle{};
    wl_surface* surface = nullptr;
    xdg_surface* xdgSurface = nullptr;
    xdg_toplevel* xdgToplevel = nullptr;
    wl_buffer* shmBuffer = nullptr;
    void* shmData = nullptr;
    size_t shmSize = 0;

    GraphicsApi graphicsApi = kDefaultGraphicsApi;
    WindowMode mode = WindowMode::Windowed;

    uint32_t width = 1280;
    uint32_t height = 720;
    uint32_t pendingWidth = 0;
    uint32_t pendingHeight = 0;
    uint32_t minWidth = 320;
    uint32_t minHeight = 240;
    int32_t scale = 1;

    bool configured = false;
    bool visible = true;
    bool minimized = false;
    bool focused = false;
    bool cursorLocked = false;
    bool hasLastPointer = false;
    float lastPointerX = 0.0f;
    float lastPointerY = 0.0f;
};

class WaylandBackend final : public IPlatformBackend
{
public:
    WaylandBackend() = default;
    ~WaylandBackend() override { shutdown(); }

    bool initialize() override
    {
        if (m_initialized)
            return true;

        m_display = wl_display_connect(nullptr);
        if (!m_display)
            return false;

        m_xkbContext = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
        if (!m_xkbContext)
        {
            wl_display_disconnect(m_display);
            m_display = nullptr;
            return false;
        }

        m_registry = wl_display_get_registry(m_display);
        wl_registry_add_listener(m_registry, &kRegistryListener, this);
        wl_display_roundtrip(m_display);

        if (!m_compositor || !m_wmBase)
        {
            shutdown();
            return false;
        }

        xdg_wm_base_add_listener(m_wmBase, &kWmBaseListener, this);
        wl_display_roundtrip(m_display);

        m_initialized = true;
        return true;
    }

    void shutdown() noexcept override
    {
        if (m_display)
        {
            for (WaylandWindow* win : m_windows)
            {
                if (win)
                {
                    releaseShmBuffer(win);
                    if (win->xdgToplevel) xdg_toplevel_destroy(win->xdgToplevel);
                    if (win->xdgSurface) xdg_surface_destroy(win->xdgSurface);
                    if (win->surface) wl_surface_destroy(win->surface);
                    delete win;
                }
            }
            m_windows.clear();

            if (m_keyboard) { wl_keyboard_destroy(m_keyboard); m_keyboard = nullptr; }
            if (m_pointer) { wl_pointer_destroy(m_pointer); m_pointer = nullptr; }
            if (m_seat) { wl_seat_destroy(m_seat); m_seat = nullptr; }
            if (m_shm) { wl_shm_destroy(m_shm); m_shm = nullptr; }
            if (m_wmBase) { xdg_wm_base_destroy(m_wmBase); m_wmBase = nullptr; }
            if (m_compositor) { wl_compositor_destroy(m_compositor); m_compositor = nullptr; }
            if (m_registry) { wl_registry_destroy(m_registry); m_registry = nullptr; }

            wl_display_disconnect(m_display);
            m_display = nullptr;
        }

        if (m_xkbState) { xkb_state_unref(m_xkbState); m_xkbState = nullptr; }
        if (m_xkbKeymap) { xkb_keymap_unref(m_xkbKeymap); m_xkbKeymap = nullptr; }
        if (m_xkbContext) { xkb_context_unref(m_xkbContext); m_xkbContext = nullptr; }

        m_initialized = false;
    }

    void* createWindow(const WindowDesc& desc, WindowHandle handle) override
    {
        if (!m_initialized || !m_compositor || !m_wmBase)
            return nullptr;

        auto win = std::make_unique<WaylandWindow>();
        win->backend = this;
        win->handle = handle;
        win->graphicsApi = desc.graphicsApi;
        win->width = std::max<uint32_t>(1, desc.width);
        win->height = std::max<uint32_t>(1, desc.height);
        win->minWidth = desc.minWidth;
        win->minHeight = desc.minHeight;
        win->visible = !hasFlag(desc.style, WindowStyle::StartHidden);

        win->surface = wl_compositor_create_surface(m_compositor);
        if (!win->surface)
            return nullptr;

        win->xdgSurface = xdg_wm_base_get_xdg_surface(m_wmBase, win->surface);
        if (!win->xdgSurface)
        {
            wl_surface_destroy(win->surface);
            return nullptr;
        }

        win->xdgToplevel = xdg_surface_get_toplevel(win->xdgSurface);
        if (!win->xdgToplevel)
        {
            xdg_surface_destroy(win->xdgSurface);
            wl_surface_destroy(win->surface);
            return nullptr;
        }

        xdg_surface_add_listener(win->xdgSurface, &kXdgSurfaceListener, win.get());
        xdg_toplevel_add_listener(win->xdgToplevel, &kXdgToplevelListener, win.get());

        const std::string title(desc.title);
        xdg_toplevel_set_title(win->xdgToplevel, title.c_str());
        xdg_toplevel_set_app_id(win->xdgToplevel, "CrossPlatformGui");

        if (hasFlag(desc.style, WindowStyle::Resizable))
        {
            if (desc.minWidth > 0 || desc.minHeight > 0)
            {
                xdg_toplevel_set_min_size(
                    win->xdgToplevel,
                    static_cast<int32_t>(desc.minWidth),
                    static_cast<int32_t>(desc.minHeight));
            }
        }
        else
        {
            xdg_toplevel_set_min_size(win->xdgToplevel, static_cast<int32_t>(win->width), static_cast<int32_t>(win->height));
            xdg_toplevel_set_max_size(win->xdgToplevel, static_cast<int32_t>(win->width), static_cast<int32_t>(win->height));
        }

        if (desc.mode == WindowMode::BorderlessFullscreen)
        {
            win->mode = WindowMode::BorderlessFullscreen;
            xdg_toplevel_set_fullscreen(win->xdgToplevel, nullptr);
        }
        else if (hasFlag(desc.style, WindowStyle::StartMaximized))
        {
            xdg_toplevel_set_maximized(win->xdgToplevel);
        }
        else if (hasFlag(desc.style, WindowStyle::StartMinimized))
        {
            xdg_toplevel_set_minimized(win->xdgToplevel);
            win->minimized = true;
        }

        WaylandWindow* raw = win.release();
        m_windows.push_back(raw);

        // Initial commit triggers the compositor's first xdg_surface.configure event.
        wl_surface_commit(raw->surface);
        wl_display_roundtrip(m_display);
        if (raw->visible && raw->configured)
            presentShmBackground(raw);

        return raw;
    }

    void destroyWindow(void* platformWindow) noexcept override
    {
        auto* win = static_cast<WaylandWindow*>(platformWindow);
        if (!win)
            return;

        if (m_keyboardFocus == win) m_keyboardFocus = nullptr;
        if (m_pointerFocus == win) m_pointerFocus = nullptr;

        releaseShmBuffer(win);
        if (win->xdgToplevel) { xdg_toplevel_destroy(win->xdgToplevel); win->xdgToplevel = nullptr; }
        if (win->xdgSurface) { xdg_surface_destroy(win->xdgSurface); win->xdgSurface = nullptr; }
        if (win->surface) { wl_surface_destroy(win->surface); win->surface = nullptr; }

        if (m_display)
            wl_display_flush(m_display);

        auto it = std::find(m_windows.begin(), m_windows.end(), win);
        if (it != m_windows.end())
            m_windows.erase(it);

        delete win;
    }

    void pollEvents(const EventSink& sink) override
    {
        if (!m_display)
            return;

        SinkScope scope(m_activeSink, &sink);
        wl_display_dispatch_pending(m_display);
        wl_display_flush(m_display);

        while (wl_display_prepare_read(m_display) != 0)
            wl_display_dispatch_pending(m_display);

        struct pollfd fd{};
        fd.fd = wl_display_get_fd(m_display);
        fd.events = POLLIN;
        if (::poll(&fd, 1, 0) > 0 && (fd.revents & POLLIN))
        {
            wl_display_read_events(m_display);
            wl_display_dispatch_pending(m_display);
        }
        else
        {
            wl_display_cancel_read(m_display);
        }
    }

    void waitEvents(const EventSink& sink, uint32_t timeoutMs) override
    {
        if (!m_display)
            return;

        SinkScope scope(m_activeSink, &sink);
        wl_display_flush(m_display);

        while (wl_display_prepare_read(m_display) != 0)
        {
            wl_display_dispatch_pending(m_display);
            return;
        }

        struct pollfd fd{};
        fd.fd = wl_display_get_fd(m_display);
        fd.events = POLLIN;

        const int waitMs = (timeoutMs == std::numeric_limits<uint32_t>::max())
            ? -1
            : static_cast<int>(std::min<uint32_t>(timeoutMs, static_cast<uint32_t>(std::numeric_limits<int>::max())));

        int ret = 0;
        do
        {
            ret = ::poll(&fd, 1, waitMs);
        } while (ret < 0 && errno == EINTR);

        if (ret > 0 && (fd.revents & POLLIN))
        {
            wl_display_read_events(m_display);
            wl_display_dispatch_pending(m_display);
        }
        else
        {
            wl_display_cancel_read(m_display);
        }
    }

    void showWindow(void* platformWindow, bool visible) override
    {
        auto* win = static_cast<WaylandWindow*>(platformWindow);
        if (!win || !win->surface || !m_display)
            return;

        win->visible = visible;
        if (visible)
        {
            if (win->configured)
                presentShmBackground(win);
        }
        else
        {
            wl_surface_attach(win->surface, nullptr, 0, 0);
            wl_surface_commit(win->surface);
        }
        wl_display_flush(m_display);
    }

    void setTitle(void* platformWindow, std::string_view titleUtf8) override
    {
        auto* win = static_cast<WaylandWindow*>(platformWindow);
        if (!win || !win->xdgToplevel || !m_display)
            return;

        const std::string title(titleUtf8);
        xdg_toplevel_set_title(win->xdgToplevel, title.c_str());
        wl_display_flush(m_display);
    }

    void setSize(void* platformWindow, uint32_t width, uint32_t height) override
    {
        auto* win = static_cast<WaylandWindow*>(platformWindow);
        if (!win || !win->surface || win->mode == WindowMode::BorderlessFullscreen)
            return;

        win->width = std::max<uint32_t>(1, width);
        win->height = std::max<uint32_t>(1, height);
        if (win->visible && win->configured)
            presentShmBackground(win);
    }

    void setMode(void* platformWindow, WindowMode mode) override
    {
        auto* win = static_cast<WaylandWindow*>(platformWindow);
        if (!win || !win->xdgToplevel || win->mode == mode || !m_display)
            return;

        if (mode == WindowMode::BorderlessFullscreen)
            xdg_toplevel_set_fullscreen(win->xdgToplevel, nullptr);
        else
            xdg_toplevel_unset_fullscreen(win->xdgToplevel);

        win->mode = mode;
        wl_display_flush(m_display);
    }

    void setCursorVisible(void* platformWindow, bool visible) override
    {
        (void)platformWindow;
        m_cursorVisible = visible;
        if (m_pointer && !visible)
            wl_pointer_set_cursor(m_pointer, m_lastPointerEnterSerial, nullptr, 0, 0);
    }

    void setCursorLocked(void* platformWindow, bool locked) override
    {
        auto* win = static_cast<WaylandWindow*>(platformWindow);
        if (win)
            win->cursorLocked = locked;
        // True confinement on Wayland requires pointer-constraints-unstable-v1 / relative-pointer-v1.
    }

    WindowExtent getClientExtent(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const WaylandWindow*>(platformWindow);
        if (!win)
            return {};

        return {
            win->width * static_cast<uint32_t>(std::max(1, win->scale)),
            win->height * static_cast<uint32_t>(std::max(1, win->scale))
        };
    }

    float getDpiScale(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const WaylandWindow*>(platformWindow);
        return win ? static_cast<float>(std::max(1, win->scale)) : 1.0f;
    }

    NativeWindowHandle getNativeHandle(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const WaylandWindow*>(platformWindow);
        if (!win || !win->surface || !m_display)
            return {};

        NativeWindowHandle native{};
        native.platform = NativePlatform::Wayland;
        native.window = win->surface;
        native.display = m_display;
        native.id = 0;
        return native;
    }

    bool isMinimized(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const WaylandWindow*>(platformWindow);
        return win ? win->minimized : false;
    }

    bool isFocused(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const WaylandWindow*>(platformWindow);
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

    WaylandWindow* findWindowBySurface(wl_surface* surface) const noexcept
    {
        for (WaylandWindow* win : m_windows)
        {
            if (win && win->surface == surface)
                return win;
        }
        return nullptr;
    }

    static void releaseShmBuffer(WaylandWindow* win) noexcept
    {
        if (win->shmBuffer)
        {
            wl_buffer_destroy(win->shmBuffer);
            win->shmBuffer = nullptr;
        }
        if (win->shmData && win->shmSize > 0)
        {
            munmap(win->shmData, win->shmSize);
            win->shmData = nullptr;
            win->shmSize = 0;
        }
    }

    // Commits a solid dark wl_shm buffer so Wayland compositors actually map the window
    // before a Vulkan swapchain attaches to the wl_surface.
    void presentShmBackground(WaylandWindow* win) noexcept
    {
        if (!m_shm || !win->surface || win->width == 0 || win->height == 0)
            return;

        releaseShmBuffer(win);

        const uint32_t stride = win->width * 4u;
        const size_t size = static_cast<size_t>(stride) * static_cast<size_t>(win->height);
        const int fd = createAnonymousShmFile(size);
        if (fd < 0)
            return;

        void* data = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (data == MAP_FAILED)
        {
            close(fd);
            return;
        }

        auto* pixels = static_cast<uint32_t*>(data);
        const size_t count = static_cast<size_t>(win->width) * static_cast<size_t>(win->height);
        std::fill_n(pixels, count, kDefaultBackgroundArgb);

        wl_shm_pool* pool = wl_shm_create_pool(m_shm, fd, static_cast<int32_t>(size));
        close(fd);
        if (!pool)
        {
            munmap(data, size);
            return;
        }

        wl_buffer* buffer = wl_shm_pool_create_buffer(
            pool, 0,
            static_cast<int32_t>(win->width),
            static_cast<int32_t>(win->height),
            static_cast<int32_t>(stride),
            WL_SHM_FORMAT_XRGB8888);
        wl_shm_pool_destroy(pool);

        if (!buffer)
        {
            munmap(data, size);
            return;
        }

        win->shmBuffer = buffer;
        win->shmData = data;
        win->shmSize = size;

        wl_surface_attach(win->surface, buffer, 0, 0);
        wl_surface_damage_buffer(win->surface, 0, 0, static_cast<int32_t>(win->width), static_cast<int32_t>(win->height));
        wl_surface_commit(win->surface);
        wl_display_flush(m_display);
    }

    // ---- Wayland listeners ----

    static void onRegistryGlobal(void* data, wl_registry* registry, uint32_t id, const char* interface, uint32_t version)
    {
        auto* self = static_cast<WaylandBackend*>(data);
        if (std::strcmp(interface, wl_compositor_interface.name) == 0)
        {
            self->m_compositor = static_cast<wl_compositor*>(
                wl_registry_bind(registry, id, &wl_compositor_interface, std::min<uint32_t>(version, 4)));
        }
        else if (std::strcmp(interface, wl_shm_interface.name) == 0)
        {
            self->m_shm = static_cast<wl_shm*>(
                wl_registry_bind(registry, id, &wl_shm_interface, 1));
        }
        else if (std::strcmp(interface, xdg_wm_base_interface.name) == 0)
        {
            self->m_wmBase = static_cast<xdg_wm_base*>(
                wl_registry_bind(registry, id, &xdg_wm_base_interface, std::min<uint32_t>(version, 2)));
        }
        else if (std::strcmp(interface, wl_seat_interface.name) == 0 && !self->m_seat)
        {
            self->m_seat = static_cast<wl_seat*>(
                wl_registry_bind(registry, id, &wl_seat_interface, std::min<uint32_t>(version, 5)));
            wl_seat_add_listener(self->m_seat, &kSeatListener, self);
        }
    }

    static void onRegistryGlobalRemove(void*, wl_registry*, uint32_t) {}

    static void onWmBasePing(void*, xdg_wm_base* wmBase, uint32_t serial)
    {
        xdg_wm_base_pong(wmBase, serial);
    }

    static void onSeatCapabilities(void* data, wl_seat* seat, uint32_t caps)
    {
        auto* self = static_cast<WaylandBackend*>(data);
        if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !self->m_keyboard)
        {
            self->m_keyboard = wl_seat_get_keyboard(seat);
            wl_keyboard_add_listener(self->m_keyboard, &kKeyboardListener, self);
        }
        else if (!(caps & WL_SEAT_CAPABILITY_KEYBOARD) && self->m_keyboard)
        {
            wl_keyboard_destroy(self->m_keyboard);
            self->m_keyboard = nullptr;
        }

        if ((caps & WL_SEAT_CAPABILITY_POINTER) && !self->m_pointer)
        {
            self->m_pointer = wl_seat_get_pointer(seat);
            wl_pointer_add_listener(self->m_pointer, &kPointerListener, self);
        }
        else if (!(caps & WL_SEAT_CAPABILITY_POINTER) && self->m_pointer)
        {
            wl_pointer_destroy(self->m_pointer);
            self->m_pointer = nullptr;
        }
    }

    static void onSeatName(void*, wl_seat*, const char*) {}

    static void onXdgSurfaceConfigure(void* data, xdg_surface* xdgSurface, uint32_t serial)
    {
        auto* win = static_cast<WaylandWindow*>(data);
        xdg_surface_ack_configure(xdgSurface, serial);
        win->configured = true;

        bool sizeChanged = false;
        if (win->pendingWidth > 0 && win->pendingHeight > 0)
        {
            sizeChanged = (win->pendingWidth != win->width || win->pendingHeight != win->height);
            win->width = win->pendingWidth;
            win->height = win->pendingHeight;
            win->pendingWidth = 0;
            win->pendingHeight = 0;
        }

        if (win->visible)
            win->backend->presentShmBackground(win);

        if (sizeChanged)
        {
            WindowEvent ev{};
            ev.type = EventType::Resized;
            ev.window = win->handle;
            ev.data.resize.width = win->width;
            ev.data.resize.height = win->height;
            win->backend->emit(ev);
        }
    }

    static void onXdgToplevelConfigure(void* data, xdg_toplevel*, int32_t width, int32_t height, wl_array* states)
    {
        auto* win = static_cast<WaylandWindow*>(data);
        if (width > 0 && height > 0)
        {
            win->pendingWidth = static_cast<uint32_t>(width);
            win->pendingHeight = static_cast<uint32_t>(height);
        }

        bool activated = false;
        bool fullscreen = false;
        if (states)
        {
            const auto* s = static_cast<const uint32_t*>(states->data);
            const size_t count = states->size / sizeof(uint32_t);
            for (size_t i = 0; i < count; ++i)
            {
                if (s[i] == XDG_TOPLEVEL_STATE_ACTIVATED) activated = true;
                if (s[i] == XDG_TOPLEVEL_STATE_FULLSCREEN) fullscreen = true;
            }
        }
        win->mode = fullscreen ? WindowMode::BorderlessFullscreen : WindowMode::Windowed;

        if (activated != win->focused)
        {
            win->focused = activated;
            WindowEvent ev{};
            ev.type = activated ? EventType::Focused : EventType::FocusLost;
            ev.window = win->handle;
            win->backend->emit(ev);
        }
    }

    static void onXdgToplevelClose(void* data, xdg_toplevel*)
    {
        auto* win = static_cast<WaylandWindow*>(data);
        WindowEvent ev{};
        ev.type = EventType::CloseRequested;
        ev.window = win->handle;
        win->backend->emit(ev);
    }

    static void onKeyboardKeymap(void* data, wl_keyboard*, uint32_t format, int32_t fd, uint32_t size)
    {
        auto* self = static_cast<WaylandBackend*>(data);
        if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 || !self->m_xkbContext)
        {
            close(fd);
            return;
        }

        void* mapStr = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
        close(fd);
        if (mapStr == MAP_FAILED)
            return;

        xkb_keymap* keymap = xkb_keymap_new_from_string(
            self->m_xkbContext,
            static_cast<const char*>(mapStr),
            XKB_KEYMAP_FORMAT_TEXT_V1,
            XKB_KEYMAP_COMPILE_NO_FLAGS);
        munmap(mapStr, size);

        if (!keymap)
            return;

        if (self->m_xkbState) xkb_state_unref(self->m_xkbState);
        if (self->m_xkbKeymap) xkb_keymap_unref(self->m_xkbKeymap);
        self->m_xkbKeymap = keymap;
        self->m_xkbState = xkb_state_new(keymap);
    }

    static void onKeyboardEnter(void* data, wl_keyboard*, uint32_t, wl_surface* surface, wl_array*)
    {
        auto* self = static_cast<WaylandBackend*>(data);
        self->m_keyboardFocus = self->findWindowBySurface(surface);
    }

    static void onKeyboardLeave(void* data, wl_keyboard*, uint32_t, wl_surface*)
    {
        auto* self = static_cast<WaylandBackend*>(data);
        self->m_keyboardFocus = nullptr;
    }

    static void onKeyboardKey(void* data, wl_keyboard*, uint32_t, uint32_t, uint32_t key, uint32_t state)
    {
        auto* self = static_cast<WaylandBackend*>(data);
        WaylandWindow* win = self->m_keyboardFocus;
        if (!win)
            return;

        const uint32_t xkbKey = key + 8u;
        xkb_keysym_t sym = self->m_xkbState
            ? xkb_state_key_get_one_sym(self->m_xkbState, xkbKey)
            : XKB_KEY_NoSymbol;

        WindowEvent ev{};
        ev.type = (state == WL_KEYBOARD_KEY_STATE_PRESSED) ? EventType::KeyDown : EventType::KeyUp;
        ev.window = win->handle;
        ev.data.key.code = translateXkbKeySym(sym);
        ev.data.key.scanCode = key;
        ev.data.key.repeat = false;
        self->emit(ev);

        if (state == WL_KEYBOARD_KEY_STATE_PRESSED && self->m_xkbState)
        {
            const uint32_t cp = xkb_state_key_get_utf32(self->m_xkbState, xkbKey);
            if (cp != 0)
            {
                WindowEvent textEv{};
                textEv.type = EventType::CharInput;
                textEv.window = win->handle;
                textEv.data.text.codepoint = static_cast<char32_t>(cp);
                self->emit(textEv);
            }
        }
    }

    static void onKeyboardModifiers(void* data, wl_keyboard*, uint32_t, uint32_t dep, uint32_t lat, uint32_t lock, uint32_t grp)
    {
        auto* self = static_cast<WaylandBackend*>(data);
        if (self->m_xkbState)
            xkb_state_update_mask(self->m_xkbState, dep, lat, lock, 0, 0, grp);
    }

    static void onKeyboardRepeatInfo(void*, wl_keyboard*, int32_t, int32_t) {}

    static void onPointerEnter(void* data, wl_pointer* pointer, uint32_t serial, wl_surface* surface, wl_fixed_t sx, wl_fixed_t sy)
    {
        auto* self = static_cast<WaylandBackend*>(data);
        self->m_pointerFocus = self->findWindowBySurface(surface);
        self->m_lastPointerEnterSerial = serial;
        if (self->m_pointerFocus)
        {
            self->m_pointerFocus->lastPointerX = static_cast<float>(wl_fixed_to_double(sx));
            self->m_pointerFocus->lastPointerY = static_cast<float>(wl_fixed_to_double(sy));
            self->m_pointerFocus->hasLastPointer = true;
        }
        if (!self->m_cursorVisible)
            wl_pointer_set_cursor(pointer, serial, nullptr, 0, 0);
    }

    static void onPointerLeave(void* data, wl_pointer*, uint32_t, wl_surface*)
    {
        auto* self = static_cast<WaylandBackend*>(data);
        if (self->m_pointerFocus)
            self->m_pointerFocus->hasLastPointer = false;
        self->m_pointerFocus = nullptr;
    }

    static void onPointerMotion(void* data, wl_pointer*, uint32_t, wl_fixed_t sx, wl_fixed_t sy)
    {
        auto* self = static_cast<WaylandBackend*>(data);
        WaylandWindow* win = self->m_pointerFocus;
        if (!win)
            return;

        const float x = static_cast<float>(wl_fixed_to_double(sx));
        const float y = static_cast<float>(wl_fixed_to_double(sy));
        if (win->hasLastPointer)
        {
            const float dx = x - win->lastPointerX;
            const float dy = y - win->lastPointerY;
            if (dx != 0.0f || dy != 0.0f)
            {
                WindowEvent rawEv{};
                rawEv.type = EventType::RawMouseDelta;
                rawEv.window = win->handle;
                rawEv.data.rawMouse.dx = dx;
                rawEv.data.rawMouse.dy = dy;
                self->emit(rawEv);
            }
        }
        win->lastPointerX = x;
        win->lastPointerY = y;
        win->hasLastPointer = true;

        WindowEvent ev{};
        ev.type = EventType::MouseMove;
        ev.window = win->handle;
        ev.data.mouse.x = x;
        ev.data.mouse.y = y;
        ev.data.mouse.button = MouseButton::Unknown;
        self->emit(ev);
    }

    static void onPointerButton(void* data, wl_pointer*, uint32_t, uint32_t, uint32_t button, uint32_t state)
    {
        auto* self = static_cast<WaylandBackend*>(data);
        WaylandWindow* win = self->m_pointerFocus;
        if (!win)
            return;

        const MouseButton mapped = translateLinuxButton(button);
        if (mapped == MouseButton::Unknown)
            return;

        WindowEvent ev{};
        ev.type = (state == WL_POINTER_BUTTON_STATE_PRESSED) ? EventType::MouseButtonDown : EventType::MouseButtonUp;
        ev.window = win->handle;
        ev.data.mouse.x = win->lastPointerX;
        ev.data.mouse.y = win->lastPointerY;
        ev.data.mouse.button = mapped;
        self->emit(ev);
    }

    static void onPointerAxis(void* data, wl_pointer*, uint32_t, uint32_t axis, wl_fixed_t value)
    {
        auto* self = static_cast<WaylandBackend*>(data);
        WaylandWindow* win = self->m_pointerFocus;
        if (!win)
            return;

        const float delta = static_cast<float>(wl_fixed_to_double(value)) / -15.0f;
        WindowEvent ev{};
        ev.type = EventType::MouseWheel;
        ev.window = win->handle;
        ev.data.wheel.deltaX = (axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL) ? delta : 0.0f;
        ev.data.wheel.deltaY = (axis == WL_POINTER_AXIS_VERTICAL_SCROLL) ? delta : 0.0f;
        self->emit(ev);
    }

    static void onPointerFrame(void*, wl_pointer*) {}
    static void onPointerAxisSource(void*, wl_pointer*, uint32_t) {}
    static void onPointerAxisStop(void*, wl_pointer*, uint32_t, uint32_t) {}
    static void onPointerAxisDiscrete(void*, wl_pointer*, uint32_t, int32_t) {}

    static constexpr wl_registry_listener kRegistryListener = { onRegistryGlobal, onRegistryGlobalRemove };
    static constexpr xdg_wm_base_listener kWmBaseListener = { onWmBasePing };
    static constexpr wl_seat_listener kSeatListener = { onSeatCapabilities, onSeatName };
    static constexpr xdg_surface_listener kXdgSurfaceListener = { onXdgSurfaceConfigure };
    static constexpr xdg_toplevel_listener kXdgToplevelListener = { onXdgToplevelConfigure, onXdgToplevelClose };
    static constexpr wl_keyboard_listener kKeyboardListener = {
        onKeyboardKeymap, onKeyboardEnter, onKeyboardLeave, onKeyboardKey, onKeyboardModifiers, onKeyboardRepeatInfo
    };
    static constexpr wl_pointer_listener kPointerListener = {
        onPointerEnter, onPointerLeave, onPointerMotion, onPointerButton,
        onPointerAxis, onPointerFrame, onPointerAxisSource, onPointerAxisStop, onPointerAxisDiscrete
    };

    wl_display* m_display = nullptr;
    wl_registry* m_registry = nullptr;
    wl_compositor* m_compositor = nullptr;
    wl_shm* m_shm = nullptr;
    xdg_wm_base* m_wmBase = nullptr;
    wl_seat* m_seat = nullptr;
    wl_keyboard* m_keyboard = nullptr;
    wl_pointer* m_pointer = nullptr;

    xkb_context* m_xkbContext = nullptr;
    xkb_keymap* m_xkbKeymap = nullptr;
    xkb_state* m_xkbState = nullptr;

    std::vector<WaylandWindow*> m_windows;
    WaylandWindow* m_keyboardFocus = nullptr;
    WaylandWindow* m_pointerFocus = nullptr;
    const EventSink* m_activeSink = nullptr;
    uint32_t m_lastPointerEnterSerial = 0;
    bool m_cursorVisible = true;
    bool m_initialized = false;
};

} // namespace

#if defined(GUI_HAS_X11)
std::unique_ptr<IPlatformBackend> createWaylandBackend()
{
    return std::make_unique<WaylandBackend>();
}
#else
std::unique_ptr<IPlatformBackend> createPlatformBackend()
{
    return std::make_unique<WaylandBackend>();
}
#endif

} // namespace gui

#endif // defined(__linux__) && !defined(__ANDROID__)
