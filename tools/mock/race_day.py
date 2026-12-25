"""A made-up race meeting that runs by the clock, for trying the display with no meeting on."""

import random
import threading
import time

DRIVERS = ["Alex Example", "Bo Sample", "Casey Test", "Dana Demo", "Eli Placeholder", "Fran O'Mock",
           "Gus Dummy", "Hal Fixture", "Ira Stub", "Jo Fake", "Kit Proxy", "Lee Trial"]
TRANSPONDERS = {name: 1000001 + i for i, name in enumerate(DRIVERS)}
PROGRAMME = [("Qualifying", 1, 1, "2wd Buggy", None), ("Qualifying", 1, 2, "4wd Buggy", None),
             ("Qualifying", 1, 3, "Stadium Truck", None), ("Finals", 1, 1, "2wd Buggy", "B"),
             ("Finals", 1, 2, "2wd Buggy", "A"), ("Finals", 1, 3, "4wd Buggy", "A")]
RACES_IN_ROUND = 3


class Race:
    def __init__(self, number, race_seconds):
        self.id = 1000 + number
        self.phase, self.round, self.number, self.class_name, self.final = PROGRAMME[number % len(PROGRAMME)]
        rng = random.Random(self.id)
        self.cars = []
        for car, name in enumerate(rng.sample(DRIVERS, 8), 1):
            pace = rng.uniform(9.5, 12.0)
            crossings, t = [], rng.uniform(1.0, 2.5)  # the first crossing comes just after the start
            while t < race_seconds:
                lap = pace * rng.uniform(0.96, 1.06) + (rng.uniform(3, 7) if rng.random() < 0.06 else 0)
                t += lap
                crossings.append((t, lap))
            self.cars.append((car, name, crossings))
        self.length = max(c[2][-1][0] for c in self.cars) + 1

    def order(self, elapsed):
        rows = []
        for car, name, crossings in self.cars:
            done = [c for c in crossings if c[0] <= elapsed]
            laps = [lap for _, lap in done]
            rows.append({"car": car, "name": name, "laps": len(done), "total": done[-1][0] if done else 0,
                         "last": laps[-1] if laps else 0, "best": min(laps) if laps else 0,
                         "best6": sum(sorted(laps)[:6]) / 6 if len(laps) >= 6 else 0})
        rows.sort(key=lambda r: (-r["laps"], r["total"], r["car"]))
        return rows


class Practice:
    """Open practice: cars come and go for an hour. RCTC only."""

    PAUSE, AVERAGE_OF = 30, 5

    def __init__(self, seconds=3600):
        self.since = time.monotonic()
        self.ended = None
        rng = random.Random(7)
        self.cars = []
        for name in DRIVERS:
            pace, t, run = rng.uniform(9.5, 12.0), rng.uniform(1, 40), 0
            crossings = []  # when, the lap it ended if any, and which run it is in
            while t < seconds:
                run += 1
                crossings.append((t, None, run))
                for _ in range(rng.randint(6, 15)):
                    lap = pace * rng.uniform(0.96, 1.06)
                    t += lap
                    crossings.append((t, lap, run))
                t += rng.uniform(self.PAUSE + 10, 120)
            self.cars.append((name, crossings))

    def rows(self):
        elapsed = (self.ended or time.monotonic()) - self.since
        rows = []
        for name, crossings in self.cars:
            seen = [c for c in crossings if c[0] <= elapsed]
            laps = [(lap, run) for _, lap, run in seen if lap]
            n = self.AVERAGE_OF
            spells = [laps[i:i + n] for i in range(len(laps) - n + 1)]
            sums = [sum(lap for lap, _ in s) for s in spells if s[0][1] == s[-1][1]]  # in one run
            if seen:
                rows.append({"name": name, "laps": len(laps), "last": laps[-1][0] if laps else None,
                             "best": min(laps)[0] if laps else None, "sum": min(sums, default=None), "runs": seen[-1][2]})
        return sorted(rows, key=lambda r: (-r["laps"], r["best"] or 0))


