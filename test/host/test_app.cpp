// Taps through the menu with the device's own touch and drawing code, on a screen in memory.
// Run with: make test-app
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <new>
#include <thread>

#include "app.h"
#include "mock/card.h"
#include "race_light.h"
#include "rcresults.h"
#include "rctc.h"
#include "text.h"

static int checks = 0, failures = 0;
#define OK(x) \
  do { \
    checks++; \
    if (!(x)) { \
      failures++; \
      printf("%s:%d: %s\n", __FILE__, __LINE__, #x); \
    } \
  } while (0)

// Refuses large pieces of memory while it is set, as a display with little left does. Not in test_core, where
// the address sanitizer has its own.
static size_t largestPiece = SIZE_MAX;
__attribute__((noinline)) void* operator new(size_t size) {
  void* p = size > largestPiece ? nullptr : malloc(size ? size : 1);
  if (!p) throw std::bad_alloc();
  return p;
}
__attribute__((noinline)) void operator delete(void* p) noexcept { free(p); }
__attribute__((noinline)) void operator delete(void* p, size_t) noexcept { free(p); }

// Refuses the piece that drawing a picture needs, while it is set.
static bool noRoomToDraw = false;
extern "C" void* __real_malloc(size_t);
extern "C" void* __wrap_malloc(size_t size) { return noRoomToDraw && size == 4096 ? nullptr : __real_malloc(size); }

static void pagesWithoutRoom() {
  const std::string page = std::string(9000, 'y'), more(1000, 'x');
  Packed p;
  largestPiece = 4096;
  p.add(page.data(), page.size());
  const bool noRoom = p.noRoom && p.text.capacity() < 100;
  p.add(more.data(), more.size());  // the rest of the page still arrives
  const bool stays = p.noRoom && p.text.empty();
  largestPiece = SIZE_MAX;
  OK(noRoom && stays);
  // It takes little more than the page itself, not the double.
  Packed tight;
  largestPiece = 9000 + 4200;
  tight.add(page.data(), page.size());
  largestPiece = SIZE_MAX;
  OK(tight.text == page);
  Packed fits;
  fits.add(page.data(), page.size());
  OK(!fits.noRoom && !fits.text.empty());
  // The meeting page only leaves its links behind, however long the day.
  std::string day;
  for (int id = 1; id <= 500; id++) day += "<tr><td class=\"text-nowrap\"><a href=\"/Viewer/Main/RaceResult?raceId=" + std::to_string(id) + "\">Race</a></td></tr>";
  rcresults::MeetingPage links;
  largestPiece = 9000;
  links.add(day.data(), day.size());
  largestPiece = SIZE_MAX;
  OK(links.finished.size() == 500);
}

struct Device {
  LGFX_Sprite lcd;
  Config config = defaultConfig();
  Snapshot data;
  uint32_t now = 5000;
  int wifiSetups = 0, saves = 0;
  bool canSave = true;
  CardUpdate onCard;
  int looks = 0, installs = 0;
  bool timeKnown = false;
  uint32_t cardMs = 0;
  std::string cardUses, cardOutcome = "Loaded";
  tm time = {};
  mock::Card card;
  int reads = 0;  // of the card
  int readMs = 0;
  App app{lcd,
          {[this](const Config& c) {
             if (!canSave) return false;
             saves++;
             config = c;
             app.setConfig(c, now);
             return true;
           },
           [this] { wifiSetups++; }, [] { return std::string("http://192.168.1.77"); },
           [] { return std::string("Track WiFi"); }, [this](tm& t) {
             t = time;
             return timeKnown;
           },
           [this](auto& names, auto& use) {
             reads++;
             if (readMs) std::this_thread::sleep_for(std::chrono::milliseconds(readMs));
             return card.reader()(names, use);
           },
           [this] { cardUses += "save "; now += cardMs; return std::string("Saved"); }, [this] { cardUses += "load "; return cardOutcome; },
           [this] {
             looks++;
             now += cardMs;
             return onCard;
           },
           [this] { installs++; }, "now"}};

  Device() {
    lcd.setColorDepth(16);
    lcd.createSprite(320, 240);
    OK(app.begin());
    config.profiles[0].views = {View::NowNext, View::LastResult, View::Clock};
    config.profiles[0].followRace = true;
    app.setConfig(config, now);
    Row r;
    r.pos = 1;
    r.name = "Alex Example";
    data.phase = Phase::Racing;
    data.current.title = "Race 1";
    data.live = data.lastResult = {r};
    std::vector<Row> drivers;
    for (int i = 0; i < 9; i++) {
      r.name = "Driver " + std::to_string(i);
      drivers.push_back(r);
    }
    data.drivers = drivers;
    data.qualifying = std::make_shared<const std::vector<Table>>(std::vector<Table>{{0, "Buggy", data.drivers}, {0, "Truck", {r}}});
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

  // Taps the tile with this name, on the menu or another page that is open.
  void pick(const std::string& name, Page page = Page::Views) {
    const Menu menu = makeMenu(page, config, Scheduler(), "", "");
    for (int y = 239; y > 0; y--)
      for (int x : {80, 240}) {
        const int item = menuItemAt(320, 240, menu, x, y);
        if (item >= 0 && menu.items[item].text == name) return tap(x, y);
      }
    OK(false);
  }

  std::string screen(const std::string& status = "") {
    app.draw(data, status, now);
    size_t len = 0;
    void* png = lcd.createPng(&len, 0, 0, 320, 240);
    std::string s((char*)png, len);
    free(png);
    return s;
  }
};

// Middles of the tiles: on the menu, which has six rows, and on the Display page, which has five.
constexpr int kLeft = 80, kRight = 240, kView2 = 85, kView3 = 119, kView6 = 221;
constexpr int kRow1 = 54, kRow2 = 95, kRow3 = 136, kRow4 = 177;
// Middles of the rows of the Settings list.
constexpr int kProfile = 49, kScreens = 83, kDisplay = 117, kWifi = 151, kCard = 185, kBack = 219;

static void openSettings(Device& d, int row) {
  d.tap(160, 120);
  d.pick("Settings");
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

  const char* const names[] = {"My races", "My day", "Now and next", "Last result", "Qualifying", "Next drivers", "Clock", "Weather", "Picture"};
  std::string before = live;
  for (const char* name : names) {
    d.tap(160, 120);
    d.pick(name);
    std::string shown = d.screen();
    OK(shown != before && shown != menu);
    d.now += 600000;
    OK(d.screen() == shown);  // stays, though a race is on
    before = shown;
  }
  d.tap(160, 120);
  OK(d.screen() != menu);  // the chosen one is marked instead of Automatic
  d.pick("Automatic");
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
  d.pick("Settings");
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
  auto tile = [&](const char* name) { d.pick(name, Page::Screens); };
  tile("Live race");  // Live race goes last
  OK(p().views == (std::vector<View>{View::NowNext, View::LastResult, View::Clock, View::Live}));
  OK(d.screen() != before);  // still open, with the new value
  tile("Live race");
  OK(d.screen() == before);
  tile("Now and next");
  tile("Last result");
  int saves = d.saves;
  tile("Clock");  // the only one left stays
  OK(p().views == std::vector<View>{View::Clock} && d.saves == saves);
  tile("Go to live race");
  OK(!p().followRace);
  for (int want : {15, 20, 30, 60, 5}) {
    tile("Change after");
    OK(p().dwellSec == want);
  }
  for (int want : {3, 4, 5, 6, 0}) {
    tile("Drivers listed");
    OK(p().rows == want);
  }
  OK(!d.config.profiles[1].followRace && d.config.profiles[1].dwellSec == 10);  // the other profile is left alone
  tile("Logo in breaks");
  OK(!p().logoInBreaks);
  d.now += 15000;
  tile("Back");  // Back, as each tap starts the 20 seconds again
  d.now += 15000;
  d.tap(160, kDisplay);
  d.tap(kRight, kRow1);
  OK(d.config.display.brightness == 90);
}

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
  d.tap(kLeft, 134);  // of three rows; the third tile is now the clock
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

// A long order turns its pages, from the first each time it comes up. Only the class on track is shown.
static void pages() {
  Device d;
  auto choose = [&] {
    d.tap(160, 120);
    d.pick("Qualifying");
  };
  OK(d.app.needed() == Views(0b1011));  // the profile's three
  choose();
  OK(d.app.needed() == Views(0b10000));  // it stays, so only its data
  auto turn = [&] {
    d.now += 5000;
    return d.screen();
  };
  const std::string first = d.screen(), second = turn(), truck = turn();
  OK(first != second && second != truck && first != truck);
  OK(turn() == first);
  turn();
  d.tap(160, 120);
  d.pick("Next drivers");
  d.screen();
  choose();
  OK(d.screen() == first);
  d.data.current.className = "Truck - A Final";
  OK(d.screen() == turn());
  d.data.current.className = "Buggy";
  const std::string buggy = d.screen();
  OK(turn() != buggy && turn() == buggy);
  d.config.profiles[0].rows = 3;
  d.app.setConfig(d.config, d.now);
  OK(d.screen() != buggy);

  // In Automatic each showing carries on from the last, so every page comes up in time.
  Device a;
  a.data.phase = Phase::Waiting;
  a.config.profiles[0].views = {View::Qualifying, View::Clock};
  a.config.profiles[0].dwellSec = 5;
  a.app.setConfig(a.config, a.now);
  std::vector<std::string> seen;
  for (int i = 0; i < 6; i++, a.now += 5000) seen.push_back(a.screen());
  OK(seen[0] != seen[2] && seen[2] != seen[4] && seen[0] != seen[4]);
  OK(seen[1] == seen[3] && seen[3] == seen[5]);  // the clock

  // A class with an order for each heat shows them all, and no other class.
  Device h;
  Table one{0, "Truck, heat 1", h.data.live}, two{0, "Truck, heat 2", h.data.lastResult};
  h.data.current.className = "Truck";
  h.data.qualifying = std::make_shared<const std::vector<Table>>(std::vector<Table>{{0, "Buggy", h.data.drivers}, one, two});
  h.tap(160, 120);
  h.pick("Qualifying");
  const std::string heat1 = h.screen();
  h.now += 5000;
  OK(h.screen() != heat1);
  h.now += 5000;
  OK(h.screen() == heat1);
}

// The race on now and the next stay in place while the later ones take turns.
static void myRaces() {
  Device d;
  auto races = std::make_shared<std::vector<ComingRace>>();
  for (int i = 1; i <= 12; i++) races->push_back({"Race " + std::to_string(i), "Buggy", "Round 1", i == 1, true, false, false, ""});
  d.data.coming = races;
  d.data.notComing = "Finals not listed yet";
  d.data.racerFound = true;
  d.tap(160, 120);
  d.pick("My races");
  auto turn = [&] {
    d.now += 5000;
    return d.screen();
  };
  // Without a name there are 7 lines, so the last 10 races take two turns.
  const std::string first = d.screen(), second = turn();
  OK(first != second && turn() == first);
  d.config.display.racer = "Alex Example";
  d.app.setConfig(d.config, d.now);
  const std::string notIn = d.screen();
  std::vector<std::string> seen = {first, notIn};
  auto fresh = [&] {
    std::string s = d.screen();
    bool is = std::find(seen.begin(), seen.end(), s) == seen.end();
    seen.push_back(s);
    return is;
  };
  auto says = [&] { return nextRace(d.data).big; };
  OK(says() == "Finals not listed yet" && nextRace(d.data).small.empty());
  d.data.racerFound = false;
  OK(!nextRace(d.data).small.empty() && fresh());
  d.data.listedAs = "Alec Example";
  OK(nextRace(d.data).small == "Your transponder is listed for Alec Example" && fresh());
  // The race on now isn't one to wait for.
  const std::pair<int, const char*> waits[] = {{11, "10 races before you"}, {2, "1 race before you"}, {1, "You're next"}, {0, "You're racing now"}};
  for (auto& w : waits) {
    (*races)[w.first].mine = true;
    OK(says() == w.second && fresh());
  }
  OK(nextRace(d.data).small == "Race 1  Round 1  Buggy" && nextRace(d.data).check.empty());
  (*races)[0].otherTransponder = 1234567;
  OK(says() == "You're racing now" && nextRace(d.data).check == "Is this you? Transponder 1234567" && fresh());
  (*races)[0].otherTransponder = 0;
  (*races)[0].namesake = true;
  OK(nextRace(d.data).check == "Two drivers have this name" && fresh());
  (*races)[0].namesake = false;
  (*races)[0].mine = (*races)[1].mine = false;
  (*races)[1].maybe = true;
  OK(says() == "Next, if you move up" && fresh());
  (*races)[1].maybe = (*races)[2].mine = false;
  (*races)[0].maybe = true;
  OK(says() == "10 races before you");
  (*races)[0].maybe = false;
  (*races)[3].maybe = true;
  OK(says() == "2 races, if you move up" && fresh());
  // Nothing is racing: the first is the next, or on the grid.
  (*races)[0].onTrack = false;
  (*races)[0].mine = true;
  d.data.phase = Phase::Waiting;
  OK(says() == "You're next");
  d.data.phase = Phase::Grid;
  OK(says() == "On the grid now");
  races->clear();
  OK(fresh());
}

static void weather() {
  Device d;
  d.tap(160, 120);
  d.pick("Weather");
  const std::string none = d.screen();
  WeatherLog log;
  auto after = [&](uint32_t ms, float celsius) {
    d.now += ms;
    log.add({celsius, 60, 1000}, d.now);
    d.data.weather = log.latest(d.now);
    return d.screen();
  };
  const std::string first = after(0, 14);
  OK(first != none);
  OK(after(0, -10.5f) != first);  // the longest it has to fit
  for (int i = 0; i < 12; i++) after(WeatherLog::kEveryMs, 14 + i);
  const std::string hour = d.screen();
  d.now += 1000;
  d.data.weather = log.latest(d.now);
  OK(d.screen() == hour);
  OK(after(WeatherLog::kEveryMs, 20) != hour);
  d.data.weather = log.latest(d.now + 60000);
  OK(d.screen() == none);
}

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

// The LED needs the racer's races, whichever screen is up.
static void raceLightNeeds() {
  Device d;
  auto needs = [&](const char* racer, int led) {
    d.config.display.racer = racer;
    d.config.display.led = led;
    d.app.setConfig(d.config, d.now);
    return (bool)d.app.needed()[(size_t)View::MyRaces];
  };
  OK(needs("Alex Example", 50));
  OK(!needs("Alex Example", 0) && !needs("", 50));
  // And whether there is open practice, which it is off for.
  d.config.active = 1;
  needs("Alex Example", 50);
  d.tap(160, 120);
  d.pick("Clock");
  OK(d.app.needed()[(size_t)View::Practice]);
  needs("", 50);
  OK(!d.app.needed()[(size_t)View::Practice]);
}

// The two count the races each in their own way, so every list of four is tried on both.
static void raceLightAgreesWithMyRaces() {
  DisplayOptions d;
  d.racer = "Alex Example";
  d.led = 100;
  int wrong = 0;
  for (int list = 0; list < 5 * 5 * 5 * 5 * 2; list++) {
    std::vector<ComingRace> races(4);
    int left = list / 2;
    for (ComingRace& r : races) {
      const int kind = left % 5;  // somebody else's, theirs, theirs if they move up, and two doubts
      left /= 5;
      r.mine = kind == 1 || kind > 2;
      r.maybe = kind == 2;
      r.namesake = kind == 3;
      r.otherTransponder = kind == 4 ? 7654321 : 0;
    }
    races[0].onTrack = list % 2;
    Snapshot s;
    s.coming = std::make_shared<const std::vector<ComingRace>>(races);
    const NextRace up = nextRace(s);
    auto says = [&](const char* text) { return up.big.rfind(text, 0) == 0; };
    const Light expected = says("You're racing now") ? Light{0, 255, 0} : says("You're next") || says("Next, if") ? Light{255, 0, 0}
                           : says("1 race") ? Light{255, 80, 0} : Light();
    const bool doubt = !up.check.empty() || up.big.find("if you move up") != std::string::npos;
    if (!(raceLight(s, d, 0) == expected) || !(raceLight(s, d, 500) == (doubt ? Light() : expected))) wrong++;
  }
  OK(wrong == 0);
}

static void shortNames() {
  auto to = [](const char* name, size_t most) { return shorten(name, [=](const std::string& s) { return s.size() <= most; }); };
  OK(to("2wd Buggy B Final", 17) == "2wd Buggy B Final");
  OK(to("2wd Buggy B Final", 16) == "2wd Bu.. B Final");
  OK(to("Festive Team - B Final 2", 16) == "Fest.. B Final 2");
  OK(to("2wd Buggy B Final", 9) == "2wd Bug..");  // no room for more than the end
  OK(to("4wd Buggy Modified", 12) == "4wd Buggy ..");
  OK(to("B Final", 5) == "B F.." && to("Final", 4) == "Fi..");
}

// When the racer is up, from how long the races have been taking.
static void minutesToGo() {
  Snapshot s;
  std::vector<ComingRace> races(6);
  for (size_t i = 0; i < races.size(); i++) races[i].round = i < 4 ? "Round 1" : i == 4 ? "Round 2" : "Finals 1";
  Frame f;
  tm t = {};
  t.tm_hour = 23;
  t.tm_min = 41;
  f.setTime(t, DisplayOptions());
  f.now = 1000;
  s.starts = {8 * 60000, 1000 + 3 * 60000};
  auto up = [&](size_t mine) {
    std::vector<ComingRace> list = races;
    list[mine].mine = true;
    list[mine].car = "5";
    s.coming = std::make_shared<const std::vector<ComingRace>>(std::move(list));
    return nextRace(s, &f);
  };
  OK(up(0).big == "You're next, about 3 min" && up(0).small.find("Car 5") != std::string::npos);
  OK(up(1).big == "In about 10 minutes" && up(1).small == "  Round 1  Car 5  1 race before you" && up(1).at == "23:50");
  OK(up(3).big == "In about 25 minutes" && up(3).at == "00:05");
  OK(up(4).big == "In about 35 minutes");           // the next round follows on
  OK(up(5).big == "5 races before you");             // but there is a break before the finals
  s.starts.everyMs = 11 * 60000;
  OK(up(1).big == "In about 10 minutes" && up(1).at == "23:55");  // 14 minutes, down so as to be early
  s.starts.everyMs = 16 * 60000 - 1000;
  OK(up(1).big == "In about 15 minutes");
  s.starts.everyMs = 6 * 60000 + 59000;
  OK(up(1).big == "In about 9 minutes");  // and 59 seconds
  s.starts.everyMs = 14 * 60000;
  OK(up(4).big == "In about 55 minutes");  // 59
  s.starts.everyMs = 15 * 60000 + 15000;
  OK(up(4).big == "In about 1 h");  // 64
  s.starts.everyMs = 17 * 60000;
  OK(up(4).big == "In about 1 h 10 min");
  s.starts.everyMs = 8 * 60000;
  f.now += 2 * 60000;
  OK(up(1).big == "In about 9 minutes");
  f.now += 10 * 60000;  // the next one is late, so the time stands still
  OK(up(0).big == "You're next" && up(1).big == "In about 8 minutes");
  DisplayOptions options;
  options.twelveHour = true;
  f.setTime(t, options);
  OK(up(1).at == "11:49pm");
  f.time.clear();
  OK(up(1).at.empty() && up(1).big == "In about 8 minutes");
  OK(nextRace(s).big == "1 race before you");
  s.connected = false;  // the list stands still while the clock goes on
  OK(up(1).big == "1 race before you");
  s.connected = true;
  s.starts = {};
  OK(up(1).big == "1 race before you");
  s.starts = {8 * 60000, f.now};
  races[1].maybe = true;
  races[1].mine = false;
  s.coming = std::make_shared<const std::vector<ComingRace>>(races);
  OK(nextRace(s, &f).big == "1 race, if you move up");
}

static void myDay() {
  Device d;
  d.config.display.racer = "Alex Example";
  d.config.profiles[0].views = {View::MyDay};
  d.config.profiles[0].followRace = false;
  d.app.setConfig(d.config, d.now);
  const std::string clock = d.screen();  // nothing to show yet
  auto day = std::make_shared<std::vector<DayRace>>();
  std::vector<std::string> seen = {clock};
  auto fresh = [&] {
    d.data.day = std::make_shared<const std::vector<DayRace>>(*day);
    std::string s = d.screen();
    bool is = std::find(seen.begin(), seen.end(), s) == seen.end();
    seen.push_back(s);
    return is;
  };
  DayRace r{"Round 1", "GT12", {}, ""};
  r.row.pos = 2;
  r.row.laps = 20;
  r.row.totalMs = 300000;
  r.row.bestMs = 14000;
  day->push_back(r);
  OK(fresh());
  day->push_back({"Round 2", "GT12", {}, "Did not start"});
  OK(fresh());
  r.note = "Did not finish";
  day->push_back(r);
  OK(fresh());
  day->back().note.clear();
  OK(fresh());
  day->back().letter = "B";
  OK(fresh());
  for (const char* round : {"", "Final"}) {  // a source that says less
    r.round = round;
    r.className = "2wd";
    day->push_back(r);
    OK(fresh());
  }
}

static void practice() {
  Device d;
  d.config.active = 1;  // RCTC
  d.config.display.racer = "Alex Example";
  d.app.setConfig(d.config, d.now);
  const Menu menu = makeMenu(Page::Views, d.config, Scheduler(), "", "");
  OK(menu.items[10].text == "Practice" && menu.items.size() == 13);
  for (const MenuItem& i : makeMenu(Page::Screens, d.config, Scheduler(), "", "").items) OK(i.text != "Practice");
  d.data.phase = Phase::None;
  auto p = std::make_shared<Practice>();
  p->running = true;
  for (int i = 1; i <= 9; i++) p->rows.push_back({"Car " + std::to_string(i), 9, 14000 + i, 14000 + i, 0, 1});
  p->rows[3].name = "Alex Example";
  p->own = 3;
  p->recent = {14004, 0, 75123};
  const std::string before = d.screen();
  d.data.practice = p;
  // Theirs for two turns, then a page of the list for one. It has two.
  std::vector<std::string> turns;
  for (int i = 0; i < 9; i++, d.now += 5000) turns.push_back(d.screen());
  OK(turns[0] != before && turns[0] == turns[1] && turns[0] != turns[2] && turns[0] == turns[3]);
  OK(turns[5] != turns[2] && turns[5] != turns[0] && turns[8] == turns[2]);
  p->own = -1;
  p->rows.clear();
  OK(d.screen() != turns[0]);
}

// 60 cars, with no piece of memory left that would hold the whole answer.
static void practiceInLittleRoom() {
  std::string page = "{\"status\":\"RUNNING\",\"sessionName\":\"Morning\",\"bestLapN\":5,\"rows\":[";
  for (int i = 1; i <= 60; i++)
    page += std::string(i > 1 ? "," : "") + "{\"position\":" + std::to_string(i) + ",\"name\":\"Somebody With A Longname " + std::to_string(i) +
            "\",\"laps\":100,\"bestLapMs\":14000,\"bestConsecutiveNMs\":72000,\"lastLapMs\":15000,\"runs\":4}";
  page += "]}";
  std::shared_ptr<Practice> p;
  rctc::PracticeReader reader;
  largestPiece = 6000;  // the rows are half as large on the board
  bool ok = true;
  try {
    reader.add(page.data(), page.size());
    ok = reader.finish(p);
  } catch (const std::bad_alloc&) {
    ok = false;
  }
  largestPiece = SIZE_MAX;
  OK(page.size() > 8192 && ok && p && p->rows.size() == 60);
}

static void clockStyles() {
  auto at = [](int hour, int minute, bool twelveHour) {
    tm t = {};
    t.tm_hour = hour;
    t.tm_min = minute;
    DisplayOptions d;
    d.twelveHour = twelveHour;
    Frame f;
    f.setTime(t, d);
    return f.time + f.half;
  };
  OK(at(0, 5, false) == "00:05" && at(0, 5, true) == "12:05am");
  OK(at(9, 30, false) == "09:30" && at(9, 30, true) == "9:30am");
  OK(at(12, 0, false) == "12:00" && at(12, 0, true) == "12:00pm");
  OK(at(20, 41, false) == "20:41" && at(20, 41, true) == "8:41pm");

  Device d;
  auto choose = [&](int x) {
    openSettings(d, kDisplay);
    d.tap(x, kRow3);
    d.tap(300, 10);  // Close
    return d.screen();
  };
  d.tap(160, 120);
  d.pick("Clock");
  const std::string unknown = d.screen();
  OK(choose(kLeft) == unknown);  // no hands until the time is known
  OK(d.config.display.analogueClock);
  d.timeKnown = true;
  d.time.tm_hour = 20;
  d.time.tm_mday = 21;
  const std::string dial = d.screen();
  d.time.tm_sec = 1;
  OK(d.screen() != dial);  // the second hand
  d.time.tm_sec = 0;
  d.time.tm_hour = 8;
  OK(d.screen() != dial);  // 08:00 in the corner
  d.time.tm_hour = 20;
  const std::string dial12 = choose(kRight);
  OK(d.config.display.twelveHour && dial12 != dial);
  const std::string figures12 = choose(kLeft), figures = choose(kRight);
  OK(!d.config.display.twelveHour && !d.config.display.analogueClock);
  OK(figures12 != dial12 && figures != figures12 && figures != dial);
  OK(choose(kLeft) == dial);

  openSettings(d, kDisplay);
  for (const char* zone : {"Europe/Berlin", "Europe/Helsinki", "Europe/London"}) {
    d.tap(kLeft, kRow4);
    OK(d.config.display.timeZone == zone);
  }
  for (int percent : {100, 0, 10, 25, 50}) {
    d.tap(kRight, kRow4);
    OK(d.config.display.led == percent);
  }
  d.tap(300, 10);
  // The menu can take away the settings page's PIN, and only offers to when there is one.
  d.config.display.pin = "2468";
  d.app.setConfig(d.config, d.now);
  openSettings(d, 48 + 29 * 5);
  OK(d.config.display.pin.empty());
  d.tap(300, 10);

  // The choice of 12 or 24 hours shows in the corner of a race screen too.
  d.tap(160, 120);
  d.pick("My races");
  const std::string live = d.screen();
  OK(choose(kRight) != live);
}

static void updating() {
  Device d;
  constexpr int kUpdate = 137;
  const std::string live = d.screen();
  d.onCard = {"", "No memory card"};
  openSettings(d, kCard);
  const std::string card = d.screen();
  OK(d.looks == 0);
  d.tap(160, kUpdate);
  const std::string none = d.screen();
  OK(d.looks == 1 && none != card);
  d.onCard = {"newer", ""};
  d.tap(160, 54);  // Look again, not Install
  const std::string found = d.screen();
  OK(d.looks == 2 && d.installs == 0 && found != none);
  d.now += 1000;
  OK(d.screen() == found && d.looks == 2);  // the card is read only when asked
  d.tap(160, 54);  // Back
  OK(d.screen() == card && d.installs == 0);
  d.onCard.version = "now";
  d.tap(160, kUpdate);
  OK(d.screen() != found);  // says that it's the same one
  d.tap(160, 200);  // on the notes: closes
  OK(d.installs == 0 && d.screen() == live);
  openSettings(d, kCard);
  d.tap(160, kUpdate);
  d.screen();
  d.tap(160, 95);  // Install
  OK(d.installs == 1 && d.saves == 0);

  // Reading a slow card doesn't use up the time in which a second tap is ignored.
  Device slow;
  openSettings(slow, kCard);
  slow.cardMs = 25000;
  slow.onCard = {"newer", ""};
  slow.tap(160, kUpdate);
  const std::string page = slow.screen();
  OK(!slow.press(160, 95) && slow.installs == 0 && slow.screen() == page);
}

static void memoryCard() {
  Device d;
  constexpr int kSave = 54, kLoad = 95, kCardBack = 179, kYes = 95, kNo = 54;
  openSettings(d, kCard);
  const std::string card = d.screen();
  // Both ask first, as each replaces something.
  d.tap(160, kSave);
  const std::string sure = d.screen();
  OK(sure != card && d.cardUses.empty());
  d.tap(160, kNo);
  OK(d.screen() == card && d.cardUses.empty());
  d.tap(160, kSave);
  d.tap(160, kYes);
  OK(d.cardUses == "save ");
  const std::string saved = d.screen();
  OK(saved != card);  // says how it went
  d.tap(160, kLoad);
  OK(d.screen() != sure && d.cardUses == "save ");
  d.tap(160, kYes);
  OK(d.cardUses == "save load " && d.screen() != saved);
  const std::string loaded = d.screen();
  d.cardOutcome = "No memory card";
  d.tap(160, kLoad);
  d.tap(160, kYes);
  OK(d.screen() != loaded && d.screen() != card);
  d.tap(160, kCardBack);
  d.tap(160, kCard);
  OK(d.screen() == card);  // the message has gone
  OK(d.saves == 0);

  // A slow card: a tap right after it is still ignored, and there is time to read how it went.
  d.tap(160, kSave);
  d.cardMs = 25000;
  d.tap(160, kYes);
  const std::string slow = d.screen();
  OK(slow == saved);
  OK(!d.press(160, kSave) && d.screen() == saved);
  d.now += 15000;
  OK(d.screen() == saved);
  // Tapping on and on in one place never saves or loads.
  d.cardUses.clear();
  for (int i = 0; i < 6; i++) d.tap(160, kSave);
  OK(d.cardUses.empty());
}

static void clumsyTaps() {
  Device d;
  constexpr int kBoth = kView6;  // on Settings in the menu, and on Back in Settings
  const std::string live = d.screen();
  d.tap(160, 120);
  const std::string menu = d.screen();
  OK(!d.press(kRight, kView3));  // a bounce chooses nothing
  OK(d.screen() == menu);
  d.tap(kRight, kBoth);
  const std::string settings = d.screen();
  OK(!d.press(kRight, kBoth));
  OK(d.screen() == settings);
  d.tap(kRight, kBoth);
  OK(d.screen() == menu);
  d.tap(kRight, kBoth);
  OK(!d.press(kLeft, kWifi));  // which would restart the display
  OK(d.wifiSetups == 0 && d.screen() == settings);
  d.tap(kRight, kBoth);

  d.now += 500;
  OK(d.press(kRight, kView3, 2000));  // a long press counts once
  OK(d.screen() != live && d.screen() != menu);

  // Just past the edge is still the tile there.
  const std::string clock = d.screen();
  d.tap(160, 120);
  d.tap(-10, kView2);
  OK(d.screen() == live);
  d.tap(160, 120);
  d.tap(330, kView3);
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

// Races kept from before a restart: nothing is counted, as there is no telling which have been run.
static void savedRaces() {
  Snapshot s;
  s.savedAt.tm_mday = 23;
  ComingRace now, next, later;
  now.title = "Race 1";
  next.title = "Race 2";
  later.title = "Race 3";
  now.round = next.round = later.round = "Round 1";
  now.onTrack = now.mine = later.mine = true;
  later.car = "4";
  auto up = [&](std::vector<ComingRace> races) {
    s.coming = std::make_shared<const std::vector<ComingRace>>(std::move(races));
    return nextRace(s);
  };
  OK(up({now, next, later}).big == "Race 3  Round 1" && up({now, next, later}).small == "Your next when saved  Car 4");
  OK(up({now, next}).big == "Race 1  Round 1" && up({now, next}).small == "On track when saved");
  later.mine = false;
  later.maybe = true;
  OK(up({next, later}).small == "If you move up  Car 4");
  later.otherTransponder = 1234567;
  OK(up({next, later}).small == "Is this you? Transponder 1234567");
  s.notComing = "Not in the races listed";
  OK(up({next}).big == s.notComing);

  Scheduler scheduler;
  Config c = defaultConfig();
  Menu m = makeMenu(Page::Settings, c, scheduler, "", "");
  OK(m.title == "No WiFi" && m.subtitle.empty());
  c.display.hostName = "daves-stand";
  m = makeMenu(Page::Settings, c, scheduler, "http://192.168.1.77", "Track WiFi");
  OK(m.title == "http://daves-stand.local" && m.subtitle == "192.168.1.77  on Track WiFi");
  c.display.hostName = "glasgow-rc-daves-stand-2";
  OK(makeMenu(Page::Settings, c, scheduler, "http://192.168.1.77", "Track WiFi").title == "glasgow-rc-daves-stand-2.local");

  // A change that can't be saved says so in place of both addresses.
  Device d;
  d.config.display.pin = "1234";
  d.app.setConfig(d.config, d.now);
  d.canSave = false;
  openSettings(d, 193);  // Remove the PIN, of seven rows
  const std::string shown = d.screen();
  m = makeMenu(Page::Settings, d.config, scheduler, "http://192.168.1.77", "Track WiFi");
  m.title = "Could not save that change";
  m.subtitle.clear();
  drawMenu(d.lcd, 320, 240, 0, m);
  size_t len = 0;
  void* png = d.lcd.createPng(&len, 0, 0, 320, 240);
  OK(shown == std::string((char*)png, len));
  free(png);
}

static void picture() {
  const char *kLogo = "tools/mock/card/logo.jpg", *kMap = "tools/mock/card/picture.jpg";
  auto choose = [](Device& d) {
    d.tap(160, 120);
    d.pick("Picture");
  };
  Device d;
  d.card.files["/logo.jpg"] = kLogo;
  choose(d);
  const std::string logo = d.screen();
  OK(d.reads == 1);
  d.now += 1000;
  OK(d.screen() == logo && d.reads == 1);  // drawn once, not four times a second
  const std::string lost = d.screen("WiFi lost");
  OK(lost != logo && d.reads == 1);
  OK(d.screen("RCTC not reachable") != lost && d.reads == 1);
  OK(d.screen() == logo && d.reads == 2);  // what was under the strip is back
  d.tap(160, 120);
  OK(d.screen() != logo);
  d.tap(300, 10);
  OK(d.screen() == logo && d.reads == 3);
  d.app.setConfig(d.config, d.now);  // the screen may have been turned over
  OK(d.screen() == logo && d.reads == 4);
  d.card.files["/picture.jpg"] = kMap;
  choose(d);
  OK(d.screen() != logo);

  // Chosen with no card: it says so, and finds one that is put in.
  Device n;
  choose(n);
  const std::string none = n.screen();
  OK(n.reads == 1);
  n.now += 4000;
  OK(n.screen() == none && n.reads == 1);
  n.card.files["/logo.jpg"] = kLogo;
  n.now += 2000;  // reading takes some of it
  OK(n.screen() == logo && n.reads == 2);

  n.now += 1000;
  n.card.problem = "Can't read the card";
  choose(n);
  OK(n.screen() != none && n.screen() != logo);

  // Each file that can't be drawn says something of its own.
  std::vector<std::string> seen = {none, logo};
  for (const char* file : {"progressive.jpg", "too-large.jpg", "cmyk.jpg", "meeting.html", "cut-short.jpg"}) {
    Device bad;
    bad.card.files["/logo.jpg"] = std::string(FIXTURES "/") + file;
    choose(bad);
    std::string s = bad.screen();
    OK(std::find(seen.begin(), seen.end(), s) == seen.end());
    seen.push_back(s);
    OK(!bad.app.startPicture("Connecting"));
  }

  // Smaller ones go in the middle, and larger ones are made to fit.
  auto pixel = [](Device& p, int x, int y) { return p.lcd.readPixel(x, y); };
  Device grey;
  grey.card.files["/logo.jpg"] = FIXTURES "/small-grey.jpg";
  choose(grey);
  grey.screen();
  OK(pixel(grey, 105, 120) == 0 && pixel(grey, 115, 95) != 0 && pixel(grey, 205, 145) != 0 && pixel(grey, 215, 120) == 0);
  Device wide;  // 640 x 300, so 320 x 150
  wide.card.files["/logo.jpg"] = FIXTURES "/wide.jpg";
  choose(wide);
  wide.screen();
  OK(pixel(wide, 5, 40) == 0 && pixel(wide, 160, 200) == 0);
  bool top = false, bottom = false;
  for (int x = 0; x < 320; x++) top |= pixel(wide, x, 47) != 0, bottom |= pixel(wide, x, 192) != 0;
  OK(top && bottom);

  Device odd;
  odd.screen();
  odd.card.files["/logo.jpg"] = FIXTURES "/odd-size.jpg";
  choose(odd);
  odd.screen();
  int stale = 0;  // neither the picture nor black
  for (int px = 0; px < 320 * 240; px++) {
    auto c = odd.lcd.readPixelRGB(px % 320, px / 320);
    stale += !(c.r > 225 && c.g > 225 && c.b > 225) && (c.r || c.g || c.b);
  }
  OK(stale == 0);

  // With no logo to start with, Automatic still comes to picture.jpg in its turn. A problem goes over it.
  Device m;
  m.card.files["/picture.jpg"] = kMap;
  m.data.phase = Phase::Waiting;
  m.config.profiles[0].views = {View::Picture, View::Clock};
  m.app.setConfig(m.config, m.now);
  OK(!m.app.startPicture("Connecting"));
  const std::string map = m.screen();
  OK(m.reads == 2);
  OK(m.screen("WiFi lost") != map && m.reads == 2);
  OK(m.screen() == map && m.reads == 3);
  m.card.files.clear();
  OK(m.screen() == map);  // stays until its turn is over
  m.now += 10000;
  const std::string only = m.screen();
  m.now += 10000;
  OK(only != map && m.screen() == only);

  // Automatic skips it without a picture, and looks again only now and then.
  Device a;
  a.data.phase = Phase::Waiting;
  a.config.profiles[0].views = {View::Clock, View::Picture};
  a.config.profiles[0].dwellSec = 10;
  a.app.setConfig(a.config, a.now);
  const std::string clock = a.screen();
  for (int i = 0; i < 5; i++) {
    a.now += 10000;
    OK(a.screen() == clock);
  }
  OK(a.reads == 1);
  a.card.files["/logo.jpg"] = kLogo;
  bool shown = false;
  for (int i = 0; i < 4; i++) {
    a.now += 10000;
    shown |= a.screen() == logo;
  }
  OK(shown);

  Device s;
  OK(!s.app.startPicture("Connecting"));
  s.card.files["/picture.jpg"] = kMap;
  OK(!s.app.startPicture("Connecting"));  // only the logo is for starting up
  s.card.files["/logo.jpg"] = kLogo;
  OK(s.app.startPicture("Connecting"));
}

// Automatic shows the logo while there is no racing, and a tap brings the screens back for a while.
static void logoInBreaks() {
  Device d;
  d.card.files["/logo.jpg"] = "tools/mock/card/logo.jpg";
  d.card.files["/picture.jpg"] = "tools/mock/card/picture.jpg";
  d.tap(160, 120);
  d.pick("Picture");
  const std::string map = d.screen();
  d.card.files.erase("/picture.jpg");
  d.tap(160, 120);
  d.pick("Picture");
  const std::string logo = d.screen();
  OK(logo != map);
  d.card.files["/picture.jpg"] = "tools/mock/card/picture.jpg";
  d.config.profiles[0].views = {View::NowNext, View::Clock};
  d.app.setConfig(d.config, d.now);
  d.tap(160, 120);
  d.pick("Automatic");
  d.data.event = "Club round 3";
  d.data.phase = Phase::Waiting;
  const std::string first = d.screen();
  OK(first != logo);
  auto wait = [&](int seconds, const std::string& status = "") {
    std::string s;
    for (int i = 0; i < seconds; i++) {
      d.now += 1000;
      s = d.screen(status);
    }
    return s;
  };
  int reads = d.reads;
  OK(wait(290) != logo && d.reads == reads);
  OK(wait(20) == logo && d.reads <= reads + 2);  // the logo, though there is a picture.jpg
  OK(wait(300) == logo && d.reads <= reads + 3);  // only now and then a look for other logos
  OK(wait(1, "Slow") != logo);
  OK(wait(1) == logo);
  d.tap(160, 120);
  OK(d.screen() == first);  // not the menu, and from the first screen
  OK(wait(290) != logo);
  OK(wait(20) == logo);
  d.data.phase = Phase::Racing;
  d.config.profiles[0].followRace = false;
  OK(wait(1) != logo);
  d.data.phase = Phase::Waiting;
  OK(wait(1) == first);
  d.tap(160, 120);  // the menu again
  OK(d.screen() != first);
  d.tap(300, 10);

  // Without one the screens carry on in turn, and the card is looked at only now and then.
  d.card.files.clear();
  reads = d.reads;
  std::vector<std::string> seen;
  for (int i = 0; i < 1200; i++) {
    const std::string s = wait(1);
    if (std::find(seen.begin(), seen.end(), s) == seen.end()) seen.push_back(s);
  }
  OK(seen.size() == 2 && d.reads >= reads + 3 && d.reads <= reads + 4);
}

// The settings page has changed the pictures on the card.
static void newPictures() {
  const char *kLogo = "tools/mock/card/logo.jpg", *kMap = "tools/mock/card/picture.jpg";
  Device d;
  d.tap(160, 120);
  d.pick("Picture");
  const std::string none = d.screen();
  const int reads = d.reads;
  d.card.files["/picture.jpg"] = kMap;
  d.app.picturesChanged();
  const std::string map = d.screen();
  OK(map != none && d.reads == reads + 1);  // at once, not at the next look
  d.card.files["/picture.jpg"] = kLogo;
  OK(d.screen() == map);
  d.app.picturesChanged();
  const std::string logo = d.screen();
  OK(logo != map && logo != none);
  d.card.files.clear();
  d.app.picturesChanged();
  OK(d.screen() == none);

  // The first logo comes up in the break that is on.
  Device b;
  b.app.setConfig(b.config, b.now);
  b.data.event = "Club round 3";
  b.data.phase = Phase::Waiting;
  b.screen();
  b.now += 5 * 60000 + 1000;
  OK(b.screen() != logo);
  b.card.files["/logo.jpg"] = kLogo;
  b.app.picturesChanged();
  OK(b.screen() == logo);
}

// Several logos take turns in a break.
static void severalLogos() {
  const char *kA = "tools/mock/card/logo.jpg", *kB = "tools/mock/card/picture.jpg", *kC = FIXTURES "/wide.jpg";
  auto picture = [](const char* file) {  // as it looks on screen
    Device d;
    d.card.files["/picture.jpg"] = file;
    d.tap(160, 120);
    d.pick("Picture");
    return d.screen();
  };
  const std::string a = picture(kA), b = picture(kB), c = picture(kC);
  auto inBreak = [](Device& d) {
    d.config.profiles[0].dwellSec = 10;
    d.app.setConfig(d.config, d.now);
    d.data.event = "Club round 3";
    d.data.phase = Phase::Waiting;
    d.screen();
    d.now += 5 * 60000;
  };
  auto turns = [&](Device& d, int count) {  // which come up, and that each stays for its 10 seconds
    std::string seen;
    for (int i = 0; i < count; i++) {
      const std::string s = d.screen();
      seen += s == a ? 'a' : s == b ? 'b' : s == c ? 'c' : '-';
      const int reads = d.reads;
      d.now += 9000;
      OK(d.screen() == s && d.reads == reads);
      d.now += 1100;  // reading them takes some of it
    }
    return seen;
  };
  Device three;
  three.card.files = {{"/logo.jpg", kA}, {"/logo2.jpg", kB}, {"/logo4.jpg", kC}};
  OK(three.app.startPicture("Connecting"));
  inBreak(three);
  OK(turns(three, 7) == "abcabca");
  three.tap(160, 120);
  OK(three.screen() != b);  // back to the screens, whichever logo was up
  three.now += 5 * 60000;
  OK(turns(three, 2) == "bc");
  // The same with no meeting, sooner.
  Device none;
  none.card.files = three.card.files;
  none.config.profiles[0].dwellSec = 10;
  none.app.setConfig(none.config, none.now);
  none.data = Snapshot();
  const std::string clock = none.screen();
  none.now += 59000;
  OK(none.screen() == clock);
  none.now += 1000;
  OK(turns(none, 4) == "abca");
  none.data.noneToday = true;
  const std::string status = "No meeting on RC-Results today";
  const std::string logo = none.screen(status);
  OK(logo == a || logo == b || logo == c);  // that isn't a problem, so it doesn't go over the logo
  none.data.connected = false;
  OK(none.screen("WiFi lost, reconnecting") != logo);
  none.data.connected = true;
  none.tap(160, 120);
  OK(none.screen(status) != clock);  // but over the clock it does
  none.now += 60000;
  OK(none.screen(status) == a || none.screen(status) == b || none.screen(status) == c);
  none.data = Snapshot();
  none.data.event = "Club round 3";  // one is found
  none.data.phase = Phase::Waiting;
  OK(none.screen() != a && none.screen() != b && none.screen() != c);
  // A problem along the bottom, which goes again.
  OK(three.screen("Slow") != a);
  OK(turns(three, 3).find('-') == std::string::npos);

  // One that can't be shown is left out, wherever it is.
  for (const char* bad : {"progressive.jpg", "cut-short.jpg"}) {
    Device d;
    d.card.files = {{"/logo.jpg", std::string(FIXTURES "/") + bad}, {"/logo2.jpg", kA}, {"/logo3.jpg", std::string(FIXTURES "/") + bad}, {"/logo4.jpg", kB}};
    inBreak(d);
    OK(turns(d, 4) == "abab");
    d.card.files = {{"/logo2.jpg", kA}, {"/logo3.jpg", std::string(FIXTURES "/") + bad}};
    OK(turns(d, 3) == "aaa");
    d.card.files.erase("/logo2.jpg");
    d.now += 5 * 60000;
    // The last one stays up, unless a damaged one was drawn over it.
    OK(turns(d, 1) == (std::string(bad) == "cut-short.jpg" ? "-" : "a"));

    // The only one there is, so it is found twice. A card that takes long over it isn't asked again.
    Device only;
    only.card.files = {{"/logo.jpg", std::string(FIXTURES "/") + bad}};
    inBreak(only);
    int before = only.reads;
    only.screen();
    OK(only.reads == before + 2);
    only.now += 5 * 60000 + 1000;
    only.readMs = 1100;
    before = only.reads;
    only.screen();
    OK(only.reads == before + 1);
  }

  // With no room to draw the next one, or a card that can't be read for a moment, the one on screen stays a minute more.
  for (bool memory : {true, false}) {
    Device d;
    d.card.files = {{"/logo.jpg", kA}, {"/logo2.jpg", kB}};
    inBreak(d);
    OK(turns(d, 1) == "a");
    if (memory) noRoomToDraw = true;
    else d.card.problem = "Can't read the card";
    const int before = d.reads;
    OK(d.screen() == a && d.reads == before + 1);
    noRoomToDraw = false;
    d.card.problem.clear();
    d.now += 59000;
    OK(d.screen() == a && d.reads == before + 1);
    d.now += 2000;
    OK(turns(d, 2) == "ba");
  }

  // A problem that lasts doesn't have the only one drawn again and again.
  Device strip;
  strip.card.files = {{"/logo.jpg", kA}};
  inBreak(strip);
  const std::string slow = strip.screen("Slow");
  const int drawn = strip.reads;
  for (int i = 0; i < 25; i++, strip.now += 10000) OK(strip.screen("Slow") == slow);
  OK(strip.reads == drawn + 1);

  // The only one is looked for again now and then, not drawn again. It stays when the card goes.
  Device one;
  one.card.files = {{"/logo2.jpg", kB}};
  inBreak(one);
  OK(turns(one, 1) == "b");
  int reads = one.reads;
  for (int i = 0; i < 28; i++) {
    OK(one.screen() == b);
    one.now += 10000;
  }
  OK(one.reads == reads + 1);
  one.card.problem = "No memory card";
  one.now += 60000;
  OK(one.screen() == b && one.reads == reads + 2);
  one.card.problem.clear();
  one.card.files["/logo3.jpg"] = kA;
  one.now += 5 * 60000;
  OK(one.screen() == a);
}

// Running out of memory halfway through a drawing, here for a name in it, doesn't leave the screen held.
static void drawingWithoutRoom() {
  Device d;
  d.data.current.className = std::string(200, 'x');
  const std::string before = d.screen();
  const uint32_t holds = d.lcd.getStartCount();
  bool ran = false;
  largestPiece = 100;
  try {
    d.app.draw(d.data, "", d.now);
  } catch (const std::bad_alloc&) {
    ran = true;
  }
  largestPiece = SIZE_MAX;
  OK(ran);
  OK(d.lcd.getStartCount() == holds);
  OK(d.screen() == before);
}

int main() {
  savedRaces();
  picture();
  logoInBreaks();
  severalLogos();
  newPictures();
  views();
  settings();
  screenSettings();
  screensPerSource();
  pages();
  myRaces();
  weather();
  displaySettings();
  clockStyles();
  pagesWithoutRoom();
  drawingWithoutRoom();
  raceLightNeeds();
  raceLightAgreesWithMyRaces();
  shortNames();
  minutesToGo();
  myDay();
  practice();
  practiceInLittleRoom();
  updating();
  memoryCard();
  clumsyTaps();
  welcome();
  printf("%d checks, %d failed\n", checks, failures);
  return failures != 0;
}
