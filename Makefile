# Host-side tests and screen previews. The firmware itself is built with PlatformIO.
CXX ?= g++

# Each library version has its own folder, for its files and for what is compiled from it, and
# LIBS_CHANGED is touched when a version changes, so nothing is built from a mixture.
LIBS := $(shell python3 tools/fetch_libs.py)
ifneq ($(.SHELLSTATUS),0)
$(error Could not fetch the libraries. Check the internet connection)
endif
LIBS_CHANGED = build/libs/current
$(shell echo '$(LIBS)' | cmp -s - $(LIBS_CHANGED) || echo '$(LIBS)' > $(LIBS_CHANGED))

JSON = build/libs/$(filter ArduinoJson-%,$(LIBS))/src
LGFX_NAME = $(filter LovyanGFX-%,$(LIBS))
LGFX = build/libs/$(LGFX_NAME)/src
CXXFLAGS = -std=gnu++17 -Wall -Wextra -Wno-maybe-uninitialized -O1 -g -Ilib/core/src -Ilib/ui/src -Itools -isystem $(JSON)
CORE = $(wildcard lib/core/src/*.cpp)

.PHONY: test
test: build/test_core build/test_sensor build/test_card build/test_update build/test_time build/test_store build/test_feed
	./build/test_core
	./build/test_sensor
	./build/test_card
	./build/test_update
	./build/test_time
	./build/test_store
	./build/test_feed
	python3 -m unittest discover -s test/mock

build/test_core: $(LIBS_CHANGED) test/host/test_core.cpp $(CORE) $(wildcard lib/core/src/*.h)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -DFIXTURES='"test/host/fixtures"' -o $@ test/host/test_core.cpp $(CORE)

# The device's own sensor code and the maker's driver, with a pretend sensor on a pretend bus.
BME280 = build/libs/$(filter BME280_SensorAPI-%,$(LIBS))
build/test_sensor: $(LIBS_CHANGED) test/host/test_sensor.cpp $(wildcard test/host/fake/* src/sensor.*) lib/core/src/weather.h
	@mkdir -p build
	$(CC) -O1 -g -c $(BME280)/bme280.c -o build/bme280.o
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -Itest/host/fake -Isrc -isystem $(BME280) -o $@ \
		test/host/test_sensor.cpp src/sensor.cpp build/bme280.o

build/page_gz.h: src/page.html tools/settings_page.py
	@mkdir -p build
	python3 tools/settings_page.py $@
	touch $@

# The device's own card code, with a pretend card that is a folder in build, and the settings and pictures saved on it.
build/test_card: $(LIBS_CHANGED) test/host/test_card.cpp $(wildcard test/host/fake/* test/host/fake/uri/* src/card.* src/backup.* src/pictures.* src/web.* src/feed.h src/timekeeping.h) build/page_gz.h $(wildcard lib/core/src/*.h) $(CORE)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -DCARD_ROOT='"build/card"' -Itest/host/fake -Isrc -Ibuild -o $@ \
		-Wl,--wrap=rename,--wrap=fsync test/host/test_card.cpp src/card.cpp src/backup.cpp src/pictures.cpp src/web.cpp $(CORE) -lpthread

# The device's own update code, with a pretend card and flash.
build/test_update: $(LIBS_CHANGED) test/host/test_update.cpp $(wildcard test/host/fake/* src/card_update.*) src/card.h src/store.h $(CORE)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -DBOARD_CYD -DCARD_ROOT='"build/card"' -Itest/host/fake -Isrc -o $@ \
		test/host/test_update.cpp src/card_update.cpp $(CORE)

# The device's own timekeeping, with a pretend clock.
build/test_time: test/host/test_time.cpp $(wildcard test/host/fake/* src/timekeeping.*)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -Itest/host/fake -Isrc -Wl,--wrap=time,--wrap=settimeofday -o $@ \
		test/host/test_time.cpp src/timekeeping.cpp

# The device's own storage, with pretend flash that can lose power.
build/test_store: $(LIBS_CHANGED) test/host/test_store.cpp $(wildcard test/host/fake/* src/store.*) lib/core/src/config.h lib/core/src/config.cpp lib/core/src/text.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -DCARD_ROOT='"build/card"' -Itest/host/fake -Isrc -o $@ \
		test/host/test_store.cpp src/store.cpp lib/core/src/config.cpp lib/core/src/text.cpp

# The device's own fetching task, with pretend WiFi and a pretend web.
build/test_feed: $(LIBS_CHANGED) test/host/test_feed.cpp $(wildcard test/host/fake/* src/feed.* src/store.*) src/card.h src/timekeeping.h $(wildcard lib/core/src/*.h) $(CORE)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -DCARD_ROOT='"build/card"' -DFIXTURES='"test/host/fixtures"' -Itest/host/fake -Isrc -o $@ \
		test/host/test_feed.cpp src/feed.cpp src/store.cpp $(CORE) -lpthread

# Needs libsdl2-dev, which LovyanGFX uses on a PC. Nothing opens a window.
LGFX_SRC = $(wildcard $(LGFX)/lgfx/Fonts/*/*.c $(LGFX)/lgfx/utility/*.c $(LGFX)/lgfx/v1/lv_font/*.c \
	$(LGFX)/lgfx/v1/*.cpp $(LGFX)/lgfx/v1/panel/*.cpp \
	$(LGFX)/lgfx/v1/touch/*.cpp $(LGFX)/lgfx/v1/platforms/sdl/*.cpp)
LGFX_OBJ = $(patsubst $(LGFX)/%,build/$(LGFX_NAME)/%.o,$(LGFX_SRC))
LGFX_FLAGS = -DLGFX_SDL -isystem $(LGFX) $(shell sdl2-config --cflags)

# Draws every screen into docs/images. Commit the result with any change to a screen.
BY_HAND = $(wildcard docs/images/settings-*.png) docs/images/mock-controls.png
.PHONY: images
images: build/preview_views
	@mkdir -p build/preview docs/images
	rm -f $(filter-out $(BY_HAND),$(wildcard docs/images/*.png))
	./build/preview_views

build/$(LGFX_NAME)/%.c.o: $(LGFX)/%.c
	@mkdir -p $(@D)
	$(CC) -O1 -w $(LGFX_FLAGS) -c $< -o $@

build/$(LGFX_NAME)/%.cpp.o: $(LGFX)/%.cpp
	@mkdir -p $(@D)
	$(CXX) -std=gnu++17 -O1 -w $(LGFX_FLAGS) -c $< -o $@

build/preview_views: $(LIBS_CHANGED) tools/preview/main.cpp $(wildcard tools/mock/*.h tools/mock/card/*) $(wildcard lib/ui/src/*) $(CORE) $(LGFX_OBJ)
	$(CXX) $(CXXFLAGS) $(LGFX_FLAGS) -DFIXTURES='"test/host/fixtures"' -o $@ tools/preview/main.cpp \
		$(wildcard lib/ui/src/*.cpp) $(CORE) $(LGFX_OBJ) $(shell sdl2-config --libs) -lpthread

# Taps through the menu on a screen in memory.
.PHONY: test-app
test-app: build/test_app build/test_main
	./build/test_app
	./build/test_main

build/test_app: $(LIBS_CHANGED) test/host/test_app.cpp tools/mock/card.h $(wildcard lib/ui/src/* lib/core/src/*.h) $(CORE) $(LGFX_OBJ)
	$(CXX) $(CXXFLAGS) $(LGFX_FLAGS) -DFIXTURES='"test/host/fixtures"' -Wl,--wrap=malloc -o $@ test/host/test_app.cpp $(wildcard lib/ui/src/*.cpp) $(CORE) \
		$(LGFX_OBJ) $(shell sdl2-config --libs) -lpthread

# Starting up, and the display's own loop, with a screen in memory and pretend WiFi.
build/test_main: $(LIBS_CHANGED) test/host/test_main.cpp $(wildcard test/host/fake/* src/*.h src/main.cpp lib/ui/src/* lib/core/src/*.h) $(CORE) $(LGFX_OBJ)
	$(CXX) $(CXXFLAGS) $(LGFX_FLAGS) -DBOARD_TEST -DCARD_ROOT='"build/card"' -Itest/host/fake -Isrc -o $@ test/host/test_main.cpp src/main.cpp \
		$(wildcard lib/ui/src/*.cpp) $(CORE) $(LGFX_OBJ) $(shell sdl2-config --libs) -lpthread

# The display in a window, with a mock race day. Also needs libcurl4-openssl-dev.
.PHONY: simulate check-sources
simulate: build/simulator
	python3 tools/simulator/run.py

# Follows the mock race day from both sources without opening a window.
check-sources: build/simulator
	python3 tools/simulator/run.py --check

build/simulator: $(LIBS_CHANGED) tools/simulator/main.cpp $(wildcard tools/mock/*.h) $(wildcard lib/ui/src/* lib/core/src/*.h) $(CORE) $(LGFX_OBJ)
	$(CXX) $(CXXFLAGS) $(LGFX_FLAGS) -o $@ tools/simulator/main.cpp $(wildcard lib/ui/src/*.cpp) $(CORE) \
		$(LGFX_OBJ) $(shell sdl2-config --libs) -lcurl -lpthread
