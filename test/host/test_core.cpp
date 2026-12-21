// Host tests for lib/core. Run with: make test
#include <ArduinoJson.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>

#include "config.h"
#include "follower.h"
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
    for (View v : {View::Clock, View::NowNext, View::Live, View::LastResult}) OK(canShow(s, v));

  Config c = defaultConfig();
  c.profiles[0].views = c.profiles[1].views = {View::LastResult, View::NowNext, View::Clock};
  const Profile &club = c.profiles[0], &rctc = c.profiles[1];
  Snapshot s;
  s.current.title = "Race 1";
  s.live.push_back(Row());
  s.lastResult.push_back(Row());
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
  uint32_t now = 1000;
  tm today{};
  bool timeKnown = true;
  Outside outside{[this](const std::string& url, std::string& body, const char*) {
                    asked.push_back(url);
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

static void followRcResults() {
  FakeSite site;
  site.pages = {{"venueId=1057", fixture("venue.html")},
                {"LiveRace?meetingId=22334", fixture("live-racing.html")},
                {"MeetingSummary?meetingId=22334", fixture("meeting.html")},
                {"raceId=465402", fixture("race.html")}};
  Follower f(clubProfile(), site.outside);
  EQ(f.step(), 5000u);
  EQ(f.status, "");
  OK(f.data.phase == Phase::Racing);
  EQ(site.asked[0], "https://www.rc-results.com/Viewer/Main/VenueMeetings?venueId=1057");
  EQ(site.count("MeetingSummary"), 0);  // no results needed while racing

  // One or two failures keep quiet and keep the data; the third says so, and it recovers.
  auto live = site.pages["LiveRace?meetingId=22334"];
  site.pages.erase("LiveRace?meetingId=22334");
  f.step();
  f.step();
  EQ(f.status, "");
  f.step();
  EQ(f.status, "RC-Results not reachable");
  OK(!f.data.live.empty());
  site.pages["LiveRace?meetingId=22334"] = "<html>new design</html>";
  f.step();
  EQ(f.status, "Can't read the RC-Results page");
  site.pages["LiveRace?meetingId=22334"] = live;
  f.step();
  EQ(f.status, "");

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

  // A new day starts again: yesterday's data goes, and there is no meeting.
  site.setDay(14, 11, 347);
  f.step();
  EQ(f.status, "No meeting on RC-Results today");
  OK(f.data.lastResult.empty());
}

static void followWithoutAMeeting() {
  FakeSite site;
  site.setDay(1, 0, 0);
  Follower f(clubProfile(), site.outside);
  f.step();
  EQ(f.status, "RC-Results not reachable");
  site.pages["venueId=1057"] = fixture("venue.html");
  f.step();
  EQ(f.status, "No meeting on RC-Results today");
  site.now += 119000;
  f.step();
  EQ(site.count("venueId"), 2);
  site.now += 1000;
  f.step();
  EQ(site.count("venueId"), 3);  // every 2 minutes

  FakeSite noTime;
  noTime.timeKnown = false;
  Follower g(clubProfile(), noTime.outside);
  g.step();
  EQ(g.status, "Waiting for the time");
  Follower h(Profile(), noTime.outside);
  h.step();
  EQ(h.status, "Set the club's venue number in the settings");
  EQ(noTime.asked.size(), 1u);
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
  EQ(f.data.live.size(), 3u);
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
  screensPerSource();
  followRcResults();
  followWithoutAMeeting();
  followRctc();
  printf("%d checks, %d failed\n", checks, failures);
  return failures != 0;
}
