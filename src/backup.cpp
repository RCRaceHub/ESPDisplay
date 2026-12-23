#include "backup.h"

#include "card.h"

static const char* const kFile = "/rc-display.json";  // the name the settings page gives its download
constexpr size_t kMost = 16 * 1024;

namespace backup {

std::string save(const Config& c) {
  const std::string json = configToJson(c, true);
  if (json.empty()) return card::problem(card::State::Busy);
  card::Mounted sd;
  if (!sd) return card::problem(sd.state);
  return sd.replace(kFile, json) ? "Settings saved to the card" : "Could not write to the card";
}

Result load(const Config& current, const std::string& joined, Config& out, std::string& message) {
  std::string json;
  {
    card::Mounted sd;
    if (!sd) {
      message = card::problem(sd.state);
      return sd.state == card::State::Missing ? Result::Nothing : Result::Failed;
    }
    if (!sd.read(kFile, json, kMost)) {
      const bool there = sd.files().exists(kFile);
      message = there ? "Can't read rc-display.json" : "No rc-display.json on the card";
      return there ? Result::Failed : Result::Nothing;
    }
  }  // the memory it takes is needed for reading them
  if (configFromBackup(json, current, joined, out)) return Result::Loaded;
  message = "rc-display.json isn't a settings file";
  return Result::Failed;
}

}  // namespace backup
