// The display in a window on a PC. It runs the device's own code for following a meeting, drawing
// and touch; only the screen, the network calls and the settings storage are different.
// Start it with `python dev.py simulate`, which also runs the mock race day.
#include <curl/curl.h>
#include <sys/stat.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <thread>

#include "app.h"
#include "driver_search.h"
#include "follower.h"
#include "mock/card.h"
#include "mock/readings.h"
#include "race_log.h"
#include "saved_day.h"
#include "text.h"

#define LGFX_USE_V1
#include <LGFX_AUTODETECT.hpp>

namespace {

std::string settingsPath, settingsAddress;
const char* const kCardFile = "build/card.json";  // stands in for the memory card
const std::string kPictures = "build/simulator-card";  // and this for its pictures
std::mutex lock;
Config config;     // guarded by lock
int version = 0;   // guarded by lock
Snapshot shared;   // guarded by lock
Views wanted;      // guarded by lock
std::string status;  // guarded by lock

uint32_t now() {
  static const auto start = std::chrono::steady_clock::now();
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
}

bool localTime(tm& t) {
  time_t s = time(nullptr);
  return localtime_r(&s, &t) != nullptr;
}

size_t collect(char* p, size_t size, size_t n, void* body) {
  ((Packed*)body)->add(p, size * n);
  return size * n;
}

bool get(const std::string& url, std::string& body, const char*) {
  thread_local CURL* curl = curl_easy_init();
  Packed page;
  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl, CURLOPT_USERAGENT, "ESPDisplay");
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 8L);
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, collect);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &page);
  long code = 0;
  bool ok = curl_easy_perform(curl) == CURLE_OK && curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code) == CURLE_OK;
  body.swap(page.text);
  return ok && code == 200;
}

bool readPieces(const std::string& url, const std::function<void(const char*, size_t)>& use) {
  std::unique_ptr<CURL, void (*)(CURL*)> curl(curl_easy_init(), curl_easy_cleanup);
  curl_easy_setopt(curl.get(), CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, 8L);
  curl_easy_setopt(curl.get(), CURLOPT_FAILONERROR, 1L);
  curl_write_callback pass = [](char* p, size_t size, size_t n, void* to) {
    (*(const std::function<void(const char*, size_t)>*)to)(p, size * n);
    return size * n;
  };
  curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, pass);
  curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &use);
  return curl_easy_perform(curl.get()) == CURLE_OK;
}

const Outside outside{get, now, localTime, readPieces};

// The race log, in memory.
RaceLog::File logFile(std::string& text) {
  return {[] { return true; },
          [&text](const std::function<void(const char*, size_t)>& use) {
            use(text.data(), text.size());
            return true;
          },
          [&text](const std::string& lines, const std::string& header) {
            text += (text.empty() ? header : "") + lines;
            return true;
          }};
}

// Beside the settings, as on the device.
const SavedDay::Storage storage{[] {
                                  std::ifstream f(settingsPath + ".day");
                                  return std::string(std::istreambuf_iterator<char>(f), {});
                                },
                                [](const std::string& text) {
                                  if (text.empty()) return remove((settingsPath + ".day").c_str()) == 0 || errno == ENOENT;
                                  return (bool)(std::ofstream(settingsPath + ".day") << text);
                                }};

long changedAt(const std::string& path = settingsPath) {
  struct stat s;
  return stat(path.c_str(), &s) == 0 ? s.st_mtim.tv_sec * 1000L + s.st_mtim.tv_nsec / 1000000 : 0;
}

bool readSettings(Config& c) {
  std::ifstream f(settingsPath);
  std::string json((std::istreambuf_iterator<char>(f)), {});
  return configFromJson(json, c, c);
}

void useConfig(const Config& c) {
  std::lock_guard<std::mutex> hold(lock);
  bool same = !config.profiles.empty() && sameSource(config.profile(), c.profile());
  if (c.display.racer != config.display.racer || c.display.transponders != config.display.transponders) {
    shared.coming.reset();
    shared.practice.reset();
    shared.day.reset();
    shared.savedAt = {};
  }
  config = c;
  if (same) return;
  version++;
  shared = Snapshot();
  status = "Loading " + c.profile().name;
}

