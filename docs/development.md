# Developer guide

Everything runs through one script, `dev.py`. Run `python dev.py` for the list of commands. On Windows, if `python` isn't found, use `py` instead.

## Set up a Windows PC

1. Install [Python](https://www.python.org/downloads/) 3.10 or newer, ticking **Add Python to PATH**, and [Git](https://git-scm.com/downloads).
2. In PowerShell:

   ```
   git clone https://github.com/RCRaceHub/ESPDisplay
   cd ESPDisplay
   python dev.py setup
   ```

   This puts the build tool in the folder's own `.venv` and fetches the ESP32 compiler and libraries into your user folder. It is a large download, so allow several minutes the first time.

If it fails with a path that is too long, clone to a short folder such as `C:\src`, and turn on Windows [long paths](https://learn.microsoft.com/windows/win32/fileio/maximum-file-path-limitation).

macOS and Linux work the same way, with `python3`.

## Build and deploy

Plug the board in with a USB-A data cable, then:

| Command | |
|---|---|
| `python dev.py deploy` | Compile, send to the board, then show its messages. Ctrl+C stops the messages, not the board |
| `python dev.py build` | Only compile |
| `python dev.py monitor` | Only show the messages |
| `python dev.py ports` | List the USB ports |
| `python dev.py erase` | Wipe the board, including saved WiFi and profiles |

Deploying keeps the settings saved on the board.

If it picks the wrong port, name it: `python dev.py deploy --port COM5`.

- **No port appears:** the cable may be charge-only, or Windows may need the driver for the board's USB chip, usually the [CH340](https://www.wch-ic.com/downloads/CH341SER_EXE.html).
- **"Failed to connect":** hold the board's **BOOT** button while it says Connecting. Close anything else using the port.

**VS Code:** the project opens in the [pioarduino](https://marketplace.visualstudio.com/items?itemName=pioarduino.pioarduino-ide) extension, which VS Code will suggest. The script doesn't need it.

## Simulator

The display in a window, with a mock race day:

```
python dev.py simulate
```

Click for the menu. It runs the device's own code for reading the race data, choosing the screen, drawing and touch. Its settings page and race controls open in your browser at <http://localhost:8765>. The third profile follows the real Glasgow RC page. WiFi, memory limits and the real panel can only be tested on a board.

On Windows the simulator, tests and images need WSL, and the window needs Windows 11 or an up-to-date Windows 10. Once, in an administrator PowerShell, run `wsl --install`, restart, then:

```
wsl sudo apt update
wsl sudo apt install -y make g++ python3 libsdl2-dev libcurl4-openssl-dev
```

On Ubuntu or Debian, install the same packages. The first build takes a few minutes. macOS hasn't been tried.

## Mock race day

To try a **real board** with no meeting on:

```
python dev.py mock
```

It prints an address for this PC. On the display's settings page, put it in **RCTC address** for an RCTC profile, or in **Test address** for an RC-Results one. The board must be on the same WiFi as the PC, and Windows will ask to let Python through the firewall: allow it on private networks.

It runs a made-up meeting: countdown, grid, race, result, next race. At <http://localhost:8765> you can skip ahead, stop a race, drop the connection for 30 seconds, or have no meeting today. This one needs only Python, not WSL. It uses the same port as the simulator, so run one at a time.

It imitates RC-Results from saved copies of its pages, and RCTC from its API documentation. It isn't proof that the real ones behave the same.

## Tests and images

| Command | |
|---|---|
| `python dev.py test` | Tests the data reading, settings, screen rotation and touch menu |
| `python dev.py images` | Redraws the pictures in `docs/images` |

Every screen and state has a mocked picture in [screens.md](screens.md). When you add or change one, add it to `tools/preview/main.cpp`, run `images`, and commit the pictures with the change. `settings-page.png` is a browser screenshot, so retake that by hand from the simulator's settings page.

Every pull request is built by GitHub, which also runs the tests, follows the mock race day from both sources and fails if the pictures are out of date. The finished firmware and pictures are attached to each run.

## How it fits together

```
lib/core          reading RC-Results and RCTC, settings, choosing the screen; no hardware
  follower        what to fetch and when, for one profile
  rcresults, rctc turn pages and JSON into a Snapshot (model.h)
lib/ui            drawing (views), the menu's choices (menu) and touch (app), scaled to any screen size
src               the device: panel, WiFi, fetching, storage, settings page
tools/simulator   the same lib/core and lib/ui in a window
tools/mock        the mock race day
tools/preview     draws the pictures in the docs
test/host         tests, with saved pages in fixtures/
```

A fetching task on one core follows the meeting, so a slow server never holds up the screen or touch on the other. The Cheap Yellow Display has too little memory for a full-screen buffer, so each frame is drawn in 40-line bands. That is why the drawing code holds no state.

The saved RC-Results pages are real ones with the drivers' names replaced. Do the same with any you add.

**Another setting:** add it to `Config` or `Profile` in `lib/core/src/config.h`, read and write it in `config.cpp`, then add it to `docs/example-settings.json`, [settings-file.md](settings-file.md), the settings page in `src/page.h`, and, if it needs no typing, `lib/ui/src/menu.cpp`.

**Another board:** define `Display` for it in `src/board.h` and add an environment to `platformio.ini`. **Another data source:** turn it into a `Snapshot`, and add it to `Follower`.
