#pragma once
// Not called update.h: Windows would find it when a library asks for Arduino's Update.h.
#include <functional>
#include <string>
#include <vector>

#include "firmware_file.h"

// Installs a new version from rc-display.bin on the memory card.
//
// It goes in the half of the flash that isn't running, and is only started once all of it is there and correct.
// Until the new version has called works(), a restart for any reason brings back the old one. Settings aren't touched.
namespace update {

std::string version();  // the one running
CardUpdate find();      // looks at the card
void request();         // restarts to install it, as that needs more memory than following a meeting leaves

// Call before joining WiFi. Installs the update if one was asked for, and restarts into it. Returns what to tell
// the user after an update, whether it worked or not; empty for nothing.
std::vector<std::string> begin(const std::function<void(int percent)>& progress);
// This version works, so keep it. Call it before any restart the user asks for, too.
void works();
// Call often. Keeps this version once it has run for 30 seconds since it joined WiFi.
void tick(bool onWifi, uint32_t now);

}  // namespace update
