#if defined(__APPLE__)

#include <TargetConditionals.h>

#if TARGET_OS_OSX

#include "../core/platform_backend.hpp"

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <QuartzCore/CAMetalLayer.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <string_view>

namespace gui
{
namespace
{

// macOS virtual key codes (matches Carbon Events.h without requiring Carbon.framework).
constexpr unsigned short kMacVK_A            = 0x00;
constexpr unsigned short kMacVK_S            = 0x01;
constexpr unsigned short kMacVK_D            = 0x02;
constexpr unsigned short kMacVK_F            = 0x03;
constexpr unsigned short kMacVK_H            = 0x04;
constexpr unsigned short kMacVK_G            = 0x05;
constexpr unsigned short kMacVK_Z            = 0x06;
constexpr unsigned short kMacVK_X            = 0x07;
constexpr unsigned short kMacVK_C            = 0x08;
constexpr unsigned short kMacVK_V            = 0x09;
constexpr unsigned short kMacVK_B            = 0x0B;
constexpr unsigned short kMacVK_Q            = 0x0C;
constexpr unsigned short kMacVK_W            = 0x0D;
constexpr unsigned short kMacVK_E            = 0x0E;
constexpr unsigned short kMacVK_R            = 0x0F;
constexpr unsigned short kMacVK_Y            = 0x10;
constexpr unsigned short kMacVK_T            = 0x11;
constexpr unsigned short kMacVK_1            = 0x12;
constexpr unsigned short kMacVK_2            = 0x13;
constexpr unsigned short kMacVK_3            = 0x14;
constexpr unsigned short kMacVK_4            = 0x15;
constexpr unsigned short kMacVK_6            = 0x16;
constexpr unsigned short kMacVK_5            = 0x17;
constexpr unsigned short kMacVK_9            = 0x19;
constexpr unsigned short kMacVK_7            = 0x1A;
constexpr unsigned short kMacVK_8            = 0x1C;
constexpr unsigned short kMacVK_0            = 0x1D;
constexpr unsigned short kMacVK_O            = 0x1F;
constexpr unsigned short kMacVK_U            = 0x20;
constexpr unsigned short kMacVK_I            = 0x22;
constexpr unsigned short kMacVK_P            = 0x23;
constexpr unsigned short kMacVK_Return       = 0x24;
constexpr unsigned short kMacVK_L            = 0x25;
constexpr unsigned short kMacVK_J            = 0x26;
constexpr unsigned short kMacVK_K            = 0x28;
constexpr unsigned short kMacVK_N            = 0x2D;
constexpr unsigned short kMacVK_M            = 0x2E;
constexpr unsigned short kMacVK_Tab          = 0x30;
constexpr unsigned short kMacVK_Space        = 0x31;
constexpr unsigned short kMacVK_Backspace    = 0x33;
constexpr unsigned short kMacVK_Escape       = 0x35;
constexpr unsigned short kMacVK_RightCommand = 0x36;
constexpr unsigned short kMacVK_Command      = 0x37;
constexpr unsigned short kMacVK_Shift        = 0x38;
constexpr unsigned short kMacVK_CapsLock     = 0x39;
constexpr unsigned short kMacVK_Option       = 0x3A;
constexpr unsigned short kMacVK_Control      = 0x3B;
constexpr unsigned short kMacVK_RightShift   = 0x3C;
constexpr unsigned short kMacVK_RightOption  = 0x3D;
constexpr unsigned short kMacVK_RightControl = 0x3E;
constexpr unsigned short kMacVK_F5           = 0x60;
constexpr unsigned short kMacVK_F6           = 0x61;
constexpr unsigned short kMacVK_F7           = 0x62;
constexpr unsigned short kMacVK_F3           = 0x63;
constexpr unsigned short kMacVK_F8           = 0x64;
constexpr unsigned short kMacVK_F9           = 0x65;
constexpr unsigned short kMacVK_F11          = 0x67;
constexpr unsigned short kMacVK_F10          = 0x6D;
constexpr unsigned short kMacVK_F12          = 0x6F;
constexpr unsigned short kMacVK_Help         = 0x72;
constexpr unsigned short kMacVK_Home         = 0x73;
constexpr unsigned short kMacVK_PageUp       = 0x74;
constexpr unsigned short kMacVK_ForwardDel   = 0x75;
constexpr unsigned short kMacVK_F4           = 0x76;
constexpr unsigned short kMacVK_End          = 0x77;
constexpr unsigned short kMacVK_F2           = 0x78;
constexpr unsigned short kMacVK_PageDown     = 0x79;
constexpr unsigned short kMacVK_F1           = 0x7A;
constexpr unsigned short kMacVK_LeftArrow    = 0x7B;
constexpr unsigned short kMacVK_RightArrow   = 0x7C;
constexpr unsigned short kMacVK_DownArrow    = 0x7D;
constexpr unsigned short kMacVK_UpArrow      = 0x7E;

KeyCode translateMacKeyCode(unsigned short keyCode) noexcept
{
    switch (keyCode)
    {
    case kMacVK_A:            return KeyCode::A;
    case kMacVK_B:            return KeyCode::B;
    case kMacVK_C:            return KeyCode::C;
    case kMacVK_D:            return KeyCode::D;
    case kMacVK_E:            return KeyCode::E;
    case kMacVK_F:            return KeyCode::F;
    case kMacVK_G:            return KeyCode::G;
    case kMacVK_H:            return KeyCode::H;
    case kMacVK_I:            return KeyCode::I;
    case kMacVK_J:            return KeyCode::J;
    case kMacVK_K:            return KeyCode::K;
    case kMacVK_L:            return KeyCode::L;
    case kMacVK_M:            return KeyCode::M;
    case kMacVK_N:            return KeyCode::N;
    case kMacVK_O:            return KeyCode::O;
    case kMacVK_P:            return KeyCode::P;
    case kMacVK_Q:            return KeyCode::Q;
    case kMacVK_R:            return KeyCode::R;
    case kMacVK_S:            return KeyCode::S;
    case kMacVK_T:            return KeyCode::T;
    case kMacVK_U:            return KeyCode::U;
    case kMacVK_V:            return KeyCode::V;
    case kMacVK_W:            return KeyCode::W;
    case kMacVK_X:            return KeyCode::X;
    case kMacVK_Y:            return KeyCode::Y;
    case kMacVK_Z:            return KeyCode::Z;
    case kMacVK_0:            return KeyCode::Digit0;
    case kMacVK_1:            return KeyCode::Digit1;
    case kMacVK_2:            return KeyCode::Digit2;
    case kMacVK_3:            return KeyCode::Digit3;
    case kMacVK_4:            return KeyCode::Digit4;
    case kMacVK_5:            return KeyCode::Digit5;
    case kMacVK_6:            return KeyCode::Digit6;
    case kMacVK_7:            return KeyCode::Digit7;
    case kMacVK_8:            return KeyCode::Digit8;
    case kMacVK_9:            return KeyCode::Digit9;
    case kMacVK_Escape:       return KeyCode::Escape;
    case kMacVK_Return:       return KeyCode::Enter;
    case kMacVK_Tab:          return KeyCode::Tab;
    case kMacVK_Backspace:    return KeyCode::Backspace;
    case kMacVK_Space:        return KeyCode::Space;
    case kMacVK_Help:         return KeyCode::Insert;
    case kMacVK_ForwardDel:   return KeyCode::Delete;
    case kMacVK_Home:         return KeyCode::Home;
    case kMacVK_End:          return KeyCode::End;
    case kMacVK_PageUp:       return KeyCode::PageUp;
    case kMacVK_PageDown:     return KeyCode::PageDown;
    case kMacVK_LeftArrow:    return KeyCode::Left;
    case kMacVK_RightArrow:   return KeyCode::Right;
    case kMacVK_UpArrow:      return KeyCode::Up;
    case kMacVK_DownArrow:    return KeyCode::Down;
    case kMacVK_Shift:        return KeyCode::LeftShift;
    case kMacVK_RightShift:   return KeyCode::RightShift;
    case kMacVK_Control:      return KeyCode::LeftControl;
    case kMacVK_RightControl: return KeyCode::RightControl;
    case kMacVK_Option:       return KeyCode::LeftAlt;
    case kMacVK_RightOption:  return KeyCode::RightAlt;
    case kMacVK_Command:      return KeyCode::LeftSuper;
    case kMacVK_RightCommand: return KeyCode::RightSuper;
    case kMacVK_CapsLock:     return KeyCode::CapsLock;
    case kMacVK_F1:           return KeyCode::F1;
    case kMacVK_F2:           return KeyCode::F2;
    case kMacVK_F3:           return KeyCode::F3;
    case kMacVK_F4:           return KeyCode::F4;
    case kMacVK_F5:           return KeyCode::F5;
    case kMacVK_F6:           return KeyCode::F6;
    case kMacVK_F7:           return KeyCode::F7;
    case kMacVK_F8:           return KeyCode::F8;
    case kMacVK_F9:           return KeyCode::F9;
    case kMacVK_F10:          return KeyCode::F10;
    case kMacVK_F11:          return KeyCode::F11;
    case kMacVK_F12:          return KeyCode::F12;
    default:                  return KeyCode::Unknown;
    }
}

NSWindowStyleMask buildStyleMask(WindowStyle flags) noexcept
{
    NSWindowStyleMask mask = 0;
    if (hasFlag(flags, WindowStyle::Decorated))
    {
        mask |= NSWindowStyleMaskTitled |
                NSWindowStyleMaskClosable |
                NSWindowStyleMaskMiniaturizable;
        if (hasFlag(flags, WindowStyle::Resizable))
            mask |= NSWindowStyleMaskResizable;
    }
    else
    {
        mask |= NSWindowStyleMaskBorderless;
    }
    return mask;
}

class CocoaBackend;

struct CocoaWindow
{
    CocoaBackend* backend = nullptr;
    WindowHandle handle{};
    NSWindow* nsWindow = nil;
    id<NSWindowDelegate> delegate = nil;
    NSView* contentView = nil;
    GraphicsApi graphicsApi = kDefaultGraphicsApi;
    WindowMode mode = WindowMode::Windowed;

