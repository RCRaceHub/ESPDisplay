#include "menu.h"

#include <algorithm>

namespace {

// What a tap steps through. The settings page takes any number.
const std::vector<int> kDwell = {5, 10, 15, 20, 30, 60};
const std::vector<int> kRows = {0, 3, 4, 5, 6};
const std::vector<int> kLed = {0, 10, 25, 50, 100};

const char* viewName(View v) {
  switch (v) {
    case View::Live: return "Live race";
    case View::NowNext: return "Now and next";
    case View::LastResult: return "Last result";
    case View::Qualifying: return "Qualifying";
    case View::NextDrivers: return "Next drivers";
    case View::MyRaces: return "My races";
    case View::MyDay: return "My day";
    case View::Clock: return "Clock";
    case View::Weather: return "Weather";
    case View::Picture: return "Picture";
    case View::Practice: return "Practice";
  }
  return "";
}

const char* onOff(bool on) { return on ? "On" : "Off"; }

MenuItem link(const char* text, Page page, const std::string& value = "") {
  return {text, Action::Open, (int)page, value};
}

// The next larger choice, or the first one after the largest.
int next(const std::vector<int>& choices, int value) {
  for (int c : choices)
    if (c > value) return c;
  return choices[0];
}

Menu views(const Profile& p, const Scheduler& s) {
  Menu m{"Choose a screen", 2, {}};
  for (View v : viewsFrom(p.source)) m.items.push_back({viewName(v), Action::ShowView, (int)v, "", s.isChosen(v)});
  if (canShow(p.source, View::Practice))
    m.items.push_back({viewName(View::Practice), Action::ShowView, (int)View::Practice, "", s.isChosen(View::Practice)});
  m.items.push_back({"Automatic", Action::Automatic, 0, "", s.isAutomatic()});
  m.items.push_back(link("Settings", Page::Settings));
  return m;
}

Menu profiles(const Config& c) {
  // Two columns when there are more than fit in a list with rows of a good size for a finger.
  Menu m{"Choose a profile", c.profiles.size() > 4 ? 2 : 1, {}};
  for (size_t i = 0; i < c.profiles.size(); i++)
    m.items.push_back({c.profiles[i].name, Action::UseProfile, (int)i, "", i == c.active});
  m.items.push_back(link("Back", Page::Settings));
  return m;
}

Menu screens(const Profile& p) {
  Menu m{"Automatic, for " + p.name, 2, {}};
  const std::vector<View> shown = p.shownViews();
  for (View v : viewsFrom(p.source)) {
    auto at = std::find(shown.begin(), shown.end(), v);
    bool on = at != shown.end();
    std::string place = on ? std::to_string(at - shown.begin() + 1) : "Off";
    m.items.push_back({viewName(v), Action::ToggleView, (int)v, place, on});
  }
  m.items.push_back({"Go to live race", Action::ToggleFollowRace, 0, onOff(p.followRace)});
  m.items.push_back({"Change after", Action::NextDwell, 0, std::to_string(p.dwellSec) + "s"});
  m.items.push_back({"Drivers listed", Action::NextRows, 0, p.rows ? std::to_string(p.rows) : "Fit"});
  m.items.push_back({"Logo in breaks", Action::ToggleLogoInBreaks, 0, onOff(p.logoInBreaks)});
  m.items.push_back(link("Back", Page::Settings));
  return m;
}

Menu display(const DisplayOptions& d) {
  return {"Brightness " + std::to_string(d.brightness) + "%",
          2,
          {{"Dimmer", Action::Dimmer},
           {"Brighter", Action::Brighter},
           {"Upside down", Action::ToggleUpsideDown, 0, onOff(d.upsideDown)},
           {"Invert colours", Action::ToggleInvert, 0, onOff(d.invertColours)},
           {"Analogue clock", Action::ToggleAnalogue, 0, onOff(d.analogueClock)},
           {"12-hour time", Action::ToggleTwelveHour, 0, onOff(d.twelveHour)},
           {"Time zone", Action::NextTimeZone, 0, timeZone(d.timeZone).name},
           {"Race light", Action::NextLed, 0, d.led > 0 ? std::to_string(d.led) + "%" : "Off"},
           link("Back", Page::Settings)}};
}

Menu card() {
  return {"Memory card", 1, {link("Save settings to the card", Page::SaveToCard), link("Load settings from the card", Page::LoadFromCard),
                             link("Update the display", Page::Update), link("Back", Page::Settings)}};
}

}  // namespace

