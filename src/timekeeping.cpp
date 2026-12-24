#include "timekeeping.h"

#include <Arduino.h>
#include <esp_sntp.h>
#include <sys/time.h>

namespace {
constexpr time_t kEarliest = 1700000000, kLatest = 4102444800;  // 2023 and 2100: before or after is no real time

// Where the time came from. The clock runs on through a restart, so this does too. Random after a power cut.
constexpr uint32_t kMark = 0x71AE0000;
RTC_NOINIT_ATTR volatile uint32_t kept;

timekeeping::From source() {
  const uint32_t from = kept - kMark;
  return from <= (uint32_t)timekeeping::From::Phone ? (timekeeping::From)from : timekeeping::From::Nowhere;
}
void setSource(timekeeping::From from) { kept = kMark + (uint32_t)from; }

bool known(time_t t) { return t > kEarliest; }
}  // namespace

namespace timekeeping {

void begin(const char* zone) {
  sntp_set_time_sync_notification_cb([](timeval*) { setSource(From::Internet); });
  // Only one: with two, when a name server refuses to look them up, the ESP32 goes from one to the other without a
  // pause. That is thousands of lookups a minute, for which name servers block it. With one it waits longer each time.
  configTzTime(zone, "pool.ntp.org");
}

// Not Arduino's getLocalTime: with no time to wait, it now and then gives up before it has looked at the clock.
bool now(tm& local) {
  const time_t t = time(nullptr);
  localtime_r(&t, &local);
  return known(t);
}

bool sure(tm& local) { return now(local) && source() != From::Phone; }

void offer(long long sinceEpoch, From from) {
  const bool corrects = from == From::RaceData && source() == From::Phone;
  if ((known(time(nullptr)) && !corrects) || sinceEpoch <= kEarliest || sinceEpoch >= kLatest) return;
  const timeval tv = {(time_t)sinceEpoch, 0};
  settimeofday(&tv, nullptr);
  setSource(from);
}

std::string state() {
  static const char* const kNames[] = {"", "internet", "race data", "phone"};
  const time_t t = time(nullptr);
  return "{\"time\":" + std::to_string(known(t) ? (long long)t : 0) + ",\"from\":\"" + kNames[known(t) ? (int)source() : 0] + "\"}";
}

}  // namespace timekeeping