    float dpiScale = 1.0f;
    bool cursorLocked = false;
    bool closingFromBackend = false;
    NSEventModifierFlags lastModifiers = 0;

    // Saved state when toggling borderless fullscreen
    NSWindowStyleMask savedStyleMask = 0;
    NSRect savedFrame{};
    bool hasSavedState = false;
};

} // namespace
} // namespace gui

@interface GuiWindowDelegate : NSObject <NSWindowDelegate>
@property (nonatomic, assign) gui::CocoaWindow* guiWindow;
@end

@interface GuiContentView : NSView
@property (nonatomic, assign) gui::CocoaWindow* guiWindow;
@end

namespace gui
{
namespace
{

class CocoaBackend final : public IPlatformBackend
{
public:
    CocoaBackend() = default;
    ~CocoaBackend() override { shutdown(); }

    bool initialize() override
    {
        if (m_initialized)
            return true;

        @autoreleasepool
        {
            [NSApplication sharedApplication];
            [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
            setupApplicationMenu();
            [NSApp finishLaunching];
        }

        m_initialized = true;
        return true;
    }

    void shutdown() noexcept override
    {
        if (!m_initialized)
            return;

        @autoreleasepool
        {
            CGAssociateMouseAndMouseCursorPosition(true);
            setGlobalCursorVisible(true);
        }

        m_initialized = false;
    }

    void* createWindow(const WindowDesc& desc, WindowHandle handle) override
    {
        if (!m_initialized)
            return nullptr;

        @autoreleasepool
        {
            auto win = std::make_unique<CocoaWindow>();
            win->backend = this;
            win->handle = handle;
            win->graphicsApi = desc.graphicsApi;
            win->mode = WindowMode::Windowed;

            const NSWindowStyleMask styleMask = buildStyleMask(desc.style);
            const NSRect contentRect = NSMakeRect(
                0.0, 0.0,
                static_cast<CGFloat>(std::max<uint32_t>(1, desc.width)),
                static_cast<CGFloat>(std::max<uint32_t>(1, desc.height)));

            NSWindow* nsWindow = [[NSWindow alloc]
                initWithContentRect:contentRect
                          styleMask:styleMask
                            backing:NSBackingStoreBuffered
                              defer:NO];
            if (!nsWindow)
                return nullptr;

            nsWindow.releasedWhenClosed = NO;
            nsWindow.title = [[NSString alloc]
                initWithBytes:desc.title.data()
                       length:desc.title.size()
                     encoding:NSUTF8StringEncoding];
            nsWindow.acceptsMouseMovedEvents = YES;
            nsWindow.backgroundColor = [NSColor colorWithSRGBRed:24.0 / 255.0
                                                           green:24.0 / 255.0
                                                            blue:28.0 / 255.0
                                                           alpha:1.0];

            if (desc.minWidth > 0 || desc.minHeight > 0)
            {
                nsWindow.contentMinSize = NSMakeSize(
                    static_cast<CGFloat>(desc.minWidth),
                    static_cast<CGFloat>(desc.minHeight));
            }

            if (hasFlag(desc.style, WindowStyle::AlwaysOnTop))
                nsWindow.level = NSFloatingWindowLevel;

            if (hasFlag(desc.style, WindowStyle::DarkTitleBar))
            {
                nsWindow.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
            }

            GuiContentView* contentView = [[GuiContentView alloc] initWithFrame:contentRect];
            contentView.guiWindow = win.get();
            contentView.wantsLayer = YES;
            if (contentView.layer)
                contentView.layer.contentsScale = nsWindow.backingScaleFactor;
            nsWindow.contentView = contentView;
            [nsWindow makeFirstResponder:contentView];

            GuiWindowDelegate* delegate = [[GuiWindowDelegate alloc] init];
            delegate.guiWindow = win.get();
            nsWindow.delegate = delegate;

            win->nsWindow = nsWindow;
            win->contentView = contentView;
            win->delegate = delegate;
            win->dpiScale = static_cast<float>(nsWindow.backingScaleFactor);

            if (desc.hasPosition)
            {
                NSScreen* primary = [NSScreen screens].firstObject;
                const CGFloat screenHeight = primary ? primary.frame.size.height : 0.0;
                const CGFloat flippedY = screenHeight - static_cast<CGFloat>(desc.position.y) - nsWindow.frame.size.height;
                [nsWindow setFrameOrigin:NSMakePoint(static_cast<CGFloat>(desc.position.x), flippedY)];
            }
            else
            {
                [nsWindow center];
            }

            if (desc.mode == WindowMode::BorderlessFullscreen)
                setMode(win.get(), WindowMode::BorderlessFullscreen);

            if (!hasFlag(desc.style, WindowStyle::StartHidden))
            {
                if (desc.mode != WindowMode::BorderlessFullscreen)
                {
                    if (hasFlag(desc.style, WindowStyle::StartMaximized))
                        [nsWindow zoom:nil];
                    else if (hasFlag(desc.style, WindowStyle::StartMinimized))
                        [nsWindow miniaturize:nil];
                }

                [nsWindow makeKeyAndOrderFront:nil];
                activateApplication();
            }

            return win.release();
        }
    }

    void destroyWindow(void* platformWindow) noexcept override
    {
        auto* win = static_cast<CocoaWindow*>(platformWindow);
        if (!win)
            return;

        @autoreleasepool
        {
            if (win->cursorLocked)
                applyCursorLock(win, false);

            win->closingFromBackend = true;

            if (win->contentView)
            {
                auto* view = static_cast<GuiContentView*>(win->contentView);
                view.guiWindow = nullptr;
            }

            if (win->delegate)
            {
                auto* del = static_cast<GuiWindowDelegate*>(win->delegate);
                del.guiWindow = nullptr;
            }

            if (win->nsWindow)
            {
                win->nsWindow.delegate = nil;
                [win->nsWindow orderOut:nil];
                [win->nsWindow close];
                win->nsWindow = nil;
            }

            win->contentView = nil;
            win->delegate = nil;
        }

        delete win;
    }

    void pollEvents(const EventSink& sink) override
    {
        SinkScope scope(m_activeSink, &sink);

        @autoreleasepool
        {
            drainEvents();
        }
    }

    void waitEvents(const EventSink& sink, uint32_t timeoutMs) override
    {
        SinkScope scope(m_activeSink, &sink);

        @autoreleasepool
        {
            NSDate* until = (timeoutMs == std::numeric_limits<uint32_t>::max())
                ? [NSDate distantFuture]
                : [NSDate dateWithTimeIntervalSinceNow:static_cast<NSTimeInterval>(timeoutMs) / 1000.0];

            NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                                untilDate:until
                                                   inMode:NSDefaultRunLoopMode
                                                  dequeue:YES];
            if (event)
            {
                [NSApp sendEvent:event];
                drainEvents();
            }
        }
    }

