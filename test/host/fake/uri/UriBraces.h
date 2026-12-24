#pragma once
#include <string>

struct UriBraces {
  explicit UriBraces(const char* uri) : uri(uri) {}
  std::string uri;
};
