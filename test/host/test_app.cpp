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
  int wifiSetups = 0, saves = 0;
  bool canSave = true;
  App app{lcd,
          {[this](const Config& c) {
             if (!canSave) return false;
             saves++;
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
// Middles of the rows of the Settings list, and of the tiles on its Screens page.
constexpr int kProfile = 54, kScreens = 95, kDisplay = 136, kWifi = 177, kBack = 218;
constexpr int kTile1 = 58, kTile2 = 109, kTile3 = 160, kTile4 = 211;

static void openSettings(Device& d, int row) {
  d.tap(160, 120);
  d.tap(kRight, kRow3);
  d.tap(160, row);
}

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
  d.tap(160, kBack);
  OK(d.screen() == menu);
  d.tap(300, 10);
  openSettings(d, kWifi);
  OK(d.wifiSetups == 1 && d.saves == 0);

  const std::string race = d.screen();
  openSettings(d, kProfile);
  d.tap(160, 95);  // the second profile
  OK(d.config.active == 1 && d.saves == 1);
  OK(d.screen() == race);  // the menu has closed
  openSettings(d, kProfile);
  d.tap(160, 95);  // the one in use: nothing to save
  OK(d.config.active == 1 && d.saves == 1);
  OK(d.screen() == race);
  openSettings(d, kProfile);
  d.tap(160, 136);  // Back
  OK(d.screen() != race && d.saves == 1);
}

static void screenSettings() {
  Device d;
  d.config.profiles[0].dwellSec = 12;  // from the settings page
  d.app.setConfig(d.config, d.now);
  openSettings(d, kScreens);
  const std::string before = d.screen();
  auto p = [&]() -> const Profile& { return d.config.profile(); };
  d.tap(kLeft, kTile1);  // Live race goes last
  OK(p().views == (std::vector<View>{View::NowNext, View::LastResult, View::Clock, View::Live}));
  OK(d.screen() != before);  // still open, with the new value
  d.tap(kLeft, kTile1);
  OK(d.screen() == before);
  d.tap(kRight, kTile1);
  d.tap(kLeft, kTile2);
  int saves = d.saves;
  d.tap(kRight, kTile2);  // the only one left stays
  OK(p().views == std::vector<View>{View::Clock} && d.saves == saves);
  d.tap(kLeft, kTile3);
  OK(!p().followRace);
  for (int want : {15, 20, 30, 60, 5}) {
    d.tap(kRight, kTile3);
    OK(p().dwellSec == want);
  }
  for (int want : {3, 4, 5, 6, 0}) {
    d.tap(kLeft, kTile4);
    OK(p().rows == want);
  }
  OK(d.config.profiles[1].followRace);  // the other profile is left alone
  d.now += 15000;
  d.tap(kRight, kTile4);  // Back, as each tap starts the 20 seconds again
  d.now += 15000;
  d.tap(160, kDisplay);
  d.tap(kRight, kRow1);
  OK(d.config.display.brightness == 90);
}

<<<<<<< HEAD
// A screen the source has no data for isn't offered, and the profile keeps it.
static void screensPerSource() {
  Device d;
  std::vector<View>& all = viewsFrom(Source::RcResults);
  const std::vector<View> before = all;
  all = {View::Live, View::NowNext, View::Clock};
  auto names = [&](Page page) {
    std::string s;
    for (auto& i : makeMenu(page, d.config, Scheduler(), "", "").items) s += i.text + " " + i.value + "|";
    return s;
  };
  OK(names(Page::Views) == "Live race |Now and next |Clock |Automatic |Settings |");
  OK(names(Page::Screens).find("Live race Off|Now and next 1|Clock 2|Go to live") == 0);
  d.tap(160, 120);
  d.tap(kLeft, kRow2);  // the third tile is now the clock
  const std::string clock = d.screen();
  Config c = d.config;
  OK(applyChange(c, {"", Action::ToggleView, (int)View::Clock}));
  OK(!applyChange(c, {"", Action::ToggleView, (int)View::NowNext}));  // the only one it can show
  OK(c.profile().views == (std::vector<View>{View::NowNext, View::LastResult}));

  d.config.active = 1;  // RCTC still has them all
  OK(names(Page::Views).find("Last result") != std::string::npos);
  all = before;
  d.config.active = 0;
  OK(names(Page::Screens).find("Last result 2|") != std::string::npos);
  OK(d.screen() == clock);
}

=======
>>>>>>> origin/main
static void displaySettings() {
  Device d;
  openSettings(d, kDisplay);
  d.config.display.brightness = 85;
  d.app.setConfig(d.config, d.now);
  for (int want : {90, 100, 100}) {
    d.tap(kRight, kRow1);
    OK(d.config.display.brightness == want);
  }
  OK(d.saves == 2);
  for (int want : {90, 80, 70, 60, 50, 40, 30, 20, 10, 5, 5}) {
    d.tap(kLeft, kRow1);
    OK(d.config.display.brightness == want);
  }
  d.tap(kRight, kRow1);
  OK(d.config.display.brightness == 10);
  d.tap(kLeft, kRow2);
  OK(d.config.display.upsideDown);
  d.tap(kRight, kRow2);
  OK(d.config.display.invertColours);

  const std::string shown = d.screen();
  d.canSave = false;
  d.tap(kLeft, kRow2);
  OK(d.config.display.upsideDown);
  OK(d.screen() != shown);  // says it could not be saved
  d.canSave = true;
  d.tap(kRight, kRow2);
  d.tap(kRight, kRow2);
  OK(d.screen() == shown);
}

static void clumsyTaps() {
  Device d;
  const std::string live = d.screen();
  d.tap(160, 120);
  const std::string menu = d.screen();
  OK(!d.press(kRight, kRow2));  // a bounce chooses nothing
  OK(d.screen() == menu);
  d.tap(kRight, kWifi);
  const std::string settings = d.screen();
  OK(!d.press(kRight, kWifi));
  OK(d.wifiSetups == 0 && d.screen() == settings);
  d.tap(kRight, kWifi);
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
  screenSettings();
<<<<<<< HEAD
  screensPerSource();
=======
>>>>>>> origin/main
  displaySettings();
  clumsyTaps();
  welcome();
  printf("%d checks, %d failed\n", checks, failures);
  return failures != 0;
}
