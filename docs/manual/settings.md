# Settings

Open the address shown in the display's menu, or `http://rc-display.local`, on a phone or laptop on the same WiFi. Nothing changes until you press **Save**.

Anyone on the same WiFi can open this page and change things. It never shows saved WiFi passwords.

## Profiles

A profile holds everything about following one club or system. **Add a copy** makes a new one from the one you're looking at. The one selected when you save is the one the display uses.

### RC-Results

| Setting | |
|---|---|
| Venue number | The number after `venueId=` in the club's address on [rc-results.com](https://www.rc-results.com/Viewer/). Glasgow RC is 1057 |
| Meeting number | 0 finds today's meeting. A number follows that meeting |
| Test address | Leave empty. Only for the [mock race day](../developer/simulator.md#mock-race-day-for-a-real-board) |

### RCTC

| Setting | |
|---|---|
| RCTC address | On RCTC's About page, such as `http://192.168.1.50:8080`. Give the laptop a fixed address so it doesn't change |
| Event number | 0 follows the event that is on |

### Screens

The first three are for [**Automatic**](using.md#automatic).

| Setting | |
|---|---|
| Screens | Which to step through, and in what order |
| Go to the live race while one is on | Untick to keep stepping through your screens |
| Seconds on each screen | 3 to 600 |
| Drivers listed | 0 shows as many as fit |
| Brightness | 5 to 100% |

## The whole display

| Setting | |
|---|---|
| Invert the colours | Tick if the screen looks like a photo negative |
| Turn the picture upside down | For a stand that holds the board the other way up |
| WiFi networks | Add as many as you like. It joins one it can find |

## Backup

**Download settings** saves a file without your WiFi passwords. **Load settings** reads one, here or on another display. It replaces the profiles and display settings but keeps the WiFi networks already on that display. Press **Save** to use it.

## The page

![The settings page on a phone](../images/settings-page.png)
