#include "feed.h"

#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <sys/time.h>

#include <mutex>
#include <utility>

#include "card.h"
#include "club_list.h"
#include "driver_search.h"
#include "follower.h"
#include "race_log.h"
#include "text.h"

namespace {

constexpr size_t kMaxBody = 48 * 1024;

std::mutex lock;
Config config;        // guarded by lock
uint32_t version = 0;  // guarded by lock; goes up when the race data comes from somewhere else
Snapshot shared;      // guarded by lock
Views wanted;         // guarded by lock
std::string status;   // guarded by lock

struct Search {
  std::string name;
  Profile where;
  uint32_t number = 0;  // goes up with each new one
  std::string answer;   // empty until there is one
  uint32_t askedAt = 0;
} search;               // guarded by lock

bool clubsWanted = false;  // guarded by lock
std::string clubs;         // guarded by lock; the answer, empty until there is one
uint32_t clubsAt = 0;      // guarded by lock

std::shared_ptr<const Weather> weather;  // guarded by lock
std::string logged;                      // guarded by lock; how the race log is doing

// Collects a response body. HTTPClient hands it over with any chunked encoding already removed.
class Body : public Stream {
 public:
  explicit Body(const char* stopAt) : stopAt_(stopAt) {}
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* p, size_t n) override {
    if (done_) return n;  // read and dropped, so the connection can be used again
    std::string& text = page.text;
    size_t from = text.size() > 32 ? text.size() - 32 : 0;
    page.add((const char*)p, n);
    if (text.size() > kMaxBody) {
      tooBig = done_ = true;
      return n;
    }
    if (stopAt_ && text.find(stopAt_, from) != std::string::npos) done_ = true;
    return n;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }

  Packed page;
  bool tooBig = false;

 private:
  const char* stopAt_;
  bool done_ = false;
};

// Passes a response body on as it arrives, for one that may be too big to hold.
class Pieces : public Stream {
 public:
  explicit Pieces(const std::function<void(const char*, size_t)>& use) : use_(use) {}
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* p, size_t n) override {
    use_((const char*)p, n);
    return n;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }

 private:
  const std::function<void(const char*, size_t)>& use_;
};

class Fetcher {
 public:
  Fetcher() { tls_.useBuiltinCACertBundle(); }

  bool get(const std::string& url, std::string& out, const char* stopAt) {
    Body body(stopAt);
    bool ok = read(url, body) && !body.tooBig;
    if (body.tooBig) log_w("%s is too big", url.c_str());
    out.swap(body.page.text);
    return ok;
  }

  bool read(const std::string& url, Stream& to) {
    static const char* kHeaders[] = {"Date"};
    NetworkClient& client = url.rfind("https:", 0) == 0 ? tls_ : plain_;
    http_.setReuse(true);
    http_.setConnectTimeout(5000);
    http_.setTimeout(8000);
    http_.setUserAgent("ESPDisplay");
    if (!http_.begin(client, url.c_str())) return false;
    http_.collectHeaders(kHeaders, 1);
    int code = http_.GET();
    bool ok = code == HTTP_CODE_OK && http_.writeToStream(&to) >= 0;
    if (ok) setTimeFrom(http_.header("Date").c_str());
    else log_w("GET %s: %d", url.c_str(), code);
    http_.end();
    return ok;
  }

 private:
  // For a track network with no internet, where the time servers can't be reached.
  static void setTimeFrom(const char* date) {
    if (time(nullptr) > 1700000000) return;
    timeval tv = {(time_t)parseHttpDate(date), 0};
    if (tv.tv_sec > 0) settimeofday(&tv, nullptr);
  }

  NetworkClient plain_;
  NetworkClientSecure tls_;
  HTTPClient http_;
};

Fetcher* fetcher;
Outside outside;

// One request of the search the settings page has asked for, if any.
void searchStep() {
  static DriverSearch* running = nullptr;
  static uint32_t number = 0;
  {
    std::lock_guard<std::mutex> hold(lock);
    if (search.number != number) {
      delete running;
      number = search.number;
      running = new DriverSearch(search.where, outside, search.name);
    }
  }
  if (!running || !running->step()) return;
  // For checking on the board: a long list is held next to the follower's.
  Serial.printf("Driver search done. Memory: %u bytes free, %u at the lowest\n", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap());
  std::lock_guard<std::mutex> hold(lock);
  if (search.number == number) search.answer = running->json();
  delete running;
  running = nullptr;
}

// Reads the clubs when the settings page has asked for them.
void clubsStep() {
  {
    std::lock_guard<std::mutex> hold(lock);
    // The page that asked has gone. Another one gets a new answer, and the memory is needed.
    if (!clubs.empty() && millis() - clubsAt > 10000) std::string().swap(clubs);
    if (!clubsWanted) return;
  }
  std::string answer = clubList(outside);
  Serial.printf("Clubs read. Memory: %u bytes free, %u at the lowest\n", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap());
  std::lock_guard<std::mutex> hold(lock);
  clubsWanted = false;
  clubs.swap(answer);
  clubsAt = millis();
}

const char* const kLogFile = "/race-log.csv";

