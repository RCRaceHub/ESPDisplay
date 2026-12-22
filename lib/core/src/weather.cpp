#include "weather.h"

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
