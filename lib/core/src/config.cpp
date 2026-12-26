#include "config.h"

#include <ArduinoJson.h>

#include <algorithm>

#include "text.h"

static const struct {
  View view;
  const char* id;
} kViews[] = {{View::Clock, "clock"}, {View::NowNext, "now-next"}, {View::Live, "live"},
              {View::LastResult, "last-result"}, {View::Qualifying, "qualifying"}, {View::NextDrivers, "next-drivers"},
              {View::MyRaces, "my-races"}, {View::MyDay, "my-day"}, {View::Weather, "weather"},
              {View::Picture, "picture"}};

const char* viewId(View v) {
  for (auto& k : kViews)
    if (k.view == v) return k.id;
  return "";
}

std::vector<View>& viewsFrom(Source s) {
  static std::vector<View> rcResults = {View::MyRaces, View::MyDay, View::Live, View::NowNext, View::LastResult,
                                        View::Qualifying, View::NextDrivers, View::Clock, View::Weather, View::Picture};
  static std::vector<View> rctc = {View::MyRaces, View::MyDay, View::Live, View::NowNext, View::LastResult,
                                   View::Qualifying, View::NextDrivers, View::Clock, View::Weather, View::Picture};
  return s == Source::Rctc ? rctc : rcResults;
}

bool canShow(Source s, View v) {
  if (v == View::Practice) return s == Source::Rctc;
  const auto& all = viewsFrom(s);
  return std::find(all.begin(), all.end(), v) != all.end();
}

std::vector<View> Profile::shownViews() const {
  std::vector<View> shown;
  for (View v : views)
    if (canShow(source, v)) shown.push_back(v);
  return shown;
}

const std::vector<TimeZone> kTimeZones = {{"Europe/London", "UK", "GMT0BST,M3.5.0/1,M10.5.0"},
                                          {"Europe/Berlin", "Central", "CET-1CEST,M3.5.0,M10.5.0/3"},
                                          {"Europe/Helsinki", "Eastern", "EET-2EEST,M3.5.0/3,M10.5.0/4"}};

const TimeZone& timeZone(const std::string& id) {
  for (const TimeZone& z : kTimeZones)
    if (id == z.id) return z;
  return kTimeZones[0];
}

// What a network name may have: small letters, digits, and single dashes between them.
static std::string cleanHostName(const std::string& name) {
  std::string out;
  for (char c : toAscii(name)) {
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    bool plain = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
    if (plain) out += c;
    else if (!out.empty() && out.back() != '-') out += '-';
  }
  out = out.substr(0, 24);
  while (!out.empty() && out.back() == '-') out.pop_back();
  return out.empty() ? DisplayOptions().hostName : out;
}

static bool validPin(const std::string& pin) {
  return pin.empty() || (pin.size() >= 4 && pin.size() <= 8 && pin.find_first_not_of("0123456789") == std::string::npos);
}

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

Config defaultConfig() {
  Config c;
  Profile club;
  club.name = "Glasgow RC";
  club.venueId = 1057;
  Profile rctc;
  rctc.name = "RCTC";
  rctc.source = Source::Rctc;
  rctc.rctcUrl = "http://192.168.1.50:8080";
  // A racer at the stand wants to see what is on and when they race, also while a race is on.
  for (Profile* p : {&club, &rctc}) {
    p->views = {View::MyRaces, View::Live};
    p->followRace = false;
  }
  c.profiles = {club, rctc};
  return c;
}

bool sameSource(const Profile& a, const Profile& b) {
  return a.source == b.source && a.venueId == b.venueId && a.meetingId == b.meetingId && a.siteUrl == b.siteUrl &&
         a.rctcUrl == b.rctcUrl && a.eventId == b.eventId;
}

static std::string cleanUrl(std::string url) {
  url = trim(url);
  const size_t scheme = url.find("://");
  if (!url.empty() && scheme == std::string::npos) url = "http://" + url;
  else for (size_t i = 0; i < scheme && i < url.size(); i++) if (url[i] >= 'A' && url[i] <= 'Z') url[i] += 'a' - 'A';
  while (!url.empty() && url.back() == '/') url.pop_back();
  return url;
}

