// Runs src/main.cpp, from switching on, with a screen in memory. The parts it joins together have their own tests, so
// most are stand-ins here. Run with: make test-app
#include <ESPmDNS.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <WiFiMulti.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <new>

#include "backup.h"
#include "card.h"
#include "card_update.h"
#include "failing_new.h"
#include "feed.h"
#include "sensor.h"
#include "store.h"
#include "test_board.h"
#include "timekeeping.h"
#include "web.h"

void setup();
void loop();

static int checks = 0, failures = 0;
#define OK(x) \
  do { \
    checks++; \
    if (!(x)) { \
      failures++; \
      printf("test_main.cpp:%d: %s\n", __LINE__, #x); \
    } \
  } while (0)

FakeEsp ESP;
FakeWiFi WiFi;
FakeMdns MDNS;
int WiFiManager::opened = 0, WiFiManager::timeout = 0;
static uint32_t clockMs = 1000;
uint32_t millis() { return clockMs; }
void delay(uint32_t ms) { clockMs += ms; }
void digitalWrite(int, int) {}

// What the display finds when it is switched on.
static Config stored = defaultConfig();
static bool isNew = false, setupAsked = false, savedDay = false;
static std::string inRange;  // the network that can be joined
static bool portalUsed = false;
static backup::Result onCard = backup::Result::Nothing;
static Config cardSettings;

// What it does.
static int saves = 0, tries = 0, feeds = 0, webs = 0;
static bool kept = false, noMemory = false;
static int gets = 0;
static Config inFeed;

std::function<void(const std::vector<std::string>&)> WiFiMulti::tried = [](const std::vector<std::string>& names) {
  tries++;
  clockMs += 5000;
  WiFi.up = std::find(names.begin(), names.end(), inRange) != names.end();
  if (WiFi.up) WiFi.name = inRange;
};
std::function<bool()> WiFiManager::used = [] {
  if (!portalUsed) return false;
  WiFi.name = "new network";
  return WiFi.up = true;
};

namespace store {
void begin() {}
bool isNew() { return ::isNew; }
Config load() { return stored; }
bool save(const Config& c) {
  Config copy = c;
  stored = std::move(copy);
  return saves++, true;
}
void requestSetup() { setupAsked = true; }
bool takeSetupRequest() { return std::exchange(setupAsked, false); }
}  // namespace store
namespace card {
void begin(const Pins&) {}
const char* problem(State) { return "No memory card"; }
Mounted::Mounted(uint32_t) : state(State::Missing) {}
Mounted::~Mounted() {}
long Mounted::size(const std::string&) { return -1; }
static fs::FS none;
fs::FS& Mounted::files() { return none; }
}  // namespace card
namespace backup {
std::string save(const Config&) { return ""; }
Result load(const Config&, const std::string&, Config& out, std::string& message) {
  if (onCard == Result::Loaded) out = cardSettings;
  message = "rc-display.json isn't a settings file";
  return onCard;
}
}  // namespace backup
namespace update {
std::string version() { return "test"; }
CardUpdate find() { return {}; }
void request() {}
std::vector<std::string> begin(const std::function<void(int)>&) { return {}; }
void works() { kept = true; }
void tick(bool onWifi, uint32_t) { kept |= onWifi; }
}  // namespace update
namespace feed {
void begin(const Config&) { feeds++; }
bool hasSavedDay(const Config&) { return savedDay; }
void setConfig(Config c) { inFeed = std::move(c); }
void need(Views) {}
void get(Snapshot&, std::string&) {
  gets++;
  if (noMemory) throw std::bad_alloc();
}
void setWeather(const std::shared_ptr<const Weather>&) {}
}  // namespace feed
static std::function<bool(const Config&)> saveFromPage;
namespace web {
void begin(const Config&, std::function<bool(const Config&)> save, std::function<void()>) { webs++, saveFromPage = save; }
void handle() {}
}  // namespace web
namespace sensor {
void begin(int, int) {}
bool read(Reading&) { return false; }
}  // namespace sensor
namespace led {
void begin(const Pins&) {}
void show(const Light&) {}
}  // namespace led
namespace timekeeping {
void begin(const char*) {}
bool now(tm&) { return false; }
}  // namespace timekeeping

// True when it restarted before it got going.
static bool switchOn() {
  try {
    setup();
    return false;
  } catch (Restart&) {
    return true;
  }
}

static void joins() {
  inRange = "phone";
  OK(!switchOn() && WiFi.up && WiFiManager::opened == 0 && feeds == 1 && webs == 1 && MDNS.name == "rc-display");
  OK(Display::last->brightness == 80 * 255 / 100);
  loop();
  OK(kept && gets == 1);
  Config c = stored;
  c.display.hostName = "stand-2";
  c.display.brightness = 100;
  OK(saveFromPage(c) && saves == 1 && MDNS.name == "stand-2" && Display::last->brightness == 255);
}

static void noNetworkInRange() {
  // Nobody uses the setup, so it starts again: the router may have been slow.
  OK(switchOn() && tries >= 4 && WiFiManager::opened == 1 && WiFiManager::timeout == 180 && saves == 0 && feeds == 0);
}

static void savedRaces() {
  savedDay = true;
  OK(!switchOn() && WiFiManager::opened == 0 && feeds == 1);
  for (int i = 0; i < 10; i++) loop();
  OK(!kept && !WiFi.up);  // a version that can't join isn't kept because it had races to show
}

static void firstTime() {
  stored.networks.clear();
  isNew = portalUsed = true;
  OK(!switchOn() && tries == 0 && WiFiManager::opened == 1 && WiFiManager::timeout == 0);  // nothing to go back to, so it waits
  OK(saves == 1 && stored.networks.size() == 1 && stored.networks[0].ssid == "new network" && stored.networks[0].password == "from the portal");
}

static void settingsOnACard() {
  cardSettings = stored;
  cardSettings.display.racer = "From the card";
  stored = defaultConfig();
  isNew = true;
  onCard = backup::Result::Loaded;
  inRange = "track";
  OK(!switchOn() && saves == 1 && stored.display.racer == "From the card" && WiFiManager::opened == 0);
}

static void notNewAnyMore() {
  onCard = backup::Result::Loaded;
  inRange = "track";
  OK(!switchOn() && saves == 0);  // a display in use keeps its own
}

static void setupFromTheMenu() {
  inRange = "track";
  setupAsked = portalUsed = true;
  stored.networks.clear();
  for (size_t i = 0; i < kMostSaved; i++) stored.networks.push_back({"network " + std::to_string(i), "x"});
  OK(!switchOn() && tries == 0 && WiFiManager::opened == 1);
  OK(stored.networks.size() == kMostSaved && stored.networks[0].ssid == "new network");
}

static void shortOfMemory() {
  inRange = "track";
  OK(!switchOn());
  noMemory = true;
  for (int i = 0; i < 100; i++) loop();
  const int before = gets;
  noMemory = false;
  clockMs += 1000;
  loop();
  OK(before > 0 && gets == before + 1);
}

// Wherever it runs out while settings are saved, they are either not saved or all in use.
static void savingWithoutRoom() {
  inRange = "track";
  OK(!switchOn());
  Config c = stored;
  c.display.brightness = 100;
  c.display.racer = "A racer with quite a long name";
  int n = 0;
  for (; saves == 0 && n < 500; n++) {
    bool failed = false;
    newsLeft = n;
    try {
      saveFromPage(c);
    } catch (const std::bad_alloc&) {
      failed = true;
    }
    newsLeft = -1;
    if (failed != (saves == 0)) OK(!"failed after saving");
    if (failed && Display::last->brightness == 255) OK(!"in use but not saved");
  }
  OK(n > 5 && n < 500 && inFeed.display.racer == c.display.racer && Display::last->brightness == 255);
}

int main() {
  int failed = 0;
  // Each in a process of its own, as a display is only switched on once.
  for (auto test : {joins, noNetworkInRange, savedRaces, firstTime, settingsOnACard, notNewAnyMore, setupFromTheMenu, shortOfMemory, savingWithoutRoom}) {
    fflush(stdout);
    const pid_t child = fork();
    if (child == 0) {
      stored.networks = {{"track", "a"}, {"phone", "b"}};
      test();
      printf("%d checks, %d failed\n", checks, failures);
      fflush(stdout);
      _exit(failures != 0);
    }
    int result = 0;
    waitpid(child, &result, 0);
    failed += result != 0;
  }
  return failed != 0;
}
