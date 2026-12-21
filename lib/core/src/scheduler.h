#pragma once
#include "config.h"
#include "model.h"

// Decides which view is on screen: the live race while one is on, else the profile's views in turn.
class Scheduler {
 public:
  void reset(uint32_t now);
  void tap(const Profile& p, const Snapshot& s, uint32_t now);  // next view, then hold it for a while
  View pick(const Profile& p, const Snapshot& s, uint32_t now);

 private:
  static constexpr uint32_t kHoldMs = 30000;
  View shown_ = View::Clock;
  size_t index_ = 0;
  uint32_t since_ = 0;
  uint32_t holdFrom_ = 0;
  bool holding_ = false;
};
