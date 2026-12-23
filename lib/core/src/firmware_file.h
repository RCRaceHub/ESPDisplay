#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

// Tells this project's own firmware files from any other, for updating from the memory card.

// Every build holds one of these just after the ESP32's own description of the program.
struct FirmwareMark {
  char magic[16];
  char board[16];  // the screen it is for, as in platformio.ini
  char version[32];
};
#define FIRMWARE_MAGIC "RC-DISPLAY-FW-1"
constexpr size_t kFirmwareMarkAt = 24 + 8 + 256;  // after the headers of the file and its first part, and that description
constexpr size_t kFirmwareHead = kFirmwareMarkAt + sizeof(FirmwareMark);  // bytes needed to know it

struct CardUpdate {
  std::string version;  // on the card
  std::string problem;  // why it can't be installed, empty when it can
};

// `head` is the start of a file of `size` bytes; `room` is how much this display can hold.
CardUpdate checkFirmware(const std::string& head, size_t size, const std::string& board, size_t room);
