/* たまパラ版の C の部分: PRAM から動かす必要があるもの (Paramix のヘッダによる純正の時計の
 * 受け渡し、Flash の窓の切り替え、フォルト画面)、UART1、ヒープ、ベクタテーブル。
 * TexBreakout のたまパラ版の plat_c.c そのまま (tb_ の名前も)。
 * GPL-3.0-or-later (このディレクトリ。hw/NOTICE.md) */
#include "hw.h"
#include "flash.h"

#define PRAM_TEXT __attribute__((section(".pram_text.plat"), noinline))
#define PARA_ATTR PRAM_TEXT
#define PB_ATTR PRAM_TEXT
#define PB_MARK_ATTR PRAM_TEXT
#include "paraclock.h"
#include "paraback.h"

/* SRAM を壊す前に、純正の時計と RTC の秒カウンタをメールボックスに残す (滞在時間を
 * 戻るときに返すため) */
PRAM_TEXT void tb_para_mark(void) {
  const u32 cnt = REG(0x45000304u);
  u32 t = para_clock(cnt, 0, 0x1F000u, 0, 0);
  if (!t) t = para_mailbox(cnt);
  para_leave_mark(cnt, t);
}

/* 戻るとき: 純正の「生きていた時刻」を滞在時間ぶん進める (設定ページの 2 つのコピー、
 * CRC 付き)。buf は 4 KB */
PRAM_TEXT int tb_para_back_fix(u8 *buf) { return para_back_fix(buf); }

/* ---- Flash の窓 (0x10000000 から 1 MB、16 KB のキャッシュ付き) ----
 * ベースを書き換えても、キャッシュには前の対応で読んだラインが残る (Paramix Studio の
 * DOOM の記録)。切り替えた後に、どちらの対応でも使わない範囲を 64 KB 読んで全部追い出す。
 * 残ったラインがヒットして追い出しに数えられなくても、その範囲は誰も読まないので害が無い。
 *   自分の窓へ: 0x100F0000〜 (プログラムは 0xE0000 未満。link.ld)
 *   純正の窓へ: 0x100E0000〜 (自分の窓の間に一度も読んでいない範囲) */
#define XIP_BASE_REG REG(0x4002F004u)
#define XIP_CTRL_REG REG(0x4002F000u)
#define XIP_STOCK_BASE 0x60011000u
static PRAM_TEXT void window_set(u32 base, u32 flush_at) {
  XIP_BASE_REG = base;
  XIP_CTRL_REG = 3u;
  __asm__ volatile("dsb\n isb");
  volatile u32 sum = 0;
  for (u32 i = 0; i < 0x4000u; i++) sum += *(volatile u32 *)(flush_at + 4u * i);
  (void)sum;
  __asm__ volatile("dsb\n isb");
}
PRAM_TEXT void tb_window_ours(u32 flash_off) { window_set(0x60000000u + flash_off, 0x100F0000u); }
PRAM_TEXT void tb_window_stock(void) { window_set(XIP_STOCK_BASE, 0x100E0000u); }

/* UART1 (本体上部の接点、ドングル)、460800 bps。初期化と出力は Paramix の flash アプリ
 * (flash/src/fw.c) のもの */
#define U_DATA REG(UART + 0x00)
#define U_IER REG(UART + 0x04)
#define U_FCR REG(UART + 0x08)
#define U_LCR REG(UART + 0x0C)
#define U_LSR REG(UART + 0x14)
#define U_FDR REG(UART + 0x28)
#define U_CTRL REG(UART + 0x30)
void tb_uart_init(void) {
  U_LCR = 0x83; U_DATA = 0x1A; U_IER = 0x00; U_LCR = 0x03; U_FDR = 0x100; U_FCR = 0x07; U_CTRL = 0xC1;
}
void tb_uart_puts(const char *s) {
  for (; *s; s++) {
    for (u32 g = 0; !(U_LSR & 0x20u) && g < 200000u; g++) {}
    U_DATA = (u8)*s;
  }
}

/* 画面を 1 色で塗る (フォルトと起動時の異常の表示) */
static PRAM_TEXT void fill_screen(u16 color) {
  static u16 row[128];
  for (u32 x = 0; x < 128; x++) row[x] = color;
  for (u32 y = 0; y < 128; y++) { hw_px_begin(0, y, 128, y + 1); hw_px_row(row, 128); hw_px_end(); }
}

/* 起動時: パネル全体 (128x128) を黒にする */
PRAM_TEXT void tb_clear_panel(void) { fill_screen(0x0000u); }

/* ダイヤルの 2 秒長押しを待って純正へ戻る。戻らない */
static PRAM_TEXT void wait_dial_and_back(void) {
  for (u32 t = 0;; t++) {
    hw_wdt_feed();
    if (hw_buttons() & BTN_WHEEL) { if (t > 2000000u) break; } else t = 0;
  }
  REG(0x20000FFCu) = 0x4C584D50u;   /* "PMXL": ランチャの自動起動を止めたままにする */
  tb_window_stock();
  hw_back_to_paradise();
}

/* フォルト: ブザーを止め、画面を赤くして待つ。シミュレータはこの名前で捕まえる */
__attribute__((used, section(".pram_text.fault"))) void tb_fault_c(u32 *fr) {
  (void)fr;
  hw_tone(0);
  hw_px_dma_wait();  /* 帯を送っている途中かもしれない */
  fill_screen(0xF800u);
  wait_dial_and_back();
}

/* 起動時に窓の先頭の印が読めなかった (プログラムの Flash 部が無いか、窓を移せていない): 青 */
PRAM_TEXT void tb_no_xip(void) {
  fill_screen(0x001Fu);
  wait_dial_and_back();
}

/* newlib のヒープ (snprintf 用)。小さな静的領域 */
static u8 g_heap[2048];
static u32 g_heap_used;
void *_sbrk(int n) {
  if (n < 0 || g_heap_used + (u32)n > sizeof g_heap) return (void *)-1;
  void *p = g_heap + g_heap_used;
  g_heap_used += (u32)n;
  return p;
}

/* ベクタテーブル: 80 語。ランチャのブロックが 0x140 に続く */
extern void Reset_Handler(void);
extern void Fault_Handler(void);
extern void Exc_Off(void);
extern void SysTick_Handler(void);
__attribute__((section(".vectors"), used))
const void* const g_vectors[16 + 64] = { (void*)0x18020000u, (void*)Reset_Handler,
  [2 ... 14] = (void*)Fault_Handler, [11] = (void*)Exc_Off, [14] = (void*)Exc_Off,
  [15] = (void*)SysTick_Handler, [16 ... 79] = (void*)Exc_Off };
