"""The settings page test runs against tools/mock/server.py, so its addresses must match the device's."""

import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class SameAddressesTest(unittest.TestCase):
    def test_the_device_serves_what_the_page_asks_for(self):
        code = (ROOT / "src/web.cpp").read_text("utf-8").replace("server.on(picture,", 'server.on("/api/pictures/",')
        device = set(re.findall(r'server\.on\("([^"]+)", HTTP_(\w+)', code))
        page = (ROOT / "src/page.html").read_text("utf-8")
        asked = {(url, (re.search(r"method:'(\w+)'", rest) or [None, "GET"])[1])
                 for url, rest in re.findall(r"fetch\('([^'?]+)[?]?'([^\n]*)", page)}
        asked |= set(re.findall(r"change\('([^']+)'(?:\+\w+)?,'(\w+)'", page))
        self.assertEqual(asked, {("/api/config", "GET"), ("/api/config", "PUT"), ("/api/time", "PUT"), ("/api/drivers", "GET"),
                                 ("/api/clubs", "GET"), ("/api/race-log", "GET"), ("/api/race-log.csv", "GET"), ("/api/pictures", "GET"), ("/api/pictures/", "GET"),
                                 ("/api/pictures/", "PUT"), ("/api/pictures/", "DELETE")})
        self.assertLessEqual(asked | {("/", "GET")}, device)

    def test_the_same_pictures(self):
        names = [re.findall(r'"([^"]+)"', re.search(pattern, (ROOT / file).read_text("utf-8"), re.S)[1]) for file, pattern in (
            ("src/pictures.cpp", r"kNames\[\] = \{(.*?)\}"), ("tools/mock/server.py", r"PICTURES = \((.*?)\)"))]
        page = re.search(r"const PICTURES=\{(.*?)\};", (ROOT / "src/page.html").read_text("utf-8"), re.S)[1]
        self.assertEqual(names, [re.findall(r"'([\w.]+\.jpg)':", page)] * 2)


if __name__ == "__main__":
    unittest.main()
