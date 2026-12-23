#include "store.h"

#include <LittleFS.h>

#include <algorithm>

static const char* const kFile = "/config.json";
static const char* const kTemp = "/config.tmp";
static const char* const kDay = "/day.txt";
static const char* const kDayTemp = "/day.tmp";
static const char* const kSetup = "/setup";

namespace store {

void begin() {
  if (!LittleFS.begin(true)) log_e("Could not mount the settings storage");
}

bool isNew() { return !LittleFS.exists(kFile); }

Config load() {
  Config c = defaultConfig();
  if (!LittleFS.exists(kFile)) return c;
  File f = LittleFS.open(kFile, "r");
  std::string json = f.readString().c_str();
  if (!configFromJson(json, Config(), c)) log_e("Saved settings are damaged, using the defaults");
  return c;
}

// Written beside the old file and then swapped, so losing power half way keeps the old one.
static bool replace(const char* file, const char* temp, const std::string& text) {
  File f = LittleFS.open(temp, "w");
  if (!f) return false;
  size_t n = f.write((const uint8_t*)text.data(), text.size());
  f.close();
  return n == text.size() && LittleFS.rename(temp, file);
}

bool save(const Config& c) {
  const std::string json = configToJson(c, true);
  return !json.empty() && replace(kFile, kTemp, json);
}

std::string loadDay() {
  if (!LittleFS.exists(kDay)) return "";
  File f = LittleFS.open(kDay, "r");
  std::string text(std::min<size_t>(f.size(), 16 * 1024), '\0');
  text.resize(f.read((uint8_t*)&text[0], text.size()));
  return text;
}

bool saveDay(const std::string& text) {
  if (text.empty()) return !LittleFS.exists(kDay) || LittleFS.remove(kDay);
  return replace(kDay, kDayTemp, text);
}

void requestSetup() { LittleFS.open(kSetup, "w").close(); }

bool takeSetupRequest() { return LittleFS.exists(kSetup) && LittleFS.remove(kSetup); }

}  // namespace store
