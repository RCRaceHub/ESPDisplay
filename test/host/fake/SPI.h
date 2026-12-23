#pragma once
#include "Arduino.h"

#define MSBFIRST 1
#define SPI_MODE0 0

struct SPISettings {
  SPISettings(uint32_t, uint8_t, uint8_t) {}
};

// The parts of Arduino's SPI bus that src/card.cpp uses, with a pretend card on it.
struct FakeSpi {
  bool fitted = false;
  int deafTo = 0;  // the resets it misses first, as some cards do while waking up

  void begin(int, int, int, int) {}
  void beginTransaction(const SPISettings&) {}
  void endTransaction() {}
  uint8_t transfer(uint8_t out);

  int sent = 0;    // bytes of a reset so far
  int answer = 0;  // bytes until the answer, when there is one coming
};
extern FakeSpi SPI;
