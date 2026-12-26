#!/bin/bash
# ビルドして、デバッグプローブ (CMSIS-DAP) で書き込む。プローブが無ければ、BOOTSEL を押しながら
# USB に繋いで build/demo3d.uf2 をコピーする
set -eu
cd "$(dirname "$0")"
./build.sh
# core0 だけに繋ぐ: 既定の両コアの設定では core1 が止まったまま残り、タイマーも止まることがある
for _ in 1 2 3; do  # (SWD の転送エラーで失敗することがある)
  if openocd -c "set USE_CORE 0" -f interface/cmsis-dap.cfg -f target/rp2350.cfg -c "adapter speed 5000" \
    -c "program build/demo3d.elf verify reset exit"; then
    exit 0
  fi
done
echo "run.sh: failed to write the program" >&2
exit 1
