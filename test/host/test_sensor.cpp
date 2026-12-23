// Runs src/sensor.cpp and Bosch's driver against a pretend BME280. Run with: make test
#include <Wire.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "sensor.h"

static int checks = 0, failures = 0;
#define OK(x) \
  do { \
    checks++; \
    if (!(x)) { \
      failures++; \
      printf("test_sensor.cpp:%d: %s\n", __LINE__, #x); \
    } \
  } while (0)

FakeWire Wire;
static uint32_t now = 0;
void delay(uint32_t ms) { now += ms; }

static void put(int reg, int value) {  // low byte first, as the calibration is
  Wire.registers[reg] = value;
  Wire.registers[reg + 1] = value >> 8;
}

// 20-bit pressure and temperature, and 16-bit humidity.
static void measured(uint32_t p, uint32_t t, uint32_t h) {
  const uint8_t bytes[] = {uint8_t(p >> 12), uint8_t(p >> 4), uint8_t(p << 4), uint8_t(t >> 12),
                           uint8_t(t >> 4),  uint8_t(t << 4), uint8_t(h >> 8), uint8_t(h)};
  memcpy(Wire.registers + 0xF7, bytes, sizeof bytes);
}

void FakeWire::beginTransmission(uint8_t a) {
  to = a;
  written = 0;
}

size_t FakeWire::write(uint8_t b) {
  // A register, its value, then more pairs.
  if (written++ % 2 == 0) {
    reg = b;
  } else if (to == address) {
    registers[reg] = b;
    if (reg == 0xE0) {  // reset
      registers[0xF4] = 0;
      measured(0x80000, 0x80000, 0x8000);
    }
    if (reg == 0xF4 && (b & 3) == 1) doneAt = now + measuringMs;
  }
  return 1;
}

size_t FakeWire::write(const uint8_t* data, size_t n) {
  for (size_t i = 0; i < n; i++) write(data[i]);
  return n;
}

uint8_t FakeWire::endTransmission(bool) {
  if (failAfter >= 0 && failAfter-- == 0) address = -1;
  if (to == address) return 0;
  if (written > 0) errors++;
  return 2;
}

uint8_t FakeWire::requestFrom(uint8_t from, uint8_t n) {
  if (from == address) return n;
  errors++;
  return 0;
}

size_t FakeWire::readBytes(uint8_t* data, size_t n) {
  bool measuring = (registers[0xF4] & 3) == 1 && (int32_t)(doneAt - now) > 0;
  registers[0xF3] = measuring ? 8 : 0;
  // The worked example in Bosch's BMP280 datasheet, which has the same temperature and pressure sums.
  if ((registers[0xF4] & 3) == 1 && !measuring) measured(415148, 519888, 30000);
  memcpy(data, registers + reg, n);
  return n;
}

static void fit(int address) {
  Wire = FakeWire();
  Wire.address = address;
  Wire.registers[0xD0] = 0x60;  // a BME280
  const int t[] = {27504, 26435, -1000}, p[] = {36477, -10685, 3024, 2855, 140, -7, 15500, -14600, 6000};
  for (int i = 0; i < 3; i++) put(0x88 + 2 * i, t[i]);
  for (int i = 0; i < 9; i++) put(0x8E + 2 * i, p[i]);
  const uint8_t h[] = {0x72, 0x01, 0, 0x13, 0x29, 0x03, 0x1E};
  Wire.registers[0xA1] = 75;
  memcpy(Wire.registers + 0xE1, h, sizeof h);
}

static bool right(const Reading& r) {
  return std::fabs(r.celsius - 25.08f) < 0.01f && std::fabs(r.hPa - 1006.53f) < 0.01f && r.humidity > 0 && r.humidity < 100;
}

int main() {
  Reading r;
  sensor::begin(27, 22);
  OK(!sensor::read(r));  // none fitted
  OK(Wire.errors == 0);  // it looks every 10 seconds, so it mustn't fill the log
  for (int address : {0x76, 0x77}) {
    fit(address);
    r = Reading();
    OK(sensor::read(r) && right(r));
  }

  fit(0x76);
  Wire.registers[0xD0] = 0x58;  // a BMP280
  OK(!sensor::read(r));

  // A slow one is waited for, and one that never finishes gives nothing rather than nonsense.
  fit(0x76);
  Wire.measuringMs = 13;
  r = Reading();
  OK(sensor::read(r) && right(r));
  Wire.measuringMs = 1000;
  OK(!sensor::read(r));

  // Unplugged at any point, then plugged back in.
  int unplugged = 0;
  for (int after = 0; after < 100; after++) {
    fit(0x76);
    Wire.failAfter = after;
    r = Reading();
    if (sensor::read(r)) {
      OK(right(r));
      break;
    }
    unplugged++;
    fit(0x76);
    OK(sensor::read(r) && right(r));
  }
  OK(unplugged > 5 && unplugged < 100);

  printf("%d checks, %d failed\n", checks, failures);
  return failures != 0;
}
