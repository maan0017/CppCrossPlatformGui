#if defined(__linux__) && !defined(__ANDROID__)

#include "../core/platform_backend.hpp"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xresource.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include <poll.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// X11 headers define global macros that collide with C++ identifiers and scoped enums
// (e.g. EventType::None, WindowStyle::None, GraphicsApi::None).
#ifdef None
static constexpr unsigned long kX11None = static_cast<unsigned long>(None);
#undef None
#else
static constexpr unsigned long kX11None = 0UL;
#endif

#ifdef True
static constexpr int kX11True = True;
#undef True
#else
static constexpr int kX11True = 1;
#endif

#ifdef False
static constexpr int kX11False = False;
#undef False
#else
static constexpr int kX11False = 0;
#endif

#ifdef Success
static constexpr int kX11Success = Success;
#undef Success
#else
static constexpr int kX11Success = 0;
#endif

#ifdef Bool
#undef Bool
#endif
#ifdef Status
#undef Status
#endif
#ifdef Always
#undef Always
#endif

namespace gui
{
namespace
{

constexpr float kDefaultDpi = 96.0f;
constexpr long kNetWmStateRemove = 0;
constexpr long kNetWmStateAdd = 1;
constexpr unsigned long kBackgroundPixel = 0x18181CUL;

struct MotifWmHints
{
    unsigned long flags = 0;
    unsigned long functions = 0;
    unsigned long decorations = 0;
    long inputMode = 0;
    unsigned long status = 0;
};

constexpr unsigned long kMotifHintsDecorations = (1UL << 1);

uint32_t decodeUtf8Codepoint(const char* data, size_t len, size_t& index) noexcept
{
    const auto b0 = static_cast<uint8_t>(data[index]);
    if (b0 < 0x80u)
    {
        ++index;
        return b0;
    }

    if ((b0 & 0xE0u) == 0xC0u && index + 1 < len)
    {
        const auto b1 = static_cast<uint8_t>(data[index + 1]);
        if ((b1 & 0xC0u) == 0x80u)
        {
            index += 2;
            return (static_cast<uint32_t>(b0 & 0x1Fu) << 6) |
                   static_cast<uint32_t>(b1 & 0x3Fu);
        }
    }
    else if ((b0 & 0xF0u) == 0xE0u && index + 2 < len)
    {
        const auto b1 = static_cast<uint8_t>(data[index + 1]);
        const auto b2 = static_cast<uint8_t>(data[index + 2]);
        if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u)
        {
            index += 3;
            return (static_cast<uint32_t>(b0 & 0x0Fu) << 12) |
                   (static_cast<uint32_t>(b1 & 0x3Fu) << 6) |
                   static_cast<uint32_t>(b2 & 0x3Fu);
        }
    }
    else if ((b0 & 0xF8u) == 0xF0u && index + 3 < len)
    {
        const auto b1 = static_cast<uint8_t>(data[index + 1]);
        const auto b2 = static_cast<uint8_t>(data[index + 2]);
        const auto b3 = static_cast<uint8_t>(data[index + 3]);
        if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u && (b3 & 0xC0u) == 0x80u)
        {
            index += 4;
            return (static_cast<uint32_t>(b0 & 0x07u) << 18) |
                   (static_cast<uint32_t>(b1 & 0x3Fu) << 12) |
                   (static_cast<uint32_t>(b2 & 0x3Fu) << 6) |
                   static_cast<uint32_t>(b3 & 0x3Fu);
        }
    }

    ++index;
    return 0;
}

