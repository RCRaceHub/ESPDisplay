# Automated tests

GitHub runs these on every pull request and every change to `main`.

| Check | What it covers | Run it yourself |
|---|---|---|
| **Code** | Reading RC-Results pages and RCTC data, settings, choosing the screen, the weather sensor, the microSD card, changing its pictures and updating from it (pretend ones), where the time comes from, the fetching task, the display's own storage and losing power while it writes, what happens when a connection fails, and the mock race day | `python dev.py test` |
| **Screens** | The pictures in the manual match the code | `python dev.py images` |
| **Menu** | Tapping through the menu on a screen in memory, and starting up with and without WiFi | `python dev.py test` |
| **Mock race day** | The device's code can follow a whole race from both sources | `python dev.py follow` |
| **Settings page** | Using the settings page in a real browser | See below |
| **Firmware** | It compiles on Linux and on Windows, through `dev.py` | `python dev.py build` |
| **Manual** | The website builds, with no broken links between pages | `python dev.py manual` |

Each run on GitHub keeps the compiled firmware (`firmware` for a first install over USB, `rc-display` for [a memory card](../manual/updating.md)), the pictures and the built manual under **Artifacts**.

Nothing tests `src/board.h` (the screen and touch), `src/led.cpp` or `src/wifi_memory.cpp` apart from compiling them, so try a change to those on a board.

None of them uses a real board, the live RC-Results site or a running copy of RCTC. The settings page test uses the simulator's server; the device's own (`src/web.cpp`) is checked for having the same addresses, and for how it takes and refuses pictures and the time and sends the race log, with a pretend web server.

## Settings page test

```
python -m pip install -r test/page/requirements.txt
python -m playwright install chromium
python test/page/test_settings_page.py
```
