# Host-side tests and screen previews. The firmware itself is built with PlatformIO.
CXX ?= g++
JSON ?= .pio/libdeps/cyd/ArduinoJson/src
CXXFLAGS = -std=gnu++17 -Wall -Wextra -Wno-maybe-uninitialized -O1 -g -Ilib/core/src -Ilib/ui/src -isystem $(JSON)
CORE = $(wildcard lib/core/src/*.cpp)

.PHONY: test
test: build/test_core
	./build/test_core

build/test_core: test/host/test_core.cpp $(CORE) $(wildcard lib/core/src/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -DFIXTURES='"test/host/fixtures"' -o $@ test/host/test_core.cpp $(CORE)

# Needs libsdl2-dev, which LovyanGFX uses on a PC. Nothing opens a window.
LGFX ?= .pio/libdeps/cyd/LovyanGFX/src
LGFX_SRC = $(wildcard $(LGFX)/lgfx/Fonts/*/*.c $(LGFX)/lgfx/utility/*.c $(LGFX)/lgfx/v1/lv_font/*.c \
	$(LGFX)/lgfx/v1/*.cpp $(LGFX)/lgfx/v1/panel/*.cpp \
	$(LGFX)/lgfx/v1/touch/*.cpp $(LGFX)/lgfx/v1/platforms/sdl/*.cpp)
LGFX_OBJ = $(patsubst $(LGFX)/%,build/lgfx/%.o,$(LGFX_SRC))
LGFX_FLAGS = -DLGFX_SDL -isystem $(LGFX) $(shell sdl2-config --cflags)

# Draws every screen into docs/images. Commit the result with any change to a screen.
.PHONY: images
images: build/preview_views
	@mkdir -p build/preview docs/images
	./build/preview_views

build/lgfx/%.c.o: $(LGFX)/%.c
	@mkdir -p $(@D)
	$(CC) -O1 -w $(LGFX_FLAGS) -c $< -o $@

build/lgfx/%.cpp.o: $(LGFX)/%.cpp
	@mkdir -p $(@D)
	$(CXX) -std=gnu++17 -O1 -w $(LGFX_FLAGS) -c $< -o $@

build/preview_views: tools/preview/main.cpp $(wildcard lib/ui/src/*) $(CORE) $(LGFX_OBJ)
	$(CXX) $(CXXFLAGS) $(LGFX_FLAGS) -DFIXTURES='"test/host/fixtures"' -o $@ tools/preview/main.cpp \
		$(wildcard lib/ui/src/*.cpp) $(CORE) $(LGFX_OBJ) $(shell sdl2-config --libs) -lpthread
