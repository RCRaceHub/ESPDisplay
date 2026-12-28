// Host tests for lib/core. Run with: make test
#include <ArduinoJson.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <new>

#include "config.h"
#include "club_list.h"
#include "driver_search.h"
#include "firmware_file.h"
#include "follower.h"
#include "race_light.h"
#include "race_log.h"
#include "picture.h"
#include "rcresults.h"
#include "rctc.h"
#include "saved_day.h"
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
  EQ(parseIsoTime("2026-12-21T20:40:00Z"), 1797885600);
  EQ(parseIsoTime("2026-12-21T20:40:00.123456Z"), 1797885600);
  EQ(parseIsoTime("2026-12-21T20:40:00+01:00"), 0);
  EQ(parseIsoTime(""), 0);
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

// As it arrives in pieces of this size.
static rcresults::MeetingPage meetingPage(const std::string& html, size_t piece = 7) {
  rcresults::MeetingPage page;
  for (size_t at = 0; at < html.size(); at += piece) page.add(html.data() + at, std::min(piece, html.size() - at));
  return page;
}

static void rcResultsPages() {
  long id = -1;
  OK(rcresults::findMeeting(fixture("venue.html"), 29, 11, 2026, id));
  EQ(id, 22171);
  OK(rcresults::findMeeting(fixture("venue.html"), 21, 12, 2026, id));
  EQ(id, 0);
  OK(!rcresults::findMeeting("<html>down for maintenance</html>", 1, 1, 2026, id));

  OK(meetingPage("<html></html>").finished.empty());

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

static std::vector<Table> listing(const std::string& html) {
  std::vector<Table> t;
  rcresults::parseListing(html, t);
  return t;
}

static void listings() {
  using namespace rcresults;
  for (size_t piece : {1, 7, 1000000}) {
    const MeetingPage page = meetingPage(fixture("meeting.html"), piece);
    EQ(page.heats, 128541);
    EQ(page.finals, 128620);
    EQ(page.order, 128618);  // the newest of four
    EQ(page.practice, 0);
    EQ(page.finished.size(), 18u);
    EQ(page.finished.front(), 465090);
    EQ(page.finished.back(), 465402);
  }
  // Out of order, twice, with other tags and links about, and one that never ends.
  const MeetingPage odd = meetingPage("a < b <abbr>x</abbr><<a\n class=\"x\" href=\"RaceResult?raceId=9\">9</a><a href=\"RaceResult?raceId=7\">7</a>"
                                      "<a href=\"RaceResult?raceId=9\"><b>9</b></a><a name=\"top\"></a><a href=\"RaceResult?raceId=8\">8"
                                      "<a href=\"Listing?listingId=5\"> <b>Practice</b> List </a><a href=\"RaceResult?raceId=1\">" + std::string(3000, 'x') +
                                      "<a href=\"Listing?listingId=6\">Heat List</a>");
  OK(odd.finished == std::vector<long>({7, 8, 9}));
  EQ(odd.practice, 5);
  EQ(odd.heats, 6);

  auto heats = listing(fixture("heat-list.html"));
  EQ(heats.size(), 3u);
  EQ(heats[1].race, 2);
  EQ(heats[1].name, "MicroB");
  EQ(heats[0].rows.size(), 8u);
  EQ(heats[0].rows[0].car, "1");
  EQ(heats[0].rows[0].name, "Alex Example");
  EQ(heats[0].rows[7].name, "BumpUp C2");
  EQ(listing(fixture("final-list.html"))[2].name, "MicroB B Final");

  auto rounds = listing(fixture("qualifying-rounds.html"));
  EQ(rounds.size(), 1u);
  const Row& third = rounds[0].rows[2];
  EQ(third.pos, 3);
  EQ(third.points, 4);
  EQ(third.laps, 26);
  EQ(third.totalMs, 309420);

  auto best = listing(fixture("qualifying-ftq.html"));  // two columns called Best; two classes with no runs
  EQ(best.size(), 4u);
  EQ(best[0].name, "GT12");
  EQ(best[0].rows[0].laps, 40);
  EQ(best[0].rows[0].totalMs, 302910);
  EQ(best[0].rows[0].bestMs, 7320);
  EQ(best[0].rows[0].points, -1);

  std::string twice = "<h3>Race 1 - A</h3><table><thead><tr><th >Car</th><th >Name</th></tr></thead><tbody>"
                      "<tr><td>1</td><td>Bo</td></tr><tr><td>1</td><td>Bo</td></tr><tr><td>2</td><td>Bo</td></tr></tbody></table>";
  EQ(listing(twice)[0].rows.size(), 2u);
  std::vector<Table> kept = heats;
  OK(!parseListing("<html>new design</html>", kept));
  OK(!parseListing(fixture("live-racing.html"), kept));
  const std::string whole = fixture("heat-list.html");
  for (size_t n = 0; n < whole.size(); n += 97) parseListing(whole.substr(0, n), kept);
}

// What the display keeps of a page must read the same, whatever sizes it arrives in.
static void packedPages() {
  for (size_t piece : {1, 7, 1000}) {
    Packed p;
    const std::string page = fixture("qualifying-rounds.html");
    for (size_t at = 0; at < page.size(); at += piece) p.add(page.data() + at, std::min(piece, page.size() - at));
    OK(p.text.size() < page.size() * 6 / 10);
    auto a = listing(p.text), b = listing(page);
    EQ(a.size(), 1u);
    EQ(a[0].rows.size(), b[0].rows.size());
    EQ(a[0].rows[2].totalMs, 309420);
  }
  for (const char* name : {"live-racing.html", "live-countdown.html", "live-red.html"}) {
    Packed p;
    const std::string page = fixture(name);
    p.add(page.data(), page.size());
    Snapshot a, b;
    OK(rcresults::parseLive(p.text, 0, a) && rcresults::parseLive(page, 0, b));
    OK(a.phase == b.phase && a.clock.ms == b.clock.ms && a.live.size() == b.live.size());
    EQ(a.current.className, b.current.className);
  }
  Packed json;
  const std::string text = "{\"name\":\"A class of  two\"}";
  json.add(text.data(), text.size());
  EQ(json.text, "{\"name\":\"A class of two\"}");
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

static void rctcLists() {
  Snapshot s;
  OK(rctc::parseLiveQualifying(fixture("live-qualifying.json"), s));
  EQ(s.qualifying->size(), 1u);
  EQ((*s.qualifying)[0].name, "Stock Buggy");
  const Row& second = (*s.qualifying)[0].rows[1];
  EQ(second.pos, 2);
  EQ(second.points, 3);
  EQ(second.laps, 17);
  EQ(second.bestMs, 18030);
  // The same board shows practice and finals, which aren't the qualifying order.
  std::string final = fixture("live-qualifying.json");
  final.replace(final.find("QUALIFIER"), 9, "FINAL");
  OK(!rctc::parseLiveQualifying(final, s));
  std::string between = fixture("live-qualifying.json");
  between.replace(between.find("LIVE"), 4, "FINISHED");
  OK(!rctc::parseLiveQualifying(between, s));  // only the class that ran last, not the one up next
  OK(!rctc::parseLiveQualifying("{\"phase\":\"LIVE\",\"roundType\":\"QUALIFIER\",\"rows\":[]}", s));
  OK(!rctc::parseLiveQualifying("<html>", s));
  EQ((*s.qualifying)[0].rows.size(), 9u);  // kept

  OK(rctc::parseQualifying(fixture("qualifying.json"), s));
  EQ(s.qualifying->size(), 3u);  // the second class has an order for each heat
  EQ((*s.qualifying)[0].name, "Stock Buggy");
  EQ((*s.qualifying)[0].rows[0].points, -1);
  EQ((*s.qualifying)[1].name, "Truck, heat 1");
  EQ((*s.qualifying)[2].rows[0].name, "Eli Placeholder");
  OK(!rctc::parseQualifying("{\"tables\":[]}", s));

  bool open = true;
  OK(rctc::parseTicker(fixture("ticker.json"), s, open));
  EQ(s.drivers.size(), 9u);
  EQ(s.drivers[0].name, "Zoe Example");
  EQ(s.drivers[8].pos, 9);
  OK(!rctc::parseTicker("{}", s, open));
}

static void backups() {
  Config c = defaultConfig(), other = defaultConfig(), back;
  c.networks = {{"Track", "secret"}, {"Phone", "hotspot"}};
  c.display.pin = "2468";
  c.display.hostName = "daves-stand";
  c.display.racer = "Alex Example";
  c.active = 1;
  // On another display, or this one after it was wiped: everything.
  OK(configFromBackup(configToJson(c, true), other, "", back));
  EQ(configToJson(back, true), configToJson(c, true));
  // The file's networks come first, and its passwords win. The display's own others stay.
  other.networks = {{"Home", "house"}, {"Phone", "old"}};
  OK(configFromBackup(configToJson(c, true), other, "", back));
  OK(back.networks.size() == 3 && back.networks[0].ssid == "Track" && back.networks[2].ssid == "Home");
  EQ(back.networks[1].password, "hotspot");
  // An old password doesn't cut off the display from the network it's on.
  OK(configFromBackup(configToJson(c, true), other, "Phone", back));
  OK(back.networks.size() == 3 && back.networks[0].ssid == "Phone" && back.networks[0].password == "old");
  // The settings page's download has no passwords, so it brings no network that can't be joined, and no PIN.
  other.display.pin = "1357";
  OK(configFromBackup(configToJson(c, false), other, "", back));
  OK(back.networks.size() == 2 && back.networks[1].ssid == "Phone" && back.networks[1].password == "old");
  EQ(back.display.pin, "1357");
  // One with no password on purpose is kept.
  OK(configFromBackup("{\"networks\":[{\"ssid\":\"Open\",\"password\":\"\"}],\"profiles\":[{}]}", Config(), "", back));
  OK(back.networks.size() == 1);
  // The same one twice, once without its password.
  OK(configFromBackup("{\"networks\":[{\"ssid\":\"A\"},{\"ssid\":\"A\",\"password\":\"x\"},{\"ssid\":\"A\",\"password\":\"y\"}],\"profiles\":[{}]}", Config(), "", back));
  OK(back.networks.size() == 1 && back.networks[0].password == "x");
  // A copy without a PIN takes it away.
  Config open = c;
  open.display.pin.clear();
  OK(configFromBackup(configToJson(open, true), c, "", back) && back.display.pin.empty());
  back = c;
  std::string many = "{\"profiles\":[{}";
  for (int i = 0; i < 20; i++) many += ",{}";
  OK(!configFromBackup(many + "]}", other, "", back));
  for (const char* bad : {"", "nonsense", "{}", "[]", "{\"profiles\":[]}", "{\"profiles\":{\"name\":\"Club\"}}", "{\"profiles\":[null]}", "{\"profiles\":[1]}",
                          "{\"profiles\":[{\"name\":\"cut o"})
    OK(!configFromBackup(bad, other, "", back));
  EQ(configToJson(back, true), configToJson(c, true));
}

static void config() {
  Config c = defaultConfig();
  c.networks = {{"track", "secret"}};
  c.display.invertColours = true;
  c.display.transponders = "1234567, 7654321";
  c.display.brightness = 30;
  c.display.led = 0;
  c.display.twelveHour = true;
  std::string shown = configToJson(c, false);
  EQ(shown.find("secret"), std::string::npos);
  Config back;
  OK(configFromJson(shown, c, back));  // saving the settings page keeps passwords it never saw
  EQ(back.networks[0].password, "secret");
  EQ(back.profile().venueId, 1057);
  OK(back.display.invertColours && !back.display.upsideDown);
  EQ(back.display.transponders, "1234567, 7654321");
  OK(configFromJson("{\"display\":{\"transponders\":1234567},\"profiles\":[{}]}", Config(), back) && back.display.transponders == "1234567");
  OK(configFromJson("{\"display\":{\"transponders\":null},\"profiles\":[{}]}", Config(), back) && back.display.transponders.empty());
  OK(configFromJson(configToJson(c, true), Config(), back));
  OK(back.display.twelveHour && !back.display.analogueClock);
  EQ(back.display.brightness, 30);
  EQ(back.display.led, 0);
  OK(configFromJson("{\"profiles\":[{}]}", Config(), back) && back.display.led == 50);  // a file from before it
  OK(configFromJson("{\"display\":{\"led\":101},\"profiles\":[{}]}", Config(), back) && back.display.led == 100);
  OK(configFromJson(configToJson(c, true), Config(), back));
  OK(back.profile().views == c.profile().views);
  OK(configFromJson(configToJson(c, true), Config(), back));
  EQ(back.networks[0].password, "secret");
  // The PIN is kept like a password, and only a new one that can be typed replaces it.
  OK(configToJson(c, false).find("pin") == std::string::npos);
  c.display.pin = "2468";
  shown = configToJson(c, false);
  OK(shown.find("2468") == std::string::npos && shown.find("\"pinSet\":true") != std::string::npos);
  auto pinFrom = [&](const std::string& display) {
    OK(configFromJson("{\"display\":{" + display + "},\"profiles\":[{}]}", c, back));
    return back.display.pin;
  };
  EQ(pinFrom(""), "2468");
  for (const char* bad : {"\"123\"", "\"123456789\"", "\"12a4\"", "1357", "null"}) EQ(pinFrom("\"pin\":" + std::string(bad)), "2468");
  EQ(pinFrom("\"pin\":\"13579\""), "13579");
  EQ(pinFrom("\"pin\":\"\""), "");
  OK(configFromJson(configToJson(c, true), Config(), back) && back.display.pin == "2468");
  c.display.pin.clear();
  auto hostFrom = [&](const std::string& name) {
    OK(configFromJson("{\"display\":{\"hostName\":\"" + name + "\"},\"profiles\":[{}]}", Config(), back));
    return back.display.hostName;
  };
  EQ(hostFrom("Dave's  Stand 2!"), "dave-s-stand-2");
  EQ(hostFrom("-"), "rc-display");
  EQ(hostFrom("abcdefghijklmnopqrstuvw-xyz"), "abcdefghijklmnopqrstuvw");
  OK(configFromJson("{\"display\":{\"timeZone\":\"Mars\"},\"profiles\":[{}]}", c, back) && back.display.timeZone == "Europe/London");
  c.display.twelveHour = false;
  c.display.analogueClock = true;
  OK(configFromJson(configToJson(c, false), c, back));
  OK(back.display.analogueClock && !back.display.twelveHour);
  OK(configFromJson("{\"active\":9,\"profiles\":[{\"rctcUrl\":\" 10.0.0.2:8080/ \",\"views\":[\"nope\"],\"dwellSec\":0}]}", c, back));
  EQ(back.active, 0u);
  EQ(back.profile().rctcUrl, "http://10.0.0.2:8080");
  EQ(back.profile().dwellSec, 3);
  EQ(back.profile().views.size(), 1u);
  auto siteFrom = [&](const std::string& url) {
    OK(configFromJson("{\"profiles\":[{\"venueId\":7,\"siteUrl\":\"" + url + "\"}]}", Config(), back));
    EQ(back.profile().venueId, 7);
    return back.profile().siteUrl;
  };
  EQ(siteFrom(" 10.0.0.2:8000/ "), "http://10.0.0.2:8000");
  EQ(siteFrom("https://my-laptop.local/day"), "https://my-laptop.local/day");
  EQ(siteFrom("HTTP://10.0.0.2:8000"), "http://10.0.0.2:8000");
  EQ(siteFrom("my-laptop:8000"), "http://my-laptop:8000");
  EQ(siteFrom("localhost"), "http://localhost");
  // A street that a browser filled in, also as it was saved. The real site is used.
  for (const char* bad : {"12 Example Street", "http://12 Example Street", "ftp://10.0.0.2", "http://", "http://a:b", "http://a:", "http://a.b/b c", "Exampletown", "12"})
    EQ(siteFrom(bad), "");
  OK(configFromBackup("{\"profiles\":[{\"venueId\":7,\"siteUrl\":\"12 Example Street\"}]}", Config(), "", back));
  OK(back.profile().siteUrl.empty() && back.profile().venueId == 7);
  OK(configFromJson("{}", c, back));
  EQ(back.profiles.size(), 2u);
  OK(!configFromJson("nonsense", c, back));

  // Saved before the settings had a version: the profile in use gives the brightness.
  OK(configFromJson("{\"active\":1,\"invertColours\":true,\"upsideDown\":true,\"networks\":[{\"ssid\":\"track\",\"password\":\"old\"}],"
                    "\"profiles\":[{\"name\":\"A\",\"brightness\":20},{\"name\":\"B\",\"brightness\":45,\"venueId\":7}]}",
                    Config(), back));
  EQ(back.display.brightness, 45);
  OK(back.display.invertColours && back.display.upsideDown);
  OK(!back.display.twelveHour && !back.display.analogueClock);
  EQ(back.profile().venueId, 7);
  EQ(back.networks[0].password, "old");
  // The new place wins, and is kept in range.
  OK(configFromJson("{\"display\":{\"brightness\":0,\"upsideDown\":false},\"upsideDown\":true,\"profiles\":[{\"brightness\":45}]}",
                    c, back));
  EQ(back.display.brightness, 5);
  OK(!back.display.upsideDown);

  // More than the display has memory for.
  c = Config();
  c.active = 5;
  c.profiles.resize(kMostSaved);
  for (size_t i = 0; i < kMostSaved; i++) c.networks.push_back({"n" + std::to_string(i), "x"});
  bool leftOut = true;
  OK(configFromJson(configToJson(c, true), Config(), back, &leftOut) && !leftOut);
  EQ(back.profiles.size(), kMostSaved);
  c.profiles.resize(300);
  OK(configFromJson(configToJson(c, true), Config(), back, &leftOut) && leftOut);
  EQ(back.profiles.size(), kMostSaved);
  c.profiles.resize(1);
  c.active = 0;
  c.networks.push_back({"last", "x"});
  OK(configFromJson(configToJson(c, true), Config(), back, &leftOut) && leftOut);
  EQ(back.networks.size(), kMostSaved);
  OK(configFromJson("{\"profiles\":[{\"views\":[\"live\",\"clock\",\"live\"]}]}", Config(), back));
  EQ(back.profile().views.size(), 2u);
  // Those on a card are added to the display's own, which can come to more. The one it is on stays.
  c.networks.pop_back();
  Config full = c, merged;
  for (WifiNetwork& n : full.networks) n.ssid = "own " + n.ssid;
  OK(configFromBackup(configToJson(c, true), full, "own n19", merged));
  EQ(merged.networks.size(), kMostSaved);
  EQ(merged.networks[0].ssid, "own n19");

  Profile a = defaultConfig().profiles[0], b = a;
  b.name = "Other";
  b.dwellSec = 60;
  OK(sameSource(a, b));
  b.venueId++;
  OK(!sameSource(a, b));
}

static void firmwareFile() {
  const size_t room = 1966080;
  std::string head(kFirmwareHead, '\0');
  head[0] = (char)0xE9;
  auto put = [&](size_t at, const std::string& s) { head.replace(kFirmwareMarkAt + at, s.size(), s); };
  EQ(checkFirmware(head, 1700000, "cyd", room).problem, "That file isn't an update for this display");  // another project's
  put(0, FIRMWARE_MAGIC);
  put(16, "cyd");
  put(32, "2026-12-23 14:37 945fdb8");
  auto check = [&](size_t size = 1700000, const char* board = "cyd") { return checkFirmware(head, size, board, room); };
  EQ(check().problem, "");
  EQ(check().version, "2026-12-23 14:37 945fdb8");
  EQ(check(room).problem, "");
  EQ(check(room + 1).problem, "That update is too big for this display");
  EQ(check(1700000, "cy").problem, "That update is for another screen");
  EQ(check(1700000, "cyd2").problem, "That update is for another screen");
  put(32, std::string(32, 'v'));  // no end to it
  EQ(check().version, std::string(32, 'v'));
  const std::string good = head;
  head[0] = (char)0xFF;  // the file for a first install over USB
  OK(!check().problem.empty());
  for (size_t n : {(size_t)0, (size_t)1, kFirmwareHead - 1}) {
    head = good.substr(0, n);
    OK(!check(n).problem.empty());
  }
  head = "<!DOCTYPE html>" + std::string(1000, ' ');  // the page instead of the file
  OK(!check().problem.empty());
}

// Noon UTC in winter and summer, and either side of the clocks changing at 01:00 UTC.
static void timeZones() {
  auto at = [](const char* id, time_t utc) {
    setenv("TZ", timeZone(id).rules, 1);
    tzset();
    tm t = {};
    localtime_r(&utc, &t);
    char s[8];
    strftime(s, sizeof s, "%H:%M", &t);
    return std::string(s);
  };
  const time_t winter = 1798027200, summer = 1784116800, spring = 1774746000, autumn = 1792890000;
  const char* zones[] = {"Europe/London", "Europe/Berlin", "Europe/Helsinki"};
  EQ(kTimeZones.size(), 3u);
  for (int i = 0; i < 3; i++) {
    auto hour = [&](int h) { return (h + i < 10 ? "0" : "") + std::to_string(h + i); };
    EQ(at(zones[i], winter), hour(12) + ":00");
    EQ(at(zones[i], summer), hour(13) + ":00");
    EQ(at(zones[i], spring - 60), hour(0) + ":59");
    EQ(at(zones[i], spring), hour(2) + ":00");
    EQ(at(zones[i], autumn - 60), hour(1) + ":59");
    EQ(at(zones[i], autumn), hour(1) + ":00");
  }
  unsetenv("TZ");
  tzset();
}

// The example in the docs has every setting, in the order the display writes them.
static void exampleSettings() {
  std::ifstream f("docs/manual/example-settings.json");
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
  s.lastResult = {Row()};
  sch.reset(0);
  OK(sch.pick(p, s, 0) == View::NowNext);
  OK(sch.pick(p, s, 9999) == View::NowNext);
  OK(sch.pick(p, s, 10000) == View::LastResult);
  OK(sch.pick(p, s, 20000) == View::Clock);
  OK(sch.pick(p, s, 30000) == View::NowNext);
  s.phase = Phase::Racing;
  OK(sch.pick(p, s, 31000) == View::Live);
  s.live = {Row()};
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

static void breaks() {
  constexpr uint32_t kMin = 60000;
  Profile p;
  bool racer = true;
  Snapshot quiet;
  quiet.event = "Club round 3";
  quiet.phase = Phase::Waiting;
  // Whether the logo is up after `minutes` of this.
  auto after = [&](const Snapshot& s, uint32_t minutes) {
    Scheduler sch;
    sch.reset(0);
    bool on = false;
    for (uint32_t t = 0; t <= minutes * kMin; t += 1000) on = sch.inBreak(p, s, racer, t);
    return on;
  };
  OK(!after(quiet, 4));
  OK(after(quiet, 5));
  Snapshot s = quiet;
  s.phase = Phase::None;  // RCTC, with no race to come
  OK(after(s, 5));
  for (Phase on : {Phase::Grid, Phase::Racing, Phase::Stopped}) {
    s.phase = on;
    OK(!after(s, 10));
  }
  s = quiet;
  s.connected = false;
  OK(!after(s, 10));
  s = quiet;
  s.phase = Phase::None;
  s.event.clear();  // no meeting today
  OK(!after(s, 0));
  OK(after(s, 1));
  s.connected = false;  // or none reached since the start
  OK(after(s, 1));
  Snapshot kept = s;  // races from before a restart, or practice, are something to show
  kept.coming = std::make_shared<const std::vector<ComingRace>>(1);
  OK(!after(kept, 10));
  kept = s;
  kept.practice = std::make_shared<Practice>();
  OK(!after(kept, 10));
  kept.connected = true;  // it has ended
  OK(!after(kept, 4));
  OK(after(kept, 5));
  kept = s;
  kept.next.title = "Race 1";  // a meeting that has no name
  OK(!after(kept, 10));
  kept = s;
  kept.phase = Phase::Racing;
  OK(!after(kept, 10));

  // A long countdown is a break until 5 minutes before the start.
  s = quiet;
  s.clock.known = true;
  s.clock.ms = 20 * kMin;
  s.clock.direction = -1;
  OK(!after(s, 1));
  OK(after(s, 2));
  OK(after(s, 14));
  OK(!after(s, 15));
  OK(!after(s, 25));  // nothing new was read, but it should have started
  s.clock.ms = 0;
  s.clock.direction = 0;  // nothing is timed
  OK(!after(s, 4));
  OK(after(s, 5));

  // Not while the racer is next.
  auto coming = [&](bool mineFirst, bool maybe) {
    ComingRace mine, other;
    mine.driversKnown = other.driversKnown = true;
    mine.mine = !maybe;
    mine.maybe = maybe;
    s = quiet;
    s.coming = std::make_shared<const std::vector<ComingRace>>(mineFirst ? std::vector<ComingRace>{mine, other} : std::vector<ComingRace>{other, mine});
    return after(s, 10);
  };
  OK(!coming(true, false));
  OK(!coming(true, true));
  OK(coming(false, false));
  s.coming = std::make_shared<const std::vector<ComingRace>>();
  OK(after(s, 5));
  // It may be theirs, unless nobody is named or the races were saved before a restart.
  ComingRace unknown, open;
  open.driversKnown = open.open = true;
  for (const ComingRace& next : {unknown, open}) {
    s = quiet;
    s.coming = std::make_shared<const std::vector<ComingRace>>(1, next);
    OK(!after(s, 10));
    racer = false;
    OK(after(s, 5));
    racer = true;
    s.savedAt.tm_mday = 21;
    OK(after(s, 5));
  }

  // Every race starts the wait again, and so does a tap. A chosen view stays.
  Scheduler sch;
  sch.reset(0);
  sch.inBreak(p, quiet, racer, 0);
  OK(sch.inBreak(p, quiet, racer, 5 * kMin));
  s = quiet;
  s.phase = Phase::Racing;
  OK(!sch.inBreak(p, s, racer, 6 * kMin));
  OK(!sch.inBreak(p, quiet, racer, 7 * kMin));
  OK(sch.inBreak(p, quiet, racer, 12 * kMin));
  sch.reset(13 * kMin);
  OK(!sch.inBreak(p, quiet, racer, 13 * kMin));
  OK(!sch.inBreak(p, quiet, racer, 17 * kMin));
  OK(sch.inBreak(p, quiet, racer, 18 * kMin));
  sch.choose(View::Clock);
  OK(!sch.inBreak(p, quiet, racer, 40 * kMin));
  sch.automatic(40 * kMin);
  OK(!sch.inBreak(p, quiet, racer, 40 * kMin));
  OK(sch.inBreak(p, quiet, racer, 45 * kMin));
  // The meeting ends at midnight, and the next one that comes up is shown first.
  Snapshot none;
  OK(sch.inBreak(p, none, racer, 46 * kMin));
  OK(sch.inBreak(p, none, racer, 47 * kMin));
  OK(!sch.inBreak(p, quiet, racer, 48 * kMin));
  OK(!sch.inBreak(p, quiet, racer, 52 * kMin));
  OK(sch.inBreak(p, quiet, racer, 53 * kMin));
  sch.reset(54 * kMin);
  OK(!sch.inBreak(p, none, racer, 54 * kMin));
  OK(sch.inBreak(p, none, racer, 55 * kMin));
  p.logoInBreaks = false;
  OK(!sch.inBreak(p, quiet, racer, 60 * kMin));
  OK(!sch.inBreak(p, none, racer, 70 * kMin));

  // On for settings saved before there was a choice.
  Config c;
  OK(configFromJson("{\"profiles\":[{}]}", Config(), c) && c.profile().logoInBreaks);
  c.profiles[0].logoInBreaks = false;
  OK(configFromJson(configToJson(c, false), Config(), c) && !c.profile().logoInBreaks);
}

static void weatherScale() {
  auto scale = [](float min, float max, int lines) {
    Scale s = temperatureScale(min, max, lines);
    return std::to_string(s.low) + " to " + std::to_string(s.high) + " by " + std::to_string(s.step);
  };
  EQ(scale(14.2f, 18.3f, 4), "14 to 20 by 2");
  EQ(scale(14.2f, 17.9f, 4), "14 to 18 by 1");
  EQ(scale(20.4f, 20.6f, 4), "19 to 23 by 1");  // steady
  EQ(scale(20, 20, 4), "18 to 22 by 1");
  EQ(scale(20.4f, 20.6f, 2), "18 to 22 by 2");  // less room, with a message along the bottom
  EQ(scale(-1.5f, 0.5f, 4), "-2 to 2 by 1");
  EQ(scale(8, 31, 4), "0 to 40 by 10");
  for (int lines = 2; lines <= 12; lines++)
    for (float min = -40; min <= 85; min += 0.7f)
      for (float max = min; max <= 85; max += 0.9f) {
        Scale s = temperatureScale(min, max, lines);
        if (s.low > min || s.high < max || s.high - s.low < 4 || s.high - s.low > lines * s.step || (s.high - s.low) % s.step)
          EQ(scale(min, max, lines), "in range");
      }
}

static void weatherLog() {
  WeatherLog log;
  OK(!log.latest(0));
  uint32_t now = 0xFFFFFFFFu - 3600000;  // the clock wraps round an hour in
  for (int i = 0; i <= 4 * 360; i++, now += 10000) log.add({(float)i, 50, 1000}, now);
  now -= 10000;
  auto w = log.latest(now);
  EQ(w->now.celsius, 1440.f);
  EQ(w->temperatures.back().celsius, 1440.f);
  EQ(w->temperatures.size(), 37u);  // three hours, five minutes apart
  EQ(now - w->temperatures.front().at, WeatherLog::kHistoryMs);

  OK(log.latest(now + 30000));  // a reading or two may fail
  OK(!log.latest(now + 31000));
  OK(!log.latest(now));  // not again when the clock comes back round to it
  log.add({7, 50, 1000}, now + 3600000);  // plugged back in
  w = log.latest(now + 3600000);
  EQ(w->now.celsius, 7.f);
  EQ(w->temperatures.size(), 26u);  // the two hours before it was unplugged, and now

  // Automatic skips the screen without a sensor.
  Profile p;
  p.views = {View::Weather, View::Clock};
  Snapshot s;
  Scheduler sch;
  sch.reset(0);
  OK(sch.pick(p, s, 0) == View::Clock);
  s.weather = w;
  sch.reset(0);
  OK(sch.pick(p, s, 0) == View::Weather);
}

// Takes a screen away from a source while it is in scope.
struct Without {
  std::vector<View>& views;
  const std::vector<View> before;
  Without(Source s, View v) : views(viewsFrom(s)), before(views) {
    views.erase(std::remove(views.begin(), views.end(), v), views.end());
  }
  ~Without() { views = before; }
};

static void screensPerSource() {
  using Views = std::vector<View>;
  for (Source s : {Source::RcResults, Source::Rctc})
    for (View v : {View::Clock, View::NowNext, View::Live, View::LastResult, View::Qualifying, View::NextDrivers, View::MyRaces, View::Weather, View::Picture}) OK(canShow(s, v));
  OK(canShow(Source::Rctc, View::Practice) && !canShow(Source::RcResults, View::Practice));

  Config c = defaultConfig();
  c.profiles[0].views = c.profiles[1].views = {View::LastResult, View::NowNext, View::Clock};
  c.profiles[0].followRace = c.profiles[1].followRace = true;
  const Profile &club = c.profiles[0], &rctc = c.profiles[1];
  Snapshot s;
  s.current.title = "Race 1";
  s.live = {Row()};
  s.lastResult = {Row()};
  Scheduler sch;
  {
    Without gone(Source::RcResults, View::LastResult);
    OK(club.shownViews() == (Views{View::NowNext, View::Clock}));
    OK(rctc.shownViews() == rctc.views);
    Config back;
    OK(configFromJson(configToJson(c, false), Config(), back));
    OK(back.profiles[0].views == club.views);  // the setting is kept

    sch.reset(0);
    OK(sch.pick(club, s, 0) == View::NowNext);
    OK(sch.pick(club, s, 10000) == View::Clock);
    OK(sch.pick(club, s, 20000) == View::NowNext);
    sch.choose(View::LastResult);  // with the RCTC profile, then the profile is changed
    OK(sch.pick(rctc, s, 21000) == View::LastResult);
    OK(sch.pick(club, s, 22000) == View::NowNext);
    OK(sch.isAutomatic());

    Profile only = club;
    only.views = {View::LastResult};
    OK(sch.pick(only, s, 23000) == View::Clock);
  }
  Without gone(Source::RcResults, View::Live);
  s.phase = Phase::Racing;
  OK(sch.pick(club, s, 24000) != View::Live);
  OK(sch.pick(rctc, s, 25000) == View::Live);
}

// A pretend site: `pages` by the end of the URL, and a clock the test moves.
struct FakeSite {
  std::map<std::string, std::string> pages;
  std::vector<std::string> asked;
  std::vector<std::string> held;  // of those, the ones read as a whole and not in pieces
  std::string cutOff;             // the end of a URL that gives only half its page
  uint32_t now = 1000;
  tm today{};
  bool timeKnown = true;
  Outside outside{[this](const std::string& url, std::string& body, const char*) {
                    asked.push_back(url);
                    held.push_back(url);
                    for (auto& p : pages)
                      if (url.size() >= p.first.size() &&
                          url.compare(url.size() - p.first.size(), p.first.size(), p.first) == 0) {
                        body = p.second;
                        return true;
                      }
                    return false;
                  },
                  [this] { return now; },
                  [this](tm& t) {
                    t = today;
                    return timeKnown;
                  },
                  // In small pieces, as they arrive over a network.
                  [this](const std::string& url, const std::function<void(const char*, size_t)>& use) {
                    std::string body;
                    bool ok = outside.get(url, body, nullptr);
                    held.pop_back();
                    if (!cutOff.empty() && url.find(cutOff) != std::string::npos) {
                      body.resize(body.size() / 2);
                      ok = false;
                    }
                    for (size_t at = 0; at < body.size(); at += 7) use(body.data() + at, std::min<size_t>(7, body.size() - at));
                    return ok;
                  }};
  FakeSite() { setDay(13, 11, 346); }  // the newest meeting in venue.html
  void setDay(int day, int month, int yday) {
    today.tm_mday = day;
    today.tm_mon = month;
    today.tm_year = 126;
    today.tm_yday = yday;
  }
  int count(const std::string& part) const {
    int n = 0;
    for (auto& a : asked) n += a.find(part) != std::string::npos;
    return n;
  }
};

static Profile clubProfile() {
  Profile p;
  p.venueId = 1057;
  return p;
}

static std::string changed(std::string page, const std::string& from, const std::string& to) {
  size_t at = page.find(from);
  OK(at != std::string::npos);
  return at == std::string::npos ? page : page.replace(at, from.size(), to);
}

// The site has had the headings of a result in another size.
static void raceHeadingSizes() {
  std::string page = fixture("race.html");
  Snapshot s;
  OK(rcresults::parseRace(page, s));
  const RaceLabel now = s.lastRace;
  EQ(now.title, "Race 3");
  EQ(now.className, "MicroB - B Final");
  EQ(now.round, "Finals - Round 2");
  for (const char* text : {"Finals - Round 2", "Race 3 - MicroB - B Final"})
    page = changed(page, "<h4>" + std::string(text) + "</h4>", "<h3 class=\"x\">" + std::string(text) + "</h3>");
  s = Snapshot();
  OK(rcresults::parseRace(page, s));
  EQ(s.lastRace.title, now.title);
  EQ(s.lastRace.className, now.className);
  EQ(s.lastRace.round, now.round);
  EQ(s.lastResult.size(), 6u);
  OK(!rcresults::parseRace(changed(page, "\"x\">Race 3 - MicroB - B Final", ">Lap Charts"), s));
  OK(!rcresults::parseRace("<h4>Finals", s));
}

static void followRcResults() {
  FakeSite site;
  site.pages = {{"venueId=1057", fixture("venue.html")},
                {"LiveRace?meetingId=22334", fixture("live-racing.html")},
                {"MeetingSummary?meetingId=22334", fixture("meeting.html")},
                {"raceId=465402", fixture("race.html")}};
  Follower f(clubProfile(), site.outside);
  EQ(f.step(), 2000u);  // more often while cars are racing
  EQ(f.status, "");
  OK(f.data.phase == Phase::Racing);
  OK(f.data.connected);
  EQ(site.asked[0], "https://www.rc-results.com/Viewer/Main/VenueMeetings?venueId=1057");
  EQ(site.count("MeetingSummary"), 0);  // no results needed while racing

  // In a race, up to three failures keep quiet and keep the data; the fourth says so, and it recovers.
  auto live = site.pages["LiveRace?meetingId=22334"];
  site.pages.erase("LiveRace?meetingId=22334");
  for (int i = 0; i < 3; i++) f.step();
  EQ(f.status, "");
  OK(f.data.connected);
  f.step();
  EQ(f.status, "RC-Results not reachable");
  OK(!f.data.connected);
  OK(!f.data.live.empty());
  site.pages["LiveRace?meetingId=22334"] = "<html>new design</html>";
  f.step();
  EQ(f.status, "Can't read the RC-Results page");
  site.pages["LiveRace?meetingId=22334"] = live;
  f.step();
  EQ(f.status, "");
  OK(f.data.connected);

  // The result is fetched as soon as the race ends, then looked for only now and then.
  site.pages["LiveRace?meetingId=22334"] = fixture("live-finished.html");
  f.step();
  EQ(f.data.lastResult.size(), 6u);
  f.step();
  EQ(site.count("MeetingSummary"), 1);
  site.now += 30000;
  f.step();
  EQ(site.count("MeetingSummary"), 2);
  EQ(site.count("raceId="), 1);  // the same race isn't fetched twice

  // With no race and no countdown it asks less often, but never so seldom that a race could start unseen for long.
  auto waits = [&](uint32_t later) {
    site.now += later;
    return f.step();
  };
  EQ(waits(5 * 60000), 5000u);
  EQ(waits(5 * 60000), 15000u);
  EQ(waits(49 * 60000), 15000u);
  EQ(waits(2 * 60000), 30000u);
  site.pages.erase("LiveRace?meetingId=22334");
  EQ(waits(30000), 5000u);  // to be sure soon whether it's gone
  site.pages["LiveRace?meetingId=22334"] = fixture("live-countdown.html");
  EQ(waits(5000), 5000u);
  site.pages["LiveRace?meetingId=22334"] = fixture("live-finished.html");
  EQ(waits(5000), 5000u);  // it starts counting again

  // A new day starts again: yesterday's data goes, and there is no meeting.
  site.setDay(14, 11, 347);
  f.step();
  EQ(f.status, "No meeting on RC-Results today");
  OK(f.data.connected);
  OK(f.data.lastResult.empty());
}

// How soon it asks again, for the live page and for the result of a race that has just ended.
static void rcResultsPace() {
  FakeSite site;
  std::string& live = site.pages["LiveRace?meetingId=22334"];
  site.pages["venueId=1057"] = fixture("venue.html");
  site.pages["MeetingSummary?meetingId=22334"] = fixture("meeting.html");
  site.pages["raceId=465402"] = site.pages["raceId=465500"] = fixture("race.html");
  Follower f(clubProfile(), site.outside);
  auto waits = [&](const char* page, uint32_t later) {
    live = page ? fixture(page) : "<html>back soon</html>";
    site.now += later;
    return f.step();
  };
  EQ(waits("live-finished.html", 0), 5000u);
  EQ(site.count("raceId="), 1);
  EQ(waits("live-countdown.html", 5000), 5000u);
  EQ(waits("live-orange.html", 5000), 2000u);
  EQ(waits("live-red.html", 2000), 2000u);
  EQ(waits(nullptr, 2000), 3000u);  // one that fails just before the start
  EQ(waits("live-racing.html", 2000), 2000u);
  EQ(waits(nullptr, 2000), 3000u);  // one that fails in a race
  EQ(waits("live-racing.html", 3000), 2000u);

  // It looks for the result every 10 seconds, also after finding one, which can be of the race before.
  const int before = site.count("MeetingSummary");
  waits("live-finished.html", 2000);
  EQ(site.count("MeetingSummary"), before + 1);
  waits("live-finished.html", 5000);
  EQ(site.count("MeetingSummary"), before + 1);
  site.pages["MeetingSummary?meetingId=22334"] = changed(fixture("meeting.html"), "raceId=465402", "raceId=465500");
  waits("live-finished.html", 5000);
  EQ(site.count("MeetingSummary"), before + 2);
  EQ(site.count("raceId="), 2);
  waits("live-finished.html", 10000);
  EQ(site.count("MeetingSummary"), before + 3);

  // After 3 minutes it is every 30 again.
  waits("live-finished.html", 180000);
  EQ(site.count("MeetingSummary"), before + 4);
  waits("live-finished.html", 10000);
  EQ(site.count("MeetingSummary"), before + 4);
  waits("live-finished.html", 20000);
  EQ(site.count("MeetingSummary"), before + 5);

  // Once cars are racing again it stops looking.
  waits("live-racing.html", 5000);
  waits("live-finished.html", 2000);
  EQ(site.count("MeetingSummary"), before + 6);
  waits("live-racing.html", 2000);
  waits("live-racing.html", 30000);
  EQ(site.count("MeetingSummary"), before + 6);

  // Between races the third failure says so.
  waits("live-finished.html", 2000);
  waits(nullptr, 5000);
  EQ(waits(nullptr, 5000), 5000u);
  OK(f.data.connected);
  waits(nullptr, 5000);
  OK(!f.data.connected);
}

static void followRcResultsLists() {
  FakeSite site;
  std::string& live = site.pages["LiveRace?meetingId=22334"];
  site.pages["venueId=1057"] = fixture("venue.html");
  site.pages["MeetingSummary?meetingId=22334"] = fixture("meeting.html");
  site.pages["raceId=465402"] = fixture("race.html");
  site.pages["listingId=128541"] = fixture("heat-list.html");
  site.pages["listingId=128620"] = fixture("final-list.html");
  site.pages["listingId=128618"] = fixture("qualifying-rounds.html");
  auto race = [&](const std::string& round, const std::string& number) {
    live = changed(changed(fixture("live-racing.html"), "Round 3 (of 4) - Finals", round), "Race 5 (of 6)", number);
  };
  race("Round 1 (of 2) - Qualifying", "Race 1 (of 3)");
  Follower f(clubProfile(), site.outside);
  f.step();
  EQ(site.count("istingId"), 0);  // nobody asked
  f.need.set((size_t)View::NextDrivers);
  f.step();
  EQ(site.count("MeetingSummary"), 1);  // even while racing, for the lists
  EQ(f.data.driversRace.title, "Race 2 of 3");
  EQ(f.data.driversRace.className, "MicroB");
  EQ(f.data.driversRace.round, "Qualifying, round 1");
  EQ(f.data.drivers.size(), 6u);
  OK(!f.data.qualifying);
  race("Round 1 (of 2) - Qualifying", "Race 3 (of 3)");  // on to the next round
  f.step();
  EQ(f.data.driversRace.title, "Race 1 of 3");
  EQ(f.data.driversRace.round, "Qualifying, round 2");
  EQ(site.count("istingId"), 1);  // the same list
  race("Round 2 (of 2) - Qualifying", "Race 3 (of 3)");  // on to the finals
  f.step();
  EQ(f.data.driversRace.className, "MicroB D Final");
  race("Round 1 (of 1) - Finals", "Race 3 (of 3)");  // the last race
  f.step();
  EQ(f.data.drivers.size(), 0u);
  OK(f.data.driversRace.empty());

  // Counting down with nobody on a lap: the live page has the drivers, in car order here.
  live = fixture("live-red.html");
  f.step();
  EQ(f.data.drivers.size(), 6u);
  EQ(f.data.drivers[0].car, "1");
  EQ(f.data.drivers[0].name, "Bo Sample");
  EQ(f.data.driversRace.title, "Race 2 of 5");
  // Counting down but still showing old laps: from the list, and this race rather than the one after.
  live = changed(fixture("live-countdown.html"), "Race 3 (of 6)", "Race 2 (of 6)");
  site.now += 10000;
  f.step();
  EQ(f.data.driversRace.title, "Race 2 of 3");

  // The order is read again for a new result, not otherwise until some minutes have gone.
  f.need.set((size_t)View::Qualifying);
  f.step();
  EQ(f.data.qualifying->size(), 1u);
  EQ(site.count("istingId=128618"), 1);
  site.now += 60000;
  f.step();
  EQ(site.count("istingId=128618"), 1);
  site.pages["MeetingSummary?meetingId=22334"] = changed(fixture("meeting.html"), "raceId=465402", "raceId=465500");
  site.now += 30000;
  f.step();
  EQ(site.count("istingId=128618"), 2);
  // A page that isn't the meeting's leaves the lists alone.
  const std::string meeting = site.pages["MeetingSummary?meetingId=22334"];
  site.pages["MeetingSummary?meetingId=22334"] = "<html>back soon</html>";
  site.now += 30000;
  f.step();
  EQ(f.data.driversRace.title, "Race 2 of 3");
  site.pages["MeetingSummary?meetingId=22334"] = meeting;
  // A list that can't be read, such as one too long, isn't asked for all the time.
  int before = site.count("istingId=128618");
  site.pages["listingId=128618"] = "<html>empty</html>";
  site.now += 300000;
  f.step();
  EQ(site.count("istingId=128618"), before + 1);
  for (int i = 0; i < 12; i++) {
    site.now += 5000;
    f.step();
  }
  EQ(site.count("istingId=128618"), before + 3);
  OK(f.data.qualifying != nullptr);  // the last good one

  site.setDay(14, 11, 347);
  f.step();
  OK(!f.data.qualifying && f.data.drivers.empty());
}

// Whether the logo comes up, with the races as each system tells of them.
static void breaksInAMeeting() {
  FakeSite site;
  auto logoAfter = [&](Follower& f, int minutes) {
    Scheduler sch;
    sch.reset(site.now);
    bool on = false;
    for (int i = 0; i <= minutes * 12; i++, site.now += 5000) {
      f.step();
      on = sch.inBreak(f.profile(), f.data, !f.racer.empty(), site.now);
    }
    return on;
  };
  std::string& live = site.pages["LiveRace?meetingId=22334"];
  site.pages["venueId=1057"] = fixture("venue.html");
  site.pages["MeetingSummary?meetingId=22334"] = fixture("meeting.html");
  site.pages["listingId=128541"] = fixture("heat-list.html");
  site.pages["listingId=128620"] = fixture("final-list.html");
  live = fixture("live-finished.html");  // the last race of the day
  Follower club(clubProfile(), site.outside);
  club.racer = "Gus Example";
  club.need.set((size_t)View::MyRaces);
  OK(!logoAfter(club, 4));
  OK(logoAfter(club, 5));
  live = fixture("live-racing.html");
  OK(!logoAfter(club, 10));
  site.setDay(14, 11, 347);  // no meeting
  OK(!logoAfter(club, 0));
  OK(logoAfter(club, 1));
  OK(club.status == "No meeting on RC-Results today" && club.data.noneToday);
  const std::string venue = site.pages["venueId=1057"];
  site.pages["venueId=1057"] = changed(venue, "13-Dec-2026", "14-Dec-2026");  // added later in the day
  OK(!logoAfter(club, 4));
  OK(!club.data.noneToday && !club.data.event.empty());
  site.pages.clear();
  Profile numbered = clubProfile();
  numbered.meetingId = 22334;
  Follower byNumber(numbered, site.outside);
  OK(logoAfter(byNumber, 1));
  OK(!byNumber.data.connected && !byNumber.status.empty());
  Follower lost(clubProfile(), site.outside);  // never reached
  OK(logoAfter(lost, 1));
  OK(!lost.data.connected && !lost.data.noneToday);

  site.pages = {{"/boards/now-next", "{\"eventId\":7,\"eventName\":\"Club day\",\"nextRace\":{\"raceId\":502,\"roundType\":\"FINAL\",\"finalLetter\":\"A\"}}"},
                {"/boards/ticker", fixture("ticker.json")}};
  Profile p;
  p.source = Source::Rctc;
  p.rctcUrl = "http://10.0.0.2:8080";
  auto rctcLogo = [&](const char* racer) {
    Follower f(p, site.outside);
    f.racer = racer;
    f.need.set((size_t)View::MyRaces);
    return logoAfter(f, 6);
  };
  OK(rctcLogo("Nobody Listed"));
  OK(!rctcLogo("Zoe Example"));
  site.pages["/boards/ticker"] = changed(fixture("ticker.json"), "\"marshalsPending\": false", "\"marshalsPending\": true");
  OK(!rctcLogo("Nobody Listed"));  // they can still move up into it
  site.pages.erase("/boards/ticker");
  OK(!rctcLogo("Nobody Listed"));
  OK(rctcLogo(""));
  site.pages = {{"/boards/now-next", "{\"eventId\":null,\"eventName\":null}"}};
  Follower idle(p, site.outside);
  OK(logoAfter(idle, 1));
  // An event that is closed with races still to run.
  site.pages = {{"/boards/now-next", "{\"eventId\":7,\"eventName\":\"Club day\"}"}, {"/public/events/7/races", fixture("event-races.json")}};
  Follower closed(p, site.outside);
  closed.need.set((size_t)View::MyRaces);
  closed.step();
  OK(!closed.data.coming->empty());
  site.pages["/boards/now-next"] = "{\"eventId\":null,\"eventName\":null}";
  OK(logoAfter(closed, 1));
  OK(closed.data.coming->empty());
}

static void followWithoutAMeeting() {
  FakeSite site;
  site.setDay(1, 0, 0);
  Follower f(clubProfile(), site.outside);
  f.step();
  EQ(f.status, "RC-Results not reachable");
  OK(!f.data.connected);
  site.pages["venueId=1057"] = fixture("venue.html");
  f.step();
  EQ(f.status, "No meeting on RC-Results today");
  site.now += 119000;
  f.step();
  EQ(site.count("venueId"), 2);
  site.now += 1000;
  f.step();
  EQ(site.count("venueId"), 3);  // every 2 minutes

  // The time missing for a moment doesn't leave its message up until the next look.
  site.timeKnown = false;
  f.step();
  EQ(f.status, "Waiting for the time");
  site.timeKnown = true;
  f.step();
  EQ(f.status, "No meeting on RC-Results today");
  EQ(site.count("venueId"), 4);  // only the one while the time was missing

  // Back after a WiFi drop, it looks at once.
  f.data.connected = false;
  f.step();
  OK(f.data.connected);
  EQ(site.count("venueId"), 5);
  f.step();
  EQ(site.count("venueId"), 5);

  FakeSite noTime;
  noTime.timeKnown = false;
  Follower g(clubProfile(), noTime.outside);
  g.step();
  g.step();
  EQ(g.status, "Waiting for the time");  // the time servers can take a few seconds
  g.step();
  EQ(g.status, "Can't reach the internet");  // neither they nor the site answer
  OK(!g.data.connected);
  noTime.pages["venueId=1057"] = fixture("venue.html");
  g.step();
  EQ(g.status, "Waiting for the time");
  OK(g.data.connected);
  Follower h(Profile(), noTime.outside);
  h.step();
  EQ(h.status, "Choose your club in the settings");
  EQ(noTime.asked.size(), 4u);
  // A phone gives the time, with the site still out of reach.
  noTime.pages.clear();
  noTime.timeKnown = true;
  g.step();
  EQ(g.status, "RC-Results not reachable");
}

static void followRctc() {
  FakeSite site;
  site.pages = {{"/boards/now-next", fixture("now-next.json")},
                {"/races/501/live-timing", fixture("live-timing.json")},
                {"/races/501/clock", fixture("clock.json")},
                {"/boards/results", fixture("results.json")}};
  Profile p;
  p.source = Source::Rctc;
  p.rctcUrl = "http://10.0.0.2:8080";
  Follower f(p, site.outside);
  EQ(f.step(), 1500u);
  EQ(f.status, "");
  EQ(f.data.live.size(), 3u);
  OK(f.data.clock.known);
  EQ(f.data.lastResult.size(), 2u);
  site.pages.clear();
  f.step();
  f.step();
  EQ(f.status, "");
  f.step();
  EQ(f.status, "RCTC not reachable at 10.0.0.2:8080");
  OK(!f.data.connected);
  EQ(f.data.live.size(), 3u);
}

static void followRctcLists() {
  FakeSite site;
  site.pages = {{"/boards/now-next", fixture("now-next.json")},
                {"/boards/live-qualifying", fixture("live-qualifying.json")},
                {"/boards/qualifying", fixture("qualifying.json")},
                {"/boards/ticker", fixture("ticker.json")}};
  Profile p;
  p.source = Source::Rctc;
  p.rctcUrl = "http://10.0.0.2:8080";
  Follower f(p, site.outside);
  f.step();
  EQ(site.count("qualifying") + site.count("ticker"), 0);  // nobody asked
  f.need.set();
  f.step();
  EQ(f.data.qualifying->size(), 1u);
  EQ(site.count("/boards/qualifying"), 0);
  EQ(f.data.drivers.size(), 9u);
  EQ(f.data.driversRace.title, "A Final");
  f.step();
  EQ(site.count("ticker"), 1);  // not each time

  site.pages.erase("/boards/live-qualifying");
  site.now += 10000;
  f.step();
  EQ(f.data.qualifying->size(), 3u);  // from the plain board
  // Another race is next: its drivers are read at once, and the old ones never show under its name.
  site.pages["/boards/now-next"] = changed(fixture("now-next.json"), "\"raceId\":502", "\"raceId\":503");
  site.pages.erase("/boards/ticker");
  f.step();
  EQ(site.count("ticker"), 2);
  OK(f.data.drivers.empty());
  site.pages["/boards/ticker"] = fixture("ticker.json");
  site.now += 5000;
  f.step();
  EQ(f.data.drivers.size(), 9u);

  // Another event: nothing of the last one stays, though it has no order yet.
  site.pages["/boards/qualifying"] = "{\"tables\":[]}";
  site.pages["/boards/now-next"] = changed(fixture("now-next.json"), "\"eventId\":7", "\"eventId\":8");
  f.step();
  OK(!f.data.qualifying && f.data.lastResult.empty());
}

static bool parsePractice(const std::string& json, std::shared_ptr<Practice>& out) {
  rctc::PracticeReader r;
  for (size_t at = 0; at < json.size(); at += 7) r.add(json.data() + at, std::min<size_t>(7, json.size() - at));
  return r.finish(out);
}

static void openPractice() {
  std::shared_ptr<Practice> p;
  const std::string page = fixture("practice.json");
  OK(parsePractice(page, p));
  OK(p->running);
  EQ(p->name, "Sunday practice");
  EQ(p->rows.size(), 8u);
  EQ(p->rows[0].name, "Casey Test");  // the fastest, not the one with the most laps
  EQ(p->rows[1].name, "Zoe Example");
  EQ(p->rows[1].averageMs, 14731);  // RCTC gives the sum
  EQ(p->rows[1].runs, 3);
  EQ(p->rows[6].averageMs, 0);
  EQ(p->rows[7].name, "Hal Fixture");  // no lap yet
  OK(!parsePractice("<html>", p) && !parsePractice("{}", p) && !parsePractice("{\"status\":\"RUNNING\"}", p) && p);
  OK(parsePractice("{\"status\":\"NONE\",\"sessionName\":null,\"bestLapN\":null,\"rows\":[]}", p) && !p);
  // In any order, and with what looks like the end of a car in a name.
  OK(parsePractice("{\"rows\":[{\"name\":\"Al \\\"}{\\\" Bo\",\"laps\":2,\"bestLapMs\":9000}, {\"name\":\"Cy\"}],\"status\":\"STOPPED\"}", p));
  EQ(p->rows.size(), 2u);
  EQ(p->rows[0].name, "Al \"}{\" Bo");
  EQ(p->rows[1].name, "Cy");
  OK(!parsePractice(page.substr(0, page.rfind("}")), p) && !parsePractice(page.substr(0, 700), p));
}

static std::string practiceRow(const char* name, int laps, long last, long best = 14000) {
  return "{\"name\":\"" + std::string(name) + "\",\"laps\":" + std::to_string(laps) + ",\"lastLapMs\":" + std::to_string(last) +
         ",\"bestLapMs\":" + std::to_string(best) + ",\"runs\":1}";
}
static std::string practicePage(const std::string& rows, const char* status = "RUNNING", const char* session = "Morning") {
  return "{\"status\":\"" + std::string(status) + "\",\"sessionName\":\"" + session + "\",\"bestLapN\":5,\"rows\":[" + rows + "]}";
}

static void followPractice() {
  FakeSite site;
  std::string &board = site.pages["/boards/now-next"], &page = site.pages["/boards/practice"];
  const std::string noEvent = "{\"eventId\":null,\"eventName\":null,\"currentRace\":null,\"nextRace\":null}";
  board = noEvent;
  Profile p;
  p.source = Source::Rctc;
  p.rctcUrl = "http://10.0.0.2:8080";
  Follower f(p, site.outside);
  f.racer = "example ALEX";
  page = practicePage(practiceRow("Bo Sample", 9, 13500, 13000) + "," + practiceRow("Alex Example", 4, 14100));
  f.step();
  EQ(site.count("practice"), 0);  // nobody asked
  OK(!f.data.practice);
  f.need.set((size_t)View::Practice);
  auto read = [&](const std::string& now) {
    page = now;
    site.now += 3000;
    f.step();
    std::string s;
    if (f.data.practice)
      for (long ms : f.data.practice->recent) s += std::to_string(ms) + " ";
    return s;
  };
  auto mine = [&](int laps, long last, const char* status = "RUNNING", const char* session = "Morning") {
    return read(practicePage(practiceRow("Bo Sample", 9, 13500, 13000) + "," + practiceRow("Alex Example", laps, last), status, session));
  };
  EQ(mine(4, 14100), "14100 ");  // the ones before it aren't known
  EQ(f.data.practice->own, 1);
  OK(f.data.practising());
  EQ(mine(4, 14100), "14100 ");
  EQ(mine(5, 14100), "14100 14100 ");  // the same time again
  EQ(mine(7, 14300), "14300 0 14100 14100 ");  // one went by unseen
  EQ(mine(8, 14400), "14400 14300 0 14100 14100 ");
  EQ(mine(500, 14500), "14500 0 0 0 0 ");
  EQ(mine(500, 14500, "STOPPED"), "14500 0 0 0 0 ");
  OK(!f.data.practising());
  // Another session, by each thing that tells.
  int asked = site.count("practice");
  EQ(mine(501, 14600), "14500 0 0 0 0 ");
  EQ(site.count("practice"), asked);  // an ended one is asked for less often
  site.now += 15000;
  EQ(mine(501, 14600), "14600 ");
  EQ(mine(502, 14700), "14700 14600 ");
  EQ(mine(503, 14800, "RUNNING", "Afternoon"), "14800 ");
  EQ(mine(1, 14900, "RUNNING", "Afternoon"), "14900 ");
  EQ(mine(0, 0, "RUNNING", "Evening"), "");
  EQ(mine(1, 14900, "RUNNING", "Evening"), "14900 ");
  EQ(f.data.practice->own, 1);

  // Another name: none of the laps are theirs.
  f.racer = "Bo Sample";
  EQ(mine(2, 14950, "RUNNING", "Evening"), "13500 ");
  EQ(f.data.practice->own, 0);
  f.racer = "Example";
  EQ(mine(2, 14950, "RUNNING", "Evening"), "");
  EQ(f.data.practice->own, -1);
  f.racer = "";
  mine(2, 14950, "RUNNING", "Evening");
  EQ(f.data.practice->own, -1);

  // Two cars of one name: the one that last did a lap, and no list of laps, which could be a mixture.
  f.racer = "Alex Example";
  auto both = [&](int first, int second) {
    const std::string recent = read(practicePage(practiceRow("Alex Example", first, 14000 + first, 14000) + "," + practiceRow("Alex Example", second, 15000 + second, 15000)));
    return recent.empty() && f.data.practice->namesake ? f.data.practice->own : -9;
  };
  EQ(both(3, 3), 0);
  EQ(both(3, 4), 1);
  EQ(both(3, 4), 1);
  EQ(both(4, 4), 0);
  EQ(both(4, 0), 0);  // the other has only just come out
  EQ(both(4, 1), 1);
  EQ(both(4, 1), 1);
  EQ(mine(4, 14004), "14004 ");  // and back to one
  OK(!f.data.practice->namesake);

  // A race goes first, and what is left of practice is asked for as soon as it ends.
  for (const char* id : {"/races/501/live-timing", "/races/501/clock"}) site.pages[id] = "";
  board = fixture("now-next.json");
  mine(5, 14005);
  OK(f.data.practice && !f.data.practising());
  asked = site.count("practice");
  board = noEvent;
  mine(5, 14005, "STOPPED");
  EQ(site.count("practice"), asked + 1);
  OK(!f.data.practice->running);
  // An RCTC that was restarted counts from nothing, until the end.
  site.now += 15000;
  mine(1, 14001, "RUNNING", "Late");
  EQ(mine(2, 14002, "RUNNING", "Late"), "14002 14001 ");
  EQ(mine(44, 14002, "STOPPED", "Late"), "14002 14001 ");
  // Not read any more, so there is no telling whether it is on.
  site.now += 15000;
  mine(1, 14001);
  OK(f.data.practising());
  f.need.reset();
  mine(1, 14001);
  OK(!f.data.practice);
  f.need.set((size_t)View::Practice);
  mine(1, 14001);
  OK(f.data.practising());
  // An event that starts clears the rest, not this.
  board = changed(fixture("now-next.json"), "\"eventId\":7", "\"eventId\":8");
  mine(5, 14005, "STOPPED");
  OK(f.data.practice);
  board = noEvent;

  // Two failures are common; after that it says so, and in the end it goes.
  site.now += 15000;
  mine(6, 14006);
  page.clear();
  auto step = [&](uint32_t wait) {
    site.now += wait;
    f.step();
    return f.data.practice != nullptr;
  };
  OK(step(3000) && step(3000) && f.status.empty());
  OK(step(3000) && f.status == "Practice times not updating" && f.data.practising());
  for (int i = 0; i < 16; i++) step(3000);
  OK(f.data.practising() && !step(3000) && f.status.empty());
  // With no meeting on, one missed request isn't a lost connection either.
  mine(6, 14006);
  site.now += 15000;
  mine(6, 14006);
  OK(f.data.practice);
  board.clear();
  f.step();
  OK(f.status.empty() && f.data.connected);
  f.step();
  f.step();
  OK(!f.data.connected && f.data.practice);  // kept, with the message

  // An RCTC from before it had this is asked once a minute.
  FakeSite old;
  old.pages = {{"/boards/now-next", noEvent}};
  Follower g(p, old.outside);
  g.need.set((size_t)View::Practice);
  for (int i = 0; i < 200; i++, old.now += 3000) g.step();
  OK(g.status.empty());
  OK(old.count("practice") <= 13);
}

static void practiceOnScreen() {
  const Profile p = [] {
    Profile p;
    p.source = Source::Rctc;
    p.views = {View::LastResult, View::Clock};
    return p;
  }();
  Snapshot s;
  s.event = "Club round 3";
  s.phase = Phase::Waiting;
  s.lastResult = {Row()};
  auto practice = std::make_shared<Practice>();
  practice->running = true;
  Scheduler sch;
  sch.reset(0);
  OK(sch.needed(p)[(size_t)View::Practice]);
  OK(!sch.needed(Profile())[(size_t)View::Practice]);  // RC-Results
  OK(sch.pick(p, s, 0) == View::LastResult);
  s.practice = practice;
  OK(sch.pick(p, s, 1000) == View::Practice);
  OK(sch.pick(p, s, 100000) == View::Practice);
  OK(sch.pick(Profile(), s, 100000) != View::Practice);
  for (uint32_t t = 0; t <= 3600000; t += 1000) sch.inBreak(p, s, false, t);
  OK(!sch.inBreak(p, s, false, 3601000));  // no logo
  for (Phase on : {Phase::Grid, Phase::Racing, Phase::Stopped}) {
    s.phase = on;
    OK(sch.pick(p, s, 100000) == View::Live);
  }
  s.phase = Phase::Waiting;
  sch.choose(View::Clock);
  OK(sch.pick(p, s, 100000) == View::Clock);
  OK(!sch.needed(p)[(size_t)View::Practice]);
  sch.automatic(100000);
  auto ended = std::make_shared<Practice>();
  s.practice = ended;
  OK(sch.pick(p, s, 100000) == View::LastResult);
  sch.choose(View::Practice);
  OK(sch.pick(p, s, 100000) == View::Practice);

  // The first race can be the racer's, hours away.
  DisplayOptions d;
  d.racer = "Alex Example";
  d.led = 100;
  ComingRace race;
  race.mine = true;
  s.coming = std::make_shared<const std::vector<ComingRace>>(std::vector<ComingRace>{race});
  const Light red = {255, 0, 0};
  OK(raceLight(s, d, 0) == red);
  s.practice = practice;
  OK(raceLight(s, d, 0) == Light());
  s.phase = Phase::Grid;
  OK(raceLight(s, d, 0) == red);
}

static std::string shown(const Snapshot& s) {
  std::string out;
  if (s.coming)
    for (auto& r : *s.coming)
      out += (r.onTrack ? "*" : "") + r.title + "/" + r.round + (r.mine ? "!" + r.car : r.maybe ? "+" : "") + (r.driversKnown ? "" : "?") + " ";
  return out;
}

static void raceLights() {
  const Light off, amber = {255, 80, 0}, red = {255, 0, 0}, green = {0, 255, 0}, blue = {0, 0, 255};
  DisplayOptions d;
  d.racer = "Gus Example";
  d.led = 100;
  // A race for each letter: * on now, . somebody else's, ! the racer's, + theirs if they move up, ? maybe not them.
  auto with = [](const std::string& races) {
    std::vector<ComingRace> all;
    bool onTrack = false;
    for (char c : races) {
      if (c == '*') {
        onTrack = true;
        continue;
      }
      ComingRace r;
      r.onTrack = onTrack;
      r.mine = c == '!' || c == '?';
      r.maybe = c == '+';
      if (c == '?') r.otherTransponder = 7654321;
      all.push_back(r);
      onTrack = false;
    }
    Snapshot s;
    s.coming = std::make_shared<const std::vector<ComingRace>>(all);
    return s;
  };
  auto light = [&](const std::string& races, uint32_t now = 0) { return raceLight(with(races), d, now); };
  OK(raceLight(Snapshot(), d, 0) == off && light("") == off && light("*...") == off);
  // Counted from the next race to start, whether or not one is on.
  OK(light("*...!") == off && light("..!") == off);
  OK(light("*..!") == amber && light(".!") == amber && light(".!!") == amber);
  OK(light("*.!") == red && light("!") == red);
  OK(light("*!") == green && light("*!!") == green && light("*!", 500) == green);
  // Theirs only perhaps: on and off.
  OK(light("+") == red && light("+", 500) == off && light(".+") == amber && light(".+", 500) == off);
  OK(light("?") == red && light("?", 500) == off && light("*?") == green && light("*?", 500) == off);
  OK(light("*+") == off);  // who moved up is driving

  Snapshot lost = with("*.!");
  lost.connected = false;
  OK(raceLight(lost, d, 100) == off && raceLight(lost, d, 300) == blue && raceLight(lost, d, 700) == off);
  OK(raceLight(lost, d, 900) == red && raceLight(lost, d, 3900) == red && raceLight(lost, d, 4300) == blue);
  // Not for long: the race may be over.
  OK(raceLight(lost, d, 179000) == red && raceLight(lost, d, 181000) == off && raceLight(lost, d, 180300) == blue);
  lost.readAt = 100000;
  OK(raceLight(lost, d, 279000) == red && raceLight(lost, d, 99000) == red && raceLight(lost, d, 281000) == off);
  lost.connected = true;
  OK(raceLight(lost, d, 900000) == red);
  Snapshot saved = with("!");
  saved.savedAt.tm_mday = 24;
  OK(raceLight(saved, d, 700) == off);

  d.led = 10;
  OK(light(".!") == (Light{26, 8, 0}));
  d.led = 1;
  OK(light(".!") == (Light{3, 1, 0}));
  d.led = 0;
  OK(light("!") == off && raceLight(lost, d, 300) == off);
  d.led = 100;
  d.racer = "";
  OK(light("!") == off && raceLight(lost, d, 300) == off);

  // With the real lists, over a round: the race on, then each one after it.
  FakeSite site;
  site.pages = {{"venueId=1057", fixture("venue.html")}, {"MeetingSummary?meetingId=22334", fixture("meeting.html")},
                {"listingId=128541", fixture("heat-list.html")}, {"listingId=128620", fixture("final-list.html")}};
  std::string& live = site.pages["LiveRace?meetingId=22334"];
  Follower f(clubProfile(), site.outside);
  d.racer = f.racer = "Gus Example";  // in race 2
  f.need.set((size_t)View::MyRaces);
  auto during = [&](const char* race) {
    live = changed(changed(fixture("live-racing.html"), "Round 3 (of 4) - Finals", "Round 1 (of 2) - Qualifying"), "Race 5 (of 6)", race);
    f.step();
    return raceLight(f.data, d, 0);
  };
  OK(during("Race 1 (of 3)") == red);
  OK(during("Race 2 (of 3)") == green);
  OK(during("Race 3 (of 3)") == amber);
  // WiFi drops, and is back before the site is: still not to be trusted.
  f.data.connected = false;
  const std::string page = live;
  live = "";
  f.step();
  OK(f.status.empty() && !f.data.connected);
  live = page;
  site.now += 5000;
  f.step();
  OK(f.data.connected && f.data.readAt == site.now);
}

static void names() {
  OK(sameName("Dave Smith", "dave smith") && sameName("SMITH, Dave", "Dave Smith"));
  OK(sameName("Shaun O'Neil", "shaun oneil"));
  OK(!sameName("Dave Smithson", "Dave Smith") && !sameName("Dave", "Dave Smith"));
  OK(!sameName("Dave P Smith", "Dave Smith") && !sameName("Dave Smith", "Smith") && !sameName("Dave Dave", "Dave"));
  OK(!sameName("Dave Smith", "") && !sameName("Dave Smith", " - ") && !sameName("", "Dave"));
}

static void myRacesRcResults() {
  FakeSite site;
  std::string& live = site.pages["LiveRace?meetingId=22334"];
  site.pages["venueId=1057"] = fixture("venue.html");
  site.pages["MeetingSummary?meetingId=22334"] = fixture("meeting.html");
  site.pages["raceId=465402"] = fixture("race.html");
  site.pages["listingId=128541"] = fixture("heat-list.html");
  site.pages["listingId=128620"] = fixture("final-list.html");
  auto race = [&](const std::string& page, const std::string& round, const std::string& number) {
    live = changed(changed(fixture(page.c_str()), "Round 3 (of 4) - Finals", round), "Race 5 (of 6)", number);
  };
  race("live-racing.html", "Round 1 (of 2) - Qualifying", "Race 2 (of 3)");
  Follower f(clubProfile(), site.outside);
  f.racer = "example gus";
  f.step();
  OK(!f.data.coming && site.count("istingId") == 0);  // nobody asked
  f.need.set((size_t)View::MyRaces);
  f.step();
  EQ(shown(f.data), "*Race 2/Round 1!1 Race 3/Round 1 Race 1/Round 2 Race 2/Round 2!1 Race 3/Round 2 "
                    "Race 1/Finals 1 Race 2/Finals 1!1 Race 3/Finals 1+ ");
  EQ((*f.data.coming)[1].className, "MicroB");
  EQ((*f.data.coming)[5].className, "MicroB D Final");
  f.step();
  EQ(site.count("istingId"), 2);  // each list once

  // The live page adds who isn't on the list, such as a late entry.
  f.racer = "Bo Sample";
  f.step();
  OK((*f.data.coming)[0].mine && (*f.data.coming)[0].car == "3");
  f.racer = "";
  f.step();
  EQ(shown(f.data).find('!'), std::string::npos);

  // Counting down: the race on the page is the next one, and old laps on it are the last race's.
  f.racer = "Bo Sample";
  live = changed(changed(fixture("live-countdown.html"), "Round 1 (of 1)", "Round 2 (of 2)"), "Race 3 (of 6)", "Race 2 (of 3)");
  f.step();
  EQ(shown(f.data).substr(0, 32), "Race 2/Round 2 Race 3/Round 2!4 ");

  // Finals under way, then over.
  race("live-racing.html", "Round 2 (of 2) - Finals", "Race 2 (of 3)");
  f.step();
  EQ(f.data.coming->size(), 2u);
  live = fixture("live-finished.html");
  f.step();
  OK(f.data.coming->empty());
  EQ(f.data.notComing, "No more races listed");
  // A round the lists don't cover still shows, without its drivers.
  race("live-racing.html", "Round 1 (of 1) - Finals", "Race 3 (of 4)");
  f.step();
  OK(f.data.coming->size() == 2 && !(*f.data.coming)[1].driversKnown);

  // A connection that fails keeps the list.
  live = "";
  f.step();
  EQ(f.data.coming->size(), 2u);
  // A misread page can't fill the memory.
  race("live-racing.html", "Round 1 (of 99999) - Qualifying", "Race 1 (of 3)");
  f.step();
  EQ(f.data.coming->size(), 80u);
  site.setDay(14, 11, 347);
  f.step();
  OK(!f.data.coming);
}

static void myRacesBeforeFinalsAreDrawn() {
  FakeSite site;
  std::string meeting = fixture("meeting.html");
  meeting = changed(meeting, "Final List", "Not yet");
  site.pages = {{"venueId=1057", fixture("venue.html")}, {"MeetingSummary?meetingId=22334", meeting},
                {"listingId=128541", fixture("heat-list.html")},
                {"LiveRace?meetingId=22334", changed(changed(fixture("live-racing.html"), "Round 3 (of 4) - Finals",
                                                             "Round 4 (of 4) - Qualifying"), "Race 5 (of 6)", "Race 2 (of 3)")}};
  Follower f(clubProfile(), site.outside);
  f.need.set((size_t)View::MyRaces);
  f.step();
  EQ(shown(f.data), "*Race 2/Round 4 Race 3/Round 4 ");
  f.racer = "Alex Example";  // raced already
  f.step();
  EQ(f.data.notComing, "Finals not listed yet");
  OK(f.data.racerFound);
  f.racer = "Alex Exampel";
  f.step();
  EQ(f.data.notComing, "Not in the races listed");
  OK(!f.data.racerFound);
  // The same when the finals are drawn but can't be read, until they can.
  site.pages["MeetingSummary?meetingId=22334"] = fixture("meeting.html");
  f.racer = "Alex Example";
  site.pages["LiveRace?meetingId=22334"] = changed(changed(fixture("live-finished.html"), "Round 2 (of 2) - Finals", "Round 4 (of 4) - Qualifying"),
                                                   "Race 3 (of 3) - MicroB - B Final", "Race 3 (of 3) - MicroB");
  site.now += 30000;
  f.step();
  OK(f.data.coming->empty());
  EQ(f.data.notComing, "Finals not listed yet");
  site.pages["listingId=128620"] = fixture("final-list.html");
  site.now += 30000;
  f.step();
  EQ(f.data.coming->size(), 3u);
}

// The winners of a final race again in the one above, which the lists and the live page only have as "BumpUp".
static void myRacesMovingUp() {
  FakeSite site;
  std::string& live = site.pages["LiveRace?meetingId=22334"];
  site.pages["venueId=1057"] = fixture("venue.html");
  site.pages["MeetingSummary?meetingId=22334"] = fixture("meeting.html");
  site.pages["listingId=128620"] = fixture("final-list.html");
  const std::string finals = fixture("final-list.html");
  auto at = [&](const std::string& page, const std::string& race) {
    live = changed(changed(fixture(page.c_str()), page == "live-red.html" ? "Round 3 (of 3) - Qualifying" : "Round 3 (of 4) - Finals", "Round 1 (of 2) - Finals"),
                   page == "live-red.html" ? "Race 2 (of 5) - &lt;Minis&gt;" : "Race 5 (of 6) - Festive Team - B Final", race);
  };
  Follower f(clubProfile(), site.outside);
  f.need.set((size_t)View::MyRaces);
  f.racer = "Hal Example";  // in the C Final
  at("live-racing.html", "Race 2 (of 3) - MicroB - C Final");
  f.step();
  EQ(shown(f.data), "*Race 2/Finals 1!2 Race 3/Finals 1+ Race 1/Finals 2 Race 2/Finals 2!2 Race 3/Finals 2+ ");
  f.racer = "Casey Example";  // in the D Final, and everybody in the C Final is named
  f.step();
  EQ(shown(f.data), "*Race 2/Finals 1 Race 3/Finals 1+ Race 1/Finals 2!3 Race 2/Finals 2+ Race 3/Finals 2+ ");
  f.racer = "Kit Example";  // in the top one, so nowhere to go
  f.step();
  EQ(shown(f.data), "*Race 2/Finals 1 Race 3/Finals 1!1 Race 1/Finals 2 Race 2/Finals 2 Race 3/Finals 2!1 ");
  // Up on the live page with everybody named, it is certain either way. Usually the winners still aren't named.
  f.racer = "Hal Example";
  at("live-red.html", "Race 3 (of 3) - MicroB - B Final");
  f.step();
  EQ(shown(f.data), "Race 3/Finals 1 Race 1/Finals 2 Race 2/Finals 2!2 Race 3/Finals 2+ ");
  live = changed(live, "Bo Sample", "BumpUp A1");
  f.step();
  EQ(shown(f.data), "Race 3/Finals 1+ Race 1/Finals 2 Race 2/Finals 2!2 Race 3/Finals 2+ ");
}

// At 0:00 the page can have the last race's laps under its own name, or already under the next one's.
static void myRacesBetweenRaces() {
  FakeSite site;
  std::string& live = site.pages["LiveRace?meetingId=22334"];
  site.pages["venueId=1057"] = fixture("venue.html");
  site.pages["MeetingSummary?meetingId=22334"] = fixture("meeting.html");
  site.pages["listingId=128541"] = fixture("heat-list.html");
  site.pages["listingId=128620"] = fixture("final-list.html");
  const std::string page = changed(changed(fixture("live-countdown.html"), "Round 1 (of 1)", "Round 1 (of 1)"), "1:17", "0:00");
  Follower f(clubProfile(), site.outside);
  f.need.set((size_t)View::MyRaces);
  live = changed(page, "Race 3 (of 6)", "Race 2 (of 3)");
  f.step();
  EQ((*f.data.coming)[0].title, "Race 2");  // nobody in race 2 has those laps
  const std::string ran = f.data.live[0].name;
  site.pages["listingId=128541"] = changed(fixture("heat-list.html"), "Hal Example", ran);
  site.now += 300000;
  f.step();
  EQ((*f.data.coming)[0].title, "Race 3");
  live = changed(live, "background-color: Black", "background-color: Red");
  f.step();
  EQ((*f.data.coming)[0].title, "Race 2");  // about to start, whatever the laps
}

static void myRacesDuringPractice() {
  FakeSite site;
  site.pages = {{"venueId=1057", fixture("venue.html")},
                {"MeetingSummary?meetingId=22334", fixture("meeting.html")},
                {"listingId=128541", fixture("heat-list.html")},
                {"listingId=128620", fixture("final-list.html")},
                {"LiveRace?meetingId=22334", changed(changed(fixture("live-racing.html"), "Round 3 (of 4) - Finals",
                                                             "Round 1 (of 1) - Practice"), "Race 5 (of 6)", "Race 3 (of 3)")}};
  Follower f(clubProfile(), site.outside);
  f.need.set((size_t)View::MyRaces);
  f.step();
  // Not the finals: how many rounds come before them isn't known.
  EQ(shown(f.data), "*Race 3/Practice 1 Race 1/Round 1 Race 2/Round 1 Race 3/Round 1 ");
}

// "Alex Example" isn't "Alex Example Jnr", and nobody is found by a part of their name.
static void myRacesSharedName() {
  FakeSite site;
  std::string heats = fixture("heat-list.html");
  site.pages = {{"venueId=1057", fixture("venue.html")},
                {"MeetingSummary?meetingId=22334", fixture("meeting.html")},
                {"listingId=128541", changed(heats, "Gus Example", "Alex Example Jnr")},
                {"LiveRace?meetingId=22334", changed(changed(changed(fixture("live-racing.html"), "Round 3 (of 4) - Finals",
                                                             "Round 1 (of 1) - Qualifying"), "Race 5 (of 6)", "Race 1 (of 3)"), "Alex Example", "Some One")}};
  Follower f(clubProfile(), site.outside);
  f.need.set((size_t)View::MyRaces);
  f.racer = "Alex Example";
  f.step();
  OK((*f.data.coming)[0].mine && !(*f.data.coming)[1].mine);
  f.racer = "Alex Example Jnr";
  f.step();
  OK(!(*f.data.coming)[0].mine && (*f.data.coming)[1].mine);
  for (const char* part : {"Example Jnr", "Alex", "Example"}) {
    f.racer = part;
    f.step();
    EQ(shown(f.data).find('!'), std::string::npos);
    OK(!f.data.racerFound);
  }
}

static void myRacesTransponders() {
  FakeSite site;
  auto entry = [](const std::string& name, const std::string& number) {
    return name + "</text></td>\n<td class=\"listing-col-MemberType\"><text ></text></td>\n"
                  "<td class=\"listing-col-TransponderNumber\"><text >" + number;
  };
  std::string heats = fixture("heat-list.html");
  auto put = [&](const std::string& who, const std::string& name, const std::string& number) {
    size_t at = heats.find(who + "<"), from = heats.find("TransponderNumber\"><text >", at);
    if (at == std::string::npos || from == std::string::npos) return OK(false);
    from += std::string("TransponderNumber\"><text >").size();
    heats.replace(at, heats.find('<', from) - at, entry(name, number));
  };
  // Two drivers of one name in race 2, and Kit has a transponder of theirs in race 3.
  put("Gus Example", "Hal Example", "7654321");
  put("Hal Example", "Hal Example", "1111111");
  put("Ira Example", "Hal Example", "1234567");
  put("Kit Example", "Kit Example", "1234567");
  put("Lee Example", "Lee Example", "2222222");
  site.pages = {{"venueId=1057", fixture("venue.html")},
                {"MeetingSummary?meetingId=22334", fixture("meeting.html")},
                {"listingId=128541", heats},
                {"LiveRace?meetingId=22334", changed(changed(fixture("live-racing.html"), "Round 3 (of 4) - Finals",
                                                             "Round 1 (of 1) - Qualifying"), "Race 5 (of 6)", "Race 1 (of 3)")}};
  Follower f(clubProfile(), site.outside);
  f.need.set((size_t)View::MyRaces);
  auto race = [&](const char* name, const char* numbers, int i) {
    f.racer = name;
    f.transponders = numbers;
    f.step();
    return (*f.data.coming)[i];
  };
  // The number chooses between the two, and never finds somebody of another name.
  ComingRace r = race("Hal Example", "5550000, 1234567", 1);
  OK(r.mine && r.otherTransponder == 0);
  EQ(r.car, "3");
  OK(!r.namesake && !race("Hal Example", "1234567", 2).mine);
  OK(race("Hal Example", "", 1).namesake && race("Hal Example", "9999999", 1).namesake);
  OK(!race("Lee Example", "", 2).namesake);
  // Another number, or part of one: still shown, but said.
  EQ(race("Lee Example", "1234567", 2).otherTransponder, 2222222u);
  EQ(race("Lee Example", "222222", 2).otherTransponder, 2222222u);
  OK(race("Lee Example", "1234567", 2).mine);
  // No number to compare with, on either side.
  OK(race("Lee Example", "", 2).mine && race("Lee Example", "", 2).otherTransponder == 0);
  OK(race("Alex Sample", "1234567", 2).mine && race("Alex Sample", "1234567", 2).otherTransponder == 0);
  // The live page has no numbers, so what the list said stays when the race is up.
  site.pages["LiveRace?meetingId=22334"] = changed(changed(changed(fixture("live-racing.html"), "Round 3 (of 4) - Finals",
                                                                   "Round 1 (of 1) - Qualifying"), "Race 5 (of 6)", "Race 3 (of 3)"), "Alex Example", "Lee Example");
  r = race("Lee Example", "1234567", 0);
  OK(r.mine && r.onTrack && r.otherTransponder == 2222222);
  // It doesn't undo which of two drivers of one name the list told either.
  site.pages["LiveRace?meetingId=22334"] = changed(changed(changed(changed(fixture("live-racing.html"), "Round 3 (of 4) - Finals",
      "Round 1 (of 1) - Qualifying"), "Race 5 (of 6)", "Race 2 (of 3)"), "Alex Example", "Hal Example"), "Bo Sample", "Hal Example");
  r = race("Hal Example", "1234567", 0);
  EQ(r.car, "3");
  OK(!r.namesake && r.otherTransponder == 0);
  // Moving up from a final that has another number for them is as doubtful.
  std::string finals = fixture("final-list.html");
  size_t at = finals.find("Number\"><text >0", finals.find("Hal Example"));
  site.pages["listingId=128620"] = finals.replace(at, 16, "Number\"><text >1111111");
  site.now += 300000;
  site.pages["LiveRace?meetingId=22334"] = changed(changed(fixture("live-racing.html"), "Round 3 (of 4) - Finals",
      "Round 1 (of 1) - Finals"), "Race 5 (of 6)", "Race 2 (of 3)");
  f.racer = "Hal Example";
  f.transponders = "1234567";
  site.now += 60000;
  f.step();
  r = race("Hal Example", "1234567", 1);
  OK(r.maybe && r.otherTransponder == 1111111);
  site.pages["LiveRace?meetingId=22334"] = changed(changed(changed(fixture("live-racing.html"), "Round 3 (of 4) - Finals",
      "Round 1 (of 1) - Qualifying"), "Race 5 (of 6)", "Race 3 (of 3)"), "Alex Example", "Lee Example");
  site.pages.erase("listingId=128620");
  // Spelled another way in the lists: say who has their number.
  race("Lea Example", "2222222", 0);
  OK(!f.data.racerFound);
  EQ(f.data.listedAs, "Lee Example");
  race("Lee Example", "2222222", 0);
  EQ(f.data.listedAs, "");
  race("Lea Example", "0", 0);
  EQ(f.data.listedAs, "");
}

static void findsTransponders() {
  FakeSite site;
  std::string older = changed(changed(fixture("heat-list.html"), "Alex Example", "Example, Alex"), "Number\"><text >0", "Number\"><text >7654321");
  older = changed(older, "Bo Example", "Bo Someone");
  std::string newer = changed(fixture("heat-list.html"), "Number\"><text >0", "Number\"><text >1234567");
  site.pages = {{"venueId=1057", fixture("venue.html")},
                {"MeetingSummary?meetingId=22334", fixture("meeting.html")},
                {"listingId=128541", newer},
                {"listingId=77", older}};
  std::vector<long> ids = rcresults::newestMeetings(fixture("venue.html"), 5);
  OK(ids.size() > 1 && ids[0] == 22334);
  for (size_t i = 1; i < ids.size(); i++)
    site.pages["MeetingSummary?meetingId=" + std::to_string(ids[i])] = i == 1 ? "<a href=\"/Viewer/Main/Listing?listingId=77\">Heat List</a>" : "";
  auto find = [&](const Profile& p, const char* name) {
    DriverSearch s(p, site.outside, name);
    int steps = 0;
    while (!s.step() && steps < 50) steps++;
    OK(steps < 50 && s.step());
    return s;
  };
  // Just the name first, whatever the order in the lists, and each of their numbers.
  DriverSearch s = find(clubProfile(), "alex example");
  OK(s.found.size() > 4 && s.problem.empty());
  EQ(s.found[0].name + " " + std::to_string(s.found[0].transponder) + " " + s.found[0].className, "Alex Example 1234567 MicroB");
  EQ(s.found[1].name + " " + std::to_string(s.found[1].transponder), "Example, Alex 7654321");
  EQ(find(clubProfile(), "Someone").found.size(), 1u);  // only in the older meeting
  OK(find(clubProfile(), "Someone").json() == "{\"done\":true,\"problem\":\"\",\"note\":\"\",\"drivers\":[{\"name\":\"Bo Someone\",\"transponder\":0,\"class\":\"MicroB\"}]}");
  OK(find(clubProfile(), "Nobody").found.empty() && find(clubProfile(), "B").found.empty());
  // One meeting only when the profile has it.
  Profile one;
  one.meetingId = 22334;
  site.cutOff = "MeetingSummary";
  EQ(find(one, "Alex").problem, "Some lists could not be read. Try again");
  site.cutOff.clear();
  EQ(find(one, "Alex").found.size(), 2u);
  // A list that can't be read doesn't stop the others.
  site.pages.erase("listingId=128541");
  DriverSearch partly = find(clubProfile(), "Alex Example");
  OK(!partly.found.empty() && partly.found[0].name == "Example, Alex" && !partly.note.empty() && partly.problem.empty());
  // However many share a part of the name, the whole one is there.
  std::string crowd = "<h3>Race 1 - Buggy</h3><table><thead><tr><th>Name</th></tr></thead><tbody>";
  for (int i = 0; i < 60; i++) crowd += "<tr><td>Driver" + std::to_string(i) + " Example</td></tr>";
  site.pages["listingId=128541"] = crowd + "<tr><td>Alex Example</td></tr></tbody></table>";
  DriverSearch crowded = find(one, "Alex Example");
  OK(crowded.found.size() == 40 && crowded.found[0].name == "Alex Example");
  // What went wrong.
  EQ(find(Profile(), "Alex").problem, "Choose your club first");
  one.meetingId = 99;
  EQ(find(one, "Alex").problem, "Some lists could not be read. Try again");
  site.pages["MeetingSummary?meetingId=99"] = "<p>Nothing yet</p>";
  EQ(find(one, "Alex").problem, "No heat lists published yet");
  site.pages["venueId=1057"] = "<p>Down</p>";
  EQ(find(clubProfile(), "Alex").problem, "No meetings listed for this club");
}

static std::vector<rcresults::Club> clubsIn(const std::string& html, size_t piece = 7) {
  rcresults::ClubPage page;
  for (size_t at = 0; at < html.size(); at += piece) page.add(html.data() + at, std::min(piece, html.size() - at));
  return page.clubs;
}

static void listsClubs() {
  for (size_t piece : {1u, 7u, 1000u, 100000u}) {
    const auto clubs = clubsIn(fixture("clubs.html"), piece);
    EQ(clubs.size(), 148u);
    auto name = [&](long id) {
      for (auto& c : clubs)
        if (c.id == id) return c.name;
      return std::string();
    };
    EQ(name(1057), "Glasgow RC");
    EQ(name(1134), "Stonehaven & District RCC");
  }
  // A live meeting's link to its club doesn't list it twice, or under the meeting's name.
  std::string link = "<a href=\"/Viewer/Main/VenueMeetings?venueId=5\">";
  const auto clubs = clubsIn(link + "Club night</a>" + link + "Five RC</a>" + link + "</a>");
  EQ(clubs.size(), 1u);
  EQ(clubs[0].name, "Five RC");
  OK(clubsIn("<p>Down</p>").empty() && clubsIn(link + "Cut of").empty() && clubsIn(link + "Cut of" + link).empty());

  FakeSite site;
  EQ(clubList(site.outside), "{\"done\":true,\"problem\":\"RC-Results not reachable\",\"clubs\":[]}");
  EQ(site.asked[0], "https://www.rc-results.com/Viewer/");
  site.pages["/Viewer/"] = "<p>Down</p>";
  EQ(clubList(site.outside), "{\"done\":true,\"problem\":\"RC-Results has no list of clubs\",\"clubs\":[]}");
  site.pages["/Viewer/"] = link + "Five &amp; Dime</a>";
  EQ(clubList(site.outside), "{\"done\":true,\"problem\":\"\",\"clubs\":[{\"id\":5,\"name\":\"Five & Dime\"}]}");
  const std::string six = "<a href=\"/Viewer/Main/VenueMeetings?venueId=6\">The &quot;Six&quot;</a>";
  site.pages["/Viewer/"] += six;
  EQ(clubList(site.outside),
     "{\"done\":true,\"problem\":\"\",\"clubs\":[{\"id\":5,\"name\":\"Five & Dime\"},{\"id\":6,\"name\":\"The \\\"Six\\\"\"}]}");
  OK(site.held.empty());  // the display hasn't always the memory for the page
  site.cutOff = "/Viewer/";  // half a list would look like all of it
  EQ(clubList(site.outside), "{\"done\":true,\"problem\":\"RC-Results not reachable\",\"clubs\":[]}");
}

static void savedDay() {
  FakeSite site;
  site.today.tm_hour = 14;
  site.today.tm_min = 5;
  std::string stored;
  int writes = 0;
  const SavedDay::Storage storage{[&] { return stored; },
                                  [&](const std::string& t) {
                                    stored = t;
                                    writes++;
                                    return true;
                                  }};
  const std::string live = changed(changed(fixture("live-racing.html"), "Round 3 (of 4) - Finals", "Round 1 (of 2) - Qualifying"),
                                   "Race 5 (of 6)", "Race 2 (of 3)");
  site.pages["venueId=1057"] = fixture("venue.html");
  site.pages["LiveRace?meetingId=22334"] = live;
  site.pages["MeetingSummary?meetingId=22334"] = fixture("meeting.html");
  site.pages["raceId=465402"] = fixture("race.html");
  const Profile club = clubProfile();
  DisplayOptions me;
  me.racer = "Gus Example";
  auto follower = [&] {
    Follower f(club, site.outside);
    f.racer = me.racer;
    f.need.set((size_t)View::MyRaces);
    return f;
  };
  // Nothing is kept until the lists have been read.
  Follower f = follower();
  SavedDay day(storage, site.outside);
  OK(!day.load(club, me));
  f.step();
  OK(f.data.coming && !f.listsRead);
  day.keep(f);
  EQ(writes, 0);
  site.pages["listingId=128541"] = fixture("heat-list.html");
  site.pages["listingId=128620"] = fixture("final-list.html");
  site.now += 60000;
  f.step();
  OK(f.listsRead);
  day.keep(f);
  EQ(writes, 1);
  const std::string races = shown(f.data), first = stored;
  // Not again for the same races, nor more than once a minute.
  site.now += 60000;
  site.today.tm_min = 9;
  f.step();
  day.keep(f);
  EQ(writes, 1);
  site.pages["LiveRace?meetingId=22334"] = changed(live, "Race 2 (of 3)", "Race 3 (of 3)");
  f.step();
  day.keep(f);
  EQ(writes, 1);
  site.now += 60000;
  f.step();
  day.keep(f);
  EQ(writes, 2);

  // Restarted with no connection and no time: shown, with when it was read.
  stored = first;
  const auto pages = site.pages;
  site.pages.clear();
  site.timeKnown = false;
  OK(day.load(club, me));
  Follower off = follower();
  Snapshot s = day.shown(off);
  EQ(shown(s), races);
  OK(s.isSaved() && s.savedAt.tm_mday == 13 && s.savedAt.tm_hour == 14 && s.savedAt.tm_min == 5);
  EQ(s.event, f.data.event);
  EQ((*s.coming)[1].className, "MicroB");
  off.step();
  OK(day.shown(off).isSaved());
  day.keep(off);
  EQ(stored, first);
  // The live page alone doesn't replace the lists, and what is saved isn't lost.
  site.timeKnown = true;
  site.pages = pages;
  site.pages.erase("listingId=128541");
  Follower partly = follower();
  partly.step();
  s = day.shown(partly);
  OK(s.isSaved() && s.phase == Phase::Racing && shown(s) == races);
  day.keep(partly);
  EQ(stored, first);
  // Everything read again: up to date from here on.
  site.pages = pages;
  site.now += 60000;
  partly.step();
  OK(partly.listsRead && !day.shown(partly).isSaved());

  // Somebody else's, or another club's, is never shown but is left for when they are chosen again.
  DisplayOptions other;
  other.racer = "Alex Example";
  OK(!day.load(club, other));
  Profile away = club;
  away.venueId = 5;
  OK(!day.load(away, me) && stored == first);
  OK(day.load(club, me));
  Follower changedName = follower();
  changedName.racer = "Alex Example";  // changed since
  OK(!day.shown(changedName).coming);
  // Another day's goes as soon as the date is known, even while it is on screen.
  site.timeKnown = false;
  OK(day.load(club, me));
  site.timeKnown = true;
  site.setDay(20, 11, 353);
  Follower later = follower();
  OK(!day.shown(later).coming && stored.empty());
  stored = first;
  OK(!day.load(club, me) && stored.empty());
  site.setDay(13, 11, 346);

  // Damaged or cut short: nothing, rather than nonsense.
  for (size_t n = 0; n < first.size(); n++) {
    stored = first.substr(0, n);
    OK(!day.load(club, me));
  }
  stored = changed(first, "day 1", "day 2");
  OK(!day.load(club, me));
  // The last race over, there is nothing to keep.
  stored = first;
  OK(day.load(club, me));
  site.pages["LiveRace?meetingId=22334"] = fixture("live-finished.html");
  f.step();
  OK(f.data.coming->empty());
  site.now += 60000;
  day.keep(f);
  OK(stored.empty());

  // RCTC: not until the next race's drivers have been read.
  site.pages = {{"/boards/now-next", fixture("now-next.json")}, {"/races/501/live-timing", fixture("live-timing.json")}};
  Profile p;
  p.source = Source::Rctc;
  p.rctcUrl = "http://10.0.0.2:8080";
  Follower r(p, site.outside);
  r.need.set((size_t)View::MyRaces);
  r.step();
  OK(!r.listsRead);
  site.pages["/boards/ticker"] = fixture("ticker.json");
  site.now += 5000;
  r.step();
  OK(!r.listsRead);  // the list of races is switched off, or just didn't answer
  for (int i = 0; i < 2; i++) {
    site.now += 10000;
    r.step();
  }
  OK(r.listsRead);
  // With the list, then a restart where it fails: the saved ones stay, also when there is no next race for a moment.
  site.pages["/api/v1/public/events/7/races"] = fixture("event-races.json");
  Follower all(p, site.outside);
  all.need.set((size_t)View::MyRaces);
  all.step();
  OK(all.listsRead);
  DisplayOptions nobody;
  SavedDay board(storage, site.outside);
  board.keep(all);
  const std::string five = stored, listed = shown(all.data);
  site.pages.erase("/api/v1/public/events/7/races");
  for (const std::string& now : {fixture("now-next.json"), std::string("{\"eventId\":7,\"eventName\":\"Club\"}")}) {
    site.pages["/boards/now-next"] = now;
    OK(board.load(p, nobody));
    Follower again(p, site.outside);
    again.need.set((size_t)View::MyRaces);
    again.step();
    board.keep(again);
    OK(stored == five && board.shown(again).isSaved());
    EQ(shown(board.shown(again)), listed);
  }
}

// Marks made for one racer are never saved as another's, and a list that can't be read isn't taken for an empty one.
static void savedDayMixUps() {
  FakeSite site;
  std::string stored;
  bool works = true;
  int writes = 0;
  const SavedDay::Storage storage{[&] { return stored; },
                                  [&](const std::string& t) {
                                    writes++;
                                    if (works) stored = t;
                                    return works;
                                  }};
  site.pages["venueId=1057"] = fixture("venue.html");
  site.pages["LiveRace?meetingId=22334"] = changed(changed(fixture("live-racing.html"), "Round 3 (of 4) - Finals", "Round 1 (of 2) - Qualifying"),
                                                   "Race 5 (of 6)", "Race 2 (of 3)");
  site.pages["MeetingSummary?meetingId=22334"] = fixture("meeting.html");
  site.pages["raceId=465402"] = fixture("race.html");
  site.pages["listingId=128541"] = fixture("heat-list.html");
  site.pages["listingId=128620"] = fixture("final-list.html");
  const auto pages = site.pages;
  const Profile club = clubProfile();
  DisplayOptions gus, alex;
  gus.racer = "Gus Example";
  alex.racer = "Alex Example";

  // Looked at once from the menu, and then the name is changed.
  SavedDay day(storage, site.outside);
  Follower f(club, site.outside);
  f.racer = gus.racer;
  f.need.set((size_t)View::MyRaces);
  f.step();
  works = false;
  day.keep(f);
  OK(stored.empty() && writes == 1);
  works = true;
  site.now += 60000;
  f.step();
  day.keep(f);  // what couldn't be written is tried again
  OK(!stored.empty());
  const std::string good = stored;
  f.need.reset();
  f.racer = alex.racer;
  site.now += 60000;
  f.step();
  day.keep(f);
  EQ(stored, good);
  // The same with the site down while it is needed.
  f.need.set((size_t)View::MyRaces);
  f.step();
  f.racer = gus.racer;
  site.pages.clear();
  site.now += 60000;
  f.step();
  OK(f.data.coming && (*f.data.coming)[3].mine && !(*f.data.coming)[2].mine);  // marked again, from the lists it has
  day.keep(f);
  EQ(stored, good);

  // An answer that isn't the list, or half of it.
  const std::string heats = fixture("heat-list.html");
  for (const std::string& bad : {std::string("<html>Server busy</html>"), heats.substr(0, heats.size() / 2)}) {
    site.pages = pages;
    site.pages["listingId=128541"] = bad;
    OK(day.load(club, gus));
    Follower g(club, site.outside);
    g.racer = gus.racer;
    g.need.set((size_t)View::MyRaces);
    g.step();
    day.keep(g);
    OK(!g.listsRead && stored == good && day.shown(g).isSaved());
    // It doesn't hide the live races for ever.
    site.now += 2 * 60000;
    g.step();
    OK(day.shown(g).isSaved());
    site.now += 60000;
    g.step();
    OK(!day.shown(g).isSaved());
    EQ(stored, good);
  }

  // The time comes only after loading, and there is no meeting today.
  site.pages = pages;
  site.timeKnown = false;
  OK(day.load(club, gus));
  site.timeKnown = true;
  site.setDay(20, 11, 353);
  Follower none(club, site.outside);
  none.racer = gus.racer;
  none.need.set((size_t)View::MyRaces);
  none.step();
  EQ(none.status, "No meeting on RC-Results today");
  OK(!day.shown(none).coming && stored.empty());

  // Left on overnight at a meeting chosen by number: the same list is saved again with the new date.
  Profile fixed;
  fixed.meetingId = 22334;
  site.setDay(13, 11, 346);
  Follower two(fixed, site.outside);
  two.racer = gus.racer;
  two.need.set((size_t)View::MyRaces);
  two.step();
  day.keep(two);
  OK(!stored.empty());
  site.setDay(14, 11, 347);
  site.now += 60000;
  two.step();
  day.keep(two);
  OK(day.load(fixed, gus) && day.shown(two).coming);
}

static void myRacesRctc() {
  FakeSite site;
  site.pages = {{"/boards/now-next", fixture("now-next.json")},
                {"/races/501/live-timing", fixture("live-timing.json")},
                {"/races/501/clock", fixture("clock.json")},
                {"/boards/ticker", fixture("ticker.json")}};
  Profile p;
  p.source = Source::Rctc;
  p.rctcUrl = "http://10.0.0.2:8080";
  Follower f(p, site.outside);
  f.racer = "Zo\u00eb Example";  // the accent is folded on both sides
  f.need.set((size_t)View::MyRaces);
  DisplayOptions light;
  light.racer = f.racer;
  light.led = 100;
  f.step();
  OK(raceLight(f.data, light, 0) == (Light{0, 255, 0}));
  EQ(shown(f.data), "*Heat 2/Round 1!4 A Final/Finals 2! ");  // the list of races is switched off
  EQ(f.data.notComing, "Not in the next race");
  f.step();
  EQ(site.count("/api/v1/public/events/7/races"), 1);  // not asked for each time
  site.pages["/api/v1/public/events/7/races"] = fixture("event-races.json");
  site.now += 60000;
  f.step();
  EQ(shown(f.data), "*Heat 2/Round 1!4 A Final/Finals 2! Heat 1/Round 1? B Final/Finals? A Final/Finals? ");

  // On the grid: one row for it, not two.
  site.pages["/boards/now-next"] = "{\"eventId\":7,\"nextRace\":{\"raceId\":502,\"roundType\":\"FINAL\",\"finalLetter\":\"A\",\"status\":\"GRID\"}}";
  f.step();
  OK(f.data.phase == Phase::Grid);
  EQ((*f.data.coming)[0].title, "A Final");
  OK(!(*f.data.coming)[0].onTrack && (*f.data.coming)[0].mine);
  OK(raceLight(f.data, light, 0) == (Light{255, 0, 0}));
  EQ(f.data.coming->size(), 4u);

  // Some of its drivers are still racing for their place, so it asks again sooner.
  site.pages["/boards/ticker"] = changed(fixture("ticker.json"), "\"marshalsPending\": false", "\"marshalsPending\": true");
  site.now += 30000;
  f.step();
  EQ(f.data.notComing, "Next drivers not final");
  OK((*f.data.coming)[0].open);
  int asked = site.count("ticker");
  site.now += 5000;
  f.step();
  EQ(site.count("ticker"), asked + 1);
  // The list failing keeps the last one.
  site.pages.erase("/api/v1/public/events/7/races");
  site.now += 60000;
  f.step();
  EQ(f.data.coming->size(), 4u);
}

// A pretend file on a pretend card.
struct FakeCard {
  std::string text;
  bool in = true, reads = true, writes = true;
  int asked = 0;
  RaceLog::File file{[this] {
                       asked++;
                       return in;
                     },
                     [this](const std::function<void(const char*, size_t)>& use) {
                       for (size_t at = 0; at < text.size(); at += 5) use(text.data() + at, std::min<size_t>(5, text.size() - at));
                       return reads;
                     },
                     [this](const std::string& lines, const std::string& header) {
                       if (writes) text += (text.empty() ? header : "") + lines;
                       return writes;
                     }};
  std::vector<std::string> rows() const {
    std::vector<std::string> out;
    size_t at = 0;
    for (size_t end; (end = text.find("\r\n", at)) != std::string::npos; at = end + 2) out.push_back(text.substr(at, end - at));
    return out;
  }
};

static void raceResultPages() {
  std::vector<long> laps;
  OK(rcresults::parseLaps(fixture("driver.html"), laps));
  EQ(laps.size(), 27u);
  EQ(laps[0], 11080);   // grey, as the first one is
  EQ(laps[17], 10720);  // the best, in bold
  EQ(laps[26], 11620);
  OK(!rcresults::parseLaps(fixture("race.html"), laps));
  OK(!rcresults::parseLaps(changed(fixture("driver.html"), "<td>5</td>", "<td>6</td>"), laps));
  OK(!rcresults::parseLaps("", laps));
  EQ(laps.size(), 27u);  // left alone

  const std::string race = fixture("race.html");
  EQ(rcresults::findDriver(race, "Fran O'Mock"), 1);
  EQ(rcresults::findDriver(race, "Fran"), 0);
  EQ(rcresults::findDriver("", "Fran"), 0);
  std::string date, event;
  OK(rcresults::parseMeetingOf(race, date, event));
  EQ(date, "2026-12-13");
  EQ(event, "MicroB Championship");
  OK(!rcresults::parseMeetingOf("<h4>Glasgow RC</h4><h4>Soon</h4>", date, event));
}

static void logRcResults() {
  FakeSite site;
  site.today.tm_hour = 14;
  site.today.tm_min = 5;
  const std::string meeting = "<a href=\"Listing?listingId=1\">Heat List</a>", race = "<a href=\"RaceResult?raceId=";
  site.pages = {{"venueId=1057", fixture("venue.html")},
                {"LiveRace?meetingId=22334", fixture("live-countdown.html")},
                {"MeetingSummary?meetingId=22334", meeting + race + "465398\">Race 2</a>"},
                {"RaceResult?raceId=465398", changed(fixture("race.html"), "Alex Example", "Someone Else")}};
  Follower f(clubProfile(), site.outside);
  FakeCard card;
  RaceLog log(site.outside, card.file);
  log.weather = std::make_shared<const Weather>(Weather{{18.44f, 50, 1000}, {}});
  auto step = [&](uint32_t later = 30000) {
    site.now += later;
    f.step();
    log.step(f);
  };
  step();
  EQ(card.asked, 0);  // nobody's name is set
  EQ(log.summary(), "Add your name to log your races on the memory card");
  {
    // Named, but with no meeting to follow.
    Follower idle(Profile(), site.outside);
    idle.racer = "Alex Example";
    RaceLog quiet(site.outside, card.file);
    idle.step();
    quiet.step(idle);
    EQ(quiet.summary(), "No new races for the log yet");
  }
  f.racer = "example alex";
  card.in = false;
  int asked = site.count("");
  log.step(f);
  EQ(card.asked, 1);
  EQ(site.count(""), asked);  // no card, so nothing is read for it
  card.in = true;
  step();
  EQ(card.text, "");  // the racer wasn't in it
  asked = site.count("RaceResult?raceId=465398");
  step();
  EQ(site.count("RaceResult?raceId=465398"), asked);  // read once

  // The racer's race: nothing is read while it is on, then it is logged with its laps, the time and the temperature.
  site.pages["LiveRace?meetingId=22334"] = fixture("live-racing.html");
  site.pages["MeetingSummary?meetingId=22334"] = meeting + race + "465398\">Race 2</a>" + race + "465402\">Race 3</a>";
  site.pages["RaceResult?raceId=465402"] = fixture("race.html");
  site.pages["DriverResult?raceId=465402&driverId=1"] = fixture("driver.html");
  step();
  EQ(site.count("DriverResult"), 0);
  site.pages["LiveRace?meetingId=22334"] = fixture("live-finished.html");
  step();
  EQ(log.problem, "");
  EQ(log.added, 1);
  EQ(log.summary(), "1 race added to the log");
  EQ(card.rows().size(), 2u);
  EQ(card.text.substr(0, 27), "Date,Time,Event,Round,Race,");
  const std::string row = "2026-12-13,14:05,MicroB Championship,Finals - Round 2,Race 3,MicroB - B Final,Alex Example,2,1,6,27,311.550,10.720,"
                          "18.4,,RC-Results 465402 1 2026-12-13,11.080,11.200,";
  EQ(card.rows()[1].substr(0, row.size()), row);
  // As many cells before the first lap as there are headings.
  const std::string head = card.rows()[0].substr(0, card.rows()[0].find("Lap 1,")), before = row.substr(0, row.find("11.080"));
  EQ(std::count(head.begin(), head.end(), ','), std::count(before.begin(), before.end(), ','));
  step();
  EQ(card.rows().size(), 2u);

  // After a restart it is known from the file, without reading the laps again.
  Follower g(clubProfile(), site.outside);
  g.racer = f.racer;
  RaceLog again(site.outside, card.file);
  for (int i = 0; i < 4; i++) {
    site.now += 30000;
    g.step();
    again.step(g);
  }
  EQ(card.rows().size(), 2u);
  EQ(again.added, 0);

  // On an empty card the day's races are filled in, with no time or temperature, as those aren't known.
  FakeCard other;
  RaceLog late(site.outside, other.file);
  late.weather = log.weather;
  late.step(g);
  late.step(g);
  EQ(other.rows().size(), 2u);
  EQ(other.rows()[1].substr(0, 32), "2026-12-13,,MicroB Championship,");
  OK(other.rows()[1].find("10.720,,,RC-Results") != std::string::npos);
}

static void logProblems() {
  FakeSite site;
  site.pages = {{"venueId=1057", fixture("venue.html")},
                {"LiveRace?meetingId=22334", fixture("live-finished.html")},
                {"MeetingSummary?meetingId=22334", "<a href=\"Listing?listingId=1\">Heat List</a><a href=\"RaceResult?raceId=465402\">Race 3</a>"},
                {"RaceResult?raceId=465402", fixture("race.html")}};
  Follower f(clubProfile(), site.outside);
  f.racer = "Alex Example";
  f.step();
  {
    // The laps never come: the result is logged without them in the end.
    FakeCard card;
    RaceLog log(site.outside, card.file);
    log.step(f);
    log.step(f);
    EQ(site.count("DriverResult"), 1);  // not again at once
    EQ(log.problem, "Lap times could not be read");
    EQ(card.text, "");
    for (int i = 0; i < 60; i++) {
      site.now += 30000;
      log.step(f);
    }
    EQ(site.count("DriverResult"), 10);
    EQ(card.rows().size(), 2u);
    OK(card.rows()[1].find(",Lap times could not be read,RC-Results") != std::string::npos);
  }
  site.pages["DriverResult?raceId=465402&driverId=1"] = fixture("driver.html");
  {
    // A result that never fits in memory is given up in the end, and doesn't hold up the ones after it.
    FakeCard card;
    Outside small = site.outside;
    int refused = 0;
    small.get = [&](const std::string& url, std::string& body, const char* stopAt) {
      if (url.find("raceId=465401") == std::string::npos) return site.outside.get(url, body, stopAt);
      refused++;
      throw std::bad_alloc();
    };
    const std::vector<long> finished = f.finished;
    f.finished = {465401, 465402};
    RaceLog log(small, card.file);
    const uint32_t before = site.now;
    log.step(f);
    EQ(log.problem, "Not enough memory to read a race result");
    log.step(f);
    EQ(log.added, 1);
    for (int i = 0; i < 100; i++) {
      site.now += 30000;
      log.step(f);
    }
    EQ(refused, 10);
    f.finished = finished;
    site.now = before;
    site.asked.erase(std::remove_if(site.asked.begin(), site.asked.end(), [](const std::string& u) { return u.find("raceId") != std::string::npos; }), site.asked.end());
  }
  {
    // A card that can't be used for a while loses nothing.
    FakeCard card;
    RaceLog log(site.outside, card.file);
    card.writes = false;
    for (int i = 0; i < 10; i++) {
      site.now += 30000;
      log.step(f);
    }
    EQ(log.problem, "The race log could not be written to the card");
    EQ(site.count("RaceResult"), 4);  // less and less often: 4 times in 10 steps
    card.writes = true;
    card.reads = false;
    site.now += 300000;
    log.step(f);
    EQ(log.problem, "The race log on the card could not be read");
    EQ(card.text, "");
    card.reads = true;
    site.now += 300000;
    log.step(f);
    EQ(log.problem, "");
    EQ(card.rows().size(), 2u);
  }
  {
    // Another driver with the same name: never the wrong one's times.
    site.pages["RaceResult?raceId=465402"] = changed(fixture("race.html"), "Bo Sample", "Example, Alex");
    FakeCard card;
    RaceLog log(site.outside, card.file);
    log.step(f);
    EQ(card.rows().size(), 2u);
    OK(card.rows()[1].find("Alex Example,,,6,,,,,Two drivers have your name so neither is logged,") != std::string::npos);
  }
  {
    // Text that a spreadsheet would take for a sum, or for two cells.
    site.pages["RaceResult?raceId=465402"] = changed(fixture("race.html"), "- MicroB Championship</a>", "- =1+1, &quot;x&quot;</a>");
    FakeCard card;
    RaceLog log(site.outside, card.file);
    log.step(f);
    OK(card.text.find(",\"'=1+1, \"\"x\"\"\",") != std::string::npos);
  }
}

// A meeting page with a heat list and these results.
static std::string resultsPage(const std::vector<int>& ids) {
  std::string s = "<a href=\"Listing?listingId=1\">Heat List</a>";
  for (int id : ids) s += "<a href=\"RaceResult?raceId=" + std::to_string(id) + "\">Race</a>";
  return s;
}

static void logAfterAnOutage() {
  FakeSite site;
  site.pages = {{"venueId=1057", fixture("venue.html")},
                {"LiveRace?meetingId=22334", fixture("live-finished.html")},
                {"MeetingSummary?meetingId=22334", resultsPage({465402})},
                {"driverId=1", fixture("driver.html")}};
  Follower f(clubProfile(), site.outside);
  f.racer = "Alex Example";
  FakeCard card;
  RaceLog log(site.outside, card.file);
  auto step = [&](int times) {
    while (times--) {
      site.now += 30000;
      f.step();
      log.step(f);
    }
  };
  step(1);
  EQ(log.problem, "A race result could not be read");
  auto pages = site.pages;
  site.pages.clear();
  step(40);
  site.pages = pages;
  site.pages["RaceResult?raceId=465402"] = fixture("race.html");
  step(10);
  EQ(card.rows().size(), 2u);

  // The power went while a row was being written: it is written again on a line of its own.
  const std::string whole = card.text;
  for (size_t left : {whole.size() - 2, whole.size() - 60, whole.size() - 180}) {
    card.text = whole.substr(0, left);
    RaceLog again(site.outside, card.file);
    again.step(f);
    EQ(card.rows().size(), 3u);
    EQ(card.rows()[2], card.rows()[2].substr(0, 11) + whole.substr(whole.find("\r\n") + 2 + 11, card.rows()[2].size() - 11));
    RaceLog once(site.outside, card.file);
    once.step(f);
    EQ(card.rows().size(), 3u);
  }

  // Another name, part way through the meeting.
  f.racer = "Bo Sample";
  site.pages["RaceResult?raceId=465402"] = changed(fixture("race.html"), "driverId=1\">Bo", "driverId=21\">Bo");
  site.pages["driverId=21"] = fixture("driver.html");
  step(1);
  EQ(card.rows().size(), 4u);
}

// The time and temperature belong to the race that ended, even when results come out late.
static void logLateResults() {
  FakeSite site;
  const std::string racing = fixture("live-racing.html"), over = fixture("live-finished.html");
  site.pages = {{"venueId=1057", fixture("venue.html")},
                {"LiveRace?meetingId=22334", fixture("live-countdown.html")},
                {"MeetingSummary?meetingId=22334", resultsPage({})},
                {"raceId=1", fixture("race.html")},
                {"raceId=2", fixture("race.html")},
                {"raceId=3", fixture("race.html")},
                {"driverId=1", fixture("driver.html")}};
  Follower f(clubProfile(), site.outside);
  f.racer = "Alex Example";
  FakeCard card;
  RaceLog log(site.outside, card.file);
  auto step = [&](const std::string& live, const std::vector<int>& results, int minute, float celsius) {
    site.pages["LiveRace?meetingId=22334"] = live;
    site.pages["MeetingSummary?meetingId=22334"] = resultsPage(results);
    site.today.tm_hour = 14;
    site.today.tm_min = minute;
    log.weather = std::make_shared<const Weather>(Weather{{celsius, 50, 1000}, {}});
    site.now += 30000;
    f.step();
    log.step(f);
  };
  step(fixture("live-countdown.html"), {}, 0, 10);
  step(racing, {}, 1, 11);
  step(over, {}, 5, 15);   // race 1 ends, with no result yet
  step(over, {1}, 7, 17);  // and here it is, with the time it ended
  EQ(card.rows().size(), 2u);
  EQ(card.rows()[1].substr(0, 17), "2026-12-13,14:05,");
  OK(card.rows()[1].find(",15.0,,RC-Results 1 ") != std::string::npos);
  step(racing, {1}, 10, 20);
  step(over, {1}, 15, 25);    // race 2 ends, with no result before the next starts
  step(racing, {1}, 16, 26);
  step(over, {1, 2}, 20, 30);  // race 3 ends, and the result is race 2's
  EQ(card.rows().size(), 3u);
  EQ(card.rows()[2].substr(0, 12), "2026-12-13,,");
  OK(card.rows()[2].find(",10.720,,,RC-Results 2 ") != std::string::npos);
  step(over, {1, 2, 3}, 21, 31);
  EQ(card.rows()[3].substr(0, 12), "2026-12-13,,");
}

// Switched on late in a day of more races than there is memory for their page. Each is read, and the racer's logged.
static void logLongDay() {
  FakeSite site;
  std::vector<int> ids;
  for (int id = 1001; id <= 1300; id++) ids.push_back(id);
  site.pages = {{"venueId=1057", fixture("venue.html")},
                {"LiveRace?meetingId=22334", fixture("live-finished.html")},
                {"MeetingSummary?meetingId=22334", resultsPage(ids)},
                {"driverId=1", fixture("driver.html")}};
  for (int id : ids) site.pages["raceId=" + std::to_string(id)] = fixture("race.html");
  Follower f(clubProfile(), site.outside);
  f.racer = "Alex Example";
  FakeCard card;
  RaceLog log(site.outside, card.file);
  for (int i = 0; i < 301; i++) {
    site.now += 5000;
    f.step();
    log.step(f);
  }
  EQ(f.finished.size(), 300u);
  for (const std::string& url : site.held) OK(url.find("MeetingSummary") == std::string::npos);
  // Half of the page is as good as none.
  site.cutOff = "MeetingSummary";
  site.now += 60000;
  f.step();
  EQ(f.finished.size(), 300u);
  EQ(f.finished.back(), 1300);
  Follower fresh(clubProfile(), site.outside);
  fresh.step();
  OK(!fresh.finishedKnown && fresh.finished.empty());
  EQ(card.rows().size(), 301u);
  EQ(log.added, 300);
}

static void logRctcQueue() {
  FakeSite site;
  const std::string first = changed(fixture("now-next.json"), "\"RUNNING\"", "\"STOPPED\"");
  site.pages = {{"/boards/now-next", first}, {"/api/v1/results/500", fixture("race-result.json")}};
  Profile p;
  p.source = Source::Rctc;
  p.rctcUrl = "http://10.0.0.2:8080";
  Follower f(p, site.outside);
  f.racer = "Zoe Example";
  FakeCard card;
  RaceLog log(site.outside, card.file);
  auto step = [&](const std::string& now) {
    site.pages["/boards/now-next"] = now;
    site.now += 30000;
    f.step();
    log.step(f);
  };
  // The card is out for one race and back after the next: both are logged, each with its own name.
  card.in = false;
  step(first);
  EQ(card.text, "");
  site.pages["/api/v1/results/501"] = changed(fixture("race-result.json"), "14:05:06", "14:25:06");
  const std::string second = "{\"eventId\":7,\"eventName\":\"Club Round 3\",\"lastCompletedRace\":{\"raceId\":501,\"roundType\":\"QUALIFIER\",\"heatNumber\":2}}";
  step(second);
  card.in = true;
  step(second);
  step(second);
  EQ(card.rows().size(), 3u);
  OK(card.rows()[1].find(",Heat 1,") != std::string::npos && card.rows()[2].find(",Heat 2,") != std::string::npos);
  // The second is run again under its number.
  step("{\"eventId\":7,\"currentRace\":{\"raceId\":501,\"status\":\"RUNNING\"},\"lastCompletedRace\":{\"raceId\":500}}");
  site.pages["/api/v1/results/501"] = changed(fixture("race-result.json"), "14:05:06", "14:45:06");
  step(second);
  EQ(card.rows().size(), 4u);
  step(second);
  EQ(card.rows().size(), 4u);
}

// How far apart races start, and when the next one is likely to.
static void raceTimes() {
  constexpr uint32_t kMin = 60000;
  auto on = [](long race, long elapsed = -1) { return RaceTimes::Now{race, true, elapsed, 5 * 60000, -1}; };
  const RaceTimes::Now off{0, false, -1, 5 * 60000, -1};
  RaceTimes t;
  EQ(t.next(0).everyMs, 0u);
  uint32_t now = 1000;
  t.see(off, now);
  EQ(t.next(now).everyMs, 0u);  // nothing says when it starts
  // A countdown does, with a guess at the rest.
  t.see({0, false, -1, 5 * 60000, 90000}, now);
  EQ(t.next(now).nextAt, now + 90000);
  EQ(t.next(now).everyMs, 6 * kMin);

  // Watches a race from `start` for 5 minutes, and then the wait.
  auto run = [&](long race, uint32_t start, uint32_t until) {
    for (now = start; now < start + 5 * kMin; now += 5000) t.see(on(race, now - start), now);
    for (; now < until; now += 5000) t.see(off, now);
  };
  run(1, 10 * kMin, 20 * kMin);
  run(2, 20 * kMin, 30 * kMin);
  EQ(t.next(now).everyMs, 6 * kMin);  // the lower of the guess and the one measured
  run(3, 30 * kMin, 40 * kMin);
  EQ(t.next(now).everyMs, 10 * kMin);
  EQ(t.next(now).nextAt, now);  // 10 minutes after the last start, which is now
  // A break doesn't count, and nor does one that is a little shorter.
  run(4, 40 * kMin, 100 * kMin);
  EQ(t.next(now).everyMs, 0u);  // there is no telling when it ends
  run(5, 100 * kMin, 125 * kMin);
  run(6, 125 * kMin, 134 * kMin);
  EQ(t.next(now).everyMs, 10 * kMin);

  // The same race stopped and started afresh says nothing, and the next one counts from its second start.
  RaceTimes again;
  again.see(off, 1000);
  again.see(on(1), 5000);
  again.see(off, 60000);
  again.see(on(1), 100000);
  EQ(again.next(100000).everyMs, 6 * kMin);
  EQ(again.next(100000).nextAt, 100000 + 6 * kMin);
  // Races may have been missed while nothing was read.
  again.see(on(5, 0), 100000 + 20 * kMin);
  EQ(again.next(100000 + 20 * kMin).everyMs, 6 * kMin);
  // The next race can be shorter, as after practice, and then the wait between them is what stays the same.
  RaceTimes shorter;
  for (int race = 1; race <= 4; race++)
    for (uint32_t at = race * 13 * kMin; at < (race + 1) * 13 * kMin; at += 5000)
      shorter.see({race, at < (race * 13 + 10) * kMin, (long)(at - race * 13 * kMin), 10 * 60000, -1}, at);
  EQ(shorter.next(65 * kMin).everyMs, 13 * kMin);
  shorter.see({5, true, 0, 5 * 60000, -1}, 65 * kMin);
  EQ(shorter.next(65 * kMin).everyMs, 8 * kMin);
  EQ(shorter.next(65 * kMin).nextAt, 73 * kMin);
  // Stopped and run again without leaving the track.
  shorter.see({5, true, 4 * 60000, 5 * 60000, -1}, 65 * kMin + 50000);
  shorter.see({5, true, 1000, 5 * 60000, -1}, 65 * kMin + 60000);
  EQ(shorter.next(66 * kMin).nextAt, 74 * kMin - 1000);
  // Races close together from the first one on: never a later time than the real one.
  RaceTimes close;
  for (uint32_t at = 10 * kMin; at < 28 * kMin; at += 5000) {
    const uint32_t race = (at - 10 * kMin) / (6 * kMin), into = (at - 10 * kMin) % (6 * kMin);
    close.see(into < 5 * kMin ? on(race + 1, into) : off, at);
    OK(close.next(at).nextAt <= (10 + 6 * (race + 1)) * kMin && close.next(at).everyMs <= 6 * kMin);
  }
  // First seen when it is well on, with and without its time.
  RaceTimes late;
  late.see(on(1, 2 * 60000), 10 * kMin);
  EQ(late.next(10 * kMin).nextAt, 14 * kMin);
  RaceTimes unknown;
  unknown.see(on(1), 10 * kMin);
  EQ(unknown.next(10 * kMin).everyMs, 0u);
  unknown.see(on(1, 60000), 11 * kMin);
  EQ(unknown.next(11 * kMin).nextAt, 16 * kMin);
}

static void raceTimesFollowed() {
  FakeSite site;
  site.pages = {{"venueId=1057", fixture("venue.html")}, {"LiveRace?meetingId=22334", fixture("live-racing.html")}};
  Follower f(clubProfile(), site.outside);
  f.step();
  EQ(f.data.starts.everyMs, 6u * 60000);  // 5 minutes long, says the page
  EQ(f.data.starts.nextAt, site.now - 106000 + 6 * 60000);  // 1:46 into it
  site.pages["LiveRace?meetingId=22334"] = fixture("live-countdown.html");
  site.now += 5000;
  f.step();
  EQ(f.data.starts.nextAt, site.now + 77000);
  site.setDay(14, 11, 347);
  f.step();
  EQ(f.data.starts.everyMs, 0u);

  // Once qualifying is over there is a break, until the page counts down to the finals.
  FakeSite club;
  std::string& page = club.pages["LiveRace?meetingId=22334"];
  auto last = [&](const char* file) {
    page = changed(changed(fixture(file), "Round 3 (of 4) - Finals", "Round 2 (of 2) - Qualifying"), "Race 5 (of 6)", "Race 3 (of 3)");
  };
  club.pages["venueId=1057"] = fixture("venue.html");
  club.pages["MeetingSummary?meetingId=22334"] = fixture("meeting.html");
  club.pages["listingId=128541"] = fixture("heat-list.html");
  club.pages["listingId=128620"] = fixture("final-list.html");
  last("live-racing.html");
  Follower h(clubProfile(), club.outside);
  h.racer = "Hal Example";
  h.need.set((size_t)View::MyRaces);
  h.step();
  OK(h.data.starts.everyMs > 0);
  page = changed(changed(page, "Green", "Black"), "1:46", "0:00");
  club.now += 30000;
  h.step();
  OK(h.data.phase == Phase::Waiting && h.data.coming && (*h.data.coming)[0].round == "Finals 1");
  EQ(h.data.starts.everyMs, 0u);
  page = changed(changed(fixture("live-countdown.html"), "Qualifying", "Finals"), "Race 3 (of 6)", "Race 1 (of 3)");
  club.now += 30000;
  h.step();
  OK(h.data.starts.everyMs > 0);

  FakeSite track;
  track.pages = {{"/boards/now-next", fixture("now-next.json")},
                 {"/clock", "{\"elapsedMs\":60000,\"durationMs\":300000,\"remainingMs\":240000,\"running\":true}"}};
  Profile p;
  p.source = Source::Rctc;
  p.rctcUrl = "http://10.0.0.2:8080";
  Follower g(p, track.outside);
  track.now = 600000;
  g.step();
  EQ(g.data.starts.nextAt, 600000u - 60000 + 6 * 60000);  // and not when the race's own clock runs out
}

static std::string dayOf(const RaceLog& log, const char* racer = "Alex Example") {
  std::string s;
  if (const DayRaces day = log.day(racer))
    for (const DayRace& r : *day)
      s += r.round + " " + r.className + " " + std::to_string(r.row.pos) + " " + std::to_string(r.row.laps) + (r.note.empty() ? "" : " " + r.note) + "; ";
  return s;
}

// Races whose page won't load aren't lost to the log when there is no card yet.
static void myDayGivesUp() {
  FakeSite site;
  site.pages = {{"venueId=1057", fixture("venue.html")},
                {"LiveRace?meetingId=22334", fixture("live-finished.html")},
                {"MeetingSummary?meetingId=22334", "<a href=\"Listing?listingId=1\">Heat List</a><a href=\"RaceResult?raceId=465402\">Race 3</a>"}};
  Follower f(clubProfile(), site.outside);
  f.racer = "Alex Example";
  f.need.set((size_t)View::MyDay);
  FakeCard card;
  card.in = false;
  RaceLog log(site.outside, card.file);
  auto step = [&] {
    site.now += 6 * 60000;
    f.step();
    log.step(f);
  };
  for (int i = 0; i < 20; i++) step();
  const int asked = site.count("RaceResult?raceId=465402");
  for (int i = 0; i < 5; i++) step();
  EQ(dayOf(log), "");
  site.pages["RaceResult?raceId=465402"] = fixture("race.html");
  site.pages["DriverResult?raceId=465402&driverId=1"] = fixture("driver.html");
  OK(asked >= 10 && site.count("RaceResult?raceId=465402") <= asked + 5);  // the follower asks for the last one too
  card.in = true;
  step();
  EQ(log.added, 1);
  EQ(dayOf(log), "Final 2 MicroB 1 27; ");
  EQ((*log.day("Alex Example"))[0].letter, "B");
}

static void myDay() {
  FakeSite site;
  const std::string race = "<a href=\"RaceResult?raceId=", live = "LiveRace?meetingId=22334", meeting = "MeetingSummary?meetingId=22334",
                    list = "<a href=\"Listing?listingId=1\">Heat List</a>";
  site.pages = {{"venueId=1057", fixture("venue.html")},
                {live, fixture("live-finished.html")},
                {meeting, list + race + "465398\">Race 2</a>" + race + "465400\">Race 1</a>" + race + "465402\">Race 3</a>"},
                {"RaceResult?raceId=465398", changed(fixture("race.html"), "<h4>Finals - Round 2", "<h4>Qualifying - Round 1")},
                {"RaceResult?raceId=465400", changed(fixture("race.html"), "Alex Example", "Someone Else")}};
  Follower f(clubProfile(), site.outside);
  f.racer = "Alex Example";
  FakeCard card;
  card.in = false;
  RaceLog log(site.outside, card.file);
  auto step = [&] {
    site.now += 30000;
    f.step();
    log.step(f);
  };
  for (int i = 0; i < 3; i++) step();
  EQ(dayOf(log), "");  // not one of the screens
  EQ(site.count("RaceResult?raceId=465398"), 0);
  f.need.set((size_t)View::MyDay);
  for (int i = 0; i < 4; i++) step();
  EQ(dayOf(log), "Round 1 MicroB - B Final 1 27; ");  // with no card. The last one's page can't be read yet
  EQ(dayOf(log, "Someone Else"), "");
  site.pages["RaceResult?raceId=465402"] = fixture("race.html");
  for (int i = 0; i < 4; i++) step();
  EQ(dayOf(log), "Round 1 MicroB - B Final 1 27; Final 2 MicroB 1 27; ");
  const int asked = site.count("RaceResult?raceId=465398");
  EQ(asked, 1);
  EQ(site.count("DriverResult"), 0);  // the laps are only for the log
  // Then a card is put in, and the log gets them too.
  site.pages["DriverResult?raceId=465398&driverId=1"] = site.pages["DriverResult?raceId=465402&driverId=1"] = fixture("driver.html");
  card.in = true;
  for (int i = 0; i < 3; i++) step();
  EQ(card.rows().size(), 3u);
  EQ(dayOf(log), "Round 1 MicroB - B Final 1 27; Final 2 MicroB 1 27; ");
  // After a restart they are read again, though they are in the log already.
  {
    Follower g(clubProfile(), site.outside);
    g.racer = f.racer;
    RaceLog again(site.outside, card.file);
    for (int i = 0; i < 4; i++) {
      site.now += 30000;
      g.step();
      again.step(g);
    }
    EQ(dayOf(again), dayOf(log));
    EQ(card.rows().size(), 3u);
  }
  // Another racer's stay out of it.
  f.racer = "Someone Else";
  log.step(f);
  EQ(dayOf(log), "");
  for (int i = 0; i < 4; i++) step();
  EQ(dayOf(log, "Someone Else"), "Final 2 MicroB 1 27; ");
  // Two of one name.
  f.racer = "Bo Sample";
  site.pages["RaceResult?raceId=465398"] = changed(fixture("race.html"), "Alex Example", "Bo Sample");
  site.pages.erase("RaceResult?raceId=465400");
  site.pages.erase("RaceResult?raceId=465402");
  for (int i = 0; i < 4; i++) step();
  EQ(dayOf(log, "Bo Sample"), "Final 2 MicroB 0 0 Two drivers have your name; ");
  site.setDay(14, 11, 347);
  step();
  EQ(dayOf(log, "Bo Sample"), "");
}

static void myDayRctc() {
  FakeSite site;
  site.setDay(23, 11, 356);
  site.pages = {{"/boards/now-next", changed(fixture("now-next.json"), "\"RUNNING\"", "\"STOPPED\"")},
                {"/api/v1/results/500", fixture("race-result.json")}};
  Profile p;
  p.source = Source::Rctc;
  p.rctcUrl = "http://10.0.0.2:8080";
  Follower f(p, site.outside);
  f.racer = "Zoe Example";
  f.need.set((size_t)View::MyDay);
  FakeCard card;
  card.in = false;
  RaceLog log(site.outside, card.file);
  auto step = [&] {
    site.now += 30000;
    f.step();
    log.step(f);
  };
  step();
  EQ(dayOf(log, "Zoe Example"), "Round 1 Stock Buggy 2 3 Did not finish; ");
  step();
  EQ(site.count("/api/v1/results/500"), 1);
  // The next day it is still RCTC's last race. A meeting number left from RC-Results makes no difference.
  p.meetingId = 5;
  Follower g(p, site.outside);
  g.racer = f.racer;
  g.need = f.need;
  RaceLog later(site.outside, card.file);
  g.step();
  later.step(g);
  OK(later.day("Zoe Example") != nullptr);
  site.setDay(24, 11, 357);
  site.now += 30000;
  g.step();
  later.step(g);
  OK(!later.day("Zoe Example"));
  RaceLog fresh(site.outside, card.file);
  fresh.step(g);
  OK(!fresh.day("Zoe Example"));
  site.setDay(23, 11, 356);
  // Run again under the same number, so that result no longer counts.
  site.pages["/boards/now-next"] = "{\"eventId\":7,\"currentRace\":{\"raceId\":500,\"status\":\"RUNNING\"}}";
  step();
  EQ(dayOf(log, "Zoe Example"), "");
}

static void logRctc() {
  setenv("TZ", timeZone("Europe/Berlin").rules, 1);
  tzset();
  FakeSite site;
  site.pages = {{"/boards/now-next", changed(fixture("now-next.json"), "\"RUNNING\"", "\"STOPPED\"")},
                {"/api/v1/results/500", fixture("race-result.json")}};
  Profile p;
  p.source = Source::Rctc;
  p.rctcUrl = "http://10.0.0.2:8080";
  Follower f(p, site.outside);
  f.racer = "Zo\u00eb Example";
  FakeCard card;
  RaceLog log(site.outside, card.file);
  f.step();
  log.step(f);
  EQ(log.problem, "");
  EQ(card.rows().size(), 2u);
  EQ(card.rows()[1], "2026-12-23,15:05,Club Round 3,\"Qualifying, round 1\",Heat 1,Stock Buggy,Zoe Example,4,2,3,3,62.310,20.105,,"
                     "Did not finish,RCTC 500 12 1798034706,21.005,,20.105");
  f.step();
  log.step(f);
  EQ(site.count("/api/v1/results/"), 1);
  setenv("TZ", "UTC0", 1);
  tzset();

  // An answer that isn't a result, or is cut short.
  rctc::ResultReader r("Zoe Example");
  const std::string junk = "{\"error\":\"x\"}", cut = fixture("race-result.json").substr(0, 200);
  r.add(junk.data(), junk.size());
  EQ(r.finishedAt, 0);
  r.add(cut.data(), cut.size());
  EQ(r.found, 0);
}

static void pictures() {
  auto check = [](const std::string& file) {
    size_t at = 0;
    return checkJpg(
        [&](uint8_t* to, size_t n) {
          n = std::min(n, file.size() - std::min(at, file.size()));
          std::copy_n(file.data() + std::min(at, file.size()), n, to);
          at += n;
          return n;
        },
        [&](size_t n) { at += n; });
  };
  auto problem = [&](const char* name) { return check(fixture(name)).problem; };
  OK(problem("wide.jpg") == PictureProblem::None);
  EQ(check(fixture("wide.jpg")).width, 640);
  EQ(check(fixture("wide.jpg")).height, 300);
  OK(problem("small-grey.jpg") == PictureProblem::None);
  OK(problem("progressive.jpg") == PictureProblem::Progressive);
  OK(problem("cmyk.jpg") == PictureProblem::Unsupported);
  OK(problem("too-large.jpg") == PictureProblem::TooLarge);
  OK(problem("meeting.html") == PictureProblem::NotJpg);
  const std::string good = fixture("small-grey.jpg");
  for (size_t n = 0; n < 100; n++) OK(check(good.substr(0, n)).problem == PictureProblem::NotJpg);  // cut short
  for (PictureProblem p : {PictureProblem::NotJpg, PictureProblem::Progressive, PictureProblem::Unsupported, PictureProblem::TooLarge})
    OK(*pictureAdvice(p));
}

int main() {
  pictures();
  text();
  names();
  liveRacing();
  livePhases();
  rcResultsPages();
  listings();
  packedPages();
  damagedPages();
  rctcBoards();
  rctcLists();
  config();
  backups();
  timeZones();
  firmwareFile();
  exampleSettings();
  scheduler();
  breaks();
  breaksInAMeeting();
  weatherScale();
  weatherLog();
  screensPerSource();
  followRcResults();
  raceHeadingSizes();
  rcResultsPace();
  followRcResultsLists();
  followWithoutAMeeting();
  followRctc();
  followRctcLists();
  openPractice();
  followPractice();
  practiceOnScreen();
  myRacesRcResults();
  myRacesBeforeFinalsAreDrawn();
  myRacesMovingUp();
  myRacesBetweenRaces();
  myRacesDuringPractice();
  myRacesTransponders();
  findsTransponders();
  listsClubs();
  myRacesSharedName();
  raceLights();
  myRacesRctc();
  raceResultPages();
  logRcResults();
  logProblems();
  logAfterAnOutage();
  logLateResults();
  logLongDay();
  logRctcQueue();
  logRctc();
  raceTimes();
  raceTimesFollowed();
  myDay();
  myDayGivesUp();
  myDayRctc();
  savedDay();
  savedDayMixUps();
  printf("%d checks, %d failed\n", checks, failures);
  return failures != 0;
}
