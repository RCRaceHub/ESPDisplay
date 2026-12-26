// Draws every view to PNG files with the same code the device runs, so a layout can be checked
// without the hardware. Run with: make images
// Every screen and state the device can show belongs here; docs/manual/screens.md shows the results.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>

#include "app.h"
#include "follower.h"
#include "mock/card.h"
#include "mock/readings.h"
#include "rcresults.h"
#include "rctc.h"
#include "views.h"

static std::string fixture(const char* name) {
  std::ifstream f(std::string(FIXTURES "/") + name);
  return std::string(std::istreambuf_iterator<char>(f), {});
}

// The Cheap Yellow Display's size goes in the docs; the larger one only checks that layouts scale.
static void savePng(const std::string& name, int w, int h, LGFX_Sprite& full) {
  size_t len = 0;
  void* png = full.createPng(&len, 0, 0, w, h);
  std::string path = w == 320 ? "docs/images/" + name + ".png" : "build/preview/" + name + "-large.png";
  std::ofstream(path, std::ios::binary).write((const char*)png, len);
  free(png);
}

template <class Draw>
static void save(const std::string& name, int w, int h, Draw draw) {
  LGFX_Sprite full, band;
  full.setColorDepth(16);
  full.createSprite(w, h);
  band.setColorDepth(16);
  band.createSprite(w, 40);
  for (int top = 0; top < h; top += 40) {  // in bands, as on the device
    draw(band, top);
    band.pushSprite(&full, 0, top);
  }
  savePng(name, w, h, full);
}

// The Picture screen, drawn by App itself, with these files as the card.
static void savePicture(const std::string& name, int w, int h, const mock::Card& card, const std::string& status, bool starting) {
  LGFX_Sprite full;
  full.setColorDepth(16);
  full.createSprite(w, h);
  Config c = defaultConfig();
  c.profiles[0].views = {View::Picture};
  App app(full, {nullptr, nullptr, [] { return std::string(); }, [] { return std::string(); }, [](tm& t) {
                   t = {};
                   t.tm_hour = 20;
                   t.tm_min = 41;
                   return true;
                 }, card.reader()});
  app.begin();
  app.setConfig(c, 0);
  Snapshot s;
  s.event = "Glasgow RC";
  if (starting) {
    app.startPicture(connectingLines()[1]);
  } else {
    app.touch(true, 10, 100, 1000);  // chosen from the menu, so that it says when there is none
    app.touch(false, 0, 0, 1100);
    const Menu menu = makeMenu(Page::Views, c, Scheduler(), "", "");
    for (int at = 2 * h - 1; at > 0; at--) {  // both columns
      const int x = at % 2 ? 10 : w - 10, y = at / 2, item = menuItemAt(w, h, menu, x, y);
      if (item < 0 || menu.items[item].action != Action::ShowView || menu.items[item].arg != (int)View::Picture) continue;
      app.touch(true, x, y, 2000);
      app.touch(false, 0, 0, 2100);
      break;
    }
    app.draw(s, status, 2200);
  }
  savePng(name, w, h, full);
}

static Snapshot rcResults(const char* page) {
  Snapshot s;
  rcresults::parseRace(fixture("race.html"), s);
  rcresults::parseLive(fixture(page), 0, s);
  return s;
}

static std::string replaced(std::string page, const std::string& from, const std::string& to) {
  size_t at = page.find(from);
  if (at == std::string::npos) fprintf(stderr, "Not in the page: %s\n", from.c_str()), exit(1);
  return page.replace(at, from.size(), to);
}

// The race list as the follower makes it, with `live` as the live page (RC-Results) or no list of races (RCTC).
static Snapshot myRaces(const std::string& racer, const std::string& live, bool rctcList = false, const char* transponders = "") {
  Profile p;
  p.meetingId = 1;
  p.rctcUrl = "http://rctc";
  if (live.empty()) p.source = Source::Rctc;
  Outside outside{[&](const std::string& url, std::string& body, const char*) {
                    auto is = [&](const char* part) { return url.find(part) != std::string::npos; };
                    body = is("LiveRace")             ? live
                           : is("MeetingSummary")     ? fixture("meeting.html")
                           : is("listingId=128541")   ? replaced(fixture("heat-list.html"), "Number\"><text >0", "Number\"><text >7654321")
                           : is("listingId=128620")   ? fixture("final-list.html")
                           : is("now-next")           ? fixture("now-next.json")
                           : is("live-timing")        ? fixture("live-timing.json")
                           : is("clock")              ? fixture("clock.json")
                           : is("ticker")             ? fixture("ticker.json")
                           : is("public") && rctcList ? fixture("event-races.json")
                                                      : "";
                    return !body.empty();
                  },
                  [] { return 0u; }, [](tm&) { return false; },
                  [&](const std::string& url, const std::function<void(const char*, size_t)>& use) {
                    std::string body;
                    bool ok = outside.get(url, body, nullptr);
                    use(body.data(), body.size());
                    return ok;
                  }};
  Follower f(p, outside);
  f.need.set((size_t)View::MyRaces);
  f.racer = racer;
  f.transponders = transponders;
  f.step();
  return f.data;
}

