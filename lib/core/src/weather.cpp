#include "weather.h"

#include <cmath>

Scale temperatureScale(float min, float max, int lines) {
  Scale s{};
  for (int step : {1, 2, 5, 10, 20, 50, 100}) {
    s = {(int)std::floor(min / step) * step, (int)std::ceil(max / step) * step, step};
    while (s.high - s.low < 4) {  // more room on the side that has less
      if (min - s.low < s.high - max) s.low -= step;
      else s.high += step;
    }
    if (s.high - s.low <= lines * step) break;
  }
  return s;
}

void WeatherLog::add(const Reading& r, uint32_t now) {
  while (!kept_.empty() && now - kept_.front().at > kHistoryMs) kept_.erase(kept_.begin());
  auto w = std::make_shared<Weather>();
  w->now = r;
  w->temperatures = kept_;
  w->temperatures.push_back({now, r.celsius});
  if (kept_.empty() || now - kept_.back().at >= kEveryMs) kept_ = w->temperatures;
  latest_ = w;
}

std::shared_ptr<const Weather> WeatherLog::latest(uint32_t now) {
  if (latest_ && now - latest_->temperatures.back().at > kStaleMs) latest_ = nullptr;
  return latest_;
}
