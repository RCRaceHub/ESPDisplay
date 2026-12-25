// Runs src/card.cpp against a pretend card. Run with: make test
#include "backup.h"
#include "card.h"
#include "feed.h"
#include "pictures.h"
#include "timekeeping.h"
#include "web.h"

#include <SD.h>
#include <WebServer.h>
#include <esp_heap_caps.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <new>
#include <thread>

static int checks = 0, failures = 0;
#define OK(x) \
  do { \
    checks++; \
    if (!(x)) { \
      failures++; \
      printf("test_card.cpp:%d: %s\n", __LINE__, #x); \
    } \
  } while (0)

using card::Mounted;
using card::State;

FakeSpi SPI;
FakeSd SD;
static size_t largest = 100000, unused = 100000;
// Memory without the 8BIT flag includes what can only hold code.
size_t heap_caps_get_largest_free_block(uint32_t caps) { return caps & MALLOC_CAP_8BIT ? largest : 1000000; }
size_t heap_caps_get_free_size(uint32_t caps) { return caps & MALLOC_CAP_8BIT ? unused : 1000000; }

// Faults of the card.
static int failRename = 0;  // which one from now fails; 0 = none
static bool failSync = false;
extern "C" int __real_rename(const char*, const char*);
extern "C" int __wrap_rename(const char* from, const char* to) {
  if (failRename > 0 && --failRename == 0) return -1;
  if (std::filesystem::exists(to)) return -1;  // as FAT does
  return __real_rename(from, to);
}
extern "C" int __real_fsync(int);
extern "C" int __wrap_fsync(int f) { return failSync ? -1 : __real_fsync(f); }

static uint32_t waited = 0;
static bool selected = false;
void delay(uint32_t ms) { waited += ms; }
void digitalWrite(int, int level) {
  selected = level == LOW;
  SPI.sent = SPI.answer = 0;
}

uint8_t FakeSpi::transfer(uint8_t out) {
  static const uint8_t reset[] = {0x40, 0, 0, 0, 0, 0x95};
  if (!fitted || !selected) return 0xFF;
  if (answer > 0) return --answer == 0 ? 0x01 : 0xFF;
  sent = out == reset[sent] ? sent + 1 : 0;
  if (sent == 6) {
    sent = 0;
    if (deafTo > 0) deafTo--;
    else answer = 3;
  }
  return 0xFF;
}

bool FakeSd::begin(uint8_t cs, FakeSpi&, uint32_t, const char* root, uint8_t files) {
  OK(cs == 5 && std::string(root) == CARD_ROOT && files == 1);
  if (pulledOut) return SPI.fitted = false;
  if (fat32) mounts++;
  return fat32;
}

static const std::filesystem::path root = CARD_ROOT;

static void fit() {
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root);
  SPI = FakeSpi();
  SPI.fitted = true;
  SD = FakeSd();
}

static std::string content(const char* name) {
  std::ifstream f(root / name);
  return std::string(std::istreambuf_iterator<char>(f), {});
}

static void finding() {
  card::begin({18, 19, 23, 5});
  OK(!card::present());
  {
    Mounted sd;
    OK(!sd && sd.state == State::Missing && SD.mounts == 0);
    OK(!sd.append("/a.txt", "x") && !sd.replace("/a.txt", "x"));
  }
  OK(SD.unmounts == 0);
  OK(waited < 50);  // it mustn't hold up the screen

  fit();
  SPI.deafTo = 2;
  OK(card::present() && SD.mounts == 0);
  SD.fat32 = false;
  OK(Mounted().state == State::Unreadable);
  SD.fat32 = true;
  largest = 5000;
  OK(Mounted().state == State::Busy);
  largest = 100000;
  unused = 20000;
  OK(Mounted().state == State::Busy);
  unused = 100000;
  OK(Mounted().state == State::Ready);
  OK(SD.mounts == 1 && SD.unmounts == 1);
  SD.pulledOut = true;
  OK(Mounted().state == State::Missing);
  for (State s : {State::Missing, State::Unreadable, State::Busy}) OK(*card::problem(s));
  OK(!*card::problem(State::Ready));
}

