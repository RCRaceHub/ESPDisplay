#include "views.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "text.h"

namespace {

constexpr uint32_t kBack = 0x0B0E13u, kPanel = 0x1A2029u, kText = 0xF2F4F7u, kDim = 0x9AA5B4u;
constexpr uint32_t kGreen = 0x27C267u, kAmber = 0xF5A623u, kRed = 0xE5484Du, kBlue = 0x3E7BFAu, kDarkBlue = 0x21407Du,
                   kLine = 0x39424Fu;

// Draws in screen coordinates, shifted into the current band. `u` is 1 on a 240-line screen.
class Canvas {
 public:
  Canvas(LovyanGFX& g, int w, int h, int top) : g(g), w(w), h(h), u(std::min(w / 320.f, h / 240.f)), top_(top) {}

  int px(float v) const { return (int)(v * u + 0.5f); }

  void box(int x, int y, int bw, int bh, uint32_t colour, int radius = 0) {
    if (bw > 0 && bh > 0) g.fillRoundRect(x, y - top_, bw, bh, radius, g.color888(colour >> 16, colour >> 8, colour));
  }

  // From x0, y0 to x1, y1, with round ends.
  void stroke(int x0, int y0, int x1, int y1, float thick, uint32_t colour) {
    float r = thick * u / 2;
    // Skipped in bands it doesn't reach, as smooth lines are slow to draw.
    if (std::max(y0, y1) + r + 1 < top_ || std::min(y0, y1) - r - 1 > top_ + g.height()) return;
    g.drawWideLine(x0, y0 - top_, x1, y1 - top_, r, g.color888(colour >> 16, colour >> 8, colour));
  }

  void ring(int x, int y, int r, uint32_t colour) {
    g.drawCircle(x, y - top_, r, g.color888(colour >> 16, colour >> 8, colour));
  }

  void line(int x0, int y0, int x1, int y1, uint32_t colour) {
    for (int i = 0; i < px(2); i++)
      g.drawLine(x0, y0 - top_ + i, x1, y1 - top_ + i, g.color888(colour >> 16, colour >> 8, colour));
  }

  // `size` is the height of a capital letter at 240 lines. Text wider than `maxW` is cut with "..".
  int text(const std::string& s, int x, int y, float size, uint32_t colour, textdatum_t datum = middle_left,
           int maxW = 0) {
    font(size);
    const std::string t = maxW > 0 ? shorten(s, [&](const std::string& each) { return g.textWidth(each.c_str()) <= maxW; }) : s;
    g.setTextColor(g.color888(colour >> 16, colour >> 8, colour));
    g.setTextDatum(datum);
    g.drawString(t.c_str(), x, y - top_);
    return g.textWidth(t.c_str());
  }

  int width(const std::string& s, float size) {
    font(size);
    return g.textWidth(s.c_str());
  }

  // The largest size up to `size` at which s fits in maxW.
  float fit(const std::string& s, float size, int maxW) {
    int tw = width(s, size);
    return tw > maxW ? size * maxW / tw : size;
  }

  LovyanGFX& g;
  const int w, h;
  const float u;

 private:
  void font(float size) {
    struct F {
      const lgfx::GFXfont* font;
      float cap;
    };
    static const F fonts[] = {{&fonts::FreeSansBold9pt7b, 13}, {&fonts::FreeSansBold12pt7b, 17},
                              {&fonts::FreeSansBold18pt7b, 25}, {&fonts::FreeSansBold24pt7b, 33}};
    float want = size * u;
    const F* f = &fonts[0];
    for (const F& c : fonts)
      if (c.cap <= want + 0.5f) f = &c;
    g.setFont(f->font);
    float scale = want / f->cap;
    g.setTextSize(scale > 0.95f && scale < 1.05f ? 1.f : scale);
  }

