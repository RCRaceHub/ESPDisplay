#include <Arduino.h>
#include <ESPmDNS.h>
#include <FS.h>  // before LovyanGFX, which can read a File only if it knows of them
#include <WiFi.h>
#include <WiFiManager.h>
#include <WiFiMulti.h>

#include <new>

#include "app.h"
#include "backup.h"
#include "board.h"
#include "card.h"
#include "card_update.h"
#include "feed.h"
#include "led.h"
#include "race_light.h"
#include "sensor.h"
#include "store.h"
#include "timekeeping.h"
#include "web.h"

static const char* const kPortalName = "RC-Display-Setup";

static Display lcd;
static Config config;
static WeatherLog weather;

static std::string address() {
  return WiFi.status() == WL_CONNECTED ? std::string("http://") + WiFi.localIP().toString().c_str() : "";
}
static void applyDisplaySettings() {
  lcd.setRotation(config.display.upsideDown ? 3 : 1);  // landscape either way
  lcd.invertDisplay(config.display.invertColours);
  lcd.setBrightness(config.display.brightness * 255 / 100);
  setenv("TZ", timeZone(config.display.timeZone).rules, 1);
  tzset();
}
static void announce() {
  MDNS.begin(config.display.hostName.c_str());
  MDNS.addService("http", "tcp", 80);
}
static bool useConfig(const Config& c);
static std::string loadFromCard();

static std::string readPicture(const std::vector<const char*>& names,
                               const std::function<void(const char*, lgfx::DataWrapper&)>& use) {
  card::Mounted sd;
  if (!sd) return card::problem(sd.state);
  for (const char* name : names) {
    if (sd.size(name) < 0) continue;  // opening one that isn't there fills the log
    File f = sd.files().open(name);
    if (!f || f.isDirectory()) continue;
    lgfx::DataWrapperT<fs::File> file(&f);
    use(name, file);
    f.close();
    break;
  }
  return "";
}

static App app(lcd, {useConfig,
                     [] {
                       update::works();
                       store::requestSetup();
                       ESP.restart();
                     },
                     address, [] { return std::string(WiFi.SSID().c_str()); },
                     timekeeping::now, readPicture,
                     [] { return backup::save(config); }, loadFromCard,
                     update::find, update::request, update::version()});

static bool useConfig(const Config& c) {
  Config next = c, forApp = c, forFeed = c;  // before saving, so that running out of memory can't leave half of it in use
  if (!store::save(c)) return false;
  bool renamed = c.display.hostName != config.display.hostName;
  config = std::move(next);
  applyDisplaySettings();
  app.setConfig(std::move(forApp), millis());
  feed::setConfig(std::move(forFeed));
  if (renamed) {  // the router hears of it after a restart
    MDNS.end();
    announce();
  }
  return true;
}

static std::string loadFromCard() {
  Config c;
  std::string message;
  if (backup::load(config, WiFi.SSID().c_str(), c, message) != backup::Result::Loaded) return message;
  return useConfig(c) ? "Settings loaded from the card" : "Could not save the settings";
}

// A new display takes the settings from a card by itself: its menu can't be used until it has been on WiFi.
static void setUpFromCard() {
  if (!store::isNew()) return;
  Config c;
  std::string message;
  backup::Result result = backup::load(config, "", c, message);
  if (result == backup::Result::Nothing) return;
  if (result == backup::Result::Loaded) {
    config = c;
    applyDisplaySettings();
    if (!config.networks.empty()) store::save(config);  // otherwise the WiFi setup does, when it's done
    app.message({"Settings loaded", "from the memory card"});
  } else {
    app.message({"Settings not loaded", message});
  }
  delay(3000);
}

static uint32_t logoSince = 0;  // when the start-up picture came up; 0 for none

