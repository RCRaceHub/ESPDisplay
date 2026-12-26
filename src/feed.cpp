#include "feed.h"

#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>
#include <WiFiMulti.h>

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
#include "timekeeping.h"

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
    // For a track network with no internet, where the time servers can't be reached.
    if (ok) timekeeping::offer(parseHttpDate(http_.header("Date").c_str()), timekeeping::From::RaceData);
    else log_w("GET %s: %d", url.c_str(), code);
    http_.end();
    return ok;
  }

 private:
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
  static std::unique_ptr<DriverSearch> running;
  static uint32_t number = 0;
  std::string answer;
  try {
    {
      std::lock_guard<std::mutex> hold(lock);
      if (search.number != number) {
        running.reset();
        number = search.number;
        running = std::make_unique<DriverSearch>(search.where, outside, search.name);
      }
    }
    if (!running || !running->step()) return;
    answer = running->json();
  } catch (const std::bad_alloc&) {  // unhandled, it restarts the display
    running.reset();
    answer = "{\"done\":true,\"problem\":\"Not enough memory. Try again\",\"note\":\"\",\"drivers\":[]}";
  }
  // For checking on the board: a long list is held next to the follower's.
  Serial.printf("Driver search done. Memory: %u bytes free, %u at the lowest\n", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap());
  std::lock_guard<std::mutex> hold(lock);
  if (search.number == number) search.answer.swap(answer);
  running.reset();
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

bool readLog(const std::function<void(const char*, size_t)>& use) {
  card::Mounted sd;
  if (!sd) return false;
  if (!sd.files().exists(kRaceLogFile)) return true;
  File f = sd.files().open(kRaceLogFile, "r");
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
                              return sd && sd.append(kRaceLogFile, lines, header);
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

// The task that fetches everything.
class Loop {
 public:
  void pass() {
    Config c;
    bool changed, resting;
    uint32_t latest;
    Views need;
    std::string racer, transponders;
    {
      std::lock_guard<std::mutex> hold(lock);
      latest = version;
      changed = latest != seen_;
      resting = !follower_ && latest == tried_ && millis() - waitFrom_ < wait_;  // out of memory a moment ago
      need = wanted;
      racer = config.display.racer;
      transponders = config.display.transponders;
      if (!resting && (changed || !follower_ || WiFi.status() != WL_CONNECTED)) c = config;
    }
    if (resting) {
      if (WiFi.status() == WL_CONNECTED) lookUp();  // the settings page doesn't have to wait as well
      return;
    }
    if (changed || !follower_) {
      tried_ = latest;
      follower_.reset();  // first, for its memory
      auto next = std::make_unique<Follower>(c.profile(), outside);
      if (changed) {
        log_.reset();
        log_ = std::make_unique<RaceLog>(outside, logFile);
        savedDay->load(c.profile(), c.display);
      }
      follower_ = std::move(next);
      seen_ = latest;  // only now, as any of this can run out of memory and has to be done again then
      wait_ = 0;
    }
    if ((need & ~follower_->need).any()) wait_ = 0;  // one more to read for, such as from the menu
    if (racer != follower_->racer || transponders != follower_->transponders) wait_ = 0;
    follower_->need = need;
    follower_->racer = racer;
    follower_->transponders = transponders;
    if (WiFi.status() != WL_CONNECTED) return join(c);
    joined_ = true;
    multi_.reset();
    lookUp();
    if (millis() - waitFrom_ < wait_) return;
    wait_ = follower_->step();
    waitFrom_ = millis();
    Snapshot data = savedDay->shown(*follower_);
    savedDay->keep(*follower_);
    if (!share(data, follower_->status)) return;
    try {
      logStep(*log_, *follower_);
    } catch (const std::bad_alloc&) {
      log_e("Out of memory for the race log");
    }
  }

  // Starts again with nothing held, which a restart of the whole display would do too.
  void shortOfMemory() {
    log_e("Out of memory: %u bytes free, %u in one piece", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
    follower_.reset();
    multi_.reset();
    wait_ = 10000;
    waitFrom_ = millis();
    std::lock_guard<std::mutex> hold(lock);
    shared.connected = false;    // the screen keeps what it has, which can get out of date
    status = "Short of memory";  // this has to fit too
  }

 private:
  // What the settings page has asked for.
  static void lookUp() {
    clubsStep();
    searchStep();
  }

  // Shows what was read. False when the profile or the racer has changed since.
  bool share(Snapshot& data, const std::string& text) {
    std::lock_guard<std::mutex> hold(lock);
    if (version != seen_ || follower_->racer != config.display.racer || follower_->transponders != config.display.transponders) return false;
    data.day = log_->day(follower_->racer);
    shared = std::move(data);
    status = text;
    return true;
  }

  // Tries the saved networks for a while.
  void join(const Config& c) {
    follower_->data.connected = false;  // until it has read something again, not just joined the WiFi
    Snapshot data = savedDay->shown(*follower_);
    if (!share(data, joined_ ? "WiFi lost, reconnecting" : "No WiFi yet. To set it up, tap for Settings")) return;
    // The same one from try to try, as it remembers which networks failed and goes on to the others.
    std::string networks;
    for (auto& n : c.networks) networks += n.ssid + "\n" + n.password + "\n";
    if (!multi_ || networks != multiFor_) {
      multi_ = std::make_unique<WiFiMulti>();
      for (auto& n : c.networks) multi_->addAP(n.ssid.c_str(), n.password.c_str());
      multiFor_ = networks;
    }
    multi_->run(10000);
    wait_ = 0;
  }

  std::unique_ptr<Follower> follower_;  // null at the start, and after running out of memory
  std::unique_ptr<RaceLog> log_;
  uint32_t seen_ = 0, tried_ = 0;       // the versions last taken up, and last begun on
  uint32_t waitFrom_ = 0, wait_ = 0;
  bool joined_ = false;
  std::unique_ptr<WiFiMulti> multi_;
  std::string multiFor_;
};

void run(void*) {
  Loop loop;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(50));
    try {
      loop.pass();
    } catch (const std::bad_alloc&) {
      loop.shortOfMemory();
    }
  }
}

}  // namespace

