#pragma once
#include <string>

#include "model.h"

// Reads RCTimingControl's spectator board endpoints (/api/v1/boards/...).
namespace rctc {

struct Races {
  long currentId = 0;  // the race to show live: on track, stopped or on the grid
  long lastId = 0;
};

// GET /boards/now-next. Sets event, phase, current and next, and clears the live rows when nothing is on.
bool parseNowNext(const std::string& json, Races& ids, Snapshot& out);
// GET /boards/races/{id}/live-timing
bool parseLive(const std::string& json, Snapshot& out);
// GET /boards/races/{id}/clock
bool parseClock(const std::string& json, uint32_t now, Snapshot& out);
// GET /boards/results
bool parseResults(const std::string& json, Snapshot& out);

}  // namespace rctc
