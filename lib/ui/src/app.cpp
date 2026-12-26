#include "app.h"

#include <algorithm>
#include <cstdlib>

#include "text.h"

namespace {
constexpr int kBandHeight = 40;
constexpr uint32_t kMenuTimeoutMs = 20000;
// A finger can bounce on this kind of touchscreen, and the next menu has other buttons in the same place.
constexpr uint32_t kSettleMs = 300;
// Looking for a card that isn't there holds up touch for a moment. Sooner when somebody is waiting for the picture.
constexpr uint32_t kPictureRetryMs = 60000, kChosenPictureRetryMs = 5000;
// Most displays have no logo, and nobody is waiting for it.
constexpr uint32_t kLogoRetryMs = 5 * 60000;

// Holds the screen while it exists. Drawing can run out of memory halfway, and the screen has to be let go then too.
struct Writing {
  explicit Writing(LovyanGFX& lcd) : lcd(lcd) { lcd.startWrite(); }
  ~Writing() { lcd.endWrite(); }
  LovyanGFX& lcd;
};
}  // namespace

template <class Draw>
void App::show(Draw draw) {
  pictureUp_ = nullptr;
  Writing hold(lcd_);
  for (int top = 0; top < lcd_.height(); top += kBandHeight) {
    draw(band_, top);
    band_.pushSprite(0, top);
    lcd_.waitDMA();  // the board is still sending the band when pushSprite returns, and it's drawn over next
  }
}

bool App::begin() {
  band_.setColorDepth(16);
  return band_.createSprite(lcd_.width(), kBandHeight) != nullptr;
}

void App::message(const std::vector<std::string>& lines) {
  show([&](LovyanGFX& g, int top) { drawMessage(g, lcd_.width(), lcd_.height(), top, lines); });
}

// Draws straight to the screen: decoding it once for every band would take six times as long.
bool App::readPicture(Picture& p, const std::string& drawn) {
  p.found.clear();
  p.busy = p.touched = false;
  p.problem = {"No picture", "Put picture.jpg or logo.jpg on the microSD card"};
  const std::string problem = hooks_.readPicture(p.names, [&](const char* name, lgfx::DataWrapper& file) {
    p.found = name;
    if (drawn == name) {
      p.problem.clear();
      return;
    }
    PictureInfo info = checkJpg([&](uint8_t* to, size_t n) { return (size_t)std::max(0, file.read(to, n)); },
                                [&](size_t n) { file.skip(n); });
    p.problem = {std::string("Can't show ") + (name + 1), pictureAdvice(info.problem)};
    if (info.problem != PictureProblem::None) return;
    // Made smaller to fit, but never larger, which would look rough.
    const int sw = lcd_.width(), sh = lcd_.height();
    const float zoom = std::min({1.f, (float)sw / info.width, (float)sh / info.height});
    const int w = std::min(sw, (int)(info.width * zoom + 0.5f)), h = std::min(sh, (int)(info.height * zoom + 0.5f));
    const int x = (sw - w) / 2, y = (sh - h) / 2;
    // The library only says that it failed, which would pass for a damaged file.
    void* volatile room = malloc(4096);  // volatile, as newer compilers take out one that is only freed
    free(room);
    if (!room) {
      p.busy = true;
      p.problem = {"Busy. Try again in a moment"};
      return;
    }
    file.seek(0);
    p.touched = true;
    lcd_.startWrite();
    if (zoom < 1) lcd_.fillScreen(0);  // a picture made smaller can end up a line short
    lcd_.fillRect(0, 0, sw, y, 0);
    lcd_.fillRect(0, y + h, sw, sh - y - h, 0);
    lcd_.fillRect(0, y, x, h, 0);
    lcd_.fillRect(x + w, y, sw - x - w, h, 0);
    const bool done = lcd_.drawJpg(&file, x, y, w, h, 0, 0, zoom, zoom);
    lcd_.endWrite();
    if (done) p.problem.clear();
    else p.problem[1] = "The file may be damaged";
  });
  if (!problem.empty()) p.problem = {problem};
  return p.problem.empty();
}

bool App::startPicture(const std::string& text) {
  if (!readPicture(logo_)) {
    logo_.problem.clear();  // to try again in the first break
    return false;
  }
  drawStrip(lcd_, lcd_.width(), lcd_.height(), text, false);
  return true;
}

// False when there is none to show, with the reason in picture_.problem.
bool App::showPicture(const std::string& status, uint32_t now) {
  Picture& p = picture_;
  if (pictureUp_ == &p && status == pictureStatus_) return true;
  // Choosing Picture again tries at once.
  if (p.resting(scheduler_.isAutomatic() || p.tookMs > 1000 ? kPictureRetryMs : kChosenPictureRetryMs, now)) return false;
  // The strip covers an older one, so only its going needs the picture again.
  if (pictureUp_ != &p || status.empty()) {
    p.triedAt = now;
    const uint32_t from = lgfx::millis();
    pictureUp_ = readPicture(p) ? &p : nullptr;
    p.tookMs = lgfx::millis() - from;  // seconds, with a failing card
    if (!pictureUp_) return false;
  }
  if (!status.empty()) drawStrip(lcd_, lcd_.width(), lcd_.height(), status, true);
  pictureStatus_ = status;
  return true;
}

