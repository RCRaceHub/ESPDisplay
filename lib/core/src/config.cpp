#include "config.h"

#include <ArduinoJson.h>

#include "text.h"

static const struct {
  View view;
  const char* id;
} kViews[] = {{View::Clock, "clock"}, {View::NowNext, "now-next"}, {View::Live, "live"},
              {View::LastResult, "last-result"}};

const char* viewId(View v) {
  for (auto& k : kViews)
    if (k.view == v) return k.id;
  return "";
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
  c.profiles = {club, rctc};
  return c;
}

static std::string cleanUrl(std::string url) {
  url = trim(url);
  if (!url.empty() && url.find("://") == std::string::npos) url = "http://" + url;
  while (!url.empty() && url.back() == '/') url.pop_back();
  return url;
}

bool configFromJson(const std::string& json, const Config& previous, Config& out) {
  JsonDocument doc;
  if (deserializeJson(doc, json) || !doc.is<JsonObject>()) return false;
  Config c;
  for (JsonObjectConst n : doc["networks"].as<JsonArrayConst>()) {
    WifiNetwork w;
    w.ssid = n["ssid"] | "";
    if (w.ssid.empty()) continue;
    if (n["password"].is<const char*>()) {
      w.password = n["password"] | "";
    } else {
      for (auto& p : previous.networks)
        if (p.ssid == w.ssid) w.password = p.password;
    }
    c.networks.push_back(w);
  }
  for (JsonObjectConst o : doc["profiles"].as<JsonArrayConst>()) {
    Profile p;
    std::string name = trim(o["name"] | "");
    if (!name.empty()) p.name = name;
    p.source = std::string(o["source"] | "") == "rctc" ? Source::Rctc : Source::RcResults;
    p.venueId = o["venueId"] | 0L;
    p.meetingId = o["meetingId"] | 0L;
    p.siteUrl = cleanUrl(o["siteUrl"] | "");
    p.rctcUrl = cleanUrl(o["rctcUrl"] | "");
    p.eventId = o["eventId"] | 0L;
    if (o["views"].is<JsonArrayConst>()) {
      p.views.clear();
      for (JsonVariantConst v : o["views"].as<JsonArrayConst>())
        for (auto& k : kViews)
          if (v == k.id) p.views.push_back(k.view);
    }
    if (p.views.empty()) p.views = {View::Clock};
    p.followRace = o["followRace"] | true;
    p.dwellSec = clamp(o["dwellSec"] | 10, 3, 600);
    p.rows = clamp(o["rows"] | 0, 0, 30);
    p.brightness = clamp(o["brightness"] | 80, 5, 100);
    c.profiles.push_back(p);
  }
  if (c.profiles.empty()) c.profiles = defaultConfig().profiles;
  c.invertColours = doc["invertColours"] | false;
  c.upsideDown = doc["upsideDown"] | false;
  c.active = doc["active"] | 0;
  if (c.active >= c.profiles.size()) c.active = 0;
  out = c;
  return true;
}

std::string configToJson(const Config& c, bool withPasswords) {
  JsonDocument doc;
  doc["active"] = c.active;
  doc["invertColours"] = c.invertColours;
  doc["upsideDown"] = c.upsideDown;
  JsonArray nets = doc["networks"].to<JsonArray>();
  for (auto& n : c.networks) {
    JsonObject o = nets.add<JsonObject>();
    o["ssid"] = n.ssid;
    if (withPasswords) o["password"] = n.password;
  }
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
    o["dwellSec"] = p.dwellSec;
    o["rows"] = p.rows;
    o["brightness"] = p.brightness;
  }
  std::string out;
  serializeJson(doc, out);
  return out;
}
