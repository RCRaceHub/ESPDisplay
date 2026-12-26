#include "race_times.h"

#include <algorithm>

static constexpr uint32_t kMinute = 60000;
static constexpr size_t kWaits = 5;                    // so that it follows a day that speeds up or slows down
static constexpr int32_t kFirstWaitMs = kMinute;       // until it has been measured. A guess on the short side: too late misses the race
static constexpr uint32_t kUnseenMs = kMinute;         // a race can come and go in a longer time than this
static constexpr uint32_t kLongestGap = 30 * kMinute;  // from start to start; more is a break
static constexpr long kBackMs = 5000;                  // a race's time that goes back by more has started afresh

std::string partOf(const ComingRace& race) { return race.round.substr(0, race.round.rfind(' ')); }

void RaceTimes::see(const Now& n, uint32_t now) {
  const bool watched = seen_ && now - seenAt_ <= kUnseenMs;
  if (!watched) startKnown_ = false;
  if (n.lengthMs > 0) lengthMs_ = n.lengthMs;
  const bool afresh = n.elapsedMs >= 0 && n.elapsedMs + kBackMs < elapsedMs_;
  if (n.racing && (!watched || !racing_ || n.race != race_ || !startKnown_ || afresh)) {
    const uint32_t start = now - (uint32_t)std::max(0L, n.elapsedMs);
    // The same race started afresh says nothing about the time between two.
    if (startKnown_ && n.race != race_ && start - startedAt_ <= kLongestGap) {
      // Without the race's length, as that can be another one after practice or in the finals.
      waits_.push_back((int32_t)(start - startedAt_) - (int32_t)startedLengthMs_);
      if (waits_.size() > kWaits) waits_.erase(waits_.begin());
    }
    startedAt_ = start;
    startedLengthMs_ = lengthMs_;
    startKnown_ = n.elapsedMs >= 0 || (watched && !racing_);
    race_ = n.race;
  }
  seen_ = true;
  seenAt_ = now;
  racing_ = n.racing;
  elapsedMs_ = n.racing ? n.elapsedMs : -1;
  countdownMs_ = n.countdownMs;
}

// The middle one, as a break or a restart makes one of them long. The guess counts as one until there are a few.
int32_t RaceTimes::wait() const {
  std::vector<int32_t> all = waits_;
  if (all.size() < 3 && lengthMs_ > 0) all.push_back(kFirstWaitMs);
  auto middle = all.begin() + (all.size() - 1) / 2;
  std::nth_element(all.begin(), middle, all.end());
  return *middle;
}

RaceStarts RaceTimes::next(uint32_t now) const {
  RaceStarts s;
  if (!seen_ || (lengthMs_ == 0 && waits_.empty())) return s;
  const int32_t gap = std::max<int32_t>((int32_t)lengthMs_ + wait(), 1000);
  if (countdownMs_ >= 0) {
    s.nextAt = seenAt_ + (uint32_t)countdownMs_;
  } else {
    if (!startKnown_) return s;
    const uint32_t since = now - startedAt_, until = (uint32_t)std::max<int32_t>((int32_t)startedLengthMs_ + wait(), 1000);
    if (!racing_ && since > 3 * until) return s;  // a break, and there is no telling how long
    s.nextAt = since < until ? startedAt_ + until : now;  // late, so any time now
  }
  s.everyMs = gap;
  return s;
}
