#pragma once
#include <functional>
#include <memory>
#include <vector>

#include "WebServer.h"
#include "WiFi.h"

// The setup portal. The test says whether somebody uses it.
struct WiFiManager {
  struct Server {
    template <class... Any> void on(Any&&...) {}
    template <class... Any> void send(Any&&...) {}
  };
  std::unique_ptr<Server> server;
  static int opened, timeout;
  static std::function<bool()> used;

  void setTitle(const char*) {}
  void setWebServerCallback(std::function<void()>) {}
  void setMenu(std::vector<const char*>&) {}
  void setConfigPortalTimeout(int seconds) { timeout = seconds; }
  bool startConfigPortal(const char*) { return opened++, used(); }
};
