#pragma once
#include "race_light.h"

namespace led {

struct Pins {
  int red, green, blue;
};

void begin(const Pins& pins);  // off
void show(const Light& light);

}  // namespace led
