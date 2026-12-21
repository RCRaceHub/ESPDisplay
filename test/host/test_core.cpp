// Host tests for lib/core. Run with: make test
#include <ArduinoJson.h>

#include <cstdio>
#include <fstream>
#include <iterator>

#include "config.h"
#include "rcresults.h"
#include "rctc.h"
#include "scheduler.h"
#include "text.h"

static int failures = 0, checks = 0;
template <class A, class B>
static void same(const A& got, const B& want, const char* expr, int line) {
  checks++;
  if (got == want) return;
  failures++;
  printf("test_core.cpp:%d: %s\n", line, expr);
  if constexpr (std::is_convertible_v<A, std::string>) printf("  got \"%s\"\n", std::string(got).c_str());
  else if constexpr (std::is_arithmetic_v<A>) printf("  got %ld\n", (long)got);
}
#define EQ(got, want) same(got, want, #got " == " #want, __LINE__)
#define OK(x) EQ((bool)(x), true)

static std::string fixture(const char* name) {
  std::ifstream f(std::string(FIXTURES "/") + name);
  if (!f) printf("missing fixture %s\n", name), failures++;
  return std::string(std::istreambuf_iterator<char>(f), {});
}

static void text() {
  EQ(toAscii("Zo\xC3\xAB \xE2\x80\x94 \xF0\x9F\x8F\x81"), "Zoe - ?");
  EQ(toAscii("\xC3"), "?");
  EQ(htmlText(" <a href=\"x\">Fran  O&#39;Mock</a>&nbsp;&amp; co "), "Fran O'Mock & co");
  EQ(formatLap(18520), "18.52");
  EQ(formatLap(62400), "1:02.40");
  EQ(formatLap(59999), "1:00.00");
  EQ(formatClock(245000), "4:05");
  EQ(secondsToMs("311.55"), 311550);
  EQ(parseHttpDate("Mon, 21 Dec 2026 20:40:00 GMT"), 1797885600);
  EQ(parseHttpDate("Tue, 29 Feb 2028 00:00:01 GMT"), 1835395201);
  EQ(parseHttpDate("yesterday"), 0);
}

static void liveRacing() {
  Snapshot s;
  OK(rcresults::parseLive(fixture("live-racing.html"), 1000, s));
  EQ(s.event, "Example Meeting");
  OK(s.phase == Phase::Racing);
  EQ(s.current.title, "Race 5 of 6");
  EQ(s.next.title, "Race 6 of 6");
  OK(s.clock.known);
  EQ(s.clock.ms, 106000);
  EQ(s.clock.at(3000), 108000);
  OK(!s.live.empty());
  EQ(s.live[0].name, "Alex Example");
  OK(s.live[0].laps > 0 && s.live[0].totalMs > 0 && s.live[0].bestMs > 0);
  EQ(s.live[0].gapMs, 0);
}

static void livePhases() {
  Snapshot s;
  OK(rcresults::parseLive(fixture("live-countdown.html"), 0, s));
  OK(s.phase == Phase::Waiting);
  EQ(s.next.className, "GT12");
  EQ(s.clock.at(7000), 70000);
  EQ(s.clock.at(999000), 0);
  OK(rcresults::parseLive(fixture("live-orange.html"), 0, s));
  OK(s.phase == Phase::Grid);
  EQ(s.clock.direction, -1);
  OK(rcresults::parseLive(fixture("live-red.html"), 0, s));
  OK(s.phase == Phase::Grid);

  s.lastRace.title = "kept";
  OK(rcresults::parseLive(fixture("live-finished.html"), 0, s));
  OK(s.phase == Phase::Waiting);
  EQ(s.clock.direction, 0);
  EQ(s.event, "MicroB Championship");
  EQ(s.current.round, "Finals, round 2 of 2");
  EQ(s.current.className, "MicroB - B Final");
  EQ(s.lastRace.title, "kept");
  EQ(s.live.size(), 6u);
  EQ(s.live[1].lapsDown, 1);
  EQ(s.live[1].gapMs, -1);
}

