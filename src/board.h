#pragma once
// The one place that knows about the hardware. To add a board, define `Display` for it here and
// add an environment to platformio.ini. The views scale to whatever size it reports.

#if defined(BOARD_CYD)
#include <Arduino.h>
#include <LovyanGFX.hpp>

// ESP32-2432S028R. LovyanGFX's own LGFX_AUTODETECT isn't used: it tries other boards' pins first,
// and can take one of those for this board, leaving the screen dark without an error.
class Display : public lgfx::LGFX_Device {
 public:
  Display() {
    auto c = busConfig();
    c.dma_channel = SPI_DMA_CH_AUTO;
    bus_.config(c);
    auto l = light_.config();
    l.pin_bl = 21;
    l.freq = 12000;
    l.pwm_channel = 7;
    light_.config(l);
    auto t = touch_.config();
    t.x_min = 300;
    t.x_max = 3900;
    t.y_min = 3700;
    t.y_max = 200;
    t.pin_int = -1;
    t.bus_shared = false;
    t.spi_host = -1;  // its pins have no hardware bus to spare
    t.pin_sclk = 25;
    t.pin_mosi = 32;
    t.pin_miso = 39;
    t.pin_cs = 33;
    touch_.config(t);
    use(ili9341_, 2, 0);
  }

 protected:
  // The board is sold with either of two screen chips.
  bool init_impl(bool useReset, bool useClear) override {
    uint32_t id = readId();
    bool st7789 = (id & 0xFF) == 0x85;
    if (st7789) use(st7789_, 0, 2);
    // Not an error: always shown, as it's the first thing to know about a screen that stays dark.
    Serial.printf("Screen: %s (id %08x)\n", st7789 ? "ST7789" : "taken as ILI9341", (unsigned)id);
    return LGFX_Device::init_impl(useReset, useClear);
  }

 private:
  static lgfx::Bus_SPI::config_t busConfig() {
    lgfx::Bus_SPI::config_t c;
    c.spi_host = HSPI_HOST;
    c.freq_write = 40000000;
    c.freq_read = 16000000;
    c.pin_sclk = 14;
    c.pin_mosi = 13;
    c.pin_miso = 12;
    c.pin_dc = 2;
    c.spi_3wire = false;  // it answers on its own pin
    return c;
  }

  void use(lgfx::Panel_Device& panel, int rotation, int touchRotation) {
    auto t = touch_.config();
    t.offset_rotation = touchRotation;
    touch_.config(t);
    auto p = panel.config();
    p.pin_cs = 15;
    p.bus_shared = false;
    p.offset_rotation = rotation;
    panel.config(p);
    panel.setBus(&bus_);
    panel.setLight(&light_);
    panel.setTouch(&touch_);
    setPanel(&panel);
  }

  // Asks the chip what it is, before either one's start-up commands are sent.
  static uint32_t readId() {
    lgfx::Bus_SPI bus;
    auto c = busConfig();
    c.freq_write = c.freq_read = 8000000;
    c.dma_channel = 0;
    bus.config(c);
    lgfx::Panel_LCD chip;
    auto p = chip.config();
    p.pin_cs = 15;
    chip.config(p);
    chip.setBus(&bus);
    chip.init(false);
    uint32_t id = chip.readCommand(0x04, 0, 4);
    bus.release();
    return id;
  }

  lgfx::Bus_SPI bus_;
  lgfx::Light_PWM light_;
  lgfx::Touch_XPT2046 touch_;
  lgfx::Panel_ILI9341 ili9341_;
  lgfx::Panel_ST7789 st7789_;
};

// The CN1 connector, for a sensor.
constexpr int kSensorSda = 27, kSensorScl = 22;
#else
#error "No board chosen: add a BOARD_ flag to the environment in platformio.ini"
#endif