// Looks for the text in the race log, in pieces, as it grows all season.
bool lookInLog(const std::string& what, bool& found, bool& empty) {
  card::Mounted sd;
  if (!sd) return false;
  found = false;
  empty = !sd.files().exists(kLogFile);
  if (empty) return true;
  File f = sd.files().open(kLogFile, "r");
  if (!f) return false;
  const size_t size = f.size();
  empty = size == 0;
  std::string text;
  char piece[512];
  size_t done = 0;
  while (!found && done < size) {
    size_t n = f.read((uint8_t*)piece, sizeof piece);
    if (n == 0 || n > sizeof piece) break;
    done += n;
    text.append(piece, n);
    found = text.find(what) != std::string::npos;
    if (text.size() > what.size()) text.erase(0, text.size() - what.size());
  }
  f.close();
  return found || done == size;
}

const RaceLog::File logFile{card::present, lookInLog, [](const std::string& lines) {
                              card::Mounted sd;
                              return sd.append(kLogFile, lines);
                            }};

void logStep(RaceLog& log, const Follower& follower) {
  {
    std::lock_guard<std::mutex> hold(lock);
    log.weather = weather;
  }
  const int before = log.added;
  log.step(follower);
  if (log.added > before)
    Serial.printf("Race logged. Memory: %u bytes free, %u at the lowest\n", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap());
  std::string now = log.summary();
  std::lock_guard<std::mutex> hold(lock);
  logged.swap(now);
}

void run(void*) {
  RaceLog* log = nullptr;
  Follower* follower = nullptr;
  uint32_t seen = 0, waitFrom = 0, wait = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(50));
    Config c;
    bool changed;
    Views need;
    std::string racer, transponders;
    {
      std::lock_guard<std::mutex> hold(lock);
      changed = version != seen;
      seen = version;
      need = wanted;
      racer = config.display.racer;
      transponders = config.display.transponders;
      if (changed || WiFi.status() != WL_CONNECTED) c = config;
    }
    if (changed) {
      delete follower;
      follower = new Follower(c.profile(), outside);
      delete log;
      log = new RaceLog(outside, logFile);
      wait = 0;
    }
    if ((need & ~follower->need).any()) wait = 0;  // one more to read for, such as from the menu
    if (racer != follower->racer || transponders != follower->transponders) wait = 0;
    follower->need = need;
    follower->racer = racer;
    follower->transponders = transponders;
    if (WiFi.status() != WL_CONNECTED) {
      {
        std::lock_guard<std::mutex> hold(lock);
        status = "WiFi lost, reconnecting";
      }
      WiFiMulti multi;
      for (auto& n : c.networks) multi.addAP(n.ssid.c_str(), n.password.c_str());
      multi.run(10000);
      wait = 0;
      continue;
    }
    clubsStep();
    searchStep();
    if (millis() - waitFrom < wait) continue;
    wait = follower->step();
    waitFrom = millis();
    {
      std::lock_guard<std::mutex> hold(lock);
      if (version != seen) continue;  // the profile changed while this was being fetched
      shared = follower->data;
      status = follower->status;
    }
    logStep(*log, *follower);
  }
}

}  // namespace

namespace feed {

void begin(const Config& c) {
  setConfig(c);
  fetcher = new Fetcher();
  outside.get = [](const std::string& url, std::string& body, const char* stopAt) {
    return fetcher->get(url, body, stopAt);
  };
  outside.millis = [] { return (uint32_t)millis(); };
  outside.localTime = [](tm& now) { return getLocalTime(&now, 0); };
  outside.read = [](const std::string& url, const std::function<void(const char*, size_t)>& use) {
    Pieces pieces(use);
    return fetcher->read(url, pieces);
  };
  xTaskCreatePinnedToCore(run, "feed", 12 * 1024, nullptr, 1, nullptr, 0);
}

void setConfig(const Config& c) {
  std::lock_guard<std::mutex> hold(lock);
  bool same = !config.profiles.empty() && sameSource(config.profile(), c.profile());
  config = c;
  if (same) return;  // a change to the display or the screens keeps the race on show
  version++;
  shared = Snapshot();
  status = "Loading " + c.profile().name;
}

void need(Views views) {
  std::lock_guard<std::mutex> hold(lock);
  wanted = views;
}

std::string findDrivers(const std::string& name, long venueId, long meetingId) {
  std::lock_guard<std::mutex> hold(lock);
  Profile where = config.profile();
  if (where.source != Source::RcResults) where.siteUrl.clear();
  where.venueId = venueId;
  where.meetingId = meetingId;
  const uint32_t now = millis();
  bool same = search.number > 0 && search.name == name && search.where.venueId == venueId && search.where.meetingId == meetingId;
  if (same && !search.answer.empty()) {
    search.name.clear();  // asked for again later, it is looked up again
    return std::move(search.answer);
  }
  // Another phone's search goes first, unless its page has gone.
  bool busy = !same && !search.name.empty() && now - search.askedAt < 10000;
  if (same) search.askedAt = now;
  if (!same && !busy) {
    search.askedAt = now;
    search.name = name;
    search.where = where;
    search.answer.clear();
    search.number++;
  }
  return "{\"done\":false}";
}

std::string findClubs() {
  std::lock_guard<std::mutex> hold(lock);
  if (!clubs.empty()) return std::exchange(clubs, "");  // not kept, to save memory
  clubsWanted = true;
  return "{\"done\":false}";
}

void get(Snapshot& data, std::string& text) {
  std::lock_guard<std::mutex> hold(lock);
  data = shared;
  text = status;
}

void setWeather(const std::shared_ptr<const Weather>& now) {
  std::lock_guard<std::mutex> hold(lock);
  weather = now;
}

std::string raceLog() {
  std::lock_guard<std::mutex> hold(lock);
  return logged;
}

}  // namespace feed
