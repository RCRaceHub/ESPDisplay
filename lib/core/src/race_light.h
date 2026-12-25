#pragma once
#include "config.h"
#include "model.h"

// The LED, for a racer who isn't looking at the screen.
struct Light {
  uint8_t red = 0, green = 0, blue = 0;
  bool operator==(const Light& o) const { return red == o.red && green == o.green && blue == o.blue; }
};

// Amber with one race before the racer's, red when theirs is next and green while they race, as My races counts them.
// It flashes when My races has a doubt: they may not move up, or it may be somebody else. A short blue flash every
// few seconds says that the connection is lost. After a few minutes of that the colour goes, as the race may be over.
// There is no colour during open practice.
Light raceLight(const Snapshot& s, const DisplayOptions& d, uint32_t now);
