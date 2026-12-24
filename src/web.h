#pragma once
#include <functional>

#include "config.h"

// The settings page, for any phone or laptop on the same WiFi.
namespace web {
// `onPictures` is called when a picture on the memory card has been changed.
void begin(const Config& current, std::function<bool(const Config&)> onSave, std::function<void()> onPictures);
void handle();
}  // namespace web