    void showWindow(void* platformWindow, bool visible) override
    {
        auto* win = static_cast<CocoaWindow*>(platformWindow);
        if (!win || !win->nsWindow)
            return;

        @autoreleasepool
        {
            if (visible)
            {
                [win->nsWindow makeKeyAndOrderFront:nil];
                activateApplication();
            }
            else
            {
                [win->nsWindow orderOut:nil];
            }
        }
    }

    void setTitle(void* platformWindow, std::string_view titleUtf8) override
    {
        auto* win = static_cast<CocoaWindow*>(platformWindow);
        if (!win || !win->nsWindow)
            return;

        @autoreleasepool
        {
            win->nsWindow.title = [[NSString alloc]
                initWithBytes:titleUtf8.data()
                       length:titleUtf8.size()
                     encoding:NSUTF8StringEncoding];
        }
    }

    void setSize(void* platformWindow, uint32_t width, uint32_t height) override
    {
        auto* win = static_cast<CocoaWindow*>(platformWindow);
        if (!win || !win->nsWindow || win->mode == WindowMode::BorderlessFullscreen)
            return;

        @autoreleasepool
        {
            [win->nsWindow setContentSize:NSMakeSize(
                static_cast<CGFloat>(std::max<uint32_t>(1, width)),
                static_cast<CGFloat>(std::max<uint32_t>(1, height)))];
        }
    }

