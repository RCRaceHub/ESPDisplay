#include "follower.h"

#include <algorithm>

#include "rcresults.h"
#include "text.h"

static constexpr uint32_t kMinute = 60000, kSecond = 1000;
static constexpr size_t kMaxComing = 80;  // a long day, and a limit if a page is misread

bool Follower::due(uint32_t& last, uint32_t every) {
  if (last != 0 && out_.millis() - last < every) return false;
  last = std::max<uint32_t>(out_.millis(), 1);  // 0 means never
  return true;
}

// One failed request is common on track WiFi, so only a run of them is worth showing.
void Follower::result(bool ok, const std::string& problem) {
  failures_ = ok ? 0 : failures_ + 1;
  if (ok) status.clear();
  else if (failures_ >= 3 || data.event.empty()) status = problem;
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
  if (ids_.currentId > 0) {
    std::string race = base + "/races/" + std::to_string(ids_.currentId);
    if (out_.get(race + "/live-timing", body, nullptr)) rctc::parseLive(body, data);
    if (out_.get(race + "/clock", body, nullptr)) rctc::parseClock(body, out_.millis(), data);
  }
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
    }
    data.driversRace = data.next;
    if (ids_.nextId > 0 && due(driversAt_, (data.drivers.empty() ? 5 : 30) * kSecond) && out_.get(base + "/ticker" + event, body, nullptr))
      rctc::parseTicker(body, data);
  }
  if (myRaces) {
    if (ids_.eventId != listedOf_ || ids_.nextId != listedNext_) {
      if (ids_.eventId != listedOf_) listed_.clear();
      listedOf_ = ids_.eventId;
      listedNext_ = ids_.nextId;
      listedAt_ = 0;
    }
    // Most clubs won't have it switched on, and then only this race and the next are known.
    if (ids_.eventId > 0 && due(listedAt_, kMinute)) {
      std::string url = p_.rctcUrl + "/api/v1/public/events/" + std::to_string(ids_.eventId) + "/races";
      if (out_.get(url, body, nullptr)) rctc::parseRaces(body, listed_);
    }
    listRctcRaces();
  }
  return data.phase == Phase::Racing ? 1500 : 3000;
}

void Follower::listRctcRaces() {
  data.coming.clear();
  if (data.phase == Phase::Racing || data.phase == Phase::Stopped) {
    ComingRace r = rctc::comingRace(data.current);
    r.onTrack = true;
    mark(r, data.live);
    data.coming.push_back(r);
  }
  if (ids_.nextId > 0) {
    ComingRace r = rctc::comingRace(data.next);
    mark(r, data.drivers);
    data.coming.push_back(r);
  }
  for (const auto& l : listed_)
    if (l.toCome && l.id != ids_.currentId && l.id != ids_.nextId && data.coming.size() < kMaxComing)
      data.coming.push_back(l.race);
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
bool Follower::nextPlace(rcresults::Place& at) const {
  at = place_;
  if (at.race == 0) return false;
  bool racing = data.phase == Phase::Racing;
  bool lined = !data.live.empty() && !anyLaps(data.live);  // up on the page, but not run yet
  if (racing || (data.clock.ms == 0 && !lined)) advance(at);  // else it is counting down to this one
  return true;
}

// The races of a round, from the lists the club publishes; empty when there is no list.
const std::vector<Table>& Follower::racesIn(const std::string& part, const std::string& site) {
  static const std::vector<Table> none;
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
    if (out_.get(site + rcresults::listingPath(list.id), body, "<footer")) rcresults::parseListing(body, list.races);
  }
  return list.races;
}

void Follower::readDrivers(const std::string& site) {
  if (data.phase != Phase::Racing && !anyLaps(data.live) && !data.live.empty()) {
    // The live page already lists them, bump-ups included.
    data.driversRace = data.current;
    data.drivers = data.live;
    std::stable_sort(data.drivers.begin(), data.drivers.end(),
                     [](const Row& a, const Row& b) { return atoi(a.car.c_str()) < atoi(b.car.c_str()); });
    return;
  }
  data.drivers.clear();
  data.driversRace = RaceLabel();
  rcresults::Place at;
  if (!nextPlace(at)) return;
  const std::vector<Table>& races = racesIn(at.part, site);
  for (const Table& t : races) {
    if (t.race != at.race) continue;
    data.drivers = t.rows;
    data.driversRace.title = "Race " + std::to_string(at.race) + " of " + std::to_string(races.back().race);
    data.driversRace.className = t.name;
    data.driversRace.round = at.part + ", round " + std::to_string(at.round);
  }
}

