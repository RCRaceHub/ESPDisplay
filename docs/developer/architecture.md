# How it fits together

```
lib/core          reading RC-Results and RCTC, settings, choosing the screen; no hardware
  follower        what to fetch and when, for one profile
  rcresults, rctc turn pages and JSON into a Snapshot (model.h)
lib/ui            drawing (views) and touch (app), scaled to any screen size
src               the device: panel, WiFi, fetching, storage, settings page
tools/simulator   the same lib/core and lib/ui in a window
tools/mock        the mock race day
tools/preview     draws the pictures in the manual
test              tests: host (C++), mock (the race day), page (the settings page)
```

A fetching task on one core follows the meeting, so a slow server never holds up the screen or touch on the other.

The Cheap Yellow Display has too little memory for a full-screen buffer, so each frame is drawn in 40-line bands. That is why the drawing code holds no state.

RC-Results is read as web pages. Every parser returns false when a page no longer looks as expected and leaves the last data alone, so a changed site shows a message instead of nonsense.

## Adding to it

- **A screen:** add it to `View` in `config.h`, draw it in `views.cpp`, say when it has data in `scheduler.cpp`, and name it in `src/page.h`.
- **A source:** turn its data into a `Snapshot` and add it to `Follower`.
- **A board:** define `Display` for it in `src/board.h` and add an environment to `platformio.ini`. The layouts scale to its size.
