# Settings

There are two places to change the settings. Both change the same [settings file](settings-file.md).

## On the display

Tap the screen, then **Settings**. Each tap is saved straight away.

| Settings | Screens | Display |
|---|---|---|
| ![Settings](../images/menu-settings.png) | ![Screens for Automatic](../images/menu-screens.png) | ![Display](../images/menu-display.png) |

| | |
|---|---|
| **Profile** | Switches between your saved profiles |
| **Screens** | What [**Automatic**](using.md#automatic) steps through, for the profile in use. Tap a screen to add or remove it; the number is its turn. The other tiles step through their choices |
| **Display** | Brightness of the screen and of the [race light](using.md#the-race-light), turning the picture or its colours round, how the clock looks and the time zone |
| **WiFi setup** | Restarts the display, ready to [join another network](getting-started.md#2-connect-it-to-wifi) |
| **Memory card** | [Saves the settings to a microSD card](#on-a-memory-card), loads them from one, or [installs a new version](updating.md) |
| **Remove the settings page's PIN** | Only there when [a PIN](#name-and-pin) is set |

## On a memory card

The display can save its settings to a microSD card in its slot, and load them again. Tap the screen, then **Settings**, then **Memory card**.

| Memory card | Save | Load |
|---|---|---|
| ![Memory card menu](../images/menu-card.png) | ![Asking before saving](../images/menu-card-save.png) | ![Asking before loading](../images/menu-card-load.png) |

- **Save settings to the card** writes everything to a file called `rc-display.json`, replacing one saved there before.
- **Load settings from the card** replaces the display's settings, its name and PIN included. The file's WiFi networks are added to those the display has. The password of the network it is on stays as it is.

![Saying that the settings are saved](../images/menu-card-saved.png)

The card must be formatted as **FAT32**. Cards of 32 GB or less usually are. Larger ones usually come as exFAT, which the display can't read.

!!! warning "The file has your WiFi passwords in it"
    They can be read on any computer, and so can the PIN. Before you lend the card to anyone, delete every file on it whose name starts with `rc-display.json`. Anyone who can touch the display can save its settings to a card of their own, as the touch menu never asks for the PIN.

### Set up another display the same way

1. Save the settings to the card on the first display.
2. Switch the new one off, put the card in and switch it on. A new display loads the settings by itself, and says so.
3. If both will be on the same WiFi, give the new one [a name of its own](#name-and-pin).

This happens only on a display that has never been set up. If it can't join any of the card's networks, it opens the [WiFi setup](getting-started.md#2-connect-it-to-wifi) as usual.

A file from **Download settings** works on a card too. It has no WiFi passwords, so a new display still needs the WiFi setup, and it brings the name of the display it came from.

## On a phone or laptop

This has every setting, including what needs typing. On the same WiFi, open the address at the top of the display's **Settings**, such as `http://rc-display.local`. If that doesn't open, use the one with numbers under it. Nothing changes until you press **Save**, except the [pictures](#pictures) and the time, which a display without one takes from your phone.

Anyone on the same WiFi can open this page, and change things unless you set [a PIN](#name-and-pin). It never shows saved WiFi passwords.

The WiFi setup page only joins a network. The rest is here because looking up clubs and drivers needs internet, which the display doesn't have until it has joined one.

### Profiles

A profile holds everything about following one club or system. **Add a copy** makes a new one from the one you're looking at. The one selected when you save is the one the display uses.

#### RC-Results

| Setting | |
|---|---|
| Club | Tap it and type part of the club's name, then tap the club. The names come from [RC-Results](https://www.rc-results.com/Viewer/), so the display needs internet |
| **Advanced**: Club number | For when the list can't be read. It's the number after `venueId=` in the club's address on RC-Results. Glasgow RC is 1057 |
| **Advanced**: Meeting number | 0 finds today's meeting. A number follows that meeting. Choosing another club puts it back to 0 |
| **Advanced**: Test address | Leave empty. Only for the [mock race day](../developer/simulator.md#mock-race-day-for-a-real-board) |

![Choosing a club](../images/settings-club.png)

#### RCTC

| Setting | |
|---|---|
| RCTC address | On RCTC's About page, such as `http://192.168.1.50:8080`. Give the laptop a fixed address so it doesn't change |
| **Advanced**: Event number | 0 follows the event that is on |

#### Screens

The first four are for [**Automatic**](using.md#automatic).

| Setting | |
|---|---|
| Screens | Which to step through, and in what order. Only [the ones the profile's system can show](screens.md#what-each-system-can-show) are listed |
| Go to the live race while one is on | Untick to keep stepping through your screens |
| Show the logo in breaks and with no meeting | Shows the logo from the memory card, or [several in turn](pictures.md#the-files), [when no race is on or about to start, or there is no meeting](using.md#the-logo-in-breaks) |
| Seconds on each screen | 3 to 600 |
| Drivers listed | 0 shows as many as fit. **Qualifying** turns a page after this many, and **Next drivers** always lists everyone |

### The whole display

| Setting | |
|---|---|
| Your name | Your whole name as the race lists show it, so [**My races**](screens.md#my-races) can find you. Capitals and the order of the names don't matter. A club that shows only initials needs those here |
| Your transponder numbers | With a comma between them. My races then warns you when your name is listed with another number. RC-Results only |
| Brightness | 5 to 100% |
| Race light | 0 to 100% for the [LED on the back](using.md#the-race-light). 0 is off |
| Invert the colours | Tick if the screen looks like a photo negative |
| Turn the picture upside down | For a stand that holds the board the other way up |
| Analogue clock | Tick for a dial on the **Clock** screen instead of figures |
| 12-hour time | Tick for 8:41 pm instead of 20:41, on the **Clock** screen and in the corner of the others |
| Time zone | UK, Central Europe (such as Germany) or Eastern Europe. Summer time is automatic. Below it is the time on the display and where that came from |
| WiFi networks | Add as many as you like. It joins one it can find |

### Pictures

The logos and the picture on the memory card, to replace or delete. See [Logo and pictures](pictures.md#sending-them-from-your-phone-or-pc).

### Race log

**Download race log** saves the [log of your races](race-log.md) from the memory card as a spreadsheet file.

### Name and PIN

These are under **This page**.

| Setting | |
|---|---|
| The display's name | The page's address: `rc-display` is at `http://rc-display.local`. Give each display its own name if there are several on the same WiFi. Letters, digits and dashes, up to 24 |
| PIN for changing settings | 4 to 8 digits, or none. The page then asks for it when you save, or change a picture. Anyone on the WiFi can still see the settings, download the race log and give a display without the time theirs, and the touch menu never asks for it |

Forgotten the PIN? Tap the display, then **Settings**, then **Remove the settings page's PIN**.

![Settings with a PIN set](../images/menu-settings-pin.png)

The PIN keeps other racers from changing things. It is not strong security: it crosses the WiFi unencrypted.

### Find your transponders

With an RC-Results profile you can pick your name and numbers instead of typing them:

1. Type your name, or just your surname, under **Your name**.
2. Press **Find me in the heat lists**. It looks through the heat lists of the club's last three meetings, or only the one in **Meeting number** if you have set it. It can take 10 seconds or more.
3. Tick each line that is you. There can be several if you race in more than one class or have changed transponders.
4. Press **Save**.

![Two transponders ticked](../images/settings-find-me.png)

### Backup

**Download settings** saves a file without your WiFi passwords or the PIN. **Load settings** reads one, here or on another display. It replaces the profiles and display settings but keeps the WiFi networks, name and PIN already on that display. You can also [write or edit the file yourself](settings-file.md). Press **Save** to use it.

### The page

![The settings page on a phone](../images/settings-page.png)