    void setMode(void* platformWindow, WindowMode mode) override
    {
        auto* win = static_cast<CocoaWindow*>(platformWindow);
        if (!win || !win->nsWindow || win->mode == mode)
            return;

        @autoreleasepool
        {
            NSWindow* nsWindow = win->nsWindow;
            if (mode == WindowMode::BorderlessFullscreen)
            {
                win->savedStyleMask = nsWindow.styleMask;
                win->savedFrame = nsWindow.frame;
                win->hasSavedState = true;

                NSScreen* screen = nsWindow.screen ?: [NSScreen mainScreen];
                nsWindow.styleMask = NSWindowStyleMaskBorderless;
                if (screen)
                    [nsWindow setFrame:screen.frame display:YES];
                [nsWindow makeKeyAndOrderFront:nil];
                win->mode = WindowMode::BorderlessFullscreen;
            }
            else
            {
                const NSWindowStyleMask restoreMask = win->hasSavedState
                    ? win->savedStyleMask
                    : buildStyleMask(WindowStyle::Default);
                nsWindow.styleMask = restoreMask;
                if (win->hasSavedState)
                    [nsWindow setFrame:win->savedFrame display:YES];
                [nsWindow makeFirstResponder:win->contentView];
                win->mode = WindowMode::Windowed;
            }
        }
    }

