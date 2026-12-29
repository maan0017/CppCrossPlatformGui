# Build & Run Commands

## Desktop & Mobile Backends

| Platform | Native Library / API | Backend File | Default Graphics API |
| --- | --- | --- | --- |
| Windows | Win32 + DWM | `platform/windows_gui.cpp` | DirectX 12 |
| Linux (Wayland) | `wayland-client` + `xdg-shell` + `xkbcommon` | `platform/linux_wayland_gui.cpp` | Vulkan |
| Linux (X11 fallback) | `libX11` | `platform/linux_gui.cpp` | Vulkan |
| macOS | Cocoa / AppKit + `CAMetalLayer` | `platform/macos_gui.mm` | Metal |
| Android | NDK `NativeActivity` + `ANativeWindow` + `ALooper` | `platform/android_gui.cpp` | Vulkan |
| iOS | UIKit + `CAMetalLayer` | `platform/ios_gui.mm` | Metal |

> On Linux, if both Wayland and X11 dev packages are installed, CMake and Makefile build both and select Wayland at runtime when `WAYLAND_DISPLAY` is set (falling back to X11 otherwise).

## Cross-Platform Desktop (CMake + Ninja)

```shell
cmake -B build -G Ninja
cmake --build build
```

Run:
- Windows: `.\build\app.exe`
- Linux / macOS: `./build/app`

## Cross-Platform Desktop (Makefile)

```shell
make
make run
make clean
```

## Mobile Builds (CMake)

### Android (NDK — produces `libapp.so` for a `NativeActivity` APK)
```shell
cmake -B build-android -G Ninja ^
  -DCMAKE_TOOLCHAIN_FILE=%ANDROID_NDK%\build\cmake\android.toolchain.cmake ^
  -DANDROID_ABI=arm64-v8a ^
  -DANDROID_PLATFORM=android-26
cmake --build build-android
```

### iOS (Xcode on macOS — device or simulator)
```shell
cmake -B build-ios -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0
cmake --build build-ios --config Debug
```
> On iOS, attach an existing `UIWindow` from your `UIApplicationDelegate` / `UISceneDelegate` via `gui::ios::attachUIWindow((__bridge void*)window)` if using a storyboard/scene template.
