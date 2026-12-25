#!/usr/bin/env python3
"""Serves the mock race day to a real display or to the simulator. Run it with `python dev.py mock`."""

import argparse
import json
import re
import socket
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

import rc_results
import rctc
from race_day import RaceDay

ROOT = Path(__file__).resolve().parents[2]
PICTURES = ("logo.jpg", "logo2.jpg", "logo3.jpg", "logo4.jpg", "picture.jpg")
CONTROLS = """<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>Mock race day</title><style>:root{color-scheme:light dark}body{font:16px system-ui;max-width:34rem;margin:2rem auto;padding:0 1rem}
button{font:inherit;padding:.6rem 1rem;margin:.2rem}#now{font-size:1.3rem}</style>
<h1>Mock race day</h1><p id="now" role="status"></p>
<button data-a="next">Skip to the next stage</button><button data-a="stop">Stop or restart the race</button>
<button data-a="drop">Drop the connection for 30 seconds</button><button data-a="meeting">Meeting today: on or off</button>
<button data-a="practice">Start or end open practice (RCTC)</button>
<p>RC-Results has no "stopped" state, so there a stopped race only holds its clock.</p>
SETTINGS<script>
const show=s=>now.textContent=s.race+': '+s.stage.toLowerCase()+' '+s.seconds+'s'+(s.offline?', connection dropped':'')+(s.meeting?'':', no meeting today');
const load=()=>fetch('/mock/state').then(r=>r.json()).then(show).catch(()=>now.textContent='The mock server has stopped');
document.querySelectorAll('button').forEach(b=>b.onclick=()=>fetch('/mock/'+b.dataset.a,{method:'POST'}).then(load));
load();setInterval(load,1000)</script></html>"""


def lan_address():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        try:
            s.connect(("192.0.2.1", 9))  # sends nothing; only asks which address would be used
            return s.getsockname()[0]
        except OSError:
            return "127.0.0.1"


