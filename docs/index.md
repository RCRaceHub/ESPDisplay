# RC display

A small screen for your car stand that follows the race meeting: the live race, what's next, the last result and the time.

![The live race: position, driver, laps, best lap and gap](images/live-racing.png)

It runs on a Cheap Yellow Display, an ESP32 board with a 2.8" touchscreen that costs about £10. It reads from [RC-Results](https://www.rc-results.com/Viewer/), for clubs that broadcast from RC-Timing, or from [RCTimingControl](https://github.com/RCRaceHub/RCTimingControl) (RCTC) on the track's own network.

With a microSD card it can also show your club's [logo](manual/pictures.md) and keep a [log of your races](manual/race-log.md), and with a small sensor, the [weather](manual/sensor.md) at the stand.

- **Setting one up?** Start with [Getting started](manual/getting-started.md).
- **Already have one?** See [Using the display](manual/using.md) or [Fixing problems](manual/troubleshooting.md).
- **Want to change it?** [Set up your PC](developer/local-setup.md). You can run it [in a window](developer/simulator.md) without a board.

!!! note "First version"
    It runs on a real board, where it has followed a mock race day and real RC-Results pages. It hasn't been used at a live meeting yet, or with a running copy of RCTC.
