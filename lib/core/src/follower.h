#pragma once
#include <cstdint>
#include <ctime>
#include <functional>
#include <string>

#include "config.h"
#include "model.h"
#include "race_times.h"
#include "rcresults.h"
#include "rctc.h"

// The outside world, so the same code runs on the device, in the simulator and in tests.
struct Outside {
  // Fetches a URL. `stopAt`, if not null, marks where the useful part of a page ends.
  std::function<bool(const std::string& url, std::string& body, const char* stopAt)> get;
  std::function<uint32_t()> millis;
  std::function<bool(tm& now)> localTime;  // false until the time is known
  // Fetches a URL whose answer may be too big to hold, a piece at a time. False when it didn't all arrive.
  std::function<bool(const std::string& url, const std::function<void(const char* piece, size_t size)>& use)> read;
};

// Follows the meeting one profile points at. Each step makes the requests that are due and
// returns how many milliseconds to wait before the next.
class Follower {
 public:
  // A race as the lists have it, without the columns of a Row it has no use for: a big meeting has many drivers.
  struct Driver {
    std::string car, name;
    uint32_t transponder = 0;  // 0 = not known
  };

  Follower(const Profile& p, const Outside& out) : p_(p), out_(out) {}

  uint32_t step();

  Snapshot data;
  Views need;          // the views to read data for, besides the race itself
  std::string racer;   // whose races to mark in `coming`
  std::string transponders;  // theirs, to tell when the lists have another one; empty for not known
  std::string status;  // a problem to show, empty for none
  bool listsRead = false;  // `data.coming` has all it should: no list it needs has failed to load
  const Profile& profile() const { return p_; }

  // For the race log. The races with a result, in running order: all of the meeting's from RC-Results, and RCTC's last.
  std::vector<long> finished;
  bool finishedKnown = false;  // they have been read, if only to find there are none
  RaceLabel finishedLabel;     // of the last one; RCTC only
  long onTrack = 0;            // the race on now; RCTC only
  bool reached = false;        // the last step got the race that is on, so `data` is up to date

 private:
  uint32_t stepRctc();
  uint32_t stepRcResults();
  uint32_t untilNext();
  void readOrder(const std::string& site);
  void readDrivers(const std::string& site);
  void listRaces(const std::string& site);
  void listRctcRaces();
  void readPractice(const std::string& boards);
  void findOwn(Practice& now, const Practice* before) const;
  struct Heat {
    int race = 0;
    std::string name;
    std::vector<Driver> drivers;
  };
  bool nextPlace(rcresults::Place& at, const std::string& site);
  const std::vector<Heat>& racesIn(const std::string& part, const std::string& site);
  const Driver* find(const std::vector<Driver>& drivers) const;
  void mark(ComingRace& race, const std::vector<Driver>& drivers) const;
  uint32_t notTheirs(const Driver& d) const;
  const Driver* canMoveUpTo(const Heat& race, const std::vector<Heat>& all) const;
  void timeRaces(long race, bool counting);
  void setComing(std::vector<ComingRace> coming);
  bool due(uint32_t& last, uint32_t every);
  void result(bool ok, const std::string& problem);

  const Profile p_;
  const Outside& out_;
  rctc::Races ids_;
  long meeting_ = 0;
  long lastRace_ = 0;
  int day_ = -1;
  int failures_ = 0;
  RaceTimes times_;
  std::string partRaced_;  // the part of the meeting the last race on track was in
  uint32_t venueAt_ = 0;
  uint32_t resultAt_ = 0;
  bool wasRacing_ = false;
  bool resultSoon_ = false;  // RC-Results: a race has just ended and its result isn't in yet
  uint32_t racedAt_ = 0;     // when it was seen to have ended
  uint32_t quietSince_ = 0;  // RC-Results: with no race on and no countdown; 0 = there is one
  // The qualifying order, and the races' drivers. The listings are RC-Results' only.
  uint32_t orderAt_ = 0;
  uint32_t driversAt_ = 0;
  long driversOf_ = 0;  // the race the drivers were read for; RCTC only
  long orderOf_ = 0;    // the listing
  long orderRace_ = 0;  // the newest result when it was read
  bool orderRead_ = false;
  struct Listings {
    long practice = 0, heats = 0, finals = 0, order = 0, newestRace = 0;
  } listings_;
  bool meetingRead_ = false;
  // Who is in each race of a round, for practice, qualifying and the finals.
  struct RaceList {
    long id = 0;
    uint32_t readAt = 0;
    bool failed = false;  // to load in full, and there is no older copy
    std::vector<Heat> races;
  } lists_[3];
  bool driversRead_ = false;  // RCTC: the next race's have been asked for and answered
  bool driversOpen_ = false;  // RCTC: some of the next race's are still to move up
  std::vector<rctc::ListedRace> listed_;  // RCTC's
  uint32_t listedAt_ = 0;
  bool listedRead_ = false;
  int listedFailures_ = 0;  // for this event, until it has been read
  std::string markedFor_;   // whose races `data.coming` marks
  long listedOf_ = 0;    // the event
  std::shared_ptr<const Practice> practice_;  // RCTC: as in `data`, which starts again with each event
  std::string practiceFor_;  // whose laps it has picked out
  uint32_t practiceAt_ = 0;
  int practiceFailures_ = 0;
  bool practiceGiven_ = false;  // this RCTC is new enough to have it
  bool raceWasOn_ = false;
  long listedNext_ = 0;  // the next race when it was read
  rcresults::Place place_;
};
