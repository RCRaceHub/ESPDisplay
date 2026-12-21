#include "rctc.h"

#include <ArduinoJson.h>

#include "text.h"

namespace rctc {

static std::string str(JsonVariantConst v) { return toAscii(v | ""); }

static RaceLabel label(JsonObjectConst r) {
  RaceLabel l;
  if (r.isNull()) return l;
  std::string type = r["roundType"] | "";
  l.className = str(r["className"]);
  const char* letter = r["finalLetter"];
  if (letter) {
    l.title = toAscii(letter) + " Final";
  } else {
    l.title = "Heat " + std::to_string(r["heatNumber"] | 0);
  }
  l.round = type == "QUALIFIER" ? "Qualifying" : type == "PRACTICE" ? "Practice" : "Finals";
  int n = letter ? (r["finalsRound"] | 0) : (r["roundNumber"] | 0);
  if (n > 0) l.round += ", round " + std::to_string(n);
  return l;
}

bool parseNowNext(const std::string& json, Races& ids, Snapshot& out) {
  JsonDocument doc;
  if (deserializeJson(doc, json) || !doc.is<JsonObject>()) return false;
  JsonObjectConst cur = doc["currentRace"], next = doc["nextRace"], last = doc["lastCompletedRace"];
  out.event = str(doc["eventName"]);
  std::string nextStatus = next["status"] | "";
  if (!cur.isNull()) {
    out.phase = std::string(cur["status"] | "") == "STOPPED" ? Phase::Stopped : Phase::Racing;
  } else if (nextStatus == "GRID") {
    cur = next;
    out.phase = Phase::Grid;
  } else {
    out.phase = next.isNull() ? Phase::None : Phase::Waiting;
  }
  long was = ids.currentId;
  ids.currentId = cur["raceId"] | 0L;
  ids.lastId = last["raceId"] | 0L;
  out.current = label(cur);
  out.next = label(next);
  if (ids.currentId != was || ids.currentId == 0) {
    out.live.clear();
    out.clock = RaceClock();
  }
  return true;
}

bool parseLive(const std::string& json, Snapshot& out) {
  JsonDocument filter;
  for (const char* k : {"position", "carNumber", "driverName", "lapsCompleted", "lastLapMs", "bestLapMs",
                        "totalTimeMs", "gapToLeaderMs", "lapsDown"})
    filter[0][k] = true;
  JsonDocument doc;
  if (deserializeJson(doc, json, DeserializationOption::Filter(filter)) || !doc.is<JsonArray>()) return false;
  out.live.clear();
  for (JsonObjectConst o : doc.as<JsonArrayConst>()) {
    Row r;
    r.pos = o["position"] | 0;
    r.car = str(o["carNumber"]);
    r.name = str(o["driverName"]);
    r.laps = o["lapsCompleted"] | 0;
    r.lastMs = o["lastLapMs"] | 0L;
    r.bestMs = o["bestLapMs"] | 0L;
    r.totalMs = o["totalTimeMs"] | 0L;
    r.lapsDown = o["lapsDown"] | 0;
    r.gapMs = o["gapToLeaderMs"] | -1L;
    out.live.push_back(r);
  }
  return true;
}

bool parseClock(const std::string& json, uint32_t now, Snapshot& out) {
  JsonDocument doc;
  if (deserializeJson(doc, json) || !doc["elapsedMs"].is<long>()) return false;
  RaceClock c;
  c.known = true;
  c.readAt = now;
  bool running = doc["running"] | false;
  if (doc["remainingMs"].is<long>()) {
    c.ms = doc["remainingMs"];
    c.direction = running ? -1 : 0;
  } else {
    c.ms = doc["elapsedMs"];
    c.direction = running ? 1 : 0;
  }
  out.clock = c;
  return true;
}

bool parseResults(const std::string& json, Snapshot& out) {
  JsonDocument filter;
  filter["race"] = true;
  for (const char* k : {"position", "carNumber", "driverName", "lapsCompleted", "totalTimeMs", "bestLapMs"})
    filter["results"][0][k] = true;
  JsonDocument doc;
  if (deserializeJson(doc, json, DeserializationOption::Filter(filter)) || !doc["results"].is<JsonArray>())
    return false;
  out.lastRace = label(doc["race"]);
  out.lastResult.clear();
  for (JsonObjectConst o : doc["results"].as<JsonArrayConst>()) {
    Row r;
    r.pos = o["position"] | 0;
    r.car = str(o["carNumber"]);
    r.name = str(o["driverName"]);
    r.laps = o["lapsCompleted"] | 0;
    r.totalMs = o["totalTimeMs"] | 0L;
    r.bestMs = o["bestLapMs"] | 0L;
    out.lastResult.push_back(r);
  }
  fillGaps(out.lastResult);
  return true;
}

}  // namespace rctc