KeyCode translateKeySym(KeySym sym) noexcept
{
    if (sym >= XK_a && sym <= XK_z)
        return static_cast<KeyCode>(static_cast<uint16_t>(KeyCode::A) + (sym - XK_a));
    if (sym >= XK_A && sym <= XK_Z)
        return static_cast<KeyCode>(static_cast<uint16_t>(KeyCode::A) + (sym - XK_A));
    if (sym >= XK_0 && sym <= XK_9)
        return static_cast<KeyCode>(static_cast<uint16_t>(KeyCode::Digit0) + (sym - XK_0));
    if (sym >= XK_F1 && sym <= XK_F12)
        return static_cast<KeyCode>(static_cast<uint16_t>(KeyCode::F1) + (sym - XK_F1));

    switch (sym)
    {
    case XK_Escape:    return KeyCode::Escape;
    case XK_Return:
    case XK_KP_Enter:  return KeyCode::Enter;
    case XK_Tab:       return KeyCode::Tab;
    case XK_BackSpace: return KeyCode::Backspace;
    case XK_space:     return KeyCode::Space;
    case XK_Insert:    return KeyCode::Insert;
    case XK_Delete:    return KeyCode::Delete;
    case XK_Home:      return KeyCode::Home;
    case XK_End:       return KeyCode::End;
    case XK_Page_Up:   return KeyCode::PageUp;
    case XK_Page_Down: return KeyCode::PageDown;
    case XK_Left:      return KeyCode::Left;
    case XK_Right:     return KeyCode::Right;
    case XK_Up:        return KeyCode::Up;
    case XK_Down:      return KeyCode::Down;
    case XK_Shift_L:   return KeyCode::LeftShift;
    case XK_Shift_R:   return KeyCode::RightShift;
    case XK_Control_L: return KeyCode::LeftControl;
    case XK_Control_R: return KeyCode::RightControl;
    case XK_Alt_L:     return KeyCode::LeftAlt;
    case XK_Alt_R:     return KeyCode::RightAlt;
    case XK_Super_L:   return KeyCode::LeftSuper;
    case XK_Super_R:   return KeyCode::RightSuper;
    case XK_Caps_Lock: return KeyCode::CapsLock;
    default:           return KeyCode::Unknown;
    }
}

class X11Backend;

struct X11Window
{
    X11Backend* backend = nullptr;
    WindowHandle handle{};
    ::Window window = kX11None;
    XIC xic = nullptr;
    GraphicsApi graphicsApi = kDefaultGraphicsApi;
    WindowMode mode = WindowMode::Windowed;

    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t minWidth = 320;
    uint32_t minHeight = 240;
    int32_t posX = 0;
    int32_t posY = 0;
    float dpiScale = 1.0f;

    bool resizable = true;
    bool minimized = false;
    bool focused = false;
    bool cursorLocked = false;
    bool cursorVisible = true;
    bool hasLastPointer = false;
    bool ignoreNextWarp = false;
    int lastPointerX = 0;
    int lastPointerY = 0;
};

class X11Backend final : public IPlatformBackend
{
public:
    X11Backend() = default;
    ~X11Backend() override { shutdown(); }

    bool initialize() override
    {
        if (m_initialized)
            return true;

        XInitThreads();

        m_display = XOpenDisplay(nullptr);
        if (!m_display)
            return false;

        m_screen = DefaultScreen(m_display);
        m_root = RootWindow(m_display, m_screen);

        m_wmDeleteWindow = XInternAtom(m_display, "WM_DELETE_WINDOW", kX11False);
        m_wmState = XInternAtom(m_display, "WM_STATE", kX11False);
        m_netWmState = XInternAtom(m_display, "_NET_WM_STATE", kX11False);
        m_netWmStateFullscreen = XInternAtom(m_display, "_NET_WM_STATE_FULLSCREEN", kX11False);
        m_netWmStateAbove = XInternAtom(m_display, "_NET_WM_STATE_ABOVE", kX11False);
        m_netWmStateMaxVert = XInternAtom(m_display, "_NET_WM_STATE_MAXIMIZED_VERT", kX11False);
        m_netWmStateMaxHorz = XInternAtom(m_display, "_NET_WM_STATE_MAXIMIZED_HORZ", kX11False);
        m_netWmName = XInternAtom(m_display, "_NET_WM_NAME", kX11False);
        m_utf8String = XInternAtom(m_display, "UTF8_STRING", kX11False);
        m_motifWmHints = XInternAtom(m_display, "_MOTIF_WM_HINTS", kX11False);
        m_gtkThemeVariant = XInternAtom(m_display, "_GTK_THEME_VARIANT", kX11False);

        // Optional input method for proper UTF-8 CharInput across keyboard layouts.
        m_xim = XOpenIM(m_display, nullptr, nullptr, nullptr);

        // Create a 1x1 transparent cursor for setCursorVisible(false).
        static constexpr char kBlankBits[] = { 0 };
        Pixmap blankPixmap = XCreateBitmapFromData(m_display, m_root, kBlankBits, 1, 1);
        if (blankPixmap != kX11None)
        {
            XColor dummy{};
            m_hiddenCursor = XCreatePixmapCursor(
                m_display, blankPixmap, blankPixmap, &dummy, &dummy, 0, 0);
            XFreePixmap(m_display, blankPixmap);
        }

        m_dpiScale = queryDisplayDpiScale();
        m_initialized = true;
        return true;
    }