static void screens(int w, int h) {
  const Snapshot racing = rcResults("live-racing.html"), waiting = rcResults("live-countdown.html"),
                 grid = rcResults("live-red.html"), nothing;
  Snapshot rctcRace;
  rctc::Races ids;
  rctc::parseNowNext(fixture("now-next.json"), ids, rctcRace);
  rctc::parseLive(fixture("live-timing.json"), rctcRace);
  rctc::parseClock(fixture("clock.json"), 0, rctcRace);
  Snapshot stopped = rctcRace;
  stopped.phase = Phase::Stopped;
  stopped.clock.direction = 0;

  // As the follower puts them together.
  auto listing = [](const char* file) {
    std::vector<Table> tables;
    rcresults::parseListing(fixture(file), tables);
    return tables;
  };
  auto heats = listing("heat-list.html");
  Snapshot byRounds = racing, byBest = racing, rctcLists = rctcRace;
  byRounds.current.className = "MicroB";
  byRounds.qualifying = std::make_shared<const std::vector<Table>>(listing("qualifying-rounds.html"));
  byBest.qualifying = std::make_shared<const std::vector<Table>>(listing("qualifying-ftq.html"));
  byBest.current.className = "Tamiya Truck";
  byRounds.drivers = heats[0].rows;
  byRounds.driversRace = {"Race 1 of 3", heats[0].name, "Qualifying, round 2"};
  rctc::parseLiveQualifying(fixture("live-qualifying.json"), rctcLists);
  bool open = false;
  rctc::parseTicker(fixture("ticker.json"), rctcLists, open);
  rctcLists.driversRace = rctcLists.next;

  Snapshot noLaps = rctcRace;
  noLaps.live.clear();

  std::string racer;
  bool timeKnown = true;
  uint32_t shownMs = 0;
  DisplayOptions options;
  tm local = {};  // Monday 21 December, 20:41:20
  local.tm_hour = 20;
  local.tm_min = 41;
  local.tm_sec = 20;
  local.tm_mday = 21;
  local.tm_mon = 11;
  local.tm_wday = 1;
  auto view = [&](const char* name, View v, const Snapshot& s, const char* status = "") {
    Frame f;
    f.view = v;
    f.data = &s;
    if (timeKnown) f.setTime(local, options);
    f.status = status;
    f.racer = racer;
    f.shownMs = shownMs;
    save(name, w, h, [&](LovyanGFX& g, int top) { drawFrame(g, w, h, top, f); });
  };
  auto during = [&](const char* page, const char* round, const char* race) {
    return replaced(replaced(replaced(fixture(page), "Round 3 (of 4) - Finals", round), "Race 5 (of 6)", race), "Festive Team - B Final", "MicroB");
  };
  const std::string countdown = replaced(replaced(replaced(fixture("live-countdown.html"), "Round 1 (of 1)", "Round 2 (of 4)"),
                                                  "Race 3 (of 6)", "Race 3 (of 3)"), "GT12", "MicroB"),
                    on1 = during("live-racing.html", "Round 2 (of 4) - Qualifying", "Race 1 (of 3)"),
                    on3 = during("live-racing.html", "Round 2 (of 4) - Qualifying", "Race 3 (of 3)"),
                    onLast = during("live-racing.html", "Round 4 (of 4) - Qualifying", "Race 3 (of 3)");
  auto races = [&](const char* name, const char* who, const std::string& page, bool rctcList = false, const char* transponders = "") {
    racer = who;
    view(name, View::MyRaces, myRaces(racer, page, rctcList, transponders));
    racer = "";
  };
  races("my-races", "Gus Example", countdown);
  races("my-races-soon", "Gus Example", on3);
  races("my-races-next", "Gus Example", on1);
  races("my-races-now", "Alex Example", on1);
  races("my-races-finals", "Hal Example", onLast);
  {
    racer = "Hal Example";
    Snapshot s = myRaces(racer, onLast, false, "");
    std::vector<ComingRace> longer = *s.coming;
    for (ComingRace& r : longer)
      if (r.className.compare(0, 6, "MicroB") == 0) r.className.replace(0, 6, &r == &longer.back() ? "Touring Car Stock" : "2wd Buggy");
    s.coming = std::make_shared<const std::vector<ComingRace>>(longer);
    view("my-races-long-names", View::MyRaces, s);
    racer = "";
  }
  races("my-races-moving-up", "Hal Example",
        replaced(replaced(replaced(fixture("live-finished.html"), "Round 2 (of 2)", "Round 1 (of 2)"),
                          "Race 3 (of 3) - MicroB - B Final", "Race 2 (of 3) - MicroB - C Final"), "Alex Example", "Hal Example"));
  races("my-races-not-listed", "Nobody Listed", on1);
  races("my-races-no-name", "", on1);
  races("my-races-other-transponder", "Alex Example", countdown, false, "1234567");
  races("my-races-other-name", "Alec Example", countdown, false, "7654321");
  races("my-races-rctc", "Hal Fixture", "");
  races("my-races-rctc-list", "Lee Trial", "", true);
  // As after a restart with no WiFi: the time isn't known either.
  auto savedRaces = [&](const char* name, const char* who, const std::string& page, const char* transponders = "") {
    Snapshot s = myRaces(who, page, false, transponders);
    s.savedAt = local;
    s.phase = Phase::None;
    s.clock = RaceClock();
    racer = who;
    timeKnown = false;
    view(name, View::MyRaces, s, "No WiFi yet. To set it up, tap for Settings");
    timeKnown = true;
    racer = "";
  };
  savedRaces("my-races-saved", "Gus Example", countdown);
  savedRaces("my-races-saved-other-transponder", "Alex Example", countdown, "1234567");
  view("my-races-none", View::MyRaces, nothing);

  // In the order raced, with made-up results.
  auto day = [&](const char* name, const std::vector<DayRace>& races, const char* status = "") {
    Snapshot s = waiting;
    if (!races.empty()) s.day = std::make_shared<const std::vector<DayRace>>(races);
    view(name, View::MyDay, s, status);
  };
  auto ran = [](const char* round, const char* className, int pos, int laps, long totalMs, long bestMs) {
    DayRace r{round, className, {}, laps ? "" : "Did not start"};
    r.row.pos = pos;
    r.row.laps = laps;
    r.row.totalMs = totalMs;
    r.row.bestMs = bestMs;
    return r;
  };
  const std::vector<DayRace> rounds = {ran("Round 1", "MicroB", 4, 25, 304100, 11050), ran("Round 2", "MicroB", 3, 26, 309720, 10880),
                                       ran("Round 3", "MicroB", 2, 27, 311550, 10720)};
  day("my-day-no-name", rounds);
  racer = "Alex Example";
  day("my-day", rounds);
  day("my-day-first", {rounds[0]});
  std::vector<DayRace> two = {rounds[0], ran("Round 1", "GT12", 5, 21, 303400, 13980), rounds[1], ran("Round 2", "GT12", 6, 0, 0, 0),
                              rounds[2], ran("Round 3", "GT12", 4, 21, 306010, 14020)};
  day("my-day-two-classes", two);
  shownMs = kPageMs;
  day("my-day-two-classes-page-2", two);
  shownMs = 0;
  std::vector<DayRace> finals = {rounds[2], ran("Final 1", "MicroB", 1, 26, 303110, 10790), ran("Final 2", "MicroB", 5, 14, 171300, 10950)};
  finals[1].letter = finals[2].letter = "B";
  finals[2].note = "Did not finish";
  day("my-day-finals", finals);
  std::vector<DayRace> longer = {two[0], two[1], finals[1]};
  for (DayRace& r : longer)
    if (r.className == "MicroB") r.className = "2wd Buggy";
  day("my-day-long-names", longer);
  day("my-day-none", {});
  racer = "";
  // Read twice by the follower, a few laps apart, so that it has some to show.
  auto practice = [&](const char* name, const char* who, uint32_t turn, const std::string& page, const char* status = "") {
    Profile p;
    p.source = Source::Rctc;
    p.rctcUrl = "http://rctc";
    uint32_t at = 1000;
    std::string body;
    Outside outside{[&](const std::string& url, std::string& out, const char*) {
                      out = url.find("now-next") != std::string::npos ? "{\"eventId\":null}" : "";
                      return !out.empty();
                    },
                    [&] { return at; }, [](tm&) { return false; },
                    [&](const std::string&, const std::function<void(const char*, size_t)>& use) {
                      use(body.data(), body.size());
                      return true;
                    }};
    Follower f(p, outside);
    f.need.set((size_t)View::Practice);
    f.racer = racer = who;
    const std::string own = "\"laps\":36,\"bestLapMs\":14488,\"bestConsecutiveNMs\":73655,\"lastLapMs\":14602", last = "\"lastLapMs\":";
    const long laps[] = {14690, 15910, 14488, 14733, 14602};
    for (int i = 0; i < 5; i++, at += 3000) {
      body = page;
      if (page.find(own) != std::string::npos)
        body = replaced(page, own, "\"laps\":" + std::to_string(32 + i) + ",\"bestLapMs\":14488,\"bestConsecutiveNMs\":73655," + last + std::to_string(laps[i]));
      f.step();
    }
    shownMs = turn * kPageMs;
    view(name, View::Practice, f.data, status);
    shownMs = 0;
    racer = "";
  };
  const std::string cars = fixture("practice.json"), ended = replaced(cars, "RUNNING", "STOPPED");
  practice("practice", "Zoe Example", 0, cars);
  practice("practice-cars", "Zoe Example", 2, cars);
  practice("practice-not-listed", "Ira Stub", 0, cars);
  practice("practice-first-lap", "Hal Fixture", 0, cars);
  practice("practice-two-cars", "Zoe Example", 0, replaced(cars, "Casey Test", "Zoe Example"));
  practice("practice-ended", "", 0, ended);
  practice("practice-lost", "Zoe Example", 0, cars, "WiFi lost, reconnecting");
  view("practice-none", View::Practice, nothing);
  view("live-racing", View::Live, racing);
  view("live-grid", View::Live, grid);
  view("live-rctc", View::Live, rctcRace);
  view("live-rctc-stopped", View::Live, stopped);
  view("live-no-laps", View::Live, noLaps);
  view("now-next-racing", View::NowNext, racing);
  view("now-next-waiting", View::NowNext, waiting);
  view("last-result", View::LastResult, racing);
  view("clock", View::Clock, waiting);
  options.twelveHour = true;
  view("clock-12-hour", View::Clock, waiting);
  view("now-next-12-hour", View::NowNext, waiting);
  options = {};
  options.analogueClock = true;
  view("clock-analogue", View::Clock, waiting);
  const tm monday = local;
  local.tm_wday = 3;  // the longest names, with the least room
  local.tm_mday = 28;
  local.tm_mon = 8;
  view("clock-analogue-problem", View::Clock, waiting, "RC-Results not reachable");
  local = monday;
  options = {};
  view("live-finished", View::Live, rcResults("live-finished.html"));
  view("live-none", View::Live, nothing);
  view("now-next-none", View::NowNext, nothing);
  view("last-result-none", View::LastResult, nothing);
  view("qualifying-rounds", View::Qualifying, byRounds);
  view("qualifying-best", View::Qualifying, byBest);
  view("qualifying-rctc", View::Qualifying, rctcLists);
  view("qualifying-none", View::Qualifying, nothing);
  view("next-drivers", View::NextDrivers, byRounds);
  view("next-drivers-rctc", View::NextDrivers, rctcLists);
  view("next-drivers-none", View::NextDrivers, nothing);
  Snapshot evening = racing, justOn = racing;
  evening.weather = mockWeather(WeatherLog::kHistoryMs, 0).latest(0);
  justOn.weather = mockWeather(WeatherLog::kHistoryMs / 4, 0).latest(0);
  view("weather", View::Weather, evening);
  options.twelveHour = true;
  view("weather-12-hour", View::Weather, evening);
  options = {};
  view("weather-start", View::Weather, justOn);
  view("weather-message", View::Weather, evening, "No meeting on RC-Results today");
  view("weather-none", View::Weather, racing);

  const mock::Card both{{{"/logo.jpg", "tools/mock/card/logo.jpg"}, {"/picture.jpg", "tools/mock/card/picture.jpg"}}},
      logo{{{"/logo.jpg", "tools/mock/card/logo.jpg"}}}, progressive{{{"/logo.jpg", FIXTURES "/progressive.jpg"}}};
  savePicture("picture-start", w, h, both, "", true);
  savePicture("picture-logo", w, h, logo, "", false);
  savePicture("picture-not-reached", w, h, logo, "RC-Results not reachable", false);
  savePicture("picture", w, h, both, "", false);
  savePicture("picture-problem", w, h, both, "WiFi lost, reconnecting", false);
  savePicture("picture-none", w, h, {}, "", false);
  savePicture("picture-no-card", w, h, {{}, "No memory card"}, "", false);  // as in src/card.cpp
  savePicture("picture-progressive", w, h, progressive, "", false);

  // The status texts come from src/feed.cpp.
  view("loading", View::Clock, nothing, "Loading Glasgow RC");
  view("no-meeting", View::Clock, nothing, "No meeting on RC-Results today");
  view("error-wifi-lost", View::Live, racing, "WiFi lost, reconnecting");
  view("error-rc-results", View::NowNext, waiting, "RC-Results not reachable");
  view("error-rctc", View::Live, rctcRace, "RCTC not reachable at 192.168.1.50:8080");

  auto message = [&](const char* name, const std::vector<std::string>& lines) {
    save(name, w, h, [&](LovyanGFX& g, int top) { drawMessage(g, w, h, top, lines); });
  };
  message("wifi-setup", setupLines("RC-Display-Setup"));
  message("wifi-connecting", connectingLines());
  message("wifi-connected", connectedLines("http://192.168.1.77"));
  auto menu = [&](const char* name, const Menu& m) {
    save(name, w, h, [&](LovyanGFX& g, int top) { drawMenu(g, w, h, top, m); });
  };
  Config config = defaultConfig();
  Scheduler scheduler;
  auto page = [&](Page p) { return makeMenu(p, config, scheduler, "http://192.168.1.77", "Track WiFi"); };
  menu("menu", page(Page::Views));
  scheduler.choose(View::Live);
  menu("menu-chosen", page(Page::Views));
  menu("menu-settings", page(Page::Settings));
  config.active = 1;
  scheduler.automatic(0);
  menu("menu-rctc", page(Page::Views));
  scheduler.choose(View::Live);
  config.active = 0;
  menu("menu-profiles", page(Page::Profiles));
  menu("menu-screens", page(Page::Screens));
  menu("menu-display", page(Page::Display));
  menu("menu-settings-no-wifi", makeMenu(Page::Settings, config, scheduler, "", ""));
  menu("menu-card", page(Page::Card));
  const std::string running = "2026-12-23 14:37 945fdb8", newer = "2027-01-16 10:30 1a2b3c4";
  menu("update-found", updateMenu({newer, ""}, running));
  menu("update-same", updateMenu({running, ""}, running));
  menu("update-no-file", updateMenu({"", "rc-display.bin isn't on the card"}, running));
  menu("update-wrong-file", updateMenu({"", "That file isn't an update for this display"}, running));
  message("update-installing", installingLines(45));
  message("update-done", {"Updated", "Now on " + newer});
  message("update-undone", {"Update undone", "It stopped early or found no WiFi", "Back on " + running});
  message("update-failed", {"Not updated", "The file is damaged. Copy it again", "Still on " + running});
  menu("menu-card-save", page(Page::SaveToCard));
  menu("menu-card-load", page(Page::LoadFromCard));
  Menu saved = page(Page::Card);
  saved.title = "Settings saved to the card";
  menu("menu-card-saved", saved);
  config.display.pin = "1234";
  config.display.hostName = "glasgow-rc-daves-stand-2";  // as long as it can be
  menu("menu-settings-pin", page(Page::Settings));
  config.profiles[0].name = "Glasgow RC, club championship";
  for (const char* name : {"Phone hotspot", "Bury Metro", "Test"}) {
    config.profiles.push_back(config.profiles[0]);
    config.profiles.back().name = name;
  }
  menu("menu-profiles-many", page(Page::Profiles));
}

int main() {
  screens(320, 240);
  screens(800, 480);
}