static void sharing() {
  fit();
  auto elsewhere = [](auto what) {
    std::thread(what).join();
  };
  {
    Mounted sd;
    SPI.fitted = false;  // a mounted card must not be asked to reset
    OK(card::present());
    {
      Mounted again;
      OK(again && SD.mounts == 1);
    }
    OK(SD.unmounts == 0);  // still in use
    elsewhere([] { OK(Mounted(10).state == State::Busy && card::present()); });
  }
  OK(SD.unmounts == 1);
  elsewhere([] { OK(Mounted().state == State::Missing); });
  SPI.fitted = true;
  elsewhere([] { OK(Mounted().state == State::Ready); });  // a failure doesn't keep the lock
}

static void writing() {
  fit();
  Mounted sd;
  OK(sd.append("/logs/2026/a.csv", "1\n", "name\n"));
  OK(sd.append("/logs/2026/a.csv", "2\n", "name\n"));
  OK(content("logs/2026/a.csv") == "name\n1\n2\n");
  OK(sd.replace("/a.json", "a long first one") && sd.replace("/a.json", "short"));
  OK(content("a.json") == "short");
  OK(!std::filesystem::exists(root / "a.json.new"));

  // A file it can't write leaves the old one. A folder in its place stands in for a full card.
  std::filesystem::create_directories(root / "a.json.new");
  OK(!sd.replace("/a.json", "new"));
  OK(content("a.json") == "short");
  OK(!sd.append("/logs", "x"));

  // The card doesn't confirm a write: it's reported, and trying again leaves no half lines or second header.
  std::filesystem::remove(root / "a.json.new");
  failSync = true;
  OK(!sd.append("/logs/2026/a.csv", "3\n", "name\n") && !sd.append("/new.csv", "1\n", "name\n"));
  OK(!sd.replace("/a.json", "new") && content("a.json") == "short");
  failSync = false;
  OK(sd.append("/logs/2026/a.csv", "3\n", "name\n") && sd.append("/new.csv", "1\n", "name\n"));
  OK(content("logs/2026/a.csv") == "name\n1\n2\n3\n" && content("new.csv") == "name\n1\n");
}

static void reading() {
  fit();
  Mounted sd;
  std::string text;
  OK(!sd.read("/a.json", text, 100));
  OK(sd.replace("/a.json", "first") && sd.read("/a.json", text, 5) && text == "first");
  OK(!sd.read("/a.json", text, 4));  // too large
  // Either rename can fail, and the old file is still there.
  for (int at : {1, 2}) {
    failRename = at;
    OK(!sd.replace("/a.json", "second") && failRename == 0);
    OK(sd.read("/a.json", text, 100) && text == "first");
  }
  // The power went between the two.
  std::filesystem::rename(root / "a.json", root / "a.json.old");
  OK(sd.read("/a.json", text, 100) && text == "first");
  // Or just after them, when the older one mustn't come back later.
  std::ofstream(root / "a.json.old") << "older";
  OK(sd.size("/a.json") == 5 && !std::filesystem::exists(root / "a.json.old"));
  OK(sd.replace("/a.json", "second") && sd.read("/a.json", text, 100) && text == "second");
  OK(!std::filesystem::exists(root / "a.json.old"));
}

static void backups() {
  Config mine = defaultConfig(), got;
  mine.networks = {{"Track", "secret"}};
  mine.display.racer = "Alex Example";
  std::string why;
  using backup::Result;
  auto load = [&](const Config& current) { return backup::load(current, "", got, why); };
  fit();
  SPI.fitted = false;
  OK(backup::save(mine) == card::problem(State::Missing));
  OK(load(mine) != Result::Loaded && why == card::problem(State::Missing));
  OK(load(mine) == Result::Nothing);
  SPI.fitted = true;
  OK(load(mine) != Result::Loaded && why == "No rc-display.json on the card");
  OK(backup::save(mine) == "Settings saved to the card");
  OK(load(defaultConfig()) == Result::Loaded && got.display.racer == "Alex Example" && got.networks[0].password == "secret");
  failSync = true;
  OK(backup::save(defaultConfig()) == "Could not write to the card");
  failSync = false;
  OK(load(defaultConfig()) == Result::Loaded && got.display.racer == "Alex Example");  // still the last good one
  std::ofstream(root / "rc-display.json") << "{\"profiles\":[{\"na";
  OK(load(mine) != Result::Loaded && why == "rc-display.json isn't a settings file");
  std::ofstream(root / "rc-display.json") << std::string(20000, ' ');
  OK(load(mine) == Result::Failed && why == "Can't read rc-display.json");
  SD.fat32 = false;
  OK(load(mine) == Result::Failed && why == card::problem(State::Unreadable));
  OK(SD.mounts == SD.unmounts);
}

