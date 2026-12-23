#pragma once
#include "Arduino.h"

// The parts of Arduino's I2C bus that src/sensor.cpp uses, with a pretend BME280 on it.
struct FakeWire {
  uint8_t registers[256] = {};
  int address = -1;       // where the sensor is; -1 = none
  int measuringMs = 8;    // how long it takes over a reading
  int failAfter = -1;     // the lead comes out after this many transfers

  void begin(int, int) {}
  void setTimeOut(uint16_t) {}
  void beginTransmission(uint8_t to);
  size_t write(uint8_t b);
  size_t write(const uint8_t* data, size_t n);
  uint8_t endTransmission(bool stop = true);
  uint8_t requestFrom(uint8_t from, uint8_t n);
  size_t readBytes(uint8_t* data, size_t n);

  uint8_t to = 0, reg = 0;
  int written = 0;
  int errors = 0;         // lines the real one would have logged
  uint32_t doneAt = 0;
};
extern FakeWire Wire;
