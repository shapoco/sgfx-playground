// ShapoGFX の demo3d を Tamagotchi Paradise (Sonix SNC73410、Cortex-M3) で動かす。
//
// 純正ファームウェアのゲストとして動く。ホーム画面で A と C を押し続けると、ランチャ
// (hw/stub_tpl.bin、tools/mkrom.js が組み込む) がこのプログラムの先頭 64 KB を PRAM に
// コピーしてリセットする。残りはキャッシュ付きの Flash の窓から実行する。
// TexBreakout のたまパラ版の main.cpp を元にしている。
//
// A / C: 前 / 次のシーン、ダイヤル回転: カメラワーク、B: 情報表示、
// ダイヤルを 2 秒長押し: たまごっちへ戻る
//
// GPL-3.0-or-later (このディレクトリ。hw/NOTICE.md)

#include <cstdint>
#include <cstdio>

#include "config.hpp"
#include "show.hpp"

extern "C" {
#include "hw.h"
void tb_para_mark(void);
int tb_para_back_fix(u8 *buf);
void tb_window_ours(u32 flash_off);
void tb_window_stock(void);
void tb_uart_init(void);
void tb_uart_puts(const char *s);
void tb_fault_c(u32 *fr);
void tb_no_xip(void);
void tb_clear_panel(void);
void tb_frame_mark(void);
}

namespace g2 = shapoco::gfx2d;

#define PRAM_TEXT __attribute__((section(".pram_text.main"), noinline))

// ---- ランチャと mkrom.js が読むブロック ----------------------------------------
// イメージの 0x140 の "PMXC" (ランチャは有ることだけを確かめる) と、0x1D8 の "TBPH" (Flash 部の
// 位置と長さ。位置は mkrom.js が書き込む)。識別子は TexBreakout 版と共通で、どちらかが入った ROM に
// もう一方を組み込むと置き換わる
struct PmxCfg {
  uint32_t magic, version, guest_off, guest_size, save_off, device;
  uint8_t map[128];
};
__attribute__((section(".pmxcfg"), used)) volatile const PmxCfg g_pmx = {0x43584D50u, 1, 0, 0, 0, 0, {0}};

extern "C" uint32_t __xip_size;  // リンカ: SIZEOF(.xip)
constexpr uint32_t XIP_HEAD_MAGIC = 0x50584254u;  // "TBXP"
struct TbCfg {
  uint32_t magic, version, xip_off, xip_len, reserved[3];
};
__attribute__((section(".tbcfg"), used)) volatile const TbCfg g_tbcfg = {
    0x48504254u, 1, 0, (uint32_t)&__xip_size, {0, 0, 0}};
// 窓の先頭に置く印。起動時に窓を移した後で読めるか確かめる
__attribute__((section(".xip_head"), used)) const uint32_t g_xipHead[2] = {XIP_HEAD_MAGIC, 1};

// シミュレータ (tools/sim.py --poke) が書く: 0x80 | シーン | カメラワーク << 8 で、そこに留まる。
// 実機では常に 0
extern "C" volatile uint32_t g_startAt;
volatile uint32_t g_startAt = 0;

// ---- 1 ms の tick: 時計、ウォッチドッグ、ボタンとダイヤル ------------------------------
// 1 フレームが 100 ms 前後かかるので、短い押下を逃さないようにここで読んで溜める
extern "C" volatile uint32_t g_ms;
volatile uint32_t g_ms = 0;
namespace {
volatile uint32_t g_pressed = 0;    // フレームが読むまでに押されたボタン
volatile uint32_t g_dialHeld = 0;   // ダイヤルを押し続けている ms
volatile int g_detents = 0;         // フレームが読むまでに溜まったクリック
uint32_t g_btnRaw = 0, g_btnStable = 0, g_btnSince = 0;
uint32_t g_encLast = 0;
int g_encAcc = 0;
// P2.0 / P2.1 のグレイコードの遷移。実機で時計回りが正
__attribute__((section(".pram_rodata.main"))) const int8_t QD[16] = {
    0, 1, -1, 0, -1, 0, 0, 1, 1, 0, 0, -1, 0, -1, 1, 0};
}  // namespace

extern "C" PRAM_TEXT void systick_c(void) {
  const uint32_t now = g_ms + 1;
  g_ms = now;
  hw_wdt_feed();

  const uint32_t raw = hw_buttons();
  if (raw != g_btnRaw) {
    g_btnRaw = raw;
    g_btnSince = now;
  } else if (raw != g_btnStable && now - g_btnSince >= cfg::DEBOUNCE_MS) {
    g_pressed = g_pressed | (raw & ~g_btnStable);
    g_btnStable = raw;
  }
  g_dialHeld = (g_btnStable & BTN_WHEEL) ? g_dialHeld + 1 : 0;

  const uint32_t n = hw_encoder();
  if (n != g_encLast) {
    g_encAcc += QD[(g_encLast << 2) | n];
    g_encLast = n;
    while (g_encAcc >= cfg::DETENT_STEPS) { g_encAcc -= cfg::DETENT_STEPS; g_detents = g_detents + 1; }
    while (g_encAcc <= -cfg::DETENT_STEPS) { g_encAcc += cfg::DETENT_STEPS; g_detents = g_detents - 1; }
  }
}
extern "C" __attribute__((naked, section(".pram_text.main"))) void SysTick_Handler(void) {
  __asm__ volatile("b systick_c\n");
}

