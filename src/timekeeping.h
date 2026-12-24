#pragma once
#include <ctime>
#include <string>

// The display has no clock that runs while it is off, so it has to be given the time at each start.
namespace timekeeping {
enum class From { Nowhere, Internet, RaceData, Phone };

// Asks the time servers from now on. `zone` is a POSIX time zone.
void begin(const char* zone);
bool now(tm& local);  // false until the time is known
// For when the time servers can't be reached. Ignored once the time is known; the servers can still correct it.
void offer(long long sinceEpoch, From from);
std::string state();  // JSON for the settings page: the time, 0 when unknown, and where it came from
}  // namespace timekeeping
