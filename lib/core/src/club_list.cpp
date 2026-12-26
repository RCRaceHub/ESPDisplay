#include "club_list.h"

#include <ArduinoJson.h>

#include "rcresults.h"

std::string clubList(const Outside& out) {
  rcresults::ClubPage page;
  std::string problem;
  // Always the real site: a mock race day answers to any club number.
  if (!out.read(rcresults::kHost + rcresults::clubsPath(), [&](const char* p, size_t n) { page.add(p, n); })) {
    problem = "RC-Results not reachable";
    page.clubs.clear();  // some may be missing
  } else if (page.clubs.empty()) {
    problem = "RC-Results has no list of clubs";
  }
  // Written one club at a time, as a document of all of them takes more memory than the answer itself.
  std::string json = "{\"done\":true,\"problem\":\"" + problem + "\",\"clubs\":[", one;
  size_t size = json.size() + 2;
  for (const auto& c : page.clubs) size += c.name.size() + 32;  // 20 and the number, and a few to spare
  json.reserve(size);
  for (const auto& c : page.clubs) {
    JsonDocument o;
    o["id"] = c.id;
    o["name"] = c.name;
    serializeJson(o, one);
    if (json.back() == '}') json += ',';
    json += one;
  }
  json += "]}";
  return json;
}
