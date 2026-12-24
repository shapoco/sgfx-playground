#!/usr/bin/env python3
"""Talks to the show on the board. Opening the port resets the board (under WSL at least), so
the commands wait until it says that it is up.
  board.py PORT SECONDS [COMMAND | +SECONDS]...    prints the log for SECONDS after that; the
                                                   commands go out one by one, +N waits N seconds"""
import sys, time, serial
s = serial.Serial(); s.port = sys.argv[1]; s.baudrate = 115200; s.timeout = 0.05; s.dtr = False; s.rts = False; s.open()
todo = sys.argv[3:]; seen = b''; up = None; give = time.time() + 15
while time.time() < (up + float(sys.argv[2]) if up else give):
    b = s.read(4096)
    if b: sys.stdout.write(b.decode('utf-8', 'replace')); sys.stdout.flush()
    if not up:
        seen += b
        if b'internal RAM free' in seen: up = time.time(); at = up + .3
        continue
    if todo and time.time() >= at:
        c = todo.pop(0)
        if c.startswith('+'): at = time.time() + float(c[1:])
        else: s.write((c + '\n').encode()); print('>', c, flush=True); at = time.time() + .15
if not up: print('board.py: the board did not come up'); sys.exit(1)
