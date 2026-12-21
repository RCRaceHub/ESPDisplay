#include "follower.h"

#include <algorithm>

#include "rcresults.h"

static constexpr uint32_t kMinute = 60000;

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
  return data.phase == Phase::Racing ? 1500 : 3000;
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
  bool ok = got && parseLive(body, out_.millis(), data);
  result(ok, got ? "Can't read the RC-Results page" : "RC-Results not reachable");
  bool racing = data.phase == Phase::Racing;
  if (wasRacing_ && !racing) resultAt_ = 0;  // look for the new result at once
  wasRacing_ = racing;
  if (!racing && due(resultAt_, kMinute / 2) &&
      out_.get(site + meetingPath(meeting_), body, "<footer")) {
    long newest = newestRace(body);
    if (newest > 0 && newest != lastRace_ && out_.get(site + racePath(newest), body, "<footer") &&
        parseRace(body, data))
      lastRace_ = newest;
  }
  return 5000;
}
