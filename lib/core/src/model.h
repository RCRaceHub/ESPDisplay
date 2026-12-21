#pragma once
#include <cstdint>
#include <string>
#include <vector>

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

struct Snapshot {
  std::string event;
  Phase phase = Phase::None;
  RaceLabel current;
  RaceLabel next;
  RaceClock clock;
  std::vector<Row> live;
  RaceLabel lastRace;
  std::vector<Row> lastResult;
};

// Fills lapsDown and gapMs from laps and total time, for sources that don't give them.
void fillGaps(std::vector<Row>& rows);
