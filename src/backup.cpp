#include "backup.h"

#include "card.h"

static const char* const kFile = "/rc-display.json";  // the name the settings page gives its download
constexpr size_t kMost = 16 * 1024;

namespace backup {

std::string save(const Config& c) {
  const std::string json = configToJson(c, true);
  card::Mounted sd;
  if (!sd) return card::problem(sd.state);
  return sd.replace(kFile, json) ? "Settings saved to the card" : "Could not write to the card";
}

bool load(const Config& current, Config& out, std::string& message) {
  std::string json;
  {
    card::Mounted sd;
    if (!sd) {
      message = card::problem(sd.state);
      return false;
    }
    if (!sd.read(kFile, json, kMost)) {
      message = "No rc-display.json on the card";
      return false;
    }
  }  // the memory it takes is needed for reading them
  if (!configFromBackup(json, current, out)) {
    message = "rc-display.json is damaged";
    return false;
  }
  return true;
}

}  // namespace backup
