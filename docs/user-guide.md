# User guide

## The board

The firmware is for the Cheap Yellow Display with **resistive touch**, model **ESP32-2432S028R**: 2.8", 320x240. It is sold under many names, with two different screen chips.

| | Screen chip | USB sockets |
|---|---|---|
| Usually | ILI9341 | One micro-USB |
| Usually | ST7789 | One micro-USB and one USB-C |

The firmware works out which chip it has. Listings can be vague, so check that the title or pictures say **2432S028R**. The version with capacitive touch (2432S028C) and the 2.4" and 3.5" boards are different and haven't been tried.

**Cable:** use a USB-A to USB-C cable, or micro-USB, that carries data. The USB-C socket on these boards is reported not to power up from a USB-C to USB-C cable. For the stand, a USB-A power bank or charger is fine.

## Setting up

1. Put the firmware on the board: see [Build and deploy](development.md#build-and-deploy).
2. The screen says **WiFi setup**. On your phone, join the WiFi network **RC-Display-Setup**. It has no password, so do this somewhere you trust.
3. A page opens. If it doesn't, go to `http://192.168.4.1`. Choose **Configure WiFi**, pick your network and enter its password.
4. The screen says **Connected** and shows an address. Open it on a phone or laptop on the same WiFi. `http://rc-display.local` works on most devices too.
5. Choose a profile and press **Save**.

To use it at the track, add the track's WiFi or your phone hotspot on the settings page beforehand. It remembers several networks and joins one it can find. The board only uses 2.4 GHz WiFi, so on an iPhone hotspot turn on **Maximise Compatibility**.

## Using it

Tap anywhere for the menu, then tap what you want to see:

| | |
|---|---|
| Live race, Now and next, Last result, Clock | Shows that screen and stays on it, even when a race starts |
| Automatic | Goes to the live race when one is on the grid or running. The rest of the time it steps through the screens you picked in the settings. This is how it starts each time it is switched on |
| Settings | Change the settings below, or see the settings page's address |

The current choice is blue. Tap **Close** to leave the menu without changing anything; it closes by itself after 20 seconds.

[All the screens](screens.md) are shown with pictures.

## Settings

There are two places to change the settings, and both change the same [settings file](settings-file.md):

- **On the display**, tap the screen, then **Settings**. Each tap is saved straight away.
  - **Profile** switches between your saved profiles.
  - **Screens** is for the profile in use. Tap a screen to add or remove it; the number is its turn. The other tiles step through their choices.
  - **Display** has the brightness, and turns the picture or its colours round.
  - **WiFi setup** restarts the display, ready to join another network.
- **On a phone or laptop** on the same WiFi, open the address at the top of **Settings**. It has everything, including what needs typing. Press **Save** when you're done.

| Setting | What it does |
|---|---|
| Race data from | RC-Results or RCTC |
| Venue number | RC-Results: the number after `venueId=` in the club's address on [rc-results.com](https://www.rc-results.com/Viewer/). Glasgow RC is 1057 |
| Meeting number | RC-Results: 0 finds today's meeting. Put a number here to follow a particular one |
| Test address | RC-Results: leave empty. Only for the [mock race day](development.md#mock-race-day) |
| RCTC address | On RCTC's About page, such as `http://192.168.1.50:8080`. Give the laptop a fixed address so it doesn't change |
| Event number | RCTC: 0 follows the event that is on |
| Screens | Which screens **Automatic** steps through, and in what order |
| Go to the live race while one is on | For **Automatic**. Turn off to keep stepping through your screens |
| Seconds on each screen | For **Automatic**: 3 to 600 |
| Drivers listed | 0 shows as many as fit |
| Brightness, Invert the colours, Turn the picture upside down | For the whole display, whichever profile is in use |

**Backup** downloads the settings as a file, without WiFi passwords. Load it on another display to copy your profiles.

Anyone on the same WiFi can open the settings page and change things. It never shows saved WiFi passwords.

## Fixing problems

| What you see | Try |
|---|---|
| Nothing at all | A different cable, USB-A at the power end. If the computer sees the board but the screen stays dark, run `python dev.py monitor`, press the board's reset button and look for "Screen not recognised" |
| Colours like a photo negative | Tap the screen, then **Settings**, **Display**, **Invert colours** |
| Touches land in the wrong place | Please open an issue with the board's exact name and which corner you touched |
| WiFi setup comes back every time | Check the password, and that the network is 2.4 GHz |
| `rc-display.local` doesn't open | Tap the screen, then **Settings**, and use the address at the top |
| No meeting on RC-Results today | The club has nothing listed under today's date yet. It checks every 2 minutes |
| RC-Results not reachable | The WiFi has no internet, or the site is down |
| Can't read the RC-Results page | The site has changed, and the firmware needs updating |
| RCTC not reachable | Check the address, that the display is on the same network as the laptop, and that the laptop's firewall allows port 8080. Some venue WiFi stops devices talking to each other |
| No clock | The time comes from the internet, or from the race data if there is none |

## Good to know

- RC-Results has no public API, so the display reads its web pages: the live page every 5 seconds.
- RC-Results doesn't give last-lap times, so its live screen shows best laps. RCTC's shows last laps.
- RCTC's board addresses can change between its versions.
