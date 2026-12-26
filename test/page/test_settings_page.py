"""Uses the settings page in a real browser, against the simulator's settings server.

Needs Playwright: pip install -r test/page/requirements.txt && playwright install chromium
Run with: python test/page/test_settings_page.py
"""

import base64
import json
import os
import re
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

from playwright.sync_api import expect, sync_playwright

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/mock"))
import server  # noqa: E402
from race_day import RaceDay  # noqa: E402


def profile(**values):
    return {"name": "Club", "source": "rc-results", "venueId": 1057, "meetingId": 0, "siteUrl": "", "rctcUrl": "",
            "eventId": 0, "views": ["now-next", "clock"], "followRace": True, "logoInBreaks": True, "dwellSec": 10, "rows": 0, **values}


class SettingsPageTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.play = sync_playwright().start()
        cls.browser = cls.play.chromium.launch(executable_path=os.environ.get("CHROMIUM") or None)

    @classmethod
    def tearDownClass(cls):
        cls.browser.close()
        cls.play.stop()

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.file = Path(folder.name) / "settings.json"
        self.file.write_text(json.dumps({
            "version": 2, "active": 0,
            "display": {"racer": "", "transponders": "", "brightness": 80, "led": 50, "upsideDown": False, "invertColours": False, "analogueClock": False,
                        "twelveHour": False, "timeZone": "Europe/London", "hostName": "rc-display"},
            "networks": [{"ssid": "Track", "password": "secret"}],
            "profiles": [profile(), profile(name="<b>RCTC</b>", source="rctc", rctcUrl="http://10.0.0.2:8080")]}))
        self.card = Path(folder.name) / "card"
        self.card.mkdir()
        web = server.serve(0, RaceDay(), self.file, "127.0.0.1", self.card)
        threading.Thread(target=web.serve_forever, daemon=True).start()
        self.addCleanup(web.server_close)
        self.addCleanup(web.shutdown)
        self.page = self.browser.new_page(viewport={"width": 390, "height": 844})
        self.addCleanup(self.page.close)
        self.errors = []
        self.page.on("pageerror", lambda e: self.errors.append(str(e)))
        self.page.goto(f"http://127.0.0.1:{web.server_port}/settings")
        expect(self.page.locator("#nets .row")).to_have_count(1)

    def tearDown(self):
        self.assertEqual(self.errors, [])

    def save(self):
        self.page.click("#save")
        expect(self.page.locator("#msg")).to_have_text("Saved")
        return json.loads(self.file.read_text())

    def test_shows_only_the_fields_for_the_chosen_source(self):
        venue, address = self.page.locator("#club"), self.page.locator("[data-k=rctcUrl]")
        expect(venue).to_be_visible()
        expect(address).to_be_hidden()
        self.page.select_option("#active", "1")
        expect(venue).to_be_hidden()
        expect(address).to_have_value("http://10.0.0.2:8080")

    def test_saves_changes(self):
        self.page.fill("[data-k=name]", "Glasgow")
        self.page.uncheck("[data-k=logoInBreaks]")
        self.page.check("[data-g=invertColours]")
        self.page.check("[data-g=twelveHour]")
        self.page.locator("[data-g=led]").fill("0")
        self.page.fill("#ssid", "Phone")
        self.page.fill("#pass", "hotspot")
        self.page.click("#addnet")
        saved = self.save()
        self.assertEqual(saved["profiles"][0]["name"], "Glasgow")
        self.assertFalse(saved["profiles"][0]["logoInBreaks"])
        self.assertTrue(saved["display"]["invertColours"])
        self.assertTrue(saved["display"]["twelveHour"])
        self.assertFalse(saved["display"]["analogueClock"])
        self.assertEqual(saved["display"]["led"], 0)
        self.assertEqual(saved["networks"][1], {"ssid": "Phone", "password": "hotspot"})
        self.assertNotIn("password", saved["networks"][0])  # the page is never told saved passwords
        self.page.uncheck("[data-g=twelveHour]")
        self.page.check("[data-g=analogueClock]")
        display = self.save()["display"]
        self.assertTrue(display["analogueClock"])
        self.assertFalse(display["twelveHour"])

    def test_a_button_clicked_straight_after_typing_works(self):
        self.page.fill("[data-k=dwellSec]", "20")
        self.page.locator("#views .row", has_text="Live race").get_by_role("button").click()
        saved = self.save()["profiles"][0]
        self.assertEqual(saved["dwellSec"], 20)
        self.assertEqual(saved["views"], ["now-next", "clock", "live"])

    def test_reorders_and_removes_screens(self):
        self.page.locator("#views .row", has_text="2. Clock").get_by_role("button", name="Up").click()
        self.assertEqual(self.save()["profiles"][0]["views"], ["clock", "now-next"])
        self.page.locator("#views .row", has_text="1. Clock").get_by_role("button", name="Remove").click()
        self.assertEqual(self.save()["profiles"][0]["views"], ["now-next"])

    def test_says_what_each_screen_shows_with_the_chosen_source(self):
        live = self.page.locator("#views .row", has_text="Live race")
        expect(live).to_contain_text("time raced")
        self.page.select_option("[data-k=source]", "rctc")
        expect(live).to_contain_text("time left")

    def test_your_name(self):
        self.page.get_by_label("Your name").fill("Zoë O'Mock")
        self.page.get_by_label("Your transponder numbers").fill("1234567, 7654321")
        saved = self.save()["display"]
        self.assertEqual((saved["racer"], saved["transponders"]), ("Zoë O'Mock", "1234567, 7654321"))

    def test_finds_transponders_in_the_heat_lists(self):
        name, numbers = self.page.get_by_label("Your name"), self.page.get_by_label("Your transponder numbers")
        found = self.page.locator("#found")
        answer = {"done": True, "problem": "", "drivers": [
            {"name": "Alex Example", "transponder": 1234567, "class": "2wd <b>Buggy</b>"},
            {"name": "Alex Example", "transponder": 7654321, "class": "4wd Buggy"},
            {"name": "Sam Example", "transponder": 1111111, "class": "2wd Buggy"},
            {"name": "Jo Example", "transponder": 0, "class": "Truck"}]}
        asked = []

        def reply(route):
            asked.append(route.request.url)
            route.fulfill(json=answer if len(asked) % 2 == 0 else {"done": False})
        self.page.route("**/api/drivers?*", reply)
        self.page.click("#find")
        expect(found).to_have_text("Type your name first")
        self.assertEqual(asked, [])
        name.fill("example")
        self.page.click("#find")
        expect(found.get_by_role("checkbox")).to_have_count(4)
        self.assertIn("name=example&venue=1057&meeting=0", asked[0])
        self.assertEqual(len(asked), 2)  # the first answer said to ask again
        # Both of their numbers.
        found.get_by_label("1234567").click()
        found.get_by_label("7654321").click()
        expect(name).to_have_value("Alex Example")
        expect(numbers).to_have_value("1234567, 7654321")
        # Somebody else's name doesn't keep them, nor does unticking.
        found.get_by_label("Sam Example").click()
        expect(found.get_by_label("1234567")).not_to_be_checked()
        self.assertEqual({k: v for k, v in self.save()["display"].items() if k in ("racer", "transponders")},
                         {"racer": "Sam Example", "transponders": "1111111"})
        found.get_by_label("Sam Example").click()
        expect(numbers).to_have_value("")
        found.get_by_label("Jo Example").click()
        expect(name).to_have_value("Jo Example")
        expect(numbers).to_have_value("")
        # One driver, spelled two ways, keeps both numbers.
        answer["drivers"][1]["name"] = "EXAMPLE, Alex"
        answer["note"] = "Some lists could not be read"
        self.page.click("#find")
        expect(found).to_contain_text("Some lists could not be read")
        found.get_by_label("1234567").click()
        found.get_by_label("7654321").click()
        expect(found.get_by_label("1234567")).to_be_checked()
        expect(numbers).to_have_value("1234567, 7654321")
        # Nobody, a problem, and no such thing with RCTC.
        answer["drivers"] = []
        self.page.click("#find")
        expect(found).to_contain_text("Nobody with that name")
        answer["problem"] = "RC-Results not reachable"
        self.page.click("#find")
        expect(found).to_have_text("RC-Results not reachable")
        expect(self.page.locator("#find")).to_be_enabled()
        self.page.select_option("#active", "1")
        expect(found).to_be_empty()
        expect(self.page.locator("#find")).to_be_hidden()

    def test_chooses_a_club_by_name(self):
        club, listed = self.page.get_by_label("Club", exact=True), self.page.locator("#clubs button")
        expect(club).to_have_value("Glasgow RC")  # the name for the number in the settings
        expect(listed).to_have_count(0)
        self.page.evaluate("p().name = 'Glasgow RC'; p().meetingId = 5; draw()")
        club.click()
        expect(listed).to_have_text(["Glasgow RC", "Lothian RCCC", "Mock RC Club", "Stonehaven & District RCC"])
        club.press_sequentially("rc stone")  # replaces the name that was there; words in any order
        expect(listed).to_have_text(["Stonehaven & District RCC"])
        listed.click()
        expect(club).to_have_value("Stonehaven & District RCC")
        expect(listed).to_have_count(0)
        saved = self.save()["profiles"][0]
        self.assertEqual((saved["venueId"], saved["meetingId"], saved["name"]), (1134, 0, "Stonehaven & District RCC"))
        # A profile's own name stays, and Enter takes the only club left.
        self.page.fill("[data-k=name]", "Home")
        club.fill("lothian")
        club.press("Enter")
        saved = self.save()["profiles"][0]
        self.assertEqual((saved["venueId"], saved["name"]), (27, "Home"))
        # A wrong choice can be put right while the box still has the focus.
        club.click()
        club.fill("mock")
        club.press("Enter")
        expect(club).to_be_focused()
        expect(listed).to_have_count(0)
        club.click()
        expect(listed).to_have_count(4)
        self.page.click("h1")
        expect(club).to_have_value("Mock RC Club")

    def test_a_club_that_was_not_picked_is_not_kept(self):
        club, listed = self.page.get_by_label("Club", exact=True), self.page.locator("#clubs button")
        expect(club).to_have_value("Glasgow RC")
        club.fill("nowhere")
        expect(self.page.locator("#clubnote")).to_have_text("No club with that name on RC-Results")
        club.fill("loth")
        expect(listed).to_have_count(1)
        self.assertEqual(self.save()["profiles"][0]["venueId"], 1057)
        expect(club).to_have_value("Glasgow RC")
        expect(listed).to_have_count(0)
        club.focus()
        expect(listed).to_have_count(4)
        club.press("Enter")  # too many to choose for them
        expect(listed).to_have_count(4)
        for _ in range(5):  # past each club and out of the list
            self.page.keyboard.press("Tab")
        expect(listed).to_have_count(0)

    def test_a_club_by_number(self):
        club, number = self.page.get_by_label("Club", exact=True), self.page.locator("[data-k=venueId]")
        expect(club).to_have_value("Glasgow RC")
        expect(number).to_be_hidden()
        self.page.locator("summary:visible").click()
        number.fill("27")
        number.blur()
        expect(club).to_have_value("Lothian RCCC")
        number.fill("999")
        number.blur()
        expect(club).to_have_value("Club number 999")
        expect(self.page.locator("#clubnote")).to_contain_text("not in the list")
        self.assertEqual(self.save()["profiles"][0]["venueId"], 999)

    def test_without_the_list_of_clubs(self):
        answer = {"done": True, "problem": "RC-Results not reachable", "clubs": []}
        asked = []

        def reply(route):
            asked.append(1)
            route.fulfill(json=answer)
        self.page.route("**/api/clubs", reply)
        self.page.reload()
        club, note = self.page.get_by_label("Club", exact=True), self.page.locator("#clubnote")
        expect(note).to_contain_text("RC-Results not reachable")
        expect(club).to_have_value("Club number 1057")
        expect(self.page.locator("[data-k=venueId]")).to_be_visible()
        self.page.fill("[data-k=name]", "Offline")
        self.assertEqual(self.save()["profiles"][0]["venueId"], 1057)
        answer.update(problem="", clubs=[{"id": 1057, "name": "Glasgow <b>RC</b>"}])
        club.click()  # tries again
        expect(self.page.locator("#clubs button")).to_have_text(["Glasgow <b>RC</b>"])

    def test_time_zone_and_name(self):
        self.page.get_by_label("Time zone").select_option(label="Germany, France, Spain, Italy and the rest of Central Europe")
        self.page.get_by_label("The display's name").fill("daves-stand")
        self.page.click("#save")
        expect(self.page.locator("#msg")).to_have_text("Saved. This page is now at http://daves-stand.local")
        expect(self.page.locator("#host")).to_have_text("daves-stand")
        display = json.loads(self.file.read_text())["display"]
        self.assertEqual((display["timeZone"], display["hostName"]), ("Europe/Berlin", "daves-stand"))
        self.save()  # no more about the name
        ids = re.findall(r'\{"(Europe/\w+)"', (ROOT / "lib/core/src/config.cpp").read_text())
        self.assertEqual(self.page.evaluate("Object.keys(ZONES)"), ids)

    def test_gives_the_display_the_time_and_says_where_it_got_it(self):
        note, sent = self.page.locator("#time"), []
        expect(note).to_have_text(re.compile(r"^It is \d\d:\d\d on the display, from the internet$"))
        answer = {"time": 1782907500, "from": "phone"}  # 13:05 in summer, in London

        def reply(route):
            sent.append(route.request.post_data_json["time"])
            route.fulfill(json=answer)
        self.page.route("**/api/time", reply)
        self.page.reload()
        expect(note).to_contain_text("It is 13:05 on the display, from a phone")
        self.assertAlmostEqual(sent[0], time.time(), delta=60)
        self.page.get_by_label("Time zone").select_option("Europe/Berlin")  # not saved, so the display isn't on it yet
        self.page.evaluate("showTime()")
        expect(note).to_contain_text("It is 13:05")
        self.page.route("**/api/time", lambda route: route.abort())
        self.page.evaluate("showTime()")
        expect(note).to_have_text("")
        self.page.unroute("**/api/time")
        self.page.route("**/api/time", reply)
        answer.update({"time": 0, "from": ""})
        self.page.reload()
        expect(note).to_have_text("The display has no time yet")

    def test_a_loaded_file_leaves_what_is_this_displays_own(self):
        zone, name = self.page.get_by_label("Time zone"), self.page.get_by_label("The display's name")
        zone.select_option("Europe/Berlin")
        name.fill("stand-2")
        self.page.get_by_label("PIN for changing settings").fill("2468")
        self.page.get_by_label("Your name").click()
        expect(self.page.locator("#pinnote")).to_contain_text("Press Save to use it")
        self.load({"display": {"hostName": "stand-1", "timeZone": "Europe/Helsinki"}, "profiles": [profile()]})
        expect(name).to_have_value("stand-2")
        expect(zone).to_have_value("Europe/Helsinki")
        self.load({"profiles": [profile()]})  # from before there were time zones
        expect(zone).to_have_value("Europe/Helsinki")
        self.page.click("#save")
        expect(self.page.locator("#msg")).to_contain_text("Saved")
        display = json.loads(self.file.read_text())["display"]
        self.assertEqual((display["hostName"], display["timeZone"], display["pin"]), ("stand-2", "Europe/Helsinki", "2468"))

    def test_pin(self):
        field, asked, msg = self.page.get_by_label("PIN for changing settings"), self.page.locator("#given"), self.page.locator("#msg")
        stored = lambda: json.loads(self.file.read_text())["display"].get("pin")
        field.fill("12")
        self.page.click("#save")
        expect(msg).to_contain_text("4 to 8 digits")
        field.fill("2468")
        self.save()
        self.assertEqual(stored(), "2468")
        expect(field).to_have_value("")
        self.page.fill("[data-k=name]", "Mine")
        self.save()  # whoever set it isn't asked for it
        # Somebody else is.
        self.page.reload()
        expect(self.page.locator("#pinnote")).to_contain_text("There is one")
        self.assertNotIn("2468", self.page.evaluate("JSON.stringify(c)"))
        self.page.fill("[data-k=name]", "Theirs")
        expect(asked).to_be_hidden()
        self.page.click("#save")
        expect(msg).to_contain_text("Type the PIN")
        asked.fill("1111")
        self.page.click("#save")
        expect(msg).to_contain_text("wrong")
        self.assertEqual(json.loads(self.file.read_text())["profiles"][0]["name"], "Mine")
        asked.fill("2468")
        self.save()
        expect(asked).to_be_hidden()
        self.assertEqual(stored(), "2468")
        # A download doesn't have it, and a file doesn't change it.
        with self.page.expect_download() as download:
            self.page.click("#export")
        self.assertNotIn("pin", Path(download.value.path()).read_text().lower())
        self.load({"display": {"pin": "9999"}, "profiles": [profile()]})
        self.save()
        self.assertEqual(stored(), "2468")
        self.page.click("#nopin")
        self.save()
        self.assertEqual(stored(), "")
        self.page.reload()
        self.page.fill("[data-k=name]", "Anyone")
        self.save()

    def test_advanced_settings_in_use_are_not_hidden(self):
        meeting = self.page.locator("[data-k=meetingId]")
        expect(meeting).to_be_hidden()
        self.load({"profiles": [profile(meetingId=5)]})
        expect(meeting).to_be_visible()

    def test_a_street_is_not_taken_for_a_site(self):  # as a browser can fill one in, in a closed part of the page
        before = self.file.read_text()
        site, message = self.page.locator("[data-k=siteUrl]"), self.page.locator("#msg")
        self.page.fill("[data-g=racer]", "Zoe Mock")
        expect(site).to_be_hidden()
        site.evaluate("i => { i.value = '12 Example Street'; i.dispatchEvent(new Event('change')) }")
        self.page.click("#save")
        expect(message).to_have_text("Not saved: the test site of Club isn't a web address. Empty it for the real site")
        expect(site).to_be_visible()
        self.assertEqual(self.file.read_text(), before)
        site.fill("Exampletown")
        self.page.click("#save")
        expect(message).to_contain_text("the test site of Club isn't a web address")
        for address in "10.0.0.2:8000", "HTTP://my-laptop:8000", "http://my-laptop.local:8000/", "":
            site.fill(address)
            self.assertEqual(self.save()["profiles"][0]["siteUrl"], address)
        self.page.select_option("#active", "1")
        self.page.fill("[data-k=rctcUrl]", "12 Example Street")
        self.page.click("#save")
        expect(message).to_have_text("Not saved: the RCTC address of <b>RCTC</b> isn't a web address")
        self.page.select_option("[data-k=source]", "rc-results")  # which doesn't use it
        self.save()
        self.load({"profiles": [profile(), profile(name="Other", siteUrl=123)]})  # not the one in use
        self.page.click("#save")
        expect(message).to_contain_text("the test site of Other isn't a web address")
        self.page.select_option("#active", "1")
        site.fill("")
        self.save()

    def test_loads_transponders_written_as_a_number(self):
        self.load({"display": {"transponders": 1234567}, "profiles": [profile()]})
        self.assertEqual(self.save()["display"]["transponders"], "1234567")
        self.load({"display": {"transponders": None}, "profiles": [profile()]})
        self.assertEqual(self.save()["display"]["transponders"], "")

    def test_offers_only_the_screens_the_source_can_show(self):
        self.page.evaluate("delete SHOWS.rctc['now-next']; c.profiles[0].views = ['live', 'now-next', 'clock']; draw()")
        rows = self.page.locator("#views .row")
        expect(rows).to_have_count(10)
        self.page.select_option("[data-k=source]", "rctc")
        expect(rows).to_have_count(9)
        expect(self.page.locator("#views")).not_to_contain_text("Now and next")
        self.page.locator("#views .row", has_text="2. Clock").get_by_role("button", name="Up").click()
        self.page.locator("#views .row", has_text="2. Live race").get_by_role("button", name="Remove").click()
        expect(rows.first.get_by_role("button", name="Remove")).to_be_disabled()  # the only one left to show
        self.assertEqual(self.save()["profiles"][0]["views"], ["clock", "now-next"])  # kept, for changing back

    def test_a_screen_listed_twice_is_changed_by_its_place(self):
        self.load({"profiles": [profile(views=["clock", "now-next", "clock"])]})
        self.page.locator("#views .row", has_text="3. Clock").get_by_role("button", name="Up").click()
        self.assertEqual(self.save()["profiles"][0]["views"], ["clock", "clock", "now-next"])
        self.page.locator("#views .row", has_text="2. Clock").get_by_role("button", name="Remove").click()
        self.assertEqual(self.save()["profiles"][0]["views"], ["clock", "now-next"])

    def test_an_unknown_source_is_read_as_rc_results(self):  # as the display does
        self.load({"profiles": [profile(source="RCTC"), profile(name="B", source=None)]})
        expect(self.page.locator("[data-k=source]")).to_have_value("rc-results")
        self.page.select_option("#active", "1")
        expect(self.page.locator("[data-k=source]")).to_have_value("rc-results")
        self.assertEqual([p["source"] for p in self.save()["profiles"]], ["rc-results"] * 2)

    def test_the_page_and_the_display_have_the_same_lists(self):
        code = (ROOT / "lib/core/src/config.cpp").read_text()
        ids = dict(re.findall(r'\{View::(\w+), "([\w-]+)"\}', code))
        for name, source in ("rcResults", "rc-results"), ("rctc", "rctc"):
            views = re.search(rf"std::vector<View> {name} = \{{(.*?)\}};", code, re.S)[1]
            self.assertEqual(self.page.evaluate("s => Object.keys(SHOWS[s])", source),
                             [ids[v.strip().removeprefix("View::")] for v in views.split(",")])

    def test_copies_and_deletes_profiles(self):
        self.page.click("#add")
        self.assertEqual([p["name"] for p in self.save()["profiles"]], ["Club", "<b>RCTC</b>", "Club copy"])
        self.page.click("#del")
        self.assertEqual(len(self.save()["profiles"]), 2)

    def test_download_and_load(self):
        with self.page.expect_download() as download:
            self.page.click("#export")
        settings = json.loads(Path(download.value.path()).read_text())
        self.assertNotIn("password", settings["networks"][0])
        settings["profiles"][0]["name"] = "Loaded"
        settings["networks"] = [{"ssid": "Elsewhere"}]
        self.page.set_input_files("#file", {"name": "s.json", "mimeType": "application/json",
                                            "buffer": json.dumps(settings).encode()})
        expect(self.page.locator("[data-k=name]")).to_have_value("Loaded")
        expect(self.page.locator("#nets .row")).to_have_count(1)  # this display's own, not one with no password
        expect(self.page.locator("#nets")).to_contain_text("Track")
        self.page.set_input_files("#file", {"name": "x.json", "mimeType": "application/json", "buffer": b"nope"})
        expect(self.page.locator("#msg")).to_have_text("That isn't a settings file")

    def load(self, settings):
        self.page.set_input_files("#file", {"name": "s.json", "mimeType": "application/json",
                                            "buffer": json.dumps(settings).encode()})
        expect(self.page.locator("#msg")).to_have_text("Loaded. Press Save to use it.")

    def test_the_documented_example_loads_unchanged(self):
        example = json.loads((ROOT / "docs/manual/example-settings.json").read_text())
        self.load(example)
        self.assertEqual({**self.save(), "networks": []}, {**example, "networks": []})

    def test_loads_a_file_from_before_the_settings_had_a_version(self):
        self.load({"active": 1, "invertColours": True, "profiles": [profile(brightness=20), profile(name="B", brightness=45)]})
        expect(self.page.locator("[data-g=brightness]")).to_have_value("45")
        saved = self.save()
        self.assertEqual(saved["display"], {"racer": "", "transponders": "", "brightness": 45, "led": 50, "upsideDown": False, "invertColours": True,
                                            "analogueClock": False, "twelveHour": False, "timeZone": "Europe/London", "hostName": "rc-display"})
        self.assertEqual(saved["profiles"][1], profile(name="B"))

    def test_loads_a_file_with_gaps_and_a_new_password(self):
        self.load({"networks": [{"ssid": "Track", "password": "new"}, {"ssid": "Phone", "password": "hotspot"}],
                   "profiles": [{"name": "Short", "views": None}]})
        saved = self.save()
        self.assertEqual(saved["profiles"][0]["views"], ["now-next", "last-result", "clock"])
        self.assertEqual(saved["networks"], [{"ssid": "Track", "password": "new"}, {"ssid": "Phone", "password": "hotspot"}])

    def draw(self, width, height, code, kind="image/png"):
        """A picture drawn by the browser: `code` has the canvas's context as g."""
        url = self.page.evaluate("""([w, h, code, kind]) => {const c = document.createElement('canvas'); c.width = w; c.height = h;
            new Function('g', code)(c.getContext('2d')); return c.toDataURL(kind)}""", [width, height, code, kind])
        return base64.b64decode(url.split(",")[1])

    def choose(self, slot, name, kind, data):
        with self.page.expect_file_chooser() as chooser:
            self.page.locator(f"#pics [data-name='{slot}'] button").first.click()
        chooser.value.set_files({"name": name, "mimeType": kind, "buffer": data})

    def send(self, slot):
        self.page.click("#send")
        expect(self.page.locator("#picmsg")).to_have_text("Sent. It is on the card now")
        return (self.card / slot).read_bytes()

    def pixels(self, jpg, *points):
        """The colours at these points, each as a word."""
        return self.page.evaluate("""async ([data, points]) => {const i = new Image(); i.src = 'data:image/jpeg;base64,' + data; await i.decode();
            const c = document.createElement('canvas'); c.width = i.width; c.height = i.height; const g = c.getContext('2d'); g.drawImage(i, 0, 0);
            const name = {'000': 'black', '111': 'white', '100': 'red', '010': 'green', '001': 'blue'};
            return points.map(([x, y]) => name[[...g.getImageData(x, y, 1, 1).data].slice(0, 3).map(v => +(v > 127)).join('')])}""",
                                  [base64.b64encode(jpg).decode(), points])

    def test_sends_a_photo(self):
        rows, editor = self.page.locator("#pics .row"), self.page.locator("#edit")
        expect(rows).to_have_count(2)  # a logo and the picture
        expect(rows.first).to_contain_text("None yet")
        # Large, on its side as phones save them, with a stripe down the left once it's the right way up.
        jpg = self.draw(3000, 4000, "g.fillStyle = '#00f'; g.fillRect(0, 0, 3000, 4000); g.fillStyle = '#f00'; g.fillRect(0, 3600, 3000, 400)", "image/jpeg")
        turned = b"\xff\xe1\x00\x22Exif\0\0MM\0*\0\0\0\x08\0\x01\x01\x12\0\x03\0\0\0\x01\0\x06\0\0\0\0\0\0"
        self.choose("picture.jpg", "IMG_1.JPG", "image/jpeg", jpg[:2] + turned + jpg[2:])
        expect(self.page.locator("#fit")).to_have_value("all")
        self.assertEqual(list(self.card.iterdir()), [])  # not before it is sent
        sent = self.send("picture.jpg")
        # One the display can draw: plain, 320 x 240 and small. See lib/core/src/picture.cpp.
        frame = sent.index(b"\xff\xc0")
        self.assertEqual(sent[frame + 4:frame + 10], bytes([8, 0, 240, 1, 64, 3]))
        self.assertIn(sent[frame + 11], (0x11, 0x21, 0x22))
        self.assertEqual((sent[frame + 14], sent[frame + 17]), (0x11, 0x11))
        self.assertLess(len(sent), 100_000)
        self.assertEqual(self.pixels(sent, (5, 120), (60, 5), (315, 235)), ["red", "blue", "blue"])
        expect(editor).to_be_hidden()
        expect(rows.nth(1).locator("img")).to_have_count(1)
        # A tall one: whole, clear of the messages, or filling the screen.
        tall = self.draw(100, 400, "g.fillStyle = '#0f0'; g.fillRect(0, 0, 100, 400); g.fillStyle = '#00f'; g.fillRect(0, 0, 100, 20)")
        self.choose("logo.jpg", "tall.png", "image/png", tall)
        expect(self.page.locator("#fit")).to_have_value("above")
        points = (160, 4), (160, 210), (160, 230), (5, 120)
        self.assertEqual(self.pixels(self.send("logo.jpg"), *points), ["blue", "green", "black", "black"])
        for fit, colours in ("all", ["blue", "green", "green", "black"]), ("fill", ["green"] * 4):
            self.choose("logo.jpg", "tall.png", "image/png", tall)
            self.page.select_option("#fit", fit)
            self.assertEqual(self.pixels(self.send("logo.jpg"), *points), colours)
        expect(rows).to_have_count(3)  # with a place for a second logo
        self.choose("logo2.jpg", "ready.png", "image/png", self.draw(320, 240, "g.fillRect(0, 0, 320, 240)"))
        expect(self.page.locator("#fit")).to_have_value("all")  # it was made for this screen

    def test_a_logo_can_be_read_on_its_background(self):
        words = "g.fillStyle = '{}'; g.fillRect(40, 40, 120, 20)"
        for colour, background in ("#000", "white"), ("#fff", "black"), ("#f00", "white"):
            self.choose("logo.jpg", "logo.png", "image/png", self.draw(200, 100, words.format(colour)))
            sent = self.send("logo.jpg")
            self.assertEqual(self.pixels(sent, (5, 5), (315, 235), (20, 110)), [background] * 3)
        # What isn't see-through goes by its corners, and the choice can be changed.
        paper = "g.fillStyle = '#fff'; g.fillRect(0, 0, 200, 100); "
        self.choose("logo.jpg", "logo.png", "image/png", self.draw(200, 100, paper + words.format("#000")))
        expect(self.page.locator("#back")).to_have_value("#fff")
        self.page.select_option("#back", "#000")
        self.assertEqual(self.pixels(self.send("logo.jpg"), (5, 5), (20, 110)), ["black", "white"])
        # A drawing without a size of its own.
        svg = b'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 32 24"><rect width="32" height="24" fill="#f00"/></svg>'
        self.choose("logo.jpg", "logo.svg", "image/svg+xml", svg)
        self.assertEqual(self.pixels(self.send("logo.jpg"), (160, 110)), ["red"])

    def test_pictures_on_the_card(self):
        logo = (ROOT / "tools/mock/card/logo.jpg").read_bytes()
        for name in "logo.jpg", "logo2.jpg", "logo4.jpg":
            (self.card / name).write_bytes(logo)
        (self.card / "picture.jpg").write_bytes(logo + bytes(1_100_000))  # copied there by hand
        self.page.reload()
        rows = self.page.locator("#pics .row")
        expect(rows).to_have_count(5)
        expect(rows.nth(2)).to_contain_text("None yet")
        expect(self.page.locator("#pics img")).to_have_count(3)  # and not the large one
        self.page.once("dialog", lambda d: d.dismiss())
        rows.nth(1).get_by_role("button", name="Delete").click()
        self.assertTrue((self.card / "logo2.jpg").exists())
        self.page.once("dialog", lambda d: d.accept())
        rows.nth(1).get_by_role("button", name="Delete").click()
        expect(self.page.locator("#picmsg")).to_have_text("Deleted")
        self.assertFalse((self.card / "logo2.jpg").exists())
        expect(rows).to_have_count(4)

    def test_what_can_go_wrong_with_a_picture(self):
        message, edit = self.page.locator("#picmsg"), self.page.locator("#edit")
        self.choose("logo.jpg", "notes.jpg", "image/jpeg", b"not a picture")
        expect(message).to_contain_text("can't open that file")
        expect(edit).to_be_hidden()
        square = self.draw(50, 50, "g.fillRect(0, 0, 50, 50)")
        self.choose("logo.jpg", "a.png", "image/png", square)
        expect(edit).to_be_visible()
        self.page.click("#drop")
        expect(edit).to_be_hidden()
        # What the display says. The picture stays, to send it again.
        self.page.route("**/api/pictures/logo.jpg", lambda r: r.fulfill(status=500, body="Could not write to the card"))
        self.choose("logo.jpg", "a.png", "image/png", square)
        self.page.click("#send")
        expect(message).to_have_text("Not sent: Could not write to the card")
        self.page.unroute("**/api/pictures/logo.jpg")
        self.send("logo.jpg")
        # No card.
        (self.card / "logo.jpg").unlink()
        self.card.rmdir()
        self.page.reload()
        expect(self.page.locator("#pics")).to_have_text("No memory card")
        self.card.mkdir()
        self.page.click("#again")
        expect(self.page.locator("#pics .row")).to_have_count(2)

    def test_one_change_at_a_time(self):
        held, square = [], self.draw(50, 50, "g.fillRect(0, 0, 50, 50)")
        logo, picture = (self.page.locator(f"#pics [data-name='{n}'] button") for n in ("logo.jpg", "picture.jpg"))
        self.page.route("**/api/pictures/*", lambda r: held.append(r) if r.request.method == "PUT" else r.continue_())
        self.choose("logo.jpg", "a.png", "image/png", square)
        with self.page.expect_request("**/api/pictures/logo.jpg"):
            self.page.click("#send")
        expect(self.page.locator("#picmsg")).to_have_text("Sending")
        for button in logo, picture, self.page.locator("#send"), self.page.locator("#drop"):
            expect(button).to_be_disabled()
        held[0].continue_()
        expect(self.page.locator("#picmsg")).to_have_text("Sent. It is on the card now")
        expect(picture).to_be_enabled()
        # Lists that overlap show each picture once.
        self.page.evaluate("listPictures(); listPictures()")
        expect(self.page.locator("#pics img")).to_have_count(1)
        # A list that comes while a file is being chosen.
        with self.page.expect_file_chooser() as chooser:
            self.page.locator("#pics [data-name='logo2.jpg'] button").click()
        (self.card / "logo.jpg").unlink()
        self.page.evaluate("listPictures()")
        expect(self.page.locator("#pics .row")).to_have_count(2)
        chooser.value.set_files({"name": "a.png", "mimeType": "image/png", "buffer": square})
        expect(self.page.locator("#edit")).to_be_visible()

    def test_waits_for_a_busy_card(self):
        logo, asked = (ROOT / "tools/mock/card/logo.jpg").read_bytes(), []
        (self.card / "logo.jpg").write_bytes(logo)
        busy = "Busy. Try again in a moment"

        def reply(route):  # busy the first time for each
            what = route.request.method + route.request.url
            asked.append(what)
            if asked.count(what) > 1:
                route.continue_()
            elif what.endswith("/pictures"):
                route.fulfill(json={"problem": busy, "pictures": []})
            else:
                route.fulfill(status=503, body=busy)
        self.page.route(re.compile("/api/pictures"), reply)
        self.page.reload()
        expect(self.page.locator("#pics img")).to_have_count(1)
        self.choose("logo.jpg", "a.png", "image/png", self.draw(50, 50, "g.fillRect(0, 0, 50, 50)"))
        self.assertNotEqual(self.send("logo.jpg"), logo)
        # It isn't asked at all before the clubs are there.
        asked.clear()
        self.page.route("**/api/clubs", lambda r: (asked.append("clubs"), r.continue_()))
        self.page.reload()
        expect(self.page.locator("#pics img")).to_have_count(1)
        self.assertEqual(asked[0], "clubs")

    def test_pictures_need_the_pin(self):
        settings = json.loads(self.file.read_text())
        settings["display"]["pin"] = "2468"
        self.file.write_text(json.dumps(settings))
        self.page.reload()
        self.page.fill("[data-k=name]", "Unsaved")
        self.choose("logo.jpg", "a.png", "image/png", self.draw(50, 50, "g.fillRect(0, 0, 50, 50)"))
        self.page.click("#send")
        expect(self.page.locator("#picmsg")).to_contain_text("Type the PIN")
        self.assertEqual(list(self.card.iterdir()), [])
        self.page.fill("#given", "2468")
        self.send("logo.jpg")
        expect(self.page.locator("#given")).to_be_hidden()
        expect(self.page.locator("[data-k=name]")).to_have_value("Unsaved")  # pictures leave the rest alone
        self.page.once("dialog", lambda d: d.accept())
        self.page.locator("#pics").get_by_role("button", name="Delete").click()
        expect(self.page.locator("#picmsg")).to_have_text("Deleted")  # without asking for it again

    def test_says_how_the_race_log_is_doing(self):
        expect(self.page.locator("#log")).to_have_text("2 races added to the log")

    def test_downloads_the_race_log(self):
        button, note = self.page.get_by_role("button", name="Download race log"), self.page.locator("#logmsg")
        button.click()
        expect(note).to_have_text("There are no races in the log yet")
        log = "Date,Time,Driver\r\n2026-12-13,14:05,Zoë Example\r\n".encode()
        (self.card / "race-log.csv").write_bytes(log)
        busy = [1]

        def reply(route):  # the card is busy once
            route.fulfill(status=503, body="Busy. Try again in a moment") if busy and busy.pop() else route.continue_()
        self.page.route("**/api/race-log.csv", reply)
        self.page.fill("[data-k=name]", "Not saved yet")
        with self.page.expect_download() as download:
            button.click()
        self.assertEqual(download.value.suggested_filename, "race-log.csv")
        self.assertEqual(Path(download.value.path()).read_bytes(), log)
        expect(note).to_have_text("")
        expect(button).to_be_enabled()
        expect(self.page.locator("[data-k=name]")).to_have_value("Not saved yet")

    def test_a_race_log_that_is_cut_short_is_not_saved(self):
        def half(handler):
            handler.send_response(200)
            handler.send_header("Content-Length", "1000")
            handler.end_headers()
            handler.wfile.write(b"Date,Time")
            handler.close_connection = True
        get = server.Handler.do_GET
        server.Handler.do_GET = lambda h: half(h) if h.path == "/api/race-log.csv" else get(h)
        self.addCleanup(setattr, server.Handler, "do_GET", get)
        saved = []
        self.page.on("download", saved.append)
        self.page.click("#getlog")
        expect(self.page.locator("#logmsg")).to_contain_text("stopped halfway")
        expect(self.page.locator("#getlog")).to_be_enabled()
        self.assertEqual(saved, [])

    def test_warns_when_the_display_has_changed_the_settings(self):
        self.page.fill("[data-k=name]", "Mine")
        changed = json.loads(self.file.read_text())
        changed["display"]["brightness"] = 30
        self.file.write_text(json.dumps(changed))
        self.page.click("#save")
        expect(self.page.locator("#msg")).to_contain_text("were changed on the display")
        self.assertEqual(json.loads(self.file.read_text()), changed)
        saved = self.save()
        self.assertEqual((saved["profiles"][0]["name"], saved["display"]["brightness"]), ("Mine", 80))


if __name__ == "__main__":
    unittest.main()
