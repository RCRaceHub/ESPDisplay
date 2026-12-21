#include "scheduler.h"

#include <algorithm>

static bool raceOn(const Snapshot& s) {
  return s.phase == Phase::Racing || s.phase == Phase::Grid || s.phase == Phase::Stopped;
}

static bool hasData(View v, const Snapshot& s) {
  switch (v) {
    case View::Clock: return true;
    case View::NowNext: return !s.current.empty() || !s.next.empty();
    case View::Live: return !s.live.empty();
    case View::LastResult: return !s.lastResult.empty();
  }
  return false;
}

void Scheduler::reset(uint32_t now) {
  index_ = 0;
  since_ = now;
  holding_ = false;
}

void Scheduler::tap(const Profile& p, const Snapshot& s, uint32_t now) {
  std::vector<View> all = p.views;
  if (std::find(all.begin(), all.end(), View::Live) == all.end()) all.push_back(View::Live);
  size_t at = std::find(all.begin(), all.end(), shown_) - all.begin();
  if (at == all.size()) at = all.size() - 1;
  for (size_t i = 1; i <= all.size(); i++) {
    View v = all[(at + i) % all.size()];
    if (!hasData(v, s)) continue;
    shown_ = v;
    break;
  }
  holding_ = true;
  holdFrom_ = now;
}

View Scheduler::pick(const Profile& p, const Snapshot& s, uint32_t now) {
  if (holding_ && now - holdFrom_ < kHoldMs) return shown_;
  if (holding_) {
    holding_ = false;
    since_ = now;
  }
  if (p.followRace && raceOn(s)) {
    since_ = now;
    return shown_ = View::Live;
  }
  if (index_ >= p.views.size()) index_ = 0;
  if (now - since_ >= (uint32_t)p.dwellSec * 1000) {
    index_ = (index_ + 1) % p.views.size();
    since_ = now;
  }
  for (size_t i = 0; i < p.views.size(); i++) {
    size_t at = (index_ + i) % p.views.size();
    if (!hasData(p.views[at], s)) continue;
    index_ = at;
    return shown_ = p.views[at];
  }
  return shown_ = View::Clock;
}
