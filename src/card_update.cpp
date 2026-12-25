#include "card_update.h"

#include <Arduino.h>
#include <esp_ota_ops.h>

#include <memory>

#include "card.h"
#include "firmware_version.h"  // made by tools/version.py
#include "store.h"

#if defined(BOARD_CYD)
#define BOARD_NAME "cyd"
#endif

static const char* const kFile = "/rc-display.bin";
static constexpr size_t kBlock = 4096;

// The linker puts this section at kFirmwareMarkAt in the file.
extern const FirmwareMark kMark;
__attribute__((section(".rodata_custom_desc"), used)) const FirmwareMark kMark = {FIRMWARE_MAGIC, BOARD_NAME, FIRMWARE_VERSION};

// Arduino asks this at start-up. Without it, any version that gets that far is kept.
extern "C" bool verifyRollbackLater() { return true; }

namespace {

const esp_partition_t* target() { return esp_ota_get_next_update_partition(nullptr); }

CardUpdate check(File& f) {
  if (!f) return {"", "rc-display.bin isn't on the card"};
  std::string head(kFirmwareHead, '\0');
  int n = f.read((uint8_t*)&head[0], head.size());
  head.resize(n > 0 ? n : 0);
  return checkFirmware(head, f.size(), kMark.board, target()->size);
}

// Copies the file to `to` and has the ESP32 check it. Returns the problem, if any.
std::string copy(File& f, const esp_partition_t* to, const std::function<void(int)>& percent) {
  const size_t size = f.size();
  std::unique_ptr<uint8_t[]> block(new uint8_t[kBlock]);
  esp_ota_handle_t ota;
  if (!f.seek(0)) return "Can't read the file";
  if (esp_ota_begin(to, OTA_WITH_SEQUENTIAL_WRITES, &ota) != ESP_OK) return "Can't write to the display's memory";
  int shown = -1;
  for (size_t done = 0; done < size;) {
    if (int now = done * 100 / size; now != shown) percent(shown = now);
    int n = f.read(block.get(), kBlock);
    const char* problem = n <= 0 ? "The card stopped answering"
                          : esp_ota_write(ota, block.get(), n) != ESP_OK ? "Can't write to the display's memory"
                                                                         : nullptr;
    if (problem) {
      esp_ota_abort(ota);
      return problem;
    }
    done += n;
  }
  return esp_ota_end(ota) == ESP_OK ? "" : "The file is damaged. Copy it again";
}

// Returns only when it didn't work.
std::string install(const std::function<void(int)>& percent) {
  const esp_partition_t* to = target();
  {
    card::Mounted sd;
    if (!sd) return card::problem(sd.state);
    File f = sd.files().open(kFile);
    CardUpdate found = check(f);
    std::string problem = !found.problem.empty() ? found.problem : copy(f, to, percent);
    f.close();
    if (!problem.empty()) return problem;
  }
  store::setUpdatedTo(to->label);  // first, so that the next start knows of it either way
  if (esp_ota_set_boot_partition(to) != ESP_OK) {
    store::setUpdatedTo("");
    return "Can't start the new version";
  }
  ESP.restart();
  return "";
}

}  // namespace

namespace update {

std::string version() { return kMark.version; }

CardUpdate find() {
  card::Mounted sd;
  if (!sd) return {"", card::problem(sd.state)};
  File f = sd.files().open(kFile);
  CardUpdate found = check(f);
  f.close();
  return found;
}

void request() {
  works();
  store::requestUpdate();
  ESP.restart();
}

std::vector<std::string> begin(const std::function<void(int)>& progress) {
  if (store::takeUpdateRequest()) {
    std::string problem = install(progress);
    return {"Not updated", problem, "Still on " + version()};
  }
  const std::string to = store::updatedTo();
  if (to.empty()) return {};
  if (to == esp_ota_get_running_partition()->label) return {"Updated", "Now on " + version()};
  // Said again at each start until works(), as nobody may have been watching.
  return {"Update undone", "It stopped early or found no WiFi", "Back on " + version()};
}

void works() {
  static bool told = false;
  if (told) return;
  if (esp_ota_mark_app_valid_cancel_rollback() != ESP_OK) return;  // tried again on the next call
  told = true;
  if (!store::updatedTo().empty()) store::setUpdatedTo("");
}

void tick(bool onWifi, uint32_t now) {
  static bool joined = false;
  static uint32_t joinedAt = 0;
  if (!joined && !onWifi) return;
  if (!joined) joinedAt = now;
  joined = true;
  if (now - joinedAt > 30000) works();
}

}  // namespace update
