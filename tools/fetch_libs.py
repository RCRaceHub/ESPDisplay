#!/usr/bin/env python3
"""Fetches the libraries the PC tests and simulator need, at the versions in platformio.ini, into build/libs."""

import configparser
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LIBS = ROOT / "build/libs"


def main():
    ini = configparser.ConfigParser()
    ini.read(ROOT / "platformio.ini")
    for line in ini["env"]["lib_deps"].split():
        url, version = line.rsplit("#", 1)
        name = url.rsplit("/", 1)[1].removesuffix(".git")
        if name == "WiFiManager":  # only for the device
            continue
        folder = LIBS / f"{name}-{version}"
        if not (folder / "src").exists():
            print(f"Fetching {name} {version}", flush=True)
            subprocess.run(["git", "-c", "advice.detachedHead=false", "clone", "-q", "--depth", "1", "--branch", version,
                            url, str(folder)], check=True, cwd=ROOT)
        link = LIBS / name
        if link.is_symlink():
            link.unlink()
        link.symlink_to(folder.name)
    (LIBS / "ready").touch()


if __name__ == "__main__":
    main()
