cmake_minimum_required(VERSION 3.20)
project(ModernGuiDemo LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(TARGET_TYPE EXECUTABLE)
set(PLATFORM_SOURCES)
set(PLATFORM_INCLUDE_DIRS)
set(PLATFORM_LIBS)
set(PLATFORM_DEFS)
set(PLATFORM_LINK_OPTIONS)

if(WIN32)
    list(APPEND PLATFORM_SOURCES platform/windows_gui.cpp)
    list(APPEND PLATFORM_LIBS user32 gdi32 dwmapi)

elseif(ANDROID)
    # Android NDK NativeActivity (ANativeWindow + ALooper + AInputQueue)
    set(TARGET_TYPE SHARED_LIBRARY)
    set(ANDROID_GLUE_DIR "${ANDROID_NDK}/sources/android/native_app_glue")
    if(NOT EXISTS "${ANDROID_GLUE_DIR}/android_native_app_glue.c")
        message(FATAL_ERROR "android_native_app_glue not found at: ${ANDROID_GLUE_DIR}")
    endif()

    enable_language(C)
    list(APPEND PLATFORM_SOURCES
        platform/android_gui.cpp
        "${ANDROID_GLUE_DIR}/android_native_app_glue.c"
    )
    list(APPEND PLATFORM_INCLUDE_DIRS "${ANDROID_GLUE_DIR}")
    list(APPEND PLATFORM_LIBS android log)
    list(APPEND PLATFORM_LINK_OPTIONS "-u" "ANativeActivity_onCreate")

elseif(IOS)
    # iOS UIKit + QuartzCore (UIWindow + UIViewController + CAMetalLayer)
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 23)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
    set(CMAKE_OBJCXX_EXTENSIONS OFF)

    list(APPEND PLATFORM_SOURCES platform/ios_gui.mm)
    set_source_files_properties(platform/ios_gui.mm PROPERTIES
        COMPILE_OPTIONS "-fobjc-arc"
    )

    find_library(UIKIT_FRAMEWORK UIKit REQUIRED)
    find_library(QUARTZCORE_FRAMEWORK QuartzCore REQUIRED)
    find_library(COREFOUNDATION_FRAMEWORK CoreFoundation REQUIRED)
    list(APPEND PLATFORM_LIBS ${UIKIT_FRAMEWORK} ${QUARTZCORE_FRAMEWORK} ${COREFOUNDATION_FRAMEWORK})

elseif(APPLE)
    # macOS Cocoa / AppKit + QuartzCore (NSWindow + NSView + CAMetalLayer)
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 23)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
    set(CMAKE_OBJCXX_EXTENSIONS OFF)

    list(APPEND PLATFORM_SOURCES platform/macos_gui.mm)
    set_source_files_properties(platform/macos_gui.mm PROPERTIES
        COMPILE_OPTIONS "-fobjc-arc"
    )

    find_library(COCOA_FRAMEWORK Cocoa REQUIRED)
    find_library(COREGRAPHICS_FRAMEWORK CoreGraphics REQUIRED)
    find_library(QUARTZCORE_FRAMEWORK QuartzCore REQUIRED)
    list(APPEND PLATFORM_LIBS ${COCOA_FRAMEWORK} ${COREGRAPHICS_FRAMEWORK} ${QUARTZCORE_FRAMEWORK})

