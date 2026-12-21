#include "rcresults.h"

#include <cstdio>
#include <cstdlib>

#include "text.h"

void fillGaps(std::vector<Row>& rows) {
  if (rows.empty()) return;
  const Row lead = rows[0];
  for (Row& r : rows) {
    r.lapsDown = lead.laps > r.laps ? lead.laps - r.laps : 0;
    bool timed = r.laps == lead.laps && r.laps > 0 && r.totalMs >= lead.totalMs;
    r.gapMs = timed ? r.totalMs - lead.totalMs : -1;
  }
}

namespace rcresults {

const char* const kHost = "https://www.rc-results.com";

std::string venuePath(long id) { return "/Viewer/Main/VenueMeetings?venueId=" + std::to_string(id); }
std::string livePath(long id) { return "/Viewer/Main/LiveRace?meetingId=" + std::to_string(id); }
std::string meetingPath(long id) { return "/Viewer/Main/MeetingSummary?meetingId=" + std::to_string(id); }
std::string racePath(long id) { return "/Viewer/Main/RaceResult?raceId=" + std::to_string(id); }

bool findMeeting(const std::string& html, int day, int month, int year, long& meetingId) {
  static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  if (month < 1 || month > 12 || html.find("<tbody") == std::string::npos) return false;
  char date[24];
  snprintf(date, sizeof date, "%02d-%s-%04d", day, kMonths[month - 1], year);
  const std::string link = "MeetingSummary?meetingId=";
  meetingId = 0;
  for (size_t at = 0; (at = html.find(link, at)) != std::string::npos;) {
    at += link.size();
    size_t open = html.find('>', at);
    size_t close = html.find('<', at);
    if (open == std::string::npos || close == std::string::npos) break;
    if (close > open && trim(html.substr(open + 1, close - open - 1)) == date) {
      meetingId = atol(html.c_str() + at);
      break;
    }
  }
  return true;
}

// Columns are found by heading, so an added or moved column doesn't shift the others.
static bool parseTable(const std::string& html, size_t from, std::vector<Row>& rows) {
  std::string head, body, cell;
  if (!between(html, "<thead", "</thead>", from, head)) return false;
  if (!between(html, "<tbody", "</tbody>", from, body)) return false;
  int pos = -1, car = -1, driver = -1, result = -1, best = -1, col = 0;
  for (size_t at = 0; between(head, "<th ", "</th>", at, cell); col++) {
    std::string name = htmlText("<" + cell);
    if (name == "Pos") pos = col;
    else if (name == "Car") car = col;
    else if (name == "Driver") driver = col;
    else if (name == "Result") result = col;
    else if (name == "Best") best = col;
  }
  if (driver < 0 || result < 0) return false;
  rows.clear();
  std::string tr;
  for (size_t at = 0; between(body, "<tr", "</tr>", at, tr);) {
    Row r;
    col = 0;
    for (size_t c = 0; between(tr, "<td", "</td>", c, cell); col++) {
      std::string text = htmlText("<" + cell);
      if (col == pos) r.pos = atoi(text.c_str());
      else if (col == car) r.car = text;
      else if (col == driver) r.name = text;
      else if (col == best) r.bestMs = secondsToMs(text);
      else if (col == result) {
        r.laps = atoi(text.c_str());
        size_t slash = text.find('/');
        if (slash != std::string::npos) r.totalMs = secondsToMs(text.substr(slash + 1));
      }
    }
    if (r.pos == 0) r.pos = (int)rows.size() + 1;
    rows.push_back(r);
  }
  fillGaps(rows);
  return true;
}

// "Race 3 (of 6)" -> 3 and 6
static bool numberOf(const std::string& s, const char* word, int& n, int& total) {
  size_t at = s.find(word);
  return at != std::string::npos &&
         sscanf(s.c_str() + at + std::string(word).size(), " %d (of %d)", &n, &total) == 2;
}

static std::string afterDash(const std::string& s) {
  size_t at = s.find(" - ");
  return at == std::string::npos ? "" : trim(s.substr(at + 3));
}

bool parseLive(const std::string& html, uint32_t now, Snapshot& out) {
  size_t at = html.find("id=\"Content\"");
  if (at == std::string::npos) return false;
  std::string heading, details, colour, clock;
  size_t h = at;
  between(html, "<h4", "</h4>", h, heading);  // the venue
  if (!between(html, "<h4", "</h4>", h, heading)) return false;
  if (!between(html, "<p>", "</p>", h, details)) return false;
  if (!between(html, "background-color:", ";", h, colour)) return false;
  if (!between(html, "<h1>", "</h1>", h, clock)) return false;
  std::vector<Row> rows;
  if (!parseTable(html, h, rows)) return false;

  Snapshot s;
  s.lastRace = out.lastRace;
  s.lastResult = out.lastResult;
  s.event = afterDash(htmlText("<" + heading));

  // "Round 1 (of 3) - Qualifying<br/> Race 3 (of 6) - GT12<br/> Duration: 5:00"
  size_t br = details.find("<br");
  size_t br2 = br == std::string::npos ? br : details.find("<br", br + 3);
  std::string round = htmlText(details.substr(0, br));
  std::string race =
      br == std::string::npos ? "" : htmlText(details.substr(br, br2 == std::string::npos ? br2 : br2 - br));
  int n = 0, of = 0;
  if (numberOf(round, "Round", n, of))
    s.current.round = afterDash(round) + ", round " + std::to_string(n) + " of " + std::to_string(of);
  else
    s.current.round = round;
  if (numberOf(race, "Race", n, of)) {
    s.current.title = "Race " + std::to_string(n) + " of " + std::to_string(of);
    s.current.className = afterDash(race);
  } else {
    s.current.title = race;
  }

  // The bar on the page: green while racing, orange then red in the last part of the countdown,
  // black the rest of the time (counting down, or 0:00 when nothing is timed).
  colour = trim(colour);
  if (colour == "Green") s.phase = Phase::Racing;
  else if (colour == "Orange" || colour == "Red") s.phase = Phase::Grid;
  else s.phase = Phase::Waiting;

  std::string text = htmlText(clock);  // "Race 3 1:17"
  size_t space = text.rfind(' ');
  int a = 0, b = 0, c = 0;
  int parts = space == std::string::npos ? 0 : sscanf(text.c_str() + space + 1, "%d:%d:%d", &a, &b, &c);
  if (parts >= 2) {
    s.clock.known = true;
    s.clock.ms = (parts == 3 ? a * 3600L + b * 60L + c : a * 60L + b) * 1000L;
    s.clock.readAt = now;
    s.clock.direction = s.phase == Phase::Racing ? 1 : s.clock.ms > 0 ? -1 : 0;
  }

  if (s.phase == Phase::Racing) {
    if (n > 0 && n < of) s.next.title = "Race " + std::to_string(n + 1) + " of " + std::to_string(of);
  } else if (s.clock.ms > 0) {
    s.next = s.current;  // the page has already moved on to the race it is counting down to
  }
  s.live = rows;
  out = s;
  return true;
}

long newestRace(const std::string& html) {
  const std::string link = "RaceResult?raceId=";
  long newest = 0;
  for (size_t at = 0; (at = html.find(link, at)) != std::string::npos;) {
    at += link.size();
    long id = atol(html.c_str() + at);
    if (id > newest) newest = id;
  }
  return newest;
}

bool parseRace(const std::string& html, Snapshot& out) {
  size_t at = 0;
  std::string round, race;
  if (!between(html, "<h3>", "</h3>", at, round) || !between(html, "<h3>", "</h3>", at, race)) return false;
  std::vector<Row> rows;
  if (!parseTable(html, at, rows)) return false;
  race = htmlText(race);
  out.lastRace.title = race.substr(0, race.find(" - "));
  out.lastRace.className = afterDash(race);
  out.lastRace.round = htmlText(round);
  out.lastResult = rows;
  return true;
}

}  // namespace rcresults