namespace {

inline void irqOff() { __asm__ volatile("cpsid i" ::: "memory"); }
inline void irqOn() { __asm__ volatile("cpsie i" ::: "memory"); }

#define SYST_CVR (*(volatile uint32_t *)0xE000E018u)

uint32_t nowUs() {
  uint32_t ms, cvr;
  do {
    ms = g_ms;
    cvr = SYST_CVR;
  } while (ms != g_ms);
  return ms * 1000u + (cfg::SYSTICK_RELOAD - cvr) / (cfg::SYS_CLOCK_KHZ / 1000);
}

// ---- メモリ (動的確保はしない。全て SRAM の .bss) -----------------------------------
Show g_show;
g2::Graphics2D g_gfx;
alignas(8) uint8_t g_arena[cfg::ARENA_BYTES];
// RGB565_SWAPPED: バイト列がそのままパネルの順なので DMA でそのまま送れる。純正へ戻るときの
// Flash 書き込みの 4 KB の作業領域にも使う
alignas(4) uint16_t g_band[2][cfg::SCREEN_W * cfg::BAND_ROWS];
static_assert(sizeof g_band[0] >= 4096);

// スタックの高水位: 使っていない部分を模様で埋めておき、下から模様が切れるところを探す
constexpr uint32_t STACK_PATTERN = 0x5AC3F00Du;
void stackWatchInit() {
  uint32_t sp;
  __asm__ volatile("mov %0, sp" : "=r"(sp));
  for (uint32_t *p = (uint32_t *)(cfg::STACK_TOP - cfg::STACK_BYTES); p < (uint32_t *)(sp - 256); p++) {
    *p = STACK_PATTERN;
  }
}
uint32_t stackUsed() {
  const uint32_t *p = (const uint32_t *)(cfg::STACK_TOP - cfg::STACK_BYTES);
  while (p < (const uint32_t *)cfg::STACK_TOP && *p == STACK_PATTERN) p++;
  return cfg::STACK_TOP - (uint32_t)p;
}

// ---- 純正への復帰 ---------------------------------------------------------------
// PRAM から動かす: 窓を純正の位置へ戻した後は自分の Flash 部を読めない
PRAM_TEXT void leave() {
  hw_px_dma_wait();
  hw_tone(0);
  irqOff();
  *(volatile uint32_t *)0xE000E010u = 0;            // SysTick を止める
  *(volatile uint32_t *)0x20000FFCu = 0x4C584D50u;  // "PMXL": 自分の意思で戻った
  tb_para_back_fix((u8 *)g_band[0]);                // 純正の時計を滞在時間ぶん進める
  hw_bl_pwm_off();
  for (uint32_t t = 0; hw_buttons() && t < 20000000u; t++) {
    if ((t & 0xFFFFu) == 0) hw_wdt_feed();
  }
  tb_window_stock();
  hw_back_to_paradise();
}

void pollInput() {
  if (g_dialHeld >= cfg::LEAVE_HOLD_MS) leave();
  irqOff();
  const uint32_t pressed = g_pressed;
  const int detents = g_detents;
  g_pressed = 0;
  g_detents = 0;
  irqOn();
  const int scenes = ((pressed & BTN_C) ? 1 : 0) - ((pressed & BTN_A) ? 1 : 0);
  if (scenes || detents) g_show.step(scenes, detents, g_ms);
  if (pressed & BTN_B) g_show.toggleInfo();
}

struct Log {
  uint32_t sinceMs = 0, frames = 0, buildUs = 0, drawUs = 0, waitUs = 0;
  uint32_t arenaPeak = 0, dropped = 0;
};
Log g_log;

// UART1 (ドングルの接点、460800 bps) に統計を出す
void logStats() {
  const uint32_t span = g_ms - g_log.sinceMs, n = g_log.frames;
  if (span < cfg::LOG_INTERVAL_MS || n == 0) return;
  const uint32_t fps10 = n * 10000u / span;
  const auto &s = g_show.stats();
  char line[200];
  std::snprintf(line, sizeof line,
                "%s/%d: %u.%u fps, us/frame: build %u, draw %u, wait panel %u; arena %u / %u, tri %d, dropped %u, "
                "stack %u\r\n",
                g_show.sceneName(), g_show.take(), (unsigned)(fps10 / 10), (unsigned)(fps10 % 10),
                (unsigned)(g_log.buildUs / n), (unsigned)(g_log.drawUs / n), (unsigned)(g_log.waitUs / n),
                (unsigned)g_log.arenaPeak, (unsigned)s.arenaSize, (int)s.triCount, (unsigned)g_log.dropped,
                (unsigned)stackUsed());
  tb_uart_puts(line);
  g_log = Log();
  g_log.sinceMs = g_ms;
}

void frame() {
  pollInput();
  const uint32_t t0 = nowUs();
  g_show.update(g_ms);
  const uint32_t t1 = nowUs();
  uint32_t wait = 0;
  int k = 0;
  // 1 枚を DMA で送っている間に次の帯をもう 1 枚に描く
  for (int y = 0; y < cfg::SCREEN_H; y += cfg::BAND_ROWS, k ^= 1) {
    g_gfx.setTarget({g2::PixelFormat::RGB565_SWAPPED, (int16_t)cfg::SCREEN_W, (int16_t)cfg::BAND_ROWS,
                     (uint32_t)(cfg::SCREEN_W * 2), g_band[k]});
    // 最後の帯は次のフレームの組み立て中も送られている。最初に使う帯とは別の 1 枚
    g_show.draw(g_gfx, y);
    const uint32_t w = nowUs();
    hw_px_dma_wait();
    wait += nowUs() - w;
    hw_px_begin(0, (u32)y, cfg::SCREEN_W, (u32)(y + cfg::BAND_ROWS));
    hw_px_dma_start((const u8 *)g_band[k], sizeof g_band[k]);
  }
  const auto &s = g_show.stats();
  g_log.frames++;
  g_log.buildUs += t1 - t0;
  g_log.drawUs += nowUs() - t1 - wait;
  g_log.waitUs += wait;
  if (s.arenaUsed > g_log.arenaPeak) g_log.arenaPeak = s.arenaUsed;
  g_log.dropped += (uint32_t)(s.triDropped + s.spanDropped);
  tb_frame_mark();
  logStats();
}

extern "C" {
extern uint32_t __data_load, __data_start, __data_end, __bss_start, __bss_end;
extern void (*__init_array_start[])(void), (*__init_array_end[])(void);
}

void appMain() {
  for (void (**f)(void) = __init_array_start; f < __init_array_end; f++) (*f)();
  tb_uart_init();
  tb_uart_puts("\r\ndemo3d on the Paradise\r\n");
  stackWatchInit();
  if (!g_show.init(cfg::SCREEN_W, cfg::SCREEN_H, g_arena, sizeof g_arena)) {
    tb_uart_puts("init failed: arena too small\r\n");
    tb_fault_c(nullptr);
  }
  const uint32_t at = g_startAt;
  g_show.setHold((at & 0x80u) != 0);
  g_show.show((int)(at & 0x7Fu), (int)(at >> 8 & 0xFFu), g_ms);
  g_log.sinceMs = g_ms;
  for (;;) frame();
}

}  // namespace