    void setCursorVisible(void* /*platformWindow*/, bool visible) override
    {
        @autoreleasepool
        {
            setGlobalCursorVisible(visible);
        }
    }

    void setCursorLocked(void* platformWindow, bool locked) override
    {
        auto* win = static_cast<CocoaWindow*>(platformWindow);
        if (win)
        {
            @autoreleasepool
            {
                applyCursorLock(win, locked);
            }
        }
    }

    WindowExtent getClientExtent(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const CocoaWindow*>(platformWindow);
        if (!win || !win->contentView)
            return {};

        const NSRect backing = [win->contentView convertRectToBacking:win->contentView.bounds];
        return {
            static_cast<uint32_t>(std::max<CGFloat>(0.0, backing.size.width)),
            static_cast<uint32_t>(std::max<CGFloat>(0.0, backing.size.height))
        };
    }

    float getDpiScale(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const CocoaWindow*>(platformWindow);
        return win ? win->dpiScale : 1.0f;
    }

    NativeWindowHandle getNativeHandle(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const CocoaWindow*>(platformWindow);
        if (!win || !win->nsWindow)
            return {};

        NativeWindowHandle native{};
        native.platform = NativePlatform::Cocoa;
        native.window = (__bridge void*)win->nsWindow;
        native.display = (win->contentView && [win->contentView.layer isKindOfClass:[CAMetalLayer class]])
            ? (__bridge void*)win->contentView.layer
            : nullptr;
        native.id = 0;
        return native;
    }

    bool isMinimized(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const CocoaWindow*>(platformWindow);
        return (win && win->nsWindow) ? (win->nsWindow.isMiniaturized != NO) : false;
    }

    bool isFocused(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const CocoaWindow*>(platformWindow);
        return (win && win->nsWindow) ? (win->nsWindow.isKeyWindow != NO) : false;
    }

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

    void applyCursorLock(CocoaWindow* win, bool locked) noexcept
    {
        win->cursorLocked = locked;
        if (locked && win->nsWindow && win->contentView)
        {
            CGAssociateMouseAndMouseCursorPosition(false);

            const NSRect winFrame = win->nsWindow.frame;
            NSScreen* primary = [NSScreen screens].firstObject;
            const CGFloat primaryHeight = primary ? primary.frame.size.height : 0.0;
            const CGPoint center = CGPointMake(
                NSMidX(winFrame),
                primaryHeight - NSMidY(winFrame));
            CGWarpMouseCursorPosition(center);
        }
        else
        {
            CGAssociateMouseAndMouseCursorPosition(true);
        }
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

    static void activateApplication() noexcept
    {
        if (@available(macOS 14.0, *))
            [NSApp activate];
        else
            [NSApp activateIgnoringOtherApps:YES];
    }

    static void setupApplicationMenu() noexcept
    {
        NSMenu* mainMenu = [[NSMenu alloc] init];
        NSMenuItem* appMenuItem = [[NSMenuItem alloc] init];
        [mainMenu addItem:appMenuItem];

        NSMenu* appMenu = [[NSMenu alloc] init];
        NSString* appName = [NSProcessInfo processInfo].processName;
        NSMenuItem* quitItem = [[NSMenuItem alloc]
            initWithTitle:[NSString stringWithFormat:@"Quit %@", appName]
                   action:@selector(terminate:)
            keyEquivalent:@"q"];
        [appMenu addItem:quitItem];
        appMenuItem.submenu = appMenu;
        NSApp.mainMenu = mainMenu;
    }

    void setGlobalCursorVisible(bool visible) noexcept
    {
        if (m_cursorVisible == visible)
            return;

        m_cursorVisible = visible;
        if (visible)
            [NSCursor unhide];
        else
            [NSCursor hide];
    }

    void drainEvents() noexcept
    {
        while (NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                                   untilDate:[NSDate distantPast]
                                                      inMode:NSDefaultRunLoopMode
                                                     dequeue:YES])
        {
            [NSApp sendEvent:event];
        }
        [NSApp updateWindows];
    }

    const EventSink* m_activeSink = nullptr;
    bool m_initialized = false;
    bool m_cursorVisible = true;
};

} // namespace
} // namespace gui

@implementation GuiWindowDelegate

- (BOOL)windowShouldClose:(NSWindow*)sender
{
    (void)sender;
    if (!self.guiWindow || !self.guiWindow->backend)
        return YES;

    gui::WindowEvent event{};
    event.type = gui::EventType::CloseRequested;
    event.window = self.guiWindow->handle;
    self.guiWindow->backend->emit(event);
    return NO; // WindowManager owns destruction (allows unsaved-work interception).
}

