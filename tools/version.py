"""Run by PlatformIO before a build: puts the version, from Git, in a header for src/card_update.cpp."""

import os
import subprocess
from pathlib import Path

Import("env")  # noqa: F821, given by PlatformIO


def git(*args):
    return subprocess.run(["git", *args], cwd=env["PROJECT_DIR"], env={**os.environ, "TZ": "UTC"},  # noqa: F821
                          capture_output=True, text=True, check=True).stdout.strip()


try:
    version = git("log", "-1", "--format=%cd %h", "--date=format-local:%Y-%m-%d %H:%M", "--abbrev=7")
    if git("status", "--porcelain", "--untracked-files=no"):
        version += "+"  # with changes that aren't committed
except (OSError, subprocess.CalledProcessError):
    version = "unknown"

folder = Path(env.subst("$BUILD_DIR")) / "version"  # noqa: F821
folder.mkdir(parents=True, exist_ok=True)
header, text = folder / "firmware_version.h", f'#define FIRMWARE_VERSION "{version}"\n'
if not header.exists() or header.read_text() != text:  # or everything using it is compiled again
    header.write_text(text)
env.Append(CPPPATH=[str(folder)])  # noqa: F821
