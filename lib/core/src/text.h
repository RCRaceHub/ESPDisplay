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
// "10.89" -> 10890, "0.00" or rubbish -> 0
long secondsToMs(const std::string& s);
std::string formatLap(long ms);    // 18.52, 1:02.40
std::string formatClock(long ms);  // 4:05, 1:02:03
// "Mon, 21 Dec 2026 20:40:00 GMT" -> seconds since 1970, 0 if it isn't one
long long parseHttpDate(const std::string& s);