static std::string file(const std::string& path) {
  std::ifstream f(path);
  return std::string(std::istreambuf_iterator<char>(f), {});
}

static void changingPictures() {
  const std::string logo = file("tools/mock/card/logo.jpg"), map = file("tools/mock/card/picture.jpg");
  const std::string none = "{\"problem\":\"\",\"pictures\":[]}";
  auto upload = [](const char* name, const std::string& data, size_t size) {
    pictures::start(name, size);
    for (size_t at = 0; at < data.size(); at += 1436) pictures::add(data.data() + at, std::min<size_t>(1436, data.size() - at));
    return pictures::finish();
  };
  auto send = [&](const char* name, const std::string& data) { return upload(name, data, data.size()); };
  auto listed = [](const std::string& s) { return "{\"problem\":\"\",\"pictures\":[" + s + "]}"; };
  OK(logo.size() > 1436 && map.size() > 1436);
  OK(pictures::known("logo4.jpg") && !pictures::known("logo5.jpg") && !pictures::known("rc-display.json") && !pictures::known(""));

  fit();
  OK(pictures::list() == none);
  OK(send("logo.jpg", logo).empty() && content("logo.jpg") == logo);
  OK(pictures::list() == listed("{\"name\":\"logo.jpg\",\"size\":" + std::to_string(logo.size()) + "}"));
  OK(send("logo.jpg", map).empty() && content("logo.jpg") == map);

  // What can't be used leaves the old one, and nothing behind.
  auto unchanged = [&] {
    size_t files = 0;
    for (auto& f : std::filesystem::directory_iterator(root)) files += f.exists();
    return files == 1 && content("logo.jpg") == map && SD.mounts == SD.unmounts;
  };
  OK(send("logo.jpg", "a text file") == "It isn't a JPG picture" && unchanged());
  OK(send("logo.jpg", file("test/host/fixtures/progressive.jpg")) == "Save it as a JPG that isn't progressive" && unchanged());
  OK(upload("logo.jpg", logo.substr(0, 3000), logo.size()) == "Only part of the picture arrived" && unchanged());
  failSync = true;
  OK(send("logo.jpg", logo) == "Could not write to the card" && unchanged());
  failSync = false;
  for (int at : {1, 2}) {
    failRename = at;
    OK(send("logo.jpg", logo) == "Could not write to the card" && failRename == 0 && unchanged());
  }
  pictures::start("logo.jpg", logo.size());
  pictures::add(logo.data(), 1000);
  std::thread([] { OK(Mounted(10).state == State::Busy); }).join();
  pictures::cancel();
  OK(unchanged());
  OK(!pictures::finish().empty());
  pictures::start("logo.jpg", logo.size());  // the last one was never finished
  pictures::add(logo.data(), 1000);
  OK(send("logo.jpg", map).empty() && unchanged());

  // The other ending counts as the same picture.
  std::filesystem::rename(root / "logo.jpg", root / "logo.jpeg");
  OK(pictures::list() == listed("{\"name\":\"logo.jpg\",\"size\":" + std::to_string(map.size()) + "}"));
  OK(send("logo.jpg", logo).empty() && !std::filesystem::exists(root / "logo.jpeg"));

  // It is there all the same, but it isn't the only one.
  std::filesystem::create_directories(root / "logo.jpeg" / "x");  // can't be deleted
  OK(!send("logo.jpg", logo).empty() && content("logo.jpg") == logo);
  std::filesystem::remove_all(root / "logo.jpeg");

  // Deleted for good: one left from a replacement that was cut short doesn't come back.
  std::filesystem::copy(root / "logo.jpg", root / "logo.jpg.old");
  std::filesystem::copy(root / "logo.jpg", root / "logo.jpeg");
  OK(pictures::remove("logo.jpg").empty() && pictures::list() == none && std::filesystem::is_empty(root));
  OK(pictures::remove("logo.jpg").empty());

  SD.contents["/logo2.jpeg"] = "x";  // what is read comes from memory here
  std::ofstream(root / "logo2.jpeg") << "x";
  size_t size = 0;
  OK(pictures::read("logo2.jpg", [&](fs::File& f) { size = f.size(); }).empty() && size == 1);
  OK(!pictures::read("logo.jpg", [&](fs::File&) { size = 0; }).empty() && size == 1);

  OK(SD.mounts == SD.unmounts);
  SPI.fitted = false;
  OK(send("logo.jpg", logo) == card::problem(State::Missing) && pictures::remove("logo.jpg") == card::problem(State::Missing));
  OK(pictures::list() == "{\"problem\":\"No memory card\",\"pictures\":[]}");
}