  int top_;
};

uint32_t phaseColour(Phase p) {
  switch (p) {
    case Phase::Racing: return kGreen;
    case Phase::Grid: return kAmber;
    case Phase::Stopped: return kRed;
    default: return kBlue;
  }
}

const char* phaseText(const Snapshot& s) {
  switch (s.phase) {
    case Phase::Racing: return "RACING";
    case Phase::Grid: return "ON THE GRID";
    case Phase::Stopped: return "STOPPED";
    case Phase::Waiting:
      if (s.next.empty()) return "LAST ON TRACK";
      return s.clock.direction < 0 ? "STARTS IN" : "UP NEXT";
    default: return "";
  }
}

std::string gapText(const Row& r, bool leader) {
  if (leader) return r.totalMs > 0 ? formatClock(r.totalMs) : "";
  if (r.lapsDown > 0) return "+" + std::to_string(r.lapsDown) + "L";
  return r.gapMs >= 0 ? "+" + formatLap(r.gapMs) : "";
}

int header(Canvas& c, const Frame& f) {
  // Practice needs no meeting, and has a name of its own.
  const Practice* practice = f.view == View::Practice ? f.data->practice.get() : nullptr;
  int hh = c.px(26);
  c.box(0, 0, c.w, hh, kPanel);
  c.box(0, 0, c.px(5), hh, practice && f.data->practising() ? kGreen : phaseColour(f.data->phase));
  int tw = f.time.empty() ? 0 : c.text(f.half.empty() ? f.time : f.time + " " + f.half, c.w - c.px(8), hh / 2, 13, kText, middle_right);
  c.text(practice && !practice->name.empty() ? practice->name : f.data->event, c.px(13), hh / 2, 11, kDim, middle_left, c.w - tw - c.px(30));
  return hh;
}

int strip(Canvas& c, const std::string& text, bool problem) {
  int hh = c.px(22), y = c.h - hh;
  c.box(0, y, c.w, hh, problem ? kAmber : kPanel);
  c.text(text, c.w / 2, y + hh / 2, 10, problem ? 0x000000 : kText, middle_center, c.w - c.px(10));
  return y;
}

int footer(Canvas& c, const Frame& f) { return f.status.empty() ? c.h : strip(c, f.status, true); }

void table(Canvas& c, const std::vector<Row>& rows, int top, int bottom, int maxRows) {
  int rowH = c.px(24);
  int n = std::min<int>(rows.size(), std::max(1, (bottom - top) / rowH));
  if (maxRows > 0) n = std::min(n, maxRows);
  if (n > 0) rowH = std::min((bottom - top) / n, c.px(30));
  bool anyLast = std::any_of(rows.begin(), rows.end(), [](const Row& r) { return r.lastMs > 0; });
  for (int i = 0; i < n; i++) {
    const Row& r = rows[i];
    int y = top + i * rowH, mid = y + rowH / 2;
    if (i % 2 == 0) c.box(0, y, c.w, rowH, kPanel);
    c.text(std::to_string(r.pos), c.px(24), mid, 13, i == 0 ? kGreen : kText, middle_right);
    c.text(r.name, c.px(34), mid, 12, kText, middle_left, c.w - c.px(34 + 176));
    c.text(std::to_string(r.laps), c.w - c.px(142), mid, 13, kText, middle_right);
    long lap = anyLast ? r.lastMs : r.bestMs;
    if (lap > 0) c.text(formatLap(lap), c.w - c.px(74), mid, 12, anyLast ? kText : kDim, middle_right);
    c.text(gapText(r, i == 0), c.w - c.px(6), mid, 12, kDim, middle_right);
  }
}

int tableHead(Canvas& c, const std::vector<Row>& rows, int y) {
  bool anyLast = std::any_of(rows.begin(), rows.end(), [](const Row& r) { return r.lastMs > 0; });
  int mid = y + c.px(8);
  c.text("Laps", c.w - c.px(142), mid, 9, kDim, middle_right);
  c.text(anyLast ? "Last" : "Best", c.w - c.px(74), mid, 9, kDim, middle_right);
  c.text("Gap", c.w - c.px(6), mid, 9, kDim, middle_right);
  return y + c.px(17);
}

void emptyView(Canvas& c, const char* text, int top, int bottom) {
  c.text(text, c.w / 2, (top + bottom) / 2, 14, kDim, middle_center);
}

std::string timePart(const tm& t, const char* format) {
  char b[32];
  strftime(b, sizeof b, format, &t);
  return b;
}

// A dial, with the date beside it.
void analogueClock(Canvas& c, const Frame& f, int top, int bottom) {
  const int r = (bottom - top) / 2 - c.px(8), x = r + c.px(12), y = (top + bottom) / 2;
  // `turn` is a part of the way round from 12, and `from` and `to` are parts of the radius.
  auto hand = [&](float turn, float from, float to, float thick, uint32_t colour) {
    float a = turn * 2 * (float)M_PI, dx = sinf(a) * r, dy = -cosf(a) * r;
    c.stroke(x + lroundf(dx * from), y + lroundf(dy * from), x + lroundf(dx * to), y + lroundf(dy * to), thick, colour);
  };
  for (int i = 0; i < 60; i++)
    if (i % 5 == 0) hand(i / 60.f, i % 15 ? 0.9f : 0.84f, 1, i % 15 ? 3 : 5, kText);
    else hand(i / 60.f, 0.97f, 1, 1.5f, kDim);
  const float minute = f.local.tm_min + f.local.tm_sec / 60.f;
  hand((f.local.tm_hour % 12 + minute / 60) / 12, 0, 0.52f, 8, kText);
  hand(minute / 60, 0, 0.8f, 5, kText);
  hand(f.local.tm_sec / 60.f, -0.15f, 0.88f, 2, kAmber);
  hand(0, 0, 0, 10, kAmber);

  const int left = x + r + c.px(8), room = c.w - left - c.px(8), mid = left + room / 2;
  const std::string day = timePart(f.local, "%A"), month = timePart(f.local, "%B");
  // One size for every day and month, so they don't change size from one to the next.
  const float size = c.fit("Wednesday", 16, room - c.px(6));  // it can come out a little wider than asked
  c.text(day, mid, y - c.px(44), size, kDim, middle_center);
  c.text(std::to_string(f.local.tm_mday), mid, y, 40, kText, middle_center);
  c.text(month, mid, y + c.px(44), size, kDim, middle_center);
}

void clockView(Canvas& c, const Frame& f, int top, int bottom) {
  if (f.analogue && !f.time.empty()) return analogueClock(c, f, top, bottom);
  int mid = (top + bottom) / 2 - c.px(12);
  std::string t = f.time.empty() ? "--:--" : f.time;
  if (f.half.empty()) {
    c.text(t, c.w / 2, mid, c.fit("00:00", 90, c.w - c.px(40)), kText, middle_center);
  } else {
    // The size leaves room for the widest time, so it stays the same all day.
    int gap = c.px(8), halfW = c.width(f.half, 24);
    float size = c.fit("00:00", 90, c.w - c.px(24) - gap - halfW);
    int tw = c.width(t, size), x = (c.w - tw - gap - halfW) / 2;
    c.text(t, x, mid, size, kText, middle_left);
    c.text(f.half, x + tw + gap, mid + c.px(size / 2 - 14), 24, kDim, middle_left);
  }
  if (!f.time.empty()) c.text(timePart(f.local, "%A %e %B"), c.w / 2, bottom - c.px(24), 16, kDim, middle_center);
}

void raceBlock(Canvas& c, const RaceLabel& r, int y, float size) {
  int maxW = c.w - c.px(24);
  std::string main = r.className.empty() ? r.title : r.className;
  c.text(main, c.px(12), y, size, kText, middle_left, maxW);
  std::string sub = r.className.empty() ? r.round : r.title + (r.round.empty() ? "" : "  " + r.round);
  c.text(sub, c.px(12), y + c.px(size / 2 + 13), 11, kDim, middle_left, maxW);
}

void nowNextView(Canvas& c, const Frame& f, int top, int bottom) {
  const Snapshot& s = *f.data;
  if (s.current.empty() && s.next.empty()) return emptyView(c, "No races yet", top, bottom);
  int half = (bottom - top) / 2;
  bool racing = s.phase == Phase::Racing || s.phase == Phase::Stopped;
  const RaceLabel& first = racing || s.next.empty() ? s.current : s.next;
  c.text(phaseText(s), c.px(12), top + c.px(18), 11, phaseColour(s.phase));
  if (s.clock.known && (s.clock.direction != 0 || racing))
    c.text(formatClock(s.clock.at(f.now)), c.w - c.px(10), top + c.px(20), 24, kText, middle_right);
  raceBlock(c, first, top + c.px(50), 20);
  c.box(c.px(12), top + half, c.w - c.px(24), std::max(1, c.px(1)), kLine);
  if (racing && !s.next.empty()) {
    c.text("NEXT", c.px(12), top + half + c.px(18), 11, kBlue);
    raceBlock(c, s.next, top + half + c.px(46), 18);
  } else if (!s.lastResult.empty()) {
    c.text("LAST RACE", c.px(12), top + half + c.px(18), 11, kBlue);
    for (size_t i = 0; i < s.lastResult.size() && i < 3; i++)
      c.text(std::to_string(s.lastResult[i].pos) + "  " + s.lastResult[i].name, c.px(12),
             top + half + c.px(38 + 20 * i), 12, kText, middle_left, c.w - c.px(24));
  }
}

void liveView(Canvas& c, const Frame& f, int top, int bottom) {
  const Snapshot& s = *f.data;
  if (s.current.empty() && s.live.empty()) return emptyView(c, "No race on", top, bottom);
  int right = c.w - c.px(8);
  int tw = 0;
  if (s.clock.known) tw = c.text(formatClock(s.clock.at(f.now)), right, top + c.px(20), 26, phaseColour(s.phase), middle_right);
  int maxW = right - tw - c.px(20);
  std::string main = s.current.className.empty() ? s.current.title : s.current.className;
  c.text(main, c.px(8), top + c.px(13), 14, kText, middle_left, maxW);
  c.text(s.current.title + "  " + phaseText(s), c.px(8), top + c.px(31), 10, kDim, middle_left, maxW);
  int y = top + c.px(42);
  if (s.live.empty()) {
    c.text("Waiting for the first lap", c.w / 2, (y + bottom) / 2, 13, kDim, middle_center);
    return;
  }
  y = tableHead(c, s.live, y);
  table(c, s.live, y, bottom, f.rows);
}

void resultView(Canvas& c, const Frame& f, int top, int bottom) {
  const Snapshot& s = *f.data;
  if (s.lastResult.empty()) return emptyView(c, "No results yet", top, bottom);
  std::string name = s.lastRace.className.empty() ? s.lastRace.title : s.lastRace.className;
  c.text("RESULT", c.px(8), top + c.px(13), 11, kGreen);
  c.text(s.lastRace.title, c.w - c.px(8), top + c.px(13), 11, kDim, middle_right);
  c.text(name, c.px(8), top + c.px(32), 14, kText, middle_left, c.w - c.px(16));
  int y = tableHead(c, s.lastResult, top + c.px(42));
  table(c, s.lastResult, y, bottom, f.rows);
}

// The class that is on track, or up next, in the name its order has. RC-Results calls a race "GT12 - B Final".
std::string baseName(const Table& t) { return t.name.substr(0, t.name.find(", heat ")); }

std::string classShown(const Snapshot& s) {
  bool waiting = s.phase == Phase::Waiting && !s.next.empty();
  const std::string& race = (waiting ? s.next : s.current).className;
  std::string found;  // empty when none has its name
  for (const Table& t : *s.qualifying) {
    std::string name = baseName(t);
    bool same = race.compare(0, name.size(), name) == 0 && (race.size() == name.size() || race[name.size()] == ' ');
    if (same && name.size() > found.size()) found = name;
  }
  return found;
}

void qualifyingView(Canvas& c, const Frame& f, int top, int bottom) {
  const Snapshot& s = *f.data;
  if (!s.qualifying) return emptyView(c, "No qualifying order yet", top, bottom);
  const int y0 = top + c.px(59), rowH = c.px(24);
  int fit = std::max(1, (bottom - y0) / rowH);
  if (f.rows > 0) fit = std::min(fit, f.rows);

  // A page at a time through the class on track, or every class when none has its name.
  const std::string only = classShown(s);
  auto shown = [&](const Table& t) { return only.empty() || baseName(t) == only; };
  auto pagesOf = [&](const Table& t) { return ((int)t.rows.size() + fit - 1) / fit; };
  int pages = 0;
  for (const Table& t : *s.qualifying)
    if (shown(t)) pages += pagesOf(t);
  int page = f.shownMs / kPageMs % pages, left = page;
  const Table* t = nullptr;
  for (const Table& each : *s.qualifying) {
    if (!shown(each)) continue;
    t = &each;
    if (left < pagesOf(each)) break;
    left -= pagesOf(each);
  }

  c.text("QUALIFYING", c.px(8), top + c.px(13), 11, kGreen);
  if (pages > 1)
    c.text(std::to_string(page + 1) + " of " + std::to_string(pages), c.w - c.px(8), top + c.px(13), 11, kDim, middle_right);
  c.text(t->name, c.px(8), top + c.px(32), 14, kText, middle_left, c.w - c.px(16));

  auto any = [&](auto has) { return std::any_of(t->rows.begin(), t->rows.end(), has); };
  bool runs = any([](const Row& r) { return r.totalMs > 0; }), points = any([](const Row& r) { return r.points >= 0; });
  int right = c.w - c.px(6), middle = c.w - c.px(runs ? 112 : 84);
  const char* head = points ? "Points" : runs ? "" : "Laps";
  c.text(head, middle, y0 - c.px(9), 9, kDim, middle_right);
  c.text(runs ? "Best run" : "Best lap", right, y0 - c.px(9), 9, kDim, middle_right);
  for (int i = 0; i < fit && left * fit + i < (int)t->rows.size(); i++) {
    const Row& r = t->rows[left * fit + i];
    int y = y0 + i * rowH, mid = y + rowH / 2;
    if (i % 2 == 0) c.box(0, y, c.w, rowH, kPanel);
    c.text(std::to_string(r.pos), c.px(24), mid, 13, r.pos == 1 ? kGreen : kText, middle_right);
    c.text(r.name, c.px(34), mid, 12, kText, middle_left, middle - c.px(*head ? 34 + 42 : 34));
    if (points && r.points >= 0) c.text(std::to_string(r.points), middle, mid, 13, kText, middle_right);
    if (!points && !runs) c.text(std::to_string(r.laps), middle, mid, 13, kText, middle_right);
    std::string best = runs ? std::to_string(r.laps) + " / " + formatSeconds(r.totalMs) : formatLap(r.bestMs);
    if (runs ? r.totalMs > 0 : r.bestMs > 0) c.text(best, right, mid, 12, kDim, middle_right);
  }
}

void nextDriversView(Canvas& c, const Frame& f, int top, int bottom) {
  const Snapshot& s = *f.data;
  if (s.drivers.empty()) return emptyView(c, "No drivers listed yet", top, bottom);
  const RaceLabel& race = s.driversRace;
  bool cars = std::any_of(s.drivers.begin(), s.drivers.end(), [](const Row& r) { return !r.car.empty(); });
  c.text("NEXT RACE", c.px(8), top + c.px(13), 11, kBlue);
  c.text(race.className.empty() ? "" : race.title, c.w - c.px(8), top + c.px(13), 11, kDim, middle_right);
  int side = c.text(cars ? "Car numbers" : "Grid order", c.w - c.px(8), top + c.px(33), 9, kDim, middle_right);
  c.text(race.className.empty() ? race.title : race.className, c.px(8), top + c.px(32), 14, kText, middle_left,
         c.w - side - c.px(26));

  // One column while they fit, then two, then a page at a time.
  const int y0 = top + c.px(45), rowH = c.px(24), n = s.drivers.size();
  int lines = std::max(1, (bottom - y0) / rowH), columns = n > lines ? 2 : 1, fit = lines * columns;
  int first = f.shownMs / kPageMs % ((n + fit - 1) / fit) * fit;
  int colW = c.w / columns;
  for (int i = 0; i < lines; i += 2) c.box(0, y0 + i * rowH, c.w, rowH, kPanel);
  for (int i = 0; i < fit && first + i < n; i++) {
    const Row& r = s.drivers[first + i];
    int x = i / lines * colW, mid = y0 + i % lines * rowH + rowH / 2;
    c.text(cars ? r.car : std::to_string(r.pos), x + c.px(26), mid, 13, kGreen, middle_right);
    c.text(r.name, x + c.px(36), mid, 12, kText, middle_left, colW - c.px(40));
  }
}

void myRacesView(Canvas& c, const Frame& f, int top, int bottom) {
  const Snapshot& s = *f.data;
  const int n = s.coming ? s.coming->size() : 0, left = c.px(10), right = c.w - c.px(8);
  if (n == 0) return emptyView(c, s.coming ? s.notComing.c_str() : "No races listed yet", top, bottom);
  const std::vector<ComingRace>& races = *s.coming;

  // When the racer is up, in the largest type: it is read from a step or two away.
  int y = top;
  std::string saved;
  if (s.isSaved()) {
    Frame at;
    DisplayOptions options;
    options.twelveHour = f.twelveHour;
    at.setTime(s.savedAt, options);
    saved = "SAVED " + timePart(s.savedAt, "%a %e %b") + ", " + at.time + at.half;
    for (char& ch : saved) ch = toupper((unsigned char)ch);
  }
  if (f.racer.empty()) {
    c.text(saved.empty() ? "RACES TO COME" : saved, left, y + c.px(13), 11, saved.empty() ? kBlue : kAmber);
    c.text("Add your name in the settings to find yours", left, y + c.px(31), 10, kDim, middle_left, right - left);
    y += c.px(44);
  } else {
    const NextRace up = nextRace(s, &f);
    // A warning is worth more of the line than the name.
    const std::string label = !up.check.empty() ? up.check : !saved.empty() ? saved : up.at.empty() ? "YOUR NEXT RACE" : "YOUR NEXT RACE, ABOUT " + up.at;
    const bool warn = !up.check.empty() || !saved.empty();
    int name = !warn && up.at.empty() ? c.w / 2 : right - left - c.width(label, 10) - c.px(8);
    name = name < c.px(24) ? 0 : c.text(f.racer, right, y + c.px(12), 10, kDim, middle_right, name);
    c.text(label, left, y + c.px(12), 10, warn ? kAmber : kBlue, middle_left, right - left - name - c.px(8));
    c.text(up.big, left, y + c.px(34), c.fit(up.big, 20, right - left), up.colour);
    c.text(up.small, left, y + c.px(57), std::max(9.f, c.fit(up.small, 11, right - left - c.px(4))), kDim, middle_left, right - left);
    y += c.px(69);
  }

  // The race on now and the next one stay; the rest take turns below them.
  const int rowH = c.px(24), lines = std::max(3, (bottom - y) / rowH);
  // In saved ones they have been and gone.
  const int fixed = s.isSaved() ? 0 : std::min(n, races[0].onTrack ? 2 : 1), turning = lines - fixed;
  const int pages = std::max(1, (n - fixed + turning - 1) / turning), page = f.shownMs / kPageMs % pages;
  for (int line = 0; line < lines; line++) {
    int i = line < fixed ? line : page * turning + line;
    if (i >= n) break;
    const ComingRace& r = races[i];
    int mid = y + rowH / 2;
    if (r.mine || r.maybe) c.box(0, y, c.w, rowH, r.mine ? kBlue : kDarkBlue);
    else if (line % 2 == 0) c.box(0, y, c.w, rowH, kPanel);
    const char* when = s.isSaved() ? "" : r.onTrack ? "NOW" : i == (races[0].onTrack ? 1 : 0) ? "NEXT" : "";
    c.text(when, left, mid, 10, r.mine ? kText : r.onTrack ? kGreen : kAmber);
    int x = c.px(56);
    x += std::max(c.text(r.title, x, mid, 12, kText), c.px(58)) + c.px(8);
    // The race on now has its clock where the others have their round.
    bool clock = !s.isSaved() && (r.onTrack || (i == 0 && s.clock.direction < 0)) && s.clock.known;
    int end = clock ? c.text(formatClock(s.clock.at(f.now)), right, mid, 13, kText, middle_right)
                    : c.text(r.round, right, mid, 11, r.mine ? kText : kDim, middle_right);
    const int room = right - end - c.px(8) - x;
    c.text(r.className, x, mid, std::max(10.f, c.fit(r.className, 12, room * 19 / 20)), kText, middle_left, room);
    y += rowH;
  }
}

// To the thousandth, as RCTC times them. A lap is worth reading closely in practice.
std::string exactLap(long ms) {
  char b[24];
  if (ms < 60000) snprintf(b, sizeof b, "%ld.%03ld", ms / 1000, ms % 1000);
  else snprintf(b, sizeof b, "%ld:%02ld.%03ld", ms / 60000, ms / 1000 % 60, ms % 1000);
  return b;
}

int practiceRows(Canvas& c, const Frame& f, int y, int bottom) {
  const int fit = std::max(1, (bottom - y) / c.px(24));
  return f.rows > 0 ? std::min(fit, f.rows) : fit;
}

// Part of the list of cars, fastest first, below y.
void practiceTable(Canvas& c, const Frame& f, int y, int bottom, int page) {
  const Practice& p = *f.data->practice;
  const int last = c.w - c.px(80), laps = c.w - c.px(152), right = c.w - c.px(8), rowH = c.px(24);
  c.text("Laps", laps, y + c.px(8), 9, kDim, middle_right);
  c.text("Last", last, y + c.px(8), 9, kDim, middle_right);
  c.text("Best", right, y + c.px(8), 9, kDim, middle_right);
  y += c.px(17);
  const int fit = practiceRows(c, f, y, bottom), n = p.rows.size();
  for (int line = 0; line < fit && page * fit + line < n; line++, y += rowH) {
    const int i = page * fit + line, mid = y + rowH / 2;
    const PracticeRow& r = p.rows[i];
    if (i == p.own) c.box(0, y, c.w, rowH, kBlue);
    else if (line % 2 == 0) c.box(0, y, c.w, rowH, kPanel);
    if (r.bestMs > 0) c.text(std::to_string(i + 1), c.px(24), mid, 13, i == 0 && i != p.own ? kGreen : kText, middle_right);
    c.text(r.name, c.px(34), mid, 12, kText, middle_left, laps - c.px(34 + 34));
    c.text(std::to_string(r.laps), laps, mid, 13, kText, middle_right);
    if (r.lastMs > 0) c.text(formatLap(r.lastMs), last, mid, 12, i == p.own ? kText : kDim, middle_right);
    if (r.bestMs > 0) c.text(formatLap(r.bestMs), right, mid, 12, kText, middle_right);
  }
}

// The racer's own laps, to read between two runs.
void ownPractice(Canvas& c, const Frame& f, int top) {
  const Practice& p = *f.data->practice;
  const PracticeRow& r = p.rows[p.own];
  const int left = c.px(10), right = c.w - c.px(8);
  const std::string label = p.namesake ? "Several cars have your name" : p.running ? "YOUR PRACTICE" : "PRACTICE ENDED";
  const int room = right - left - c.text(label, left, top + c.px(12), 10, p.namesake ? kAmber : kBlue) - c.px(8);
  c.text(f.racer, right, top + c.px(12), 10, kDim, middle_right, std::max(room, c.px(24)));
  c.text("Last lap", left, top + c.px(29), 10, kDim);
  if (r.lastMs > 0) {
    const std::string lap = exactLap(r.lastMs);
    const int x = left + c.text(lap, left, top + c.px(62), c.fit(lap, 36, c.px(170)), kText) + c.px(14);
    const bool best = r.lastMs <= r.bestMs;
    c.text(best ? "Your best" : "+" + exactLap(r.lastMs - r.bestMs), x, top + c.px(53), 16, best ? kGreen : kAmber);
    if (!best) c.text("off your best", x, top + c.px(73), 10, kDim);
  } else {
    c.text("No lap yet", left, top + c.px(62), 24, kText);
  }

  const std::string average = p.averageOf > 0 ? "Best " + std::to_string(p.averageOf) + " avg" : "Average";
  const std::string boxes[][2] = {{"Best lap", r.bestMs > 0 ? exactLap(r.bestMs) : "-"},
                                  {average, r.averageMs > 0 ? exactLap(r.averageMs) : "-"},
                                  {"Laps", std::to_string(r.laps)}};
  const int gap = c.px(4), boxW = (c.w - c.px(12) - 2 * gap) / 3, y = top + c.px(92);
  for (int i = 0; i < 3; i++) {
    const int x = c.px(6) + i * (boxW + gap), inside = boxW - c.px(16);
    c.box(x, y, boxW, c.px(48), kPanel, c.px(5));
    c.text(boxes[i][0], x + c.px(8), y + c.px(13), c.fit(boxes[i][0], 10, inside), kDim);
    c.text(boxes[i][1], x + c.px(8), y + c.px(33), c.fit(boxes[i][1], 16, inside), i == 0 && r.bestMs > 0 ? kGreen : kText);
  }

  std::string place = r.runs > 0 ? "Run " + std::to_string(r.runs) : "";
  if (r.bestMs > 0) place += "   " + std::to_string(p.own + 1) + " of " + std::to_string(p.rows.size()) + " on best lap";
  c.text(place, right, y + c.px(62), 10, kDim, middle_right);
  if (p.namesake) {
    c.text("It changes to whichever does a lap", left, y + c.px(84), 11, kDim, middle_left, right - left);
    return;
  }
  if (p.recent.empty()) return;
  c.text("Recent laps", left, y + c.px(62), 10, kDim);
  const int each = (c.w - c.px(12)) / 5;
  for (size_t i = 0; i < p.recent.size() && i < 5; i++) {
    const std::string lap = p.recent[i] > 0 ? exactLap(p.recent[i]) : "-";
    c.text(lap, c.px(6) + each * i + each / 2, y + c.px(84), c.fit(lap, 12, each - c.px(4)),
           p.recent[i] == 0 ? kDim : p.recent[i] == r.bestMs ? kGreen : kText, middle_center);
  }
}

void practiceView(Canvas& c, const Frame& f, int top, int bottom) {
  if (!f.data->practice) return emptyView(c, "No practice on", top, bottom);
  const Practice& p = *f.data->practice;
  const bool missing = !f.racer.empty() && p.own < 0;
  const int listTop = top + c.px(missing ? 86 : 24);
  const int fit = practiceRows(c, f, listTop + c.px(17), bottom), pages = std::max<int>(1, (p.rows.size() + fit - 1) / fit);
  // The racer's own laps take two turns, then a page of the list has one.
  int turn = f.shownMs / kPageMs;
  if (p.own >= 0) {
    if (turn % 3 < 2) return ownPractice(c, f, top);
    turn /= 3;
  }
  const int left = c.px(10), right = c.w - c.px(8), page = turn % pages;
  if (missing) {
    c.text(p.running ? "YOUR PRACTICE" : "PRACTICE ENDED", left, top + c.px(12), 10, kBlue);
    c.text(f.racer, right, top + c.px(12), 10, kDim, middle_right, c.w / 2);
    c.text(p.running ? "Not timed yet" : "No laps with your name", left, top + c.px(34), 20, kText);
    c.text(p.running ? "Do a lap. If this stays, ask race control" : "Is your full name in the settings, as the", left, top + c.px(57), 10, kDim);
    c.text(p.running ? "to put your name on your transponder" : "club has it?", left, top + c.px(73), 10, kDim);
  } else {
    c.text(p.running ? "PRACTICE" : "PRACTICE ENDED", c.px(8), top + c.px(13), 11, p.running ? kGreen : kBlue);
    if (pages > 1) c.text(std::to_string(page + 1) + " of " + std::to_string(pages), right, top + c.px(13), 11, kDim, middle_right);
  }
  if (p.rows.empty()) return emptyView(c, p.running ? "No named cars yet" : "No named cars", listTop, bottom);
  practiceTable(c, f, listTop, bottom, page);
}

// Roughly, as the total starts with the start and not with the first crossing. 0 when there is none.
long averageLap(const DayRace& r) { return r.row.laps > 0 ? r.row.totalMs / r.row.laps : 0; }

void myDayView(Canvas& c, const Frame& f, int top, int bottom) {
  if (f.racer.empty()) return emptyView(c, "Add your name in the settings", top, bottom);
  if (!f.data->day) return emptyView(c, "No results of yours yet", top, bottom);
  const std::vector<DayRace>& races = *f.data->day;
  const int left = c.px(10), right = c.w - c.px(8);
  // Only laps in the same class compare, so with two the figures are for the one raced last.
  const std::string className = races.back().className;
  bool several = false;
  long best = 0;
  std::vector<long> averages;
  for (const DayRace& r : races) {
    if (r.className != className) {
      several = true;
      continue;
    }
    if (r.row.bestMs > 0 && (best == 0 || r.row.bestMs < best)) best = r.row.bestMs;
    if (averageLap(r) > 0) averages.push_back(averageLap(r));
  }
  const int name = c.text(f.racer, right, top + c.px(12), 10, kDim, middle_right, c.w / 2);
  c.text(className.empty() ? "MY DAY" : "MY DAY  " + className, left, top + c.px(12), 10, kBlue, middle_left, right - left - name - c.px(8));

  // In hundredths, as they are shown, so that the difference is that of the figures beside it.
  auto shown = [](long ms) { return (ms + 5) / 10 * 10; };
  const size_t n = averages.size();
  const long change = n > 1 ? shown(averages[n - 1]) - shown(averages[n - 2]) : 0;
  const std::string by = n < 2 ? "-" : (change > 0 ? "+" : change < 0 ? "-" : "") + formatLap(labs(change));
  const struct {
    const char* label;
    std::string value;
    uint32_t colour;
  } tiles[] = {{"Best lap", best > 0 ? formatLap(best) : "-", best > 0 ? kGreen : kDim},
               {"Last average", n > 0 ? formatLap(averages[n - 1]) : "-", n > 0 ? kText : kDim},
               {"Since race before", by, change < 0 ? kGreen : change > 0 ? kAmber : kDim}};
  const int gap = c.px(6), w = (c.w - 4 * gap) / 3;
  for (int i = 0; i < 3; i++) {
    const int x = gap + i * (w + gap);
    c.box(x, top + c.px(23), w, c.px(46), kPanel, c.px(5));
    c.text(tiles[i].label, x + w / 2, top + c.px(33), c.fit(tiles[i].label, 9, w - c.px(8)), kDim, middle_center);
    c.text(tiles[i].value, x + w / 2, top + c.px(54), c.fit(tiles[i].value, 17, w - c.px(8)), tiles[i].colour, middle_center);
  }

  const int y0 = top + c.px(88), rowH = c.px(24), pos = c.px(several ? 150 : 112), result = c.w - c.px(72);
  const int fit = std::max(1, (bottom - y0) / rowH), pages = ((int)races.size() + fit - 1) / fit;
  const int page = f.shownMs / kPageMs % pages;
  c.text(pages > 1 ? std::to_string(page + 1) + " of " + std::to_string(pages) : "", left, y0 - c.px(9), 9, kDim);
  c.text("Pos", pos, y0 - c.px(9), 9, kDim, middle_right);
  c.text("Laps / time", result, y0 - c.px(9), 9, kDim, middle_right);
  c.text("Best lap", right, y0 - c.px(9), 9, kDim, middle_right);
  for (int i = 0; i < fit && page * fit + i < (int)races.size(); i++) {
    const DayRace& r = races[page * fit + i];
    const int y = y0 + i * rowH, mid = y + rowH / 2;
    if (i % 2 == 0) c.box(0, y, c.w, rowH, kPanel);
    // "B Final 1", or "BF1 GT12" with several classes.
    const size_t space = r.round.rfind(' ');
    const std::string shortened = r.round.substr(0, 1) + (space == std::string::npos ? "" : r.round.substr(space + 1));
    const std::string which = several ? r.letter + shortened + " " + r.className : r.letter + (r.letter.empty() ? "" : " ") + r.round;
    if (r.row.laps == 0) {
      const int noteW = c.text(r.note.empty() ? "No laps" : r.note, right, mid, 11, kDim, middle_right, c.w * 2 / 3);
      c.text(which, left, mid, 12, kText, middle_left, right - left - noteW - c.px(8));
      continue;
    }
    const int room = pos - c.px(26) - left;
    c.text(which, left, mid, std::max(10.f, c.fit(which, 12, room * 19 / 20)), kText, middle_left, room);
    const bool out = r.note == "Did not finish";
    c.text(out ? "DNF" : std::to_string(r.row.pos), pos, mid, out ? 10 : 13, out ? kAmber : r.row.pos == 1 ? kGreen : kText, middle_right);
    const std::string ran = std::to_string(r.row.laps) + " / " + formatSeconds(r.row.totalMs);
    c.text(ran, result, mid, c.fit(ran, 12, result - pos - c.px(10)), kText, middle_right);
    if (r.row.bestMs > 0)
      c.text(formatLap(r.row.bestMs), right, mid, 12, r.row.bestMs == best && r.className == className ? kGreen : kDim, middle_right);
  }
}

std::string number(float v, int decimals) {
  char b[16];
  snprintf(b, sizeof b, "%.*f", decimals, v);
  return strcmp(b, "-0.0") == 0 ? "0.0" : b;
}

// "17:41" at 20:41.
std::string hoursBefore(const Frame& f, int hours) {
  if (f.time.empty()) return std::to_string(hours) + " hours ago";
  Frame then;
  tm t = f.local;
  t.tm_hour = (t.tm_hour + 24 - hours) % 24;
  DisplayOptions options;
  options.twelveHour = !f.half.empty();
  then.setTime(t, options);
  return then.half.empty() ? then.time : then.time + " " + then.half;
}

void temperatureGraph(Canvas& c, const Frame& f, int top, int bottom) {
  const auto& points = f.data->weather->temperatures;
  c.box(c.px(6), top, c.w - c.px(12), bottom - top, kPanel, c.px(5));
  auto cooler = [](const Weather::Point& a, const Weather::Point& b) { return a.celsius < b.celsius; };
  auto ends = std::minmax_element(points.begin(), points.end(), cooler);
  const float lowest = ends.first->celsius, highest = ends.second->celsius;
  const int left = c.px(38), right = c.w - c.px(16), y0 = top + c.px(31), y1 = bottom - c.px(25);
  c.text("Temperature", c.px(14), top + c.px(12), 10, kDim);
  c.text("Low " + number(lowest, 1) + "   High " + number(highest, 1), right, top + c.px(12), 10, kDim, middle_right);
  const Scale scale = temperatureScale(lowest, highest, std::max(2, (y1 - y0) / c.px(15)));
  auto xOf = [&](const Weather::Point& p) {
    float ago = std::min(1.f, (float)(f.now - p.at) / WeatherLog::kHistoryMs);
    return right - (int)((right - left) * ago);
  };
  auto yOf = [&](float v) { return y1 - (int)((y1 - y0) * (v - scale.low) / (scale.high - scale.low) + 0.5f); };
  for (int v = scale.low; v <= scale.high; v += scale.step) {
    c.text(std::to_string(v), left - c.px(6), yOf(v), 10, kDim, middle_right);
    c.box(left, yOf(v), right - left, std::max(1, c.px(1)), kLine);
  }
  for (size_t i = 1; i < points.size(); i++) {
    const auto &a = points[i - 1], &b = points[i];
    if (b.at - a.at > 2 * WeatherLog::kEveryMs) continue;  // the sensor was off
    c.line(xOf(a), yOf(a.celsius), xOf(b), yOf(b.celsius), kGreen);
  }
  int dot = c.px(6);
  c.box(xOf(points.back()) - dot / 2, yOf(points.back().celsius) - dot / 2, dot, dot, kText, dot / 2);
  c.text(hoursBefore(f, 3), left, bottom - c.px(11), 9, kDim);
  c.text("Now", right, bottom - c.px(11), 9, kDim, middle_right);
}

void weatherView(Canvas& c, const Frame& f, int top, int bottom) {
  if (!f.data->weather) {
    int mid = (top + bottom) / 2;
    c.text("No sensor found", c.w / 2, mid - c.px(12), 16, kText, middle_center);
    c.text("Check its lead to the board", c.w / 2, mid + c.px(14), 11, kDim, middle_center);
    return;
  }
  const Reading& r = f.data->weather->now;
  c.text("WEATHER", c.px(8), top + c.px(13), 11, kGreen);
  std::string t = number(r.celsius, 1);
  int mid = top + c.px(50), x = c.px(10);
  x += c.text(t, x, mid, c.fit(t, 42, c.px(112)), kText) + c.px(6);
  // The built-in fonts have no degree sign, so it is drawn.
  int ring = c.px(3);
  c.ring(x + ring, mid - c.px(18), ring, kDim);
  c.text("C", x + 2 * ring + c.px(3), mid - c.px(12), 19, kDim);
  const std::string humidity = number(r.humidity, 0) + "%", pressure = number(r.hPa, 0) + " hPa";
  int right = c.w - c.px(10), labels = right - c.width(pressure, 14) - c.px(6);
  c.text(humidity, right, top + c.px(37), 14, kText, middle_right);
  c.text("Humidity", labels, top + c.px(37), 10, kDim, middle_right);
  c.text(pressure, right, top + c.px(63), 14, kText, middle_right);
  c.text("Pressure", labels, top + c.px(63), 10, kDim, middle_right);
  temperatureGraph(c, f, top + c.px(84), bottom - c.px(6));
}

// Only when there is no picture: App draws the picture itself.
void pictureView(Canvas& c, const Frame& f, int top, int bottom) {
  int y = (top + bottom) / 2 - c.px(12);
  for (size_t i = 0; i < f.noPicture.size(); i++, y += c.px(26))
    c.text(f.noPicture[i], c.w / 2, y, c.fit(f.noPicture[i], i ? 11 : 16, c.w - c.px(20)), i ? kDim : kText, middle_center);
}

int menuTop(int h) { return h * 34 / 240; }
int menuRows(const Menu& m) { return std::max<int>(1, (m.items.size() + m.columns - 1) / m.columns); }

// A list has rows of a fixed height; a grid of tiles fills the screen, to be easy to hit.
int menuRowHeight(int h, const Menu& m) {
  int fill = (h - menuTop(h)) / menuRows(m);
  return m.columns > 1 ? fill : std::min(h * 42 / 240, fill);
}

}  // namespace

