#include "follower.h"

#include <algorithm>

#include "rcresults.h"

static constexpr uint32_t kMinute = 60000, kSecond = 1000;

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
  if (need[(size_t)View::NextDrivers]) {
    if (ids_.nextId != driversOf_) {
      data.drivers.clear();
      driversOf_ = ids_.nextId;
      driversAt_ = 0;
    }
    data.driversRace = data.next;
    if (ids_.nextId > 0 && due(driversAt_, (data.drivers.empty() ? 5 : 30) * kSecond) && out_.get(base + "/ticker" + event, body, nullptr))
      rctc::parseTicker(body, data);
  }
  return data.phase == Phase::Racing ? 1500 : 3000;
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

void Follower::readDrivers(const std::string& site) {
  using namespace rcresults;
  Place at = place_;
  bool racing = data.phase == Phase::Racing;
  bool noLaps = std::none_of(data.live.begin(), data.live.end(), [](const Row& r) { return r.laps > 0; });
  if (!racing && noLaps && !data.live.empty()) {  // the live page already lists them, bump-ups included
    data.driversRace = data.current;
    data.drivers = data.live;
    std::stable_sort(data.drivers.begin(), data.drivers.end(),
                     [](const Row& a, const Row& b) { return atoi(a.car.c_str()) < atoi(b.car.c_str()); });
    return;
  }
  data.drivers.clear();
  data.driversRace = RaceLabel();
  if (at.race == 0) return;
  if (racing || data.clock.ms == 0) at.race++;  // else it is counting down to this one
  if (at.race > at.races) {
    at.race = 1;
    if (++at.round > at.rounds) {
      at.part = at.part == "Practice" ? "Qualifying" : at.part == "Qualifying" ? "Finals" : "";
      at.round = 1;
      at.rounds = 0;
    }
  }
  long list = at.part == "Practice"     ? listings_.practice
              : at.part == "Qualifying" ? listings_.heats
              : at.part == "Finals"     ? listings_.finals
                                        : 0;
  if (list == 0) return;
  if (list != driversOf_) {
    driversOf_ = list;
    driversAt_ = 0;
    races_.clear();
  }
  // Read again now and then, since drivers are added on the day.
  if (due(driversAt_, races_.empty() ? kMinute / 2 : 5 * kMinute)) {
    std::string body;
    if (out_.get(site + listingPath(list), body, "<footer")) parseListing(body, races_);
  }
  for (const Table& t : races_) {
    if (t.race != at.race) continue;
    data.drivers = t.rows;
    data.driversRace.title = "Race " + std::to_string(at.race) + " of " + std::to_string(races_.back().race);
    data.driversRace.className = t.name;
    data.driversRace.round = at.part + ", round " + std::to_string(at.round);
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
      orderOf_ = driversOf_ = 0;
      orderAt_ = driversAt_ = resultAt_ = 0;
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
  bool lists = need[(size_t)View::Qualifying] || need[(size_t)View::NextDrivers];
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
  return 5000;
}
