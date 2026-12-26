# What each screen shows

These pictures are drawn by the display's own code from saved race data with made-up driver names. They are not photos of a real screen.

## My races

When you race next, for the name in the [settings](settings.md#the-whole-display). Below it are the race on now, the next one and the races listed after them, with yours in blue. The first two stay while a long list turns a page every 5 seconds.

| Some races to wait | You're next | Racing now |
|---|---|---|
| ![Two races before you](../images/my-races.png) | ![You're next](../images/my-races-next.png) | ![You're racing now](../images/my-races-now.png) |

| Finals still to come | Not in any race listed | No name in the settings |
|---|---|---|
| ![Finals still to come](../images/my-races-finals.png) | ![Not in the races listed](../images/my-races-not-listed.png) | ![No name in the settings](../images/my-races-no-name.png) |

- **RC-Results:** it reads the club's heat list and final list. The finals appear once the club has published them, and later rounds of them once the finals are under way. During practice it lists only the first round of qualifying.
- **Moving up:** while a place in the final above is still to be won from yours, that race is in darker blue and the top says "if you move up". RC-Results doesn't say who won it, so you need to know yourself. RCTC says "Next drivers not final" instead.
- **RCTC:** it only gives out the drivers of this race and the next, so it can't count the races before yours. The list goes past the next race only if the club has switched on [RCTC's public data API](https://github.com/RCRaceHub/RCTimingControl/blob/main/docs/api.md#public-data-api).
- **Never somebody else's race:** it goes by your whole name, so "Smith" or "Alex" on its own finds nobody. Capitals and the order of the names don't matter.
- **Your transponders:** with your numbers in the [settings](settings.md#find-your-transponders), it warns you when the lists have your name with another number: that may be another driver of the same name, or the club may have the wrong number for you. It never goes by a number alone, as drivers lend each other transponders. It also says so if two drivers in a race have your name and it can't tell which is you. RCTC doesn't give the numbers out, so with it there is only your name.
- If it can't find your name in any list, it asks you to check it, or says whose name your transponder is listed for.
- **The time is a rough guess**, rounded down, and in fives when it is 10 minutes or more, so that you are early rather than late, and the order can change on the day. Listen for the call too.

A long class name is in smaller type. If it still doesn't fit, it is cut in the middle, so that you can see which final it is:

![Long class names](../images/my-races-long-names.png)

### How it works out the time

Neither system gives out a timetable, so the display times how far apart the races start.

- **At first it guesses** that each race takes its own length plus 1 minute, so the first times are more likely too early than too late. Once it has seen a few start, it goes by the middle one of the last 5 waits between races, so one long wait doesn't upset it.
- **Between races** with no countdown on, the time stands still when the next race is late.
- **It doesn't know about breaks.** It gives no time for a final until the finals have a countdown or have started, nor once any break has gone on for long, and says how many races are before yours instead. It does the same while the connection is lost.
- It starts again with the guess when the display restarts.
- **RCTC** needs its public data API on for this, as without it only the next race is known. Then it can still say "You're next, about 4 min".

| A place still to be won | Your name with another transponder | Your transponder with another name |
|---|---|---|
| ![Next, if you move up](../images/my-races-moving-up.png) | ![Is this you?](../images/my-races-other-transponder.png) | ![Listed for somebody else](../images/my-races-other-name.png) |

### After a restart with no connection

The display keeps the list of races in its own storage, so My races still has something to show if it restarts and can't reach the WiFi or the race data.

| Saved races | Saved, with another transponder | Settings with no WiFi |
|---|---|---|
| ![Saved races](../images/my-races-saved.png) | ![Saved races, with another transponder](../images/my-races-saved-other-transponder.png) | ![Settings with no WiFi](../images/menu-settings-no-wifi.png) |

- **Check the date at the top.** It says when the list was last saved. The display has no battery for its clock, so without a connection it can't tell whether the list is today's.
- It can't tell which races have been run since, so it doesn't count the races before yours or mark the one on now.
- It goes back to the live list by itself once it has read it, or after 3 minutes if part of it won't load. A list from another day is removed as soon as the display knows the date.
- It saves at most once a minute, only while My races is one of the chosen screens, is on screen or is needed for the [race light](using.md#the-race-light), and only for the profile and name in use.

### With RCTC

| RCTC | RCTC with its public data API on |
|---|---|
| ![RCTC](../images/my-races-rctc.png) | ![RCTC with its public data API on](../images/my-races-rctc-list.png) |

## My day

Each race you have finished today: your position, laps and best lap, for the name in the [settings](settings.md#the-whole-display). Add it to your screens or choose it from the menu.

| After three rounds | After the first | In two classes |
|---|---|---|
| ![After three rounds](../images/my-day.png) | ![After the first](../images/my-day-first.png) | ![In two classes](../images/my-day-two-classes.png) |

| Finals, one of them not finished |
|---|
| ![Finals](../images/my-day-finals.png) |

| In two classes, the next page | No results yet | No name in the settings |
|---|---|---|
| ![In two classes, the next page](../images/my-day-two-classes-page-2.png) | ![No results yet](../images/my-day-none.png) | ![No name in the settings](../images/my-day-no-name.png) |

- **Best lap** is your best of the day.
- **Last average** is your average lap in the last race: its total time divided by its laps.
- **Since race before** is how much that average has changed. Green with a minus is faster, so a setup change may have helped.
- If you race in two classes, those three are for the class you raced last, and R1 is round 1, BF1 is B final 1 and P1 is practice 1.
- Races are read between races, one at a time, so a result can take a few minutes to appear. It needs no memory card.
- **RC-Results:** after a restart it reads the whole day again.
- **RCTC:** it only gives out the last race to finish, so races are missing from before the display was switched on, from while it had no WiFi, and from before you changed the profile or your name. None show if the club hides names.
- It starts again each day, unless you chose a meeting by its number. If the referee changes a result later, it keeps the old one.
- **It goes by your whole name**, as results don't have transponders. If two drivers in a race have it, it says so and shows no result. If somebody with your name races in another class, it can't tell, and their races are listed too.
- With RC-Results, a final you moved up to is missing, as its results don't name who moved up.

## Practice

For open practice with RCTC, where cars come and go with no heats. It comes up by itself in Automatic while practice is on, and gives way when a race is called to the grid. It is also in the menu, where it keeps the last practice for up to 12 hours after it ends.

| Your laps | Everybody, fastest lap first | Your car isn't listed |
|---|---|---|
| ![Your laps](../images/practice.png) | ![Everybody's laps](../images/practice-cars.png) | ![Not timed yet](../images/practice-not-listed.png) |

| Before your first lap | Several cars with your name | Practice has ended |
|---|---|---|
| ![Before the first lap](../images/practice-first-lap.png) | ![Several cars with your name](../images/practice-two-cars.png) | ![Practice has ended](../images/practice-ended.png) |

| Connection lost | No practice on |
|---|---|
| ![Connection lost](../images/practice-lost.png) | ![No practice on](../images/practice-none.png) |

- **Your laps** stay for 10 seconds, then a page of the list for 5. With no name in the [settings](settings.md#the-whole-display) there is only the list.
- **It needs a newer RCTC than 0.2.0-alpha.6**, which doesn't give out practice times. With an older one, Practice says "No practice on".
- **Your name:** RCTC lists only the cars it has a name for, from the entries of the event the practice belongs to. Otherwise, ask race control to name your transponder on their practice page. It goes by your whole name, as RCTC doesn't give out transponder numbers.
- **Recent laps** are the ones the display saw, newest first. A dash is a lap that went by while it couldn't see, such as with the WiFi down. They start again when the display restarts.
- **Average** is over your best few laps in a row. The club chooses how many.
- If only the practice times stop coming, it says "Practice times not updating" for about a minute, then goes back to the other screens.
- Practice laps don't go in the [race log](race-log.md).

## Race screens

| Live race, RC-Results | Live race, RCTC | Race stopped, RCTC |
|---|---|---|
| ![Live race, RC-Results](../images/live-racing.png) | ![Live race, RCTC](../images/live-rctc.png) | ![Race stopped, RCTC](../images/live-rctc-stopped.png) |

| On the grid | Now and next, racing | Now and next, waiting |
|---|---|---|
| ![On the grid](../images/live-grid.png) | ![Now and next, racing](../images/now-next-racing.png) | ![Now and next, waiting](../images/now-next-waiting.png) |

| Before the first lap | Last result |
|---|---|
| ![Before the first lap](../images/live-no-laps.png) | ![Last result](../images/last-result.png) |

| Qualifying, RC-Results | Qualifying by best run, RC-Results | Qualifying, RCTC |
|---|---|---|
| ![Qualifying, RC-Results](../images/qualifying-rounds.png) | ![Qualifying by best run, RC-Results](../images/qualifying-best.png) | ![Qualifying, RCTC](../images/qualifying-rctc.png) |

| Next drivers, RC-Results | Next drivers, RCTC |
|---|---|
| ![Next drivers, RC-Results](../images/next-drivers.png) | ![Next drivers, RCTC](../images/next-drivers-rctc.png) |

| Clock | Clock, 12-hour | Clock, analogue |
|---|---|---|
| ![Clock](../images/clock.png) | ![Clock, 12-hour](../images/clock-12-hour.png) | ![Clock, analogue](../images/clock-analogue.png) |

Choose how the clock looks under [**Settings**, **Display**](settings.md). 12-hour time also changes the times on the other screens:

| Now and next, with 12-hour time | Weather, with 12-hour time | Analogue clock, with a problem |
|---|---|---|
| ![Now and next, with 12-hour time](../images/now-next-12-hour.png) | ![Weather, with 12-hour time](../images/weather-12-hour.png) | ![Analogue clock, with a problem](../images/clock-analogue-problem.png) |

**Qualifying** shows the class on track or up next, or each class in turn when it can't tell which that is. Long lists turn a page every 5 seconds, and in Automatic they carry on from where they stopped.

| Weather | Weather, just switched on | Weather, with a message |
|---|---|---|
| ![Weather](../images/weather.png) | ![Weather, just switched on](../images/weather-start.png) | ![Weather, with a message](../images/weather-message.png) |

**Weather** needs a [sensor on the stand](sensor.md). The graph starts again each time the display is switched on.

Kept on screen after the race ends:

| Live race, finished |
|---|
| ![Live race, finished](../images/live-finished.png) |

Chosen from the menu before there is anything to show:

| No race on | No races yet | No results yet |
|---|---|---|
| ![No race on](../images/live-none.png) | ![No races yet](../images/now-next-none.png) | ![No results yet](../images/last-result-none.png) |

| No qualifying order yet | No drivers listed yet | No races listed yet |
|---|---|---|
| ![No qualifying order yet](../images/qualifying-none.png) | ![No drivers listed yet](../images/next-drivers-none.png) | ![No races listed yet](../images/my-races-none.png) |

| Picture, with a track map | Picture, with only a logo | At start-up |
|---|---|---|
| ![Picture, with a track map](../images/picture.png) | ![Picture, with only a logo](../images/picture-logo.png) | ![At start-up](../images/picture-start.png) |

**Picture** needs a [picture on a microSD card](pictures.md). These are examples.

| No weather sensor |
|---|
| ![No weather sensor](../images/weather-none.png) |

## What each system can show

The menu and the settings offer only the screens the profile's system has the data for. Both have them all, with different details, except for Practice:

| | RC-Results (RC-Timing) | RCTC |
|---|---|---|
| **My races** | When you race next and roughly how long that is, the race on now and all those still to come that are listed | Whether you are in this race or the next one. The later races too, without their drivers, if its public data API is on |
| **My day** | Your position, laps and best lap in each race today | The same, for races since the display was switched on |
| **Live race** | Laps, best laps, gaps and time raced | Laps, last laps, gaps and time left. Says when the race is stopped |
| **Now and next** | Class and round on track, time raced, number of the next race. Between races, the next class and a countdown | Class and round on track and next, time left |
| **Last result** | Laps, best laps and gaps | Laps, best laps and gaps |
| **Qualifying** | Points, or none if the club ranks by best run, and each driver's best run as laps / time. Updated after each race | Points or laps, and best laps. Live during a heat if the class is ranked on points |
| **Next drivers** | Who is in the next race, with car numbers. "BumpUp" is a place still to be won in the final below | Who is in the next race, in grid order |
| **Practice** | Not offered | Your laps and everybody's best during open practice. By itself or from the menu, so it isn't one of the screens to choose for Automatic |
| **Clock** | Time and date | Time and date |
| **Weather** | From the stand's own sensor | From the stand's own sensor |
| **Picture** | From the microSD card | From the microSD card |

If you switch a profile to a system that can't show one of its screens, the display skips that screen. The profile keeps it for when you switch back.

## Menu and WiFi

Tap the screen for the menu.

| Menu, on Automatic | Menu, staying on one screen | Settings in the menu |
|---|---|---|
| ![Menu, on Automatic](../images/menu.png) | ![Menu, staying on one screen](../images/menu-chosen.png) | ![Settings in the menu](../images/menu-settings.png) |

| Menu, with RCTC |
|---|
| ![Menu, with RCTC](../images/menu-rctc.png) |

| Profile | Screens | Display |
|---|---|---|
| ![Choosing a profile](../images/menu-profiles.png) | ![Screens for Automatic](../images/menu-screens.png) | ![Display settings](../images/menu-display.png) |

| With more than four profiles |
|---|
| ![Many profiles](../images/menu-profiles-many.png) |

| Memory card | An update on the card | The same version |
|---|---|---|
| ![Memory card in the settings](../images/menu-card.png) | ![Update found](../images/update-found.png) | ![The same version](../images/update-same.png) |

| No update on the card | Another file | A damaged file |
|---|---|---|
| ![No file](../images/update-no-file.png) | ![Not an update](../images/update-wrong-file.png) | ![Not updated](../images/update-failed.png) |

[Updating from a memory card](updating.md) has the rest.

| WiFi setup | Connecting | Connected |
|---|---|---|
| ![WiFi setup](../images/wifi-setup.png) | ![Connecting](../images/wifi-connecting.png) | ![Connected](../images/wifi-connected.png) |

## Waiting and problems

The last data stays on screen when a connection drops, with the problem along the bottom.

| Loading a profile | No meeting today | WiFi lost |
|---|---|---|
| ![Loading a profile](../images/loading.png) | ![No meeting today](../images/no-meeting.png) | ![WiFi lost](../images/error-wifi-lost.png) |

| Connection lost, on the Picture screen | No picture on the card | No card | A picture it can't show |
|---|---|---|---|
| ![Connection lost, on the Picture screen](../images/picture-problem.png) | ![No picture on the card](../images/picture-none.png) | ![No card](../images/picture-no-card.png) | ![A picture it can't show](../images/picture-progressive.png) |

| RC-Results not reachable | RCTC not reachable |
|---|---|
| ![RC-Results not reachable](../images/error-rc-results.png) | ![RCTC not reachable](../images/error-rctc.png) |

## Settings page

Opened from a phone or laptop on the same WiFi. These images are browser screenshots of the real page with example settings.

![Settings page](../images/settings-page.png)

Under **Screens**, it says what each one shows with the profile's system.

| RC-Results | RCTC |
|---|---|
| ![Screens with RC-Results](../images/settings-screens-rc-results.png) | ![Screens with RCTC](../images/settings-screens-rctc.png) |