// How long until the race after `before` others; 0 when there is no telling or it is any minute.
static int minutesUntil(const Snapshot& s, const ComingRace& race, int before, uint32_t now) {
  if (s.starts.everyMs == 0 || !s.connected || s.isSaved()) return 0;
  // There is a break before the finals, and it can be of any length.
  if (partOf(race) != partOf(s.coming->front())) return 0;
  const int64_t ms = std::max<int32_t>(0, (int32_t)(s.starts.nextAt - now)) + (int64_t)before * s.starts.everyMs;
  return (int)(ms / 60000);  // down, as it is better to be early
}

// "9 minutes", and in fives for more, also down: "25 minutes", "1 h 10 min"
static std::string longFor(int minutes) {
  if (minutes >= 10) minutes = minutes / 5 * 5;
  if (minutes < 60) return std::to_string(minutes) + (minutes == 1 ? " minute" : " minutes");
  return std::to_string(minutes / 60) + " h" + (minutes % 60 ? " " + std::to_string(minutes % 60) + " min" : "");
}

NextRace nextRace(const Snapshot& s, const Frame* at) {
  if (!s.coming) return {"", "", kDim, "", ""};
  int before = 0;
  NextRace ran;
  for (const ComingRace& r : *s.coming) {
    if (!r.mine && (!r.maybe || r.onTrack)) {  // who moved up is driving, not reading this
      if (!r.onTrack) before++;
      continue;
    }
    std::string where = r.title + "  " + r.round + (r.car.empty() ? "" : "  Car " + r.car) +
                        (r.className.empty() ? "" : "  " + r.className);
    const std::string check =
        r.namesake           ? "Two drivers have this name"
        : r.otherTransponder ? "Is this you? Transponder " + std::to_string(r.otherTransponder)
                             : "";
    // There is no telling how many of them have been run since.
    if (s.isSaved()) {
      const std::string about = r.maybe ? "If you move up" : r.onTrack ? "On track when saved" : "Your next when saved";
      NextRace n{r.title + "  " + r.round, check.empty() ? about + (r.car.empty() ? "" : "  Car " + r.car) +
                                                               (r.className.empty() ? "" : "  " + r.className)
                                                         : check, kText, "", ""};
      if (!r.onTrack) return n;
      ran = n;  // it will be over by now, so one after it is of more use
      continue;
    }
    const std::string wait = before == 1 ? "1 race" : std::to_string(before) + " races";
    if (r.maybe) return {before == 0 ? "Next, if you move up" : wait + ", if you move up", where, before == 0 ? kAmber : kText, "", check};
    if (r.onTrack) return {"You're racing now", where, kGreen, "", check};
    const int minutes = at ? minutesUntil(s, r, before, at->now) : 0;
    if (before > 0 && minutes > 0) {
      // The number is what gets called out, so it stays.
      NextRace n{"In about " + longFor(minutes), r.title + "  " + r.round + (r.car.empty() ? "" : "  Car " + r.car) + "  " + wait + " before you",
                 kText, "", check};
      if (!at->time.empty()) {
        Frame then;
        DisplayOptions options;
        options.twelveHour = at->twelveHour;
        tm t = at->local;
        int of = t.tm_hour * 60 + t.tm_min + minutes;
        if (minutes >= 10) of = of / 5 * 5;
        t.tm_hour = of / 60 % 24;
        t.tm_min = of % 60;
        then.setTime(t, options);
        n.at = then.time + then.half;
      }
      return n;
    }
    if (before > 0) return {wait + " before you", where, kText, "", check};
    if (minutes > 1 && s.phase != Phase::Grid) return {"You're next, about " + std::to_string(minutes) + " min", where, kAmber, "", check};
    return {s.phase == Phase::Grid ? "On the grid now" : "You're next", where, kAmber, "", check};
  }
  if (!ran.big.empty()) return ran;
  std::string help = s.racerFound            ? ""
                     : !s.listedAs.empty() ? "Your transponder is listed for " + s.listedAs
                                           : "Is your full name as in the race lists?";
  return {s.notComing, help, kDim, "", ""};
}

