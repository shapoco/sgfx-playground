#!/bin/bash
# ログ (SEGGER RTT) をデバッグプローブ経由で読む。5 秒ごとに fps と時間の内訳が出る。
# ./monitor.sh [秒数] (既定 15)。OpenOCD と nc が要る
set -eu
cd "$(dirname "$0")"
RTT=0x$(arm-none-eabi-nm build/demo3d.elf | awk '$3 == "_SEGGER_RTT" { print $1 }')
openocd -c "set USE_CORE 0" -f interface/cmsis-dap.cfg -f target/rp2350.cfg -c "adapter speed 5000" \
  -c init -c "rtt setup $RTT 1024 \"SEGGER RTT\"" -c "rtt start" -c "rtt server start 19021 0" >/dev/null 2>&1 &
trap 'kill $! 2>/dev/null' EXIT
sleep 2
timeout --foreground "${1:-15}" nc localhost 19021 </dev/null || true
