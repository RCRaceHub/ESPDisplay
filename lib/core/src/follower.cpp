#include "follower.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

#include "rcresults.h"
#include "text.h"

static constexpr uint32_t kMinute = 60000, kSecond = 1000;
static const char* const kNoMeeting = "No meeting on RC-Results today";
// How long with no race and no countdown before it asks RC-Results less often: on a phone's hotspot, a display left on
// after the last race costs data for nothing. Never so seldom that a race could start unseen for long.
static constexpr uint32_t kQuietMs = 10 * kMinute, kLongQuietMs = 60 * kMinute;
// The live page. While cars are racing it changes with every lap; the rest of the time the clock is what moves, and the
// display keeps that going by itself.
static constexpr uint32_t kLiveMs = 5 * kSecond, kRacingMs = 2 * kSecond;
// A club publishes the result some time after the race, so for a while it is looked for more often. For all of that
// time, as the first new one to be found can be of the race before.
static constexpr uint32_t kResultSoonMs = 3 * kMinute;
static constexpr size_t kMaxComing = 80;  // a long day, and a limit if a page is misread

bool Follower::due(uint32_t& last, uint32_t every) {
  if (last != 0 && out_.millis() - last < every) return false;
  last = std::max<uint32_t>(out_.millis(), 1);  // 0 means never
  return true;
}

uint32_t Follower::step() {
  reached = false;
  // The races as marked for somebody else, or no longer kept up to date, are never to be shown or saved as the racer's.
  const std::string markFor = racer + "\n" + transponders;
  if (!need[(size_t)View::MyRaces] || markFor != markedFor_) {
    data.coming.reset();
    listsRead = false;
    markedFor_ = markFor;
  }
  return p_.source == Source::Rctc ? stepRctc() : stepRcResults();
}

// Whether the number is one of those in the settings, such as "1234567, 7654321".
static bool isOneOf(uint32_t transponder, const std::string& numbers) {
  for (const char* p = numbers.c_str(); *p;) {
    char* end = nullptr;
    if (!isdigit((unsigned char)*p)) p++;
    else if (strtoul(p, &end, 10) == transponder && transponder != 0) return true;
    else p = end;
  }
  return false;
}

// By the whole name, as part of one could be somebody else's. Not by transponder alone, as drivers lend them and club
// lists have the same one under several names. It only chooses between two drivers of the same name.
const Follower::Driver* Follower::find(const std::vector<Driver>& drivers) const {
  const std::string name = toAscii(racer);
  const Driver* found = nullptr;
  for (const Driver& d : drivers) {
    if (!sameName(d.name, name)) continue;
    if (isOneOf(d.transponder, transponders)) return &d;
    if (!found) found = &d;
  }
  return found;
}

// The driver's transponder, if the racer has given theirs and it isn't one of those; else 0.
uint32_t Follower::notTheirs(const Driver& d) const {
  bool given = transponders.find_first_of("123456789") != std::string::npos;
  return given && !isOneOf(d.transponder, transponders) ? d.transponder : 0;
}

void Follower::mark(ComingRace& race, const std::vector<Driver>& drivers) const {
  race.driversKnown |= !drivers.empty();
  const Driver* d = find(drivers);
  if (!d) return;
  const std::string name = toAscii(racer);
  bool twice = std::any_of(drivers.begin(), drivers.end(), [&](const Driver& other) {
    return &other != d && sameName(other.name, name) && (d->transponder == 0 || other.transponder != d->transponder);
  });
  // The live page has no transponders, so it can't tell two of one name apart as the list may have.
  if (race.mine && twice && d->transponder == 0) return;
  race.mine = true;
  race.car = d->car;
  race.namesake = twice && !isOneOf(d->transponder, transponders);
  if (d->transponder > 0) race.otherTransponder = notTheirs(*d);  // else what the list said stays
}

// The live page changes most in a race, and just before one the start is not to be missed.
bool Follower::raceIsClose() const { return data.phase == Phase::Racing || data.phase == Phase::Grid; }

