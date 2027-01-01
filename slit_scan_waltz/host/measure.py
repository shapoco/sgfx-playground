#!/usr/bin/env python3
"""Measure on the board: sends each group of commands and prints the log lines
of the application and the frame loop that follow.

  host/measure.py PORT "span 0" "span 13;band 4" "span 13;band 8"

Each group gets 11 seconds, so that one whole interval of the log (5 s) lies
within it; the lines of the first 5.5 seconds are left out."""
import sys
import time

import serial

port = sys.argv[1]
s = serial.Serial(port, 115200, timeout=0.2)


def read(seconds, show):
    end = time.time() + seconds
    buf = b""
    while time.time() < end:
        buf += s.read(4096)
    if show:
        for line in buf.decode("utf-8", "replace").splitlines():
            if line.startswith(("app:", "board:", "Guru", "rst:")):
                print("  ", line)


for group in sys.argv[2:] or ["auto"]:
    print("#", group)
    for c in group.split(";"):
        s.write((c.strip() + "\n").encode())
        time.sleep(0.1)
    read(5.5, False)
    read(5.5, True)
s.write(b"auto\nband 0\nmirror 1\n")
