#include "app.h"

#include <algorithm>

#include "text.h"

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
    lcd_.waitDMA();  // the board is still sending the band when pushSprite returns, and it's drawn over next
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
  if (page_ == Page::Update) return updateMenu(update_, hooks_.version);
  Menu m = makeMenu(page_, config_, scheduler_, hooks_.address(), hooks_.network());
  if (!outcome_.empty()) m.title = outcome_;
  return m;
}

void App::open(Page page, uint32_t now) {
  page_ = page;
  openedAt_ = now;
  outcome_.clear();
  if (page != Page::Update) return;
  update_ = hooks_.findUpdate();
  waited_ = true;
}

// Counts the menu's times from when it could be seen again.
void App::afterWait(uint32_t now) {
  if (waited_) openedAt_ = tappedAt_ = now;
  waited_ = false;
}

void App::choose(const MenuItem& item, uint32_t now) {
  switch (item.action) {
    case Action::Open: return open((Page)item.arg, now);
    case Action::ShowView:
      scheduler_.choose((View)item.arg);
      shownMs_[item.arg] = 0;  // from the first page
      if (view_ == (View)item.arg) viewSince_ = now;
      return open(Page::None, now);
    case Action::Automatic:
      scheduler_.automatic(now);
      return open(Page::None, now);
    case Action::SetUpWifi:
      open(Page::None, now);
      return hooks_.setupWifi();
    case Action::InstallUpdate: return hooks_.installUpdate();
    case Action::SaveSettings:
    case Action::LoadSettings: {
      const bool saving = item.action == Action::SaveSettings;
      message({saving ? "Saving" : "Loading"});
      std::string outcome = saving ? hooks_.saveToCard() : hooks_.loadFromCard();
      open(Page::Card, now);
      outcome_ = outcome;
      waited_ = true;
      return;
    }
    default: break;
  }
  // The rest change the settings. The menu stays open to show the new value, except for a new profile.
  open(page_, now);
  Config c = config_;
  if (applyChange(c, item) && !hooks_.useConfig(c)) outcome_ = "Could not save that change";
  else if (item.action == Action::UseProfile) open(Page::None, now);
}

// A tap opens the menu, or chooses from it.
bool App::touch(bool pressed, int x, int y, uint32_t now) {
  int w = lcd_.width(), h = lcd_.height();
  afterWait(now);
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
  if (page_ != Page::None) {
    Menu m = menu();
    int item = menuItemAt(w, h, m, lastX_, lastY_);
    if (item >= 0) choose(m.items[item], now);
    else open(Page::None, now);
  } else if (welcoming_) {
    welcoming_ = false;
  } else {
    open(Page::Views, now);
  }
  return true;
}

void App::draw(const Snapshot& data, const std::string& status, uint32_t now) {
  int w = lcd_.width(), h = lcd_.height();
  data_ = data;
  afterWait(now);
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
  if (f.view != view_) {
    shownMs_[(size_t)view_] += (now - viewSince_ + kPageMs - 1) / kPageMs * kPageMs;
    view_ = f.view;
    viewSince_ = now;
  }
  f.shownMs = shownMs_[(size_t)view_] + now - viewSince_;
  f.data = &data_;
  f.status = status;
  f.racer = toAscii(config_.display.racer);
  f.rows = config_.profile().rows;
  f.now = now;
  tm t;
  if (hooks_.localTime(t)) f.setTime(t, config_.display);
  show([&](LovyanGFX& g, int top) { drawFrame(g, w, h, top, f); });
}