static void rcResultsPages() {
  long id = -1;
  OK(rcresults::findMeeting(fixture("venue.html"), 29, 11, 2026, id));
  EQ(id, 22171);
  OK(rcresults::findMeeting(fixture("venue.html"), 21, 12, 2026, id));
  EQ(id, 0);
  OK(!rcresults::findMeeting("<html>down for maintenance</html>", 1, 1, 2026, id));

  EQ(rcresults::newestRace(fixture("meeting.html")), 465402);
  EQ(rcresults::newestRace("<html></html>"), 0);

  Snapshot s;
  OK(rcresults::parseRace(fixture("race.html"), s));
  EQ(s.lastRace.title, "Race 3");
  EQ(s.lastRace.className, "MicroB - B Final");
  EQ(s.lastRace.round, "Finals - Round 2");
  EQ(s.lastResult.size(), 6u);
  EQ(s.lastResult[0].name, "Alex Example");
  EQ(s.lastResult[0].totalMs, 311550);
  EQ(s.lastResult[3].gapMs, -1);
}

static void damagedPages() {
  std::string page = fixture("live-racing.html");
  for (size_t n = 0; n < page.size(); n += 97) {
    Snapshot s;
    s.event = "before";
    if (!rcresults::parseLive(page.substr(0, n), 0, s)) EQ(s.event, "before");
  }
}

static void rctcBoards() {
  Snapshot s;
  rctc::Races ids;
  OK(rctc::parseNowNext(fixture("now-next.json"), ids, s));
  EQ(ids.currentId, 501);
  EQ(ids.lastId, 500);
  OK(s.phase == Phase::Racing);
  EQ(s.current.title, "Heat 2");
  EQ(s.current.round, "Qualifying, round 1");
  EQ(s.next.title, "A Final");
  EQ(s.next.round, "Finals, round 2");
  OK(rctc::parseLive(fixture("live-timing.json"), s));
  EQ(s.live.size(), 3u);
  EQ(s.live[0].name, "Zoe Example");
  EQ(s.live[1].gapMs, 800);
  EQ(s.live[2].lapsDown, 1);
  EQ(s.live[2].gapMs, -1);
  EQ(s.live[2].car, "");
  OK(rctc::parseClock(fixture("clock.json"), 0, s));
  EQ(s.clock.at(600), 116000);
  OK(rctc::parseResults(fixture("results.json"), s));
  EQ(s.lastResult[1].gapMs, 1250);

  OK(rctc::parseNowNext("{\"eventName\":null,\"currentRace\":null,\"nextRace\":null,\"lastCompletedRace\":null}", ids, s));
  OK(s.phase == Phase::None);
  OK(s.live.empty());
  OK(!s.clock.known);
  EQ(ids.currentId, 0);
  OK(!rctc::parseNowNext("<html>", ids, s));
  OK(!rctc::parseLive("{}", s));
}

