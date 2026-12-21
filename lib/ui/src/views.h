#pragma once
#include <LovyanGFX.hpp>
#include <string>
#include <vector>

#include "config.h"
#include "model.h"
#include "scheduler.h"

// Everything needed to draw one frame. The views hold no state, so the same frame can be drawn in
// horizontal bands: the Cheap Yellow Display has too little memory for a full-screen buffer.
struct Frame {
  View view = View::Clock;
  const Snapshot* data = nullptr;
  std::string time;     // "20:41", empty until the time is known
  std::string date;     // "Mon 21 Dec"
  std::string status;   // a problem or hint shown along the bottom; empty for none
  int rows = 0;         // rows of a table; 0 = as many as fit
  uint32_t now = 0;     // device millis()
};

struct MenuItem {
  std::string text;
  bool selected = false;
};

struct Menu {
  std::string title;
  int columns = 1;
  std::vector<MenuItem> items;
};

// The views in the order of the menu, which has Automatic and Settings after them.
const std::vector<View>& menuViews();
Menu viewMenu(const Scheduler& s);
// The profiles, then WiFi setup and Back.
Menu settingsMenu(const std::string& address, const std::string& network, const Config& c);

// Draws the part of a w x h screen that starts at line `top` into g.
void drawFrame(LovyanGFX& g, int w, int h, int top, const Frame& f);
// A few centred lines, the first one large.
void drawMessage(LovyanGFX& g, int w, int h, int top, const std::vector<std::string>& lines);
void drawMenu(LovyanGFX& g, int w, int h, int top, const Menu& menu);
// What the start-up screens say. Kept here so the images in docs/images show the real words.
std::vector<std::string> connectingLines();
std::vector<std::string> setupLines(const std::string& portalName);
std::vector<std::string> connectedLines(const std::string& address);
// The menu item at x, y, or -1 for the title bar, which closes the menu, and empty space.
int menuItemAt(int w, int h, const Menu& menu, int x, int y);
