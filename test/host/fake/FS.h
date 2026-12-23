#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>

// The parts of Arduino's file system that the device's code uses.
namespace fs {

class File {
 public:
  File() = default;
  File(const std::string* content, size_t failsAt) : content_(content), failsAt_(failsAt) {}
  explicit operator bool() const { return content_; }
  size_t size() const { return content_->size(); }
  bool seek(size_t to) {
    at_ = to;
    return true;
  }
  int read(uint8_t* out, size_t n) {
    if (at_ >= failsAt_) return -1;
    n = std::min(n, content_->size() - at_);
    memcpy(out, content_->data() + at_, n);
    at_ += n;
    return n;
  }
  void close() { content_ = nullptr; }

 private:
  const std::string* content_ = nullptr;
  size_t at_ = 0, failsAt_ = SIZE_MAX;
};

class FS {
 public:
  bool exists(const char* path) { return std::filesystem::exists(std::string(CARD_ROOT) + path); }
  // These files are in memory, for test_update.cpp.
  File open(const char* path) {
    auto f = contents.find(path);
    return f == contents.end() ? File() : File(&f->second, failsAt);
  }
  std::map<std::string, std::string> contents;
  size_t failsAt = SIZE_MAX;  // the card is pulled out there
};
}  // namespace fs
using fs::File;