// One failed request is common on track WiFi, so only a run of them, about 10 seconds long, is worth showing.
void Follower::result(bool ok, const std::string& problem) {
  failures_ = ok ? 0 : failures_ + 1;
  if (ok) {
    status.clear();
    data.connected = true;
    data.readAt = out_.millis();
  } else if (failures_ >= (p_.source == Source::RcResults && raceIsClose() ? 4 : 3) || (data.event.empty() && !data.practice)) {
    status = problem;
    data.connected = false;
  }
}

// `counting` is whether the clock can count down to the next race. RCTC's counts down the race itself.
void Follower::timeRaces(long race, bool counting) {
  RaceTimes::Now n;
  n.race = race;
  n.racing = data.phase == Phase::Racing || data.phase == Phase::Stopped;
  n.elapsedMs = data.clock.elapsedMs;
  n.lengthMs = data.clock.lengthMs;
  if (counting && !n.racing && data.clock.known && data.clock.direction < 0) n.countdownMs = data.clock.at(out_.millis());
  times_.see(n, out_.millis());
  data.starts = times_.next(out_.millis());
}

void Follower::setComing(std::vector<ComingRace> coming) {
  if (!coming.empty()) {
    const std::string part = partOf(coming.front());
    // A break comes before the finals, and only a countdown says when it ends.
    if (coming.front().onTrack) partRaced_ = part;
    else if (!partRaced_.empty() && part != partRaced_ && !times_.countingDown()) data.starts = RaceStarts();
  }
  data.coming = std::make_shared<const std::vector<ComingRace>>(std::move(coming));
}

uint32_t Follower::stepRctc() {
  if (p_.rctcUrl.empty()) {
    status = "Set the RCTC address in the settings";
    return 2000;
  }
  std::string base = p_.rctcUrl + "/api/v1/boards", body;
  std::string event = p_.eventId > 0 ? "?eventId=" + std::to_string(p_.eventId) : "";
  bool ok = out_.get(base + "/now-next" + event, body, nullptr) && rctc::parseNowNext(body, ids_, data);
  result(ok, "RCTC not reachable at " + p_.rctcUrl.substr(p_.rctcUrl.find("://") + 3));
  if (!ok) return 3000;
  finished.clear();
  if (ids_.lastId > 0) finished.push_back(ids_.lastId);
  finishedLabel = ids_.last;
  finishedKnown = true;
  onTrack = data.phase == Phase::Racing || data.phase == Phase::Stopped ? ids_.currentId : 0;
  reached = true;
  readPractice(base);
  if (ids_.currentId > 0) {
    std::string race = base + "/races/" + std::to_string(ids_.currentId);
    if (out_.get(race + "/live-timing", body, nullptr)) rctc::parseLive(body, data);
    data.clock.elapsedMs = -1;  // of the race before, if this one's can't be read
    if (out_.get(race + "/clock", body, nullptr)) rctc::parseClock(body, out_.millis(), data);
  }
  timeRaces(ids_.currentId, false);
  // Asked for again now and then, since a referee can change a result.
  if (ids_.lastId > 0 && (ids_.lastId != lastRace_ || data.lastResult.empty() || due(resultAt_, kMinute)) &&
      out_.get(base + "/results" + event, body, nullptr) && rctc::parseResults(body, data))
    lastRace_ = ids_.lastId;
  if (need[(size_t)View::Qualifying] && due(orderAt_, (data.phase == Phase::Racing ? 10 : 30) * kSecond) &&
      !(out_.get(base + "/live-qualifying" + event, body, nullptr) && rctc::parseLiveQualifying(body, data)) &&
      out_.get(base + "/qualifying" + event, body, nullptr))
    rctc::parseQualifying(body, data);  // every class; also for clubs that don't rank by points
  bool myRaces = need[(size_t)View::MyRaces];
  if (need[(size_t)View::NextDrivers] || myRaces) {
    if (ids_.nextId != driversOf_) {
      data.drivers.clear();
      driversOf_ = ids_.nextId;
      driversAt_ = 0;
      driversOpen_ = driversRead_ = false;
    }
    data.driversRace = data.next;
    if (ids_.nextId > 0 && due(driversAt_, (data.drivers.empty() || driversOpen_ ? 5 : 30) * kSecond) && out_.get(base + "/ticker" + event, body, nullptr))
      driversRead_ |= rctc::parseTicker(body, data, driversOpen_);
  }
  if (myRaces) {
    const long listOf = ids_.isOn ? ids_.eventId : 0;  // a race that was never run would stay listed for ever
    if (listOf != listedOf_ || ids_.nextId != listedNext_) {
      if (listOf != listedOf_) {
        listed_.clear();
        listedRead_ = false;
        listedFailures_ = 0;
      }
      listedOf_ = listOf;
      listedNext_ = ids_.nextId;
      listedAt_ = 0;
    }
    // Most clubs won't have it switched on, and then only this race and the next are known.
    if (listOf > 0 && due(listedAt_, listedFailures_ > 0 && listedFailures_ < 3 ? 10 * kSecond : kMinute)) {
      std::string url = p_.rctcUrl + "/api/v1/public/events/" + std::to_string(listOf) + "/races";
      if (out_.get(url, body, nullptr) && rctc::parseRaces(body, listed_)) listedRead_ = true;
      else if (!listedRead_) listedFailures_++;
    }
    listRctcRaces();
    // Switched off and not reachable look the same, so it takes a few tries. No races at all is only believed from
    // the list, as there can be none for a moment between two.
    listsRead = (ids_.nextId == 0 || driversRead_) && (listedRead_ || (listedFailures_ >= 3 && !data.coming->empty()));
  }
  return data.phase == Phase::Racing ? 1500 : 3000;
}