void followMeeting(const std::atomic<bool>& running) {
  Follower* follower = nullptr;
  std::string logText;
  std::unique_ptr<RaceLog> log;
  SavedDay savedDay(storage, outside);
  int seen = -1;
  uint32_t from = 0, wait = 0;
  while (running) {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    {
      std::lock_guard<std::mutex> hold(lock);
      if (version != seen) {
        seen = version;
        delete follower;
        follower = new Follower(config.profile(), outside);
        log = std::make_unique<RaceLog>(outside, logFile(logText));
        savedDay.load(config.profile(), config.display);
        wait = 0;
      }
    }
    {
      std::lock_guard<std::mutex> hold(lock);
      if ((wanted & ~follower->need).any()) wait = 0;
      if (config.display.racer != follower->racer || config.display.transponders != follower->transponders) wait = 0;
      follower->need = wanted;
      follower->racer = config.display.racer;
      follower->transponders = config.display.transponders;
    }
    if (now() - from < wait) continue;
    wait = follower->step();
    from = now();
    Snapshot data = savedDay.shown(*follower);
    savedDay.keep(*follower);
    log->step(*follower);
    data.day = log->day(follower->racer);
    std::lock_guard<std::mutex> hold(lock);
    if (version != seen || follower->racer != config.display.racer || follower->transponders != config.display.transponders) continue;
    shared = std::move(data);
    status = follower->status;
  }
  delete follower;
}

int window(bool* open) {
  static LGFX lcd(320, 240, 2);
  lcd.init();
  Config c;
  readSettings(c);
  long loaded = changedAt();

  mock::Card card;
  for (const char* name : {"/logo.jpg", "/logo2.jpg", "/logo3.jpg", "/logo4.jpg", "/picture.jpg"}) card.files[name] = kPictures + name;
  long picturesFrom = changedAt(kPictures);
  App* appPointer = nullptr;
  bool setup = false, update = false;
  auto change = [&](const Config& chosen) {
    std::ofstream(settingsPath) << configToJson(chosen, true);
    loaded = changedAt();
    useConfig(chosen);
    appPointer->setConfig(chosen, now());
    return true;
  };
  App app(lcd, {change,
                [&] { setup = true; }, [] { return settingsAddress; }, [] { return std::string("this computer"); },
                localTime, card.reader(),
                [&] {
                  std::lock_guard<std::mutex> hold(lock);
                  std::ofstream f(kCardFile);
                  f << configToJson(config, true) << std::flush;
                  return std::string(f ? "Settings saved to the card" : "Could not write to the card");
                },
                [&] {
                  std::ifstream f(kCardFile);
                  std::string json((std::istreambuf_iterator<char>(f)), {});
                  if (json.empty()) return std::string("No rc-display.json on the card");
                  Config current, chosen;
                  {
                    std::lock_guard<std::mutex> hold(lock);
                    current = config;
                  }
                  if (!configFromBackup(json, current, "", chosen)) return std::string("rc-display.json isn't a settings file");
                  return std::string(change(chosen) ? "Settings loaded from the card" : "Could not save the settings");
                },
                [] { return CardUpdate{"2027-01-16 10:30 1a2b3c4", ""}; }, [&] { update = true; }, "simulator"});
  appPointer = &app;
  if (!app.begin()) return 1;
  if (!app.startPicture(connectingLines()[1])) app.message(connectingLines());
  useConfig(c);
  app.setConfig(c, now());
  app.welcome(now() + 1000);
  std::atomic<bool> running{true};
  std::thread feed(followMeeting, std::cref(running));

  WeatherLog weather = mockWeather(WeatherLog::kHistoryMs, now());
  const uint32_t started = now();
  uint32_t drawnAt = 0;
  while (*open) {
    lgfx::delay(10);
    if (setup) {  // there is no WiFi to set up here, so show the screen and carry on
      setup = false;
      app.message(setupLines("RC-Display-Setup"));
      lgfx::delay(4000);
      app.welcome(now());
    }
    if (update) {  // nor anything to update
      update = false;
      for (int percent = 0; percent < 100; percent += 2) {
        app.message(installingLines(percent));
        lgfx::delay(60);
      }
      app.message({"Updated", "Now on 2027-01-16 10:30 1a2b3c4"});
      lgfx::delay(4000);
    }
    if (changedAt() != loaded) {
      loaded = changedAt();
      if (readSettings(c)) {
        useConfig(c);
        app.setConfig(c, now());
      }
    }
    if (changedAt(kPictures) != picturesFrom) {
      picturesFrom = changedAt(kPictures);
      app.picturesChanged();
    }
    int32_t x = 0, y = 0;
    bool pressed = lcd.getTouch(&x, &y);
    if (!app.touch(pressed, x, y, now()) && now() - drawnAt < 250) continue;
    drawnAt = now();
    weather.add(mockReading((drawnAt - started) / -3.6e6f), drawnAt);
    Snapshot data;
    std::string text;
    {
      std::lock_guard<std::mutex> hold(lock);
      wanted = app.needed();
      data = shared;
      text = status;
    }
    data.weather = weather.latest(drawnAt);
    app.draw(data, text, now());
  }
  running = false;
  feed.join();
  return 0;
}

