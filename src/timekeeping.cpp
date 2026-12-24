#include "timekeeping.h"

#include <Arduino.h>
#include <esp_sntp.h>
#include <sys/time.h>

#include <atomic>

namespace {
constexpr time_t kEarliest = 1700000000, kLatest = 4102444800;  // 2023 and 2100: before or after is no real time
std::atomic<timekeeping::From> source{timekeeping::From::Nowhere};

bool known(time_t t) { return t > kEarliest; }
}  // namespace

namespace timekeeping {

void begin(const char* zone) {
  sntp_set_time_sync_notification_cb([](timeval*) { source = From::Internet; });
  configTzTime(zone, "pool.ntp.org", "time.google.com");
}

// Not Arduino's getLocalTime: with no time to wait, it now and then gives up before it has looked at the clock.
bool now(tm& local) {
  const time_t t = time(nullptr);
  localtime_r(&t, &local);
  return known(t);
}

void offer(long long sinceEpoch, From from) {
  if (known(time(nullptr)) || sinceEpoch <= kEarliest || sinceEpoch >= kLatest) return;
  const timeval tv = {(time_t)sinceEpoch, 0};
  settimeofday(&tv, nullptr);
  source = from;
}

std::string state() {
  static const char* const kNames[] = {"", "internet", "race data", "phone"};
  const time_t t = time(nullptr);
  return "{\"time\":" + std::to_string(known(t) ? (long long)t : 0) + ",\"from\":\"" + kNames[(int)source.load()] + "\"}";
}

}  // namespace timekeeping
