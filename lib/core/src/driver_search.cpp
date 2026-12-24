#include "driver_search.h"

#include <ArduinoJson.h>

#include <algorithm>

#include "rcresults.h"
#include "text.h"

static constexpr size_t kMaxMeetings = 5;  // some may have no heat list, such as one that is still to come
static constexpr size_t kMaxFound = 40;

DriverSearch::DriverSearch(const Profile& p, const Outside& out, const std::string& name)
    : p_(p), out_(out), name_(toAscii(name)), site_(p.siteUrl.empty() ? rcresults::kHost : p.siteUrl) {
  if (p.meetingId > 0) {
    meetings_ = {p.meetingId};
    venueRead_ = true;
  }
}

bool DriverSearch::finish(const std::string& why) {
  if (found.empty()) problem = why;
  else if (failed_) note = "Some lists could not be read, so there may be more";
  std::stable_partition(found.begin(), found.end(), [&](const Entry& e) { return sameName(e.name, name_); });
  return done_ = true;
}

void DriverSearch::add(const std::string& name, uint32_t transponder, const std::string& className) {
  if (!sharesWord(name, name_)) return;
  for (const Entry& e : found)
    if (e.name == name && e.transponder == transponder) return;
  if (found.size() >= kMaxFound) {  // the last one with only a part of the name makes way for the whole one
    auto part = std::find_if(found.rbegin(), found.rend(), [&](const Entry& e) { return !sameName(e.name, name_); });
    if (!sameName(name, name_) || part == found.rend()) return;
    found.erase(std::next(part).base());
  }
  found.push_back({name, transponder, className});
}

bool DriverSearch::step() {
  using namespace rcresults;
  if (done_) return true;
  std::string body;
  if (!venueRead_) {
    if (p_.venueId <= 0) return finish("Choose your club first");
    if (!out_.get(site_ + venuePath(p_.venueId), body, "</tbody>")) return finish("RC-Results not reachable");
    meetings_ = newestMeetings(body, kMaxMeetings);
    venueRead_ = true;
    return meetings_.empty() && finish("No meetings listed for this club");
  }
  if (listing_ > 0) {
    std::vector<Table> tables;
    // One that fails, or is too long for the display, doesn't stop the others.
    failed_ |= !out_.get(site_ + listingPath(listing_), body, "<footer") || !parseListing(body, tables);
    listed_ = true;
    listing_ = 0;
    listsLeft_--;
    for (const Table& t : tables)
      for (const Row& r : t.rows) add(r.name, r.transponder, t.name);
  } else if (!meetings_.empty()) {
    MeetingPage page;
    bool ok = out_.read(site_ + meetingPath(meetings_.front()), [&](const char* p, size_t n) { page.add(p, n); });
    failed_ |= !ok;
    meetings_.erase(meetings_.begin());
    listing_ = ok ? page.heats : 0;
  }
  return listing_ == 0 && (meetings_.empty() || listsLeft_ == 0) &&
         finish(failed_ ? "Some lists could not be read. Try again" : listed_ ? "" : "No heat lists published yet");
}

std::string DriverSearch::json() const {
  JsonDocument doc;
  doc["done"] = done_;
  doc["problem"] = problem;
  doc["note"] = note;
  JsonArray drivers = doc["drivers"].to<JsonArray>();
  for (const Entry& e : found) {
    JsonObject o = drivers.add<JsonObject>();
    o["name"] = e.name;
    o["transponder"] = e.transponder;
    o["class"] = e.className;
  }
  std::string out;
  serializeJson(doc, out);
  return out;
}
