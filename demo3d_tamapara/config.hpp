#ifndef CONFIG_HPP
#define CONFIG_HPP

// demo3d のたまパラ版の定数。値の理由は README.md
// GPL-3.0-or-later (このディレクトリ。hw/NOTICE.md)

#include <cstddef>
#include <cstdint>

namespace cfg {

constexpr int SCREEN_W = 128, SCREEN_H = 128;

// 描いている帯と送っている帯の 2 枚 (各 4 KB)
constexpr int BAND_ROWS = 16;
static_assert(SCREEN_H % BAND_ROWS == 0);

// レンダラのアリーナ。全シーン、全カメラワークのピークは約 64 KB (実機)
constexpr size_t ARENA_BYTES = 72 * 1024;

constexpr uint32_t STACK_TOP = 0x18020000u;
constexpr uint32_t STACK_BYTES = 4 * 1024;  // link.ld の SRAM の長さと合わせる。高水位は約 2.9 KB

constexpr uint32_t SYS_CLOCK_KHZ = 96000;
constexpr uint32_t SYSTICK_RELOAD = SYS_CLOCK_KHZ - 1;  // 1 ms

constexpr int DETENT_STEPS = 1;            // ダイヤル 1 クリックのエンコーダのステップ数 (実機で 1)
constexpr uint32_t DEBOUNCE_MS = 5;
constexpr uint32_t LEAVE_HOLD_MS = 2000;   // ダイヤル長押しで純正へ戻る
constexpr uint32_t LOG_INTERVAL_MS = 2000; // UART1 に統計を出す間隔

}  // namespace cfg

#endif
