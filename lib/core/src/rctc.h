#pragma once
#include <string>
#include <vector>

#include "model.h"

// Reads RCTimingControl's spectator board endpoints (/api/v1/boards/...).
namespace rctc {

struct Races {
  long eventId = 0;    // stays after it has ended, to tell when another one starts
  bool isOn = false;   // the event
  long currentId = 0;  // the race to show live: on track, stopped or on the grid
  long nextId = 0;
  long lastId = 0;
  RaceLabel last;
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

// GET /boards/practice. RCTC has it since after 0.2.0-alpha.6. It is read as it arrives, a car at a time: with 60 cars
// it is too big for the pieces that the display's memory is in after a while.
class PracticeReader {
 public:
  void add(const char* piece, size_t size);
  // Sets `out` to the session, or to null when there has been none. Which row is the racer's is for the caller to find.
  // False when it wasn't one. Once only, as the rows go with it.
  bool finish(std::shared_ptr<Practice>& out);

 private:
  void car();

  std::vector<PracticeRow> rows_;
  std::string rest_;  // the answer with a 0 for each car
  std::string car_;
  int depth_ = 0;
  bool quoted_ = false, escaped_ = false, bad_ = false;
};

// GET /api/v1/public/events/{id}/races: every race of the event in running order. RCTC has it switched off at first.
struct ListedRace {
  long id = 0;
  bool toCome = false;
  ComingRace race;
};
bool parseRaces(const std::string& json, std::vector<ListedRace>& out);
// A race as `coming` has it.
ComingRace comingRace(const RaceLabel& l);

// GET /api/v1/results/{raceId}: one driver's result and laps, picked out of a finished race. The answer has every lap of
// every driver, too much to hold in the display's memory, so it is read as it arrives.
class ResultReader {
 public:
  explicit ResultReader(const std::string& name) : name_(name) {}
  void add(const char* piece, size_t size);

  long long finishedAt = 0;  // seconds since 1970; 0 = not known
  int drivers = 0;           // in the race; 0 when it wasn't a result
  int found = 0;             // with the name
  Row row;                   // of the first of them
  long entryId = 0;
  bool retired = false, absent = false;
  std::vector<long> lapsMs;

 private:
  void object();  // reads text_, an object with no others in it, or the start of the answer

  const std::string name_;
  std::string text_;
  bool quoted_ = false, escaped_ = false, tooLong_ = false;
};

}  // namespace rctc
