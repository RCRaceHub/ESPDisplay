# The settings file

Everything you can change is in one JSON file, kept on the display. The touch menu, the [settings page](settings.md) and its **Backup** all work on this same file. [example-settings.json](example-settings.json) is a complete one.

To write or edit one on a computer, start from the example or from **Download settings**, then use **Load settings** and **Save** on the settings page. It needs at least one profile, and there is room for 20 profiles and 20 networks. Any other setting you leave out gets its default below (a new display starts with `my-races` and `live`, and `followRace` off), and numbers out of range are moved into range.

The display can also [save it to a microSD card](settings.md#on-a-memory-card), as `rc-display.json`. That copy is complete: it has the WiFi passwords, name and PIN, and loading it brings them back.

Loading a file on the settings page replaces the profiles and display settings. The display keeps its own name and PIN and the WiFi networks it already has, and adds the file's only if they have a password.

| | Default | Where it can be changed | |
|---|---|---|---|
| `version` | 2 | | The layout of the file. Files from before it had one still load |
| **`display`** | | | For the whole display |
| `racer` | empty | Page | Your whole name, as the race lists show it, for `my-races` and `my-day` |
| `transponders` | empty | Page | Your transponder numbers, such as `1234567, 7654321`. RC-Results only |
| `brightness` | 80 | Menu, page | 5 to 100 |
| `led` | 50 | Menu, page | 0 to 100, the brightness of the [race light](using.md#the-race-light). 0 is off |
| `upsideDown` | false | Menu, page | For a stand that holds the board the other way up |
| `invertColours` | false | Menu, page | For a board that looks like a photo negative |
| `analogueClock` | false | Menu, page | The **Clock** screen as a dial instead of figures |
| `twelveHour` | false | Menu, page | The time as 8:41 pm instead of 20:41, on every screen |
| `timeZone` | Europe/London | Menu, page | `Europe/London`, `Europe/Berlin` or `Europe/Helsinki`. Other countries with the same time use one of these |
| `hostName` | rc-display | Page | The settings page is at `http://<this>.local`. Ignored when a file is loaded there |
| `pin` | empty | Page | 4 to 8 digits, needed to save on the settings page. Left out of downloads, and ignored when a file is loaded there |
| **`networks`** | none | | WiFi networks. It joins one it can find |
| `ssid` | | WiFi setup, page | The network's name |
| `password` | | WiFi setup, page | Left out of downloads. A network without one is ignored when the file is loaded, unless the display knows it already |
| **`active`** | 0 | Menu, page | The profile in use, counting from 0 |
| **`profiles`** | Glasgow RC, RCTC | | At least one |
| `name` | New profile | Page | |
| `source` | rc-results | Page | `rc-results` or `rctc` |
| `venueId` | 0 | Page | RC-Results: the club's number, which the page shows as its name |
| `meetingId` | 0 | Page | RC-Results: 0 finds today's meeting |
| `siteUrl` | empty | Page | RC-Results: only for the mock race day. One that isn't a web address is ignored |
| `rctcUrl` | empty | Page | RCTC: such as `http://192.168.1.50:8080` |
| `eventId` | 0 | Page | RCTC: 0 follows the event that is on |
| `views` | now-next, last-result, clock | Menu, page | What **Automatic** steps through, in order: `my-races`, `my-day`, `live`, `now-next`, `last-result`, `qualifying`, `next-drivers`, `clock`, `weather`, `picture`. Any the `source` can't show are kept but skipped |
| `followRace` | true | Menu, page | Whether **Automatic** goes to the live race while one is on |
| `logoInBreaks` | true | Menu, page | Whether **Automatic** shows `logo.jpg`, and `logo2.jpg` to `logo4.jpg`, [in breaks and with no meeting](using.md#the-logo-in-breaks) |
| `dwellSec` | 10 | Menu, page | Seconds on each screen, 3 to 600 |
| `rows` | 0 | Menu, page | Drivers listed, up to 30. 0 shows as many as fit |

A downloaded file has no WiFi passwords in it. If you add them by hand, keep that copy to yourself.
