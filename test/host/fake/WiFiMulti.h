#pragma once
#include <functional>
#include <string>
#include <vector>

#include "WiFi.h"

// Joins a network when the test says that it is there.
struct WiFiMulti {
  std::vector<std::string> names;
  bool addAP(const char* name, const char*) { return names.push_back(name), true; }
  int run(uint32_t) { return tried(names), WiFi.status(); }
  static std::function<void(const std::vector<std::string>& names)> tried;
};
