// Runs src/timekeeping.cpp with a pretend clock. Run with: make test
#include "timekeeping.h"

#include <Arduino.h>
#include <esp_sntp.h>
#include <sys/time.h>

#include <cstdio>

static int checks = 0, failures = 0;
#define OK(x) \
  do { \
    checks++; \
    if (!(x)) { \
      failures++; \
      printf("test_time.cpp:%d: %s\n", __LINE__, #x); \
    } \
  } while (0)

static time_t theTime = 5;  // seconds since the power came on
static void (*synced)(timeval*) = nullptr;
extern "C" time_t __wrap_time(time_t* t) {
  if (t) *t = theTime;
  return theTime;
}
extern "C" int __wrap_settimeofday(const timeval* tv, const void*) {
  theTime = tv->tv_sec;
  return 0;
}
static bool oneServer = false;
void configTzTime(const char*, const char* first, const char* second, const char* third) { oneServer = first && !second && !third; }
void sntp_set_time_sync_notification_cb(void (*callback)(timeval*)) { synced = callback; }

static void fromTheServers(time_t t) {
  timeval tv = {t, 0};
  theTime = t;
  synced(&tv);
}

int main() {
  using namespace timekeeping;
  constexpr long long day = 86400, today = 1798146000;
  tm t;
  begin("GMT0");
  OK(oneServer);  // two make it flood a name server that refuses
  OK(!now(t) && !sure(t) && state() == "{\"time\":0,\"from\":\"\"}");
  for (long long wrong : {0LL, -1LL, 1600000000LL, 4200000000LL, today * 1000}) offer(wrong, From::Phone);
  OK(!now(t));

  // A phone with the wrong date: good enough to show, not to delete by.
  offer(today - 3 * day, From::Phone);
  OK(now(t) && !sure(t) && state() == "{\"time\":1797886800,\"from\":\"phone\"}");
  offer(today, From::Phone);
  OK(theTime == today - 3 * day);
  begin("GMT0");  // after a restart, through which the clock runs on
  OK(now(t) && !sure(t));

  offer(today, From::RaceData);
  OK(theTime == today && sure(t) && state() == "{\"time\":1798146000,\"from\":\"race data\"}");
  offer(today + day, From::RaceData);
  offer(today + day, From::Phone);
  OK(theTime == today);
  fromTheServers(today + 2);
  OK(theTime == today + 2 && sure(t) && state() == "{\"time\":1798146002,\"from\":\"internet\"}");

  theTime = 5;  // the power went, with the mark left by chance
  OK(!now(t) && !sure(t) && state() == "{\"time\":0,\"from\":\"\"}");
  offer(today, From::Phone);
  fromTheServers(today + 1);
  OK(sure(t));
  printf("%d checks, %d failed\n", checks, failures);
  return failures != 0;
}
