#include "firmware_file.h"

#include <cstring>

namespace {
template <size_t N>
std::string text(const char (&s)[N]) { return std::string(s, strnlen(s, N)); }
}  // namespace

CardUpdate checkFirmware(const std::string& head, size_t size, const std::string& board, size_t room) {
  FirmwareMark mark;
  // The file for a first install over USB starts with a gap instead of E9, and would not start from here.
  if (head.size() < kFirmwareHead || (uint8_t)head[0] != 0xE9) return {"", "That file isn't an update for this display"};
  memcpy(&mark, head.data() + kFirmwareMarkAt, sizeof mark);
  if (text(mark.magic) != FIRMWARE_MAGIC) return {"", "That file isn't an update for this display"};
  const std::string version = text(mark.version);
  if (text(mark.board) != board) return {version, "That update is for another screen"};
  if (size > room) return {version, "That update is too big for this display"};
  return {version, ""};
}