void Follower::readPractice(const std::string& boards) {
  if (racer != practiceFor_) {  // somebody else's laps are never to be shown as the racer's
    practice_ = nullptr;
    practiceFor_ = racer;
    practiceAt_ = 0;
  }
  if (raceWasOn_ && !data.raceOn()) practiceAt_ = 0;  // it can be on again straight after
  raceWasOn_ = data.raceOn();
  uint32_t every = practice_ && practice_->running && !data.raceOn() ? 2 * kSecond : 15 * kSecond;
  if (!practiceGiven_ && practiceFailures_ >= 3) every = kMinute;  // an older RCTC, most likely
  if (need[(size_t)View::Practice] && due(practiceAt_, every)) {
    std::shared_ptr<Practice> now;
    rctc::PracticeReader reader;
    if (out_.read(boards + "/practice", [&](const char* piece, size_t size) { reader.add(piece, size); }) && reader.finish(now)) {
      practiceGiven_ = true;
      practiceFailures_ = 0;
      if (now) findOwn(*now, practice_.get());
      practice_ = std::move(now);
    } else if (++practiceFailures_ >= 20) {
      practice_ = nullptr;  // about a minute
    }
  }
  // The rest of RCTC answers, so nothing else would say that this is out of date.
  if (practiceFailures_ >= 3 && practice_ && !data.raceOn()) status = "Practice times not updating";
  data.practice = need[(size_t)View::Practice] ? practice_ : nullptr;  // no longer read, it would stay on for ever
}

// Picks out the racer's car, by the whole name as RCTC gives no transponders here. `before` is what was read last.
void Follower::findOwn(Practice& now, const Practice* before) const {
  constexpr size_t kRecent = 5;
  const std::string name = toAscii(racer);
  std::vector<int> cars;
  for (size_t i = 0; i < now.rows.size(); i++)
    if (sameName(now.rows[i].name, name)) cars.push_back(i);
  if (cars.empty()) return;
  now.own = cars[0];
  now.namesake = cars.size() > 1;
  const PracticeRow* was = before && before->own >= 0 ? &before->rows[before->own] : nullptr;
  if (now.namesake) {
    // Two cars, or two drivers. Nothing tells which is which from one time to the next, so their laps aren't collected.
    auto same = [](const PracticeRow& a, const PracticeRow& b) { return a.laps == b.laps && a.lastMs == b.lastMs && a.bestMs == b.bestMs; };
    for (int i : cars)
      if (was && same(now.rows[i], *was)) now.own = i;
    for (int i : cars) {
      const bool still = !before || std::any_of(before->rows.begin(), before->rows.end(), [&](const PracticeRow& r) {
        return sameName(r.name, name) && same(r, now.rows[i]);
      });
      if (!still && now.rows[i].laps > 0) now.own = i;  // with none, it has only just come out
    }
    return;
  }
  const PracticeRow& own = now.rows[now.own];
  // Nothing says that it is another session, apart from what can't be in the same one.
  const bool goesOn = was && !before->namesake && before->name == now.name && (before->running || !now.running) && own.laps >= was->laps;
  if (goesOn) now.recent = before->recent;
  int done = goesOn ? own.laps - was->laps : std::min(own.laps, 1);
  // Once it has ended, RCTC adds the laps from before it was restarted.
  if (goesOn && before->running && !now.running && own.lastMs == was->lastMs) done = 0;
  if (done == 0 || own.lastMs == 0) return;
  now.recent.insert(now.recent.begin(), std::min<size_t>(done, kRecent), 0);  // only the last of them is given
  now.recent[0] = own.lastMs;
  if (now.recent.size() > kRecent) now.recent.resize(kRecent);
}

