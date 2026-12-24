#pragma once
#include <ctime>
#include <memory>
#include <string>

#include "config.h"
#include "model.h"

// Fetches race data in its own task, so a slow server never holds up the screen or the touch.
namespace feed {
void begin(const Config& c);
bool localTime(tm& now);  // false until the time is known
// Whether My races has something to show without a connection, kept from before a restart. Call before begin.
bool hasSavedDay(const Config& c);
void setConfig(const Config& c);  // switches to the active profile and drops the old data
void need(Views views);  // the views that can come up
// Looks for a racer in the club's heat lists, see DriverSearch. Asked again with the same words until the answer, which
// is JSON, says it is done. Never waits.
std::string findDrivers(const std::string& name, long venueId, long meetingId);
// The clubs on RC-Results, see clubList. Asked again in the same way.
std::string findClubs();
void get(Snapshot& data, std::string& status);
void setWeather(const std::shared_ptr<const Weather>& now);  // at the stand, for the race log
std::string raceLog();  // how it is doing, for the settings page
}  // namespace feed
