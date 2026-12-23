"""The mock race day as RC-Results.com pages, with the same markup as the pages in test/host/fixtures."""

import time
from html import escape

from race_day import RACES_IN_ROUND, TRANSPONDERS


VENUE, MEETING = 1, 2
HEAT_LIST, QUALIFYING, FINAL_LIST = 1, 2, 3


def _page(body):
    return ('<!DOCTYPE html>\n<html lang="en-gb">\n<head><title>RC-Results</title></head>\n<body>\n'
            '<div class="container body-content">\n' + body + '\n<hr /><footer><p>Mock race day</p></footer>\n</div></body></html>')


def _table(rows, live, race_id=0):
    names = ["Pos", "Car", "Driver", "Result", "Best6", "Best"] + (["Predicted"] if live else [])
    head = "".join(f'<th scope="col">\n{n}            </th>\n' for n in names)
    body = ""
    for pos, r in enumerate(rows, 1):
        result = f'{r["laps"]} / {r["total"]:.2f}'
        name = escape(r["name"], quote=True)
        if race_id:
            name = f'<a href="/Viewer/Main/DriverResult?raceId={race_id}&amp;driverId={TRANSPONDERS[r["name"]]}">{name}</a>'
        cells = [pos, r["car"], name]
        times = [result, f'{r["best6"]:.2f}', f'{r["best"]:.2f}'] + ([result] if live else [])
        body += "<tr>\n" + "".join(f"<td>{c}</td>\n" for c in cells)
        body += "".join(f'<td class="text-right">{t}</td>\n' for t in times) + "</tr>\n"
    return f"<div>\n<table>\n<thead>\n<tr>\n{head}</tr>\n</thead>\n<tbody>\n{body}</tbody>\n</table>\n</div>"


def _name(race):
    return race.class_name + (f" - {race.final} Final" if race.final else "")


def _heading():
    return (f'<h4><a href="/Viewer/Main/VenueMeetings?venueId={VENUE}">Mock RC Club</a></h4>\n'
            f'<h4><a href="/Viewer/Main/MeetingSummary?meetingId={MEETING}">'
            f'{time.strftime("%d/%m/%Y")} - Mock Race Day</a></h4>\n')


def venue(day):
    when = time.localtime(None if day.meeting_today else time.time() - 7 * 86400)
    months = "Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec".split()
    date = f"{when.tm_mday:02d}-{months[when.tm_mon - 1]}-{when.tm_year}"
    link = f'<a href="/Viewer/Main/MeetingSummary?meetingId={MEETING}">'
    return _page(f"<table><tbody>\n<tr>\n<td>{link}{date}</a></td>\n<td>{link}Mock Race Day</a></td>\n</tr>\n</tbody></table>")


def live(day):
    r, seconds = day.race, int(day.countdown() if day.stage != "RACING" else day.elapsed())
    colour = "Green" if day.stage == "RACING" else "Black"
    if day.stage == "COUNTDOWN" and seconds <= 30:
        colour = "Red" if seconds <= 10 else "Orange"
    return _page(f'<div id="Content">\n{_heading()}<p>\n    Round {r.round} (of 1) - {r.phase}<br/>\n'
                 f"    Race {r.number} (of {RACES_IN_ROUND}) - {_name(r)}<br/>\n    Duration: {day.race_seconds // 60}:{day.race_seconds % 60:02d}\n</p>\n"
                 f'<div id="State">\n<div id="rectangle" style="width:100%; height:40px; background-color: {colour};"></div>\n'
                 f"<h1>Race {r.number}&nbsp;&nbsp;&nbsp;&nbsp;{seconds // 60}:{seconds % 60:02d}</h1></div>\n"
                 f'<div id="Results">\n{_table(day.rows(), True)}</div></div>\n<div id="StatusLower"><b>Initialising</b></div>')


