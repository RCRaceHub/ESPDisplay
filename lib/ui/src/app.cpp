#include "app.h"

namespace {
constexpr int kBandHeight = 40;
constexpr uint32_t kLongPressMs = 800;
constexpr uint32_t kMenuTimeoutMs = 20000;
}  // namespace

template <class Draw>
void App::show(Draw draw) {
  lcd_.startWrite();
  for (int top = 0; top < lcd_.height(); top += kBandHeight) {
    draw(band_, top);
    band_.pushSprite(0, top);
  }
  lcd_.endWrite();
}

bool App::begin() {
  band_.setColorDepth(16);
  return band_.createSprite(lcd_.width(), kBandHeight) != nullptr;
}

void App::message(const std::vector<std::string>& lines) {
  show([&](LovyanGFX& g, int top) { drawMessage(g, lcd_.width(), lcd_.height(), top, lines); });
}

void App::setConfig(const Config& c, uint32_t now) {
  config_ = c;
  scheduler_.reset(now);
}

std::vector<MenuItem> App::menuItems() const {
  std::vector<MenuItem> items;
  for (size_t i = 0; i < config_.profiles.size(); i++)
    items.push_back({config_.profiles[i].name, i == config_.active});
  items.push_back({"WiFi setup", false});
  items.push_back({"Close", false});
  return items;
}

void App::choose(int item) {
  menuOpen_ = false;
  int profiles = config_.profiles.size();
  if (item >= 0 && item < profiles) {
    Config c = config_;
    c.active = item;
    hooks_.useConfig(c);
  } else if (item == profiles) {
    hooks_.setupWifi();
  }
}

// A tap steps to the next screen; a long press opens the menu.
bool App::touch(bool pressed, int y, uint32_t now) {
  if (pressed) {
    if (!down_) {
      down_ = true;
      used_ = false;
      downAt_ = now;
    }
    lastSeen_ = now;
    lastY_ = y;
    if (!menuOpen_ && !used_ && now - downAt_ >= kLongPressMs) {
      used_ = menuOpen_ = true;
      menuAt_ = now;
      return true;
    }
    return false;
  }
  if (!down_ || now - lastSeen_ < 60) return false;  // ignore a short gap in a press
  down_ = false;
  if (used_) return false;
  if (menuOpen_) choose(menuItemAt(lcd_.height(), menuItems().size(), lastY_));
  else if ((int32_t)(welcomeUntil_ - now) > 0) welcomeUntil_ = now;
  else scheduler_.tap(config_.profile(), data_, now);
  return true;
}

void App::draw(const Snapshot& data, const std::string& status, uint32_t now) {
  int w = lcd_.width(), h = lcd_.height();
  data_ = data;
  if (menuOpen_ && now - menuAt_ > kMenuTimeoutMs) menuOpen_ = false;
  if (menuOpen_) {
    std::string title = hooks_.address() + "  on " + hooks_.network();
    auto items = menuItems();
    show([&](LovyanGFX& g, int top) { drawMenu(g, w, h, top, title, items); });
    return;
  }
  if ((int32_t)(welcomeUntil_ - now) > 0) {
    message(connectedLines(hooks_.address()));
    return;
  }
  Frame f;
  f.view = scheduler_.pick(config_.profile(), data_, now);
  f.data = &data_;
  f.status = status;
  f.rows = config_.profile().rows;
  f.now = now;
  tm t;
  if (hooks_.localTime(t)) {
    char b[32];
    strftime(b, sizeof b, "%H:%M", &t);
    f.time = b;
    strftime(b, sizeof b, "%A %e %B", &t);
    f.date = b;
  }
  show([&](LovyanGFX& g, int top) { drawFrame(g, w, h, top, f); });
}