static void config() {
  Config c = defaultConfig();
  c.networks = {{"track", "secret"}};
  c.display.invertColours = true;
  c.display.brightness = 30;
  std::string shown = configToJson(c, false);
  EQ(shown.find("secret"), std::string::npos);
  Config back;
  OK(configFromJson(shown, c, back));  // saving the settings page keeps passwords it never saw
  EQ(back.networks[0].password, "secret");
  EQ(back.profile().venueId, 1057);
  OK(back.display.invertColours && !back.display.upsideDown);
  EQ(back.display.brightness, 30);
  OK(back.profile().views == c.profile().views);
  OK(configFromJson(configToJson(c, true), Config(), back));
  EQ(back.networks[0].password, "secret");
  OK(configFromJson("{\"active\":9,\"profiles\":[{\"rctcUrl\":\" 10.0.0.2:8080/ \",\"views\":[\"nope\"],\"dwellSec\":0}]}", c, back));
  EQ(back.active, 0u);
  EQ(back.profile().rctcUrl, "http://10.0.0.2:8080");
  EQ(back.profile().dwellSec, 3);
  EQ(back.profile().views.size(), 1u);
  OK(configFromJson("{}", c, back));
  EQ(back.profiles.size(), 2u);
  OK(!configFromJson("nonsense", c, back));

  // Saved before the settings had a version: the profile in use gives the brightness.
  OK(configFromJson("{\"active\":1,\"invertColours\":true,\"upsideDown\":true,\"networks\":[{\"ssid\":\"track\",\"password\":\"old\"}],"
                    "\"profiles\":[{\"name\":\"A\",\"brightness\":20},{\"name\":\"B\",\"brightness\":45,\"venueId\":7}]}",
                    Config(), back));
  EQ(back.display.brightness, 45);
  OK(back.display.invertColours && back.display.upsideDown);
  EQ(back.profile().venueId, 7);
  EQ(back.networks[0].password, "old");
  // The new place wins, and is kept in range.
  OK(configFromJson("{\"display\":{\"brightness\":0,\"upsideDown\":false},\"upsideDown\":true,\"profiles\":[{\"brightness\":45}]}",
                    c, back));
  EQ(back.display.brightness, 5);
  OK(!back.display.upsideDown);

  Profile a = defaultConfig().profiles[0], b = a;
  b.name = "Other";
  b.dwellSec = 60;
  OK(sameSource(a, b));
  b.venueId++;
  OK(!sameSource(a, b));
}

// The example in the docs has every setting, in the order the display writes them.
static void exampleSettings() {
  std::ifstream f("docs/example-settings.json");
  std::string example((std::istreambuf_iterator<char>(f)), {});
  Config c;
  OK(configFromJson(example, Config(), c));
  JsonDocument doc;
  OK(!deserializeJson(doc, example));
  std::string compact;
  serializeJson(doc, compact);
  EQ(compact, configToJson(c, false));
}

static void scheduler() {
  Profile p;
  p.dwellSec = 10;
  Snapshot s;
  Scheduler sch;
  sch.reset(0);
  OK(sch.pick(p, s, 0) == View::Clock);  // nothing else has data
  s.current.title = "Race 1";
  s.lastResult.push_back(Row());
  sch.reset(0);
  OK(sch.pick(p, s, 0) == View::NowNext);
  OK(sch.pick(p, s, 9999) == View::NowNext);
  OK(sch.pick(p, s, 10000) == View::LastResult);
  OK(sch.pick(p, s, 20000) == View::Clock);
  OK(sch.pick(p, s, 30000) == View::NowNext);
  s.phase = Phase::Racing;
  OK(sch.pick(p, s, 31000) == View::Live);
  s.live.push_back(Row());
  p.followRace = false;
  OK(sch.pick(p, s, 32000) != View::Live);

  // A view chosen from the menu stays, race or not, data or not, until another choice.
  p.followRace = true;
  OK(sch.isAutomatic());
  sch.choose(View::Clock);
  OK(sch.isChosen(View::Clock) && !sch.isChosen(View::Live) && !sch.isAutomatic());
  OK(sch.pick(p, s, 33000) == View::Clock);
  OK(sch.pick(p, s, 3600000) == View::Clock);
  sch.reset(3600000);  // as when the settings are saved
  OK(sch.pick(p, s, 3600000) == View::Clock);
  sch.choose(View::LastResult);
  OK(sch.pick(p, Snapshot(), 3601000) == View::LastResult);
  sch.automatic(3602000);
  OK(sch.isAutomatic());
  OK(sch.pick(p, s, 3602000) == View::Live);
  s.phase = Phase::Waiting;
  OK(sch.pick(p, s, 3603000) == View::NowNext);
}

int main() {
  text();
  liveRacing();
  livePhases();
  rcResultsPages();
  damagedPages();
  rctcBoards();
  config();
  exampleSettings();
  scheduler();
  printf("%d checks, %d failed\n", checks, failures);
  return failures != 0;
}
