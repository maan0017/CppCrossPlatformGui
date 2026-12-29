#if defined(__APPLE__)

#include <TargetConditionals.h>

#if TARGET_OS_IOS

#include "../core/platform_backend.hpp"

#import <CoreFoundation/CoreFoundation.h>
#import <QuartzCore/CAMetalLayer.h>
#import <UIKit/UIKit.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <string_view>

namespace gui
{
namespace
{

class UIKitBackend;

struct UIKitWindow
{
    UIKitBackend* backend = nullptr;
    WindowHandle handle{};
    UIWindow* uiWindow = nil;
    UIViewController* viewController = nil;
    UIView* metalView = nil;
    float dpiScale = 1.0f;
    bool focused = true;
    bool minimized = false;
};

} // namespace
} // namespace gui

@interface GuiMetalView : UIView
@property (nonatomic, assign) gui::UIKitWindow* guiWindow;
@end

@interface GuiViewController : UIViewController
@property (nonatomic, assign) gui::UIKitWindow* guiWindow;
@end

namespace gui
{
namespace
{

UIWindow* g_externalWindow = nil;

class UIKitBackend final : public IPlatformBackend
{
public:
    UIKitBackend() = default;
    ~UIKitBackend() override { shutdown(); }

    bool initialize() override
    {
        if (m_initialized)
            return true;

        registerLifecycleObservers();
        m_initialized = true;
        return true;
    }

    void shutdown() noexcept override
    {
        if (!m_initialized)
            return;

        @autoreleasepool
        {
            NSNotificationCenter* center = [NSNotificationCenter defaultCenter];
            for (id observer in m_observers)
                [center removeObserver:observer];
            [m_observers removeAllObjects];
        }

        m_activeWindow = nullptr;
        m_initialized = false;
    }

    void* createWindow(const WindowDesc& desc, WindowHandle handle) override
    {
        if (!m_initialized)
            return nullptr;

        @autoreleasepool
        {
            auto win = std::make_unique<UIKitWindow>();
            win->backend = this;
            win->handle = handle;

            UIWindow* uiWindow = g_externalWindow;
            if (!uiWindow)
            {
                UIWindowScene* activeScene = nil;
                if (@available(iOS 13.0, *))
                {
                    for (UIScene* scene in [UIApplication sharedApplication].connectedScenes)
                    {
                        if ([scene isKindOfClass:[UIWindowScene class]] &&
                            scene.activationState == UISceneActivationStateForegroundActive)
                        {
                            activeScene = static_cast<UIWindowScene*>(scene);
                            break;
                        }
                    }
                }

                if (activeScene)
                {
                    if (@available(iOS 13.0, *))
                        uiWindow = [[UIWindow alloc] initWithWindowScene:activeScene];
                }
                else
                {
                    uiWindow = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];
                }
            }

            if (!uiWindow)
                return nullptr;

            const CGRect bounds = uiWindow.bounds;
            GuiMetalView* metalView = [[GuiMetalView alloc] initWithFrame:bounds];
            metalView.guiWindow = win.get();
            metalView.multipleTouchEnabled = YES;
            metalView.userInteractionEnabled = YES;
            metalView.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
            metalView.backgroundColor = [UIColor colorWithRed:24.0 / 255.0
                                                        green:24.0 / 255.0
                                                         blue:28.0 / 255.0
                                                        alpha:1.0];

            const CGFloat scale = uiWindow.screen ? uiWindow.screen.nativeScale : [UIScreen mainScreen].nativeScale;
            metalView.contentScaleFactor = scale;
            if ([metalView.layer isKindOfClass:[CAMetalLayer class]])
            {
                auto* metalLayer = static_cast<CAMetalLayer*>(metalView.layer);
                metalLayer.contentsScale = scale;
            }

            GuiViewController* vc = [[GuiViewController alloc] init];
            vc.guiWindow = win.get();
            vc.view = metalView;

            uiWindow.rootViewController = vc;
            if (hasFlag(desc.style, WindowStyle::DarkTitleBar))
            {
                if (@available(iOS 13.0, *))
                    uiWindow.overrideUserInterfaceStyle = UIUserInterfaceStyleDark;
            }

            if (!hasFlag(desc.style, WindowStyle::StartHidden))
                [uiWindow makeKeyAndVisible];

            win->uiWindow = uiWindow;
            win->viewController = vc;
            win->metalView = metalView;
            win->dpiScale = static_cast<float>(scale);
            win->focused = true;
            win->minimized = false;

            m_activeWindow = win.get();
            return win.release();
        }
    }

