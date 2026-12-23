#include "web.h"

#include <WebServer.h>

#include "feed.h"
#include "page.h"

namespace {
WebServer server(80);
const Config* config;
std::function<bool(const Config&)> save;

void sendConfig() {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", configToJson(*config, false).c_str());
}

void putConfig() {
  // Another website open in the same browser can't send this content type here without permission.
  if (!server.header("Content-Type").startsWith("application/json")) {
    server.send(415, "text/plain", "Send JSON");
    return;
  }
  Config c;
  if (!configFromJson(server.arg("plain").c_str(), *config, c)) {
    server.send(400, "text/plain", "That isn't a settings file");
  } else if (!save(c)) {
    server.send(500, "text/plain", "Could not save the settings");
  } else {
    sendConfig();
  }
}

void findDrivers() {
  server.sendHeader("Cache-Control", "no-store");
  if (server.arg("name").length() == 0 || server.arg("name").length() > 60) {
    server.send(400, "text/plain", "Type your name first");
    return;
  }
  server.send(200, "application/json",
              feed::findDrivers(server.arg("name").c_str(), server.arg("venue").toInt(), server.arg("meeting").toInt()).c_str());
}

void findClubs() {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", feed::findClubs().c_str());
}
}  // namespace

namespace web {

void begin(const Config& current, std::function<bool(const Config&)> onSave) {
  config = &current;
  save = onSave;
  static const char* headers[] = {"Content-Type"};
  server.collectHeaders(headers, 1);
  server.on("/", HTTP_GET, [] { server.send_P(200, "text/html; charset=utf-8", kPage); });
  server.on("/api/config", HTTP_GET, sendConfig);
  server.on("/api/config", HTTP_PUT, putConfig);
  server.on("/api/clubs", HTTP_GET, findClubs);
  server.on("/api/drivers", HTTP_GET, findDrivers);
  server.onNotFound([] { server.send(404, "text/plain", "Not found"); });
  server.begin();
}

void handle() { server.handleClient(); }

}  // namespace web