def _listing(title, tables):
    body = ""
    for name, heads, rows in tables:
        head = "".join(f'<th scope="col">\n{h}            </th>\n' for h in heads)
        cells = "".join("<tr>\n" + "".join(f'<td class="listing-col"><text >{escape(str(c))}</text></td>\n' for c in r)
                        + "</tr>\n" for r in rows)
        body += (f"<div>\n<h3>{escape(name)}</h3>\n<h4></h4>\n<table>\n<thead>\n<tr>\n{head}</tr>\n</thead>\n"
                 f"<tbody>\n{cells}</tbody>\n</table>\n</div>\n")
    return _page(f"{_heading()}<h2>{title}</h2>\n<h3></h3>\n<h4></h4>\n{body}")


def _listings(day):
    names = {HEAT_LIST: "Heat List"}
    if day.qualified():
        names[QUALIFYING] = "Qualifying - Round 1"
    if len(day.qualified()) == len(day.programme(False)):
        names[FINAL_LIST] = "Final List"
    return names


def listing(day, listing_id):
    title = _listings(day).get(listing_id)
    if not title:
        return None
    if listing_id == QUALIFYING:
        return _listing(title, [(r.class_name, ["Pos", "Name", "Best", "Points"],
                                 [(pos, x["name"], f'{x["laps"]} / {x["total"]:.2f}', pos - 1)
                                  for pos, x in enumerate(r.order(r.length), 1)]) for r in day.qualified()])
    return _listing(title, [(f"Race {r.number} - {r.class_name}" + (f" {r.final} Final" if r.final else ""),
                             ["Car", "Name", "Transponder"], [(car, name, TRANSPONDERS[name]) for car, name, _ in r.cars])
                            for r in day.programme(listing_id == FINAL_LIST)])


def clubs():
    """What the display answers when its settings page asks for the clubs (lib/core/src/club_list.cpp)."""
    names = {VENUE: "Mock RC Club", 1057: "Glasgow RC", 27: "Lothian RCCC", 1134: "Stonehaven & District RCC"}
    return {"done": True, "problem": "", "clubs": [{"id": i, "name": n} for i, n in names.items()]}


def drivers(name):
    """What the display answers when its settings page looks for a racer (lib/core/src/driver_search.cpp)."""
    asked = {w for w in name.lower().split() if len(w) > 1}
    found = [{"name": n, "transponder": t, "class": "2wd Buggy"} for n, t in TRANSPONDERS.items() if asked & set(n.lower().split())]
    return {"done": True, "problem": "", "note": "", "drivers": found}


def meeting(day):
    listings = "".join(f'<div><a href="/Viewer/Main/Listing?listingId={i}">{name}</a></div>\n'
                       for i, name in _listings(day).items())
    links = "".join(f'<div>\n<a href="/Viewer/Main/RaceResult?raceId={r.id}">Race {r.number} - {_name(r)}</a>\n</div>\n'
                    for r in day.finished)
    return _page(_heading() + listings + links)


def race(day, race_id):
    for r in day.finished:
        if r.id == race_id:
            return _page(f"{_heading()}<h3>{r.phase} - Round {r.round}</h3>\n<h3>Race {r.number} - {_name(r)}</h3>\n"
                         + _table(r.order(r.length), False, r.id))
    return None


def driver(day, race_id, driver_id):
    """A driver's laps in one race."""
    for r in day.finished:
        for _, name, crossings in r.cars if r.id == race_id else []:
            if TRANSPONDERS[name] == driver_id:
                rows = "".join(f'<tr>\n<td>{n}</td>\n<td class="text-right">{lap:.2f}</td>\n</tr>\n' for n, (_, lap) in enumerate(crossings, 1))
                return _page(f"{_heading()}<h3>{r.phase} - Round {r.round}</h3>\n<h3>Race {r.number} - {_name(r)}</h3>\n"
                             f"<table>\n<tbody>\n<tr>\n<td><b>Driver</b> </td>\n<td>{escape(name)}</td>\n</tr>\n</tbody>\n</table>\n"
                             '<table>\n<thead>\n<tr>\n<th scope="col">\nLap            </th>\n<th scope="col">\nTime            </th>\n'
                             f"</tr>\n</thead>\n<tbody>\n{rows}</tbody>\n</table>")
    return None
