#pragma once
#include <cstdint>
#include <ctime>
#include <memory>
#include <string>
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

  long at(uint32_t now) const {
    long v = ms + direction * (long)(now - readAt);
    return v < 0 ? 0 : v;
  }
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

struct Snapshot {
  std::string event;
  bool connected = true;  // false while the source can't be read, so the rest may be out of date
  uint32_t readAt = 0;    // device millis() when the race on track was last read
  Phase phase = Phase::None;
  RaceLabel current;
  RaceLabel next;
  RaceClock clock;
  std::vector<Row> live;
  RaceLabel lastRace;
  std::vector<Row> lastResult;
  Tables qualifying;      // by class; null until known, never empty
  RaceLabel driversRace;  // the next race to start, for `drivers`
  std::vector<Row> drivers;
  std::shared_ptr<const std::vector<ComingRace>> coming;  // in running order; null until known
  std::string notComing;   // what to say when the racer is in none of them
  bool racerFound = false;  // in any list, so the name is right
  tm savedAt = {};          // when `coming` was read, if it is from before a restart; tm_mday 0 = it is up to date
  bool isSaved() const { return savedAt.tm_mday > 0; }
  std::string listedAs;     // who has the racer's transponder in the lists, when the racer isn't in them
  std::shared_ptr<const Weather> weather;  // from the stand, whichever the source; null with no sensor
  bool picture = false;  // whether there may be one to show; App keeps it
};

// Fills lapsDown and gapMs from laps and total time, for sources that don't give them.
void fillGaps(std::vector<Row>& rows);
