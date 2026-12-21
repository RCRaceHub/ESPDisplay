#include "app.h"

#include <algorithm>

namespace {
constexpr int kBandHeight = 40;
constexpr uint32_t kMenuTimeoutMs = 20000;
// A finger can bounce on this kind of touchscreen, and the next menu has other buttons in the same place.
constexpr uint32_t kSettleMs = 300;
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

Menu App::menu() const {
  if (page_ == Page::Views) return viewMenu(scheduler_);
  return settingsMenu(hooks_.address(), hooks_.network(), config_);
}

void App::open(Page page, uint32_t now) {
  page_ = page;
  openedAt_ = now;
}

void App::chooseView(int item, uint32_t now) {
  int views = menuViews().size();
  if (item == views + 1) return open(Page::Settings, now);
  page_ = Page::None;
  if (item == views) scheduler_.automatic(now);
  else if (item >= 0) scheduler_.choose(menuViews()[item]);
}

void App::chooseSetting(int item, uint32_t now) {
  int profiles = config_.profiles.size();
  if (item == profiles + 1) return open(Page::Views, now);
  page_ = Page::None;
  if (item == profiles) {
    hooks_.setupWifi();
  } else if (item >= 0) {
    Config c = config_;
    c.active = item;
    hooks_.useConfig(c);
  }
}

// A tap opens the menu, or chooses from it.
bool App::touch(bool pressed, int x, int y, uint32_t now) {
  int w = lcd_.width(), h = lcd_.height();
  if (pressed) {
    if (!down_) ignored_ = now - tappedAt_ < kSettleMs;
    down_ = true;
    lastSeen_ = now;
    // The touch chip can report a little past the edge.
    lastX_ = std::min(std::max(x, 0), w - 1);
    lastY_ = std::min(std::max(y, 0), h - 1);
    return false;
  }
  if (!down_ || now - lastSeen_ < 60) return false;  // ignore a short gap in a press
  down_ = false;
  if (ignored_) return false;
  tappedAt_ = now;
  if (page_ == Page::Views) chooseView(menuItemAt(w, h, menu(), lastX_, lastY_), now);
  else if (page_ == Page::Settings) chooseSetting(menuItemAt(w, h, menu(), lastX_, lastY_), now);
  else if (welcoming_) welcoming_ = false;
  else open(Page::Views, now);
  return true;
}

void App::draw(const Snapshot& data, const std::string& status, uint32_t now) {
  int w = lcd_.width(), h = lcd_.height();
  data_ = data;
  if (now - openedAt_ > kMenuTimeoutMs) page_ = Page::None;
  if (page_ != Page::None) {
    Menu m = menu();
    show([&](LovyanGFX& g, int top) { drawMenu(g, w, h, top, m); });
    return;
  }
  if ((int32_t)(welcomeUntil_ - now) <= 0) welcoming_ = false;
  if (welcoming_) {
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
