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
// The same for installing an update from the memory card.
void requestUpdate();
bool takeUpdateRequest();
// The part of the flash an update was put in, until it's known to work; empty for no update.
void setUpdatedTo(const std::string& slot);
std::string updatedTo();
}  // namespace store
