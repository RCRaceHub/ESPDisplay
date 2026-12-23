#pragma once
#include <string>
#include <vector>

#include "follower.h"

// Looks for a racer in the heat lists of a club's last few meetings, so they can pick out their transponders instead of
// typing them. RC-Results only: RCTC doesn't give transponder numbers out.
class DriverSearch {
 public:
  struct Entry {
    std::string name;
    uint32_t transponder;  // 0 = none listed
    std::string className;
  };

  // The profile says which club or meeting. Anybody who shares a word with `name` is found.
  DriverSearch(const Profile& p, const Outside& out, const std::string& name);

  // Makes one request, so that following a race isn't held up for long. True when there is no more to do.
  bool step();
  // For the settings page.
  std::string json() const;

  std::vector<Entry> found;  // just the name asked for first, then the newest meeting first
  std::string problem;       // why nothing could be read, empty for none
  std::string note;          // what may be missing from `found`

 private:
  bool finish(const std::string& why = "");
  void add(const std::string& name, uint32_t transponder, const std::string& className);

  const Profile p_;
  const Outside& out_;
  const std::string name_, site_;
  std::vector<long> meetings_;  // still to read, newest first
  long listing_ = 0;            // the heat list to read next
  int listsLeft_ = 3;
  bool listed_ = false, failed_ = false;
  bool venueRead_ = false, done_ = false;
};