void Follower::listRctcRaces() {
  std::vector<ComingRace> coming;
  std::vector<Driver> now, next;
  for (const Row& r : data.live) now.push_back({r.car, r.name});
  for (const Row& r : data.drivers) next.push_back({r.car, r.name});
  auto add = [&](const RaceLabel& label, const std::vector<Driver>& drivers) {
    ComingRace r = rctc::comingRace(label);
    mark(r, drivers);
    coming.push_back(std::move(r));
  };
  if (data.phase == Phase::Racing || data.phase == Phase::Stopped) {
    add(data.current, now);
    coming.back().onTrack = true;
  }
  if (ids_.nextId > 0) {
    add(data.next, next);
    coming.back().open = driversOpen_;
  }
  for (const auto& l : listed_)
    if (l.toCome && l.id != ids_.currentId && l.id != ids_.nextId && coming.size() < kMaxComing) coming.push_back(l.race);
  data.racerFound = true;  // or not in a race so far; there is no telling
  data.notComing = ids_.nextId == 0 ? "No next race yet"
                   : next.empty()   ? "Drivers not listed yet"
                   : driversOpen_   ? "Next drivers not final"
                                    : "Not in the next race";
  setComing(std::move(coming));
}

void Follower::readOrder(const std::string& site) {
  using namespace rcresults;
  if (listings_.order == 0) return;
  if (listings_.order != orderOf_ || listings_.newestRace != orderRace_) {
    orderOf_ = listings_.order;
    orderRace_ = listings_.newestRace;
    orderAt_ = 0;
  }
  if (!due(orderAt_, orderRead_ ? 5 * kMinute : kMinute / 2)) return;
  std::string body;
  std::vector<Table> tables;
  // A round that has only just been listed has no order yet, so the one before stays.
  orderRead_ = out_.get(site + listingPath(listings_.order), body, "<footer") && parseListing(body, tables);
  if (orderRead_) data.qualifying = std::make_shared<const std::vector<Table>>(std::move(tables));
}

static bool anyLaps(const std::vector<Row>& rows) {
  return std::any_of(rows.begin(), rows.end(), [](const Row& r) { return r.laps > 0; });
}

static int partIndex(const std::string& part) {
  return part == "Practice" ? 0 : part == "Qualifying" ? 1 : part == "Finals" ? 2 : -1;
}

// To the race after it. In another part of the meeting, how many races and rounds there are isn't known.
static void advance(rcresults::Place& at) {
  if (++at.race <= at.races) return;
  at.race = 1;
  if (++at.round <= at.rounds) return;
  at.part = at.part == "Practice" ? "Qualifying" : at.part == "Qualifying" ? "Finals" : "";
  at.round = 1;
  at.rounds = at.races = 0;
}

