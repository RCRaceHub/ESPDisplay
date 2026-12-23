#pragma once
#include <string>

#include "config.h"

// The settings file on the microSD card, WiFi passwords and all: a copy to go back to, or to set up another display with.
namespace backup {

// Says how it went, for the screen.
std::string save(const Config& c);

enum class Result {
  Loaded,
  Nothing,  // no card, or no settings on it
  Failed,
};
// `joined` is the network in use, if any; see configFromBackup. Unless it's Loaded, `message` says why and `out` is left
// alone.
Result load(const Config& current, const std::string& joined, Config& out, std::string& message);

}  // namespace backup
