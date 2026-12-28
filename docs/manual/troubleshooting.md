# Fixing problems

| What you see | Try |
|---|---|
| Nothing at all | A different cable, USB-A at the power end. If the computer sees the board but the screen stays dark, run `python dev.py monitor`, press the board's reset button and [open an issue](https://github.com/RCRaceHub/ESPDisplay/issues) with the line that starts "Screen:" |
| Colours like a photo negative | Tap the screen, then **Settings**, **Display**, **Invert colours** |
| Touches land in the wrong place | Please open an issue with the board's exact name and which corner you touched |
| "No WiFi yet" along the bottom | It is showing saved races and still trying your saved networks. For a new network, tap the screen, then **Settings**, **WiFi setup** |
| WiFi lost, reconnecting | It is trying your saved networks again. Move closer to the router or hotspot, and check that it is on |
| WiFi setup comes back every time | Check the password, and that the network is 2.4 GHz |
| `rc-display.local` doesn't open | Tap the screen, then **Settings**, and use the address with numbers at the top |
| No meeting on RC-Results today | The club has nothing listed under today's date yet. It checks every 2 minutes |
| Waiting for the time | It needs the date to find the meeting. This should clear a few seconds after it joins the WiFi |
| Can't reach the internet | It has joined the WiFi, but neither the time servers nor RC-Results answer. Check that the network has internet and that its name server (DNS) isn't blocking the display, or try a phone hotspot. For the time and date alone, open the settings page on your phone, which gives the display the phone's time |
| Choose your club in the settings | The profile has no club. [Choose one](settings.md#rc-results) on the settings page |
| RC-Results not reachable | The WiFi has no internet, the site is down, or **Test site** under **Advanced** on the settings page isn't empty |
| Can't read the RC-Results page | The site has changed, and the firmware needs updating |
| Set the RCTC address in the settings | The profile has no address for the timing laptop. [Add it](settings.md#rctc) on the settings page |
| RCTC not reachable | Check the address, that the display is on the same network as the laptop, and that the laptop's firewall allows port 8080. Some venue WiFi stops devices talking to each other |
| Short of memory | It starts reading again by itself within 10 seconds. If it stays, [open an issue](https://github.com/RCRaceHub/ESPDisplay/issues) saying which meeting it was following |
| Busy: the display is short of memory | On the settings page. Press the button again in a moment |
| No memory card | Push the card in until it stays, with the display off. Try another card |
| Can't read the card | Format it as FAT32 on a computer, which erases it. Larger cards usually come as exFAT |
| No sensor found | See [Weather sensor](sensor.md#if-it-isnt-found) |
| No picture, or can't show one | See [Logo and pictures](pictures.md#if-it-doesnt-show) |
| No clock | The time comes from the internet, or from the race data if there is none. If both fail, open the settings page on your phone, which gives the display the phone's time |

## Limits

- RC-Results has no public feed for other devices, so the display reads its web pages: the live page about every 2 seconds during a race and just before the start, every 5 between races, or every 15 to 30 when there has been no race or countdown for a while. On a phone's hotspot that is up to about 17 MB an hour while cars are racing, 7 MB between races, and 2 to 3 MB in a long break.
- RC-Results doesn't give last-lap times, so its live screen shows best laps. RCTC's shows last laps.
- RCTC can change the addresses the display uses between its versions. The display was written for RCTC 0.2.0-alpha.6, from its source, and hasn't been tried with a running copy yet. **Practice** was written from the newer source of 25 December 2026 (commit 9b302e1).

## Still stuck?

[Open an issue](https://github.com/RCRaceHub/ESPDisplay/issues) with the board's exact name, which USB sockets it has, and a photo of the screen.
