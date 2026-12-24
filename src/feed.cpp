#include "feed.h"

#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <sys/time.h>

#include <algorithm>
#include <memory>
#include <mutex>
#include <new>
#include <utility>

#include "card.h"
#include "club_list.h"
#include "driver_search.h"
#include "follower.h"
#include "race_log.h"
#include "saved_day.h"
#include "store.h"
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
    if (page.noRoom || text.size() > kMaxBody) {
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
    if (noRoom) return n;
    try {
      use_((const char*)p, n);
    } catch (const std::bad_alloc&) {  // not let through HTTPClient, which would leave its own memory behind
      noRoom = true;
    }
    return n;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }

  bool noRoom = false;

 private:
  const std::function<void(const char*, size_t)>& use_;
};

class Fetcher {
 public:
  Fetcher() { tls_.useBuiltinCACertBundle(); }

  bool get(const std::string& url, std::string& out, const char* stopAt) {
    Body body(stopAt);
    bool ok = read(url, body) && !body.tooBig;
    if (body.tooBig) log_w("%s is too big%s", url.c_str(), body.page.noRoom ? " for the memory left" : "");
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
const SavedDay::Storage storage{store::loadDay, [](const std::string& text) {
                                  bool ok = store::saveDay(text);
                                  // For checking on the board, as for the searches below.
                                  Serial.printf("Races saved: %u bytes, %s. Memory: %u bytes free, %u at the lowest\n", (unsigned)text.size(),
                                                ok ? "done" : "FAILED", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap());
                                  return ok;
                                }};
SavedDay* savedDay;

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
  if (!running) return;
  std::string answer;
  try {
    if (!running->step()) return;
    answer = running->json();
  } catch (const std::bad_alloc&) {  // unhandled, it restarts the display
    delete running;
    running = nullptr;
    answer = "{\"done\":true,\"problem\":\"Not enough memory. Try again\",\"note\":\"\",\"drivers\":[]}";
  }
  // For checking on the board: a long list is held next to the follower's.
  Serial.printf("Driver search done. Memory: %u bytes free, %u at the lowest\n", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap());
  std::lock_guard<std::mutex> hold(lock);
  if (search.number == number) search.answer.swap(answer);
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
  std::string answer;
  try {
    answer = clubList(outside);
  } catch (const std::bad_alloc&) {
    answer = "{\"done\":true,\"problem\":\"Not enough memory. Try again\",\"clubs\":[]}";
  }
  Serial.printf("Clubs read. Memory: %u bytes free, %u at the lowest\n", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap());
  std::lock_guard<std::mutex> hold(lock);
  clubsWanted = false;
  clubs.swap(answer);
  clubsAt = millis();
}

const char* const kLogFile = "/race-log.csv";

bool readLog(const std::function<void(const char*, size_t)>& use) {
  card::Mounted sd;
  if (!sd) return false;
  if (!sd.files().exists(kLogFile)) return true;
  File f = sd.files().open(kLogFile, "r");
  if (!f) return false;
  const size_t size = f.size();
  char piece[512];
  size_t done = 0;
  while (done < size) {
    size_t n = f.read((uint8_t*)piece, sizeof piece);
    if (n == 0 || n > sizeof piece) break;
    done += n;
    use(piece, n);
  }
  f.close();
  return done == size;
}

const RaceLog::File logFile{card::present, readLog, [](const std::string& lines, const std::string& header) {
                              card::Mounted sd;
                              return sd && sd.append(kLogFile, lines, header);
                            }};

void logStep(RaceLog& log, const Follower& follower) {
  {
    std::lock_guard<std::mutex> hold(lock);
    log.weather = weather;
  }
  const int before = log.added;
  log.step(follower);
  if (log.added > before)
    Serial.printf("Race logged. Memory: %u bytes free, %u at the lowest\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
  std::string now = log.summary();
  std::lock_guard<std::mutex> hold(lock);
  logged.swap(now);
}

void run(void*) {
  RaceLog* log = nullptr;
  Follower* follower = nullptr;
  uint32_t seen = 0, waitFrom = 0, wait = 0;
  bool joined = false;
  std::unique_ptr<WiFiMulti> multi;
  std::string multiFor;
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
      savedDay->load(c.profile(), c.display);
      wait = 0;
    }
    if ((need & ~follower->need).any()) wait = 0;  // one more to read for, such as from the menu
    if (racer != follower->racer || transponders != follower->transponders) wait = 0;
    follower->need = need;
    follower->racer = racer;
    follower->transponders = transponders;
    if (WiFi.status() != WL_CONNECTED) {
      follower->data.connected = false;  // until it has read something again, not just joined the WiFi
      Snapshot data = savedDay->shown(*follower);
      {
        std::lock_guard<std::mutex> hold(lock);
        if (version != seen || racer != config.display.racer || transponders != config.display.transponders) continue;
        shared = std::move(data);
        status = joined ? "WiFi lost, reconnecting" : "No WiFi yet. To set it up, tap for Settings";
      }
      // The same one from try to try, as it remembers which networks failed and goes on to the others.
      std::string networks;
      for (auto& n : c.networks) networks += n.ssid + "\n" + n.password + "\n";
      if (!multi || networks != multiFor) {
        multi = std::make_unique<WiFiMulti>();
        for (auto& n : c.networks) multi->addAP(n.ssid.c_str(), n.password.c_str());
        multiFor = networks;
      }
      multi->run(10000);
      wait = 0;
      continue;
    }
    joined = true;
    multi.reset();
    clubsStep();
    searchStep();
    if (millis() - waitFrom < wait) continue;
    try {
      wait = follower->step();
      waitFrom = millis();
      Snapshot data = savedDay->shown(*follower);
      savedDay->keep(*follower);
      {
        std::lock_guard<std::mutex> hold(lock);
        // The profile or the racer changed while this was being fetched.
        if (version != seen || racer != config.display.racer || transponders != config.display.transponders) continue;
        shared = std::move(data);
        status = follower->status;
      }
    } catch (const std::bad_alloc&) {
      // Start again with nothing held, which a restart of the whole display would do too.
      log_e("Out of memory: %u bytes free, %u in one piece", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
      const Profile profile = follower->profile();
      delete follower;
      follower = new Follower(profile, outside);
      follower->need = need;  // as now, so that it isn't asked to hurry
      follower->racer = racer;
      follower->transponders = transponders;
      {
        std::lock_guard<std::mutex> hold(lock);
        shared.connected = false;  // the screen keeps what it has, which can get out of date
        status = "Short of memory";  // this has to fit too
      }
      wait = 10000;
      waitFrom = millis();
      continue;
    }
    try {
      logStep(*log, *follower);
    } catch (const std::bad_alloc&) {
      log_e("Out of memory for the race log");
    }
  }
}

}  // namespace

