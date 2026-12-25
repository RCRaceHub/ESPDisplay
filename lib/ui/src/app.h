#pragma once
#include <LovyanGFX.hpp>
#include <ctime>
#include <functional>
#include <string>

#include "config.h"
#include "picture.h"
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
    // Opens the first of these files that is on the card. Otherwise says what is wrong with the card, or
    // nothing when it only has none of them.
    std::function<std::string(const std::vector<const char*>& names, const std::function<void(const char* name, lgfx::DataWrapper& file)>& use)>
        readPicture;
    // Both say how it went.
    std::function<std::string()> saveToCard = {};
    std::function<std::string()> loadFromCard = {};
    std::function<CardUpdate()> findUpdate = {};  // on the memory card
    std::function<void()> installUpdate = {};
    std::string version = "";  // running now
  };

  App(LovyanGFX& lcd, const Hooks& hooks) : lcd_(lcd), band_(&lcd), hooks_(hooks) {}

  bool begin();  // false when there isn't enough memory
  // The start-up picture, with `text` along the bottom. False when there is none that can be shown.
  bool startPicture(const std::string& text);
  void message(const std::vector<std::string>& lines);
  void welcome(uint32_t now) {
    welcoming_ = true;
    welcomeUntil_ = now + 6000;
  }
  void setConfig(Config c, uint32_t now);  // as feed::setConfig, only making the copy can run out of memory
  void picturesChanged();  // on the memory card; reads them again
  // Call often. True when something changed and the screen should be drawn at once.
  bool touch(bool pressed, int x, int y, uint32_t now);
  Views needed() const;  // to read data for
  void draw(const Snapshot& data, const std::string& status, uint32_t now);

 private:
  // One that is read from the memory card, the first of these files that is there.
  struct Picture {
    std::vector<const char*> names;
    std::string found = {};  // the one of them that was there at the last try
    bool busy = false;       // then, with too little memory for it
    bool touched = false;    // then, what was on screen before
    std::vector<std::string> problem = {};  // why the last try failed; empty when it didn't
    uint32_t triedAt = 0, tookMs = 0;
    // A faulty card can take seconds, so it isn't tried again soon.
    bool resting(uint32_t retryMs, uint32_t now) const { return !problem.empty() && now - triedAt < retryMs + tookMs; }
  };
  // Leaves the screen alone when the first one there is `drawn`, which is on it already.
  bool readPicture(Picture& p, const std::string& drawn = "");
  bool showPicture(const std::string& status, uint32_t now);
  bool showLogo(const std::string& status, uint32_t now);
  bool nextLogo(std::string drawn);
  template <class Draw>
  void show(Draw draw);
  Menu menu() const;
  void afterWait(uint32_t now);
  void open(Page page, uint32_t now);
  void choose(const MenuItem& item, uint32_t now);

  LovyanGFX& lcd_;
  LGFX_Sprite band_;
  Hooks hooks_;
  Config config_;
  Scheduler scheduler_;
  Snapshot data_;
  View view_ = View::Clock;  // on screen, since viewSince_
  uint32_t viewSince_ = 0;
  uint32_t shownMs_[Views().size()] = {};  // each view, before this time; whole pages, so the next one follows on
  Page page_ = Page::None;
  uint32_t openedAt_ = 0;
  CardUpdate update_;  // found when its page was opened
  bool waited_ = false;  // the last choice may have taken a while
  std::string outcome_;  // of the last thing chosen from the menu, instead of its title
  bool welcoming_ = false;
  uint32_t welcomeUntil_ = 0;
  // The names Windows and phones give a JPG. A card's names are the same in capitals.
  // The first one at start-up. In breaks they take turns: the names go round, so that the next one is always in front.
  Picture logo_{{"/logo.jpg", "/logo.jpeg", "/logo2.jpg", "/logo2.jpeg", "/logo3.jpg", "/logo3.jpeg", "/logo4.jpg", "/logo4.jpeg"}};
  std::string logoOnScreen_;
  uint32_t logoForMs_ = 0;  // until it is another one's turn
  Picture picture_{{"/picture.jpg", "/picture.jpeg", "/logo.jpg", "/logo.jpeg"}};  // for the Picture screen
  const Picture* pictureUp_ = nullptr;  // on screen now, with pictureStatus_ along the bottom
  std::string pictureStatus_;
  bool down_ = false;
  bool ignored_ = false;  // this press came too soon after the last tap
  uint32_t tappedAt_ = 0;
  uint32_t lastSeen_ = 0;
  int lastX_ = 0;
  int lastY_ = 0;
};
