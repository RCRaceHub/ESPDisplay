# Updating from a memory card

A new version can be installed from a microSD card, without a computer at the stand. Your settings and WiFi networks are kept.

The version on the display has to have **Memory card** in its settings. If it doesn't, update it [over USB](../developer/local-setup.md#build-and-deploy) once.

## 1. Get the file

It is called `rc-display.bin`. There are two ways to get it:

- **Build it:** run `python dev.py build`, which ends by saying where the file is.
- **Download it from GitHub:** sign in, open the latest [Tests run on main](https://github.com/RCRaceHub/ESPDisplay/actions/workflows/tests.yml?query=branch%3Amain) and download **rc-display** under **Artifacts**. Unzip it. GitHub keeps each one for 90 days.

Copy it to the card's main folder, not inside another folder, with exactly that name. The card has to be FAT32, which cards of 32 GB or less normally are.

Only install files from this project. The display checks that a file is meant for it and isn't damaged, but not who made it.

## 2. Install it

Put the card in the display once it's on WiFi. Without WiFi it only has a menu if it is showing saved races. Tap the screen, then **Settings**, **Memory card** and **Update the display**. It shows the version on the card and the one it has now.

| Ready to install | Installing | Done |
|---|---|---|
| ![The two versions and an Install button](../images/update-found.png) | ![Progress](../images/update-installing.png) | ![Updated](../images/update-done.png) |

Tap **Install**. The display restarts, copies the file, checks it and restarts again. Leave the power on for 30 seconds after it has joined the WiFi or shows your saved races, as the new version is on trial until then. You can then take the card out.

An older version can be installed the same way, if it also has **Memory card** in its settings.

## If it doesn't work

The old version stays on the display until the new one has run properly, so a bad file, a power cut or a card pulled out does no harm. Try again when you're ready.

| It says | |
|---|---|
| **Busy. Try again in a moment** | Following a meeting leaves little memory. Tap **Look again** |
| **No memory card** | Push the card in until it clicks, then tap **Look again** |
| **Can't read the card. Is it FAT32?** | Cards over 32 GB are sold as exFAT. Use a smaller one, or format it as FAT32, which wipes it |
| **rc-display.bin isn't on the card** | Check the name, and that it isn't in a folder. Windows may hide the end of a name, so `rc-display.bin.bin` looks right when it isn't. A second download can be called `rc-display (1).bin` |
| **That file isn't an update for this display** | It's another file. `firmware.factory.bin` is only for a first install over USB |
| **That update is for another screen**, or **too big** | It was built for something else |
| **The card stopped answering** | It came out or is faulty. Try again, or another card |
| **Can't write to the display's memory** | Try again. If it stays, use USB |
| **The file is damaged. Copy it again** | The copy was cut short or went wrong |
| **Update undone** | The new version stopped or lost power in its first 30 seconds, or couldn't join the WiFi and had no saved races to show. The display is back on the version it had. If the new one hangs, switch the display off and on to get here |

![Update undone](../images/update-undone.png)
