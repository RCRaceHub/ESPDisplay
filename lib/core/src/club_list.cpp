#include "club_list.h"

#include <ArduinoJson.h>

#include "rcresults.h"

std::string clubList(const Outside& out) {
  std::vector<rcresults::Club> clubs;
  std::string problem;
  {
    std::string body;  // gone before the answer is made, as the display has little memory
    // Always the real site: a mock race day answers to any club number.
    if (!out.get(rcresults::kHost + rcresults::clubsPath(), body, "<footer")) problem = "RC-Results not reachable";
    else if (!rcresults::parseClubs(body, clubs)) problem = "RC-Results has no list of clubs";
  }
  JsonDocument doc;
  doc["done"] = true;
  doc["problem"] = problem;
  JsonArray list = doc["clubs"].to<JsonArray>();
  for (const auto& c : clubs) {
    JsonObject o = list.add<JsonObject>();
    o["id"] = c.id;
    o["name"] = c.name;
  }
  std::string json;
  serializeJson(doc, json);
  return json;
}
