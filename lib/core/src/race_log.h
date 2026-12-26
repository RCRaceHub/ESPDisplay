#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "follower.h"

constexpr const char* kRaceLogFile = "/race-log.csv";  // on the card

// Writes the racer's own finished races to a spreadsheet file (CSV), a row for each race with its lap times at the end.
// It also keeps today's for the My day screen, which needs no card.
// It reads a race once its result is out, whichever screen is showing, and only while no race is on track.
class RaceLog {
 public:
  // The file, on the card.
  struct File {
    std::function<bool()> ready;  // whether there is a card; asked only when there is a race to read
    // Reads the file a piece at a time, or nothing if there is none yet. False when it can't be read.
    std::function<bool(const std::function<void(const char* piece, size_t size)>& use)> read;
    // Adds whole lines at the end, after the header in a new file. False when they aren't all there.
    std::function<bool(const std::string& lines, const std::string& header)> add;
  };

  RaceLog(const Outside& out, const File& file) : out_(out), file_(file) {}

  // Call after each step of the follower. Reads one race at most, which is two requests at most.
  void step(const Follower& f);

  std::shared_ptr<const Weather> weather;  // now, at the stand; null with no sensor
  // Today's races for this racer, null for none.
  DayRaces day(const std::string& racer) const;
  int added = 0;                           // races, since it started
  std::string problem;                     // why the last race isn't in the file, empty for none
  std::string summary() const;             // for the settings page

  static std::string header();

 private:
  // What is only known of a race as it ends.
  struct Seen {
    std::string event;  // this and the label are for RCTC only
    RaceLabel label;
    std::string time, temperature;  // empty when not known
  };
  // A finished race that hasn't been dealt with yet. There can be hundreds, when the display is switched on late in a
  // long day, and nothing was seen of those.
  struct Waiting {
    long id = 0;
    std::unique_ptr<Seen> seen;  // null for nothing
    int tries = 0;
    bool inDay = false;  // read for My day, and waiting for a card to be logged on
    int misses = 0;  // of those, how many when the site was there but the page wasn't
    uint32_t triedAt = 0;
  };
  struct Race {
    std::string date, time;  // 2026-12-23 and 14:05
    std::string event;
    RaceLabel label;
    Row row;
    int drivers = 0;
    std::vector<long> lapsMs;
    std::string note;
    std::string id;  // tells it from every other row in the file
  };
  enum class Result { Done, Again };

  struct DayEntry {
    long id = 0;
    std::string date;
    long long order = 0;
  };

  void notice(const Follower& f);
  Result logRcResults(const Follower& f, Waiting& w, bool card);
  Result logRctc(const Follower& f, Waiting& w, bool card);
  bool keepForDay(const Race& race, long id, long long order);
  void dropOldDays(const Follower& f);
  void dropFromDay(const std::function<bool(const DayEntry&)>& which);
  Result missed(Waiting& w);
  bool inFile(const std::string& id, bool& found);
  Result write(const Race& race, const Waiting& w);

  const Outside& out_;
  const File file_;
  std::string racer_;
  std::vector<DayEntry> entries_;
  DayRaces day_;  // one for each entry
  std::vector<long> known_;     // every race that has been put in `waiting_`
  std::vector<Waiting> waiting_;
  bool cutOff_ = false;         // the file ends in part of a row, as when the power went while it was written

  // To know which result belongs to the race that was seen to end.
  bool watching_ = false;
  bool wasRacing_ = false;
  uint32_t seenAt_ = 0;
  int ends_ = 0;  // seen since the last result came out
  std::string endTime_, endTemperature_;
};

// Looks for a row in the file, which grows all season, without holding it. A row that was cut off doesn't count.
class RowSearch {
 public:
  explicit RowSearch(const std::string& text) : text_(text) {}
  void add(const char* piece, size_t size);
  bool found = false;
  bool cutOff = false;  // the last row has no end

 private:
  const std::string text_;
  std::string last_;
  bool inRow_ = false;
};
