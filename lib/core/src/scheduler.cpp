#include "scheduler.h"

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
}

void Scheduler::choose(View v) {
  chosen_ = true;
  view_ = v;
}

void Scheduler::automatic(uint32_t now) {
  chosen_ = false;
  reset(now);
}

View Scheduler::pick(const Profile& p, const Snapshot& s, uint32_t now) {
  if (chosen_) return view_;
  if (p.followRace && raceOn(s)) {
    since_ = now;
    return View::Live;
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
    return p.views[at];
  }
  return View::Clock;
}
