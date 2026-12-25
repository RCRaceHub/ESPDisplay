"""Tests for the mock race day. Run with: make test"""

import sys
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/mock"))
import rc_results  # noqa: E402
import rctc  # noqa: E402
from race_day import RaceDay  # noqa: E402


class RaceDayTest(unittest.TestCase):
    def setUp(self):
        self.now = 1000.0
        patch = mock.patch("race_day.time.monotonic", lambda: self.now)
        patch.start()
        self.addCleanup(patch.stop)
        self.day = RaceDay(race_seconds=60, countdown_seconds=40, result_seconds=10)

    def wait(self, seconds):
        self.now += seconds
        self.day.update()

    def test_runs_through_a_race_and_on_to_the_next(self):
        self.assertEqual(self.day.stage, "COUNTDOWN")
        self.wait(40)
        self.assertEqual(self.day.stage, "RACING")
        self.wait(self.day.race.length)
        self.assertEqual(self.day.stage, "RESULT")
        self.wait(10)
        self.assertEqual(self.day.stage, "COUNTDOWN")
        self.assertEqual([r.number for r in self.day.finished], [1])
        self.assertEqual(self.day.race.number, 2)

    def test_running_order_is_by_laps_then_time(self):
        self.wait(40)
        self.wait(45)
        rows = self.day.rows()
        self.assertEqual(rows, sorted(rows, key=lambda r: (-r["laps"], r["total"])))
        self.assertGreater(rows[0]["laps"], 1)

    def test_a_stopped_race_holds_its_clock(self):
        self.wait(40)
        self.wait(20)
        self.day.action("stop")
        self.wait(100)
        self.assertEqual(self.day.elapsed(), 20)
        self.assertEqual(rctc.now_next(self.day)["currentRace"]["status"], "STOPPED")
        self.assertFalse(rctc.clock(self.day, self.day.race.id)["running"])
        self.day.action("stop")
        self.wait(5)
        self.assertEqual(self.day.elapsed(), 25)

    def test_dropped_connection_comes_back(self):
        self.day.action("drop")
        self.assertTrue(self.day.offline())
        self.wait(30)
        self.assertFalse(self.day.offline())

    def test_rc_results_bar_colour_follows_the_countdown(self):
        for wait, colour in ((0, "Black"), (15, "Orange"), (17, "Red"), (8, "Green")):
            self.wait(wait)
            self.assertIn(f"background-color: {colour};", rc_results.live(self.day))

    def test_qualifying_order_and_next_drivers(self):
        self.assertEqual(rctc.live_qualifying(self.day)["phase"], "NONE")
        self.assertIn("Heat List", rc_results.meeting(self.day))
        self.assertIsNone(rc_results.listing(self.day, rc_results.FINAL_LIST))
        self.assertEqual(rctc.ticker(self.day)["nextDrivers"], [name for _, name, _ in self.day.race.cars])
        for _ in range(3):
            self.wait(40)
            self.assertEqual(rctc.live_qualifying(self.day)["className"], self.day.race.class_name)
            self.wait(self.day.race.length)
            self.wait(10)
        self.assertIn("Final List", rc_results.meeting(self.day))
        self.assertIn("Race 1 - 2wd Buggy B Final", rc_results.listing(self.day, rc_results.FINAL_LIST))
        self.assertEqual([t["className"] for t in rctc.qualifying(self.day)["tables"]],
                         ["2wd Buggy", "4wd Buggy", "Stadium Truck"])
        self.assertIn(rctc.qualifying(self.day)["tables"][2]["rows"][0]["driverName"].replace("'", "&#x27;"),
                      rc_results.listing(self.day, rc_results.QUALIFYING))

    def test_no_meeting_today(self):
        today = rc_results.venue(self.day)
        self.day.action("meeting")
        self.assertNotEqual(rc_results.venue(self.day), today)
        self.assertIsNone(rctc.now_next(self.day)["eventName"])

    def test_open_practice(self):
        self.assertEqual(rctc.practice(self.day)["status"], "NONE")
        self.wait(45)  # racing
        self.day.action("practice")
        self.wait(300)
        self.assertEqual(rctc.now_next(self.day)["nextRace"]["status"], "PENDING")  # the race waits
        now = rctc.practice(self.day)
        self.assertEqual(now["status"], "RUNNING")
        self.assertEqual([r["laps"] for r in now["rows"]], sorted((r["laps"] for r in now["rows"]), reverse=True))
        for r in now["rows"]:
            self.assertGreaterEqual(r["bestConsecutiveNMs"], 5 * r["bestLapMs"])
        self.day.action("practice")
        self.wait(20)
        self.assertEqual(rctc.practice(self.day)["status"], "STOPPED")
        self.assertEqual(rctc.practice(self.day)["rows"], now["rows"])
        self.wait(20)
        self.assertEqual(self.day.stage, "RACING")

    def test_an_unknown_action_or_race_is_refused(self):
        self.assertFalse(self.day.action("explode"))
        self.assertIsNone(rc_results.race(self.day, 5))
        self.assertIsNone(rctc.clock(self.day, 5))


if __name__ == "__main__":
    unittest.main()
