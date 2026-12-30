#!/bin/bash
# The log over USB (CDC): the frame rate and the time per frame every 5
# seconds, plus what the application prints. ./monitor.sh [PORT] [SECONDS]:
# the port defaults to /dev/ttyACM0, and without SECONDS it reads until
# Ctrl-C. Needs Python with pyserial; the port is opened with DTR set,
# without which the board sends nothing (plain `cat` shows nothing).
# Lines typed here are sent to the board: they go to the application, if it
# takes commands (app::hooks.command).
set -eu
PORT="${1:-/dev/ttyACM0}"
SECONDS_TO_READ="${2:-0}"
exec python3 - "$PORT" "$SECONDS_TO_READ" <<'PY'
import select, sys, time
import serial

port, seconds = sys.argv[1], float(sys.argv[2])
end = time.time() + seconds if seconds > 0 else None
ser = None
stdin_open = True
try:
    while end is None or time.time() < end:
        try:
            if ser is None:
                # (the port comes and goes after a flash: keep trying)
                ser = serial.Serial(port, 115200, timeout=0.2)
                ser.dtr = True
            data = ser.read(4096)
        except (serial.SerialException, OSError):
            if ser is not None:
                ser.close()
                ser = None
            time.sleep(0.5)
            continue
        if data:
            sys.stdout.write(data.decode("utf-8", "replace"))
            sys.stdout.flush()
        # A line typed since the last look (never waits for one)
        if stdin_open and select.select([sys.stdin], [], [], 0)[0]:
            line = sys.stdin.readline()
            if not line:
                stdin_open = False  # (end of a pipe or a closed terminal)
            else:
                try:
                    ser.write(line.encode("utf-8"))
                except (serial.SerialException, OSError):
                    pass
except KeyboardInterrupt:
    pass
PY