    void shutdown() noexcept override
    {
        if (!m_initialized)
            return;

        if (m_display)
        {
            XUngrabPointer(m_display, CurrentTime);

            for (X11Window* win : m_windows)
            {
                if (win)
                {
                    if (win->xic)
                    {
                        XDestroyIC(win->xic);
                        win->xic = nullptr;
                    }
                    if (win->window != kX11None)
                    {
                        XDestroyWindow(m_display, win->window);
                        win->window = kX11None;
                    }
                    delete win;
                }
            }
            m_windows.clear();

            if (m_hiddenCursor != kX11None)
            {
                XFreeCursor(m_display, m_hiddenCursor);
                m_hiddenCursor = kX11None;
            }

            if (m_xim)
            {
                XCloseIM(m_xim);
                m_xim = nullptr;
            }

            XCloseDisplay(m_display);
            m_display = nullptr;
        }

        m_initialized = false;
    }

    void* createWindow(const WindowDesc& desc, WindowHandle handle) override
    {
        if (!m_initialized || !m_display)
            return nullptr;

        auto win = std::make_unique<X11Window>();
        win->backend = this;
        win->handle = handle;
        win->graphicsApi = desc.graphicsApi;
        win->width = std::max<uint32_t>(1, desc.width);
        win->height = std::max<uint32_t>(1, desc.height);
        win->minWidth = desc.minWidth;
        win->minHeight = desc.minHeight;
        win->resizable = hasFlag(desc.style, WindowStyle::Resizable);
        win->dpiScale = m_dpiScale;
        win->mode = WindowMode::Windowed;

        XSetWindowAttributes attrs{};
        attrs.background_pixel = kBackgroundPixel;
        attrs.border_pixel = 0;
        attrs.event_mask =
            StructureNotifyMask |
            FocusChangeMask |
            KeyPressMask |
            KeyReleaseMask |
            ButtonPressMask |
            ButtonReleaseMask |
            PointerMotionMask |
            ExposureMask |
            PropertyChangeMask;

        const unsigned long attrMask = CWBackPixel | CWBorderPixel | CWEventMask;
        const int posX = desc.hasPosition ? desc.position.x : 0;
        const int posY = desc.hasPosition ? desc.position.y : 0;

        ::Window xwin = XCreateWindow(
            m_display,
            m_root,
            posX,
            posY,
            win->width,
            win->height,
            0,
            CopyFromParent,
            InputOutput,
            CopyFromParent,
            attrMask,
            &attrs);

        if (xwin == kX11None)
            return nullptr;

        win->window = xwin;
        win->posX = posX;
        win->posY = posY;

        // Subscribe to WM close button so WindowManager owns destruction.
        Atom protocols[] = { m_wmDeleteWindow };
        XSetWMProtocols(m_display, xwin, protocols, 1);

        // Apply window title (ASCII + UTF-8 _NET_WM_NAME).
        applyTitle(xwin, desc.title);

        // Configure size constraints (min size and non-resizable lock).
        applySizeHints(win.get());

        // Undecorated window via Motif hints.
        if (!hasFlag(desc.style, WindowStyle::Decorated))
        {
            MotifWmHints hints{};
            hints.flags = kMotifHintsDecorations;
            hints.decorations = 0;
            XChangeProperty(
                m_display, xwin, m_motifWmHints, m_motifWmHints, 32,
                PropModeReplace, reinterpret_cast<const unsigned char*>(&hints), 5);
        }

        // Request dark window decorations on GTK/GNOME-compatible compositors.
        if (hasFlag(desc.style, WindowStyle::DarkTitleBar))
        {
            static constexpr char kDark[] = "dark";
            XChangeProperty(
                m_display, xwin, m_gtkThemeVariant, m_utf8String, 8,
                PropModeReplace, reinterpret_cast<const unsigned char*>(kDark),
                static_cast<int>(sizeof(kDark) - 1));
        }

        // Initial _NET_WM_STATE flags before mapping.
        std::vector<Atom> initialStates;
        if (hasFlag(desc.style, WindowStyle::AlwaysOnTop))
            initialStates.push_back(m_netWmStateAbove);
        if (desc.mode == WindowMode::BorderlessFullscreen)
        {
            initialStates.push_back(m_netWmStateFullscreen);
            win->mode = WindowMode::BorderlessFullscreen;
        }
        else if (hasFlag(desc.style, WindowStyle::StartMaximized))
        {
            initialStates.push_back(m_netWmStateMaxVert);
            initialStates.push_back(m_netWmStateMaxHorz);
        }

        if (!initialStates.empty())
        {
            XChangeProperty(
                m_display, xwin, m_netWmState, XA_ATOM, 32, PropModeReplace,
                reinterpret_cast<const unsigned char*>(initialStates.data()),
                static_cast<int>(initialStates.size()));
        }

        if (hasFlag(desc.style, WindowStyle::StartMinimized))
        {
            XWMHints* wmHints = XAllocWMHints();
            if (wmHints)
            {
                wmHints->flags = StateHint;
                wmHints->initial_state = IconicState;
                XSetWMHints(m_display, xwin, wmHints);
                XFree(wmHints);
            }
            win->minimized = true;
        }

        if (m_xim)
        {
            win->xic = XCreateIC(
                m_xim,
                XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
                XNClientWindow, xwin,
                XNFocusWindow, xwin,
                nullptr);
        }

        if (!hasFlag(desc.style, WindowStyle::StartHidden))
        {
            XMapWindow(m_display, xwin);
            if (desc.hasPosition)
                XMoveWindow(m_display, xwin, posX, posY);
        }

        XFlush(m_display);

        X11Window* raw = win.release();
        m_windows.push_back(raw);
        return raw;
    }

