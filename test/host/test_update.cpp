// Runs src/card_update.cpp with a pretend card and flash. Run with: make test
#include "card_update.h"

#include <Arduino.h>
#include <esp_ota_ops.h>

#include <cstdio>
#include <cstring>
#include <utility>

#include "card.h"
#include "store.h"

static int checks = 0, failures = 0;
#define OK(x) \
  do { \
    checks++; \
    if (!(x)) { \
      failures++; \
      printf("test_update.cpp:%d: %s\n", __LINE__, #x); \
    } \
  } while (0)

using Lines = std::vector<std::string>;

FakeEsp ESP;
static fs::FS cardFiles;
static card::State cardState = card::State::Ready;
static const std::string kPath = "/rc-display.bin";

// The flash. A file ending in "end" stands for one with the right checksum.
static const esp_partition_t slots[] = {{1966080, "app0"}, {1966080, "app1"}};
static int running = 0, boots = 0;
static bool open_ = false, canBegin = true, canWrite = true, canKeep = false, canBoot = true, kept = false;
static std::string written, updatedTo;
static bool asked = false;

namespace card {
Mounted::Mounted(uint32_t) : state(cardState) {}
Mounted::~Mounted() {}
fs::FS& Mounted::files() { return cardFiles; }
const char* problem(State) { return "No memory card"; }
}  // namespace card
namespace store {
void requestUpdate() { asked = true; }
bool takeUpdateRequest() { return std::exchange(asked, false); }
void setUpdatedTo(const std::string& slot) { ::updatedTo = slot; }
std::string updatedTo() { return ::updatedTo; }
}  // namespace store

const esp_partition_t* esp_ota_get_running_partition() { return &slots[running]; }
const esp_partition_t* esp_ota_get_next_update_partition(const esp_partition_t*) { return &slots[1 - running]; }
esp_err_t esp_ota_begin(const esp_partition_t* to, size_t, esp_ota_handle_t*) {
  OK(!open_ && to != &slots[running]);
  if (!canBegin) return ESP_FAIL;
  open_ = true;
  written.clear();
  return ESP_OK;
}
esp_err_t esp_ota_write(esp_ota_handle_t, const void* p, size_t n) {
  written.append((const char*)p, n);
  return canWrite ? ESP_OK : ESP_FAIL;
}
esp_err_t esp_ota_end(esp_ota_handle_t) {
  open_ = false;
  return written.size() > 3 && written.substr(written.size() - 3) == "end" ? ESP_OK : ESP_FAIL;
}
esp_err_t esp_ota_abort(esp_ota_handle_t) { return open_ = false, ESP_OK; }
esp_err_t esp_ota_set_boot_partition(const esp_partition_t* to) {
  if (!canBoot) return ESP_FAIL;
  boots = to == &slots[1] ? 1 : 0;
  return ESP_OK;
}
esp_err_t esp_ota_mark_app_valid_cancel_rollback() { return kept = canKeep, canKeep ? ESP_OK : ESP_FAIL; }

static std::string firmware(const char* version = "new") {
  std::string f(100000, 'x');
  FirmwareMark mark = {FIRMWARE_MAGIC, "cyd", ""};
  strcpy(mark.version, version);
  f[0] = (char)0xE9;
  f.replace(kFirmwareMarkAt, sizeof mark, (const char*)&mark, sizeof mark);
  return f + "end";
}

// Starts the display with an update asked for, and returns what it says; empty when it restarts into the update.
static std::vector<int> percents;
static Lines start() {
  percents.clear();
  asked = true;
  try {
    return update::begin([](int p) { percents.push_back(p); });
  } catch (Restart&) {
    return {};
  }
}

static void refuses() {
  OK(update::find().problem == "rc-display.bin isn't on the card");
  auto fails = [&](const char* why) {
    Lines said = start();
    bool ok = said == Lines{"Not updated", why, "Still on old"};
    if (!ok && said.size() > 1) printf("  said: %s\n", said[1].c_str());
    return ok && boots == 0 && updatedTo.empty() && !asked && !open_;
  };
  OK(fails("rc-display.bin isn't on the card") && written.empty());
  cardFiles.contents[kPath] = std::string(100000, 'x');
  OK(!update::find().problem.empty());
  OK(fails("That file isn't an update for this display") && written.empty());
  cardFiles.contents[kPath] = "";
  OK(fails("That file isn't an update for this display"));

  cardFiles.contents[kPath] = firmware();
  OK(update::find().version == "new" && update::find().problem.empty());
  cardState = card::State::Missing;
  OK(update::find().problem == "No memory card");
  OK(fails("No memory card"));
  cardState = card::State::Ready;

  cardFiles.contents[kPath].resize(60000);  // a copy that was cut short
  OK(update::find().problem.empty());
  OK(fails("The file is damaged. Copy it again"));
  cardFiles.contents[kPath] = firmware();
  cardFiles.failsAt = 50000;
  OK(fails("The card stopped answering"));
  cardFiles.failsAt = SIZE_MAX;
  canBegin = false;
  OK(fails("Can't write to the display's memory"));
  canBegin = true;
  canWrite = false;
  OK(fails("Can't write to the display's memory"));
  canWrite = true;
  canBoot = false;
  OK(fails("Can't start the new version"));
  canBoot = true;
}

static void trial() {
  updatedTo = "app0";
  running = 0;
  canKeep = true;
  update::tick(false, 1000);
  update::tick(false, 90000);
  OK(!kept);  // not while it hasn't joined WiFi, however long it runs
  update::tick(true, 100000);
  update::tick(true, 130000);
  OK(!kept);
  canKeep = false;
  update::works();
  OK(!kept && updatedTo == "app0");  // it couldn't be kept, so it's still on trial
  canKeep = true;
  update::tick(false, 131000);  // long enough since it joined, and losing it since doesn't matter
  OK(kept && updatedTo.empty());
}

static void installs() {
  try {
    update::request();
    OK(false);
  } catch (Restart&) {
  }
  OK(asked && kept);  // a version that's in use has to be kept first, or this restart would undo it
  OK(start().empty());
  OK(written == firmware() && boots == 1 && updatedTo == "app1" && !asked);
  OK(percents.size() > 10 && percents.front() == 0 && percents.back() < 100);

  auto next = [] { return update::begin([](int) { OK(false); }); };
  // It didn't work, so the old one is running again. It says so until that has run for a while.
  const Lines undone = {"Update undone", "It stopped early or found no WiFi", "Back on old"};
  OK(next() == undone && next() == undone);

  OK(start().empty());
  running = boots;
  OK(next() == (Lines{"Updated", "Now on old"}));  // "old" is what this test was built as
  OK(updatedTo == "app1");  // until it's known to work
}

int main() {
  refuses();
  trial();
  installs();
  printf("%d checks, %d failed\n", checks, failures);
  return failures != 0;
}