Menu updateMenu(const CardUpdate& found, const std::string& running) {
  Menu m{"Update the display", 1, {}};
  if (found.problem.empty()) {
    // Back is first, so that a second tap on Look again can't install.
    m.items = {link("Back", Page::Card), {"Install", Action::InstallUpdate}};
    m.notes = {"On the card: " + found.version, found.version == running ? "The same as now" : "Now: " + running,
               "Takes about a minute. Settings are kept", "Leave the power on and the card in"};
  } else {
    m.items = {link("Look again", Page::Update), link("Back", Page::Card)};
    m.notes = {found.problem, "Now: " + running};
  }
  return m;
}

Menu makeMenu(Page page, const Config& c, const Scheduler& s, const std::string& address, const std::string& network) {
  switch (page) {
    case Page::Settings: {
      // With http:// in front, a longer name would have to be too small to read.
      const std::string site = (c.display.hostName.size() > 14 ? "" : "http://") + c.display.hostName + ".local";
      Menu m{address.empty() ? "No WiFi" : site,
             1,
             {link("Profile", Page::Profiles, c.profile().name), link("Screens", Page::Screens),
              link("Display", Page::Display), {"WiFi setup", Action::SetUpWifi}, link("Memory card", Page::Card)}};
      // For a forgotten one: whoever can touch the display may change it anyway.
      if (!c.display.pin.empty()) m.items.push_back({"Remove the settings page's PIN", Action::RemovePin});
      if (!address.empty()) m.subtitle = (address.find("http://") == 0 ? address.substr(7) : address) + "  on " + network;
      m.items.push_back(link("Back", Page::Views));
      return m;
    }
    case Page::Profiles: return profiles(c);
    case Page::Screens: return screens(c.profile());
    case Page::Display: return display(c.display);
    case Page::Card: return card();
    // Back comes first, so that tapping on in the same place saves or loads nothing.
    case Page::SaveToCard:
      return {"Save settings to the card?", 1, {link("Back", Page::Card), {"Save", Action::SaveSettings}},
              {"Replaces any settings saved on it before", "The file has your WiFi passwords in it,", "so keep the card safe"}};
    case Page::LoadFromCard:
      return {"Load settings from the card?", 1, {link("Back", Page::Card), {"Load", Action::LoadSettings}},
              {"Replaces the settings on this display", "WiFi networks are added to those it has"}};
    default: return views(c.profile(), s);
  }
}

bool applyChange(Config& c, const MenuItem& item) {
  Profile& p = c.profiles[c.active];
  int& brightness = c.display.brightness;
  switch (item.action) {
    case Action::UseProfile: {
      bool other = c.active != (size_t)item.arg;
      c.active = item.arg;
      return other;
    }
    case Action::ToggleView: {
      auto at = std::find(p.views.begin(), p.views.end(), (View)item.arg);
      if (at == p.views.end()) p.views.push_back((View)item.arg);
      else if (p.shownViews().size() > 1) p.views.erase(at);
      else return false;  // Automatic needs something to show
      return true;
    }
    case Action::ToggleFollowRace: p.followRace = !p.followRace; return true;
    case Action::ToggleLogoInBreaks: p.logoInBreaks = !p.logoInBreaks; return true;
    case Action::NextDwell: p.dwellSec = next(kDwell, p.dwellSec); return true;
    case Action::NextRows: p.rows = next(kRows, p.rows); return true;
    case Action::Dimmer: {
      int before = brightness;
      brightness = std::max(5, (brightness - 1) / 10 * 10);
      return brightness != before;
    }
    case Action::Brighter: {
      int before = brightness;
      brightness = std::min(100, brightness / 10 * 10 + 10);
      return brightness != before;
    }
    case Action::NextLed: c.display.led = next(kLed, c.display.led); return true;
    case Action::ToggleUpsideDown: c.display.upsideDown = !c.display.upsideDown; return true;
    case Action::ToggleInvert: c.display.invertColours = !c.display.invertColours; return true;
    case Action::ToggleAnalogue: c.display.analogueClock = !c.display.analogueClock; return true;
    case Action::ToggleTwelveHour: c.display.twelveHour = !c.display.twelveHour; return true;
    case Action::NextTimeZone: {
      size_t at = &timeZone(c.display.timeZone) - kTimeZones.data();
      c.display.timeZone = kTimeZones[(at + 1) % kTimeZones.size()].id;
      return true;
    }
    case Action::RemovePin: c.display.pin.clear(); return true;
    default: return false;
  }
}
