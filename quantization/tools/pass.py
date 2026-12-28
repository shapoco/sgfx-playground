#!/usr/bin/env python3
"""The frame rate all through the demo in about a minute: jumps from moment to
moment and measures 0.75 s at each, the music turned down.
  pass.py PORT [STEP] [FROM TO] [--dtr]     (--dtr: the RP2350's USB port)"""
import sys, time, re, serial
args = [x for x in sys.argv[1:] if x != "--dtr"]
port, step = args[0], float(args[1]) if len(args) > 1 else 5
a, b = (float(args[2]), float(args[3])) if len(args) > 3 else (1.5, 262)
s = serial.Serial(); s.port, s.baudrate, s.timeout = port, 115200, 0.02
s.dtr = "--dtr" in sys.argv; s.rts = False; s.open()
def ask(line, wait):
    s.write((line + "\n").encode()); s.flush()
    end, buf = time.monotonic() + wait, b""
    while time.monotonic() < end: buf += s.read(4096)
    return buf.decode("utf-8", "replace")
time.sleep(2.5); ask("volume 15", 0.3)  # (M5Stack boards restart when the port is opened)
rows, t = [], a
while t < b:
    ask("seek %g" % t, 0.22); ask("meter", 0.75)
    out = ask("meter", 0.03) + ask("stats", 0.12)
    m, d = re.search(r"meter: ([\d.]+) fps, slowest ([\d.]+)", out), re.search(r": (\w+): triangles (\d+).*dropped (\d+) \+ (\d+)", out)
    if m: rows.append((t, float(m[1]), float(m[2]), d[1] if d else "-", int(d[2]) if d else 0, int(d[3]) + int(d[4]) if d else 0))
    t += step
for r in rows: print("%6.1f %-9s %5.1f fps  slowest %5.1f ms  %4d triangles%s" % (r[0], r[3], r[1], r[2], r[4], "  DROPPED %d" % r[5] if r[5] else ""))
f = [r[1] for r in rows]
print("mean %.1f fps, lowest %.1f, at 20 fps or more: %.0f%%" % (sum(f) / len(f), min(f), 100 * sum(x >= 20 for x in f) / len(f)))
