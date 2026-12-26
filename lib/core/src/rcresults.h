#pragma once
#include <functional>
#include <string>
#include <vector>

#include "model.h"

// Reads the RC-Results.com viewer pages. They are web pages, not an API, so every parser
// returns false when the page no longer looks as expected and leaves its output alone.
namespace rcresults {

extern const char* const kHost;  // "https://www.rc-results.com"
std::string clubsPath();
std::string venuePath(long venueId);
std::string livePath(long meetingId);
std::string meetingPath(long meetingId);
std::string racePath(long raceId);
std::string listingPath(long listingId);
std::string driverPath(long raceId, long driverId);

// Finds the links, "<a ..>..</a>", in a page that arrives in pieces. One with no end is given up to the next.
class Links {
 public:
  void add(const char* piece, size_t size, const std::function<void(const std::string&)>& use);

 private:
  std::string link_;  // the one being read
};

struct Club {
  long id;  // its venueId
  std::string name;
};
// Picks the clubs out of the site's front page as it arrives. There isn't always the memory to hold the page.
class ClubPage {
 public:
  void add(const char* piece, size_t size);
  std::vector<Club> clubs;

 private:
  void link(const std::string& html);
  Links links_;
};

// The venue's meeting on the given day (1-31, 1-12, e.g. 2026); 0 when there is none.
// False when the page isn't a venue page.
bool findMeeting(const std::string& html, int day, int month, int year, long& meetingId);

// The venue's meetings in the order of the page, which has the newest first.
std::vector<long> newestMeetings(const std::string& html, size_t most);

// Where the race on the live page comes in the meeting; 0 = not known.
struct Place {
  std::string part;  // "Practice", "Qualifying" or "Finals"
  int round = 0, rounds = 0;
  int race = 0, races = 0;  // in the round
};

// The live race page. Sets event, phase, current, next, clock and live.
bool parseLive(const std::string& html, uint32_t now, Snapshot& out, Place* place = nullptr);

// Picks the links out of a meeting page as it arrives. The page has several for each race that has been run, so by the
// end of a long day there isn't the memory to hold it.
class MeetingPage {
 public:
  void add(const char* piece, size_t size);
  std::vector<long> finished;  // every race with a result, in running order
  // The newest listing of each kind; 0 when there is none.
  long practice = 0, heats = 0, finals = 0, order = 0;

 private:
  void link(const std::string& html);
  Links links_;
};

// A listing page, a table for each race or class. False when it has no drivers in it, or isn't a listing.
bool parseListing(const std::string& html, std::vector<Table>& out);

// A race result page. Sets lastRace and lastResult.
bool parseRace(const std::string& html, Snapshot& out);

// The meeting a race result page belongs to, with its date as 2026-12-13.
bool parseMeetingOf(const std::string& html, std::string& date, std::string& event);
// The number for driverPath of the driver with this name on a race result page; 0 when there is none.
long findDriver(const std::string& html, const std::string& name);
// A driver's page for one race: each of their lap times, in order.
bool parseLaps(const std::string& html, std::vector<long>& lapsMs);

}  // namespace rcresults
