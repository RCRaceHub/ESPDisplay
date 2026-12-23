#pragma once
#include <string>

#include "config.h"

// The settings file on the microSD card, WiFi passwords and all: a copy to go back to, or to set up another display with.
namespace backup {
// Says how it went, for the screen.
std::string save(const Config& c);
// False when there is nothing it can use; `message` says why. `out` is then left alone.
bool load(const Config& current, Config& out, std::string& message);
}  // namespace backup