- (void)windowWillClose:(NSNotification*)notification
{
    (void)notification;
    if (!self.guiWindow || !self.guiWindow->backend || self.guiWindow->closingFromBackend)
        return;

    gui::WindowEvent event{};
    event.type = gui::EventType::Destroyed;
    event.window = self.guiWindow->handle;
    self.guiWindow->backend->emit(event);
}

- (void)windowDidBecomeKey:(NSNotification*)notification
{
    (void)notification;
    if (!self.guiWindow || !self.guiWindow->backend)
        return;

    gui::WindowEvent event{};
    event.type = gui::EventType::Focused;
    event.window = self.guiWindow->handle;
    self.guiWindow->backend->emit(event);
}

- (void)windowDidResignKey:(NSNotification*)notification
{
    (void)notification;
    if (!self.guiWindow || !self.guiWindow->backend)
        return;

    if (self.guiWindow->cursorLocked)
        self.guiWindow->backend->applyCursorLock(self.guiWindow, false);

    gui::WindowEvent event{};
    event.type = gui::EventType::FocusLost;
    event.window = self.guiWindow->handle;
    self.guiWindow->backend->emit(event);
}

- (void)windowDidMiniaturize:(NSNotification*)notification
{
    (void)notification;
    if (!self.guiWindow || !self.guiWindow->backend)
        return;

    gui::WindowEvent event{};
    event.type = gui::EventType::Minimized;
    event.window = self.guiWindow->handle;
    self.guiWindow->backend->emit(event);
}

- (void)windowDidDeminiaturize:(NSNotification*)notification
{
    (void)notification;
    if (!self.guiWindow || !self.guiWindow->backend)
        return;

    gui::WindowEvent event{};
    event.type = gui::EventType::Restored;
    event.window = self.guiWindow->handle;
    self.guiWindow->backend->emit(event);
}

- (void)windowWillStartLiveResize:(NSNotification*)notification
{
    (void)notification;
    if (!self.guiWindow || !self.guiWindow->backend)
        return;

    gui::WindowEvent event{};
    event.type = gui::EventType::ResizeBegin;
    event.window = self.guiWindow->handle;
    self.guiWindow->backend->emit(event);
}

- (void)windowDidEndLiveResize:(NSNotification*)notification
{
    (void)notification;
    if (!self.guiWindow || !self.guiWindow->backend)
        return;

    gui::WindowEvent event{};
    event.type = gui::EventType::ResizeEnd;
    event.window = self.guiWindow->handle;
    self.guiWindow->backend->emit(event);
}

- (void)windowDidResize:(NSNotification*)notification
{
    (void)notification;
    if (!self.guiWindow || !self.guiWindow->backend)
        return;

    const gui::WindowExtent extent = self.guiWindow->backend->getClientExtent(self.guiWindow);
    gui::WindowEvent event{};
    event.type = gui::EventType::Resized;
    event.window = self.guiWindow->handle;
    event.data.resize.width = extent.width;
    event.data.resize.height = extent.height;
    self.guiWindow->backend->emit(event);
}

- (void)windowDidMove:(NSNotification*)notification
{
    (void)notification;
    if (!self.guiWindow || !self.guiWindow->backend || !self.guiWindow->nsWindow)
        return;

    NSScreen* primary = [NSScreen screens].firstObject;
    const CGFloat primaryHeight = primary ? primary.frame.size.height : 0.0;
    const NSRect frame = self.guiWindow->nsWindow.frame;

    gui::WindowEvent event{};
    event.type = gui::EventType::Moved;
    event.window = self.guiWindow->handle;
    event.data.move.x = static_cast<int32_t>(frame.origin.x);
    event.data.move.y = static_cast<int32_t>(primaryHeight - NSMaxY(frame));
    self.guiWindow->backend->emit(event);
}

- (void)windowDidChangeBackingProperties:(NSNotification*)notification
{
    (void)notification;
    if (!self.guiWindow || !self.guiWindow->backend || !self.guiWindow->nsWindow)
        return;

    const float newScale = static_cast<float>(self.guiWindow->nsWindow.backingScaleFactor);
    self.guiWindow->dpiScale = newScale;
    if (self.guiWindow->contentView && self.guiWindow->contentView.layer)
        self.guiWindow->contentView.layer.contentsScale = newScale;
    const gui::WindowExtent extent = self.guiWindow->backend->getClientExtent(self.guiWindow);

    gui::WindowEvent event{};
    event.type = gui::EventType::DpiChanged;
    event.window = self.guiWindow->handle;
    event.data.dpi.scale = newScale;
    event.data.dpi.width = extent.width;
    event.data.dpi.height = extent.height;
    self.guiWindow->backend->emit(event);
}

@end

@implementation GuiContentView

- (BOOL)acceptsFirstResponder
{
    return YES;
}

