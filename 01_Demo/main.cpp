#include "core/window_manager.hpp"

#include <string>

int guiAppMain() {
  gui::WindowManager windowManager;
  if (!windowManager.initialize())
    return 1;

  gui::WindowDesc desc{};
  desc.title = "Modern Engine / Enterprise GUI";
  desc.width = 1280;
  desc.height = 720;
  desc.minWidth = 640;
  desc.minHeight = 360;
  desc.mode = gui::WindowMode::Windowed;
  desc.style = gui::WindowStyle::Default;
  desc.graphicsApi =
      gui::kDefaultGraphicsApi; // DX12 (Windows), Vulkan (Linux), Metal (macOS)

  const gui::WindowHandle mainWindow = windowManager.createWindow(desc);
  if (!mainWindow)
    return 1;

  // Platform-agnostic opaque handles for Vulkan (Win32 / Wayland / X11 /
  // Android), DirectX 12 Ultimate (CreateSwapChainForHwnd), or Metal
  // (CAMetalLayer on macOS / iOS).
  const gui::NativeWindowHandle native =
      windowManager.getNativeHandle(mainWindow);
  const char *platformName = "Unknown";
  switch (native.platform) {
  case gui::NativePlatform::Win32:
    platformName = "Windows (Win32)";
    break;
  case gui::NativePlatform::Wayland:
    platformName = "Linux (Wayland)";
    break;
  case gui::NativePlatform::X11:
    platformName = "Linux (X11)";
    break;
  case gui::NativePlatform::Cocoa:
    platformName = "macOS (Cocoa)";
    break;
  case gui::NativePlatform::Android:
    platformName = "Android (NDK)";
    break;
  case gui::NativePlatform::UIKit:
    platformName = "iOS (UIKit)";
    break;
  default:
    break;
  }
  windowManager.setTitle(
      mainWindow, std::string("Modern Cross-Platform GUI - ") + platformName);

  bool resizePending = false;
  bool isResizingDrag = false;

  windowManager.setEventCallback([&](gui::WindowEvent &event) {
    switch (event.type) {
    case gui::EventType::ResizeBegin:
      isResizingDrag = true;
      break;

    case gui::EventType::Resized:
      resizePending = true;
      break;

    case gui::EventType::ResizeEnd:
      isResizingDrag = false;
      if (resizePending) {
        // TODO: Recreate DX12/Vulkan swapchain using
        // windowManager.getClientExtent(mainWindow)
        resizePending = false;
      }
      break;

    case gui::EventType::DpiChanged:
      // TODO: Update enterprise UI font/layout scale using event.data.dpi.scale
      break;

    case gui::EventType::KeyDown:
      if (event.data.key.code == gui::KeyCode::F11 && !event.data.key.repeat) {
        windowManager.toggleBorderlessFullscreen(event.window);
      } else if (event.data.key.code == gui::KeyCode::Escape &&
                 !event.data.key.repeat) {
        if (windowManager.isCursorLocked(event.window)) {
          windowManager.setCursorLocked(event.window, false);
          windowManager.setCursorVisible(event.window, true);
        } else {
          windowManager.destroyWindow(event.window);
        }
      }
      break;

    case gui::EventType::RawMouseDelta:
      // TODO: Feed (event.data.rawMouse.dx, event.data.rawMouse.dy) to 3D
      // camera controller
      break;

    case gui::EventType::TouchDown:
    case gui::EventType::TouchMove:
    case gui::EventType::TouchUp:
    case gui::EventType::TouchCancel:
      // TODO: Handle multi-touch input (event.data.touch.{id, x, y, pressure})
      // on mobile/touchscreens
      break;

    case gui::EventType::CloseRequested:
      // Enterprise apps can show an unsaved-changes dialog and set
      // event.consumed = true.
      break;

    default:
      break;
    }
  });

  // Non-blocking real-time loop for 3D games / continuous swapchain rendering.
  // For idle-friendly enterprise desktop apps, swap pollEvents() with
  // waitEvents().
  while (!windowManager.shouldQuit()) {
    windowManager.pollEvents();

    if (!windowManager.isValid(mainWindow))
      break;

    if (windowManager.isMinimized(mainWindow)) {
      // Avoid busy-spinning while minimized; resume immediately when restored.
      windowManager.waitEvents(16);
      continue;
    }

    const gui::WindowExtent extent = windowManager.getClientExtent(mainWindow);
    if (extent.width == 0 || extent.height == 0)
      continue;

    if (resizePending && !isResizingDrag) {
      // TODO: Recreate DX12/Vulkan swapchain to (extent.width x extent.height)
      resizePending = false;
    }

    // TODO: Update simulation & record/present DX12 Ultimate or Vulkan frame
  }

  return 0;
}

#if !defined(__ANDROID__)
int main() { return guiAppMain(); }
#endif
