// Draws every view to PNG files with the same code the device runs, so a layout can be checked
// without the hardware. Run with: make preview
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
static void save(const char* name, int w, int h, Draw draw) {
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
  char path[128];
  snprintf(path, sizeof path, "build/preview/%s-%dx%d.png", name, w, h);
  std::ofstream(path, std::ios::binary).write((const char*)png, len);
  free(png);
}

static void views(int w, int h) {
  Snapshot rcr, wait, rctcData;
  rcresults::parseRace(fixture("race.html"), rcr);
  rcresults::parseLive(fixture("live-racing.html"), 0, rcr);
  rcresults::parseRace(fixture("race.html"), wait);
  rcresults::parseLive(fixture("live-countdown.html"), 0, wait);
  rctc::Races ids;
  rctc::parseNowNext(fixture("now-next.json"), ids, rctcData);
  rctc::parseLive(fixture("live-timing.json"), rctcData);
  rctc::parseClock(fixture("clock.json"), 0, rctcData);
  auto shot = [&](const char* name, View v, const Snapshot& s, const char* status = "") {
    Frame f;
    f.view = v;
    f.data = &s;
    f.time = "20:41";
    f.date = "Monday 21 December";
    f.status = status;
    save(name, w, h, [&](LovyanGFX& g, int top) { drawFrame(g, w, h, top, f); });
  };
  shot("clock", View::Clock, rcr);
  shot("now-next-racing", View::NowNext, rcr);
  shot("now-next-waiting", View::NowNext, wait);
  shot("live-rc-results", View::Live, rcr);
  shot("live-rctc", View::Live, rctcData, "RCTC not reachable at 192.168.1.50:8080");
  shot("last-result", View::LastResult, rcr);
  save("setup", w, h, [&](LovyanGFX& g, int top) {
    drawMessage(g, w, h, top, {"WiFi setup", "On your phone, join", "RC-Display-Setup", "then pick your WiFi"});
  });
  save("menu", w, h, [&](LovyanGFX& g, int top) {
    drawMenu(g, w, h, top, "http://192.168.1.77  on Track WiFi",
             {{"Glasgow RC", true}, {"RCTC", false}, {"WiFi setup", false}, {"Close", false}});
  });
}

int main() {
  views(320, 240);
  views(800, 480);
}