// The next race to start. False when the live page doesn't say where the meeting is.
bool Follower::nextPlace(rcresults::Place& at, const std::string& site) {
  at = place_;
  if (at.race == 0) return false;
  bool over = data.clock.ms == 0 && data.phase != Phase::Grid && (data.live.empty() || anyLaps(data.live));
  if (over && !data.live.empty()) {
    // The page can already name the next race above the last one's laps. Then none of its drivers are in them.
    for (const Heat& h : racesIn(at.part, site)) {
      if (h.race != at.race) continue;
      over = std::any_of(h.drivers.begin(), h.drivers.end(), [&](const Driver& d) {
        return std::any_of(data.live.begin(), data.live.end(), [&](const Row& r) { return r.name == d.name; });
      });
    }
  }
  if (data.phase == Phase::Racing || over) advance(at);  // else it is this one
  return true;
}

// The races of a round, from the lists the club publishes; empty when there is no list.
const std::vector<Follower::Heat>& Follower::racesIn(const std::string& part, const std::string& site) {
  static const std::vector<Heat> none;
  int i = partIndex(part);
  if (i < 0) return none;
  const long ids[] = {listings_.practice, listings_.heats, listings_.finals};
  RaceList& list = lists_[i];
  if (ids[i] == 0) return none;
  if (ids[i] != list.id) {
    list = RaceList();
    list.id = ids[i];
  }
  // Read again now and then, since drivers are added on the day.
  if (due(list.readAt, list.races.empty() ? kMinute / 2 : 5 * kMinute)) {
    std::string body;
    std::vector<Table> tables;
    bool got = out_.get(site + rcresults::listingPath(list.id), body, "<footer");
    bool whole = got && body.find("<footer") != std::string::npos;
    list.failed |= list.races.empty();
    if (got && rcresults::parseListing(body, tables)) {
      list.failed = !whole;
      std::string().swap(body);
      list.races.clear();
      for (Table& t : tables) {
        Heat h{t.race, std::move(t.name), {}};
        for (Row& r : t.rows) h.drivers.push_back({std::move(r.car), std::move(r.name), r.transponder});
        list.races.push_back(std::move(h));
      }
    }
  }
  return list.races;
}

void Follower::readDrivers(const std::string& site) {
  if (data.phase != Phase::Racing && !anyLaps(data.live) && !data.live.empty()) {
    // The live page already lists them, bump-ups included.
    data.driversRace = data.current;
    std::vector<Row> rows = data.live;
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return atoi(a.car.c_str()) < atoi(b.car.c_str()); });
    data.drivers = std::move(rows);
    return;
  }
  data.drivers.clear();
  data.driversRace = RaceLabel();
  rcresults::Place at;
  if (!nextPlace(at, site)) return;
  const std::vector<Heat>& races = racesIn(at.part, site);
  for (const Heat& h : races) {
    if (h.race != at.race) continue;
    std::vector<Row> rows;
    for (const Driver& d : h.drivers) {
      Row r;
      r.pos = (int)rows.size() + 1;
      r.car = d.car;
      r.name = d.name;
      rows.push_back(std::move(r));
    }
    data.drivers = std::move(rows);
    data.driversRace.title = "Race " + std::to_string(at.race) + " of " + std::to_string(races.back().race);
    data.driversRace.className = h.name;
    data.driversRace.round = at.part + ", round " + std::to_string(at.round);
  }
}

static bool hasOpenPlace(const std::vector<Follower::Driver>& drivers) {
  return std::any_of(drivers.begin(), drivers.end(), [](const auto& d) { return d.name.rfind("BumpUp", 0) == 0; });
}

// Whether the racer can win a place in the race from the final below it. The places are called "BumpUp A1" and so on,
// where clubs differ in what the letter means, and they keep that name on the live page and in the results.
// Gives the racer as listed in the final they'd come from, null when they can't.
const Follower::Driver* Follower::canMoveUpTo(const Heat& race, const std::vector<Heat>& all) const {
  const std::string final = " Final";  // "MicroB B Final"
  if (race.name.size() <= final.size() || !hasOpenPlace(race.drivers)) return nullptr;
  std::string below = race.name;
  char& letter = below[below.size() - final.size() - 1];
  if (letter < 'A' || letter >= 'Z') return nullptr;
  letter++;
  for (const Heat& h : all) {
    if (h.name != below) continue;
    if (const Driver* d = find(h.drivers)) return d;
    if (const Driver* d = canMoveUpTo(h, all)) return d;
  }
  return nullptr;
}