class RaceDay:
    """COUNTDOWN, then RACING (STOPPED if paused), then RESULT, then the next race."""

    def __init__(self, race_seconds=90, countdown_seconds=45, result_seconds=12):
        self.lock = threading.RLock()
        self.race_seconds = race_seconds
        self.countdown_seconds = countdown_seconds
        self.result_seconds = result_seconds
        self.number = 0
        self.finished = []
        self.offline_until = 0
        self.meeting_today = True
        self.practice = None  # the latest
        self.stage, self.since, self.stopped_at = "COUNTDOWN", time.monotonic(), None
        self.race = Race(0, race_seconds)

    def _enter(self, stage):
        self.stage, self.since, self.stopped_at = stage, time.monotonic(), None

    def elapsed(self):
        return (self.stopped_at or time.monotonic()) - self.since

    def update(self):
        with self.lock:
            if self.practising():
                self.since = time.monotonic()  # the race waits for it
            elif self.stage == "COUNTDOWN" and self.elapsed() >= self.countdown_seconds:
                self._enter("RACING")
            elif self.stage == "RACING" and self.elapsed() >= self.race.length:
                self.race.ended = time.time()
                self.finished.append(self.race)
                self._enter("RESULT")
            elif self.stage == "RESULT" and self.elapsed() >= self.result_seconds:
                self.number += 1
                self.race = Race(self.number, self.race_seconds)
                self._enter("COUNTDOWN")

    def action(self, name):
        with self.lock:
            self.update()
            if name == "practice" and not self.practising():  # a race that is on starts again after it
                self._enter("COUNTDOWN")
                self.practice = Practice()
            elif self.practising() and name in ("practice", "next"):
                self.practice.ended = time.monotonic()
            elif name == "next":  # to the next stage
                skip = {"COUNTDOWN": self.countdown_seconds, "RACING": self.race.length, "RESULT": self.result_seconds}[self.stage]
                self.since, self.stopped_at = time.monotonic() - skip, None
            elif name == "stop" and self.stage == "RACING":
                if self.stopped_at:
                    self.since += time.monotonic() - self.stopped_at
                    self.stopped_at = None
                else:
                    self.stopped_at = time.monotonic()
            elif name == "drop":
                self.offline_until = 0 if self.offline() else time.monotonic() + 30
            elif name == "meeting":
                self.meeting_today = not self.meeting_today
            else:
                return False
            self.update()
            return True

    def practising(self):
        return self.practice is not None and not self.practice.ended

    def offline(self):
        return time.monotonic() < self.offline_until

    def coming(self):
        """The next race to start."""
        return self.race if self.stage == "COUNTDOWN" else Race(self.number + 1, self.race_seconds)

    def programme(self, finals):
        """The round's races, for the lists of who is in them."""
        start = self.number - self.number % len(PROGRAMME) + (RACES_IN_ROUND if finals else 0)
        return [Race(n, self.race_seconds) for n in range(start, start + RACES_IN_ROUND)]

    def qualified(self):
        """The qualifying races finished since the programme last started, one for each class."""
        ran = {r.id for r in self.finished}
        return [r for r in self.programme(False) if r.id in ran]

    def rows(self):
        if self.stage == "COUNTDOWN":
            return self.race.order(-1)
        return self.race.order(self.elapsed() if self.stage == "RACING" else self.race.length)

    def countdown(self):
        return max(0, self.countdown_seconds - self.elapsed()) if self.stage == "COUNTDOWN" else 0

    def describe(self):
        r = self.race
        final = f" {r.final} Final" if r.final else ""
        stage = "STOPPED" if self.stopped_at else self.stage
        t = self.countdown() if self.stage == "COUNTDOWN" else self.elapsed()
        if self.practising():
            stage, t = "OPEN PRACTICE BEFORE IT", time.monotonic() - self.practice.since
        return {"race": f"{r.phase} race {r.number}, {r.class_name}{final}", "stage": stage, "seconds": int(t),
                "offline": self.offline(), "meeting": self.meeting_today}
