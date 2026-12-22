#pragma once
#include "weather.h"

// A BME280 temperature, humidity and pressure sensor on I2C.
namespace sensor {
void begin(int sda, int scl);
// Takes about 20 ms. False when none answers. It can be plugged in at any time.
bool read(Reading& out);
}  // namespace sensor
