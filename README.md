# ESPDisplay

[![Build](https://github.com/RCRaceHub/ESPDisplay/actions/workflows/build.yml/badge.svg)](https://github.com/RCRaceHub/ESPDisplay/actions/workflows/build.yml)

A small ESP32 screen for an RC car stand. It shows what is happening at the race meeting: the live race, what's next, the last result and the time.

| Live race | Now and next | Last result |
|---|---|---|
| ![Live race](docs/images/live-racing.png) | ![Now and next](docs/images/now-next-waiting.png) | ![Last result](docs/images/last-result.png) |

It follows a meeting on either of these, and you can switch between saved profiles:

- **[RC-Results](https://www.rc-results.com/Viewer/)**, for clubs that broadcast from RC-Timing. It finds today's meeting from the club's venue number. Needs internet at the track; a phone hotspot will do.
- **[RCTC](https://github.com/RCRaceHub/RCTimingControl)** (RCTimingControl), straight from the timing laptop on the track's network. Needs no internet.

> **Status:** first version. It is tested on a PC, in a simulator with a mock race day, but has not been run on a real board yet.

## Quick start

You need a **Cheap Yellow Display** (ESP32-2432S028R, 2.8" with touch), a **USB-A to USB-C or micro-USB data cable**, [Python](https://www.python.org/downloads/) 3.10 or newer and [Git](https://git-scm.com/downloads).

```
git clone https://github.com/RCRaceHub/ESPDisplay
cd ESPDisplay
python dev.py setup
python dev.py deploy
```

Then follow the screen to set up WiFi. No board yet? `python dev.py simulate` runs the display in a window.

## Documentation

- **[User guide](docs/user-guide.md)**: choosing a board, setting up, settings, and fixing problems
- **[Settings file](docs/settings-file.md)**: everything you can change, with an example
- **[Screens](docs/screens.md)**: a picture of everything it can show
- **[Developer guide](docs/development.md)**: building and deploying from your PC, the simulator, the mock race day, and how the code fits together

## Licence

[MIT](LICENSE)
