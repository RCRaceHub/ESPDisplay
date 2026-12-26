// Runs src/feed.cpp, the fetching task, with pretend WiFi and web. Run with: make test
#include "feed.h"

#include <HTTPClient.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <unistd.h>

#include <condition_variable>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <new>
#include <thread>

#include "card.h"
#include "failing_new.h"
#include "timekeeping.h"

static int checks = 0, failures = 0;
#define OK(x) \
  do { \
    checks++; \
    if (!(x)) { \
      failures++; \
      printf("test_feed.cpp:%d: %s\n", __LINE__, #x); \
    } \
  } while (0)

FakeEsp ESP;
FakeFlash LittleFS;
FakeWiFi WiFi;
size_t heap_caps_get_free_size(uint32_t) { return 100000; }
size_t heap_caps_get_minimum_free_size(uint32_t) { return 50000; }

// The task waits at each vTaskDelay until the test lets it go round once more, so the two never run at once.
static std::mutex turn;
static std::condition_variable changed;
static bool taskRuns = false;
static uint32_t clockMs = 100000;
uint32_t millis() { return clockMs; }
void vTaskDelay(uint32_t) {
  std::unique_lock<std::mutex> hold(turn);
  taskRuns = false;
  changed.notify_all();
  changed.wait(hold, [] { return taskRuns; });
}
int xTaskCreatePinnedToCore(void (*task)(void*), const char*, uint32_t, void* argument, int, void*, int) {
  taskRuns = true;
  std::thread(task, argument).detach();
  std::unique_lock<std::mutex> hold(turn);
  changed.wait(hold, [] { return !taskRuns; });
  return 1;
}
static void pass(uint32_t ms = 50) {
  std::unique_lock<std::mutex> hold(turn);
  clockMs += ms;
  taskRuns = true;
  changed.notify_all();
  changed.wait(hold, [] { return !taskRuns; });
}

// The web: a page for each part of an address.
static std::map<std::string, std::string> pages;
static std::vector<std::string> asked;
static bool noMemory = false;
std::function<int(const std::string&, std::string&)> HTTPClient::web = [](const std::string& url, std::string& body) {
  asked.push_back(url);
  if (noMemory) throw std::bad_alloc();
  for (auto& [part, page] : pages)
    if (url.find(part) != std::string::npos) return body = page, 200;
  return 404;
};
static int askedFor(const std::string& part) {
  int n = 0;
  for (const std::string& url : asked) n += url.find(part) != std::string::npos;
  return n;
}
static std::vector<std::string> tried;
std::function<void(const std::vector<std::string>&)> WiFiMulti::tried = [](const std::vector<std::string>& names) { ::tried = names; };

static bool cardIn = false;
static std::string logged;
namespace card {
bool present() { return cardIn; }
Mounted::Mounted(uint32_t) : state(cardIn ? State::Ready : State::Missing) {}
Mounted::~Mounted() {}
static fs::FS none;
fs::FS& Mounted::files() { return none; }
bool Mounted::append(const std::string&, const std::string& text, const std::string&) { return logged += text, cardIn; }
}  // namespace card
static long long offered = 0;
namespace timekeeping {
bool now(tm& t) {
  t = {};
  t.tm_year = 126, t.tm_mon = 11, t.tm_mday = 13, t.tm_yday = 346, t.tm_hour = 12;
  return true;
}
bool sure(tm& t) { return now(t); }
void offer(long long time, From from) { offered = from == From::RaceData ? time : -1; }
}  // namespace timekeeping

static std::string fixture(const char* name) {
  std::ifstream f(std::string(FIXTURES "/") + name);
  if (!f) printf("missing fixture %s\n", name), failures++;
  return std::string(std::istreambuf_iterator<char>(f), {});
}

static Snapshot data;
static std::string status;
static void look() { feed::get(data, status); }

static Config config = defaultConfig();
static Views views(std::initializer_list<View> all) {
  Views v;
  for (View each : all) v.set((size_t)each);
  return v;
}

static void starting() {
  config.active = 1;  // RCTC
  config.networks = {{"track", "secret"}, {"phone", "secret"}};
  feed::begin(config);
  feed::need(views({View::Live}));
  look();
  OK(status == "Loading RCTC" && asked.empty());
  pass();
  look();
  OK(status == "No WiFi yet. To set it up, tap for Settings" && !data.connected && asked.empty());
  OK(tried == (std::vector<std::string>{"track", "phone"}));

  WiFi.up = true;
  pass();
  look();
  OK(status.empty() && data.connected && data.event == "Club Round 3" && data.phase == Phase::Racing && !data.live.empty());
  OK(offered == 1797163200);  // the server's time, for a network with no internet

  // It waits between two reads, but not when a screen needs something more.
  asked.clear();
  pass(100);
  OK(asked.empty());
  feed::need(views({View::Live, View::NextDrivers}));
  pass();
  look();
  OK(askedFor("/ticker") == 1 && data.drivers.size() == 9);
}

static void losingWifi() {
  WiFi.up = false;
  pass();
  look();
  OK(status == "WiFi lost, reconnecting" && !data.connected && !data.live.empty());  // the last data stays
  WiFi.up = true;
  pass();
  look();
  OK(status.empty() && data.connected);
}

static void runningOutOfMemory() {
  noMemory = true;
  pass(5000);
  look();
  OK(status == "Short of memory" && !data.connected && !data.live.empty());
  asked.clear();
  pass(5000);
  OK(asked.empty());  // it gives the rest of the display a moment
  noMemory = false;
  pass(6000);
  look();
  OK(status.empty() && data.connected && data.drivers.size() == 9);

  // While it takes up another profile.
  noMemory = true;
  config.active = 0;
  feed::setConfig(config);
  look();
  OK(status == "Loading Glasgow RC" && data.live.empty());  // nothing of the other one stays up
  pass();
  look();
  OK(status == "Short of memory" && askedFor("venueId=1057") == 1);
  noMemory = false;
  config.active = 1;
  feed::setConfig(config);
  pass(11000);
  look();
  OK(status.empty() && data.event == "Club Round 3");
}

// Wherever it runs out while the settings change, saving them again puts it right.
static void changingSettingsWithoutRoom() {
  const Config before = config;
  Config after = config;
  after.active = 0;
  after.display.racer = "A racer with quite a long name";
  bool failed = true;
  int n = 0;
  for (; failed && n < 200; n++) {
    feed::setConfig(before);
    pass();
    failed = false;
    newsLeft = n;
    try {
      feed::setConfig(after);
    } catch (const std::bad_alloc&) {
      failed = true;
    }
    newsLeft = -1;
    feed::setConfig(after);
    asked.clear();
    pass();
    if (askedFor("/now-next") > 0 || askedFor("venueId=1057") == 0) {
      OK(!"still reads the old profile");
      break;
    }
  }
  OK(n > 5 && n < 200);
  feed::setConfig(before);
  pass();
}

// The settings page can look things up, and another profile is taken up at once, while it gets over running out.
static void restingAfterRunningOut() {
  noMemory = true;
  pass(5000);
  noMemory = false;
  OK(feed::findClubs() == "{\"done\":false}");
  asked.clear();
  pass();
  OK(feed::findClubs().find("Glasgow") != std::string::npos && askedFor("/now-next") == 0);
  config.active = 0;
  feed::setConfig(config);
  noMemory = true;
  asked.clear();
  pass();
  OK(askedFor("venueId=1057") == 1);
  pass();
  OK(askedFor("venueId=1057") == 1);  // it rests again, not trying the same one over and over
  noMemory = false;
  config.active = 1;
  feed::setConfig(config);
  pass();
  look();
  OK(status.empty() && data.event == "Club Round 3");
}

static void changingSettings() {
  asked.clear();
  config.display.brightness = 20;
  feed::setConfig(config);
  look();
  OK(!data.live.empty() && status.empty());  // the race stays up
  feed::need(views({View::MyRaces}));
  config.display.racer = "Zoe Example";
  feed::setConfig(config);
  pass();
  look();
  OK(data.coming && std::any_of(data.coming->begin(), data.coming->end(), [](const ComingRace& r) { return r.mine; }));
  config.display.racer = "Somebody Else";
  feed::setConfig(config);
  look();
  OK(!data.coming);  // never marked for the racer before
  pass();
  look();
  OK(data.coming && std::none_of(data.coming->begin(), data.coming->end(), [](const ComingRace& r) { return r.mine; }));
}

static void myDay() {
  config.display.racer = "Zoe Example";
  feed::setConfig(config);
  feed::need(views({View::MyDay}));
  pages["/api/v1/results/500"] = fixture("race-result.json");
  // Between races, and on the day of the pretend clock.
  const std::string race = pages["/now-next"], result = "2026-12-23T", today = "2026-12-13T";
  std::string& page = pages["/api/v1/results/500"];
  for (size_t at; (at = page.find(result)) != std::string::npos;) page.replace(at, result.size(), today);
  const std::string running = "\"RUNNING\"";
  pages["/now-next"].replace(race.find(running), running.size(), "\"STOPPED\"");
  for (int i = 0; i < 3; i++) pass(5000);
  look();
  OK(data.day && data.day->size() == 1 && data.day->front().row.laps == 3);
  config.display.racer = "Somebody Else";
  feed::setConfig(config);
  look();
  OK(!data.day);
  for (int i = 0; i < 3; i++) pass(5000);
  look();
  OK(!data.day);
  pages["/now-next"] = race;
}

static void lookups() {
  const std::string waiting = "{\"done\":false}";
  OK(feed::findClubs() == waiting);
  pass();
  std::string clubs = feed::findClubs();
  OK(clubs.find("Glasgow") != std::string::npos && clubs.find("\"done\":true") != std::string::npos);
  // Running out halfway through the page doesn't look like the site being down.
  const auto web = HTTPClient::web;
  for (int n : {0, 5, 40}) {
    HTTPClient::web = [&](const std::string& url, std::string& body) {
      const int code = web(url, body);
      if (url.find("/Viewer/") != std::string::npos) newsLeft = n;
      return code;
    };
    OK(feed::findClubs() == waiting);
    pass();
    newsLeft = -1;
    OK(feed::findClubs().find("Not enough memory") != std::string::npos);
  }
  HTTPClient::web = web;
  noMemory = true;
  OK(feed::findClubs() == waiting);
  pass();
  OK(feed::findClubs().find("Not enough memory") != std::string::npos);
  auto find = [] { return feed::findDrivers("Zoe Example", 1057, 22334); };
  OK(find() == waiting);
  pass();
  OK(find().find("Not enough memory") != std::string::npos);
  noMemory = false;
  OK(find() == waiting);  // a new try
  std::string answer;
  for (int i = 0; i < 10 && (answer = find()) == waiting; i++) pass();
  OK(answer.find("\"done\":true") != std::string::npos && answer.find("memory") == std::string::npos);
  // Another phone waits its turn, until the first one has gone.
  OK(find() == waiting && feed::findDrivers("Bo Sample", 1057, 22334) == waiting);
  asked.clear();
  clockMs += 11000;
  feed::findDrivers("Bo Sample", 1057, 22334);
  for (int i = 0; i < 10 && feed::findDrivers("Bo Sample", 1057, 22334) == waiting; i++) pass();
  OK(askedFor("meetingId=22334") > 0);
}

static void largePages() {
  pages["/now-next"] = std::string(49 * 1024, 'x');
  for (int i = 0; i < 3; i++) pass(5000);
  look();
  OK(status.find("RCTC not reachable") == 0 && !data.connected && data.event == "Club Round 3");
  pages["/now-next"] = fixture("now-next.json");
  pass(5000);
  look();
  OK(status.empty() && data.connected);
}

int main() {
  pages = {{"/now-next", fixture("now-next.json")}, {"/live-timing", fixture("live-timing.json")}, {"/clock", fixture("clock.json")},
           {"/ticker", fixture("ticker.json")},     {"/boards/results", fixture("results.json")},  {"com/Viewer/", fixture("clubs.html")},
           {"MeetingSummary", fixture("meeting.html")}, {"listingId", fixture("heat-list.html")}};
  starting();
  losingWifi();
  runningOutOfMemory();
  restingAfterRunningOut();
  changingSettingsWithoutRoom();
  changingSettings();
  myDay();
  lookups();
  largePages();
  printf("%d checks, %d failed\n", checks, failures);
  fflush(stdout);
  _exit(failures != 0);  // the task never ends
}