    void destroyWindow(void* platformWindow) noexcept override
    {
        auto* win = static_cast<UIKitWindow*>(platformWindow);
        if (!win)
            return;

        @autoreleasepool
        {
            if (win->metalView)
                static_cast<GuiMetalView*>(win->metalView).guiWindow = nullptr;
            if (win->viewController)
                static_cast<GuiViewController*>(win->viewController).guiWindow = nullptr;
            if (win->uiWindow && win->uiWindow != g_externalWindow)
                win->uiWindow.hidden = YES;

            win->metalView = nil;
            win->viewController = nil;
            win->uiWindow = nil;
        }

        if (m_activeWindow == win)
            m_activeWindow = nullptr;
        delete win;
    }

    void pollEvents(const EventSink& sink) override
    {
        SinkScope scope(m_activeSink, &sink);
        @autoreleasepool
        {
            while (CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.0, true) == kCFRunLoopRunHandledSource)
            {
            }
        }
    }

    void waitEvents(const EventSink& sink, uint32_t timeoutMs) override
    {
        SinkScope scope(m_activeSink, &sink);
        @autoreleasepool
        {
            const CFTimeInterval timeout = (timeoutMs == std::numeric_limits<uint32_t>::max())
                ? 60.0
                : static_cast<CFTimeInterval>(timeoutMs) / 1000.0;
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, timeout, true);
        }
    }

    void showWindow(void* platformWindow, bool visible) override
    {
        auto* win = static_cast<UIKitWindow*>(platformWindow);
        if (!win || !win->uiWindow)
            return;

        if (visible)
            [win->uiWindow makeKeyAndVisible];
        else
            win->uiWindow.hidden = YES;
    }

    void setTitle(void* /*platformWindow*/, std::string_view /*titleUtf8*/) override {}
    void setSize(void* /*platformWindow*/, uint32_t /*width*/, uint32_t /*height*/) override {}
    void setMode(void* /*platformWindow*/, WindowMode /*mode*/) override {}
    void setCursorVisible(void* /*platformWindow*/, bool /*visible*/) override {}
    void setCursorLocked(void* /*platformWindow*/, bool /*locked*/) override {}

    WindowExtent getClientExtent(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const UIKitWindow*>(platformWindow);
        if (!win || !win->metalView)
            return {};

        const CGSize pts = win->metalView.bounds.size;
        const CGFloat scale = win->dpiScale;
        return {
            static_cast<uint32_t>(std::max<CGFloat>(0.0, pts.width * scale)),
            static_cast<uint32_t>(std::max<CGFloat>(0.0, pts.height * scale))
        };
    }

    float getDpiScale(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const UIKitWindow*>(platformWindow);
        return win ? win->dpiScale : 1.0f;
    }

    NativeWindowHandle getNativeHandle(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const UIKitWindow*>(platformWindow);
        if (!win || !win->uiWindow)
            return {};

        NativeWindowHandle native{};
        native.platform = NativePlatform::UIKit;
        native.window = (__bridge void*)win->uiWindow;
        native.display = (win->metalView && [win->metalView.layer isKindOfClass:[CAMetalLayer class]])
            ? (__bridge void*)win->metalView.layer
            : nullptr;
        native.id = 0;
        return native;
    }

    bool isMinimized(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const UIKitWindow*>(platformWindow);
        return win ? win->minimized : false;
    }

    bool isFocused(const void* platformWindow) const noexcept override
    {
        const auto* win = static_cast<const UIKitWindow*>(platformWindow);
        return win ? win->focused : false;
    }

    void emit(WindowEvent& event) const noexcept
    {
        if (m_activeSink && *m_activeSink)
        {
            try { (*m_activeSink)(event); }
            catch (...) {}
        }
    }

private:
    struct SinkScope
    {
        const EventSink*& target;
        const EventSink* previous;
        SinkScope(const EventSink*& tgt, const EventSink* next) noexcept : target(tgt), previous(tgt) { target = next; }
        ~SinkScope() noexcept { target = previous; }
    };

    void registerLifecycleObservers() noexcept
    {
        @autoreleasepool
        {
            if (!m_observers)
                m_observers = [NSMutableArray array];

            NSNotificationCenter* center = [NSNotificationCenter defaultCenter];
            auto add = [&](NSNotificationName name, EventType type, int focusState, int minState) {
                id obs = [center addObserverForName:name
                                             object:nil
                                              queue:[NSOperationQueue mainQueue]
                                         usingBlock:^(NSNotification*) {
                    if (!m_activeWindow)
                        return;
                    if (focusState >= 0) m_activeWindow->focused = (focusState != 0);
                    if (minState >= 0) m_activeWindow->minimized = (minState != 0);
                    WindowEvent ev{};
                    ev.type = type;
                    ev.window = m_activeWindow->handle;
                    emit(ev);
                }];
                [m_observers addObject:obs];
            };

            add(UIApplicationDidBecomeActiveNotification, EventType::Focused, 1, -1);
            add(UIApplicationWillResignActiveNotification, EventType::FocusLost, 0, -1);
            add(UIApplicationDidEnterBackgroundNotification, EventType::Minimized, 0, 1);
            add(UIApplicationWillEnterForegroundNotification, EventType::Restored, -1, 0);
            add(UIApplicationWillTerminateNotification, EventType::CloseRequested, -1, -1);
        }
    }

    UIKitWindow* m_activeWindow = nullptr;
    NSMutableArray* m_observers = nil;
    const EventSink* m_activeSink = nullptr;
    bool m_initialized = false;
};

} // namespace
} // namespace gui

