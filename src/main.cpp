#include <Arduino.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <WiFiMulti.h>

#include "board.h"
#include "feed.h"
#include "scheduler.h"
#include "store.h"
#include "views.h"
#include "web.h"

static const char* const kPortalName = "RC-Display-Setup";
static const char* const kHostName = "rc-display";
static const char* const kUkTime = "GMT0BST,M3.5.0/1,M10.5.0";
constexpr int kBandHeight = 40;
constexpr uint32_t kLongPressMs = 800;
constexpr uint32_t kMenuTimeoutMs = 20000;

static Display lcd;
static LGFX_Sprite band(&lcd);
static Config config;
static Scheduler scheduler;
static Snapshot data;
static std::string status;
static bool menuOpen = false;
static uint32_t menuAt = 0;
static uint32_t welcomeUntil = 0;

template <class Draw>
static void show(Draw draw) {
  lcd.startWrite();
  for (int top = 0; top < lcd.height(); top += kBandHeight) {
    draw(band, top);
    band.pushSprite(0, top);
  }
  lcd.endWrite();
}

static void showMessage(const std::vector<std::string>& lines) {
  show([&](LovyanGFX& g, int top) { drawMessage(g, lcd.width(), lcd.height(), top, lines); });
}

static void applyBrightness() { lcd.setBrightness(config.profile().brightness * 255 / 100); }

static bool useConfig(const Config& c) {
  if (!store::save(c)) return false;
  config = c;
  applyBrightness();
  scheduler.reset(millis());
  feed::setConfig(config);
  return true;
}

// Joins a saved network, or opens the setup portal until one works.
static void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(kHostName);
  bool asked = store::takeSetupRequest();
  if (!asked && !config.networks.empty()) {
    showMessage({"Connecting", "Looking for a saved WiFi network"});
    WiFiMulti multi;
    for (auto& n : config.networks) multi.addAP(n.ssid.c_str(), n.password.c_str());
    for (uint32_t start = millis(); millis() - start < 20000;)
      if (multi.run(10000) == WL_CONNECTED) return;
  }
  showMessage({"WiFi setup", "On your phone, join", kPortalName, "then pick your WiFi"});
  WiFiManager portal;
  portal.setTitle("RC display");
  // With networks saved, try them again after a while: the router may just have been slow to start.
  if (!config.networks.empty()) portal.setConfigPortalTimeout(180);
  if (!portal.startConfigPortal(kPortalName)) ESP.restart();
  WifiNetwork joined{WiFi.SSID().c_str(), WiFi.psk().c_str()};
  auto& nets = config.networks;
  for (size_t i = nets.size(); i-- > 0;)
    if (nets[i].ssid == joined.ssid) nets.erase(nets.begin() + i);
  nets.insert(nets.begin(), joined);
  store::save(config);
}

static std::string address() { return std::string("http://") + WiFi.localIP().toString().c_str(); }

static std::vector<MenuItem> menuItems() {
  std::vector<MenuItem> items;
  for (size_t i = 0; i < config.profiles.size(); i++) items.push_back({config.profiles[i].name, i == config.active});
  items.push_back({"WiFi setup", false});
  items.push_back({"Close", false});
  return items;
}

static void chooseMenuItem(int item) {
  menuOpen = false;
  int profiles = config.profiles.size();
  if (item >= 0 && item < profiles) {
    Config c = config;
    c.active = item;
    useConfig(c);
  } else if (item == profiles) {
    store::requestSetup();
    ESP.restart();
  }
}

// A tap steps to the next screen; a long press opens the menu. True when the screen needs redrawing.
static bool handleTouch(uint32_t now) {
  static bool down = false, used = false;
  static uint32_t downAt = 0, lastSeen = 0;
  static int32_t lastY = 0;
  int32_t x, y;
  if (lcd.getTouch(&x, &y)) {
    if (!down) {
      down = true;
      used = false;
      downAt = now;
    }
    lastSeen = now;
    lastY = y;
    if (!menuOpen && !used && now - downAt >= kLongPressMs) {
      used = menuOpen = true;
      menuAt = now;
      return true;
    }
    return false;
  }
  if (!down || now - lastSeen < 60) return false;  // ignore a short gap in a press
  down = false;
  if (used) return false;
  if (menuOpen) chooseMenuItem(menuItemAt(lcd.height(), menuItems().size(), lastY));
  else if (now < welcomeUntil) welcomeUntil = now;
  else scheduler.tap(config.profile(), data, now);
  return true;
}

static void draw(uint32_t now) {
  int w = lcd.width(), h = lcd.height();
  if (menuOpen) {
    std::string title = address() + "  on " + WiFi.SSID().c_str();
    auto items = menuItems();
    show([&](LovyanGFX& g, int top) { drawMenu(g, w, h, top, title, items); });
    return;
  }
  if (now < welcomeUntil) {
    showMessage({"Connected", "Change the settings at", address(), "Hold the screen for the menu"});
    return;
  }
  Frame f;
  f.view = scheduler.pick(config.profile(), data, now);
  f.data = &data;
  f.status = status;
  f.rows = config.profile().rows;
  f.now = now;
  tm t;
  if (getLocalTime(&t, 0)) {
    char b[32];
    strftime(b, sizeof b, "%H:%M", &t);
    f.time = b;
    strftime(b, sizeof b, "%A %e %B", &t);
    f.date = b;
  }
  show([&](LovyanGFX& g, int top) { drawFrame(g, w, h, top, f); });
}

void setup() {
  Serial.begin(115200);
  store::begin();
  config = store::load();
  lcd.init();
  if (lcd.width() < lcd.height()) lcd.setRotation(1);
  applyBrightness();
  band.setColorDepth(16);
  if (!band.createSprite(lcd.width(), kBandHeight)) log_e("No memory for the screen buffer");
  connectWifi();
  configTzTime(kUkTime, "pool.ntp.org", "time.google.com");
  MDNS.begin(kHostName);
  MDNS.addService("http", "tcp", 80);
  web::begin(config, useConfig);
  feed::begin(config);
  scheduler.reset(millis());
  welcomeUntil = millis() + 6000;
}

void loop() {
  static uint32_t drawnAt = 0;
  web::handle();
  uint32_t now = millis();
  bool redraw = handleTouch(now);
  if (menuOpen && now - menuAt > kMenuTimeoutMs) menuOpen = false;
  if (redraw || now - drawnAt >= 250) {
    drawnAt = now;
    feed::get(data, status);
    draw(now);
  }
  delay(5);
}
