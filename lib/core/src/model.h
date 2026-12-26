#pragma once
#include <cstdint>
#include <ctime>
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "weather.h"

// What the screen knows about the meeting, whichever source it came from.

enum class Phase { None, Waiting, Grid, Racing, Stopped };

struct Row {
  int pos = 0;
  std::string car;
  std::string name;
  int laps = 0;
  long totalMs = 0;  // 0 = not known
  long lastMs = 0;
  long bestMs = 0;
  int lapsDown = 0;
  long gapMs = -1;  // to the leader; -1 = no time gap
  int points = -1;  // in qualifying; -1 = not ranked on points
  uint32_t transponder = 0;  // 0 = not known
};

struct RaceLabel {
  std::string title;      // "Race 3 of 6"
  std::string className;  // "GT12" or "2wd - A Final"
  std::string round;      // "Qualifying, round 1 of 3"
  bool empty() const { return title.empty() && className.empty(); }
};

struct RaceClock {
  bool known = false;
  long ms = 0;
  int direction = 0;  // 1 counting up, -1 counting down, 0 stopped
  uint32_t readAt = 0;  // device millis() when ms was right
  long elapsedMs = -1;  // of the race on track; -1 = not known
  long lengthMs = 0;    // of the race; 0 = not known

  long at(uint32_t now) const {
    long v = ms + direction * (long)(now - readAt);
    return v < 0 ? 0 : v;
  }
};

// The drivers of a race, as they were read. Copies share them: the display has little memory, and several parts of it
// each keep a snapshot.
class Rows {
 public:
  Rows() = default;
  Rows(std::vector<Row> rows) {
    if (!rows.empty()) rows_ = std::make_shared<const std::vector<Row>>(std::move(rows));
  }
  Rows(std::initializer_list<Row> rows) : Rows(std::vector<Row>(rows)) {}

  operator const std::vector<Row>&() const { return all(); }
  bool empty() const { return !rows_; }
  size_t size() const { return all().size(); }
  const Row& operator[](size_t i) const { return all()[i]; }
  auto begin() const { return all().begin(); }
  auto end() const { return all().end(); }
  void clear() { rows_ = nullptr; }

 private:
  const std::vector<Row>& all() const {
    static const std::vector<Row> none;
    return rows_ ? *rows_ : none;
  }
  std::shared_ptr<const std::vector<Row>> rows_;  // null for none
};

// The order of one class, or the drivers in one race.
struct Table {
  int race = 0;  // its number in the round, for a race
  std::string name;
  std::vector<Row> rows;
};
// Shared, not copied, each time the screen takes a snapshot: a big meeting has many drivers.
using Tables = std::shared_ptr<const std::vector<Table>>;

// A race on now or still to come, for the racer whose stand this is.
struct ComingRace {
  std::string title;      // "Race 3"
  std::string className;
  std::string round;      // "Round 2" or "Finals 1"
  bool onTrack = false;
  bool driversKnown = false;
  bool mine = false;      // the racer is in it
  bool maybe = false;     // or will be, if they move up from the final below
  std::string car;        // their number in it, if known
  uint32_t otherTransponder = 0;  // what they are listed with, if it isn't one of theirs
  bool namesake = false;  // two drivers in it have the racer's name, and nothing tells which one they are
  bool open = false;  // more drivers can still be added; RCTC only
};

// When races are likely to start, worked out from the ones before.
struct RaceStarts {
  uint32_t everyMs = 0;  // from one to the next; 0 = not known, and then neither is `nextAt`
  uint32_t nextAt = 0;   // device millis() at which the next one to start does
};

// Open practice, which has no heats: each car's laps, for as long as the session lasts. RCTC only.
struct PracticeRow {
  std::string name;
  int laps = 0;
  long lastMs = 0;  // 0 = none yet, as for the other two
  long bestMs = 0;
  long averageMs = 0;  // of their best few laps in a row
  int runs = 0;        // times out on the track
};
struct Practice {
  std::string name;
  bool running = false;  // false once it has ended
  int averageOf = 0;     // how many laps `averageMs` is over
  std::vector<PracticeRow> rows;  // fastest lap first
  int own = -1;           // the racer's among `rows`; -1 for none
  bool namesake = false;  // more than one car has the racer's name, and `own` goes to whichever does a lap
  std::vector<long> recent;  // the racer's latest laps, newest first; 0 for one that went by unseen
};

// A race the racer has finished today.
struct DayRace {
  std::string round;  // "Round 2", "Final 1", or "Final" when there is no number
  std::string className;  // without the final
  Row row;
  std::string note;  // such as "Did not start"; empty for none
  std::string letter;  // of the final; empty for none
};
using DayRaces = std::shared_ptr<const std::vector<DayRace>>;  // in running order

struct Snapshot {
  std::string event;
  bool noneToday = false;  // no meeting is on
  bool connected = true;  // false while the source can't be read, so the rest may be out of date
  uint32_t readAt = 0;    // device millis() when the race on track was last read
  Phase phase = Phase::None;
  RaceLabel current;
  RaceLabel next;
  RaceClock clock;
  Rows live;
  RaceLabel lastRace;
  Rows lastResult;
  Tables qualifying;      // by class; null until known, never empty
  RaceLabel driversRace;  // the next race to start, for `drivers`
  Rows drivers;
  std::shared_ptr<const std::vector<ComingRace>> coming;  // in running order; null until known
  RaceStarts starts;
  std::string notComing;   // what to say when the racer is in none of them
  bool racerFound = false;  // in any list, so the name is right
  tm savedAt = {};          // when `coming` was read, if it is from before a restart; tm_mday 0 = it is up to date
  bool isSaved() const { return savedAt.tm_mday > 0; }
  bool raceOn() const { return phase == Phase::Racing || phase == Phase::Grid || phase == Phase::Stopped; }
  bool practising() const { return practice && practice->running && !raceOn(); }  // a race goes first
  std::string listedAs;     // who has the racer's transponder in the lists, when the racer isn't in them
  std::shared_ptr<const Practice> practice;  // on now, or the latest that has ended; null for none
  DayRaces day;  // null for none
  std::shared_ptr<const Weather> weather;  // from the stand, whichever the source; null with no sensor
  bool picture = false;  // whether there may be one to show; App keeps it
};

// Fills lapsDown and gapMs from laps and total time, for sources that don't give them.
void fillGaps(std::vector<Row>& rows);
