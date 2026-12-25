#pragma once
#include <LovyanGFX.hpp>

#include "card.h"
#include "led.h"

// As the library has for Arduino's files. No test here has a picture on the card.
namespace lgfx {
template <> struct DataWrapperT<fs::File> : DataWrapper {
  explicit DataWrapperT(fs::File*) {}
  int read(uint8_t*, uint32_t) override { return 0; }
  void skip(int32_t) override {}
  bool seek(uint32_t) override { return false; }
  void close() override {}
  int32_t tell() override { return 0; }
};
}  // namespace lgfx

// A screen in memory for test_main.cpp, instead of a board's.
class Display : public LGFX_Sprite {
 public:
  static inline Display* last = nullptr;
  int touchX = -1, touchY = -1, brightness = -1;  // touchX -1 = not touched

  void init() {
    last = this;
    setColorDepth(16);
    createSprite(320, 240);
  }
  void invertDisplay(bool) {}
  void setBrightness(int b) { brightness = b; }
  bool getTouch(int32_t* x, int32_t* y) {
    if (touchX < 0) return false;
    *x = touchX;
    *y = touchY;
    return true;
  }
};
constexpr int kSensorSda = 1, kSensorScl = 2;
constexpr led::Pins kLed = {3, 4, 5};
constexpr card::Pins kCard = {6, 7, 8, 9};
