#pragma once
#include <string>

std::string trim(const std::string& s);
// The screen fonts are ASCII only: folds accents and dashes, replaces the rest with '?'.
std::string toAscii(const std::string& utf8);
// Strips tags, decodes entities, collapses spaces, folds to ASCII.
std::string htmlText(const std::string& html);
// The text between two markers at or after `from`; moves `from` past the end marker. False if not found.
bool between(const std::string& s, const std::string& open, const std::string& close, size_t& from,
             std::string& out);
// Collects a response as it arrives, with each run of spaces and line breaks as one space and no class="..".
// Those are half of an RC-Results page, and the display has little memory.
class Packed {
 public:
  void add(const char* piece, size_t size);
  std::string text;
  bool noRoom = false;  // it didn't fit in the memory there is, and `text` has been emptied

 private:
  void append(const char* piece, size_t size);
  bool inClass_ = false;
};
// Whether both have the same words, in any order: "Dave Smith" is "SMITH, Dave" but not "Dave Smith Jnr". Both ASCII.
bool sameName(const std::string& a, const std::string& b);
// Whether they have a word in common, other than an initial: "J Smith" and "Dave Smith".
bool sharesWord(const std::string& a, const std::string& b);
// "10.89" -> 10890, "0.00" or rubbish -> 0
long secondsToMs(const std::string& s);
std::string formatLap(long ms);    // 18.52, 1:02.40
std::string formatSeconds(long ms);  // 310.55
std::string formatClock(long ms);  // 4:05, 1:02:03
// "Mon, 21 Dec 2026 20:40:00 GMT" -> seconds since 1970, 0 if it isn't one
long long parseHttpDate(const std::string& s);
// "2026-12-23T14:05:06.123Z" -> the same
long long parseIsoTime(const std::string& s);
