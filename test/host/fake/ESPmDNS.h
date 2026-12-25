#pragma once
#include <string>

struct FakeMdns {
  std::string name;
  bool begin(const char* n) { return name = n, true; }
  void addService(const char*, const char*, int) {}
  void end() { name.clear(); }
};
extern FakeMdns MDNS;
