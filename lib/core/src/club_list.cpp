#include "club_list.h"

#include <ArduinoJson.h>

#include <new>

#include "rcresults.h"

std::string clubList(const Outside& out) {
  rcresults::ClubPage page;
  std::string problem;
  bool noRoom = false;
  // Always the real site: a mock race day answers to any club number.
  const bool whole = out.read(rcresults::kHost + rcresults::clubsPath(), [&](const char* p, size_t n) {
    if (noRoom) return;
    try {
      page.add(p, n);
    } catch (const std::bad_alloc&) {  // reading on would only say that it failed, as when the site is down
      noRoom = true;
    }
  });
  if (noRoom) throw std::bad_alloc();
  if (!whole) {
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
    if (o.overflowed()) throw std::bad_alloc();  // it would be left out of the list without a word
    serializeJson(o, one);
    if (json.back() == '}') json += ',';
    json += one;
  }
  json += "]}";
  return json;
}
