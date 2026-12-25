"""The mock race day as RCTimingControl's spectator board endpoints, following its docs/api.md."""

import time


def _race(r, status):
    return {"raceId": r.id, "label": f"{r.phase} {r.round} — {r.class_name}",
            "roundType": "FINAL" if r.final else "QUALIFIER", "roundNumber": r.round, "className": r.class_name,
            "heatNumber": r.number, "finalLetter": r.final, "status": status, "classColour": None,
            "bumpUpPlaces": 0, "finalsRound": None}


def _ms(seconds):
    return round(seconds * 1000) or None


def now_next(day):
    from race_day import Race
    current = following = None
    if day.meeting_today:
        if day.stage == "RACING":
            current = _race(day.race, "STOPPED" if day.stopped_at else "RUNNING")
        if day.stage == "COUNTDOWN":
            following = _race(day.race, "GRID" if day.countdown() <= 30 and not day.practising() else "PENDING")
        else:
            following = _race(Race(day.number + 1, day.race_seconds), "PENDING")
    last = _race(day.finished[-1], "FINISHED") if day.finished and day.meeting_today else None
    return {"eventId": 1 if day.meeting_today else None, "eventName": "Mock Race Day" if day.meeting_today else None,
            "currentRace": current, "nextRace": following, "lastCompletedRace": last}


def live_timing(day, race_id):
    if race_id != day.race.id or day.stage == "COUNTDOWN":
        return []
    rows = day.rows()
    out = []
    for pos, r in enumerate(rows, 1):
        same_lap = r["laps"] == rows[0]["laps"]
        out.append({"entryId": r["car"], "driverName": r["name"], "carNumber": str(r["car"]), "position": pos,
                    "lapsCompleted": r["laps"], "lastLapMs": _ms(r["last"]), "bestLapMs": _ms(r["best"]),
                    "lapsDown": rows[0]["laps"] - r["laps"], "totalTimeMs": _ms(r["total"]),
                    "gapToLeaderMs": round((r["total"] - rows[0]["total"]) * 1000) if pos > 1 and same_lap else None,
                    "finished": day.stage == "RESULT"})
    return out


def clock(day, race_id):
    if race_id != day.race.id:
        return None
    elapsed = 0 if day.stage == "COUNTDOWN" else round(day.elapsed() * 1000)
    duration = day.race_seconds * 1000
    return {"raceId": race_id, "status": "RUNNING", "elapsedMs": elapsed, "durationMs": duration,
            "remainingMs": max(0, duration - elapsed), "running": day.stage == "RACING" and not day.stopped_at}


def _order(race, elapsed=None):
    return [{"position": pos, "entryId": x["car"], "driverName": x["name"], "carNumber": str(x["car"]),
             "points": pos - 1, "lapsCompleted": x["laps"], "bestLapMs": _ms(x["best"])}
            for pos, x in enumerate(race.order(race.length if elapsed is None else elapsed), 1)]


def qualifying(day):
    tables = [{"eventClassId": r.id, "className": r.class_name, "rows": [{**x, "rounds": [], "heat": None} for x in _order(r)]}
              for r in day.qualified()]
    return {"eventId": 1, "eventName": "Mock Race Day", "tables": tables if day.meeting_today else []}


def live_qualifying(day):
    if not day.meeting_today or day.stage != "RACING" or day.race.final:
        return {"eventId": 1, "eventName": "Mock Race Day", "phase": "NONE", "roundType": None, "rows": [], "roundRows": []}
    return {"eventId": 1, "eventName": "Mock Race Day", "phase": "LIVE", "className": day.race.class_name,
            "roundType": "QUALIFIER", "rows": [{**x, "live": False, "waiting": False} for x in _order(day.race, day.elapsed())], "roundRows": []}


def ticker(day):
    race = day.coming()
    names = [name for _, name, _ in race.cars] if day.meeting_today else []
    return {"nextRace": _race(race, "PENDING")["label"] if names else None, "nextDrivers": names, "marshals": [],
            "currentMarshals": [], "marshalsPending": False, "topQualifiers": []}


def practice(day):
    """Open practice, from the code of RCTC after 0.2.0-alpha.6: it isn't in its docs/api.md yet."""
    p = day.practice
    if not p:
        return {"status": "NONE", "sessionName": None, "bestLapN": None, "rows": []}
    ms = lambda seconds: seconds and _ms(seconds)
    rows = [{"position": pos, "name": r["name"], "laps": r["laps"], "bestLapMs": ms(r["best"]), "bestConsecutiveNMs": ms(r["sum"]),
             "lastLapMs": ms(r["last"]), "runs": r["runs"]} for pos, r in enumerate(p.rows(), 1)]
    return {"status": "STOPPED" if p.ended else "RUNNING", "sessionName": "Mock practice", "bestLapN": p.AVERAGE_OF, "rows": rows}


def races(day):
    """The race list of the public data API, which a real RCTC has switched off until the club turns it on."""
    from race_day import PROGRAMME, Race
    start = day.number - day.number % len(PROGRAMME)
    done = {r.id for r in day.finished}
    status = {"COUNTDOWN": "PENDING", "RACING": "STOPPED" if day.stopped_at else "RUNNING", "RESULT": "FINISHED"}[day.stage]
    return [_race(r, status if r.id == day.race.id else "FINISHED" if r.id in done else "PENDING")
            for r in (Race(n, day.race_seconds) for n in range(start, start + len(PROGRAMME)))]


def _result_rows(r):
    return [{"position": pos, "entryId": x["car"], "driverName": x["name"], "carNumber": str(x["car"]),
             "lapsCompleted": x["laps"], "totalTimeMs": round(x["total"] * 1000), "bestLapMs": _ms(x["best"]),
             "gapToLeaderMs": None, "dnf": False, "dns": False} for pos, x in enumerate(r.order(r.length), 1)]


def results(day):
    if not day.finished or not day.meeting_today:
        return {"eventId": None, "eventName": None, "race": None, "results": [], "legs": None}
    r = day.finished[-1]
    return {"eventId": 1, "eventName": "Mock Race Day", "race": _race(r, "FINISHED"), "results": _result_rows(r), "legs": None}


def race_result(day, race_id):
    """A finished race with every driver's laps, in the order RCTC writes it."""
    for r in day.finished:
        if r.id == race_id:
            laps = [{"lapNumber": n, "entryId": car, "position": 1, "lapTimeMs": round(lap * 1000)}
                    for car, _, crossings in r.cars for n, (_, lap) in enumerate(crossings, 1)]
            when = time.strftime("%Y-%m-%dT%H:%M:%S.000Z", time.gmtime(r.ended))
            return {"raceId": r.id, "raceLabel": _race(r, "FINISHED")["label"], "finishedAt": when,
                    "positions": _result_rows(r), "lapHistory": laps, "clubBranding": {"clubName": "Mock RC Club", "logoUrl": None}}
    return None
