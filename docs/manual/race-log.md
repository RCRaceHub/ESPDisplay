# Race log

With a microSD card in the display, each race you finish is added to a file you can open in a spreadsheet. Everything else works without a card.

!!! warning "Not tried at a real meeting yet"
    On a real display it has logged mock race days and a past meeting from RC-Results.

## Setting it up

1. Put in a microSD card of 32GB or less, formatted as FAT32.
2. Set **Your name** on the [settings page](settings.md), exactly as the race lists show it. Only races with that name in them are logged.

The settings page says, under **Race log**, how many races it has added since it was switched on, or what went wrong. It doesn't matter which screen is showing.

## Getting the file

Open the [settings page](settings.md#on-a-phone-or-laptop) on a phone or computer on the same WiFi. Under **Race log**, press **Download race log**. It saves a copy of `race-log.csv`, and the log on the card stays as it is. The display's screen and touch stand still while it sends the file: usually for a second or two, but for up to half a minute if your phone loses the WiFi halfway.

![Race log on the settings page](../images/settings-race-log.png)

You can also switch the display off, move the card to a computer and open `race-log.csv` there. Do that if the file is too large to download, which takes many seasons.

The log goes on from one meeting to the next. To start a new one, delete or rename the file on the card.

## What is in it

One row for each race:

| | RC-Results | RCTC |
|---|---|---|
| Date, event, round, race, class and car number | Yes | Yes |
| Position, number of drivers, laps, total time and best lap | Yes | Yes |
| Every lap time, from the **Lap 1** column on | Yes | Yes |
| Time | When the display saw the race end | When the race finished |
| Temperature, with a [weather sensor](sensor.md) | Yes | Yes |
| Whether you didn't start or finish | No | Yes |

Times are in seconds.

## Good to know

- Races are read between races, not during them, so a row can take a few minutes to appear.
- **RC-Results:** switched on late, it fills in the races you have already had that day. Those have no time or temperature, and nor does a race whose result comes out after the next one has started.
- **RCTC:** it only sees the last race to finish, so one that ends while the display is off or has no WiFi may be missed. A race that is run again gets a second row. If the club hides your name or shows only initials, none of your races are logged.
- The result is saved as it was when first read. If the referee changes it later, the log keeps the old one.
- If two drivers in a race have your name, the row says so and has no result, so you never get somebody else's.
- In a country where spreadsheets use a decimal comma, choose **English** as the language when you import the file.
