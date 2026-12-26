#include "race_times.h"

#include <algorithm>

static constexpr uint32_t kMinute = 60000;
static constexpr size_t kGaps = 5;                  // so that it follows a day that speeds up or slows down
static constexpr uint32_t kTurnaroundMs = 3 * kMinute;  // between two races, until it has been measured. A guess
static constexpr uint32_t kUnseenMs = kMinute;      // a race can come and go in a longer time than this
static constexpr uint32_t kLongestGap = 30 * kMinute;  // more is a break

void RaceTimes::see(const Now& n, uint32_t now) {
  const bool watched = seen_ && now - seenAt_ <= kUnseenMs;
  if (!watched) startKnown_ = false;
  if (n.racing && (!watched || !racing_ || n.race != race_ || !startKnown_)) {
    const uint32_t start = now - (uint32_t)std::max(0L, n.elapsedMs);
    // The same race again was stopped and started afresh, which says nothing about the time between two.
    if (startKnown_ && n.race != race_ && start - startedAt_ <= kLongestGap) {
      gaps_.push_back(start - startedAt_);
      if (gaps_.size() > kGaps) gaps_.erase(gaps_.begin());
    }
    startedAt_ = start;
    startKnown_ = n.elapsedMs >= 0 || (watched && !racing_);
    race_ = n.race;
  }
  seen_ = true;
  seenAt_ = now;
  racing_ = n.racing;
  if (n.lengthMs > 0) lengthMs_ = n.lengthMs;
  countdownMs_ = n.countdownMs;
}

// The middle one, as a break or a restart makes one of them long. The guess counts as one until there are a few.
uint32_t RaceTimes::every() const {
  std::vector<uint32_t> all = gaps_;
  if (all.size() < 3 && lengthMs_ > 0) all.push_back((uint32_t)lengthMs_ + kTurnaroundMs);
  if (all.empty()) return 0;
  auto middle = all.begin() + (all.size() - 1) / 2;
  std::nth_element(all.begin(), middle, all.end());
  return *middle;
}

RaceStarts RaceTimes::next(uint32_t now) const {
  RaceStarts s;
  const uint32_t gap = every();
  if (gap == 0 || !seen_) return s;
  if (countdownMs_ >= 0) {
    s.nextAt = seenAt_ + (uint32_t)countdownMs_;
  } else {
    if (!startKnown_) return s;
    const uint32_t since = now - startedAt_;
    if (!racing_ && since > 3 * gap) return s;  // a break, and there is no telling how long
    s.nextAt = since < gap ? startedAt_ + gap : now;  // late, so any time now
  }
  s.everyMs = gap;
  return s;
}
