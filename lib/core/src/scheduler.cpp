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
    case View::Qualifying: return s.qualifying != nullptr;
    case View::NextDrivers: return !s.drivers.empty();
    case View::MyRaces: return s.coming && !s.coming->empty();
    case View::Weather: return s.weather != nullptr;
    case View::Picture: return s.picture;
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

Views Scheduler::needed(const Profile& p) const {
  Views n;
  if (chosen_) n.set((size_t)view_);
  else
    for (View v : p.shownViews()) n.set((size_t)v);
  return n;
}

View Scheduler::pick(const Profile& p, const Snapshot& s, uint32_t now) {
  if (chosen_ && !canShow(p.source, view_)) automatic(now);  // chosen with another profile
  if (chosen_) return view_;
  if (p.followRace && raceOn(s) && canShow(p.source, View::Live)) {
    since_ = now;
    return View::Live;
  }
  const std::vector<View> views = p.shownViews();
  if (views.empty()) return View::Clock;
  if (index_ >= views.size()) index_ = 0;
  if (now - since_ >= (uint32_t)p.dwellSec * 1000) {
    index_ = (index_ + 1) % views.size();
    since_ = now;
  }
  for (size_t i = 0; i < views.size(); i++) {
    size_t at = (index_ + i) % views.size();
    if (!hasData(views[at], s)) continue;
    index_ = at;
    return views[at];
  }
  return View::Clock;
}
