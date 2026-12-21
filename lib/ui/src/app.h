#pragma once
#include <LovyanGFX.hpp>
#include <ctime>
#include <functional>
#include <string>

#include "config.h"
#include "scheduler.h"
#include "views.h"

// What the screen shows and how it reacts to touch. Shared by the device and the simulator.
class App {
 public:
  struct Hooks {
    std::function<bool(const Config&)> useConfig;  // saves and applies new settings
    std::function<void()> setupWifi;
    std::function<std::string()> address;  // of the settings page
    std::function<std::string()> network;
    std::function<bool(tm&)> localTime;
  };

  App(LovyanGFX& lcd, const Hooks& hooks) : lcd_(lcd), band_(&lcd), hooks_(hooks) {}

  bool begin();  // false when there isn't enough memory
  void message(const std::vector<std::string>& lines);
  void welcome(uint32_t now) { welcomeUntil_ = now + 6000; }
  void setConfig(const Config& c, uint32_t now);
  // Call often. True when something changed and the screen should be drawn at once.
  bool touch(bool pressed, int y, uint32_t now);
  void draw(const Snapshot& data, const std::string& status, uint32_t now);

 private:
  template <class Draw>
  void show(Draw draw);
  std::vector<MenuItem> menuItems() const;
  void choose(int item);

  LovyanGFX& lcd_;
  LGFX_Sprite band_;
  Hooks hooks_;
  Config config_;
  Scheduler scheduler_;
  Snapshot data_;
  bool menuOpen_ = false;
  uint32_t menuAt_ = 0;
  uint32_t welcomeUntil_ = 0;
  bool down_ = false;
  bool used_ = false;
  uint32_t downAt_ = 0;
  uint32_t lastSeen_ = 0;
  int lastY_ = 0;
};