@implementation GuiMetalView

+ (Class)layerClass
{
    return [CAMetalLayer class];
}

- (void)emitTouches:(NSSet<UITouch*>*)touches type:(gui::EventType)type
{
    if (!self.guiWindow || !self.guiWindow->backend)
        return;

    const CGFloat scale = self.guiWindow->dpiScale;
    bool sentMouse = false;

    for (UITouch* touch in touches)
    {
        const CGPoint pt = [touch locationInView:self];
        const float px = static_cast<float>(pt.x * scale);
        const float py = static_cast<float>(pt.y * scale);
        const float pressure = (touch.maximumPossibleForce > 0.0)
            ? static_cast<float>(touch.force / touch.maximumPossibleForce)
            : 1.0f;

        gui::WindowEvent ev{};
        ev.type = type;
        ev.window = self.guiWindow->handle;
        ev.data.touch.id = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(touch) & 0xFFFFFFFFu);
        ev.data.touch.x = px;
        ev.data.touch.y = py;
        ev.data.touch.pressure = pressure;
        self.guiWindow->backend->emit(ev);

        if (!sentMouse)
        {
            sentMouse = true;
            gui::WindowEvent mouseEv{};
            mouseEv.window = self.guiWindow->handle;
            mouseEv.data.mouse.x = px;
            mouseEv.data.mouse.y = py;
            mouseEv.data.mouse.button = (type == gui::EventType::TouchMove)
                ? gui::MouseButton::Unknown
                : gui::MouseButton::Left;
            mouseEv.type = (type == gui::EventType::TouchDown) ? gui::EventType::MouseButtonDown
                : (type == gui::EventType::TouchMove ? gui::EventType::MouseMove : gui::EventType::MouseButtonUp);
            self.guiWindow->backend->emit(mouseEv);
        }
    }
}

- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    (void)event;
    [self emitTouches:touches type:gui::EventType::TouchDown];
}

- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    (void)event;
    [self emitTouches:touches type:gui::EventType::TouchMove];
}

- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    (void)event;
    [self emitTouches:touches type:gui::EventType::TouchUp];
}

- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    (void)event;
    [self emitTouches:touches type:gui::EventType::TouchCancel];
}

@end

@implementation GuiViewController

- (void)viewDidLayoutSubviews
{
    [super viewDidLayoutSubviews];
    if (!self.guiWindow || !self.guiWindow->backend || !self.guiWindow->metalView)
        return;

    const CGFloat newScale = self.guiWindow->uiWindow && self.guiWindow->uiWindow.screen
        ? self.guiWindow->uiWindow.screen.nativeScale
        : [UIScreen mainScreen].nativeScale;
    const gui::WindowExtent extent = self.guiWindow->backend->getClientExtent(self.guiWindow);

    if (static_cast<float>(newScale) != self.guiWindow->dpiScale)
    {
        self.guiWindow->dpiScale = static_cast<float>(newScale);
        self.guiWindow->metalView.contentScaleFactor = newScale;
        if ([self.guiWindow->metalView.layer isKindOfClass:[CAMetalLayer class]])
            static_cast<CAMetalLayer*>(self.guiWindow->metalView.layer).contentsScale = newScale;

        gui::WindowEvent dpiEv{};
        dpiEv.type = gui::EventType::DpiChanged;
        dpiEv.window = self.guiWindow->handle;
        dpiEv.data.dpi.scale = self.guiWindow->dpiScale;
        dpiEv.data.dpi.width = extent.width;
        dpiEv.data.dpi.height = extent.height;
        self.guiWindow->backend->emit(dpiEv);
    }

    gui::WindowEvent resizeEv{};
    resizeEv.type = gui::EventType::Resized;
    resizeEv.window = self.guiWindow->handle;
    resizeEv.data.resize.width = extent.width;
    resizeEv.data.resize.height = extent.height;
    self.guiWindow->backend->emit(resizeEv);
}

@end

namespace gui
{

namespace ios
{
// Allows a host UIApplicationDelegate / UISceneDelegate to hand an existing UIWindow to the backend.
void attachUIWindow(void* uiWindowPtr) noexcept
{
    g_externalWindow = (__bridge UIWindow*)uiWindowPtr;
}
} // namespace ios

std::unique_ptr<IPlatformBackend> createPlatformBackend()
{
    return std::make_unique<UIKitBackend>();
}

} // namespace gui

#endif // TARGET_OS_IOS
#endif // defined(__APPLE__)
