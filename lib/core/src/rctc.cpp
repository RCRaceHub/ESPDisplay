#include "rctc.h"

#include <ArduinoJson.h>

#include <algorithm>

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
  long event = doc["eventId"] | 0L;
  ids.isOn = event > 0;
  if (ids.isOn) {
    if (ids.eventId > 0 && event != ids.eventId) out = Snapshot();  // nothing from the last event stays up
    ids.eventId = event;
  }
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
  ids.nextId = next["raceId"] | 0L;
  ids.lastId = last["raceId"] | 0L;
  ids.last = label(last);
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
  std::vector<Row> rows;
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
    rows.push_back(std::move(r));
  }
  out.live = std::move(rows);
  return true;
}

bool parseClock(const std::string& json, uint32_t now, Snapshot& out) {
  JsonDocument doc;
  if (deserializeJson(doc, json) || !doc["elapsedMs"].is<long>()) return false;
  RaceClock c;
  c.known = true;
  c.readAt = now;
  c.elapsedMs = doc["elapsedMs"];
  c.lengthMs = doc["durationMs"] | 0L;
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
  std::vector<Row> rows;
  for (JsonObjectConst o : doc["results"].as<JsonArrayConst>()) {
    Row r;
    r.pos = o["position"] | 0;
    r.car = str(o["carNumber"]);
    r.name = str(o["driverName"]);
    r.laps = o["lapsCompleted"] | 0;
    r.totalMs = o["totalTimeMs"] | 0L;
    r.bestMs = o["bestLapMs"] | 0L;
    rows.push_back(std::move(r));
  }
  fillGaps(rows);
  out.lastResult = std::move(rows);
  return true;
}

// An overall order, on either qualifying board.
static void addOrder(const std::string& name, JsonArrayConst rows, std::vector<Table>& tables) {
  int heat = -1;
  for (JsonObjectConst o : rows) {
    int h = o["heat"] | 0;  // set when each heat of the class has its own order
    if (h != heat) {
      heat = h;
      tables.push_back({0, h > 0 ? name + ", heat " + std::to_string(h) : name, {}});
    }
    Row r;
    r.pos = o["position"] | 0;
    r.name = str(o["driverName"]);
    r.car = str(o["carNumber"]);
    r.laps = o["lapsCompleted"] | 0;
    r.bestMs = o["bestLapMs"] | 0L;
    r.points = o["points"] | -1;
    tables.back().rows.push_back(r);
  }
}

static void keepOrder(JsonObject row) {
  for (const char* k : {"position", "driverName", "carNumber", "lapsCompleted", "bestLapMs", "points", "heat"})
    row[k] = true;
}

static bool setOrder(std::vector<Table>& tables, Snapshot& out) {
  if (tables.empty()) return false;
  out.qualifying = std::make_shared<const std::vector<Table>>(std::move(tables));
  return true;
}

bool parseLiveQualifying(const std::string& json, Snapshot& out) {
  JsonDocument filter, doc;
  filter["roundType"] = filter["className"] = filter["phase"] = true;
  keepOrder(filter["rows"][0].to<JsonObject>());
  if (deserializeJson(doc, json, DeserializationOption::Filter(filter))) return false;
  // It shows practice and finals too, and between heats only the class that has just run.
  if (std::string(doc["roundType"] | "") != "QUALIFIER" || std::string(doc["phase"] | "") != "LIVE") return false;
  std::vector<Table> tables;
  addOrder(str(doc["className"]), doc["rows"], tables);
  return setOrder(tables, out);
}

bool parseQualifying(const std::string& json, Snapshot& out) {
  JsonDocument filter, doc;
  filter["tables"][0]["className"] = true;
  keepOrder(filter["tables"][0]["rows"][0].to<JsonObject>());
  if (deserializeJson(doc, json, DeserializationOption::Filter(filter))) return false;
  std::vector<Table> tables;
  for (JsonObjectConst t : doc["tables"].as<JsonArrayConst>()) addOrder(str(t["className"]), t["rows"], tables);
  return setOrder(tables, out);
}

bool parseTicker(const std::string& json, Snapshot& out, bool& open) {
  JsonDocument filter, doc;
  filter["nextDrivers"] = filter["marshalsPending"] = true;
  if (deserializeJson(doc, json, DeserializationOption::Filter(filter)) || !doc["nextDrivers"].is<JsonArray>())
    return false;
  // RCTC doesn't know the marshals of a race while its drivers depend on the final below.
  open = doc["marshalsPending"] | false;
  std::vector<Row> rows;
  for (JsonVariantConst name : doc["nextDrivers"].as<JsonArrayConst>()) {
    Row r;
    r.pos = (int)rows.size() + 1;
    r.name = str(name);
    rows.push_back(std::move(r));
  }
  out.drivers = std::move(rows);
  return true;
}

void PracticeReader::add(const char* p, size_t size) {
  for (const char* end = p + size; p < end && !bad_; p++) {
    const char c = *p;
    if (!quoted_ && c == '{' && ++depth_ == 2) rest_ += '0';
    std::string& text = depth_ > 1 ? car_ : rest_;
    text += c;
    if (text.size() > 2048) bad_ = true;  // it is something else
    if (escaped_) escaped_ = false;
    else if (quoted_ && c == '\\') escaped_ = true;
    else if (c == '"') quoted_ = !quoted_;
    if (!quoted_ && c == '}' && --depth_ == 1) car();
  }
}

