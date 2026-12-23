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
  std::stable_partition(found.begin(), found.end(), [&](const Entry& e) { return sameName(e.name, name_); });
  return done_ = true;
}

void DriverSearch::add(const std::string& name, uint32_t transponder, const std::string& className) {
  if (found.size() >= kMaxFound || !sharesWord(name, name_)) return;
  for (const Entry& e : found)
    if (e.name == name && e.transponder == transponder) return;
  found.push_back({name, transponder, className});
}

bool DriverSearch::step() {
  using namespace rcresults;
  if (done_) return true;
  std::string body;
  if (!venueRead_) {
    if (p_.venueId <= 0) return finish("Set the club's venue number first");
    if (!out_.get(site_ + venuePath(p_.venueId), body, "</tbody>")) return finish("RC-Results not reachable");
    meetings_ = newestMeetings(body, kMaxMeetings);
    venueRead_ = true;
    return meetings_.empty() && finish("No meetings listed for this club");
  }
  if (listing_ > 0) {
    std::vector<Table> tables;
    if (!out_.get(site_ + listingPath(listing_), body, "<footer")) return finish("RC-Results not reachable");
    parseListing(body, tables);
    listing_ = 0;
    listsLeft_--;
    for (const Table& t : tables)
      for (const Row& r : t.rows) add(r.name, r.transponder, t.name);
  } else if (!meetings_.empty()) {
    if (!out_.get(site_ + meetingPath(meetings_.front()), body, "<footer")) return finish("RC-Results not reachable");
    meetings_.erase(meetings_.begin());
    listing_ = findListing(body, "Heat List");
  }
  return listing_ == 0 && (meetings_.empty() || listsLeft_ == 0) &&
         finish(listsLeft_ == 3 ? "No heat lists published yet" : "");
}

std::string DriverSearch::json() const {
  JsonDocument doc;
  doc["done"] = done_;
  doc["problem"] = problem;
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
