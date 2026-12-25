#pragma once
#include <string>

#include "Arduino.h"

enum { WL_CONNECTED = 3, WL_DISCONNECTED = 6, WIFI_STA = 1 };
struct FakeWiFi {
  bool up = false;
  std::string name;
  struct Address {
    String toString() const { return "192.168.1.77"; }
  };
  int status() const { return up ? WL_CONNECTED : WL_DISCONNECTED; }
  Address localIP() const { return {}; }
  String SSID() const { return up ? String(name) : String(); }
  String psk() const { return "from the portal"; }
  void mode(int) {}
  void setHostname(const char*) {}
};
extern FakeWiFi WiFi;