void PracticeReader::car() {
  JsonDocument doc;
  if (deserializeJson(doc, car_)) bad_ = true;
  PracticeRow r;
  r.name = str(doc["name"]);
  r.laps = doc["laps"] | 0;
  r.lastMs = doc["lastLapMs"] | 0L;
  r.bestMs = doc["bestLapMs"] | 0L;
  r.averageMs = doc["bestConsecutiveNMs"] | 0L;  // the sum, until finish()
  r.runs = doc["runs"] | 0;
  rows_.push_back(std::move(r));
  car_.clear();
}

bool PracticeReader::finish(std::shared_ptr<Practice>& out) {
  JsonDocument doc;
  if (bad_ || deserializeJson(doc, rest_)) return false;
  const std::string status = doc["status"] | "";
  if (status == "NONE") {
    out = nullptr;
    return true;
  }
  if ((status != "RUNNING" && status != "STOPPED") || !doc["rows"].is<JsonArray>()) return false;
  auto p = std::make_shared<Practice>();
  p->running = status == "RUNNING";
  p->name = str(doc["sessionName"]);
  p->averageOf = doc["bestLapN"] | 0;
  p->rows = std::move(rows_);
  for (PracticeRow& r : p->rows) r.averageMs = p->averageOf > 0 ? r.averageMs / p->averageOf : 0;
  // RCTC has the most laps first, which says little when everybody comes and goes. Sorted in place, for the memory.
  std::sort(p->rows.begin(), p->rows.end(), [](const PracticeRow& a, const PracticeRow& b) {
    if (a.bestMs != b.bestMs) return b.bestMs == 0 || (a.bestMs > 0 && a.bestMs < b.bestMs);
    return a.laps != b.laps ? a.laps > b.laps : a.name < b.name;
  });
  out = std::move(p);
  return true;
}

ComingRace comingRace(const RaceLabel& l) {
  ComingRace r;
  r.title = l.title;
  r.className = l.className;
  // "Qualifying, round 2" -> "Round 2", "Finals, round 2" -> "Finals 2"
  const std::string comma = ", round ";
  size_t at = l.round.find(comma);
  std::string part = l.round.substr(0, at);
  r.round = at == std::string::npos ? part : (part == "Qualifying" ? "Round" : part) + " " + l.round.substr(at + comma.size());
  return r;
}

bool parseRaces(const std::string& json, std::vector<ListedRace>& out) {
  JsonDocument filter, doc;
  for (const char* k : {"raceId", "roundType", "roundNumber", "className", "heatNumber", "finalLetter", "finalsRound", "status"})
    filter[0][k] = true;
  if (deserializeJson(doc, json, DeserializationOption::Filter(filter)) || !doc.is<JsonArray>()) return false;
  out.clear();
  for (JsonObjectConst o : doc.as<JsonArrayConst>()) {
    std::string status = o["status"] | "";
    out.push_back({o["raceId"] | 0L, status == "PENDING" || status == "GRID", comingRace(label(o))});
  }
  return true;
}

void ResultReader::add(const char* p, size_t size) {
  for (const char* end = p + size; p < end; p++) {
    char c = *p;
    if (!quoted_ && c == '{') {
      if (finishedAt == 0) {  // it comes before the drivers
        const std::string key = "\"finishedAt\"";
        size_t at = text_.find(key);
        std::string value;
        if (at != std::string::npos && between(text_, "\"", "\"", at += key.size(), value)) finishedAt = parseIsoTime(value);
      }
      text_.clear();
      tooLong_ = false;
    }
    if (escaped_) escaped_ = false;
    else if (quoted_ && c == '\\') escaped_ = true;
    else if (c == '"') quoted_ = !quoted_;
    if (text_.size() < 1024) text_ += c;
    else tooLong_ = true;
    if (quoted_ || c != '}') continue;
    if (!tooLong_) object();
    text_.clear();
  }
}

void ResultReader::object() {
  JsonDocument doc;
  if (deserializeJson(doc, text_)) return;
  if (doc["driverName"].is<const char*>()) {
    drivers++;
    std::string name = str(doc["driverName"]);
    if (!sameName(name, name_) || ++found > 1) return;
    entryId = doc["entryId"] | 0L;
    row.pos = doc["position"] | 0;
    row.car = str(doc["carNumber"]);
    row.name = name;
    row.laps = doc["lapsCompleted"] | 0;
    row.totalMs = doc["totalTimeMs"] | 0L;
    row.bestMs = doc["bestLapMs"] | 0L;
    retired = doc["dnf"] | false;
    absent = doc["dns"] | false;
  } else if (found > 0 && doc["lapNumber"].is<int>() && (doc["entryId"] | 0L) == entryId) {
    size_t lap = doc["lapNumber"] | 0;  // lap 0 is the grid
    if (lap < 1 || lap > 1000) return;
    if (lapsMs.size() < lap) lapsMs.resize(lap);
    lapsMs[lap - 1] = doc["lapTimeMs"] | 0L;
  }
}

}  // namespace rctc
