#!/usr/bin/env python3
"""Build and deploy the display from this computer. Run `python dev.py` to see the commands."""

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
VENV = ROOT / ".venv"
WINDOWS = os.name == "nt"
PYTHON = VENV / ("Scripts/python.exe" if WINDOWS else "bin/python")
PIO = VENV / ("Scripts/pio.exe" if WINDOWS else "bin/pio")
CARD_FILE = ROOT / ".pio/build/rc-display.bin"
ROOM = 0x1E0000  # for the firmware, in min_spiffs.csv
LOW = 64 * 1024  # GitHub warns when less than this is left
PLATFORMIO = "platformio==6.2.0"  # the version the automatic build uses


def run(*command):
    print(">", " ".join(str(c) for c in command), flush=True)
    code = subprocess.call([str(c) for c in command], cwd=ROOT)
    if code != 0:
        sys.exit(code)


def pio(*args):
    if not PIO.exists():
        sys.exit("Run setup first: python dev.py setup")
    run(PIO, *args)


def on_port(args):
    return ["--port", args.port] if args.port else []


def setup(args):
    if sys.version_info < (3, 10):
        sys.exit("Python 3.10 or newer is needed; this is " + sys.version.split()[0])
    if not shutil.which("git"):
        sys.exit("Git is needed to fetch the libraries: https://git-scm.com/downloads")
    if not PYTHON.exists() or subprocess.call([str(PYTHON), "-m", "pip", "--version"], stdout=subprocess.DEVNULL) != 0:
        run(sys.executable, "-m", "venv", "--clear", VENV)
    run(PYTHON, "-m", "pip", "install", PLATFORMIO)
    print("Fetching the compiler and libraries. The first time takes several minutes.", flush=True)
    pio("pkg", "install")
    print("\nReady. Plug the board in and run: python dev.py deploy")


def check_firmware(file):
    """What the display looks for before it installs a file; see lib/core/src/firmware_file.h."""
    if file[0] != 0xE9 or file[288:304] != b"RC-DISPLAY-FW-1\0" or file[304:308] != b"cyd\0":
        sys.exit("Displays would refuse this firmware as an update: its mark isn't where they look for it")
    if len(file) > ROOM:
        sys.exit(f"The firmware is {len(file) - ROOM:,} bytes too big to be installed")
    left = f"The firmware is {len(file):,} bytes, which leaves {ROOM - len(file):,} for new features"
    print(left)
    if ROOM - len(file) < LOW and os.environ.get("GITHUB_ACTIONS"):
        print(f"::warning::{left}")


def make_card_file():
    firmware = ROOT / ".pio/build/cyd/firmware.bin"
    check_firmware(firmware.read_bytes())
    shutil.copyfile(firmware, CARD_FILE)


def build(args):
    pio("run")
    make_card_file()
    print(f"\nTo update a display from a memory card, copy this to the card: {CARD_FILE}")


def deploy(args):
    upload = ["--upload-port", args.port] if args.port else []
    pio("run", "--target", "upload", *upload)
    make_card_file()  # or it would still be the last build's
    if not args.no_monitor:
        monitor(args)


def monitor(args):
    print("Showing the board's messages. Ctrl+C to stop.", flush=True)
    pio("device", "monitor", *on_port(args))


def ports(args):
    pio("device", "list")


def erase(args):
    upload = ["--upload-port", args.port] if args.port else []
    pio("run", "--target", "erase", *upload)
    print("\nThe board is empty, saved WiFi and profiles included. Run: python dev.py deploy")


def make(target, args):
    """The tests, images and simulator are built with a normal C++ compiler; on Windows that means inside WSL."""
    if WINDOWS and not shutil.which("wsl"):
        sys.exit("On Windows this needs WSL. See docs/developer/simulator.md")
    run(*(["wsl", "-e"] if WINDOWS else []), "make", "-j4", target)


def test(args):
    make("test", args)
    make("test-app", args)


def follow(args):
    make("check-sources", args)


def images(args):
    make("images", args)


def simulate(args):
    make("simulate", args)


def mock(args):
    run(sys.executable, ROOT / "tools/mock/server.py")


def manual(args):
    if not PIO.exists():
        sys.exit("Run setup first: python dev.py setup")
    run(PYTHON, "-m", "pip", "install", "-q", "-r", ROOT / "docs/requirements.txt")
    run(PYTHON, "-m", "mkdocs", "serve", "--open")


COMMANDS = [
    (setup, "install the build tools into this folder (once)"),
    (build, "compile the firmware, also as a file for updating from a memory card"),
    (deploy, "compile, send to the board over USB, then show its messages"),
    (monitor, "show the board's messages"),
    (ports, "list the USB serial ports"),
    (erase, "wipe the board, including its saved settings"),
    (simulate, "run the display in a window on this computer, with a mock race day"),
    (mock, "run only the mock race day, for a real board to follow"),
    (test, "test the data reading, settings and touch menu on this computer"),
    (follow, "check that the device's code can follow a mock race from both sources"),
    (images, "redraw the mocked screens in docs/images"),
    (manual, "open the manual in a browser, updating as you edit it"),
]


def main():
    parser = argparse.ArgumentParser(description="Build and deploy the display from this computer.")
    commands = parser.add_subparsers(metavar="command", required=True)
    for function, text in COMMANDS:
        c = commands.add_parser(function.__name__, help=text, description=text)
        c.set_defaults(function=function)
        if function in (deploy, monitor, erase):
            c.add_argument("--port", help="the board's port, such as COM5; found by itself when left out")
        if function is deploy:
            c.add_argument("--no-monitor", action="store_true", help="stop after sending")
    if len(sys.argv) == 1:
        parser.print_help()
        return
    args = parser.parse_args()
    try:
        args.function(args)
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
