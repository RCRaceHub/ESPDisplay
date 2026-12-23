#include "saved_day.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <vector>

// The text has a line for each part, and a race's columns are separated by tabs:
//   rc-display day 1
//   the profile and racer
//   year, day of the year, month, day, weekday, hour, minute
//   the meeting, notComing, racerFound, listedAs, how many races
//   and for each race: marks, transponder, car, title, class, round
// It isn't JSON because reading that takes several times its size in memory.
static const char* const kFirstLine = "rc-display day 1";
static constexpr size_t kMaxRaces = 80;
static constexpr uint32_t kPreferSavedMs = 3 * 60000;

static std::string column(std::string s) {
  for (char& c : s)
    if ((unsigned char)c < ' ') c = ' ';
  return s;
}

static std::string whose(const Profile& p, const std::string& racer, const std::string& transponders) {
  return column(std::to_string((int)p.source) + " " + std::to_string(p.venueId) + " " + std::to_string(p.meetingId) + " " +
                std::to_string(p.eventId) + " " + p.siteUrl + " " + p.rctcUrl + " " + racer + " / " + transponders);
}

static void addRaces(std::string& t, const Snapshot& s) {
  t += column(s.event) + "\t" + column(s.notComing) + "\t" + (s.racerFound ? "1" : "0") + "\t" + column(s.listedAs) +
                  "\t" + std::to_string(s.coming->size()) + "\n";
  for (const ComingRace& r : *s.coming) {
    int marks = r.mine | r.maybe << 1 | r.namesake << 2 | r.driversKnown << 3 | r.onTrack << 4;
    t += std::to_string(marks) + "\t" + std::to_string(r.otherTransponder) + "\t" + column(r.car) + "\t" + column(r.title) +
         "\t" + column(r.className) + "\t" + column(r.round) + "\n";
  }
}

// Takes the line at `from` and moves past it. False at the end of the text.
static bool nextLine(const std::string& text, size_t& from, std::string& line) {
  size_t end = text.find('\n', from);
  if (end == std::string::npos) return false;
  line = text.substr(from, end - from);
  from = end + 1;
  return true;
}

static std::vector<std::string> columns(const std::string& line) {
  std::vector<std::string> all;
  for (size_t from = 0;;) {
    size_t end = line.find('\t', from);
    all.push_back(line.substr(from, end - from));
    if (end == std::string::npos) return all;
    from = end + 1;
  }
}

static bool parse(const std::string& text, std::string& forWhom, Snapshot& out) {
  size_t at = 0;
  std::string line;
  if (!nextLine(text, at, line) || line != kFirstLine || !nextLine(text, at, forWhom) || !nextLine(text, at, line)) return false;
  Snapshot s;
  tm& t = s.savedAt;
  if (sscanf(line.c_str(), "%d %d %d %d %d %d %d", &t.tm_year, &t.tm_yday, &t.tm_mon, &t.tm_mday, &t.tm_wday, &t.tm_hour,
             &t.tm_min) != 7 || t.tm_mday < 1 || t.tm_mon < 0 || t.tm_mon > 11 || t.tm_wday < 0 || t.tm_wday > 6)
    return false;
  if (!nextLine(text, at, line)) return false;
  std::vector<std::string> c = columns(line);
  if (c.size() != 5) return false;
  s.event = c[0];
  s.notComing = c[1];
  s.racerFound = c[2] == "1";
  s.listedAs = c[3];
  const size_t count = strtoul(c[4].c_str(), nullptr, 10);
  if (count == 0 || count > kMaxRaces) return false;
  std::vector<ComingRace> races;
  races.reserve(count);
  while (nextLine(text, at, line)) {
    c = columns(line);
    if (c.size() != 6) return false;
    ComingRace r;
    int marks = atoi(c[0].c_str());
    r.mine = marks & 1;
    r.maybe = marks & 2;
    r.namesake = marks & 4;
    r.driversKnown = marks & 8;
    r.onTrack = marks & 16;
    r.otherTransponder = strtoul(c[1].c_str(), nullptr, 10);
    r.car = c[2];
    r.title = c[3];
    r.className = c[4];
    r.round = c[5];
    races.push_back(std::move(r));
  }
  if (races.size() != count) return false;
  s.coming = std::make_shared<const std::vector<ComingRace>>(std::move(races));
  out = std::move(s);
  return true;
}

bool SavedDay::isAnotherDay() {
  tm now;
  if (storedDay_ < 0 || !out_.localTime(now) || (now.tm_year == storedYear_ && now.tm_yday == storedDay_)) return false;
  if (storage_.write("")) storedDay_ = -1;
  written_ = 0;
  keptAt_ = 0;
  return true;
}

bool SavedDay::load(const Profile& p, const DisplayOptions& d) {
  saved_ = Snapshot();
  storedDay_ = -1;
  written_ = 0;
  keptAt_ = liveAt_ = 0;
  Snapshot s;
  if (!parse(storage_.read(), whose_, s)) return false;
  storedYear_ = s.savedAt.tm_year;
  storedDay_ = s.savedAt.tm_yday;
  if (isAnotherDay() || whose_ != whose(p, d.racer, d.transponders)) return false;
  saved_ = std::move(s);
  return true;
}

Snapshot SavedDay::shown(const Follower& f) {
  if (!saved_.coming) return f.data;
  if (f.data.coming && !f.data.coming->empty() && liveAt_ == 0) liveAt_ = std::max<uint32_t>(out_.millis(), 1);
  // A list that keeps failing doesn't hide the live races for ever.
  bool longEnough = liveAt_ != 0 && out_.millis() - liveAt_ >= kPreferSavedMs;
  if (isAnotherDay() || f.listsRead || longEnough || whose_ != whose(f.profile(), f.racer, f.transponders)) {
    saved_ = Snapshot();
    return f.data;
  }
  Snapshot s = f.data;
  if (s.event.empty()) s.event = saved_.event;
  s.coming = saved_.coming;
  s.notComing = saved_.notComing;
  s.racerFound = saved_.racerFound;
  s.listedAs = saved_.listedAs;
  s.savedAt = saved_.savedAt;
  return s;
}

void SavedDay::keep(const Follower& f) {
  isAnotherDay();
  tm t;
  if (!f.listsRead || !f.data.coming || !out_.localTime(t)) return;
  if (keptAt_ != 0 && out_.millis() - keptAt_ < 60000) return;
  keptAt_ = std::max<uint32_t>(out_.millis(), 1);
  if (f.data.coming->empty()) {  // the last race is over
    if (storedDay_ >= 0 && storage_.write("")) storedDay_ = -1;
    written_ = 0;
    return;
  }
  // Built in one piece, as memory is short.
  std::string text;
  text.reserve(400 + 70 * f.data.coming->size());
  char at[64];
  snprintf(at, sizeof at, "%d %d %d %d %d %d %d\n", t.tm_year, t.tm_yday, t.tm_mon, t.tm_mday, t.tm_wday, t.tm_hour, t.tm_min);
  const std::string who = whose(f.profile(), f.racer, f.transponders);
  text.append(kFirstLine).append("\n").append(who).append("\n").append(at);
  const size_t from = text.size();
  addRaces(text, f.data);
  const std::hash<std::string_view> hash;
  const size_t is = (hash(std::string_view(text).substr(from)) * 31 + hash(who)) | 1;
  if (is == written_ || !storage_.write(text)) return;
  written_ = is;
  storedYear_ = t.tm_year;
  storedDay_ = t.tm_yday;
}