elseif(UNIX)
    # Linux: prefer native modern Wayland (xdg-shell + xkbcommon) and include X11 fallback
    # so the binary opens the matching native window at runtime via WAYLAND_DISPLAY.
    find_package(PkgConfig QUIET)
    find_program(WAYLAND_SCANNER wayland-scanner)
    find_package(X11 QUIET)

    set(HAS_WAYLAND FALSE)
    if(PkgConfig_FOUND AND WAYLAND_SCANNER)
        pkg_check_modules(WAYLAND_CLIENT QUIET wayland-client xkbcommon)
        pkg_check_modules(WAYLAND_PROTOCOLS QUIET wayland-protocols)
        if(WAYLAND_CLIENT_FOUND AND WAYLAND_PROTOCOLS_FOUND)
            pkg_get_variable(WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
            set(XDG_SHELL_XML "${WAYLAND_PROTOCOLS_DIR}/stable/xdg-shell/xdg-shell.xml")
            if(EXISTS "${XDG_SHELL_XML}")
                set(HAS_WAYLAND TRUE)
            endif()
        endif()
    endif()

    if(HAS_WAYLAND)
        enable_language(C)
        set(WL_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
        file(MAKE_DIRECTORY "${WL_GEN_DIR}")
        set(XDG_SHELL_HEADER "${WL_GEN_DIR}/xdg-shell-client-protocol.h")
        set(XDG_SHELL_SOURCE "${WL_GEN_DIR}/xdg-shell-protocol.c")

        add_custom_command(
            OUTPUT "${XDG_SHELL_HEADER}"
            COMMAND "${WAYLAND_SCANNER}" client-header "${XDG_SHELL_XML}" "${XDG_SHELL_HEADER}"
            DEPENDS "${XDG_SHELL_XML}"
            VERBATIM
        )
        add_custom_command(
            OUTPUT "${XDG_SHELL_SOURCE}"
            COMMAND "${WAYLAND_SCANNER}" private-code "${XDG_SHELL_XML}" "${XDG_SHELL_SOURCE}"
            DEPENDS "${XDG_SHELL_XML}"
            VERBATIM
        )

        list(APPEND PLATFORM_SOURCES platform/linux_wayland_gui.cpp "${XDG_SHELL_SOURCE}" "${XDG_SHELL_HEADER}")
        list(APPEND PLATFORM_INCLUDE_DIRS "${WL_GEN_DIR}" ${WAYLAND_CLIENT_INCLUDE_DIRS})
        list(APPEND PLATFORM_LIBS ${WAYLAND_CLIENT_LIBRARIES})
        list(APPEND PLATFORM_DEFS GUI_HAS_WAYLAND)
    endif()

    if(X11_FOUND)
        list(APPEND PLATFORM_SOURCES platform/linux_gui.cpp)
        list(APPEND PLATFORM_INCLUDE_DIRS ${X11_INCLUDE_DIR})
        list(APPEND PLATFORM_LIBS ${X11_LIBRARIES})
        list(APPEND PLATFORM_DEFS GUI_HAS_X11)
    endif()

    if(NOT HAS_WAYLAND AND NOT X11_FOUND)
        message(FATAL_ERROR "Linux requires Wayland (libwayland-dev, wayland-protocols, libxkbcommon-dev) and/or X11 (libx11-dev).")
    endif()
else()
    message(FATAL_ERROR "Platform backend not supported for this OS.")
endif()

if(TARGET_TYPE STREQUAL "SHARED_LIBRARY")
    add_library(app SHARED
        main.cpp
        core/window_manager.cpp
        ${PLATFORM_SOURCES}
    )
else()
    add_executable(app
        main.cpp
        core/window_manager.cpp
        ${PLATFORM_SOURCES}
    )
endif()

target_include_directories(app PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PLATFORM_INCLUDE_DIRS}
)
target_compile_definitions(app PRIVATE ${PLATFORM_DEFS})
target_link_libraries(app PRIVATE ${PLATFORM_LIBS})
target_link_options(app PRIVATE ${PLATFORM_LINK_OPTIONS})

if(MSVC)
    target_compile_options(app PRIVATE /W4 /permissive- /utf-8 /EHsc)
    set_target_properties(app PROPERTIES WIN32_EXECUTABLE TRUE)
    target_link_options(app PRIVATE /ENTRY:mainCRTStartup)
else()
    target_compile_options(app PRIVATE
        $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra -Wpedantic>
        $<$<COMPILE_LANGUAGE:OBJCXX>:-Wall -Wextra -Wpedantic>
    )
    if(WIN32)
        target_link_options(app PRIVATE -mwindows)
    endif()
endif()
