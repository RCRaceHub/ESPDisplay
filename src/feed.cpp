#include "feed.h"

#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <sys/time.h>

#include <mutex>

#include "rcresults.h"
#include "rctc.h"
#include "text.h"

namespace {

constexpr size_t kMaxBody = 48 * 1024;
constexpr uint32_t kMinute = 60000;

std::mutex lock;
Config config;        // guarded by lock
uint32_t version = 0;  // guarded by lock; goes up with every change of settings
Snapshot shared;      // guarded by lock
std::string status;   // guarded by lock

// Collects a response body. HTTPClient hands it over with any chunked encoding already removed.
class Body : public Stream {
 public:
  explicit Body(const char* stopAt) : stopAt_(stopAt) {}
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* p, size_t n) override {
    if (done_) return n;  // read and dropped, so the connection can be used again
    if (text.size() + n > kMaxBody) {
      tooBig = done_ = true;
      return n;
    }
    size_t from = text.size() > 32 ? text.size() - 32 : 0;
    text.append((const char*)p, n);
    if (stopAt_ && text.find(stopAt_, from) != std::string::npos) done_ = true;
    return n;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }

  std::string text;
  bool tooBig = false;

 private:
  const char* stopAt_;
  bool done_ = false;
};

class Fetcher {
 public:
  Fetcher() { tls_.useBuiltinCACertBundle(); }

