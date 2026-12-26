#pragma once
#include <LovyanGFX.hpp>
#include <ctime>
#include <functional>
#include <string>
#include <vector>

#include "config.h"
#include "menu.h"
#include "model.h"
#include "race_times.h"

constexpr uint32_t kPageMs = 5000;  // on each page of a long list

// Everything needed to draw one frame. The views hold no state, so the same frame can be drawn in
// horizontal bands: the Cheap Yellow Display has too little memory for a full-screen buffer.
struct Frame {
  View view = View::Clock;
  const Snapshot* data = nullptr;
  std::string time;     // "20:41" or "8:41", empty until the time is known
  std::string half;     // "am" or "pm", empty for 24-hour time
  tm local = {};        // the same time, for the Clock screen
  bool analogue = false;  // the Clock screen as a dial
  bool twelveHour = false;
  std::string status;   // a problem or hint shown along the bottom; empty for none
  std::vector<std::string> noPicture;  // why there is none, for the Picture screen; a heading and advice
  std::string racer;    // whose stand it is; empty for nobody
  int rows = 0;         // rows of a table; 0 = as many as fit
  uint32_t now = 0;     // device millis()
  uint32_t shownMs = 0;  // how long this view has been up, in all; long lists turn their pages by it

  void setTime(const tm& t, const DisplayOptions& d);
};

// What My races says at the top.
struct NextRace {
  std::string big, small;
  uint32_t colour;
  std::string at;     // the time it is likely to start, empty when not known
  std::string check;  // why it might be somebody else's, empty for no doubt
};
// `at` is the frame it goes in, whose clock is needed to say when.
NextRace nextRace(const Snapshot& s, const Frame* at = nullptr);

// Cut with ".." until it fits, before the end that says which final it is: "2wd Bug.. B Final".
std::string shorten(const std::string& s, const std::function<bool(const std::string&)>& fits);

// Draws the part of a w x h screen that starts at line `top` into g.
void drawFrame(LovyanGFX& g, int w, int h, int top, const Frame& f);
// A few centred lines, the first one large.
void drawMessage(LovyanGFX& g, int w, int h, int top, const std::vector<std::string>& lines);
// A strip along the bottom of a screen that is already drawn: a problem, or just news.
void drawStrip(LovyanGFX& g, int w, int h, const std::string& text, bool problem);
void drawMenu(LovyanGFX& g, int w, int h, int top, const Menu& menu);
// What the start-up screens say. Kept here so the images in docs/images show the real words.
std::vector<std::string> connectingLines();
std::vector<std::string> setupLines(const std::string& portalName);
std::vector<std::string> connectedLines(const std::string& address);
std::vector<std::string> installingLines(int percent);
// The menu item at x, y, or -1 for the title bar, which closes the menu, and empty space.
int menuItemAt(int w, int h, const Menu& menu, int x, int y);
