#pragma once
#include "config.h"

// Settings kept in flash, so they survive a power cycle.
namespace store {
void begin();
bool isNew();  // nothing has been saved yet
Config load();
bool save(const Config& c);
// Asks for the WiFi setup portal on the next start; takeSetupRequest answers it once.
void requestSetup();
bool takeSetupRequest();
}  // namespace store
