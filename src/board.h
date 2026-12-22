#pragma once
// The one place that knows about the hardware. To add a board, define `Display` for it here and
// add an environment to platformio.ini. The views scale to whatever size it reports.

#if defined(BOARD_CYD)
// LovyanGFX recognises the board at start-up, both the ILI9341 and the ST7789 versions, and
// sets up the panel, backlight and touch.
#define LGFX_AUTODETECT
#include <LovyanGFX.hpp>
#include <LGFX_AUTODETECT.hpp>
using Display = LGFX;
// The CN1 connector, for a sensor.
constexpr int kSensorSda = 27, kSensorScl = 22;
#else
#error "No board chosen: add a BOARD_ flag to the environment in platformio.ini"
#endif