- (CALayer*)makeBackingLayer
{
    if (self.guiWindow && self.guiWindow->graphicsApi == gui::GraphicsApi::Metal)
    {
        CAMetalLayer* metalLayer = [CAMetalLayer layer];
        if (self.guiWindow->nsWindow)
            metalLayer.contentsScale = self.guiWindow->nsWindow.backingScaleFactor;
        return metalLayer;
    }
    return [super makeBackingLayer];
}

- (void)emitMouseMoveEvent:(NSEvent*)event
{
    if (!self.guiWindow || !self.guiWindow->backend)
        return;

    const NSPoint local = [self convertPoint:event.locationInWindow fromView:nil];
    const NSPoint backing = [self convertPointToBacking:local];
    const NSRect boundsBacking = [self convertRectToBacking:self.bounds];

    gui::WindowEvent moveEvent{};
    moveEvent.type = gui::EventType::MouseMove;
    moveEvent.window = self.guiWindow->handle;
    moveEvent.data.mouse.x = static_cast<float>(backing.x);
    moveEvent.data.mouse.y = static_cast<float>(boundsBacking.size.height - backing.y);
    moveEvent.data.mouse.button = gui::MouseButton::Unknown;
    self.guiWindow->backend->emit(moveEvent);

    const float dx = static_cast<float>(event.deltaX);
    const float dy = static_cast<float>(event.deltaY);
    if (dx != 0.0f || dy != 0.0f)
    {
        gui::WindowEvent rawEvent{};
        rawEvent.type = gui::EventType::RawMouseDelta;
        rawEvent.window = self.guiWindow->handle;
        rawEvent.data.rawMouse.dx = dx;
        rawEvent.data.rawMouse.dy = dy;
        self.guiWindow->backend->emit(rawEvent);
    }
}

- (void)emitMouseButtonEvent:(NSEvent*)event
                        type:(gui::EventType)type
                      button:(gui::MouseButton)button
{
    if (!self.guiWindow || !self.guiWindow->backend)
        return;

    const NSPoint local = [self convertPoint:event.locationInWindow fromView:nil];
    const NSPoint backing = [self convertPointToBacking:local];
    const NSRect boundsBacking = [self convertRectToBacking:self.bounds];

    gui::WindowEvent out{};
    out.type = type;
    out.window = self.guiWindow->handle;
    out.data.mouse.x = static_cast<float>(backing.x);
    out.data.mouse.y = static_cast<float>(boundsBacking.size.height - backing.y);
    out.data.mouse.button = button;
    self.guiWindow->backend->emit(out);
}

- (void)keyDown:(NSEvent*)event
{
    if (!self.guiWindow || !self.guiWindow->backend)
        return;

    gui::WindowEvent keyEvent{};
    keyEvent.type = gui::EventType::KeyDown;
    keyEvent.window = self.guiWindow->handle;
    keyEvent.data.key.code = gui::translateMacKeyCode(event.keyCode);
    keyEvent.data.key.scanCode = event.keyCode;
    keyEvent.data.key.repeat = (event.isARepeat != NO);
    self.guiWindow->backend->emit(keyEvent);

    NSString* chars = event.characters;
    if (chars && chars.length > 0)
    {
        for (NSUInteger i = 0; i < chars.length; ++i)
        {
            const unichar ch = [chars characterAtIndex:i];
            char32_t codepoint = 0;

            if (ch >= 0xD800 && ch <= 0xDBFF && (i + 1) < chars.length)
            {
                const unichar low = [chars characterAtIndex:i + 1];
                if (low >= 0xDC00 && low <= 0xDFFF)
                {
                    codepoint = 0x10000u
                        + ((static_cast<char32_t>(ch) - 0xD800u) << 10)
                        + (static_cast<char32_t>(low) - 0xDC00u);
                    ++i;
                }
            }
            else if (ch >= 0xF700 && ch <= 0xF8FF)
            {
                // Skip AppKit private-use function/navigation key codepoints.
                continue;
            }
            else
            {
                codepoint = static_cast<char32_t>(ch);
            }

            if (codepoint != 0)
            {
                gui::WindowEvent textEvent{};
                textEvent.type = gui::EventType::CharInput;
                textEvent.window = self.guiWindow->handle;
                textEvent.data.text.codepoint = codepoint;
                self.guiWindow->backend->emit(textEvent);
            }
        }
    }
}

- (void)keyUp:(NSEvent*)event
{
    if (!self.guiWindow || !self.guiWindow->backend)
        return;

    gui::WindowEvent keyEvent{};
    keyEvent.type = gui::EventType::KeyUp;
    keyEvent.window = self.guiWindow->handle;
    keyEvent.data.key.code = gui::translateMacKeyCode(event.keyCode);
    keyEvent.data.key.scanCode = event.keyCode;
    keyEvent.data.key.repeat = false;
    self.guiWindow->backend->emit(keyEvent);
}