void Follower::mark(ComingRace& race, const std::vector<Row>& drivers) const {
  if (drivers.empty()) return;
  race.driversKnown = true;
  const std::string wanted = toAscii(racer);
  for (const Row& r : drivers) {
    if (!sameName(r.name, wanted)) continue;
    race.mine = true;
    race.car = r.car;
  }
}

// The race on track and every one after it that the live page and the published lists tell of.
void Follower::listRaces(const std::string& site) {
  rcresults::Place next;
  data.coming.clear();
  data.comingIsAll = true;
  if (!nextPlace(next)) return;
  for (int i = 0; i < partIndex(place_.part); i++) lists_[i] = RaceList();  // over, and memory is short
  auto add = [&](const rcresults::Place& at, bool onTrack) {
    ComingRace r;
    r.title = "Race " + std::to_string(at.race);
    r.round = (at.part == "Qualifying" ? "Round " : at.part + " ") + std::to_string(at.round);
    r.onTrack = onTrack;
    for (const Table& t : racesIn(at.part, site)) {
      if (t.race != at.race) continue;
      r.className = t.name;
      mark(r, t.rows);
    }
    if (at.part == place_.part && at.round == place_.round && at.race == place_.race) {
      // The live page has late changes, such as who moved up from the final below.
      if (!data.current.className.empty()) r.className = data.current.className;
      if (onTrack || !anyLaps(data.live)) mark(r, data.live);
    }
    data.coming.push_back(std::move(r));
  };
  if (data.phase == Phase::Racing) add(place_, true);
  for (; !next.part.empty() && data.coming.size() < kMaxComing; advance(next)) {
    if (next.races == 0) {
      const std::vector<Table>& races = racesIn(next.part, site);
      if (races.empty()) break;  // not drawn yet
      next.races = races.back().race;
    }
    add(next, false);
  }
}

uint32_t Follower::stepRcResults() {
  using namespace rcresults;
  const std::string site = p_.siteUrl.empty() ? kHost : p_.siteUrl;
  std::string body;
  if (p_.meetingId > 0) {
    meeting_ = p_.meetingId;
  } else {
    if (p_.venueId <= 0) {
      status = "Set the club's venue number in the settings";
      return 2000;
    }
    tm now;
    if (!out_.localTime(now)) {
      status = "Waiting for the time";
      // Any answer from the site carries the time.
      out_.get(site + venuePath(p_.venueId), body, "<tbody");
      return 3000;
    }
    if (now.tm_yday != day_) {
      day_ = now.tm_yday;
      meeting_ = 0;
      venueAt_ = 0;
      data = Snapshot();
      listings_ = Listings();
      meetingRead_ = false;
      orderOf_ = 0;
      orderAt_ = resultAt_ = 0;
      place_ = Place();
    }
    if (meeting_ == 0) {
      if (!due(venueAt_, 2 * kMinute)) return 2000;
      long found = 0;
      bool ok = out_.get(site + venuePath(p_.venueId), body, "</tbody>") &&
                findMeeting(body, now.tm_mday, now.tm_mon + 1, now.tm_year + 1900, found);
      if (!ok) {
        venueAt_ = 0;
        status = "RC-Results not reachable";
        return 5000;
      }
      if (found == 0) {
        status = "No meeting on RC-Results today";
        return 2000;
      }
      meeting_ = found;
    }
  }

  bool got = out_.get(site + livePath(meeting_), body, "StatusLower");
  bool ok = got && parseLive(body, out_.millis(), data, &place_);
  result(ok, got ? "Can't read the RC-Results page" : "RC-Results not reachable");
  bool racing = data.phase == Phase::Racing;
  if (wasRacing_ && !racing) resultAt_ = 0;  // look for the new result at once
  wasRacing_ = racing;
  bool lists = need[(size_t)View::Qualifying] || need[(size_t)View::NextDrivers] || need[(size_t)View::MyRaces];
  if ((!racing || (lists && !meetingRead_)) && due(resultAt_, kMinute / 2) &&
      out_.get(site + meetingPath(meeting_), body, "<footer")) {
    long newest = newestRace(body);
    Listings found = {findListing(body, "Practice List"), findListing(body, "Heat List"),
                      findListing(body, "Final List"), findListing(body, "Qualifying - Round"), newest};
    if (found.practice || found.heats || found.finals || found.order) {  // else it may not be the meeting's page
      listings_ = found;
      meetingRead_ = true;
    }
    if (newest > 0 && newest != lastRace_ && out_.get(site + racePath(newest), body, "<footer") &&
        parseRace(body, data))
      lastRace_ = newest;
  }
  std::string().swap(body);  // its memory is needed for a long listing
  if (need[(size_t)View::Qualifying]) readOrder(site);
  if (need[(size_t)View::NextDrivers]) readDrivers(site);
  if (need[(size_t)View::MyRaces]) listRaces(site);
  return 5000;
}
