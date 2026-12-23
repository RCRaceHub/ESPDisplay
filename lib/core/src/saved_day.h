#pragma once
#include <functional>
#include <string>

#include "follower.h"

// Keeps the races still to come in storage, so that My races has something to show after a restart with no
// connection. The board's clock doesn't run without power, so it may not know if they are today's: they are shown
// with the date they were read, and dropped once the date is known to be another.
class SavedDay {
 public:
  struct Storage {
    std::function<std::string()> read;                    // empty for nothing kept
    std::function<bool(const std::string& text)> write;  // empty text removes it
  };

  SavedDay(const Storage& storage, const Outside& outside) : storage_(storage), out_(outside) {}

  // Reads what was kept. False when there is nothing for this profile and racer, or it is another day's.
  bool load(const Profile& p, const DisplayOptions& d);
  // The follower's data, with the kept races for as long as it hasn't read the lists itself.
  Snapshot shown(const Follower& f);
  // Call after each step of the follower. Removes another day's, and writes at most once a minute and only what is new, to spare the flash.
  void keep(const Follower& f);

 private:
  bool isAnotherDay();  // once the date is known; what is stored is then removed

  const Storage storage_;
  const Outside& out_;
  Snapshot saved_;    // `coming` is null when there is nothing to show
  std::string whose_;  // the profile and racer it was read for
  int storedYear_ = 0, storedDay_ = -1;  // when what is in storage was written, -1 for nothing there
  size_t written_ = 0;   // a hash of it, 0 = not written since the start
  uint32_t keptAt_ = 0;
  uint32_t liveAt_ = 0;  // when the follower first had races, though not all it should
};
