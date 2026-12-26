# How it fits together

```
lib/core          reading RC-Results and RCTC, settings, choosing the screen; no hardware
  follower        what to fetch and when, for one profile
  saved_day       keeps the races to come in storage, for a restart with no connection
  race_times      works out when the next races are likely to start
  race_light      the LED's colour, from the races to come
  picture         says what is wrong with a JPG the display can't draw
  club_list       lists the clubs on RC-Results, for the settings page
  driver_search   finds a racer and their transponders, for the settings page
  race_log        reads the racer's finished races, for My day and, with their laps, for a spreadsheet
  firmware_file   tells this project's firmware files from others, for updates
  rcresults, rctc turn pages and JSON into a Snapshot (model.h)
lib/ui            drawing (views), the menu's choices (menu) and touch (app), scaled to any screen size
src               the device: panel, WiFi, fetching, storage, settings page, weather sensor, microSD card, LED, updates
  wifi_memory     limits the memory a burst of WiFi packets can take
tools/simulator   the same lib/core and lib/ui in a window
tools/mock        the mock race day
tools/preview     draws the pictures in the manual
test              tests: host (C++), mock (the race day), page (the settings page)
```

A fetching task on one core follows the meeting, so a slow server never holds up the screen or touch on the other.

The Cheap Yellow Display has too little memory for a full-screen buffer, so each frame is drawn in 40-line bands. That is why the drawing code holds no state. A picture from the card is the exception: `App` draws it once, straight to the screen, as reading it for every band would be slow.

Running out of memory is an exception, and an unhandled one restarts the display. The fetching task, the main loop and each address of the settings page catch it and carry on, so anything held while drawing or fetching has to let go by itself.

RC-Results is read as web pages. Every parser returns false when a page no longer looks as expected and leaves the last data alone, so a changed site shows a message instead of nonsense.

The settings page is `src/page.html`. `tools/settings_page.py` compresses it into the firmware at each build, and the browser unpacks it.

The settings page makes every picture 320 x 240 and turns it into a plain JPG before it sends it, as the display has no memory for that. `src/pictures` writes the pieces to the card as they arrive and keeps the old picture until the new one is complete and has been checked.

## Updates and going back

The flash has two halves for the firmware, of 1,966,080 bytes each. An update goes in the half that isn't running. A build that doesn't fit in one can't be installed at all, over USB either, so keep an eye on the size that `python dev.py build` prints. GitHub's check warns when less than 64 KB is left.

A new version runs on trial until it calls `update::works()`, 30 seconds after it has joined WiFi; showing saved races without WiFi isn't enough. If it restarts before that, for any reason, the ESP32 starts the old version again. One that hangs stays until the power is switched off and on. So call it before any restart that the user asks for.

`tools/version.py` names each build after its Git commit. A `+` at the end means it had changes that weren't committed.

## Adding to it

- **A screen:** add it to `View` in `config.h`, draw it in `views.cpp`, name it in `menu.cpp` and `src/page.html`, and say when it has data in `scheduler.cpp`. If it needs requests of its own, make them in `Follower` only when `need` has the view. Add it to the list of each source that has the data for it, in `viewsFrom` in `config.cpp` and `SHOWS` in `src/page.html`.
- **Something the stand measures:** the weather is the example. `src/sensor` reads it, `WeatherLog` in `lib/core` keeps its history, and `src/main.cpp` puts it in the `Snapshot`.
- **Something on the microSD card:** use `src/card.h`, which mounts the card only while it is in use. Everything has to work without one.
- **A setting:** add it to `config.h`, read and write it in `config.cpp`, then add it to `docs/manual/example-settings.json`, [The settings file](../manual/settings-file.md) and `src/page.html`. If it needs no typing, add it to `lib/ui/src/menu.cpp` too.
- **A source:** turn its data into a `Snapshot` and add it to `Follower`.
- **A board:** define `Display` for it in `src/board.h` with the pins for a sensor, a microSD card and an LED, and add an environment to `platformio.ini`. The layouts scale to its size.
