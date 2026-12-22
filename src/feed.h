#pragma once
#include <string>

#include "config.h"
#include "model.h"

// Fetches race data in its own task, so a slow server never holds up the screen or the touch.
namespace feed {
void begin(const Config& c);
void setConfig(const Config& c);  // switches to the active profile and drops the old data
void need(Views views);  // the views that can come up
void get(Snapshot& data, std::string& status);
}  // namespace feed