std::string shorten(const std::string& s, const std::function<bool(const std::string&)>& fits) {
  if (fits(s)) return s;
  // "2wd Buggy B Final" is no use without its end.
  const size_t final = s.rfind(" Final");
  if (final != std::string::npos && final > 2 && s[final - 2] == ' ') {
    const std::string end = s.substr(final - 2);
    for (size_t n = final - 3; n > 0; n--)
      if (fits(s.substr(0, n) + ".." + end)) return s.substr(0, n) + ".." + end;
  }
  std::string t = s;
  while (!t.empty() && !fits(t + "..")) t.pop_back();
  return t + "..";
}

void Frame::setTime(const tm& t, const DisplayOptions& d) {
  local = t;
  analogue = d.analogueClock;
  twelveHour = d.twelveHour;
  int hour = d.twelveHour ? (t.tm_hour + 11) % 12 + 1 : t.tm_hour;
  char b[24];
  snprintf(b, sizeof b, d.twelveHour ? "%d:%02d" : "%02d:%02d", hour, t.tm_min);
  time = b;
  half = !d.twelveHour ? "" : t.tm_hour < 12 ? "am" : "pm";
}

void drawFrame(LovyanGFX& g, int w, int h, int top, const Frame& f) {
  Canvas c(g, w, h, top);
  c.box(0, 0, w, h, kBack);
  int bottom = footer(c, f);
  int y = header(c, f);
  switch (f.view) {
    case View::Clock: clockView(c, f, y, bottom); break;
    case View::NowNext: nowNextView(c, f, y, bottom); break;
    case View::Live: liveView(c, f, y, bottom); break;
    case View::LastResult: resultView(c, f, y, bottom); break;
    case View::Qualifying: qualifyingView(c, f, y, bottom); break;
    case View::NextDrivers: nextDriversView(c, f, y, bottom); break;
    case View::MyRaces: myRacesView(c, f, y, bottom); break;
    case View::Weather: weatherView(c, f, y, bottom); break;
    case View::Picture: pictureView(c, f, y, bottom); break;
    case View::Practice: practiceView(c, f, y, bottom); break;
    case View::MyDay: myDayView(c, f, y, bottom); break;
  }
}

