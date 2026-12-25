// Runs src/store.cpp with pretend flash. Run with: make test
#include "store.h"

#include <LittleFS.h>

#include <cstdio>

static int checks = 0, failures = 0;
#define OK(x) \
  do { \
    checks++; \
    if (!(x)) { \
      failures++; \
      printf("test_store.cpp:%d: %s\\n", __LINE__, #x); \
    } \
  } while (0)

FakeFlash LittleFS;

static Config named(const char* racer) {
  Config c = defaultConfig();
  c.networks = {{"track", "secret"}};
  c.display.racer = racer;
  c.display.pin = "2468";
  return c;
}

static void settings() {
  store::begin();
  OK(store::isNew() && store::load().profiles.size() == 2 && store::load().networks.empty());
  OK(store::save(named("Old")) && !store::isNew());
  Config c = store::load();
  OK(c.display.racer == "Old" && c.networks.size() == 1 && c.networks[0].password == "secret" && c.display.pin == "2468");
  OK(LittleFS.files.size() == 1);

  LittleFS.files["/config.json"] = "{\"profiles\":";
  OK(store::load().profiles.size() == 2);  // damaged: the defaults
  OK(!store::isNew());
}

// Whenever the power goes, there are whole settings to start with, the old ones or the new.
static void powerCuts() {
  bool finished = false;
  for (int at = 1; !finished; at++) {
    LittleFS = FakeFlash();
    OK(store::save(named("Old")));
    LittleFS.changes = 0;
    LittleFS.powerCutAt = at;
    try {
      finished = store::save(named("New"));
    } catch (PowerCut&) {
    }
    LittleFS.powerCutAt = 0;
    const std::string racer = store::load().display.racer;
    OK(racer == (finished ? "New" : "Old"));
    OK(store::save(named("Next")) && store::load().display.racer == "Next");  // what was left behind isn't in the way
    OK(at < 10);
  }
}

static void fullFlash() {
  LittleFS = FakeFlash();
  OK(store::save(named("Old")));
  fs::File::room = 100;
  OK(!store::save(named("New")) && !store::saveDay(std::string(200, 'x')));
  fs::File::room = SIZE_MAX;
  OK(store::load().display.racer == "Old" && store::loadDay().empty());
  LittleFS.works = false;
  OK(!store::save(named("New")) && store::load().display.racer == "Old");
}

static void savedDay() {
  LittleFS = FakeFlash();
  OK(store::loadDay().empty() && store::saveDay(""));
  OK(store::saveDay("races") && store::loadDay() == "races");
  OK(store::saveDay("") && store::loadDay().empty() && LittleFS.files.empty());
  LittleFS.files["/day.txt"] = std::string(100000, 'x');
  OK(store::loadDay().size() == 16 * 1024);  // no more than there is memory for
}

static void requests() {
  LittleFS = FakeFlash();
  OK(!store::takeSetupRequest() && !store::takeUpdateRequest());
  store::requestSetup();
  OK(!store::takeUpdateRequest() && store::takeSetupRequest() && !store::takeSetupRequest());  // answered once
  store::requestUpdate();
  OK(!store::takeSetupRequest() && store::takeUpdateRequest() && !store::takeUpdateRequest());
  OK(store::updatedTo().empty());
  store::setUpdatedTo("app1");
  OK(store::updatedTo() == "app1");
  store::setUpdatedTo("");
  OK(store::updatedTo().empty());
}

int main() {
  settings();
  powerCuts();
  fullFlash();
  savedDay();
  requests();
  printf("%d checks, %d failed\n", checks, failures);
  return failures != 0;
}
