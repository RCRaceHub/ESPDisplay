#include "race_log.h"

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "rcresults.h"
#include "rctc.h"
#include "text.h"

static constexpr uint32_t kRetryMs = 30000, kJustNowMs = 3 * 60000;
static constexpr int kNamedLaps = 60;  // columns with a heading; a longer race runs on past them

static const char* const kNoLaps = "Lap times could not be read";
static const char* const kNamesake = "Two drivers have your name so neither is logged";

static bool has(const std::vector<long>& ids, long id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); }

// A cell of text. A spreadsheet would take one that starts with = or similar for a sum to work out.
static std::string cell(std::string s) {
  if (!s.empty() && std::string("=+-@").find(s[0]) != std::string::npos) s.insert(0, "'");
  if (s.find_first_of(",\"\r\n") == std::string::npos) return s;
  std::string out = "\"";
  for (char c : s) out += c == '"' ? std::string("\"\"") : std::string(1, c == '\r' || c == '\n' ? ' ' : c);
  return out + "\"";
}

static std::string seconds(long ms) {
  if (ms <= 0) return "";
  char b[24];
  snprintf(b, sizeof b, "%ld.%03ld", ms / 1000, ms % 1000);
  return b;
}

static std::string number(int n) { return n > 0 ? std::to_string(n) : ""; }

static std::string day(const tm& t) {
  char b[16];
  return std::string(b, strftime(b, sizeof b, "%Y-%m-%d", &t));
}

static std::string minute(const tm& t) {
  char b[16];
  return std::string(b, strftime(b, sizeof b, "%H:%M", &t));
}

std::string RaceLog::header() {
  std::string s =
      "Date,Time,Event,Round,Race,Class,Driver,Car,Position,Drivers,Laps,Total time (s),Best lap (s),Temperature (C),Note,Race ID";
  for (int i = 1; i <= kNamedLaps; i++) s += ",Lap " + std::to_string(i);
  return s + "\r\n";
}

std::string RaceLog::summary() const {
  if (racer_.empty()) return "Add your name to log your races on the memory card";
  if (!problem.empty()) return problem;
  return added == 0 ? "No new races for the log yet" : added == 1 ? "1 race added to the log" : std::to_string(added) + " races added to the log";
}

void RaceLog::step(const Follower& f) {
  if (!f.finishedKnown) return;
  if (!watching_) before_ = f.finished;
  watching_ = true;
  if (racer_ != f.racer) {
    racer_ = f.racer;
    handled_.clear();
    failures_ = 0;
    waiting_ = false;
    problem.clear();
  }
  if (racer_.empty()) return;
  // The live race goes first. Between races there is time to catch up.
  if (f.data.phase == Phase::Racing || (waiting_ && out_.millis() - waitFrom_ < kRetryMs)) return;
  auto next = std::find_if(f.finished.begin(), f.finished.end(), [&](long id) { return !has(handled_, id); });
  if (next == f.finished.end()) return;
  const long id = *next;
  waitFrom_ = out_.millis();
  waiting_ = !file_.ready();
  if (waiting_) return;  // nothing is read with no card to write it to

  problem.clear();
  Race race;
  // The time and temperature are only right for a race that has just ended, not for one read later.
  race.justNow = id == f.finished.back() && !has(before_, id) && f.racedAt != 0 && out_.millis() - f.racedAt < kJustNowMs;
  bool mine = false;
  Result r = f.profile().source == Source::Rctc ? readRctc(f, id, race, mine) : readRcResults(f, id, race, mine);
  if (r == Result::Done && mine) r = write(race);
  waiting_ = r == Result::Again;
  if (waiting_) return;
  failures_ = 0;
  handled_.push_back(id);
}