    void destroyWindow(void* platformWindow) noexcept override
    {
        auto* win = static_cast<X11Window*>(platformWindow);
        if (!win)
            return;

        if (win->cursorLocked)
            applyCursorLock(win, false);

        if (win->xic)
        {
            XDestroyIC(win->xic);
            win->xic = nullptr;
        }

        if (m_display && win->window != kX11None)
        {
            XDestroyWindow(m_display, win->window);
            XFlush(m_display);
            win->window = kX11None;
        }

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
        drainEventQueue();
    }

    void waitEvents(const EventSink& sink, uint32_t timeoutMs) override
    {
        if (!m_display)
            return;

        SinkScope scope(m_activeSink, &sink);

        if (XPending(m_display) == 0)
        {
            struct pollfd fd{};
            fd.fd = ConnectionNumber(m_display);
            fd.events = POLLIN;

            const int waitTime = (timeoutMs == std::numeric_limits<uint32_t>::max())
                ? -1
                : static_cast<int>(std::min<uint32_t>(timeoutMs, static_cast<uint32_t>(std::numeric_limits<int>::max())));

            int ret = 0;
            do
            {
                ret = ::poll(&fd, 1, waitTime);
            } while (ret < 0 && errno == EINTR);
        }

        drainEventQueue();
    }

    void showWindow(void* platformWindow, bool visible) override
    {
        auto* win = static_cast<X11Window*>(platformWindow);
        if (!win || !m_display || win->window == kX11None)
            return;

        if (visible)
            XMapWindow(m_display, win->window);
        else
            XUnmapWindow(m_display, win->window);
        XFlush(m_display);
    }

    void setTitle(void* platformWindow, std::string_view titleUtf8) override
    {
        auto* win = static_cast<X11Window*>(platformWindow);
        if (!win || !m_display || win->window == kX11None)
            return;

        applyTitle(win->window, titleUtf8);
        XFlush(m_display);
    }

    void setSize(void* platformWindow, uint32_t width, uint32_t height) override
    {
        auto* win = static_cast<X11Window*>(platformWindow);
        if (!win || !m_display || win->window == kX11None || win->mode == WindowMode::BorderlessFullscreen)
            return;

        win->width = std::max<uint32_t>(1, width);
        win->height = std::max<uint32_t>(1, height);
        if (!win->resizable)
            applySizeHints(win);

        XResizeWindow(m_display, win->window, win->width, win->height);
        XFlush(m_display);
    }

