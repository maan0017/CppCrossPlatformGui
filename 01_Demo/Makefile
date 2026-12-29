COMMON_SRC = main.cpp core/window_manager.cpp
HEADERS    = core/window_types.hpp core/platform_backend.hpp core/window_manager.hpp
DEFS       =
INCLUDES   = -I.
GEN_DEPS   =
GEN_CLEAN  =

ifeq ($(OS),Windows_NT)
    CXX          ?= g++
    PLATFORM_SRC  = platform/windows_gui.cpp
    CXXFLAGS     ?= -std=c++23 -Wall -Wextra -Wpedantic
    OBJCXX_FLAGS  =
    LDFLAGS       = -mwindows -ldwmapi -luser32 -lgdi32
    TARGET        = app.exe
    RUN_CMD       = .\$(TARGET)
else
    UNAME_S := $(shell uname -s)
    ifeq ($(UNAME_S),Darwin)
        CXX          ?= clang++
        PLATFORM_SRC  = platform/macos_gui.mm
        CXXFLAGS     ?= -std=c++23 -Wall -Wextra -Wpedantic
        OBJCXX_FLAGS  = -fobjc-arc
        LDFLAGS       = -framework Cocoa -framework CoreGraphics -framework QuartzCore
        TARGET        = app
        RUN_CMD       = ./$(TARGET)
    else ifeq ($(UNAME_S),Linux)
        CXX          ?= g++
        CC           ?= gcc
        CXXFLAGS     ?= -std=c++23 -Wall -Wextra -Wpedantic
        OBJCXX_FLAGS  =
        TARGET        = app
        RUN_CMD       = ./$(TARGET)

        HAS_WAYLAND := $(shell pkg-config --exists wayland-client wayland-protocols xkbcommon && command -v wayland-scanner >/dev/null 2>&1 && echo 1 || echo 0)
        HAS_X11     := $(shell pkg-config --exists x11 && echo 1 || echo 0)

        ifeq ($(HAS_WAYLAND),1)
            WL_PROTO_DIR := $(shell pkg-config --variable=pkgdatadir wayland-protocols)
            XDG_XML      := $(WL_PROTO_DIR)/stable/xdg-shell/xdg-shell.xml
            WL_GEN_HDR    = generated/xdg-shell-client-protocol.h
            WL_GEN_SRC    = generated/xdg-shell-protocol.c
            WL_GEN_OBJ    = generated/xdg-shell-protocol.o
            GEN_DEPS     += $(WL_GEN_HDR)
            GEN_CLEAN    += $(WL_GEN_HDR) $(WL_GEN_SRC) $(WL_GEN_OBJ)
            PLATFORM_SRC += platform/linux_wayland_gui.cpp $(WL_GEN_SRC)
            INCLUDES     += -Igenerated $(shell pkg-config --cflags wayland-client xkbcommon)
            LDFLAGS      += $(shell pkg-config --libs wayland-client xkbcommon)
            DEFS         += -DGUI_HAS_WAYLAND
        endif

        ifeq ($(HAS_X11),1)
            PLATFORM_SRC += platform/linux_gui.cpp
            INCLUDES     += $(shell pkg-config --cflags x11)
            LDFLAGS      += $(shell pkg-config --libs x11)
            DEFS         += -DGUI_HAS_X11
        endif

        ifeq ($(HAS_WAYLAND)$(HAS_X11),00)
            # Fallback to direct -lX11 when pkg-config isn't installed
            PLATFORM_SRC += platform/linux_gui.cpp
            LDFLAGS      += -lX11
            DEFS         += -DGUI_HAS_X11
        endif
    else
        $(error Unsupported operating system: $(UNAME_S))
    endif
endif

SRC  = $(COMMON_SRC) $(PLATFORM_SRC)
OBJS = $(patsubst %.c,%.o,$(patsubst %.cpp,%.o,$(patsubst %.mm,%.o,$(SRC))))

.PHONY: all run clean

all: $(TARGET)

$(TARGET): $(GEN_DEPS) $(OBJS)
	$(CXX) $(OBJS) -o $(TARGET) $(LDFLAGS)

generated/xdg-shell-client-protocol.h: $(XDG_XML)
	@mkdir -p generated
	wayland-scanner client-header $< $@

generated/xdg-shell-protocol.c: $(XDG_XML)
	@mkdir -p generated
	wayland-scanner private-code $< $@

%.o: %.c $(GEN_DEPS)
	$(CC) $(INCLUDES) -c $< -o $@

%.o: %.cpp $(HEADERS) $(GEN_DEPS)
	$(CXX) $(CXXFLAGS) $(DEFS) $(INCLUDES) -c $< -o $@

%.o: %.mm $(HEADERS)
	$(CXX) $(CXXFLAGS) $(OBJCXX_FLAGS) $(DEFS) $(INCLUDES) -c $< -o $@

run: $(TARGET)
	$(RUN_CMD)

clean:
ifeq ($(OS),Windows_NT)
	@for %%f in ($(subst /,\,$(TARGET) $(OBJS))) do @if exist "%%f" del /Q "%%f"
else
	rm -f $(TARGET) $(OBJS) $(GEN_CLEAN)
	rmdir generated 2>/dev/null || true
endif
