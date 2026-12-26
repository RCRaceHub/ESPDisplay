#include "scheduler.h"

// The usual few minutes between two races aren't a break: racers want the last result and what is next then.
// With a long countdown running it is sure to be one, so that takes less.
static constexpr uint32_t kBreakMs = 5 * 60000, kTimedBreakMs = 2 * 60000;
static constexpr long kStartsSoonMs = 5 * 60000;

static bool countingDown(const Snapshot& s) { return s.clock.known && s.clock.direction < 0; }

static bool nothingOn(const Snapshot& s, bool racerNamed, uint32_t now) {
  // With no connection there is no telling, and what was read last is worth more than a logo.
  if (!s.connected || s.event.empty() || s.raceOn() || s.practising()) return false;
  if (countingDown(s) && s.clock.at(now) <= kStartsSoonMs) return false;
  // A racer whose race is next has to see that, also when it only may be theirs. Saved races can be long over.
  if (!racerNamed || s.isSaved() || !s.coming || s.coming->empty()) return true;
  const ComingRace& next = s.coming->front();
  return !next.mine && !next.maybe && !next.open && next.driversKnown;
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
    case View::MyDay: return s.day != nullptr;
    case View::Weather: return s.weather != nullptr;
    case View::Picture: return s.picture;
    case View::Practice: return s.practice != nullptr;
  }
  return false;
}

void Scheduler::rewind(uint32_t now) {
  index_ = 0;
  since_ = now;
}

void Scheduler::reset(uint32_t now) {
  rewind(now);
  quiet_ = false;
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
  if (chosen_) {
    n.set((size_t)view_);
    return n;
  }
  for (View v : p.shownViews()) n.set((size_t)v);
  if (canShow(p.source, View::Practice)) n.set((size_t)View::Practice);
  return n;
}

bool Scheduler::inBreak(const Profile& p, const Snapshot& s, bool racerNamed, uint32_t now) {
  const bool was = quiet_;
  quiet_ = nothingOn(s, racerNamed, now);
  if (quiet_ && !was) quietSince_ = now;
  return quiet_ && !chosen_ && p.logoInBreaks && now - quietSince_ >= (countingDown(s) ? kTimedBreakMs : kBreakMs);
}

View Scheduler::pick(const Profile& p, const Snapshot& s, uint32_t now) {
  if (chosen_ && !canShow(p.source, view_)) automatic(now);  // chosen with another profile
  if (chosen_) return view_;
  if (s.practising() && canShow(p.source, View::Practice)) {
    since_ = now;
    return View::Practice;
  }
  if (p.followRace && s.raceOn() && canShow(p.source, View::Live)) {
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
