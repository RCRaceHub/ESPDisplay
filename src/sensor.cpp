#include "sensor.h"

#include <Arduino.h>
#include <Wire.h>
#include <bme280.h>

namespace {

int8_t readBus(uint8_t reg, uint8_t* data, uint32_t len, void* address) {
  uint8_t to = *(uint8_t*)address;
  Wire.beginTransmission(to);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(to, (uint8_t)len) != len) return -1;
  return Wire.readBytes(data, len) == len ? 0 : -1;
}

int8_t writeBus(uint8_t reg, const uint8_t* data, uint32_t len, void* address) {
  Wire.beginTransmission(*(uint8_t*)address);
  Wire.write(reg);
  Wire.write(data, len);
  return Wire.endTransmission() == 0 ? 0 : -1;
}

void wait(uint32_t us, void*) { delay(us / 1000 + 1); }

// Set up afresh each time, so a sensor that was unplugged or lost power needs nothing special.
// It sleeps between readings, which keeps it from warming itself.
bool readAt(uint8_t address, Reading& out) {
  // Only this empty message goes unanswered quietly. The others log an error each time.
  Wire.beginTransmission(address);
  if (Wire.endTransmission() != 0) return false;
  bme280_dev dev = {};
  dev.intf = BME280_I2C_INTF;
  dev.intf_ptr = &address;
  dev.read = readBus;
  dev.write = writeBus;
  dev.delay_us = wait;
  if (bme280_init(&dev) != BME280_OK) return false;
  bme280_settings s = {};
  s.osr_t = s.osr_h = s.osr_p = BME280_OVERSAMPLING_1X;
  s.filter = BME280_FILTER_COEFF_OFF;
  uint32_t us = 0;
  bme280_data data = {};
  if (bme280_set_sensor_settings(BME280_SEL_ALL_SETTINGS, &s, &dev) != BME280_OK ||
      bme280_cal_meas_delay(&us, &s) != BME280_OK ||
      bme280_set_sensor_mode(BME280_POWERMODE_FORCED, &dev) != BME280_OK)
    return false;
  wait(us, nullptr);
  // Until it has finished, its registers hold values that would pass for a real reading.
  uint8_t status = BME280_STATUS_MEAS_DONE;  // despite the name, set while measuring
  for (int tries = 0; status & BME280_STATUS_MEAS_DONE; tries++) {
    if (tries == 5) return false;
    if (tries > 0) wait(1000, nullptr);
    if (bme280_get_regs(BME280_REG_STATUS, &status, 1, &dev) != BME280_OK) return false;
  }
  if (bme280_get_sensor_data(BME280_ALL, &data, &dev) != BME280_OK) return false;
  out.celsius = data.temperature;
  out.humidity = data.humidity;
  out.hPa = data.pressure / 100;
  return true;
}

}  // namespace

namespace sensor {

void begin(int sda, int scl) {
  Wire.begin(sda, scl);
  Wire.setTimeOut(10);  // so a shorted wire doesn't hold up the screen and touch
}

bool read(Reading& out) {
  return readAt(BME280_I2C_ADDR_PRIM, out) || readAt(BME280_I2C_ADDR_SEC, out);  // boards differ
}

}  // namespace sensor