    void setMode(void* platformWindow, WindowMode mode) override
    {
        auto* win = static_cast<X11Window*>(platformWindow);
        if (!win || !m_display || win->window == kX11None || win->mode == mode)
            return;

        XEvent ev{};
        ev.xclient.type = ClientMessage;
        ev.xclient.window = win->window;
        ev.xclient.message_type = m_netWmState;
        ev.xclient.format = 32;
        ev.xclient.data.l[0] = (mode == WindowMode::BorderlessFullscreen) ? kNetWmStateAdd : kNetWmStateRemove;
        ev.xclient.data.l[1] = static_cast<long>(m_netWmStateFullscreen);
        ev.xclient.data.l[2] = 0;
        ev.xclient.data.l[3] = 1; // Normal application source indication

        XSendEvent(
            m_display,
            m_root,
            kX11False,
            SubstructureRedirectMask | SubstructureNotifyMask,
            &ev);
        XFlush(m_display);
        win->mode = mode;
    }

    void setCursorVisible(void* platformWindow, bool visible) override
    {
        auto* win = static_cast<X11Window*>(platformWindow);
        if (!win || !m_display || win->window == kX11None || win->cursorVisible == visible)
            return;

        win->cursorVisible = visible;
        if (visible)
            XUndefineCursor(m_display, win->window);
        else if (m_hiddenCursor != kX11None)
            XDefineCursor(m_display, win->window, m_hiddenCursor);

        XFlush(m_display);
    }

    void setCursorLocked(void* platformWindow, bool locked) override
    {
        auto* win = static_cast<X11Window*>(platformWindow);
        if (win)
            applyCursorLock(win, locked);
    }

    WindowExtent getClientExtent(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const X11Window*>(platformWindow);
        if (!win)
            return {};

        return { win->width, win->height };
    }

    float getDpiScale(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const X11Window*>(platformWindow);
        return win ? win->dpiScale : 1.0f;
    }

    NativeWindowHandle getNativeHandle(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const X11Window*>(platformWindow);
        if (!win || !m_display || win->window == kX11None)
            return {};

        NativeWindowHandle native{};
        native.platform = NativePlatform::X11;
        native.window = nullptr;
        native.display = m_display;
        native.id = static_cast<uint64_t>(win->window);
        return native;
    }

    bool isMinimized(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const X11Window*>(platformWindow);
        return win ? win->minimized : false;
    }