RaceLog::Result RaceLog::readRcResults(const Follower& f, long id, Race& race, bool& mine) {
  using namespace rcresults;
  const std::string site = f.profile().siteUrl.empty() ? kHost : f.profile().siteUrl;
  const std::string name = toAscii(racer_);
  std::string body;
  Snapshot page;
  if (!out_.get(site + racePath(id), body, "<footer") || !parseRace(body, page) || !parseMeetingOf(body, race.date, race.event)) {
    problem = "A race result could not be read";
    return failedTooOften() ? Result::Done : Result::Again;
  }
  int found = 0;
  for (const Row& r : page.lastResult)
    if (sameName(r.name, name) && ++found == 1) race.row = r;
  if (found == 0) return Result::Done;
  mine = true;
  race.label = page.lastRace;
  race.drivers = (int)page.lastResult.size();
  tm now;
  if (race.justNow && out_.localTime(now)) race.time = minute(now);
  const long driver = findDriver(body, name);
  race.id = "RC-Results " + std::to_string(id) + " " + std::to_string(driver) + " " + race.date;
  if (found > 1) {
    race.row = Row();
    race.note = kNamesake;
    return Result::Done;
  }
  if (race.row.laps == 0) return Result::Done;
  if (driver == 0 || !out_.get(site + driverPath(id, driver), body, "<footer") || !parseLaps(body, race.lapsMs)) {
    if (driver > 0 && !failedTooOften()) {
      problem = kNoLaps;
      return Result::Again;
    }
    race.note = kNoLaps;
  }
  return Result::Done;
}

RaceLog::Result RaceLog::readRctc(const Follower& f, long id, Race& race, bool& mine) {
  rctc::ResultReader result(toAscii(racer_));
  bool ok = out_.read(f.profile().rctcUrl + "/api/v1/results/" + std::to_string(id),
                      [&](const char* p, size_t n) { result.add(p, n); });
  if (!ok || result.finishedAt == 0) {
    problem = "A race result could not be read";
    return failedTooOften() ? Result::Done : Result::Again;
  }
  if (result.found == 0) return Result::Done;
  mine = true;
  time_t finished = (time_t)result.finishedAt;
  tm local;
  localtime_r(&finished, &local);
  race.date = day(local);
  race.time = minute(local);
  race.event = f.data.event;
  race.label = f.finishedLabel;
  race.drivers = result.drivers;
  race.id = "RCTC " + std::to_string(id) + " " + std::to_string(result.entryId) + " " + race.date;
  if (result.found > 1) {
    race.note = kNamesake;
    return Result::Done;
  }
  race.row = result.row;
  race.lapsMs = std::move(result.lapsMs);
  if (result.absent) race.note = "Did not start";
  else if (result.retired) race.note = "Did not finish";
  else if (race.lapsMs.empty() && race.row.laps > 0) race.note = kNoLaps;
  return Result::Done;
}

RaceLog::Result RaceLog::write(const Race& r) {
  bool found = false, empty = false;
  if (!file_.look("," + r.id + ",", found, empty)) {
    problem = "The race log on the card could not be read";
    return Result::Again;
  }
  if (found) return Result::Done;
  char temperature[16] = "";
  if (r.justNow && weather) snprintf(temperature, sizeof temperature, "%.1f", weather->now.celsius);
  std::string s = empty ? header() : "";
  s += r.date + "," + r.time;
  for (const std::string& c : {r.event, r.label.round, r.label.title, r.label.className, r.row.name.empty() ? toAscii(racer_) : r.row.name, r.row.car})
    s += "," + cell(c);
  s += "," + number(r.row.pos) + "," + number(r.drivers) + "," + (r.row.pos > 0 ? std::to_string(r.row.laps) : "");
  s += "," + seconds(r.row.totalMs) + "," + seconds(r.row.bestMs) + "," + temperature + "," + cell(r.note) + "," + r.id + ",";
  for (size_t i = 0; i < r.lapsMs.size(); i++) s += (i ? "," : "") + seconds(r.lapsMs[i]);
  if (!file_.add(s + "\r\n")) {
    problem = "The race log could not be written to the card";
    return Result::Again;
  }
  added++;
  return Result::Done;
}
