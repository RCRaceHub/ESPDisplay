#!/usr/bin/env python3
"""Runs the mock race day and the simulator window together. Use `python dev.py simulate`."""

import json
import shutil
import subprocess
import sys
import threading
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/mock"))
import server  # noqa: E402
from race_day import RaceDay  # noqa: E402

PORT = 8765
SETTINGS = ROOT / "build/simulator.json"
CARD = ROOT / "build/simulator-card"  # its pictures can be changed on the settings page


def default_settings(port):
    mock = f"http://localhost:{port}"
    return {"profiles": [{"name": "Mock RC-Results", "source": "rc-results", "venueId": 1, "siteUrl": mock},
                         {"name": "Mock RCTC", "source": "rctc", "rctcUrl": mock},
                         {"name": "Glasgow RC", "source": "rc-results", "venueId": 1057}]}


def main():
    check = "--check" in sys.argv
    if check:  # short races and only the mock profiles, so it is quick and needs no internet
        settings = ROOT / "build/check.json"
        config = default_settings(PORT)
        config["profiles"].pop()
        settings.write_text(json.dumps(config))
    else:
        settings = SETTINGS
        if not settings.exists():
            settings.write_text(json.dumps(default_settings(PORT)))
    if not CARD.exists():
        shutil.copytree(ROOT / "tools/mock/card", CARD)
    try:
        web = server.serve(PORT, RaceDay(15, 2, 2) if check else RaceDay(), settings, "127.0.0.1", CARD)
    except OSError:
        sys.exit(f"Port {PORT} is in use. Is the mock race day already running?")
    threading.Thread(target=web.serve_forever, daemon=True).start()
    if not check:
        print(f"""
  Click for the menu.
  Race controls:  http://localhost:{PORT}
  Settings page:  http://localhost:{PORT}/settings
  Close the window to stop.
""", flush=True)
    command = [ROOT / "build/simulator", settings, f"http://localhost:{PORT}/settings"] + (["--check"] if check else [])
    sys.exit(subprocess.call([str(c) for c in command]))


if __name__ == "__main__":
    main()
