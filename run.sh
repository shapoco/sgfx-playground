#!/bin/bash
# Build one target and flash it to its board, found with tools/ports.py:
#
#   ./run.sh DEMO BOARD [PORT_NAME]      DEMO/BOARD   (./run.sh shader3d m5corep4x)
#   ./run.sh starter BOARD [PORT_NAME]   starter/BOARD
#   ./run.sh example NAME [PORT_NAME]    example/NAME      (./run.sh example meow-m5cores3)
#
# PORT_NAME is a name `tools/ports.py find` takes. By default it is the board
# (BOARD, or what follows the last "-" of an example's name) if the table of
# tools/ports.py has it, otherwise the kind of USB the board has: esp for the
# M5Stack boards, ch340 for the CYD. With two boards of a kind connected, add
# them to the table under the names of their directories (m5cores3, ...).
# The RP2350 and PicoSystem targets load with picotool, which finds the board
# itself: no port.
set -eu
REPO_DIR="$(dirname "$(realpath "$0")")"
PORTS="${REPO_DIR}/../sgfx-examples/tools/ports.py"

if [ $# -lt 2 ]; then
  sed -n '2,14p' "$0" | sed 's/^# \{0,1\}//' >&2
  exit 1
fi
case "$1" in
  starter) dir="starter/$2"; board="$2" ;;
  example) dir="example/$2"; board="${2##*-}" ;;
  *) dir="$1/$2"; board="$2" ;;
esac
if [ ! -x "${REPO_DIR}/${dir}/run.sh" ]; then
  echo "run.sh: no ${dir}/run.sh" >&2
  exit 1
fi

port=""
case "$board" in
  rp2350-touch-lcd-2 | picosystem) ;;  # picotool
  *)
    name="${3:-}"
    if [ -z "$name" ]; then
      if "$PORTS" boards | awk '{print tolower($1)}' | grep -qx "$(echo "$board" | tr 'A-Z' 'a-z')"; then
        name="$board"
      else
        case "$board" in
          cyd) name=ch340 ;;
          m5*) name=esp ;;
          *) echo "run.sh: which port is ${board} on? give PORT_NAME" >&2; exit 1 ;;
        esac
      fi
    fi
    port="$("$PORTS" find "$name")"
    echo "run.sh: ${dir} -> ${port} (${name})"
    ;;
esac

cd "${REPO_DIR}/${dir}"
if [ -n "$port" ]; then exec ./run.sh "$port"; else exec ./run.sh; fi
