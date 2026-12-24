#include "race_light.h"

static constexpr Light kAmber = {255, 80, 0}, kRed = {255, 0, 0}, kGreen = {0, 255, 0}, kBlue = {0, 0, 255};

static Light turnLight(const Snapshot& s, uint32_t now) {
  // There is no telling how many of the saved ones have been run since.
  if (!s.coming || s.isSaved()) return {};
  int before = 0;
  for (const ComingRace& r : *s.coming) {
    // As in nextRace in views.cpp: who moved up is driving, not looking at this.
    if (!r.mine && (!r.maybe || r.onTrack)) {
      if (!r.onTrack && ++before > 1) return {};
      continue;
    }
    const bool doubt = !r.mine || r.namesake || r.otherTransponder != 0;
    if (doubt && now / 500 % 2 == 1) return {};
    return r.onTrack ? kGreen : before == 0 ? kRed : kAmber;
  }
  return {};
}

Light raceLight(const Snapshot& s, const DisplayOptions& d, uint32_t now) {
  if (d.led <= 0 || d.racer.empty()) return {};
  const uint32_t at = now % 4000;
  // Dark on both sides of the blue, so that it stands out from the other colour.
  Light l = s.connected || at >= 600 ? turnLight(s, now) : at >= 200 && at < 400 ? kBlue : Light();
  auto dim = [&](uint8_t v) { return (uint8_t)((v * d.led + 99) / 100); };
  return {dim(l.red), dim(l.green), dim(l.blue)};
}