// Whether it can be the address of a test site. One word alone is more likely a town. As in src/page.html.
static bool isSite(const std::string& url) {
  auto plain = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); };
  const size_t from = url.rfind("http://", 0) == 0 ? 7 : url.rfind("https://", 0) == 0 ? 8 : 0;
  if (from == 0 || std::any_of(url.begin(), url.end(), [](unsigned char c) { return c <= ' '; })) return false;
  const std::string host = url.substr(from, url.find('/', from) - from), name = host.substr(0, host.find(':'));
  if (name.empty() || !std::all_of(name.begin(), name.end(), [&](char c) { return plain(c) || c == '.' || c == '-' || c == '_'; })) return false;
  if (host == name) return name == "localhost" || name.find('.') != std::string::npos;
  return host.size() > name.size() + 1 && host.find_first_not_of("0123456789", name.size() + 1) == std::string::npos;
}

bool configFromJson(const std::string& json, const Config& previous, Config& out, bool* leftOut) {
  JsonDocument doc;
  if (deserializeJson(doc, json) || !doc.is<JsonObject>()) return false;
  Config c;
  if (leftOut) *leftOut = doc["networks"].size() > kMostSaved || doc["profiles"].size() > kMostSaved;
  for (JsonObjectConst n : doc["networks"].as<JsonArrayConst>()) {
    WifiNetwork w;
    w.ssid = n["ssid"] | "";
    if (w.ssid.empty() || c.networks.size() == kMostSaved) continue;
    if (n["password"].is<const char*>()) {
      w.password = n["password"] | "";
    } else {
      for (auto& p : previous.networks)
        if (p.ssid == w.ssid) w.password = p.password;
    }
    c.networks.push_back(w);
  }
  for (JsonObjectConst o : doc["profiles"].as<JsonArrayConst>()) {
    if (c.profiles.size() == kMostSaved) break;
    Profile p;
    std::string name = trim(o["name"] | "");
    if (!name.empty()) p.name = name;
    p.source = std::string(o["source"] | "") == "rctc" ? Source::Rctc : Source::RcResults;
    p.venueId = o["venueId"] | 0L;
    p.meetingId = o["meetingId"] | 0L;
    p.siteUrl = cleanUrl(o["siteUrl"] | "");
    // Such as a street, which a browser once filled in. Without this the real site is never asked.
    if (!isSite(p.siteUrl)) p.siteUrl.clear();
    p.rctcUrl = cleanUrl(o["rctcUrl"] | "");
    p.eventId = o["eventId"] | 0L;
    if (o["views"].is<JsonArrayConst>()) {
      p.views.clear();
      for (JsonVariantConst v : o["views"].as<JsonArrayConst>())
        for (auto& k : kViews)
          if (v == k.id && std::find(p.views.begin(), p.views.end(), k.view) == p.views.end()) p.views.push_back(k.view);
    }
    if (p.views.empty()) p.views = {View::Clock};
    p.followRace = o["followRace"] | true;
    p.logoInBreaks = o["logoInBreaks"] | true;
    p.dwellSec = clamp(o["dwellSec"] | 10, 3, 600);
    p.rows = clamp(o["rows"] | 0, 0, 30);
    c.profiles.push_back(p);
  }
  if (c.profiles.empty()) c.profiles = defaultConfig().profiles;
  c.active = doc["active"] | 0;
  if (c.active >= c.profiles.size()) c.active = 0;
  // Version 1 kept the brightness in each profile, and the other two beside "active".
  JsonObjectConst display = doc["display"];
  int oldBrightness = doc["profiles"][c.active]["brightness"] | c.display.brightness;
  c.display.brightness = clamp(display["brightness"] | oldBrightness, 5, 100);
  c.display.led = clamp(display["led"] | c.display.led, 0, 100);
  c.display.racer = trim(display["racer"] | "");
  c.display.transponders = display["transponders"].isNull() ? "" : trim(display["transponders"].as<std::string>());
  c.display.upsideDown = display["upsideDown"] | (doc["upsideDown"] | false);
  c.display.invertColours = display["invertColours"] | (doc["invertColours"] | false);
  c.display.analogueClock = display["analogueClock"] | false;
  c.display.twelveHour = display["twelveHour"] | false;
  c.display.timeZone = timeZone(display["timeZone"] | "").id;
  c.display.hostName = cleanHostName(display["hostName"] | "");
  std::string pin = display["pin"].is<const char*>() ? display["pin"] | "" : previous.display.pin;
  c.display.pin = validPin(pin) ? pin : previous.display.pin;
  out = c;
  return true;
}