void drawStrip(LovyanGFX& g, int w, int h, const std::string& text, bool problem) {
  Canvas c(g, w, h, 0);
  strip(c, text, problem);
}

void drawMessage(LovyanGFX& g, int w, int h, int top, const std::vector<std::string>& lines) {
  Canvas c(g, w, h, top);
  c.box(0, 0, w, h, kBack);
  int y = h / 2 - c.px(14 * (int)lines.size());
  for (size_t i = 0; i < lines.size(); i++) {
    float size = c.fit(lines[i], i == 0 ? 18 : 13, w - c.px(20));
    c.text(lines[i], w / 2, y + c.px(i == 0 ? 0 : 8 + 26 * i), size, i == 0 ? kText : kDim, middle_center);
  }
}

void drawMenu(LovyanGFX& g, int w, int h, int top, const Menu& menu) {
  Canvas c(g, w, h, top);
  c.box(0, 0, w, h, kBack);
  const int room = w - c.px(70);
  if (menu.subtitle.empty()) {
    c.text(menu.title, c.px(10), menuTop(h) / 2, 11, kDim, middle_left, room);
  } else {
    c.text(menu.title, c.px(10), c.px(10), c.fit(menu.title, 13, room * 19 / 20), kText, middle_left, room);
    c.text(menu.subtitle, c.px(10), c.px(26), 11, kDim, middle_left, room);
  }
  c.text("Close", w - c.px(10), menuTop(h) / 2, 11, kText, middle_right);
  int rowH = menuRowHeight(h, menu), gap = c.px(4), colW = (w - c.px(12) + gap) / menu.columns;
  for (size_t i = 0; i < menu.items.size(); i++) {
    const MenuItem& item = menu.items[i];
    int x = c.px(6) + colW * (i % menu.columns), y = menuTop(h) + rowH * (i / menu.columns);
    c.box(x, y, colW - gap, rowH - gap, item.selected ? kBlue : kPanel, c.px(5));
    int mid = y + (rowH - gap) / 2, room = colW - gap - c.px(20);
    if (!item.value.empty()) {
      // A long value, such as a profile's name, leaves at least half of the room for the label.
      room -= c.text(item.value, x + colW - gap - c.px(10), mid, 12, item.selected ? kText : kDim, middle_right, room / 2);
      room -= c.px(6);
    }
    c.text(item.text, x + c.px(10), mid, std::max(10.f, c.fit(item.text, 13, room * 19 / 20)), kText, middle_left, room);
  }
  int y = menuTop(h) + rowH * menu.items.size() + c.px(22);
  for (const std::string& note : menu.notes) {
    c.text(note, c.px(10), y, c.fit(note, 11, w - c.px(20)), kDim, middle_left);
    y += c.px(22);
  }
}

std::vector<std::string> connectingLines() { return {"Connecting", "Looking for a saved WiFi network"}; }

std::vector<std::string> setupLines(const std::string& portalName) {
  return {"WiFi setup", "On your phone, join", portalName, "then pick your WiFi"};
}

std::vector<std::string> connectedLines(const std::string& address) {
  return {"Connected", "Change the settings at", address, "Tap the screen for the menu"};
}

std::vector<std::string> installingLines(int percent) {
  return {"Updating " + std::to_string(percent) + "%", "Leave the power on and the card in", "It restarts when it's done"};
}

int menuItemAt(int w, int h, const Menu& menu, int x, int y) {
  if (x < 0 || x >= w || y < menuTop(h)) return -1;
  int row = (y - menuTop(h)) / menuRowHeight(h, menu);
  if (menu.columns > 1) row = std::min(row, menuRows(menu) - 1);  // the odd lines left at the bottom
  size_t i = row * menu.columns + x * menu.columns / w;
  return i < menu.items.size() ? (int)i : -1;
}
