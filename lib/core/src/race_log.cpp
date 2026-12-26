#include "race_log.h"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <new>

#include "rcresults.h"
#include "rctc.h"
#include "text.h"

static constexpr uint32_t kRetryMs = 30000, kGapMs = 60000;
static constexpr int kSlowest = 10;    // the wait grows with each try, up to this many times kRetryMs
static constexpr int kMaxMisses = 10;  // which with those waits takes nearly half an hour
static constexpr int kNamedLaps = 60;  // columns with a heading; a longer race runs on past them

static const char* const kNoLaps = "Lap times could not be read";
static constexpr size_t kMostInDay = 30;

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

static std::string dateOf(const tm& t) {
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

void RowSearch::add(const char* p, size_t size) {
  for (const char* end = p + size; p < end; p++) {
    cutOff = *p != '\n';
    if (!cutOff) {
      found |= inRow_;
      inRow_ = false;
      last_.clear();
      continue;
    }
    if (found || inRow_) continue;
    last_ += *p;
    if (last_.size() > text_.size()) last_.erase(0, 1);
    inRow_ = last_ == text_;
  }
}

// "Qualifying - Round 2" -> "Round 2", "Finals, round 1" -> "Final 1"
static std::string shortRound(const std::string& round) {
  const size_t last = round.find_last_not_of("0123456789");
  const std::string number = last == std::string::npos ? round : round.substr(last + 1);
  const char* const part = round.rfind("Final", 0) == 0 ? "Final" : round.rfind("Practice", 0) == 0 ? "Practice" : "Round";
  return number.empty() && *part != 'F' ? round : number.empty() ? part : part + (" " + number);
}

DayRaces RaceLog::day(const std::string& racer) const { return racer == racer_ ? day_ : nullptr; }

void RaceLog::dropFromDay(const std::function<bool(const DayEntry&)>& which) {
  if (std::none_of(entries_.begin(), entries_.end(), which)) return;
  std::vector<DayEntry> entries;
  auto races = std::make_shared<std::vector<DayRace>>();
  for (size_t i = 0; i < entries_.size(); i++) {
    if (which(entries_[i])) continue;
    entries.push_back(entries_[i]);
    races->push_back((*day_)[i]);
  }
  entries_.swap(entries);
  day_ = entries_.empty() ? nullptr : std::move(races);
}

// A display that stays on starts a new day. With a meeting chosen by its number it keeps that one's, whenever it was.
void RaceLog::dropOldDays(const Follower& f) {
  tm today;
  if (entries_.empty() || (f.profile().source == Source::RcResults && f.profile().meetingId > 0) || !out_.localTime(today)) return;
  const std::string date = dateOf(today);
  dropFromDay([&](const DayEntry& e) { return e.date != date; });
}

// False when there isn't the memory, and the day is as it was.
bool RaceLog::keepForDay(const Race& race, long id, long long order) {
  try {
    DayRace r;
    r.round = shortRound(race.label.round);
    r.className = race.label.className;
    r.row = race.row;
    r.row.name.clear();
    r.row.car.clear();
    r.note = race.note == kNamesake ? "Two drivers have your name" : race.note;
    // RC-Results has the final in the class, as "GT12 - B Final", and RCTC has "B Final" for a title.
    const std::string final = " Final";
    auto letterOf = [&](const std::string& s) {
      return s.size() > final.size() && s.compare(s.size() - final.size(), final.size(), final) == 0 ? s.substr(s.size() - final.size() - 1, 1) : "";
    };
    if (r.round.rfind("Final", 0) == 0) {
      r.letter = letterOf(r.className);
      const std::string ending = " - " + r.letter + final;
      if (!r.letter.empty() && r.className.size() > ending.size() && r.className.compare(r.className.size() - ending.size(), ending.size(), ending) == 0)
        r.className.resize(r.className.size() - ending.size());
      if (r.letter.empty()) r.letter = letterOf(race.label.title);
    }

    // A new list each time, as the screen may still be drawing the old one.
    std::vector<DayEntry> entries;
    auto races = std::make_shared<std::vector<DayRace>>();
    entries.reserve(entries_.size() + 1);
    races->reserve(entries_.size() + 1);
    bool added = false;
    auto add = [&] {
      added = true;
      entries.push_back({id, race.date, order});
      races->push_back(std::move(r));
    };
    for (size_t i = entries_.size() < kMostInDay ? 0 : 1; i < entries_.size(); i++) {
      if (entries_[i].id == id) continue;
      if (!added && entries_[i].order > order) add();
      entries.push_back(entries_[i]);
      races->push_back((*day_)[i]);
    }
    if (!added) add();
    entries_.swap(entries);
    day_ = std::move(races);
    return true;
  } catch (const std::bad_alloc&) {
    return false;
  }
}

std::string RaceLog::summary() const {
  if (racer_.empty()) return "Add your name to log your races on the memory card";
  if (!problem.empty()) return problem;
  return added == 0 ? "No new races for the log yet" : added == 1 ? "1 race added to the log" : std::to_string(added) + " races added to the log";
}

void RaceLog::step(const Follower& f) {
  if (racer_ != f.racer) {
    racer_ = f.racer;
    known_.clear();
    waiting_.clear();
    problem.clear();
    watching_ = false;
    entries_.clear();
    day_ = nullptr;
  }
  dropOldDays(f);
  if (!f.reached || !f.finishedKnown) return;  // with no connection there is nothing to try
  notice(f);
  // The live race goes first. Between races there is time to catch up.
  if (racer_.empty() || f.data.phase == Phase::Racing) return;
  auto isDue = [&](const Waiting& w) {
    return w.tries == 0 || out_.millis() - w.triedAt >= kRetryMs * std::min(w.tries, kSlowest);
  };
  auto due = std::find_if(waiting_.begin(), waiting_.end(), isDue);
  if (due == waiting_.end()) return;
  const bool card = file_.ready();
  if (!card) {  // with none to write it to, a race is only read if My day wants it
    if (!f.need[(size_t)View::MyDay]) return;
    due = std::find_if(due, waiting_.end(), [&](const Waiting& w) { return !w.inDay && isDue(w); });
    if (due == waiting_.end()) return;
  }
  problem.clear();
  due->tries++;
  due->triedAt = out_.millis();
  const int misses = due->misses;
  Result r;
  try {
    r = f.profile().source == Source::Rctc ? logRctc(f, *due, card) : logRcResults(f, *due, card);
  } catch (const std::bad_alloc&) {  // unhandled, it restarts the display
    problem = "Not enough memory to read a race result";
    r = missed(*due);
  }
  dropOldDays(f);  // RCTC's last race can be from another day
  if (!card) {
    // Given up on for My day, it can still be logged once there is a card.
    if (r == Result::Done && due->misses > misses) due->inDay = true, r = Result::Again;
    if (due->inDay) due->tries = due->misses = 0;
  }
  if (r != Result::Done) return;
  waiting_.erase(due);
  if (waiting_.capacity() > 2 * waiting_.size() + 8) waiting_.shrink_to_fit();  // the card needs the memory
}

// Puts the races that have finished since the last step in `waiting_`.
void RaceLog::notice(const Follower& f) {
  const uint32_t now = out_.millis();
  const bool rctc = f.profile().source == Source::Rctc, racing = f.data.phase == Phase::Racing, first = !watching_;
  const bool gap = !first && now - seenAt_ > kGapMs;  // races may have come and gone
  watching_ = true;
  seenAt_ = now;
  if (gap) ends_ += 2;
  if (!first && wasRacing_ && !racing) {
    ends_++;
    tm t;
    endTime_ = out_.localTime(t) ? minute(t) : "";
    char b[16] = "";
    if (weather) snprintf(b, sizeof b, "%.1f", weather->now.celsius);
    endTemperature_ = b;
  }
  wasRacing_ = racing;

  if (f.onTrack != 0) {  // RCTC runs a race again under the same number, and drops its old result
    known_.erase(std::remove(known_.begin(), known_.end(), f.onTrack), known_.end());
    waiting_.erase(std::remove_if(waiting_.begin(), waiting_.end(), [&](const Waiting& w) { return w.id == f.onTrack; }), waiting_.end());
    dropFromDay([&](const DayEntry& e) { return e.id == f.onTrack; });
  }
  std::vector<long> fresh;
  for (long id : f.finished)
    if (!has(known_, id)) fresh.push_back(id);
  if (fresh.empty()) return;
  // One race was seen to end and one result came out, so they are the same race. In any other case it isn't certain
  // which is which, such as when a result comes out late, and no time is better than a wrong one.
  const bool sure = !first && ends_ == 1 && fresh.size() == 1;
  // Room for all of them first, so that running out of memory can't leave one known but not waiting.
  known_.reserve(known_.size() + fresh.size());
  waiting_.reserve(waiting_.size() + fresh.size());
  for (long id : fresh) {
    Waiting w;
    w.id = id;
    if (rctc || sure) w.seen = std::make_unique<Seen>();
    if (rctc) {
      w.seen->event = f.data.event;
      w.seen->label = f.finishedLabel;
    }
    if (sure) {
      w.seen->time = endTime_;
      w.seen->temperature = endTemperature_;
    }
    known_.push_back(id);
    waiting_.push_back(std::move(w));
  }
  ends_ = 0;
}

// A page that didn't come or made no sense, though the site is there. Done when it is time to give up.
RaceLog::Result RaceLog::missed(Waiting& w) { return ++w.misses >= kMaxMisses ? Result::Done : Result::Again; }

bool RaceLog::inFile(const std::string& id, bool& found) {
  RowSearch search("," + id + ",");
  if (!file_.read([&](const char* p, size_t n) { search.add(p, n); })) {
    problem = "The race log on the card could not be read";
    return false;
  }
  found = search.found;
  cutOff_ = search.cutOff;
  return true;
}

RaceLog::Result RaceLog::logRcResults(const Follower& f, Waiting& w, bool card) {
  using namespace rcresults;
  const std::string site = f.profile().siteUrl.empty() ? kHost : f.profile().siteUrl;
  const std::string name = toAscii(racer_);
  Race race;
  long driver = 0;
  int found = 0;
  {
    std::string body;
    Snapshot page;
    if (!out_.get(site + racePath(w.id), body, "<footer") || !parseRace(body, page) || !parseMeetingOf(body, race.date, race.event)) {
      problem = "A race result could not be read";
      return missed(w);
    }
    for (const Row& r : page.lastResult)
      if (sameName(r.name, name) && ++found == 1) race.row = r;
    if (found == 0) return Result::Done;
    race.label = page.lastRace;
    race.drivers = (int)page.lastResult.size();
    driver = findDriver(body, name);
    if (found > 1) {
      race.row = Row();
      race.note = kNamesake;
    }
  }  // the page's memory is needed for the card and the laps
  // The site numbers them as they are run. The log can do without this, when there is a card.
  if (!keepForDay(race, w.id, w.id) && !card) return missed(w);
  w.inDay = true;
  if (!card) return Result::Again;
  if (w.seen) race.time = w.seen->time;
  race.id = "RC-Results " + std::to_string(w.id) + " " + std::to_string(driver) + " " + race.date;
  bool logged = false;
  if (!inFile(race.id, logged)) return Result::Again;
  if (logged) return Result::Done;
  if (found == 1 && race.row.laps > 0) {
    std::string body;
    bool ok = driver > 0 && out_.get(site + driverPath(w.id, driver), body, "<footer") && parseLaps(body, race.lapsMs);
    if (!ok) {
      if (driver > 0 && missed(w) == Result::Again) {
        problem = kNoLaps;
        return Result::Again;
      }
      race.note = kNoLaps;
    }
  }
  return write(race, w);
}

RaceLog::Result RaceLog::logRctc(const Follower& f, Waiting& w, bool card) {
  rctc::ResultReader result(toAscii(racer_));
  bool ok = out_.read(f.profile().rctcUrl + "/api/v1/results/" + std::to_string(w.id),
                      [&](const char* p, size_t n) { result.add(p, n); });
  if (!ok || result.finishedAt == 0) {
    problem = "A race result could not be read";
    return missed(w);
  }
  if (result.found == 0) return Result::Done;
  Race race;
  time_t finished = (time_t)result.finishedAt;
  tm local;
  localtime_r(&finished, &local);
  race.date = dateOf(local);
  race.time = minute(local);
  race.event = w.seen->event;
  race.label = w.seen->label;
  race.drivers = result.drivers;
  // The time it finished tells a race from the same one run again.
  race.id = "RCTC " + std::to_string(w.id) + " " + std::to_string(result.entryId) + " " + std::to_string(result.finishedAt);
  if (result.found > 1) {
    race.note = kNamesake;
  } else {
    race.row = result.row;
    race.lapsMs = std::move(result.lapsMs);
    if (result.absent) race.note = "Did not start";
    else if (result.retired) race.note = "Did not finish";
  }
  if (!keepForDay(race, w.id, result.finishedAt) && !card) return missed(w);
  w.inDay = true;
  if (!card) return Result::Again;
  bool logged = false;
  if (!inFile(race.id, logged)) return Result::Again;
  if (logged) return Result::Done;
  if (race.note.empty() && race.lapsMs.empty() && race.row.laps > 0) race.note = kNoLaps;
  return write(race, w);
}

RaceLog::Result RaceLog::write(const Race& r, const Waiting& w) {
  std::string s = cutOff_ ? "\r\n" : "";
  s += r.date + "," + r.time;
  for (const std::string& c : {r.event, r.label.round, r.label.title, r.label.className, r.row.name.empty() ? toAscii(racer_) : r.row.name, r.row.car})
    s += "," + cell(c);
  s += "," + number(r.row.pos) + "," + number(r.drivers) + "," + (r.row.pos > 0 ? std::to_string(r.row.laps) : "");
  s += "," + seconds(r.row.totalMs) + "," + seconds(r.row.bestMs) + "," + (w.seen ? w.seen->temperature : "") + "," + cell(r.note) + "," + r.id + ",";
  for (size_t i = 0; i < r.lapsMs.size(); i++) s += (i ? "," : "") + seconds(r.lapsMs[i]);
  if (!file_.add(s + "\r\n", header())) {
    problem = "The race log could not be written to the card";
    return Result::Again;
  }
  added++;
  return Result::Done;
}
