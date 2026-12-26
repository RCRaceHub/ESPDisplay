#pragma once
#include <cstdint>
#include <memory>
#include <vector>

// What a sensor on the stand measures. Its readings don't come from the race systems.

struct Reading {
  float celsius = 0;
  float humidity = 0;  // percent
  float hPa = 0;       // at the stand, not adjusted to sea level as forecasts are
};

struct Weather {
  struct Point {
    uint32_t at;  // device millis()
    float celsius;
  };
  Reading now;
  std::vector<Point> temperatures;  // oldest first; the last is `now`
};

// Whole degrees for the side of a graph, with a line every `step`.
struct Scale {
  int low, high, step;
};
// Takes in every temperature from `min` to `max`, in at most `lines` steps (two or more). It covers
// at least 4 degrees, so that a steady temperature looks steady.
Scale temperatureScale(float min, float max, int lines);

// Remembers the last few hours. Lost when the power goes.
class WeatherLog {
 public:
  static constexpr uint32_t kHistoryMs = 3 * 3600 * 1000;
  static constexpr uint32_t kEveryMs = 5 * 60 * 1000;  // between the points it keeps
  static constexpr uint32_t kStaleMs = 30 * 1000;

  void add(const Reading& r, uint32_t now);
  // Null when there has been no reading lately, such as with no sensor fitted.
  std::shared_ptr<const Weather> latest(uint32_t now);

 private:
  std::vector<Weather::Point> kept_;
  std::shared_ptr<const Weather> latest_;
};
