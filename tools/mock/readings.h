#pragma once
#include <cmath>

#include "weather.h"

// Made-up readings for the simulator and the pictures: a track cooling down through the evening.
inline Reading mockReading(float hoursAgo) {
  float swing = std::cos((3 - hoursAgo) * 3.14159f / 3);
  return {16.2f + 2 * swing + 0.1f * std::sin(9 * hoursAgo), 61 - 7 * swing, 1009 + swing};
}

// As if the sensor had been on for this long. Times before the device started wrap round, as millis() does.
inline WeatherLog mockWeather(uint32_t forMs, uint32_t now) {
  WeatherLog log;
  for (uint32_t ago = forMs; ago > 0; ago -= WeatherLog::kEveryMs) log.add(mockReading(ago / 3.6e6f), now - ago);
  log.add(mockReading(0), now);
  return log;
}
