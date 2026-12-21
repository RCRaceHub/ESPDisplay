#pragma once
#include <string>

#include "model.h"

// Reads the RC-Results.com viewer pages. They are web pages, not an API, so every parser
// returns false when the page no longer looks as expected and leaves its output alone.
namespace rcresults {

extern const char* const kHost;  // "https://www.rc-results.com"
std::string venuePath(long venueId);
std::string livePath(long meetingId);
std::string meetingPath(long meetingId);
std::string racePath(long raceId);

// The venue's meeting on the given day (1-31, 1-12, e.g. 2026); 0 when there is none.
// False when the page isn't a venue page.
bool findMeeting(const std::string& html, int day, int month, int year, long& meetingId);

// The live race page. Sets event, phase, current, next, clock and live.
bool parseLive(const std::string& html, uint32_t now, Snapshot& out);

// The newest race with a result on a meeting page; 0 when there is none yet.
long newestRace(const std::string& html);

// A race result page. Sets lastRace and lastResult.
bool parseRace(const std::string& html, Snapshot& out);

}  // namespace rcresults
