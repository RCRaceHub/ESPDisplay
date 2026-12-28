#include "rcresults.h"

#include <algorithm>
#include <cctype>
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

std::string clubsPath() { return "/Viewer/"; }
std::string venuePath(long id) { return "/Viewer/Main/VenueMeetings?venueId=" + std::to_string(id); }
std::string livePath(long id) { return "/Viewer/Main/LiveRace?meetingId=" + std::to_string(id); }
std::string meetingPath(long id) { return "/Viewer/Main/MeetingSummary?meetingId=" + std::to_string(id); }
std::string racePath(long id) { return "/Viewer/Main/RaceResult?raceId=" + std::to_string(id); }
std::string listingPath(long id) { return "/Viewer/Main/Listing?listingId=" + std::to_string(id); }
std::string driverPath(long race, long driver) {
  return "/Viewer/Main/DriverResult?raceId=" + std::to_string(race) + "&driverId=" + std::to_string(driver);
}

void Links::add(const char* p, size_t size, const std::function<void(const std::string&)>& use) {
  constexpr size_t kLongest = 1024;  // far more than a link takes, and a limit if one has no end
  for (const char* end = p + size; p < end; p++) {
    if (*p == '<' && link_.size() < 3) link_.clear();
    link_ += *p;
    const size_t n = link_.size();
    if (n <= 3) {  // "<a " or nothing of interest
      if (link_[n - 1] != "<a "[n - 1] && !(n == 3 && isspace((unsigned char)*p))) link_.clear();
    } else if (*p == '>' && link_.compare(n - 4, 4, "</a>") == 0) {
      use(link_);
      link_.clear();
    } else if (n > 5 && link_.compare(n - 3, 3, "<a ") == 0) {  // the last one had no end
      use(link_);
      link_ = "<a ";
    } else if (n > kLongest) {
      link_.clear();
    }
  }
}

void ClubPage::add(const char* piece, size_t size) {
  links_.add(piece, size, [this](const std::string& html) { link(html); });
}

void ClubPage::link(const std::string& html) {
  static const std::string kClub = "VenueMeetings?venueId=", kEnd = "</a>";
  const size_t at = html.find(kClub);
  const size_t open = at == std::string::npos ? at : html.find('>', at);
  if (open == std::string::npos || html.compare(html.size() - kEnd.size(), kEnd.size(), kEnd) != 0) return;
  Club c{atol(html.c_str() + at + kClub.size()), htmlText(html.substr(open + 1))};
  if (c.id <= 0 || c.name.empty()) return;
  // The live meetings come before the list of clubs, so the last link with a club's number has its name.
  auto same = std::find_if(clubs.begin(), clubs.end(), [&](const Club& o) { return o.id == c.id; });
  if (same == clubs.end()) clubs.push_back(std::move(c));
  else same->name = std::move(c.name);
}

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