// The race on track and every one after it that the live page and the published lists tell of.
void Follower::listRaces(const std::string& site) {
  rcresults::Place next;
  data.coming.reset();
  listsRead = false;
  data.racerFound = false;
  data.listedAs.clear();
  if (!nextPlace(next, site)) return;
  for (int i = 0; i < partIndex(place_.part); i++) lists_[i] = RaceList();  // over, and memory is short
  std::vector<ComingRace> coming;
  std::vector<Driver> live;
  for (const Row& r : data.live) live.push_back({r.car, r.name});
  // The lists that can come up are read first, to know if the racer is in any.
  for (int i = partIndex(place_.part); i >= 0 && i < 3; i++) {
    static const char* const kParts[] = {"Practice", "Qualifying", "Finals"};
    for (const Heat& h : racesIn(kParts[i], site)) {
      data.racerFound |= find(h.drivers) != nullptr;
      for (const Driver& d : h.drivers)
        if (isOneOf(d.transponder, transponders)) data.listedAs = d.name;
    }
  }
  if (data.racerFound) data.listedAs.clear();

  auto add = [&](const rcresults::Place& at, bool onTrack) {
    ComingRace r;
    r.title = "Race " + std::to_string(at.race);
    r.round = (at.part == "Qualifying" ? "Round " : at.part + " ") + std::to_string(at.round);
    r.onTrack = onTrack;
    const std::vector<Heat>& all = racesIn(at.part, site);
    for (const Heat& h : all) {
      if (h.race != at.race) continue;
      r.className = h.name;
      mark(r, h.drivers);
      const Driver* from = r.mine ? nullptr : canMoveUpTo(h, all);
      r.maybe = from != nullptr;
      if (from) r.otherTransponder = notTheirs(*from);
    }
    if (at.part == place_.part && at.round == place_.round && at.race == place_.race) {
      // The live page has late changes, such as who moved up from the final below.
      if (!data.current.className.empty()) r.className = data.current.className;
      if (!live.empty() && (onTrack || !anyLaps(data.live))) {
        mark(r, live);
        r.maybe &= !r.mine && hasOpenPlace(live);
      }
    }
    coming.push_back(std::move(r));
  };
  if (data.phase == Phase::Racing) add(place_, true);
  std::string missing;  // the part of the meeting that isn't listed yet
  for (; !next.part.empty() && coming.size() < kMaxComing; advance(next)) {
    if (next.races == 0) {
      // After practice nothing says how many qualifying rounds there are, so what follows them isn't known.
      if (next.part == "Finals" && place_.part == "Practice") break;
      const std::vector<Heat>& races = racesIn(next.part, site);
      if (races.empty()) {
        missing = next.part;
        break;
      }
      next.races = races.back().race;
    }
    add(next, false);
  }
  bool known = std::all_of(coming.begin(), coming.end(), [](const ComingRace& r) { return r.driversKnown; });
  known &= coming.size() < kMaxComing;
  if (!known) data.notComing = "Drivers not listed yet";
  else if (!missing.empty() && (data.racerFound || coming.empty())) data.notComing = missing + " not listed yet";
  else data.notComing = data.racerFound || coming.empty() ? "No more races listed" : "Not in the races listed";
  setComing(std::move(coming));
  listsRead = meetingRead_ && std::none_of(std::begin(lists_), std::end(lists_), [](const RaceList& l) { return l.failed; });
}

