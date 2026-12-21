// Taps through the menu with the device's own touch and drawing code, on a screen in memory.
// Run with: make test-app
#include <cstdio>
#include <cstdlib>

#include "app.h"

static int checks = 0, failures = 0;
#define OK(x) \
  do { \
    checks++; \
    if (!(x)) { \
      failures++; \
      printf("%s:%d: %s\n", __FILE__, __LINE__, #x); \
    } \
  } while (0)

struct Device {
  LGFX_Sprite lcd;
  Config config = defaultConfig();
  Snapshot data;
  uint32_t now = 5000;
  int wifiSetups = 0;
  App app{lcd,
          {[this](const Config& c) {
             config = c;
             app.setConfig(c, now);
             return true;
           },
           [this] { wifiSetups++; }, [] { return std::string("http://192.168.1.77"); },
           [] { return std::string("Track WiFi"); }, [](tm&) { return false; }}};

  Device() {
    lcd.setColorDepth(16);
    lcd.createSprite(320, 240);
    OK(app.begin());
    app.setConfig(config, now);
    Row r;
    r.pos = 1;
    r.name = "Alex Example";
    data.phase = Phase::Racing;
    data.current.title = "Race 1";
    data.live = data.lastResult = {r};
  }

  bool press(int x, int y, uint32_t forMs = 100) {
    app.touch(true, x, y, now);
    now += forMs;
    app.touch(true, x, y, now);
    now += 70;
    return app.touch(false, 0, 0, now);
  }

  void tap(int x, int y) {
    now += 500;
    OK(press(x, y));
  }

  std::string screen() {
    app.draw(data, "", now);
    size_t len = 0;
    void* png = lcd.createPng(&len, 0, 0, 320, 240);
    std::string s((char*)png, len);
    free(png);
    return s;
  }
};

// Middles of the tiles.
constexpr int kLeft = 80, kRight = 240, kRow1 = 66, kRow2 = 134, kRow3 = 202;

static void views() {
  Device d;
  const std::string live = d.screen();
  d.tap(160, 120);
  const std::string menu = d.screen();
  OK(menu != live);
  d.tap(300, 10);  // Close
  OK(d.screen() == live);

  const int tiles[][2] = {{kRight, kRow1}, {kLeft, kRow2}, {kRight, kRow2}};
  std::string before = live;
  for (auto& t : tiles) {
    d.tap(160, 120);
    d.tap(t[0], t[1]);
    std::string shown = d.screen();
    OK(shown != before && shown != menu);
    d.now += 600000;
    OK(d.screen() == shown);  // stays, though a race is on
    before = shown;
  }
  d.tap(160, 120);
  OK(d.screen() != menu);  // the chosen one is marked instead of Automatic
  d.tap(kLeft, kRow3);
  OK(d.screen() == live);

  d.tap(160, 120);
  d.now += 19000;
  OK(d.screen() == menu);
  d.now += 2000;
  OK(d.screen() == live);
}

static void settings() {
  Device d;
  d.tap(160, 120);
  const std::string menu = d.screen();
  d.tap(kRight, kRow3);
  const std::string settings = d.screen();
  OK(settings != menu);
  d.tap(160, 180);  // Back
  OK(d.screen() == menu);
  d.tap(kRight, kRow3);
  d.tap(160, 96);  // the second profile
  OK(d.config.active == 1);
  d.tap(160, 120);
  d.tap(kRight, kRow3);
  d.tap(160, 138);
  OK(d.wifiSetups == 1);
}

static void clumsyTaps() {
  Device d;
  const std::string live = d.screen();
  d.config.profiles.resize(3);  // puts WiFi setup where Settings was
  d.app.setConfig(d.config, d.now);
  d.tap(160, 120);
  const std::string menu = d.screen();
  OK(!d.press(kRight, kRow2));  // a bounce chooses nothing
  OK(d.screen() == menu);
  d.tap(kRight, 180);
  const std::string settings = d.screen();
  OK(!d.press(kRight, 180));
  OK(d.wifiSetups == 0 && d.screen() == settings);
  d.tap(kRight, 180);
  OK(d.wifiSetups == 1);

  d.tap(160, 120);
  d.now += 500;
  OK(d.press(kRight, kRow2, 2000));  // a long press counts once
  OK(d.screen() != live && d.screen() != menu);

  // Just past the edge is still the tile there.
  const std::string clock = d.screen();
  d.tap(160, 120);
  d.tap(-10, kRow1);
  OK(d.screen() == live);
  d.tap(160, 120);
  d.tap(330, kRow2);
  OK(d.screen() == clock);
  d.tap(160, 120);
  d.tap(330, 250);
  OK(d.screen() == settings);
}

static void welcome() {
  Device d;
  const std::string live = d.screen();
  d.app.welcome(d.now);
  OK(d.screen() != live);
  d.tap(160, 120);
  OK(d.screen() == live);
  d.app.welcome(d.now);
  d.now += 6000;
  OK(d.screen() == live);
  d.now += 0x80000000u;  // 25 days later
  OK(d.screen() == live);
}

int main() {
  views();
  settings();
  clumsyTaps();
  welcome();
  printf("%d checks, %d failed\n", checks, failures);
  return failures != 0;
}
