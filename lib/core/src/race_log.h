#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "follower.h"

// Writes the racer's own finished races to a spreadsheet file (CSV), a row for each race with its lap times at the end.
// It reads a race once its result is out, whichever screen is showing, and only while no race is on track.
class RaceLog {
 public:
  // The file, on the card.
  struct File {
    std::function<bool()> ready;  // whether there is a card to write to; asked only when there is a race to read
    // Whether the text is in the file, and whether the file is still empty or missing. False when it can't be read.
    std::function<bool(const std::string& text, bool& found, bool& empty)> look;
    // Adds whole lines at the end. False when they may not be there.
    std::function<bool(const std::string& lines)> add;
  };

  RaceLog(const Outside& out, const File& file) : out_(out), file_(file) {}

  // Call after each step of the follower. Reads one race at most, which is two requests at most.
  void step(const Follower& f);

  std::shared_ptr<const Weather> weather;  // now, at the stand; null with no sensor
  int added = 0;                           // races, since it started
  std::string problem;                     // why the last race isn't in the file, empty for none

  std::string summary() const;             // for the settings page

  static std::string header();

 private:
  struct Race {
    std::string date, time;  // 2026-12-23 and 14:05; the time is empty when it isn't known
    std::string event;
    RaceLabel label;
    Row row;
    int drivers = 0;
    std::vector<long> lapsMs;
    std::string note;
    std::string id;     // tells it from every other row in the file
    bool justNow = false;
  };
  enum class Result { Done, Again };

  Result readRcResults(const Follower& f, long id, Race& race, bool& mine);
  Result readRctc(const Follower& f, long id, Race& race, bool& mine);
  Result write(const Race& race);
  bool failedTooOften() { return ++failures_ >= 5; }

  const Outside& out_;
  const File file_;
  std::string racer_;         // whose races `handled_` is about
  std::vector<long> handled_;  // read already, whether or not the racer was in them
  std::vector<long> before_;   // finished before the display was watching
  bool watching_ = false;
  int failures_ = 0;           // to read one race
  bool waiting_ = false;       // to try again, since waitFrom_
  uint32_t waitFrom_ = 0;
};
