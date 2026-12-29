#!/usr/bin/env python3
"""Commands to a board and its answers:   talk.py PORT [SECONDS|"command"]...   (numbers: listen that long)"""
import sys, time, serial
s = serial.Serial(); s.port, s.baudrate, s.timeout = sys.argv[1], 115200, .05
s.dtr = "ACM2" in s.port or "ACM0" in s.port; s.rts = False; s.open()
buf = b""
def listen(t):
    global buf
    end = time.monotonic() + t
    while time.monotonic() < end:
        buf += s.read(4096)
        while b"\n" in buf: l, buf = buf.split(b"\n", 1); print(l.decode("utf-8", "replace").rstrip(), flush=True)
for a in sys.argv[2:]:
    try: listen(float(a))
    except ValueError: s.write((a + "\n").encode()); s.flush(); print(">", a)