namespace feed {
std::string findDrivers(const std::string&, long, long) { return ""; }
std::string findClubs() { return ""; }
std::string raceLog() { return ""; }
}  // namespace feed
static long long offered = 0;
namespace timekeeping {
void offer(long long sinceEpoch, From from) { offered = from == From::Phone ? sinceEpoch : -1; }
std::string state() { return "{\"time\":" + std::to_string(offered) + "}"; }
}  // namespace timekeeping
WebServer* WebServer::last = nullptr;
static uint32_t clockMs = 100000;
uint32_t millis() { return clockMs; }

// The display's own code behind the settings page's addresses.
static void picturesFromThePage() {
  const std::string logo = file("tools/mock/card/logo.jpg"), map = file("tools/mock/card/picture.jpg");
  Config config = defaultConfig();
  int changes = 0;
  web::begin(config, [](const Config&) { return true; }, [&] { changes++; });
  WebServer& server = *WebServer::last;
  std::map<std::string, String> jpg = {{"Content-Type", "image/jpeg"}};
  auto put = [&](const std::string& body, auto... more) { return server.picture(HTTP_PUT, "logo.jpg", jpg, body, more...); };
  auto kept = [&](const std::string& what) { return content("logo.jpg") == what && SD.mounts == SD.unmounts; };
  fit();
  OK(put(logo).code == 200 && changes == 1 && kept(logo));

  // Refused, with the old one still there. A good one works straight after each.
  OK(server.picture(HTTP_PUT, "rc-display.json", jpg, map).code == 404 && std::distance(std::filesystem::directory_iterator(root), {}) == 1);
  OK(server.picture(HTTP_PUT, "logo.jpg", {{"Content-Type", "text/plain"}}, map).code == 415 && kept(logo));
  OK(put(map, -2, true).code == 415 && kept(logo));  // a form
  OK(put("").code == 400 && kept(logo));
  OK(put("not a picture").code == 500 && kept(logo));
  for (int length : {-1, (int)pictures::kLargest + 1}) OK(put(map, length).code == 0 && server.client().stopped && kept(logo));
  OK(changes == 1);
  OK(put(map).code == 200 && changes == 2 && kept(map));
  // The phone goes away halfway.
  OK(put(logo.substr(0, 5000), logo.size()).code == 0 && kept(map));
  OK(put(map, -2, true).code == 415 && kept(map));
  OK(put(logo).code == 200 && kept(logo));
  // Too slow: the screen can't wait for ever.
  OK(put(map, -2, false, [] { clockMs += 6000; }).code == 0 && server.client().stopped && kept(logo));
  OK(put(map).code == 200 && kept(map));
  unused = 20000;
  OK(put(logo).text == card::problem(State::Busy) && kept(map));
  OK(server.picture(HTTP_DELETE, "logo.jpg").text == card::problem(State::Busy) && kept(map));
  unused = 100000;

  config.display.pin = "2468";
  changes = 0;
  OK(put(logo).code == 401 && server.picture(HTTP_DELETE, "logo.jpg").code == 401 && kept(map));
  jpg["X-Pin"] = "1111";
  OK(put(logo).code == 401 && kept(map));
  jpg["X-Pin"] = "2468";
  OK(put(logo).code == 401 && kept(map));  // too soon after a wrong one
  clockMs += 3000;
  OK(changes == 0);
  OK(put(logo).code == 200 && kept(logo));
  OK(server.picture(HTTP_DELETE, "rc-display.json", jpg).code == 404);
  OK(server.picture(HTTP_DELETE, "logo.jpg", jpg).code == 200 && changes == 2 && std::filesystem::is_empty(root));
  OK(server.picture(HTTP_GET, "logo.jpg").code == 503 && server.picture(HTTP_GET, "x").code == 404);
  std::ofstream(root / "logo.jpg") << "x";
  SD.contents["/logo.jpg"] = "x";
  OK(server.picture(HTTP_GET, "logo.jpg").code == 200);
}