    bool isFocused(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const X11Window*>(platformWindow);
        return win ? win->focused : false;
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
            }
        }
    }

    X11Window* findWindow(::Window xwin) const noexcept
    {
        for (X11Window* win : m_windows)
        {
            if (win && win->window == xwin)
                return win;
        }
        return nullptr;
    }

    float queryDisplayDpiScale() const noexcept
    {
        if (!m_display)
            return 1.0f;

        // Prefer Xft.dpi from Xresources (set by GNOME, KDE, XFCE, etc.).
        if (char* resourceString = XResourceManagerString(m_display))
        {
            XrmInitialize();
            if (XrmDatabase db = XrmGetStringDatabase(resourceString))
            {
                char* type = nullptr;
                XrmValue value{};
                if (XrmGetResource(db, "Xft.dpi", "Xft.Dpi", &type, &value) && value.addr)
                {
                    const float dpi = std::strtof(value.addr, nullptr);
                    XrmDestroyDatabase(db);
                    if (dpi >= 48.0f && dpi <= 480.0f)
                        return dpi / kDefaultDpi;
                }
                else
                {
                    XrmDestroyDatabase(db);
                }
            }
        }

        const int pxWidth = DisplayWidth(m_display, m_screen);
        const int mmWidth = DisplayWidthMM(m_display, m_screen);
        if (pxWidth > 0 && mmWidth > 0)
        {
            const float dpi = (static_cast<float>(pxWidth) * 25.4f) / static_cast<float>(mmWidth);
            if (dpi >= 48.0f && dpi <= 480.0f)
                return dpi / kDefaultDpi;
        }

        return 1.0f;
    }

    void applyTitle(::Window xwin, std::string_view titleUtf8) noexcept
    {
        const std::string title(titleUtf8);
        XStoreName(m_display, xwin, title.c_str());
        XChangeProperty(
            m_display,
            xwin,
            m_netWmName,
            m_utf8String,
            8,
            PropModeReplace,
            reinterpret_cast<const unsigned char*>(title.data()),
            static_cast<int>(title.size()));
    }

    void applySizeHints(X11Window* win) noexcept
    {
        XSizeHints* hints = XAllocSizeHints();
        if (!hints)
            return;

        if (!win->resizable)
        {
            hints->flags = PMinSize | PMaxSize;
            hints->min_width = static_cast<int>(win->width);
            hints->min_height = static_cast<int>(win->height);
            hints->max_width = static_cast<int>(win->width);
            hints->max_height = static_cast<int>(win->height);
        }
        else if (win->minWidth > 0 || win->minHeight > 0)
        {
            hints->flags = PMinSize;
            hints->min_width = static_cast<int>(win->minWidth);
            hints->min_height = static_cast<int>(win->minHeight);
        }

        XSetWMNormalHints(m_display, win->window, hints);
        XFree(hints);
    }

    void applyCursorLock(X11Window* win, bool locked) noexcept
    {
        if (!m_display || win->window == kX11None)
            return;

        win->cursorLocked = locked;
        if (locked)
        {
            const Cursor cursor = (!win->cursorVisible && m_hiddenCursor != kX11None)
                ? m_hiddenCursor
                : kX11None;
            XGrabPointer(
                m_display,
                win->window,
                kX11True,
                ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
                GrabModeAsync,
                GrabModeAsync,
                win->window,
                cursor,
                CurrentTime);

            const int centerX = static_cast<int>(win->width / 2);
            const int centerY = static_cast<int>(win->height / 2);
            win->lastPointerX = centerX;
            win->lastPointerY = centerY;
            win->hasLastPointer = true;
            win->ignoreNextWarp = true;
            XWarpPointer(m_display, kX11None, win->window, 0, 0, 0, 0, centerX, centerY);
        }
        else
        {
            XUngrabPointer(m_display, CurrentTime);
            win->hasLastPointer = false;
            win->ignoreNextWarp = false;
        }
        XFlush(m_display);
    }

    bool queryWindowMinimized(X11Window* win) const noexcept
    {
        Atom actualType = kX11None;
        int actualFormat = 0;
        unsigned long itemCount = 0;
        unsigned long bytesAfter = 0;
        unsigned char* prop = nullptr;

        const int result = XGetWindowProperty(
            m_display,
            win->window,
            m_wmState,
            0,
            2,
            kX11False,
            m_wmState,
            &actualType,
            &actualFormat,
            &itemCount,
            &bytesAfter,
            &prop);

        bool iconic = false;
        if (result == kX11Success && prop && actualFormat == 32 && itemCount >= 1)
        {
            const auto* state = reinterpret_cast<const long*>(prop);
            iconic = (state[0] == IconicState);
        }

        if (prop)
            XFree(prop);

        return iconic;
    }

    void drainEventQueue() noexcept
    {
        while (m_display && XPending(m_display) > 0)
        {
            XEvent xev{};
            XNextEvent(m_display, &xev);

            if (XFilterEvent(&xev, kX11None))
                continue;

            handleEvent(xev);
        }
    }

    void handleEvent(XEvent& xev) noexcept
    {
        X11Window* win = findWindow(xev.xany.window);
        if (!win)
            return;

        WindowEvent event{};
        event.window = win->handle;

        switch (xev.type)
        {
        case ClientMessage:
            if (static_cast<Atom>(xev.xclient.data.l[0]) == m_wmDeleteWindow)
            {
                event.type = EventType::CloseRequested;
                emit(event);
            }
            break;

        case DestroyNotify:
            win->window = kX11None;
            event.type = EventType::Destroyed;
            emit(event);
            break;

        case Expose:
            if (xev.xexpose.count == 0 && win->window != kX11None)
            {
                GC gc = DefaultGC(m_display, m_screen);
                XSetForeground(m_display, gc, kBackgroundPixel);
                XFillRectangle(m_display, win->window, gc, 0, 0, win->width, win->height);
            }
            break;

        case FocusIn:
            if (!win->focused)
            {
                win->focused = true;
                event.type = EventType::Focused;
                emit(event);
            }
            break;

        case FocusOut:
            if (win->focused)
            {
                win->focused = false;
                if (win->cursorLocked)
                    applyCursorLock(win, false);
                event.type = EventType::FocusLost;
                emit(event);
            }
            break;

        case ConfigureNotify:
        {
            const int32_t newX = xev.xconfigure.x;
            const int32_t newY = xev.xconfigure.y;
            const uint32_t newW = static_cast<uint32_t>(std::max(0, xev.xconfigure.width));
            const uint32_t newH = static_cast<uint32_t>(std::max(0, xev.xconfigure.height));

            if (newX != win->posX || newY != win->posY)
            {
                win->posX = newX;
                win->posY = newY;
                event.type = EventType::Moved;
                event.data.move.x = newX;
                event.data.move.y = newY;
                emit(event);
            }

            if (newW != win->width || newH != win->height)
            {
                win->width = newW;
                win->height = newH;

                WindowEvent resizeEvent{};
                resizeEvent.window = win->handle;
                resizeEvent.type = EventType::Resized;
                resizeEvent.data.resize.width = newW;
                resizeEvent.data.resize.height = newH;
                emit(resizeEvent);
            }
            break;
        }

        case PropertyNotify:
            if (xev.xproperty.atom == m_wmState)
            {
                const bool iconic = queryWindowMinimized(win);
                if (iconic != win->minimized)
                {
                    win->minimized = iconic;
                    event.type = iconic ? EventType::Minimized : EventType::Restored;
                    emit(event);
                }
            }
            break;

        case KeyPress:
        {
            KeySym sym = XLookupKeysym(&xev.xkey, 0);
            event.type = EventType::KeyDown;
            event.data.key.code = translateKeySym(sym);
            event.data.key.scanCode = xev.xkey.keycode;
            event.data.key.repeat = (m_lastAutoRepeatKey == xev.xkey.keycode);
            m_lastAutoRepeatKey = 0;
            emit(event);

            // Emit UTF-8 decoded CharInput events.
            char textBuf[64]{};
            int len = 0;
            if (win->xic)
            {
                int status = 0;
                KeySym ignoredSym = kX11None;
                len = Xutf8LookupString(win->xic, &xev.xkey, textBuf, static_cast<int>(sizeof(textBuf) - 1), &ignoredSym, &status);
                if (status != XLookupChars && status != XLookupBoth)
                    len = 0;
            }
            else
            {
                KeySym ignoredSym = kX11None;
                len = XLookupString(&xev.xkey, textBuf, static_cast<int>(sizeof(textBuf) - 1), &ignoredSym, nullptr);
            }

            size_t idx = 0;
            const size_t total = static_cast<size_t>(std::max(0, len));
            while (idx < total)
            {
                const uint32_t cp = decodeUtf8Codepoint(textBuf, total, idx);
                if (cp != 0)
                {
                    WindowEvent charEvent{};
                    charEvent.window = win->handle;
                    charEvent.type = EventType::CharInput;
                    charEvent.data.text.codepoint = static_cast<char32_t>(cp);
                    emit(charEvent);
                }
            }
            break;
        }

        case KeyRelease:
        {
            // Detect X11 key auto-repeat (synthetic KeyRelease immediately paired with KeyPress).
            if (XEventsQueued(m_display, QueuedAfterReading) > 0)
            {
                XEvent next{};
                XPeekEvent(m_display, &next);
                if (next.type == KeyPress &&
                    next.xkey.time == xev.xkey.time &&
                    next.xkey.keycode == xev.xkey.keycode)
                {
                    m_lastAutoRepeatKey = xev.xkey.keycode;
                    break;
                }
            }

            const KeySym sym = XLookupKeysym(&xev.xkey, 0);
            event.type = EventType::KeyUp;
            event.data.key.code = translateKeySym(sym);
            event.data.key.scanCode = xev.xkey.keycode;
            event.data.key.repeat = false;
            emit(event);
            break;
        }

        case MotionNotify:
        {
            const int x = xev.xmotion.x;
            const int y = xev.xmotion.y;

            if (win->cursorLocked)
            {
                const int centerX = static_cast<int>(win->width / 2);
                const int centerY = static_cast<int>(win->height / 2);
                if (win->ignoreNextWarp && x == centerX && y == centerY)
                {
                    win->ignoreNextWarp = false;
                    win->lastPointerX = x;
                    win->lastPointerY = y;
                    break;
                }

                const int dx = x - centerX;
                const int dy = y - centerY;
                if (dx != 0 || dy != 0)
                {
                    WindowEvent rawEvent{};
                    rawEvent.window = win->handle;
                    rawEvent.type = EventType::RawMouseDelta;
                    rawEvent.data.rawMouse.dx = static_cast<float>(dx);
                    rawEvent.data.rawMouse.dy = static_cast<float>(dy);
                    emit(rawEvent);

                    win->ignoreNextWarp = true;
                    XWarpPointer(m_display, kX11None, win->window, 0, 0, 0, 0, centerX, centerY);
                    XFlush(m_display);
                }
            }
            else if (win->hasLastPointer)
            {
                const int dx = x - win->lastPointerX;
                const int dy = y - win->lastPointerY;
                if (dx != 0 || dy != 0)
                {
                    WindowEvent rawEvent{};
                    rawEvent.window = win->handle;
                    rawEvent.type = EventType::RawMouseDelta;
                    rawEvent.data.rawMouse.dx = static_cast<float>(dx);
                    rawEvent.data.rawMouse.dy = static_cast<float>(dy);
                    emit(rawEvent);
                }
            }

            win->lastPointerX = x;
            win->lastPointerY = y;
            win->hasLastPointer = true;

            event.type = EventType::MouseMove;
            event.data.mouse.x = static_cast<float>(x);
            event.data.mouse.y = static_cast<float>(y);
            event.data.mouse.button = MouseButton::Unknown;
            emit(event);
            break;
        }

        case ButtonPress:
        case ButtonRelease:
        {
            const bool pressed = (xev.type == ButtonPress);
            const unsigned int btn = xev.xbutton.button;

            if (btn >= 4 && btn <= 7)
            {
                if (pressed)
                {
                    event.type = EventType::MouseWheel;
                    event.data.wheel.deltaX = (btn == 6) ? -1.0f : (btn == 7 ? 1.0f : 0.0f);
                    event.data.wheel.deltaY = (btn == 4) ? 1.0f : (btn == 5 ? -1.0f : 0.0f);
                    emit(event);
                }
                break;
            }

            MouseButton mapped = MouseButton::Unknown;
            switch (btn)
            {
            case Button1: mapped = MouseButton::Left; break;
            case Button2: mapped = MouseButton::Middle; break;
            case Button3: mapped = MouseButton::Right; break;
            case 8:       mapped = MouseButton::X1; break;
            case 9:       mapped = MouseButton::X2; break;
            default:      break;
            }

            if (mapped != MouseButton::Unknown)
            {
                event.type = pressed ? EventType::MouseButtonDown : EventType::MouseButtonUp;
                event.data.mouse.x = static_cast<float>(xev.xbutton.x);
                event.data.mouse.y = static_cast<float>(xev.xbutton.y);
                event.data.mouse.button = mapped;
                emit(event);
            }
            break;
        }

        default:
            break;
        }
    }

    Display* m_display = nullptr;
    XIM m_xim = nullptr;
    int m_screen = 0;
    ::Window m_root = kX11None;
    Cursor m_hiddenCursor = kX11None;
    float m_dpiScale = 1.0f;

    Atom m_wmDeleteWindow = kX11None;
    Atom m_wmState = kX11None;
    Atom m_netWmState = kX11None;
    Atom m_netWmStateFullscreen = kX11None;
    Atom m_netWmStateAbove = kX11None;
    Atom m_netWmStateMaxVert = kX11None;
    Atom m_netWmStateMaxHorz = kX11None;
    Atom m_netWmName = kX11None;
    Atom m_utf8String = kX11None;
    Atom m_motifWmHints = kX11None;
    Atom m_gtkThemeVariant = kX11None;

    std::vector<X11Window*> m_windows;
    const EventSink* m_activeSink = nullptr;
    unsigned int m_lastAutoRepeatKey = 0;
    bool m_initialized = false;
};

} // namespace

#if defined(GUI_HAS_WAYLAND)
std::unique_ptr<IPlatformBackend> createWaylandBackend();

std::unique_ptr<IPlatformBackend> createPlatformBackend()
{
    if (const char* wl = std::getenv("WAYLAND_DISPLAY"); wl && wl[0] != '\0')
        return createWaylandBackend();
    return std::make_unique<X11Backend>();
}
#else
std::unique_ptr<IPlatformBackend> createPlatformBackend()
{
    return std::make_unique<X11Backend>();
}
#endif

} // namespace gui

#endif // defined(__linux__) && !defined(__ANDROID__)
