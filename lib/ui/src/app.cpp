#include "app.h"

namespace {
constexpr int kBandHeight = 40;
constexpr uint32_t kMenuTimeoutMs = 20000;

const struct {
  View view;
  const char* name;
} kViews[] = {{View::Live, "Live race"},
              {View::NowNext, "Now and next"},
              {View::LastResult, "Last result"},
              {View::Clock, "Clock"}};
constexpr int kViewCount = sizeof kViews / sizeof kViews[0];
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

// The views, then Automatic and Settings.
Menu App::viewMenu() const {
  Menu m{"Choose a screen", 2, {}};
  for (auto& v : kViews) m.items.push_back({v.name, scheduler_.isChosen(v.view)});
  m.items.push_back({"Automatic", scheduler_.isAutomatic()});
  m.items.push_back({"Settings", false});
  return m;
}

// The profiles, then WiFi setup and Back.
Menu App::settingsMenu() const {
  Menu m{hooks_.address() + "  on " + hooks_.network(), 1, {}};
  for (size_t i = 0; i < config_.profiles.size(); i++)
    m.items.push_back({config_.profiles[i].name, i == config_.active});
  m.items.push_back({"WiFi setup", false});
  m.items.push_back({"Back", false});
  return m;
}

void App::open(Page page, uint32_t now) {
  page_ = page;
  openedAt_ = now;
}

void App::chooseView(int item, uint32_t now) {
  if (item == kViewCount + 1) return open(Page::Settings, now);
  page_ = Page::None;
  if (item == kViewCount) scheduler_.automatic(now);
  else if (item >= 0) scheduler_.choose(kViews[item].view);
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
  if (pressed) {
    down_ = true;
    lastSeen_ = now;
    lastX_ = x;
    lastY_ = y;
    return false;
  }
  if (!down_ || now - lastSeen_ < 60) return false;  // ignore a short gap in a press
  down_ = false;
  int w = lcd_.width(), h = lcd_.height();
  if (page_ == Page::Views) chooseView(menuItemAt(w, h, viewMenu(), lastX_, lastY_), now);
  else if (page_ == Page::Settings) chooseSetting(menuItemAt(w, h, settingsMenu(), lastX_, lastY_), now);
  else if ((int32_t)(welcomeUntil_ - now) > 0) welcomeUntil_ = now;
  else open(Page::Views, now);
  return true;
}

void App::draw(const Snapshot& data, const std::string& status, uint32_t now) {
  int w = lcd_.width(), h = lcd_.height();
  data_ = data;
  if (now - openedAt_ > kMenuTimeoutMs) page_ = Page::None;
  if (page_ != Page::None) {
    Menu menu = page_ == Page::Views ? viewMenu() : settingsMenu();
    show([&](LovyanGFX& g, int top) { drawMenu(g, w, h, top, menu); });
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
