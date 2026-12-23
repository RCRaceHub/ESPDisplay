#pragma once
#include <filesystem>
#include <string>

namespace fs {
class FS {
 public:
  bool exists(const char* path) { return std::filesystem::exists(std::string(CARD_ROOT) + path); }
};
}  // namespace fs