// Without a window: checks that every profile in the settings reads a race, for the automatic build.
int check() {
  Config c;
  if (!readSettings(c)) return 1;
  std::vector<std::thread> threads;
  std::atomic<int> failed{0};
  for (auto& p : c.profiles)
    threads.emplace_back([&p, &failed] {
      Follower f(p, outside);
      f.need.set();
      f.racer = "Alex Example";
      std::string file;
      RaceLog log(outside, logFile(file));
      bool live = false, result = false, order = false, drivers = false, coming = false, logged = false, day = false;
      for (uint32_t until = now() + 90000; now() < until && !(live && result && order && drivers && coming && logged && day);) {
        uint32_t wait = f.step();
        log.step(f);
        logged |= log.added > 0 && file.find("could not be read") == std::string::npos;
        day |= log.day(f.racer) != nullptr;
        live |= f.data.phase == Phase::Racing && !f.data.live.empty() && f.data.live[0].laps > 0;
        result |= !f.data.lastResult.empty();
        order |= f.data.qualifying != nullptr;
        drivers |= !f.data.drivers.empty();
        if (f.data.coming)
          for (const ComingRace& r : *f.data.coming) coming |= r.mine;
        std::this_thread::sleep_for(std::chrono::milliseconds(wait));
      }
      printf("%s: live race %s, last result %s, qualifying %s, next drivers %s, my races %s, race log %s, my day %s %s\n", p.name.c_str(), live ? "read" : "NOT READ",
             result ? "read" : "NOT READ", order ? "read" : "NOT READ", drivers ? "read" : "NOT READ", coming ? "read" : "NOT READ", logged ? "written" : "NOT WRITTEN", day ? "read" : "NOT READ", f.status.c_str());
      if (!live || !result || !order || !drivers || !coming || !logged || !day) failed++;
      if (p.source != Source::RcResults) return;
      DriverSearch search(p, outside, "Example");
      while (!search.step()) {}
      bool found = search.found.size() == 1 && search.found[0].name == "Alex Example" && search.found[0].transponder > 0;
      printf("%s: transponder %s %s\n", p.name.c_str(), found ? "found" : "NOT FOUND", search.problem.c_str());
      if (!found) failed++;
    });
  for (auto& t : threads) t.join();
  return failed != 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return fprintf(stderr, "usage: simulator settings.json settings-address [--check]\n"), 2;
  settingsPath = argv[1];
  settingsAddress = argv[2];
  curl_global_init(CURL_GLOBAL_DEFAULT);
  if (argc > 3 && strcmp(argv[3], "--check") == 0) return check();
  return lgfx::Panel_sdl::main(window);
}
