#pragma once
#include <cstdint>
#include <ctime>
#include <functional>
#include <string>

#include "config.h"
#include "model.h"
#include "rctc.h"

// The outside world, so the same code runs on the device, in the simulator and in tests.
struct Outside {
  // Fetches a URL. `stopAt`, if not null, marks where the useful part of a page ends.
  std::function<bool(const std::string& url, std::string& body, const char* stopAt)> get;
  std::function<uint32_t()> millis;
  std::function<bool(tm& now)> localTime;  // false until the time is known
};

// Follows the meeting one profile points at. Each step makes the requests that are due and
// returns how many milliseconds to wait before the next.
class Follower {
 public:
  Follower(const Profile& p, const Outside& out) : p_(p), out_(out) {}

  uint32_t step() { return p_.source == Source::Rctc ? stepRctc() : stepRcResults(); }

  Snapshot data;
  std::string status;  // a problem to show, empty for none

 private:
  uint32_t stepRctc();
  uint32_t stepRcResults();
  bool due(uint32_t& last, uint32_t every);
  void result(bool ok, const std::string& problem);

  const Profile p_;
  const Outside& out_;
  rctc::Races ids_;
  long meeting_ = 0;
  long lastRace_ = 0;
  int day_ = -1;
  int failures_ = 0;
  uint32_t venueAt_ = 0;
  uint32_t resultAt_ = 0;
  bool wasRacing_ = false;
};
