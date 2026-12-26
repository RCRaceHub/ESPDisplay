#pragma once
#include <bitset>
#include <string>
#include <vector>

enum class View { Clock, NowNext, Live, LastResult, Qualifying, NextDrivers, Weather, MyRaces, Picture, Practice, MyDay };
using Views = std::bitset<11>;  // by View
enum class Source { RcResults, Rctc };

const char* viewId(View v);
// The screens each source has the data for that Automatic can step through, in the order they are offered.
// src/page.html has the same lists. Practice isn't in them: it comes up by itself, or from the menu.
// Tests change them, to try a source that lacks a screen.
std::vector<View>& viewsFrom(Source s);
bool canShow(Source s, View v);

struct Profile {
  std::string name = "New profile";
  Source source = Source::RcResults;
  long venueId = 0;       // RC-Results
  long meetingId = 0;     // RC-Results; 0 = find today's meeting
  std::string siteUrl;    // RC-Results; empty = the real site, else a mock race day (see dev.py mock)
  std::string rctcUrl;    // RCTC, e.g. http://192.168.1.50:8080
  long eventId = 0;       // RCTC; 0 = the event that is on
  // May hold screens the source can't show, kept for when the source is changed back.
  std::vector<View> views = {View::NowNext, View::LastResult, View::Clock};
  bool followRace = true;  // go to the live race while one is on
  bool logoInBreaks = true;  // logo.jpg from the memory card, while no race is on or about to start, or with no meeting
  int dwellSec = 10;
  int rows = 0;  // 0 = as many as fit

  std::vector<View> shownViews() const;  // `views` without the ones the source can't show
};

struct TimeZone {
  const char* id;     // in the settings file
  const char* name;   // on the touch menu
  const char* rules;  // when the clocks change, as the C library reads them
};
// src/page.html has the same list.
extern const std::vector<TimeZone> kTimeZones;
const TimeZone& timeZone(const std::string& id);  // the first one for an unknown id

struct WifiNetwork {
  std::string ssid;
  std::string password;
};

// About the board and its stand, whichever profile is in use.
struct DisplayOptions {
  std::string racer;           // whose stand it is, as the race lists name them; empty = nobody
  std::string transponders;    // the racer's transponder numbers, separated by anything but digits
  int brightness = 80;         // percent
  int led = 50;                // percent, for the light that tells when the racer is up; 0 = off
  bool upsideDown = false;     // for a stand that holds the board the other way up
  bool invertColours = false;  // some versions of the board show a negative without it
  bool analogueClock = false;  // the Clock screen as a dial
  bool twelveHour = false;     // the time as 8:41 pm, on every screen
  std::string timeZone = "Europe/London";  // one of kTimeZones
  std::string hostName = "rc-display";     // the settings page is at http://<this>.local
  std::string pin;             // 4 to 8 digits, needed to change settings from the settings page; empty = none
};

// Of the profiles and of the networks. More could take all the memory at every start.
constexpr size_t kMostSaved = 20;

struct Config {
  std::vector<WifiNetwork> networks;  // tried in order
  std::vector<Profile> profiles;
  size_t active = 0;
  DisplayOptions display;

  const Profile& profile() const { return profiles[active]; }
};

Config defaultConfig();
// Whether both read the same race data, so what has been read already can stay on screen.
bool sameSource(const Profile& a, const Profile& b);
// The settings file, described in docs/manual/settings-file.md. Files from before it had a version are read too.
// Always leaves at least one profile and every value in range. False when it isn't valid JSON.
// A network with no "password" key keeps the one `previous` has for it, and so does a display with no "pin".
// Only the first kMostSaved profiles and networks are read, and `leftOut` tells if there were more.
bool configFromJson(const std::string& json, const Config& previous, Config& out, bool* leftOut = nullptr);
// The same for a file on the memory card, saved here or on another display or written by hand. False too when it has no
// proper list of profiles, and `out` is then left alone. Its networks are added to those in `current`, and its passwords
// used, except for the network that is `joined` now, so that the display can still be reached.
bool configFromBackup(const std::string& json, const Config& current, const std::string& joined, Config& out);
// Passwords and the PIN are written only for storage and the memory card, never for the settings page or its
// download. The page is told "pinSet" when there is a PIN. Empty when there isn't enough memory.
std::string configToJson(const Config& c, bool withPasswords);
