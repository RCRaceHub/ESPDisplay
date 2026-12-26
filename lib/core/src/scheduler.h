#pragma once
#include "config.h"
#include "model.h"

// Decides which view is on screen: open practice or the live race while one is on, else the profile's
// views in turn.
// A view chosen from the menu stays on screen until another choice.
class Scheduler {
 public:
  void reset(uint32_t now);  // starts the profile's views again; a chosen view stays
  void choose(View v);
  void automatic(uint32_t now);
  bool isAutomatic() const { return !chosen_; }
  bool isChosen(View v) const { return chosen_ && view_ == v; }
  Views needed(const Profile& p) const;  // the views that can come up, so only their data is read
  // Whether there is no meeting, or its racing has stopped, for long enough that the logo can take the place of the
  // views. Call often, as it times this; reset() starts that again. `racerNamed` is whether the settings say whose stand it is.
  bool inBreak(const Profile& p, const Snapshot& s, bool racerNamed, uint32_t now);
  void rewind(uint32_t now);  // to the first view
  View pick(const Profile& p, const Snapshot& s, uint32_t now);

 private:
  bool chosen_ = false;
  View view_ = View::Clock;  // the chosen one
  size_t index_ = 0;
  uint32_t since_ = 0;
  bool quiet_ = false;  // no racing, since quietSince_
  uint32_t quietSince_ = 0;
  bool noMeeting_ = false;  // at the last look
};
