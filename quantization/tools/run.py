#!/usr/bin/env python3
"""The whole demo on a board in real time (4.5 minutes), the frame rate of
every second.   run.py PORT OUT.txt [FROM] [--dtr]     (from FROM seconds on;
--dtr: the RP2350's USB port)"""
import re, sys, time
import serial

begin = int(([x for x in sys.argv[3:] if x != "--dtr"] or [0])[0])
s = serial.Serial()
s.port, s.baudrate, s.timeout, s.dtr, s.rts = sys.argv[1], 115200, 0.02, "--dtr" in sys.argv, False
s.open()
time.sleep(3)
s.write(b"volume 15\nseek %d\nmeter\n" % begin)
start, buf, k = time.monotonic(), b"", 1
while time.monotonic() - start < 266 - begin:
    buf += s.read(4096)
    if time.monotonic() - start >= k:
        s.write(b"meter\nmusic\n" if k % 60 == 0 else b"meter\n")
        k += 1
s.write(b"volume 100\nseek 0\n")
time.sleep(1)
text = (buf + s.read(65536)).decode("utf-8", "replace")
open(sys.argv[2], "w").write(text)
f = [float(x) for x in re.findall(r"meter: ([\d.]+) fps", text)][:262 - begin]
print("%s: %d s, mean %.1f, lowest second %.1f, 20 fps or more: %.1f%%" % (sys.argv[1], len(f), sum(f) / len(f), min(f), 100 * sum(x >= 19.95 for x in f) / len(f)))
print("  below 20 at:", [(i + begin, x) for i, x in enumerate(f) if x < 19.95])
print("\n".join("  " + l for l in text.splitlines() if l.startswith("music") or re.search("dropped [1-9]|do not fit", l)))
