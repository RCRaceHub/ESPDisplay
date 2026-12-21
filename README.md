# ESPDisplay

Firmware for a small ESP32 screen that sits on an RC car stand and shows what is happening at the race meeting: the live race, what's next, the last result and the time.

| Live race | Now and next | Last result |
|---|---|---|
| ![Live race](docs/images/live-racing.png) | ![Now and next](docs/images/now-next-waiting.png) | ![Last result](docs/images/last-result.png) |

[Every screen, including the menu, WiFi setup and errors](docs/screens.md)

It reads from either of two places, chosen per profile:

- **RC-Results** ([rc-results.com](https://www.rc-results.com/Viewer/)), for clubs that broadcast from RC-Timing. Give it the club's venue number and it finds today's meeting. Needs internet at the track; a phone hotspot will do.
- **RCTC** ([RCTimingControl](https://github.com/RCRaceHub/RCTimingControl)), from the timing laptop on the track's own network. No internet needed.

## Hardware

The Cheap Yellow Display, **ESP32-2432S028R**: 2.8", 320x240, resistive touch, about £10. Power it from USB.

> The firmware compiles for this board and its data reading and layouts are tested on a PC, but it has not been run on a real board yet.

## Install

1. Install [PlatformIO](https://platformio.org/install) (the VS Code extension is easiest) and open this folder.
2. Plug the board in and run **Upload**, or `pio run -t upload`.

## Use

1. On first start the screen asks for WiFi. On your phone, join **RC-Display-Setup**, then pick your network and enter its password. The setup network is open, so set it up somewhere you trust.
2. The screen shows its address. Open that, or <http://rc-display.local>, on any device on the same WiFi to change the settings.
3. **Tap** for the next screen. It stays there for 30 seconds, then carries on by itself.
4. **Hold** for the menu: switch profile or set up another WiFi network.

It goes to the live race while one is on the grid or running, and otherwise steps through the screens you chose. It remembers several WiFi networks and joins one it can find.

Anyone on the same WiFi can open the settings page. It never shows saved WiFi passwords.

### Settings that need looking up

- **Venue number** (RC-Results): the number after `venueId=` in the club's address on rc-results.com. Glasgow RC is 1057.
- **RCTC address**: on RCTC's About page, such as `http://192.168.1.50:8080`. Give the laptop a fixed address so it doesn't change.

## Good to know

- RC-Results has no public API, so this reads its web pages. If the site is redesigned the display will say it can't read the page until the firmware is updated. It loads the live page every 5 seconds.
- On RC-Results the bar and clock tell the display whether a race is running, on the grid or counting down. RC-Results has no last-lap times, so the live screen shows best laps there, and last laps with RCTC.
- RCTC's board addresses can change between its versions.

## Development

```
lib/core    data sources, settings and view rotation; plain C++ with no hardware
lib/ui      the screens, drawn to fit any size
src         the device: display, touch, WiFi, fetching, settings page
```

```bash
pio run          # build the firmware
make test        # test lib/core on a PC (after pio run or pio pkg install has fetched the libraries)
make images      # draw every screen into docs/images (needs libsdl2-dev)
```

Every screen and state has a mocked image in [docs/screens.md](docs/screens.md). When you add or change one, add it to `tools/preview/main.cpp`, run `make images` and commit the images with the change; the build fails if they are out of date.

To add a board, define `Display` for it in `src/board.h` and add an environment to `platformio.ini`.

The pages in `test/host/fixtures` came from RC-Results with the drivers' names replaced. The RCTC files there are written from its API documentation.
