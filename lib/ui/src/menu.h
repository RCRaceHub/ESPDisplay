#pragma once
#include <string>
#include <vector>

#include "config.h"
#include "firmware_file.h"
#include "scheduler.h"

// What the touch menu offers, and what each choice does to the settings.
enum class Page { None, Views, Settings, Profiles, Screens, Display, Card, SaveToCard, LoadFromCard, Update };

enum class Action {
  Open,       // arg: a Page
  ShowView,   // arg: a View
  Automatic,
  SetUpWifi,
  SaveSettings,
  LoadSettings,
  InstallUpdate,
  // These change the settings; see applyChange.
  UseProfile,  // arg: its index
  ToggleView,  // arg: a View
  ToggleFollowRace,
  ToggleLogoInBreaks,
  NextDwell,
  NextRows,
  Dimmer,
  Brighter,
  NextLed,
  ToggleUpsideDown,
  ToggleInvert,
  ToggleAnalogue,
  ToggleTwelveHour,
  NextTimeZone,
  RemovePin,
};

struct MenuItem {
  std::string text;
  Action action;
  int arg = 0;
  std::string value = "";  // shown at the right
  bool selected = false;
};

struct Menu {
  std::string title;
  int columns = 1;
  std::vector<MenuItem> items;
  std::vector<std::string> notes = {};  // under the items; only for one column
  std::string subtitle = "";            // under the title
};

// `address` is the numeric one, for devices that can't open the display's name.
Menu makeMenu(Page page, const Config& c, const Scheduler& s, const std::string& address, const std::string& network);
// What the memory card holds for a display that runs `running`.
Menu updateMenu(const CardUpdate& found, const std::string& running);
// False when the item leaves the settings as they are.
bool applyChange(Config& c, const MenuItem& item);
