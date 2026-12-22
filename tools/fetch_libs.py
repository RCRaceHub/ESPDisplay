#!/usr/bin/env python3
"""Fetches the libraries the PC tests and simulator need, at the versions in platformio.ini.

Each version gets its own folder in build/libs, so changing version never mixes files. Prints the
folder names for the Makefile.
"""

import configparser
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LIBS = ROOT / "build/libs"


def main():
    ini = configparser.ConfigParser()
    ini.read(ROOT / "platformio.ini")
    for line in ini["env"]["lib_deps"].split():
        url, version = line.rsplit("#", 1)
        name = url.rsplit("/", 1)[1].removesuffix(".git")
        if name in ("WiFiManager", "BME280_SensorAPI"):  # only for the device
            continue
        folder = LIBS / f"{name}-{version}"
        if not folder.exists():
            print(f"Fetching {name} {version}", file=sys.stderr, flush=True)
            partial = LIBS / f"{name}-{version}.partial"  # so an interrupted download isn't taken for a whole one
            shutil.rmtree(partial, ignore_errors=True)
            subprocess.run(["git", "-c", "advice.detachedHead=false", "clone", "-q", "--depth", "1", "--branch", version,
                            url, str(partial)], check=True, cwd=ROOT)
            partial.rename(folder)
        print(f"{name}-{version}")


if __name__ == "__main__":
    main()
