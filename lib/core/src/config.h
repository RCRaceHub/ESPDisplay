#pragma once
#include <string>
#include <vector>

enum class View { Clock, NowNext, Live, LastResult };
enum class Source { RcResults, Rctc };

const char* viewId(View v);

struct Profile {
  std::string name = "New profile";
  Source source = Source::RcResults;
  long venueId = 0;       // RC-Results
  long meetingId = 0;     // RC-Results; 0 = find today's meeting
  std::string siteUrl;    // RC-Results; empty = the real site, else a mock race day (see dev.py mock)
  std::string rctcUrl;    // RCTC, e.g. http://192.168.1.50:8080
  long eventId = 0;       // RCTC; 0 = the event that is on
  std::vector<View> views = {View::NowNext, View::LastResult, View::Clock};
  bool followRace = true;  // go to the live race while one is on
  int dwellSec = 10;
  int rows = 0;  // 0 = as many as fit
  int brightness = 80;
};

struct WifiNetwork {
  std::string ssid;
  std::string password;
};

struct Config {
  std::vector<WifiNetwork> networks;  // tried in order
  std::vector<Profile> profiles;
  size_t active = 0;
  bool invertColours = false;  // some versions of the board show a negative without it
  bool upsideDown = false;     // for a stand that holds the board the other way up

  const Profile& profile() const { return profiles[active]; }
};

Config defaultConfig();
// Always leaves at least one profile and every value in range. False when it isn't valid JSON.
// A network with no "password" key keeps the one `previous` has for it.
bool configFromJson(const std::string& json, const Config& previous, Config& out);
// Passwords are written only for storage, never for the settings page or an export.
std::string configToJson(const Config& c, bool withPasswords);