- (void)flagsChanged:(NSEvent*)event
{
    if (!self.guiWindow || !self.guiWindow->backend)
        return;

    const NSEventModifierFlags current = event.modifierFlags;
    const NSEventModifierFlags previous = self.guiWindow->lastModifiers;
    self.guiWindow->lastModifiers = current;

    const gui::KeyCode code = gui::translateMacKeyCode(event.keyCode);
    if (code == gui::KeyCode::Unknown)
        return;

    NSEventModifierFlags mask = 0;
    switch (code)
    {
    case gui::KeyCode::LeftShift:
    case gui::KeyCode::RightShift:   mask = NSEventModifierFlagShift; break;
    case gui::KeyCode::LeftControl:
    case gui::KeyCode::RightControl: mask = NSEventModifierFlagControl; break;
    case gui::KeyCode::LeftAlt:
    case gui::KeyCode::RightAlt:     mask = NSEventModifierFlagOption; break;
    case gui::KeyCode::LeftSuper:
    case gui::KeyCode::RightSuper:   mask = NSEventModifierFlagCommand; break;
    case gui::KeyCode::CapsLock:     mask = NSEventModifierFlagCapsLock; break;
    default:                         return;
    }

    const bool wasDown = (previous & mask) != 0;
    const bool isDown = (current & mask) != 0;
    if (wasDown == isDown)
        return;

    gui::WindowEvent keyEvent{};
    keyEvent.type = isDown ? gui::EventType::KeyDown : gui::EventType::KeyUp;
    keyEvent.window = self.guiWindow->handle;
    keyEvent.data.key.code = code;
    keyEvent.data.key.scanCode = event.keyCode;
    keyEvent.data.key.repeat = false;
    self.guiWindow->backend->emit(keyEvent);
}

- (void)mouseMoved:(NSEvent*)event        { [self emitMouseMoveEvent:event]; }
- (void)mouseDragged:(NSEvent*)event      { [self emitMouseMoveEvent:event]; }
- (void)rightMouseDragged:(NSEvent*)event { [self emitMouseMoveEvent:event]; }
- (void)otherMouseDragged:(NSEvent*)event { [self emitMouseMoveEvent:event]; }

- (void)mouseDown:(NSEvent*)event
{
    [self emitMouseButtonEvent:event type:gui::EventType::MouseButtonDown button:gui::MouseButton::Left];
}

- (void)mouseUp:(NSEvent*)event
{
    [self emitMouseButtonEvent:event type:gui::EventType::MouseButtonUp button:gui::MouseButton::Left];
}

- (void)rightMouseDown:(NSEvent*)event
{
    [self emitMouseButtonEvent:event type:gui::EventType::MouseButtonDown button:gui::MouseButton::Right];
}

- (void)rightMouseUp:(NSEvent*)event
{
    [self emitMouseButtonEvent:event type:gui::EventType::MouseButtonUp button:gui::MouseButton::Right];
}

- (void)otherMouseDown:(NSEvent*)event
{
    const gui::MouseButton button = (event.buttonNumber == 2) ? gui::MouseButton::Middle
        : (event.buttonNumber == 3 ? gui::MouseButton::X1
        : (event.buttonNumber == 4 ? gui::MouseButton::X2 : gui::MouseButton::Unknown));
    if (button != gui::MouseButton::Unknown)
        [self emitMouseButtonEvent:event type:gui::EventType::MouseButtonDown button:button];
}

- (void)otherMouseUp:(NSEvent*)event
{
    const gui::MouseButton button = (event.buttonNumber == 2) ? gui::MouseButton::Middle
        : (event.buttonNumber == 3 ? gui::MouseButton::X1
        : (event.buttonNumber == 4 ? gui::MouseButton::X2 : gui::MouseButton::Unknown));
    if (button != gui::MouseButton::Unknown)
        [self emitMouseButtonEvent:event type:gui::EventType::MouseButtonUp button:button];
}

- (void)scrollWheel:(NSEvent*)event
{
    if (!self.guiWindow || !self.guiWindow->backend)
        return;

    const float scale = event.hasPreciseScrollingDeltas ? 0.1f : 1.0f;
    gui::WindowEvent wheelEvent{};
    wheelEvent.type = gui::EventType::MouseWheel;
    wheelEvent.window = self.guiWindow->handle;
    wheelEvent.data.wheel.deltaX = static_cast<float>(event.scrollingDeltaX) * scale;
    wheelEvent.data.wheel.deltaY = static_cast<float>(event.scrollingDeltaY) * scale;
    self.guiWindow->backend->emit(wheelEvent);
}

@end

namespace gui
{

std::unique_ptr<IPlatformBackend> createPlatformBackend()
{
    return std::make_unique<CocoaBackend>();
}

} // namespace gui

#endif // TARGET_OS_OSX
#endif // defined(__APPLE__)
