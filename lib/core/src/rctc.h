#pragma once
#include <string>

#include "model.h"

// Reads RCTimingControl's spectator board endpoints (/api/v1/boards/...).
namespace rctc {

struct Races {
  long eventId = 0;
  long currentId = 0;  // the race to show live: on track, stopped or on the grid
  long nextId = 0;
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
// GET /boards/live-qualifying and /boards/qualifying. Sets qualifying; false when there is no order on it.
bool parseLiveQualifying(const std::string& json, Snapshot& out);
bool parseQualifying(const std::string& json, Snapshot& out);
// GET /boards/ticker. Sets drivers to the next race's, in grid order. `open` is whether some are still to move up from
// the final below.
bool parseTicker(const std::string& json, Snapshot& out, bool& open);

// GET /api/v1/public/events/{id}/races: every race of the event in running order. RCTC has it switched off at first.
struct ListedRace {
  long id = 0;
  bool toCome = false;
  ComingRace race;
};
bool parseRaces(const std::string& json, std::vector<ListedRace>& out);
// A race as `coming` has it.
ComingRace comingRace(const RaceLabel& l);

}  // namespace rctc
