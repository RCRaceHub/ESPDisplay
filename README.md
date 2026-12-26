# ESPDisplay

[![Tests](https://github.com/RCRaceHub/ESPDisplay/actions/workflows/tests.yml/badge.svg)](https://github.com/RCRaceHub/ESPDisplay/actions/workflows/tests.yml)

A small ESP32 screen for an RC car stand. It shows when you race next, how your day is going and what is happening at the race meeting: the live race, what's next, the last result and the time.

| My races | Live race | Last result |
|---|---|---|
| ![My races](docs/images/my-races.png) | ![Live race](docs/images/live-racing.png) | ![Last result](docs/images/last-result.png) |

It follows a meeting on either of these, and you can switch between saved profiles:

- **[RC-Results](https://www.rc-results.com/Viewer/)**, for clubs that broadcast from RC-Timing. It finds today's meeting from the club you choose. Needs internet at the track; a phone hotspot will do.
- **[RCTC](https://github.com/RCRaceHub/RCTimingControl)** (RCTimingControl), straight from the timing laptop on the track's network. Needs no internet.

> **Status:** first version. It runs on a real board, where it has followed a mock race day and real RC-Results pages. It hasn't been used at a live meeting yet, or with a running copy of RCTC.

## Quick start

You need a **Cheap Yellow Display** (ESP32-2432S028R, 2.8" with touch), a **USB-A to USB-C or micro-USB data cable**, [Python](https://www.python.org/downloads/) 3.10 to 3.14 and [Git](https://git-scm.com/downloads).

```
git clone https://github.com/RCRaceHub/ESPDisplay
cd ESPDisplay
python dev.py setup
python dev.py deploy
```

Then follow the screen to set up WiFi. No board yet? `python dev.py simulate` runs the display in a window.

## Documentation

**[Read the manual](https://rcracehub.github.io/ESPDisplay/)**, or its pages here:

- User manual: [getting started](docs/manual/getting-started.md), [using it](docs/manual/using.md), [every screen](docs/manual/screens.md), [settings](docs/manual/settings.md), [the settings file](docs/manual/settings-file.md), [updating](docs/manual/updating.md), [weather sensor](docs/manual/sensor.md), [race log](docs/manual/race-log.md), [logo and pictures](docs/manual/pictures.md), [fixing problems](docs/manual/troubleshooting.md)
- Developer guide: [set up your PC](docs/developer/local-setup.md), [simulator and mock race day](docs/developer/simulator.md), [making a change](docs/developer/making-changes.md), [automated tests](docs/developer/testing.md), [how it fits together](docs/developer/architecture.md)

## Licence

[MIT](LICENSE)
