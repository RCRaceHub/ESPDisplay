#pragma once
#include "config.h"
#include "model.h"

// Decides which view is on screen: the live race while one is on, else the profile's views in turn.
// A view chosen from the menu stays on screen until another choice.
class Scheduler {
 public:
  void reset(uint32_t now);  // starts the profile's views again; a chosen view stays
  void choose(View v);
  void automatic(uint32_t now);
  bool isAutomatic() const { return !chosen_; }
  bool isChosen(View v) const { return chosen_ && view_ == v; }
  Views needed(const Profile& p) const;  // the views that can come up, so only their data is read
  View pick(const Profile& p, const Snapshot& s, uint32_t now);

 private:
  bool chosen_ = false;
  View view_ = View::Clock;  // the chosen one
  size_t index_ = 0;
  uint32_t since_ = 0;
};
