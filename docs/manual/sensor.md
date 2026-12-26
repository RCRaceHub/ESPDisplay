# Weather sensor

A small BME280 sensor on the stand gives the **Weather** screen its temperature, humidity and pressure. Everything else works without one.

![Weather screen](../images/weather.png)

!!! note "Readings not compared yet"
    A real display has found its sensor with the four wires below, but its readings haven't been checked against another thermometer.

## What to buy

- A **BME280** breakout board that uses I2C and runs from 3.3V. Check it isn't a BMP280, which looks the same but doesn't measure humidity, and won't work here.
- A lead with a **4-pin 1.25mm** plug for the display's **CN1** socket.

## Wiring

Switch the display off first. Go by the names printed on the boards, not the colours of the wires.

| CN1 on the display | Sensor |
|---|---|
| 3.3V | VIN or VCC |
| GND | GND |
| IO27 | SDA |
| IO22 | SCL |

If the sensor has six pins, also join CSB to 3.3V and SDO to GND. Many boards do that themselves, but one that doesn't can come and go. Don't use the display's P3 socket: one of its pins runs the backlight.

Put the sensor outside the case or by a vent, out of the sun. Heat from the display and lights makes it read high.

## Seeing it

Tap the screen, then **Weather**. To have it come up by itself, [add it to **Automatic**](settings.md#on-the-display).

- It takes a reading every 10 seconds. The graph is the last 3 hours, with the lowest and highest above it, and starts again when the display is switched off.
- The scale is in whole degrees C and fits itself to the readings. It never covers less than 4 degrees, so a small wobble looks small.
- It measures the air, not the track surface.
- The pressure is what it is at the stand. Forecasts adjust theirs to sea level, so they are higher, by about 12 hPa for every 100 m you are above it.

## If it isn't found

- Check the four wires against the table. Swapped SDA and SCL is the usual mistake, and does no harm.
- If it has six pins and comes and goes, check that CSB is joined to 3.3V and SDO to GND.
- Check it's a BME280 and not a BMP280.
- You can plug it back in without restarting. The screen finds it within 10 seconds. When unplugged, the last reading stays for up to 30 seconds.