uint32_t Follower::stepRcResults() {
  using namespace rcresults;
  const std::string site = p_.siteUrl.empty() ? kHost : p_.siteUrl;
  std::string body;
  if (p_.meetingId > 0) {
    meeting_ = p_.meetingId;
  } else {
    if (p_.venueId <= 0) {
      status = "Choose your club in the settings";
      return 2000;
    }
    tm now;
    if (!out_.localTime(now)) {
      // Any answer from the site carries the time.
      data.connected = out_.get(site + venuePath(p_.venueId), body, "<tbody");
      failures_ = data.connected ? 0 : failures_ + 1;
      status = failures_ < 3 ? "Waiting for the time" : "Can't reach the internet";
      return 3000;
    }
    if (now.tm_yday != day_) {
      day_ = now.tm_yday;
      meeting_ = 0;
      venueAt_ = 0;
      data = Snapshot();
      times_ = RaceTimes();
      partRaced_.clear();
      listsRead = false;
      listings_ = Listings();
      meetingRead_ = false;
      finished.clear();
      finishedKnown = false;
      orderOf_ = 0;
      orderAt_ = resultAt_ = quietSince_ = 0;
      place_ = Place();
    }
    if (meeting_ == 0) {
      if (!data.connected) venueAt_ = 0;  // back after a WiFi drop, so look at once
      if (!due(venueAt_, 2 * kMinute)) {
        status = kNoMeeting;  // again, if the time was missing for a moment
        return 2000;
      }
      long found = 0;
      bool ok = out_.get(site + venuePath(p_.venueId), body, "</tbody>") &&
                findMeeting(body, now.tm_mday, now.tm_mon + 1, now.tm_year + 1900, found);
      if (!ok) {
        venueAt_ = 0;
        status = "RC-Results not reachable";
        data.connected = false;
        return 5000;
      }
      data.connected = true;
      if (found == 0) {
        status = kNoMeeting;
        data.noneToday = true;
        listsRead = true;  // there are none
        return 2000;
      }
      meeting_ = found;
      data.noneToday = false;
      listsRead = false;
    }
  }

  bool got = out_.get(site + livePath(meeting_), body, "StatusLower");
  bool ok = got && parseLive(body, out_.millis(), data, &place_);
  result(ok, got ? "Can't read the RC-Results page" : "RC-Results not reachable");
  if (ok) timeRaces((partIndex(place_.part) + 1) * 1000000L + place_.round * 1000L + place_.race, true);
  bool racing = data.phase == Phase::Racing;
  if (racing) resultSoon_ = false;
  if (wasRacing_ && !racing) {
    resultAt_ = 0;  // look for the new result at once
    resultSoon_ = true;
    racedAt_ = out_.millis();
  }
  if (resultSoon_ && out_.millis() - racedAt_ >= kResultSoonMs) resultSoon_ = false;
  wasRacing_ = racing;
  reached = ok;
  bool lists = need[(size_t)View::Qualifying] || need[(size_t)View::NextDrivers] || need[(size_t)View::MyRaces];
  if ((!racing || (lists && !meetingRead_)) && due(resultAt_, resultSoon_ ? 10 * kSecond : kMinute / 2)) {
    std::string().swap(body);  // its memory is needed for the connection
    MeetingPage page;
    const bool whole = out_.read(site + meetingPath(meeting_), [&](const char* p, size_t n) { page.add(p, n); });
    if (!whole) page = MeetingPage();
    const long newest = page.finished.empty() ? 0 : page.finished.back();
    const Listings found = {page.practice, page.heats, page.finals, page.order, newest};
    if (found.practice || found.heats || found.finals || found.order) {  // else it may not be the meeting's page
      listings_ = found;
      meetingRead_ = true;
      finished = std::move(page.finished);
      finishedKnown = true;
    }
    if (newest > 0 && newest != lastRace_ && out_.get(site + racePath(newest), body, "<footer") &&
        parseRace(body, data))
      lastRace_ = newest;
  }
  std::string().swap(body);  // its memory is needed for a long listing
  if (need[(size_t)View::Qualifying]) readOrder(site);
  if (need[(size_t)View::NextDrivers]) readDrivers(site);
  if (need[(size_t)View::MyRaces]) listRaces(site);
  return ok ? untilNext() : raceIsClose() ? 3 * kSecond : kLiveMs;
}

// How long to wait after reading the live page.
uint32_t Follower::untilNext() {
  if (data.phase != Phase::Waiting || data.clock.direction != 0) {
    quietSince_ = 0;
    return raceIsClose() ? kRacingMs : kLiveMs;
  }
  const uint32_t now = out_.millis();
  if (quietSince_ == 0) quietSince_ = std::max<uint32_t>(now, 1);
  const uint32_t quiet = now - quietSince_;
  return quiet < kQuietMs ? kLiveMs : quiet < kLongQuietMs ? 15000 : 30000;
}