namespace feed {

bool hasSavedDay(const Config& c) {
  const std::vector<View> views = c.profile().shownViews();
  if (std::find(views.begin(), views.end(), View::MyRaces) == views.end()) return false;
  Outside clock;
  clock.localTime = timekeeping::sure;
  return SavedDay(storage, clock).load(c.profile(), c.display);
}

void begin(const Config& c) {
  setConfig(c);
  fetcher = new Fetcher();
  outside.get = [](const std::string& url, std::string& body, const char* stopAt) {
    return fetcher->get(url, body, stopAt);
  };
  outside.millis = [] { return (uint32_t)millis(); };
  outside.localTime = timekeeping::now;
  static Outside forSaving;
  forSaving.millis = outside.millis;
  forSaving.localTime = timekeeping::sure;  // it deletes the races of another day
  savedDay = new SavedDay(storage, forSaving);
  outside.read = [](const std::string& url, const std::function<void(const char*, size_t)>& use) {
    Pieces pieces(use);
    return fetcher->read(url, pieces) && !pieces.noRoom;
  };
  xTaskCreatePinnedToCore(run, "feed", 12 * 1024, nullptr, 1, nullptr, 0);
}

void setConfig(Config c) {
  std::lock_guard<std::mutex> hold(lock);
  bool same = !config.profiles.empty() && sameSource(config.profile(), c.profile());
  if (c.display.racer != config.display.racer || c.display.transponders != config.display.transponders) {
    shared.coming.reset();  // marked for somebody else; the next read, which can take a while, marks them again
    shared.savedAt = {};
    shared.practice.reset();
    shared.day.reset();
  }
  config = std::move(c);
  if (same) return;  // a change to the display or the screens keeps the race on show
  version++;
  shared = Snapshot();
  try {
    status = "Loading " + config.profile().name;
  } catch (const std::bad_alloc&) {
    status = "Loading";
  }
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
