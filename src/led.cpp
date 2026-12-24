#include "led.h"

#include <Arduino.h>

namespace led {

static Pins pins;

void begin(const Pins& p) {
  pins = p;
  for (int pin : {p.red, p.green, p.blue}) {
    if (!ledcAttach(pin, 5000, 8)) log_e("No LED on pin %d", pin);
    ledcWrite(pin, 255);
  }
}

void show(const Light& light) {
  static Light shown;
  if (light == shown) return;
  shown = light;
  // They light when low.
  ledcWrite(pins.red, 255 - light.red);
  ledcWrite(pins.green, 255 - light.green);
  ledcWrite(pins.blue, 255 - light.blue);
}

}  // namespace led
