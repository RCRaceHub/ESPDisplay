#include "text.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <vector>

std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

static void appendCodepoint(std::string& out, uint32_t cp) {
  if (cp < 0x80) {
    out += (char)cp;
    return;
  }
  if (cp >= 0xC0 && cp <= 0xFF) {
    static const char* const kLatin[] = {
        "A", "A", "A", "A", "A", "A", "AE", "C", "E", "E", "E", "E", "I", "I", "I", "I",
        "D", "N", "O", "O", "O", "O", "O", "x", "O", "U", "U", "U", "U", "Y", "Th", "ss",
        "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",
        "d", "n", "o", "o", "o", "o", "o", "/", "o", "u", "u", "u", "u", "y", "th", "y"};
    out += kLatin[cp - 0xC0];
    return;
  }
  switch (cp) {
    case 0xA0: out += ' '; return;
    case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: out += '-'; return;
    case 0x2018: case 0x2019: out += '\''; return;
    case 0x201C: case 0x201D: out += '"'; return;
    default: out += '?';
  }
}

std::string toAscii(const std::string& s) {
  std::string out;
  for (size_t i = 0; i < s.size();) {
    unsigned char c = s[i];
    int extra = c < 0x80 ? 0 : c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : -1;
    if (extra < 0 || i + extra >= s.size()) {
      out += '?';
      i++;
      continue;
    }
    uint32_t cp = extra == 0 ? c : c & (0x3F >> extra);
    for (int k = 1; k <= extra; k++) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
    appendCodepoint(out, cp);
    i += extra + 1;
  }
  return out;
}

static std::string decodeEntities(const std::string& s) {
  std::string out;
  for (size_t i = 0; i < s.size(); i++) {
    size_t end = s[i] == '&' ? s.find(';', i) : std::string::npos;
    if (end == std::string::npos || end - i > 8) {
      out += s[i];
      continue;
    }
    std::string e = s.substr(i + 1, end - i - 1);
    if (e == "amp") out += '&';
    else if (e == "lt") out += '<';
    else if (e == "gt") out += '>';
    else if (e == "quot") out += '"';
    else if (e == "apos") out += '\'';
    else if (e == "nbsp") out += ' ';
    else if (e.size() > 1 && e[0] == '#') {
      bool hex = e[1] == 'x' || e[1] == 'X';
      appendCodepoint(out, (uint32_t)strtoul(e.c_str() + (hex ? 2 : 1), nullptr, hex ? 16 : 10));
    } else {
      out += s[i];
      continue;
    }
    i = end;
  }
  return out;
}

std::string htmlText(const std::string& html) {
  std::string bare;
  bool tag = false;
  for (char c : html) {
    if (c == '<') tag = true;
    else if (c == '>' && tag) tag = false;
    else if (!tag) bare += c;
  }
  std::string text = decodeEntities(toAscii(bare));
  std::string out;
  for (char c : text) {
    bool space = c == ' ' || c == '\t' || c == '\r' || c == '\n';
    if (!space) out += c;
    else if (!out.empty() && out.back() != ' ') out += ' ';
  }
  return trim(out);
}

bool between(const std::string& s, const std::string& open, const std::string& close, size_t& from,
             std::string& out) {
  size_t a = s.find(open, from);
  if (a == std::string::npos) return false;
  a += open.size();
  size_t b = s.find(close, a);
  if (b == std::string::npos) return false;
  out = s.substr(a, b - a);
  from = b + close.size();
  return true;
}

void Packed::add(const char* piece, size_t size) {
  if (noRoom) return;
  try {
    append(piece, size);
  } catch (const std::bad_alloc&) {  // unhandled, it restarts the display
    noRoom = true;
    std::string().swap(text);
  }
}

