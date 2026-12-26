#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "model.h"

// The part of the meeting a race is in: "Round 2" -> "Round", "Finals 1" -> "Finals".
std::string partOf(const ComingRace& race);

// Learns how long it takes from one race to the next, to tell when a later one is likely to start.
// Neither source gives out a timetable.
class RaceTimes {
 public:
  struct Now {
    long race = 0;           // tells it from the other races
    bool racing = false;     // also while it is stopped
    long elapsedMs = -1;     // since it started; -1 = not known
    long lengthMs = 0;       // of a race; 0 = not known
    long countdownMs = -1;   // to the next start; -1 = there is none
  };
  // Call each time the race on track has been read.
  void see(const Now& n, uint32_t now);
  RaceStarts next(uint32_t now) const;
  bool countingDown() const { return countdownMs_ >= 0; }

 private:
  int32_t wait() const;

  std::vector<int32_t> waits_;  // from the end of a race's time to the next start, the latest ones, oldest first
  long race_ = 0;
  bool seen_ = false, racing_ = false;
  bool startKnown_ = false;
  long elapsedMs_ = -1, startedLengthMs_ = 0;  // of the latest race
  uint32_t seenAt_ = 0, startedAt_ = 0;
  long lengthMs_ = 0, countdownMs_ = -1;
};
