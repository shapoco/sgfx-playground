#!/usr/bin/env python3
"""Frame rates of a board at chosen moments of the demo.

  measure.py PORT SCENE:TIME[,TIME...] ...     hold each moment, measure 1.2 s
  measure.py PORT --run SECONDS [--from T]     play, print the demo's own log

The board must run the demo. M5Stack boards restart when the port is opened: the first
moment is then measured too early, name it twice.
"""
import argparse, re, sys, time
import serial

ap = argparse.ArgumentParser()
ap.add_argument("port")
ap.add_argument("points", nargs="*")
ap.add_argument("--run", type=float)
ap.add_argument("--from", dest="start", type=float)
a = ap.parse_args()

s = serial.Serial()
s.port, s.baudrate, s.timeout = a.port, 115200, 0.05
s.dtr = "ACM" in a.port and "--dtr" in sys.argv or "ACM2" in a.port
s.rts = False
s.open()
buf = b""

def lines(seconds):
    global buf
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        buf += s.read(4096)
        while b"\n" in buf:
            l, buf = buf.split(b"\n", 1)
            yield l.decode("utf-8", "replace").strip()

def send(t):
    s.write((t + "\n").encode())
    s.flush()

if a.run:
    if a.start is not None:
        send("seek %g" % a.start)
    t0 = time.monotonic()
    for l in lines(a.run):
        print("%6.1f %s" % (time.monotonic() - t0, l), flush=True)
    sys.exit()

for p in a.points:
    scene, times = p.split(":")
    for t in times.split(","):
        send("hold %s %s" % (scene, t))
        list(lines(0.25))
        send("meter")
        list(lines(1.2))
        send("meter")
        time.sleep(0.03)
        send("stats")
        out = [l for l in lines(0.15) if l.startswith(("meter", "quantization"))]
        print("%s @%5s  %s" % (scene, t, " | ".join(re.sub("^quantization: ", "", x) for x in out)), flush=True)
send("hold -1")