void Packed::append(const char* piece, size_t size) {
  static const std::string kClass = " class=\"";
  constexpr size_t kStep = 4096;
  for (size_t i = 0; i < size; i++) {
    char c = piece[i];
    if (inClass_) {
      inClass_ = c != '"';
      continue;
    }
    if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    if (c == ' ' && !text.empty() && text.back() == ' ') continue;
    if (text.size() == text.capacity() && text.size() >= kStep) {
      // A string doubles when it grows by itself, which takes a larger piece of memory than there may be.
      std::string larger;
      larger.reserve(text.size() + kStep);
      larger = text;
      text.swap(larger);
    }
    text += c;
    if (c == '"' && text.size() >= kClass.size() &&
        text.compare(text.size() - kClass.size(), kClass.size(), kClass) == 0) {
      text.resize(text.size() - kClass.size());
      inClass_ = true;
    }
  }
}

long secondsToMs(const std::string& s) {
  double v = strtod(s.c_str(), nullptr);
  return v > 0 ? (long)(v * 1000 + 0.5) : 0;
}

std::string formatLap(long ms) {
  char b[24];
  long cs = (ms + 5) / 10;
  if (cs < 6000) snprintf(b, sizeof b, "%ld.%02ld", cs / 100, cs % 100);
  else snprintf(b, sizeof b, "%ld:%02ld.%02ld", cs / 6000, cs / 100 % 60, cs % 100);
  return b;
}

std::string formatSeconds(long ms) {
  char b[24];
  snprintf(b, sizeof b, "%ld.%02ld", ms / 1000, ms % 1000 / 10);
  return b;
}

std::string formatClock(long ms) {
  char b[24];
  long s = ms / 1000;
  if (s < 3600) snprintf(b, sizeof b, "%ld:%02ld", s / 60, s % 60);
  else snprintf(b, sizeof b, "%ld:%02ld:%02ld", s / 3600, s / 60 % 60, s % 60);
  return b;
}

static long long sinceEpoch(int y, int m, int d, int hh, int mm, int ss) {
  if (m <= 2) y--;  // days from 1970, counting years from March
  long long era = y / 400, yoe = y - era * 400;
  long long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  long long days = era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
  return days * 86400 + hh * 3600 + mm * 60 + ss;
}

long long parseHttpDate(const std::string& s) {
  static const std::string kMonths = "JanFebMarAprMayJunJulAugSepOctNovDec";
  int d = 0, y = 0, hh = 0, mm = 0, ss = 0;
  char mon[4] = "";
  if (sscanf(s.c_str(), "%*3s, %d %3s %d %d:%d:%d GMT", &d, mon, &y, &hh, &mm, &ss) != 6) return 0;
  size_t at = kMonths.find(mon);
  if (at == std::string::npos || at % 3 != 0 || y < 2024) return 0;
  return sinceEpoch(y, (int)at / 3 + 1, d, hh, mm, ss);
}

long long parseIsoTime(const std::string& s) {
  int y = 0, m = 0, d = 0, hh = 0, mm = 0, ss = 0;
  if (sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d", &y, &m, &d, &hh, &mm, &ss) != 6 || s.back() != 'Z') return 0;
  if (y < 2024 || m < 1 || m > 12) return 0;
  return sinceEpoch(y, m, d, hh, mm, ss);
}

static std::vector<std::string> words(const std::string& s) {
  std::vector<std::string> out(1);
  for (unsigned char c : s) {
    if (isalnum(c)) out.back() += (char)tolower(c);
    else if (c != '\'' && !out.back().empty()) out.emplace_back();  // O'Neil is one word
  }
  if (out.back().empty()) out.pop_back();
  return out;
}

bool sameName(const std::string& a, const std::string& b) {
  auto x = words(a), y = words(b);
  std::sort(x.begin(), x.end());
  std::sort(y.begin(), y.end());
  return !x.empty() && x == y;
}

bool sharesWord(const std::string& a, const std::string& b) {
  const auto x = words(a), y = words(b);
  return std::any_of(x.begin(), x.end(), [&](const std::string& w) {
    return w.size() > 1 && std::find(y.begin(), y.end(), w) != y.end();
  });
}