// Draws the next logo on the card that can be shown. `drawn` is the one on screen, if nothing covers it. False when
// there is none on screen in the end.
bool App::nextLogo(std::string drawn) {
  std::vector<const char*>& names = logo_.names;
  const uint32_t from = lgfx::millis();
  std::string first;  // round to this one again, and none of them can be shown
  // A card that takes seconds to fail isn't asked for all of them.
  while (lgfx::millis() - from < 1000) {
    const bool shown = readPicture(logo_, drawn);
    if (logo_.found.empty() || logo_.busy) break;  // it's the card, there are none, or it may work later
    while (names.back() != logo_.found) std::rotate(names.begin(), names.begin() + 1, names.end());
    if (shown) return true;
    if (logo_.touched) drawn.clear();
    if (logo_.found == first) break;
    if (first.empty()) first = logo_.found;
  }
  return !drawn.empty();
}

// False when there is none to show.
bool App::showLogo(const std::string& status, uint32_t now) {
  const bool up = pictureUp_ == &logo_, same = up && status == pictureStatus_;
  const bool due = up && now - logo_.triedAt >= logoForMs_ + logo_.tookMs;  // in full, however long it took to draw
  if (same && !due) return true;
  if (!up && logo_.resting(logo_.busy ? kPictureRetryMs : kLogoRetryMs, now)) return false;
  if (!up || due || status.empty()) {
    const std::string before = same ? logoOnScreen_ : "";
    logo_.triedAt = now;
    const uint32_t from = lgfx::millis();
    pictureUp_ = nextLogo(before) ? &logo_ : nullptr;
    logo_.tookMs = lgfx::millis() - from;
    if (!pictureUp_) return false;
    // With only one there is no need to keep looking for others.
    logoForMs_ = !logo_.problem.empty() ? kPictureRetryMs : logo_.found == before ? kLogoRetryMs : config_.profile().dwellSec * 1000;
    if (logo_.problem.empty()) logoOnScreen_ = logo_.found;
  }
  if (!status.empty()) drawStrip(lcd_, lcd_.width(), lcd_.height(), status, true);
  pictureStatus_ = status;
  return true;
}

void App::setConfig(Config c, uint32_t now) {
  config_ = std::move(c);
  pictureUp_ = nullptr;  // it may be the other way up now
  scheduler_.reset(now);
}

void App::picturesChanged() {
  pictureUp_ = nullptr;
  picture_.problem.clear();
  logo_.problem.clear();
}

Views App::needed() const {
  Views n = scheduler_.needed(config_.profile());
  // The LED goes by the same races, whichever screen is up.
  if (config_.display.led > 0 && !config_.display.racer.empty()) {
    n.set((size_t)View::MyRaces);
    if (canShow(config_.profile().source, View::Practice)) n.set((size_t)View::Practice);  // it is off during practice
  }
  return n;
}

Menu App::menu() const {
  if (page_ == Page::Update) return updateMenu(update_, hooks_.version);
  Menu m = makeMenu(page_, config_, scheduler_, hooks_.address(), hooks_.network());
  if (!outcome_.empty()) {
    m.title = outcome_;
    m.subtitle.clear();
  }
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
      pictureUp_ = nullptr;  // choosing the picture again reads the card again
      picture_.problem.clear();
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
  } else if (pictureUp_ == &logo_) {
    scheduler_.reset(now);  // back to the races for a while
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
  data_.picture = !picture_.resting(kPictureRetryMs, now);
  bool picture = scheduler_.inBreak(config_.profile(), data_, !config_.display.racer.empty(), now) &&
                 showLogo(data_.noneToday && data_.connected ? "" : status, now);  // no meeting isn't a problem
  if (picture) {
    scheduler_.rewind(now);  // so that racing starts with the first screen
    f.view = View::Picture;
  } else {
    f.view = scheduler_.pick(config_.profile(), data_, now);
    picture = f.view == View::Picture && showPicture(status, now);
  }
  if (f.view == View::Picture && !picture && scheduler_.isAutomatic()) {
    data_.picture = false;
    f.view = scheduler_.pick(config_.profile(), data_, now);
  }
  if (f.view != view_) {
    shownMs_[(size_t)view_] += (now - viewSince_ + kPageMs - 1) / kPageMs * kPageMs;
    view_ = f.view;
    viewSince_ = now;
  }
  if (picture) return;
  f.noPicture = picture_.problem;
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