class Handler(BaseHTTPRequestHandler):
    day = None
    settings = None  # the simulator's settings file, when there is a simulator
    card = None  # the folder that stands in for its memory card

    def log_message(self, *args):
        pass

    def send(self, body, kind="text/html; charset=utf-8", code=200):
        if body is None:
            body, code = "Not found", 404
        if not isinstance(body, (str, bytes)):
            body, kind = json.dumps(body), "application/json"
        data = body.encode() if isinstance(body, str) else body
        self.send_response(code)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        url = urlparse(self.path)
        query = {k: v[0] for k, v in parse_qs(url.query).items()}
        day = self.day
        with day.lock:
            day.update()
            if url.path == "/":
                link = '<p><a href="/settings">Settings page of the simulated display</a></p>' if self.settings else ""
                return self.send(CONTROLS.replace("SETTINGS", link))
            if url.path == "/mock/state":
                return self.send(day.describe())
            if self.settings and url.path == "/settings":
                return self.send((ROOT / "src/page.html").read_text("utf-8"))
            if self.settings and url.path == "/api/config":
                return self.send(self.shown_settings())
            if self.settings and url.path == "/api/clubs":
                return self.send(rc_results.clubs())
            if self.settings and url.path == "/api/race-log":
                return self.send("2 races added to the log", "text/plain")
            if self.card and url.path == "/api/race-log.csv":
                log = self.card / "race-log.csv"
                return self.send(log.read_bytes(), "text/csv; charset=utf-8") if log.exists() else self.send(
                    "There are no races in the log yet", "text/plain", 404)
            if self.settings and url.path == "/api/drivers":
                return self.send(rc_results.drivers(query.get("name", "")))
            if self.card and url.path == "/api/pictures":
                found = [self.card / n for n in PICTURES if (self.card / n).exists()]
                return self.send({"problem": "" if self.card.exists() else "No memory card",
                                  "pictures": [{"name": f.name, "size": f.stat().st_size} for f in found]})
            picture = self.picture()
            if picture:
                return self.send(picture.read_bytes() if picture.exists() else None, "image/jpeg")
            if day.offline():
                self.close_connection = True
                return self.connection.shutdown(socket.SHUT_RDWR)
            self.send(self.race_data(url.path, query))

    def picture(self):
        """The file on the pretend card that the address names."""
        name = self.path.removeprefix("/api/pictures/")
        return self.card / name if self.card and self.path != name and name in PICTURES else None

    def pin_problem(self):
        pin = json.loads(self.settings.read_text("utf-8")).get("display", {}).get("pin", "")
        if not pin or self.headers.get("X-Pin") == pin:
            return ""
        return "That PIN is wrong" if self.headers.get("X-Pin") else "Type the PIN, then try again"

    def put_picture(self, file, body):
        if self.headers.get("Content-Type") != "image/jpeg":
            return self.send("Send a JPG", "text/plain", 415)
        if problem := self.pin_problem():
            return self.send(problem, "text/plain", 401)
        if len(body) > 300 * 1024 or body[:2] != b"\xff\xd8":
            return self.send("It isn't a JPG picture", "text/plain", 500)
        part = file.with_suffix(".new")
        part.write_bytes(body)
        part.replace(file)  # which the simulator sees
        self.send("", "text/plain")

    def do_DELETE(self):
        file = self.picture()
        if not file:
            return self.send(None)
        if problem := self.pin_problem():
            return self.send(problem, "text/plain", 401)
        file.unlink(missing_ok=True)
        self.send("", "text/plain")

    def shown_settings(self):
        config = json.loads(self.settings.read_text("utf-8"))
        for n in config.get("networks", []):
            n.pop("password", None)
        if config.get("display", {}).pop("pin", ""):
            config["display"]["pinSet"] = True
        return config

    def race_data(self, path, query):
        day = self.day
        if path == "/Viewer/Main/VenueMeetings":
            return rc_results.venue(day)
        if path == "/Viewer/Main/LiveRace":
            return rc_results.live(day)
        if path == "/Viewer/Main/MeetingSummary":
            return rc_results.meeting(day)
        if path == "/Viewer/Main/RaceResult":
            return rc_results.race(day, int(query.get("raceId", 0)))
        if path == "/Viewer/Main/DriverResult":
            return rc_results.driver(day, int(query.get("raceId", 0)), int(query.get("driverId", 0)))
        if path == "/Viewer/Main/Listing":
            return rc_results.listing(day, int(query.get("listingId", 0)))
        if path in ("/api/v1/boards/qualifying", "/api/v1/boards/live-qualifying", "/api/v1/boards/ticker",
                    "/api/v1/boards/practice"):
            return {"qualifying": rctc.qualifying, "live-qualifying": rctc.live_qualifying,
                    "ticker": rctc.ticker, "practice": rctc.practice}[path.rsplit("/", 1)[1]](day)
        if path == "/api/v1/public/events/1/races":
            return rctc.races(day) if day.meeting_today else None
        if path == "/api/v1/boards/now-next":
            return rctc.now_next(day)
        if path == "/api/v1/boards/results":
            return rctc.results(day)
        match = re.fullmatch(r"/api/v1/results/(\d+)", path)
        if match:
            return rctc.race_result(day, int(match[1]))
        match = re.fullmatch(r"/api/v1/boards/races/(\d+)/(live-timing|clock)", path)
        if match:
            return (rctc.clock if match[2] == "clock" else rctc.live_timing)(day, int(match[1]))
        return None

    def do_POST(self):
        ok = self.path.startswith("/mock/") and self.day.action(self.path[6:])
        self.send({"ok": True} if ok else None)

    def do_PUT(self):
        if picture := self.picture():
            return self.put_picture(picture, self.rfile.read(int(self.headers.get("Content-Length", 0))))
        if not self.settings or self.path not in ("/api/config", "/api/time"):
            return self.send(None)
        if not self.headers.get("Content-Type", "").startswith("application/json"):
            return self.send("Send JSON", code=415)
        body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        if self.path == "/api/time":
            return self.send({"time": int(time.time()), "from": "internet"})
        pin = json.loads(self.settings.read_text("utf-8")).get("display", {}).get("pin", "")
        if problem := self.pin_problem():
            return self.send(problem, code=401)
        try:
            config = json.loads(body)
        except ValueError:
            return self.send("That isn't a settings file", code=400)
        config.get("display", {}).pop("pinSet", None)
        if pin:
            config.setdefault("display", {}).setdefault("pin", pin)
        self.settings.write_text(json.dumps(config), "utf-8")  # the simulator sees the change and loads it
        self.send(self.shown_settings())


def serve(port, day, settings=None, host="0.0.0.0", card=None):
    Handler.day = day
    Handler.settings = settings
    Handler.card = card
    return ThreadingHTTPServer((host, port), Handler)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--race-seconds", type=int, default=90)
    args = parser.parse_args()
    server = serve(args.port, RaceDay(args.race_seconds))
    address = f"http://{lan_address()}:{args.port}"
    print(f"""Mock race day running. Ctrl+C to stop.

  Controls, in a browser on this computer:  http://localhost:{args.port}

  On the display's settings page, use one of these, with the display on the same WiFi:
    RCTC:        RCTC address  {address}
    RC-Results:  Test address  {address}   and any club number, such as 1
""", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