  // `stopAt` marks where the useful part of a page ends.
  bool get(const std::string& url, std::string& out, const char* stopAt = nullptr) {
    static const char* kHeaders[] = {"Date"};
    NetworkClient& client = url.rfind("https:", 0) == 0 ? tls_ : plain_;
    http_.setReuse(true);
    http_.setConnectTimeout(5000);
    http_.setTimeout(8000);
    http_.setUserAgent("ESPDisplay");
    if (!http_.begin(client, url.c_str())) return false;
    http_.collectHeaders(kHeaders, 1);
    int code = http_.GET();
    Body body(stopAt);
    bool ok = code == HTTP_CODE_OK && http_.writeToStream(&body) >= 0 && !body.tooBig;
    if (ok) setTimeFrom(http_.header("Date").c_str());
    else log_w("GET %s: %d", url.c_str(), code);
    http_.end();
    out.swap(body.text);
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

// One profile's data. Each step makes the requests that are due and returns how long to wait.
class Follower {
 public:
  explicit Follower(const Profile& p) : p_(p) {}

  uint32_t step() { return p_.source == Source::Rctc ? stepRctc() : stepRcResults(); }

  Snapshot data;
  std::string status;

 private:
  bool due(uint32_t& last, uint32_t every) {
    if (last != 0 && millis() - last < every) return false;
    last = millis() | 1;
    return true;
  }

  // One failed request is common on track WiFi, so only a run of them is worth showing.
  void result(bool ok, const std::string& problem) {
    failures_ = ok ? 0 : failures_ + 1;
    if (ok) status.clear();
    else if (failures_ >= 3 || data.event.empty()) status = problem;
  }

  uint32_t stepRctc() {
    if (p_.rctcUrl.empty()) {
      status = "Set the RCTC address in the settings";
      return 2000;
    }
    std::string base = p_.rctcUrl + "/api/v1/boards", body;
    std::string event = p_.eventId > 0 ? "?eventId=" + std::to_string(p_.eventId) : "";
    bool ok = fetcher->get(base + "/now-next" + event, body) && rctc::parseNowNext(body, ids_, data);
    result(ok, "RCTC not reachable at " + p_.rctcUrl.substr(p_.rctcUrl.find("://") + 3));
    if (!ok) return 3000;
    if (ids_.currentId > 0) {
      std::string race = base + "/races/" + std::to_string(ids_.currentId);
      if (fetcher->get(race + "/live-timing", body)) rctc::parseLive(body, data);
      if (fetcher->get(race + "/clock", body)) rctc::parseClock(body, millis(), data);
    }
    // Asked for again now and then, since a referee can change a result.
    if (ids_.lastId > 0 && (ids_.lastId != lastRace_ || data.lastResult.empty() || due(resultAt_, kMinute)) &&
        fetcher->get(base + "/results" + event, body) && rctc::parseResults(body, data))
      lastRace_ = ids_.lastId;
    return data.phase == Phase::Racing ? 1500 : 3000;
  }

  uint32_t stepRcResults() {
    using namespace rcresults;
    std::string body;
    if (p_.meetingId > 0) {
      meeting_ = p_.meetingId;
    } else {
      if (p_.venueId <= 0) {
        status = "Set the club's venue number in the settings";
        return 2000;
      }
      tm now;
      if (!getLocalTime(&now, 0)) {
        status = "Waiting for the time";
        // Any answer from the site carries the time.
        fetcher->get(kHost + venuePath(p_.venueId), body, "<tbody");
        return 3000;
      }
      if (now.tm_yday != day_) {
        day_ = now.tm_yday;
        meeting_ = 0;
        venueAt_ = 0;
        data = Snapshot();
      }
      if (meeting_ == 0) {
        if (!due(venueAt_, 2 * kMinute)) return 2000;
        long found = 0;
        bool ok = fetcher->get(kHost + venuePath(p_.venueId), body, "</tbody>") &&
                  findMeeting(body, now.tm_mday, now.tm_mon + 1, now.tm_year + 1900, found);
        if (!ok) {
          venueAt_ = 0;
          status = "RC-Results not reachable";
          return 5000;
        }
        if (found == 0) {
          status = "No meeting on RC-Results today";
          return 2000;
        }
        meeting_ = found;
      }
    }

    bool got = fetcher->get(kHost + livePath(meeting_), body, "StatusLower");
    bool ok = got && parseLive(body, millis(), data);
    result(ok, got ? "Can't read the RC-Results page" : "RC-Results not reachable");
    if (data.phase != Phase::Racing && due(resultAt_, kMinute) &&
        fetcher->get(kHost + meetingPath(meeting_), body, "<footer")) {
      long newest = newestRace(body);
      if (newest > 0 && newest != lastRace_ && fetcher->get(kHost + racePath(newest), body, "<footer") &&
          parseRace(body, data))
        lastRace_ = newest;
    }
    return 5000;
  }

  const Profile p_;
  rctc::Races ids_;
  long meeting_ = 0;
  long lastRace_ = 0;
  int day_ = -1;
  int failures_ = 0;
  uint32_t venueAt_ = 0;
  uint32_t resultAt_ = 0;
};

void run(void*) {
  Follower* follower = nullptr;
  uint32_t seen = 0, waitFrom = 0, wait = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(50));
    Config c;
    bool changed;
    {
      std::lock_guard<std::mutex> hold(lock);
      changed = version != seen;
      seen = version;
      if (changed || WiFi.status() != WL_CONNECTED) c = config;
    }
    if (changed) {
      delete follower;
      follower = new Follower(c.profile());
      wait = 0;
    }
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
    if (millis() - waitFrom < wait) continue;
    wait = follower->step();
    waitFrom = millis();
    std::lock_guard<std::mutex> hold(lock);
    if (version != seen) continue;  // the profile changed while this was being fetched
    shared = follower->data;
    status = follower->status;
  }
}

}  // namespace

namespace feed {

void begin(const Config& c) {
  setConfig(c);
  fetcher = new Fetcher();
  xTaskCreatePinnedToCore(run, "feed", 12 * 1024, nullptr, 1, nullptr, 0);
}

void setConfig(const Config& c) {
  std::lock_guard<std::mutex> hold(lock);
  config = c;
  version++;
  shared = Snapshot();
  status = "Loading " + c.profile().name;
}

void get(Snapshot& data, std::string& text) {
  std::lock_guard<std::mutex> hold(lock);
  data = shared;
  text = status;
}

}  // namespace feed
