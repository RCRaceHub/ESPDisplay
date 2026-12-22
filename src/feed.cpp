#include "feed.h"

#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <sys/time.h>

#include <mutex>

#include "follower.h"
#include "text.h"

namespace {

constexpr size_t kMaxBody = 48 * 1024;

std::mutex lock;
Config config;        // guarded by lock
uint32_t version = 0;  // guarded by lock; goes up when the race data comes from somewhere else
Snapshot shared;      // guarded by lock
Views wanted;         // guarded by lock
std::string status;   // guarded by lock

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

class Fetcher {
 public:
  Fetcher() { tls_.useBuiltinCACertBundle(); }

  bool get(const std::string& url, std::string& out, const char* stopAt) {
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
    out.swap(body.page.text);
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

void run(void*) {
  Follower* follower = nullptr;
  uint32_t seen = 0, waitFrom = 0, wait = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(50));
    Config c;
    bool changed;
    Views need;
    std::string racer;
    {
      std::lock_guard<std::mutex> hold(lock);
      changed = version != seen;
      seen = version;
      need = wanted;
      racer = config.display.racer;
      if (changed || WiFi.status() != WL_CONNECTED) c = config;
    }
    if (changed) {
      delete follower;
      follower = new Follower(c.profile(), outside);
      wait = 0;
    }
    if ((need & ~follower->need).any()) wait = 0;  // one more to read for, such as from the menu
    if (racer != follower->racer) wait = 0;
    follower->need = need;
    follower->racer = racer;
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
  outside.get = [](const std::string& url, std::string& body, const char* stopAt) {
    return fetcher->get(url, body, stopAt);
  };
  outside.millis = [] { return (uint32_t)millis(); };
  outside.localTime = [](tm& now) { return getLocalTime(&now, 0); };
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

void get(Snapshot& data, std::string& text) {
  std::lock_guard<std::mutex> hold(lock);
  data = shared;
  text = status;
}

}  // namespace feed
