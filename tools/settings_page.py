#!/usr/bin/env python3
"""Compresses src/page.html, the settings page, into a header for src/web.cpp. The browser unpacks it.

Run by tools/version.py before a build and by the Makefile for the tests.
"""

import gzip
import sys
from pathlib import Path

PAGE = Path(__file__).resolve().parents[1] / "src/page.html"


def write(header):
    # With line ends as in Git, and no date in it, so that the same page always gives the same file.
    packed = gzip.compress(PAGE.read_text("utf-8").encode(), 9, mtime=0)
    lines = [",".join(map(str, packed[i:i + 40])) for i in range(0, len(packed), 40)]
    text = "#pragma once\n#include <pgmspace.h>\n\nstatic const unsigned char kPage[] PROGMEM = {\n" + ",\n".join(lines) + "};\n"
    if not header.exists() or header.read_text() != text:  # or everything using it is compiled again
        header.write_text(text)


if __name__ == "__main__":
    write(Path(sys.argv[1]))
