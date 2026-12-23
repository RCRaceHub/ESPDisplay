#pragma once
#include <LovyanGFX.hpp>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace mock {

// A pretend microSD card for the simulator, the pictures in the manual and the tests: a name on the card, and
// the file on the PC that stands in for it.
struct Card {
  std::map<std::string, std::string> files;

  std::string problem;  // as when it can't be read

  std::function<std::string(const std::vector<const char*>&, const std::function<void(const char*, lgfx::DataWrapper&)>&)> reader() const {
    return [*this](const std::vector<const char*>& names, const std::function<void(const char*, lgfx::DataWrapper&)>& use) {
      if (!problem.empty()) return problem;
      for (const char* name : names) {
        auto found = files.find(name);
        FILE* f = found == files.end() ? nullptr : fopen(found->second.c_str(), "rb");
        if (!f) continue;
        lgfx::DataWrapperT<FILE> file(f);
        use(name, file);
        fclose(f);
        return std::string();
      }
      return std::string();
    };
  }
};

}  // namespace mock
