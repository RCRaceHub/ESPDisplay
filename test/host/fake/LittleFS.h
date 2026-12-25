#pragma once
#include "FS.h"

// The display's flash. It keeps what was written when the power goes, which is just before change number `powerCutAt`.
struct PowerCut {};
struct FakeFlash {
  std::map<std::string, std::string> files;
  int changes = 0, powerCutAt = 0;  // 0 = never
  bool works = true;

  bool begin(bool) { return works; }
  bool exists(const char* path) { return files.count(path) > 0; }
  fs::File open(const char* path, const char* mode) {
    if (mode[0] == 'w') {
      if (!works) return fs::File();
      change();
      files[path].clear();
      return fs::File(&files[path]);
    }
    auto f = files.find(path);
    return f == files.end() ? fs::File() : fs::File(&f->second, SIZE_MAX);
  }
  bool rename(const char* from, const char* to) {
    change();
    if (!exists(from)) return false;
    files[to] = files[from];
    files.erase(from);
    return true;
  }
  bool remove(const char* path) {
    change();
    return files.erase(path) > 0;
  }

 private:
  void change() {
    if (++changes == powerCutAt) throw PowerCut();
  }
};
extern FakeFlash LittleFS;