// The phone's time, which needs no PIN.
static void timeFromThePage() {
  Config config = defaultConfig();
  config.display.pin = "2468";
  web::begin(config, [](const Config&) { return true; }, [] {});
  auto put = [](const char* type, const char* body) { return WebServer::last->request(HTTP_PUT, "/api/time", {{"Content-Type", type}}, body); };
  OK(put("text/plain", "{\"time\":1798146000}").code == 415 && offered == 0);  // another website
  OK(put("application/json", "now").code == 400 && offered == 0);
  auto answer = put("application/json", "{\"time\":1798146000}");
  OK(answer.code == 200 && offered == 1798146000 && answer.text == "{\"time\":1798146000}");
  OK(put("application/json", "{\"time\":\"x\"}").code == 200 && offered == 0);
}

// The page itself, and saving from it.
static void settingsFromThePage() {
  Config config = defaultConfig();
  int saves = 0;
  bool noMemory = false;
  web::begin(config, [&](const Config&) {
    if (noMemory) throw std::bad_alloc();
    return ++saves > 0;
  }, [] {});
  WebServer& server = *WebServer::last;
  server.sent.clear();
  auto page = server.request(HTTP_GET, "/", {}, "");
  OK(page.code == 200 && page.text.substr(0, 2) == "\x1f\x8b" && server.sent["Content-Encoding"] == "gzip");
  auto put = [&](const std::string& body) { return server.request(HTTP_PUT, "/api/config", {{"Content-Type", "application/json"}}, body); };
  OK(put(configToJson(config, false)).code == 200 && saves == 1);
  OK(put("{").code == 400 && saves == 1);
  config.profiles.resize(kMostSaved + 1);
  const auto tooMany = put(configToJson(config, false));
  OK(tooMany.code == 400 && tooMany.text == "The display holds up to 20 profiles and 20 networks" && saves == 1);
  OK(put("{\"profiles\":[{}]" + std::string(17000, ' ') + "}").code == 413 && saves == 1);
  config.profiles.resize(2);
  noMemory = true;
  OK(put(configToJson(config, false)).code == 503 && saves == 1);  // and it carries on
}

static void raceLogFromThePage() {
  Config config = defaultConfig();
  config.display.pin = "2468";  // only for changes
  web::begin(config, [](const Config&) { return true; }, [] {});
  WebServer& server = *WebServer::last;
  auto get = [&](size_t room = SIZE_MAX, std::function<void()> pause = {}) {
    server.client() = {};
    server.client().room = room;
    server.client().pause = pause;
    auto answer = server.request(HTTP_GET, "/api/race-log.csv", {}, "");
    OK(SD.mounts == SD.unmounts);
    return answer;
  };
  fit();
  OK(get().code == 404 && server.client().written.empty());
  std::string log;
  for (int i = 0; log.size() < 5000; i++) log += "2026-12-13,14:05,Race " + std::to_string(i) + "\r\n";
  std::ofstream(root / "race-log.csv") << log;
  SD.contents["/race-log.csv"] = log;
  OK(get().code == 200 && server.client().written == log && server.promised == log.size());
  // One that was put aside stays, whether or not there is a new one.
  std::ofstream(root / "race-log.csv.old") << "last season";
  OK(get().code == 200 && content("race-log.csv.old") == "last season");
  std::filesystem::rename(root / "race-log.csv", root / "x");
  OK(get().code == 404 && content("race-log.csv.old") == "last season");
  std::filesystem::rename(root / "x", root / "race-log.csv");
  // Cut short, by the phone, a slow WiFi or the card. It always lets go of the card.
  OK(get(1500).code == 200 && server.client().written.size() == 1500);
  get(SIZE_MAX, [] { clockMs += 9000; });
  OK(server.client().written.size() == 3 * 1024);
  SD.failsAt = 2048;
  get();
  OK(server.client().written == log.substr(0, 2048) && server.promised == log.size());
  SD.failsAt = SIZE_MAX;
  unused = 20000;
  OK(get().text == card::problem(State::Busy));
  unused = 100000;
  SPI.fitted = false;
  const auto none = get();
  OK(none.code == 503 && none.text == card::problem(State::Missing));
}

int main() {
  finding();
  sharing();
  writing();
  reading();
  backups();
  changingPictures();
  picturesFromThePage();
  timeFromThePage();
  settingsFromThePage();
  raceLogFromThePage();
  std::filesystem::remove_all(root);
  printf("%d checks, %d failed\n", checks, failures);
  return failures != 0;
}