std::vector<long> newestMeetings(const std::string& html, size_t most) {
  const std::string link = "MeetingSummary?meetingId=";
  std::vector<long> ids;
  for (size_t at = 0; ids.size() < most && (at = html.find(link, at)) != std::string::npos;) {
    at += link.size();
    long id = atol(html.c_str() + at);
    if (id > 0 && std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
  }
  return ids;
}

// Columns are found by heading, so an added or moved column doesn't shift the others.
// Reads the page in place, as a copy of a long table might not fit in the display's memory.
static bool parseTable(const std::string& html, size_t from, size_t limit, bool timed, std::vector<Row>& rows) {
  std::string head, cell;
  if (!between(html, "<thead", "</thead>", from, head)) return false;
  size_t end = html.find("</tbody>", from);
  if (end >= limit) return false;  // npos too
  int pos = -1, car = -1, driver = -1, points = -1, transponder = -1, col = 0;
  std::vector<int> times;  // a best run goes under "Best" too, as laps / time
  for (size_t at = 0; between(head, "<th", "</th>", at, cell); col++) {
    std::string name = htmlText("<" + cell);
    if (name == "Pos") pos = col;
    else if (name == "Car") car = col;
    else if (name == "Driver" || name == "Name") driver = col;
    else if (name == "Points") points = col;
    else if (name == "Transponder") transponder = col;
    else if (name == "Result" || name == "Best") times.push_back(col);
  }
  if (driver < 0 || (timed && times.empty())) return false;
  rows.clear();
  std::string tr;
  for (size_t at = html.find("<tbody", from); at < end && between(html, "<tr", "</tr>", at, tr) && at <= end;) {
    Row r;
    col = 0;
    for (size_t c = 0; between(tr, "<td", "</td>", c, cell); col++) {
      std::string text = htmlText("<" + cell);
      if (col == pos) r.pos = atoi(text.c_str());
      else if (col == car) r.car = text;
      else if (col == driver) r.name = text;
      else if (col == transponder) r.transponder = strtoul(text.c_str(), nullptr, 10);
      else if (col == points && !text.empty()) r.points = atoi(text.c_str());
      else if (std::find(times.begin(), times.end(), col) != times.end()) {
        size_t slash = text.find('/');
        if (slash == std::string::npos) {
          r.bestMs = secondsToMs(text);
        } else {
          r.laps = atoi(text.c_str());
          r.totalMs = secondsToMs(text.substr(slash + 1));
        }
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

// "1:17" or "1:00:00"
static bool clockTime(const char* text, long& ms) {
  int a = 0, b = 0, c = 0;
  const int parts = sscanf(text, "%d:%d:%d", &a, &b, &c);
  if (parts < 2) return false;
  ms = (parts == 3 ? a * 3600L + b * 60L + c : a * 60L + b) * 1000L;
  return true;
}

bool parseLive(const std::string& html, uint32_t now, Snapshot& out, Place* place) {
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
  if (!parseTable(html, h, std::string::npos, true, rows)) return false;

  Snapshot s = out;
  s.current = s.next = RaceLabel();
  s.clock = RaceClock();
  s.event = afterDash(htmlText("<" + heading));

  // "Round 1 (of 3) - Qualifying<br/> Race 3 (of 6) - GT12<br/> Duration: 5:00"
  size_t br = details.find("<br");
  size_t br2 = br == std::string::npos ? br : details.find("<br", br + 3);
  std::string round = htmlText(details.substr(0, br));
  std::string race =
      br == std::string::npos ? "" : htmlText(details.substr(br, br2 == std::string::npos ? br2 : br2 - br));
  int n = 0, of = 0;
  Place where;
  if (numberOf(round, "Round", n, of)) {
    where = {afterDash(round), n, of};
    s.current.round = afterDash(round) + ", round " + std::to_string(n) + " of " + std::to_string(of);
  } else {
    s.current.round = round;
  }
  if (numberOf(race, "Race", n, of)) {
    where.race = n;
    where.races = of;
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

  long lengthMs = 0;
  size_t duration = details.find("Duration:");
  if (duration != std::string::npos && clockTime(details.c_str() + duration + 9, lengthMs)) s.clock.lengthMs = lengthMs;

  std::string text = htmlText(clock);  // "Race 3 1:17"
  size_t space = text.rfind(' ');
  if (space != std::string::npos && clockTime(text.c_str() + space + 1, s.clock.ms)) {
    s.clock.known = true;
    s.clock.readAt = now;
    s.clock.direction = s.phase == Phase::Racing ? 1 : s.clock.ms > 0 ? -1 : 0;
    if (s.phase == Phase::Racing) s.clock.elapsedMs = s.clock.ms;
  }

  if (s.phase == Phase::Racing) {
    if (n > 0 && n < of) s.next.title = "Race " + std::to_string(n + 1) + " of " + std::to_string(of);
  } else if (s.clock.ms > 0) {
    s.next = s.current;  // the page has already moved on to the race it is counting down to
  }
  s.live = std::move(rows);
  out = s;
  if (place) *place = where;
  return true;
}

void MeetingPage::add(const char* piece, size_t size) {
  links_.add(piece, size, [this](const std::string& html) { link(html); });
}

void MeetingPage::link(const std::string& html) {
  static const std::string kRace = "RaceResult?raceId=", kListing = "Listing?listingId=";
  size_t at = html.find(kRace);
  if (at != std::string::npos) {
    const long id = atol(html.c_str() + at + kRace.size());
    auto place = std::lower_bound(finished.begin(), finished.end(), id);  // the site numbers them as they are run
    if (id > 0 && (place == finished.end() || *place != id)) finished.insert(place, id);
    return;
  }
  at = html.find(kListing);
  const size_t open = at == std::string::npos ? at : html.find('>', at);
  if (open == std::string::npos) return;
  const long id = atol(html.c_str() + at + kListing.size());
  const std::string name = htmlText(html.substr(open + 1));
  auto newest = [&](const char* start, long& listing) {
    if (name.rfind(start, 0) == 0) listing = std::max(listing, id);
  };
  newest("Practice List", practice);
  newest("Heat List", heats);
  newest("Final List", finals);
  newest("Qualifying - Round", order);
}

bool parseListing(const std::string& html, std::vector<Table>& out) {
  std::vector<Table> tables;
  for (size_t at = html.find("<h3"); at != std::string::npos;) {
    size_t from = at, end = html.find("<h3", at + 3);
    at = end;
    Table t;
    if (!between(html, "<h3", "</h3>", from, t.name)) break;
    t.name = htmlText("<" + t.name);
    if (t.name.empty() || !parseTable(html, from, end, false, t.rows)) continue;
    int n = 0;
    if (sscanf(t.name.c_str(), "Race %d -", &n) == 1) {
      t.race = n;
      t.name = afterDash(t.name);
    }
    // One real heat list had the same driver twice.
    auto same = [](const Row& a, const Row& b) { return a.car == b.car && a.name == b.name; };
    t.rows.erase(std::unique(t.rows.begin(), t.rows.end(), same), t.rows.end());
    if (!t.rows.empty()) tables.push_back(std::move(t));
  }
  if (tables.empty()) return false;
  out = std::move(tables);
  return true;
}

// The headings "Finals - Round 2" and "Race 3 - MicroB - B Final", one after the other. Found by their words, as the site
// has changed the size of them. Moves `from` past them.
static bool raceHeadings(const std::string& html, size_t& from, std::string& round, std::string& race) {
  std::string before;
  for (size_t at = from; (at = html.find("<h", at)) != std::string::npos;) {
    const char size = at + 2 < html.size() ? html[at + 2] : 0;
    if (size < '1' || size > '6') {  // such as "<head>"
      at += 2;
      continue;
    }
    std::string text;
    if (!between(html, "<h", std::string("</h") + size, at, text)) return false;
    text = htmlText("<h" + text);
    int n = 0;
    if (sscanf(text.c_str(), "Race %d", &n) == 1 && !before.empty()) {
      from = at;
      round = std::move(before);
      race = std::move(text);
      return true;
    }
    before = std::move(text);
  }
  return false;
}

bool parseRace(const std::string& html, Snapshot& out) {
  size_t at = 0;
  std::string round, race;
  if (!raceHeadings(html, at, round, race)) return false;
  std::vector<Row> rows;
  if (!parseTable(html, at, std::string::npos, true, rows)) return false;
  out.lastRace.title = race.substr(0, race.find(" - "));
  out.lastRace.className = afterDash(race);
  out.lastRace.round = round;
  out.lastResult = std::move(rows);
  return true;
}

bool parseMeetingOf(const std::string& html, std::string& date, std::string& event) {
  std::string heading;
  size_t at = 0;
  if (!between(html, "<h4", "</h4>", at, heading) || !between(html, "<h4", "</h4>", at, heading)) return false;
  heading = htmlText("<" + heading);  // "13/12/2026 - MicroB Championship"
  int d = 0, m = 0, y = 0;
  if (sscanf(heading.c_str(), "%d/%d/%d", &d, &m, &y) != 3 || d < 1 || d > 31 || m < 1 || m > 12 || y < 2000 || y > 2999) return false;
  char iso[16];
  snprintf(iso, sizeof iso, "%04d-%02d-%02d", y, m, d);
  date = iso;
  event = afterDash(heading);
  return true;
}

long findDriver(const std::string& html, const std::string& name) {
  const std::string link = "DriverResult?raceId=", driver = "driverId=";
  for (size_t at = 0; (at = html.find(link, at)) != std::string::npos;) {
    at += link.size();
    size_t open = html.find('>', at), id = html.find(driver, at);
    size_t close = open == std::string::npos ? open : html.find("</a>", open);
    if (close == std::string::npos) break;
    if (id < open && sameName(htmlText(html.substr(open + 1, close - open - 1)), name))
      return atol(html.c_str() + id + driver.size());
  }
  return 0;
}

bool parseLaps(const std::string& html, std::vector<long>& lapsMs) {
  std::string head, body, tr, cell;
  int lap = -1, time = -1;
  size_t at = 0;
  // The first table on the page is a summary, with no headings.
  while (lap < 0 || time < 0) {
    if (!between(html, "<thead", "</thead>", at, head)) return false;
    lap = time = -1;
    int col = 0;
    for (size_t h = 0; between(head, "<th", "</th>", h, cell); col++) {
      std::string name = htmlText("<" + cell);
      if (name == "Lap") lap = col;
      else if (name == "Time") time = col;
    }
  }
  if (!between(html, "<tbody", "</tbody>", at, body)) return false;
  std::vector<long> laps;
  for (size_t r = 0; between(body, "<tr", "</tr>", r, tr);) {
    int col = 0, number = 0;
    long ms = 0;
    for (size_t c = 0; between(tr, "<td", "</td>", c, cell); col++) {
      std::string text = htmlText("<" + cell);
      if (col == lap) number = atoi(text.c_str());
      else if (col == time) ms = secondsToMs(text);
    }
    if (number != (int)laps.size() + 1) return false;  // not the list it was
    laps.push_back(ms);
  }
  if (laps.empty()) return false;
  lapsMs = std::move(laps);
  return true;
}

}  // namespace rcresults