// シミュレータが表示したフレームを数える印
extern "C" __attribute__((noinline, used)) void tb_frame_mark(void) { __asm__ volatile("" ::: "memory"); }

// ---- 起動 ---------------------------------------------------------------------
extern "C" __attribute__((section(".pram_text.main"), noinline, used)) void Reset_Handler(void) {
  irqOff();
  tb_para_mark();  // SRAM を上書きする前に純正の時計を残す
  *(volatile uint32_t *)0xE000ED14u &= ~(1u << 3);  // UNALIGN_TRP を切る
  hw_init();
  tb_clear_panel();
  {
    const uint32_t *s = &__data_load;
    for (uint32_t *p = &__data_start; p < &__data_end; p++) *p = *s++;
  }
  for (uint32_t *p = &__bss_start; p < &__bss_end; p++) *p = 0;
  __asm__ volatile("dsb\n isb");
  for (uint32_t i = 0; i < 4; i++) {  // 全ての IRQ を止め、保留も消す
    *(volatile uint32_t *)(0xE000E180u + 4u * i) = 0xFFFFFFFFu;
    *(volatile uint32_t *)(0xE000E280u + 4u * i) = 0xFFFFFFFFu;
  }
  // Flash の窓を自分の Flash 部へ移し、先頭の印で確かめる (hw_init() が純正の位置にした後)
  tb_window_ours(g_tbcfg.xip_off);
  if (*(volatile const uint32_t *)0x10000000u != XIP_HEAD_MAGIC) tb_no_xip();
  *(volatile uint32_t *)(0x4001A000u + 0x04) &= ~3u;  // P2.0、P2.1 を入力に
  g_encLast = hw_encoder();
  g_btnRaw = g_btnStable = hw_buttons();  // 起動の A+C を押下として数えない
  *(volatile uint32_t *)0xE000E014u = cfg::SYSTICK_RELOAD;
  *(volatile uint32_t *)0xE000E018u = 0;
  *(volatile uint32_t *)0xE000E010u = 7;
  irqOn();
  appMain();
}

// フォルト: 専用のスタックに切り替えて赤い画面へ (plat_c.c)。ダイヤルの長押しで純正へ戻れる
__attribute__((section(".bss"), aligned(8))) uint32_t g_faultStack[256];
extern "C" __attribute__((naked, section(".pram_text.main"))) void Fault_Handler(void) {
  __asm__ volatile("mrs r0, msp\n ldr r2, =g_faultStack+1024\n mov sp, r2\n b tb_fault_c\n .ltorg\n");
}
extern "C" __attribute__((naked, section(".pram_text.main"))) void Exc_Off(void) { __asm__ volatile("bx lr\n"); }