// Joins a saved network, or opens the setup portal until one works. With races saved from before a restart it doesn't
// wait for that: the display shows them, and keeps trying.
static void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(config.display.hostName.c_str());
  bool asked = store::takeSetupRequest();
  if (!asked && !config.networks.empty()) {
    if (app.startPicture(connectingLines()[1])) logoSince = millis();
    else app.message(connectingLines());
    WiFiMulti multi;
    for (auto& n : config.networks) multi.addAP(n.ssid.c_str(), n.password.c_str());
    for (uint32_t start = millis(); millis() - start < 20000;)
      if (multi.run(10000) == WL_CONNECTED) return;
    if (feed::hasSavedDay(config)) return;
  }
  app.message(setupLines(kPortalName));
  WiFiManager portal;
  portal.setTitle("RC display");
  // It can also install firmware, any at all, for whoever joins its open network. These get there first.
  portal.setWebServerCallback([&portal] {
    auto refuse = [&portal] { portal.server->send(404, "text/plain", "Not found"); };
    portal.server->on("/update", refuse);
    portal.server->on("/u", HTTP_POST, refuse, [] {});
  });
  std::vector<const char*> pages = {"wifi", "info", "exit"};
  portal.setMenu(pages);
  // With networks saved, try them again after a while: the router may just have been slow to start.
  if (!config.networks.empty()) portal.setConfigPortalTimeout(180);
  if (!portal.startConfigPortal(kPortalName)) ESP.restart();
  WifiNetwork joined{WiFi.SSID().c_str(), WiFi.psk().c_str()};
  auto& nets = config.networks;
  for (size_t i = nets.size(); i-- > 0;)
    if (nets[i].ssid == joined.ssid) nets.erase(nets.begin() + i);
  nets.insert(nets.begin(), joined);
  if (nets.size() > kMostSaved) nets.resize(kMostSaved);
  store::save(config);
}

void setup() {
  led::begin(kLed);  // first, as it can glow until its pins are set
  Serial.begin(115200);
  store::begin();
  config = store::load();
  lcd.init();
  sensor::begin(kSensorSda, kSensorScl);
  card::begin(kCard);
  applyDisplaySettings();
  if (!app.begin()) log_e("No memory for the screen buffer");
  auto updated = update::begin([](int percent) { app.message(installingLines(percent)); });
  if (!updated.empty()) {
    app.message(updated);
    delay(5000);
  }
  setUpFromCard();
  connectWifi();
  app.setConfig(config, millis());
  timekeeping::begin(timeZone(config.display.timeZone).rules);
  announce();
  web::begin(config, useConfig, [] { app.picturesChanged(); });
  feed::begin(config);
  // Long enough to see the logo, however fast the WiFi is.
  while (logoSince && millis() - logoSince < 3000) web::handle(), delay(5);
  if (WiFi.status() == WL_CONNECTED) app.welcome(millis());
}

static void readSensor(uint32_t now) {
  static uint32_t readAt = now - 10000;
  if (now - readAt < 10000) return;
  readAt = now;
  Reading r;
  if (sensor::read(r)) weather.add(r, now);
}

static void pass() {
  static uint32_t drawnAt = 0;
  static Snapshot data;
  static std::string status;
  web::handle();
  uint32_t now = millis();
  readSensor(now);
  update::tick(WiFi.status() == WL_CONNECTED, now);
  int32_t x = 0, y = 0;
  bool pressed = lcd.getTouch(&x, &y);
  if (app.touch(pressed, x, y, now) || now - drawnAt >= 250) {
    drawnAt = now;
    feed::need(app.needed());
    feed::get(data, status);
    data.weather = weather.latest(now);
    feed::setWeather(data.weather);
    app.draw(data, status, millis());  // later than `now` when a tap has just saved a setting
  }
  led::show(raceLight(data, config.display, now));  // on every pass, for even flashes
}

void loop() {
  try {
    pass();
  } catch (const std::bad_alloc&) {  // unhandled, it restarts the display; the next pass draws it all again
    log_e("Out of memory: %u bytes free", (unsigned)ESP.getFreeHeap());
  }
  delay(5);
}
