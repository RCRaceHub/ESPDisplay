#pragma once
#include <cstdint>
#include <vector>

#include "model.h"

// Learns how long it is from the start of one race to the start of the next, to tell when a later one is likely to be.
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

 private:
  uint32_t every() const;

  std::vector<uint32_t> gaps_;  // the latest, oldest first
  long race_ = 0;
  bool seen_ = false, racing_ = false;
  bool startKnown_ = false;
  uint32_t seenAt_ = 0, startedAt_ = 0;
  long lengthMs_ = 0, countdownMs_ = -1;
};