bool configFromBackup(const std::string& json, const Config& current, const std::string& joined, Config& out) {
  std::vector<WifiNetwork> nets;
  auto has = [&](const std::string& ssid) {
    return std::any_of(nets.begin(), nets.end(), [&](const WifiNetwork& n) { return n.ssid == ssid; });
  };
  {
    JsonDocument doc;
    if (deserializeJson(doc, json)) return false;
    JsonArrayConst profiles = doc["profiles"], networks = doc["networks"];
    if (profiles.size() == 0 || profiles.size() > kMostSaved || networks.size() > kMostSaved) return false;
    for (JsonVariantConst p : profiles)
      if (!p.is<JsonObjectConst>()) return false;
    for (const WifiNetwork& mine : current.networks)
      if (mine.ssid == joined) nets.push_back(mine);
    // One with no password in the file is either known here or of no use.
    for (JsonObjectConst n : networks) {
      const std::string ssid = n["ssid"] | "";
      if (!ssid.empty() && n["password"].is<const char*>() && !has(ssid)) nets.push_back({ssid, n["password"] | ""});
    }
  }  // before it is read again
  for (const WifiNetwork& mine : current.networks)
    if (!has(mine.ssid) && nets.size() < kMostSaved) nets.push_back(mine);
  if (!configFromJson(json, current, out)) return false;
  if (nets.size() > kMostSaved) nets.resize(kMostSaved);  // the one it is on comes first
  out.networks = nets;
  return true;
}

std::string configToJson(const Config& c, bool withPasswords) {
  JsonDocument doc;
  doc["version"] = 2;
  JsonObject display = doc["display"].to<JsonObject>();
  display["racer"] = c.display.racer;
  display["transponders"] = c.display.transponders;
  display["brightness"] = c.display.brightness;
  display["led"] = c.display.led;
  display["upsideDown"] = c.display.upsideDown;
  display["invertColours"] = c.display.invertColours;
  display["analogueClock"] = c.display.analogueClock;
  display["twelveHour"] = c.display.twelveHour;
  display["timeZone"] = c.display.timeZone;
  display["hostName"] = c.display.hostName;
  if (withPasswords) display["pin"] = c.display.pin;
  else if (!c.display.pin.empty()) display["pinSet"] = true;
  JsonArray nets = doc["networks"].to<JsonArray>();
  for (auto& n : c.networks) {
    JsonObject o = nets.add<JsonObject>();
    o["ssid"] = n.ssid;
    if (withPasswords) o["password"] = n.password;
  }
  doc["active"] = c.active;
  JsonArray profiles = doc["profiles"].to<JsonArray>();
  for (auto& p : c.profiles) {
    JsonObject o = profiles.add<JsonObject>();
    o["name"] = p.name;
    o["source"] = p.source == Source::Rctc ? "rctc" : "rc-results";
    o["venueId"] = p.venueId;
    o["meetingId"] = p.meetingId;
    o["siteUrl"] = p.siteUrl;
    o["rctcUrl"] = p.rctcUrl;
    o["eventId"] = p.eventId;
    JsonArray views = o["views"].to<JsonArray>();
    for (View v : p.views) views.add(viewId(v));
    o["followRace"] = p.followRace;
    o["logoInBreaks"] = p.logoInBreaks;
    o["dwellSec"] = p.dwellSec;
    o["rows"] = p.rows;
  }
  std::string out;
  if (doc.overflowed()) return out;
  serializeJson(doc, out);
  return out;
}
