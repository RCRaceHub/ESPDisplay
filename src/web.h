#pragma once
#include <functional>

#include "config.h"

// The settings page, for any phone or laptop on the same WiFi.
namespace web {
void begin(const Config& current, std::function<bool(const Config&)> onSave);
void handle();
}  // namespace web