namespace feed {

// Not Arduino's getLocalTime: with no time to wait, it now and then gives up before it has looked at the clock.
bool localTime(tm& now) {
  const time_t t = time(nullptr);
  localtime_r(&t, &now);
  return now.tm_year > 2016 - 1900;
}

bool hasSavedDay(const Config& c) {
  const std::vector<View> views = c.profile().shownViews();
  if (std::find(views.begin(), views.end(), View::MyRaces) == views.end()) return false;
  Outside clock;
  clock.localTime = localTime;
  return SavedDay(storage, clock).load(c.profile(), c.display);
}

void begin(const Config& c) {
  setConfig(c);
  fetcher = new Fetcher();
  savedDay = new SavedDay(storage, outside);
  outside.get = [](const std::string& url, std::string& body, const char* stopAt) {
    return fetcher->get(url, body, stopAt);
  };
  outside.millis = [] { return (uint32_t)millis(); };
  outside.localTime = localTime;
  outside.read = [](const std::string& url, const std::function<void(const char*, size_t)>& use) {
    Pieces pieces(use);
    return fetcher->read(url, pieces) && !pieces.noRoom;
  };
  xTaskCreatePinnedToCore(run, "feed", 12 * 1024, nullptr, 1, nullptr, 0);
}

void setConfig(const Config& c) {
  std::lock_guard<std::mutex> hold(lock);
  bool same = !config.profiles.empty() && sameSource(config.profile(), c.profile());
  if (c.display.racer != config.display.racer || c.display.transponders != config.display.transponders) {
    shared.coming.reset();  // marked for somebody else; the next read, which can take a while, marks them again
    shared.savedAt = {};
  }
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
