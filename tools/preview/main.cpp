// Draws every view to PNG files with the same code the device runs, so a layout can be checked
// without the hardware. Run with: make images
// Every screen and state the device can show belongs here; docs/screens.md shows the results.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>

#include "rcresults.h"
#include "rctc.h"
#include "views.h"

static std::string fixture(const char* name) {
  std::ifstream f(std::string(FIXTURES "/") + name);
  return std::string(std::istreambuf_iterator<char>(f), {});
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
  size_t len = 0;
  void* png = full.createPng(&len, 0, 0, w, h);
  // The Cheap Yellow Display's size goes in the docs; the larger one only checks that layouts scale.
  std::string path = w == 320 ? "docs/images/" + name + ".png" : "build/preview/" + name + "-large.png";
  std::ofstream(path, std::ios::binary).write((const char*)png, len);
  free(png);
}

static Snapshot rcResults(const char* page) {
  Snapshot s;
  rcresults::parseRace(fixture("race.html"), s);
  rcresults::parseLive(fixture(page), 0, s);
  return s;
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

  Snapshot noLaps = rctcRace;
  noLaps.live.clear();

  auto view = [&](const char* name, View v, const Snapshot& s, const char* status = "") {
    Frame f;
    f.view = v;
    f.data = &s;
    f.time = "20:41";
    f.date = "Monday 21 December";
    f.status = status;
    save(name, w, h, [&](LovyanGFX& g, int top) { drawFrame(g, w, h, top, f); });
  };
  view("live-racing", View::Live, racing);
  view("live-grid", View::Live, grid);
  view("live-rctc", View::Live, rctcRace);
  view("live-rctc-stopped", View::Live, stopped);
  view("live-no-laps", View::Live, noLaps);
  view("now-next-racing", View::NowNext, racing);
  view("now-next-waiting", View::NowNext, waiting);
  view("last-result", View::LastResult, racing);
  view("clock", View::Clock, waiting);
  view("live-none", View::Live, nothing);
  view("now-next-none", View::NowNext, nothing);
  view("last-result-none", View::LastResult, nothing);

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
  // The menus are built in lib/ui/src/app.cpp.
  auto menu = [&](const char* name, const Menu& m) {
    save(name, w, h, [&](LovyanGFX& g, int top) { drawMenu(g, w, h, top, m); });
  };
  auto views = [](int chosen) {
    Menu m{"Choose a screen", 2, {}};
    for (const char* name : {"Live race", "Now and next", "Last result", "Clock", "Automatic", "Settings"})
      m.items.push_back({name, (int)m.items.size() == chosen});
    return m;
  };
  menu("menu", views(4));
  menu("menu-chosen", views(0));
  menu("menu-settings", {"http://192.168.1.77  on Track WiFi", 1,
                         {{"Glasgow RC", true}, {"RCTC", false}, {"WiFi setup", false}, {"Back", false}}});
}

int main() {
  screens(320, 240);
  screens(800, 480);
}
