#include "store.h"

#include <LittleFS.h>

static const char* const kFile = "/config.json";
static const char* const kTemp = "/config.tmp";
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

// Written beside the old file and then swapped, so losing power half way keeps the old settings.
bool save(const Config& c) {
  std::string json = configToJson(c, true);
  if (json.empty()) return false;
  File f = LittleFS.open(kTemp, "w");
  if (!f) return false;
  size_t n = f.write((const uint8_t*)json.data(), json.size());
  f.close();
  return n == json.size() && LittleFS.rename(kTemp, kFile);
}

void requestSetup() { LittleFS.open(kSetup, "w").close(); }

bool takeSetupRequest() { return LittleFS.exists(kSetup) && LittleFS.remove(kSetup); }

}  // namespace store
