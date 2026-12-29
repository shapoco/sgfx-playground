// HSTX の設定は LcdTap (https://github.com/shapoco/lcdtap、MIT License) の hstx_out.cpp を
// 元にしている。ピン配置も同じ
//
// HSTX のコマンド列と同期信号は、pico-examples の dvi_out_hstx_encoder.c
// (https://github.com/raspberrypi/pico-examples) に由来する部分を含む:
// Copyright (c) 2024 Raspberry Pi (Trading) Ltd.
// SPDX-License-Identifier: MIT AND BSD-3-Clause
// BSD-3-Clause の全文は pico-examples-LICENSE.txt

#include "dvi_out.hpp"

#include <cstdint>

#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/resets.h"
#include "hardware/structs/bus_ctrl.h"
#include "hardware/structs/hstx_ctrl.h"
#include "hardware/structs/hstx_fifo.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

namespace dvi {

namespace g2 = shapoco::gfx2d;

namespace {

struct Mode {
  int hActive, hFront, hSync, hBack;
  int vActive, vFront, vSync, vBack;
  bool syncPositive;  // HSYNC、VSYNC とも
  int scale;          // 画面の拡大率

  constexpr int vBlank() const { return vFront + vSync + vBack; }
  constexpr int bar() const { return (hActive - WIDTH * scale) / 2; }  // 左右の黒帯の幅
};
// 640x480@60Hz (画素クロック 25.2 MHz)
constexpr Mode MODE_SD = {640, 16, 96, 48, 480, 10, 2, 33, false, 2};
// 1280x720@60Hz (CEA-861。規格の画素クロックは 74.25 MHz、ここでは 74.4 MHz で 60.1 Hz)
constexpr Mode MODE_HD = {1280, 110, 40, 220, 720, 5, 5, 20, true, 3};
static_assert(MODE_SD.vActive == HEIGHT * MODE_SD.scale && MODE_SD.bar() == 0);
static_assert(MODE_HD.vActive == HEIGHT * MODE_HD.scale && MODE_HD.bar() == 160);
constexpr int V_BLANK_MAX = MODE_SD.vBlank(), V_ACTIVE_MAX = MODE_HD.vActive;
static_assert(V_BLANK_MAX >= MODE_HD.vBlank());

// Pico-DVI-Sock の配置: 各ペアの正側。負側はその隣 (番号 ^ 1)
constexpr int PIN_FIRST = 12, PIN_LAST = 19;
constexpr int PIN_CLOCK = 14;
constexpr int PIN_LANES[3] = {12, 18, 16};  // D0 (青と同期)、D1 (緑)、D2 (赤)

// HSTX のコマンド (下位 12 ビットは画素数)
constexpr uint32_t CMD_RAW_REPEAT = 0x1u << 12;
constexpr uint32_t CMD_TMDS = 0x2u << 12;
constexpr uint32_t CMD_TMDS_REPEAT = 0x3u << 12;

// 同期信号の間の 3 レーン分のシンボル。D0 に HSYNC と VSYNC の線のレベルが載る
constexpr uint32_t syncWord(bool vsync, bool hsync) {
  constexpr uint32_t CTRL[4] = {0x354, 0x0ab, 0x154, 0x2ab};
  return CTRL[(vsync ? 2 : 0) | (hsync ? 1 : 0)] | CTRL[0] << 10 | CTRL[0] << 20;
}

// 走査の DMA は 2 チャネル。制御チャネルが表 g_list から記述子を 1 つずつデータチャネルの
// レジスタに書き、データチャネルが HSTX に送り、終わると制御チャネルを起こす。
// 表: 垂直ブランキング、(行の頭、画素) x 走査線の数、先頭に戻る。左右の黒帯のうち、右は次の行の頭
// (最後の行の分は垂直ブランキングの頭) が受け持つ
struct Descriptor {
  uint32_t read, write, count, control;
};
constexpr int BLANK_LINE_WORDS = 6, BAR_WORDS = 2;
constexpr int HEADER_WORDS_MAX = BAR_WORDS + BLANK_LINE_WORDS + BAR_WORDS + 1;
constexpr int LIST_LENGTH_MAX = 1 + V_ACTIVE_MAX * 2 + 1;

int g_scale;                 // Mode::scale
Descriptor g_list[LIST_LENGTH_MAX];
uint32_t g_listStart;  // 最後の記述子が制御チャネルに書き戻す
uint32_t g_blank[BAR_WORDS + V_BLANK_MAX * BLANK_LINE_WORDS];
uint32_t g_lineHeader[HEADER_WORDS_MAX];
int g_controlChannel;

alignas(4) uint16_t g_pixels[STRIPS][STRIP_ROWS * WIDTH];
g2::StripQueue g_queue;
spin_lock_t *g_queueLock;
uint32_t g_queueIrq[2];  // コアごと: spin_lock_blocking() の戻り値

// 画面から外れ、走査が離れるのを待っているバッファの、画面での位置 (古い順)。
// 画面から外れるのは必ずいちばん古いストリップなので、StripQueue には順に sent() で返せばよい
spin_lock_t *g_retiredLock;
uint8_t g_retired[STRIPS];
int g_retiredHead = 0, g_retiredCount = 0;
int g_shown = 0;  // SCREEN_STRIPS まで: 最初の 1 画面は何も外れない

// ストリップ 1 つ分の記述子の数: 1 行を g_scale 回走査し、1 回に 2 つ
inline int stripDescriptors() { return STRIP_ROWS * g_scale * 2; }
inline int firstDescriptor(int position) { return 1 + position * stripDescriptors(); }

// StripPort::send: 描き終わったストリップを画面に出す
void __not_in_flash_func(show)(void *, const g2::Strip &strip) {
  const int position = strip.y / STRIP_ROWS;
  const uint16_t *row = (const uint16_t *)strip.target.pixels;
  __dmb();  // 画素を書き終えてから
  Descriptor *d = &g_list[firstDescriptor(position)];
  for (int i = 0; i < STRIP_ROWS; i++, row += WIDTH) {
    for (int k = 0; k < g_scale; k++, d += 2) d[1].read = (uintptr_t)row;
  }
  __dmb();  // 表を書き終えてから、走査の位置を見る (releaseRetired)
  if (g_shown < SCREEN_STRIPS) {
    g_shown++;
    return;
  }
  const uint32_t irq = spin_lock_blocking(g_retiredLock);
  g_retired[(g_retiredHead + g_retiredCount) % STRIPS] = (uint8_t)position;
  g_retiredCount++;
  spin_unlock(g_retiredLock, irq);
}

// StripPort::wait: 走査が離れたバッファを描画に返す
void __not_in_flash_func(releaseRetired)(void *) {
  bool released = false;
  const uint32_t irq = spin_lock_blocking(g_retiredLock);
  if (g_retiredCount > 0) {
    // 制御チャネルが次に読む記述子の位置。データチャネルが送っているのはその 1 つ前なので、
    // 前のバッファを読んでいるおそれがあるのは begin < next <= end の間
    const uintptr_t next = dma_hw->ch[g_controlChannel].read_addr;
    const uintptr_t begin = (uintptr_t)&g_list[firstDescriptor(g_retired[g_retiredHead])];
    const uintptr_t end = begin + stripDescriptors() * sizeof(Descriptor);
    if (next <= begin || next > end) {
      g_retiredHead = (g_retiredHead + 1) % STRIPS;
      g_retiredCount--;
      released = true;
    }
  }
  spin_unlock(g_retiredLock, irq);
  if (released) g_queue.sent();
}

// コマンド列を dst に書き、その次を返す
// 水平ブランキング。extra は最後に足す画素数
uint32_t *putBlanking(uint32_t *dst, const Mode &m, bool vsync, int extra) {
  const bool v = vsync == m.syncPositive, active = m.syncPositive;
  *dst++ = CMD_RAW_REPEAT | (uint32_t)m.hFront;
  *dst++ = syncWord(v, !active);
  *dst++ = CMD_RAW_REPEAT | (uint32_t)m.hSync;
  *dst++ = syncWord(v, active);
  *dst++ = CMD_RAW_REPEAT | (uint32_t)(m.hBack + extra);
  *dst++ = syncWord(v, !active);
  return dst;
}

// 黒帯 (無いモードでは何も書かない)
uint32_t *putBar(uint32_t *dst, const Mode &m) {
  if (m.bar() == 0) return dst;
  *dst++ = CMD_TMDS_REPEAT | (uint32_t)m.bar();
  *dst++ = 0;
  return dst;
}

void buildList(const Mode &m, int dataChannel) {
  uint32_t *p = putBar(g_blank, m);
  for (int y = 0; y < m.vBlank(); y++) {
    p = putBlanking(p, m, y >= m.vFront && y < m.vFront + m.vSync, m.hActive);
  }
  const uint32_t blankWords = p - g_blank;
  uint32_t *const firstHeader = putBar(g_lineHeader, m);  // 最初の行の前には、黒帯の残った行がない
  p = putBar(putBlanking(firstHeader, m, false, 0), m);
  *p++ = CMD_TMDS | (uint32_t)(WIDTH * m.scale);

  dma_channel_config c = dma_channel_get_default_config(dataChannel);
  channel_config_set_high_priority(&c, true);
  // 最後の記述子: 制御チャネルを表の先頭から起こし直す (自分からは繋がない)
  const uint32_t restart = channel_config_get_ctrl_value(&c);
  channel_config_set_dreq(&c, DREQ_HSTX);
  channel_config_set_chain_to(&c, g_controlChannel);
  const uint32_t words = channel_config_get_ctrl_value(&c);
  // 画素は 16 ビットずつ送る。DMA は狭い書き込みをバスの上下に複製するので、1 ワードに同じ画素が
  // 2 つ並ぶ。それを HSTX が scale 回使って横に拡大する (initHstx)。RGB565_SWAPPED のバイトの入れ替えも DMA がする
  channel_config_set_transfer_data_size(&c, DMA_SIZE_16);
  channel_config_set_bswap(&c, true);
  const uint32_t pixels = channel_config_get_ctrl_value(&c);

  const uint32_t fifo = (uintptr_t)&hstx_fifo_hw->fifo;
  g_list[0] = {(uintptr_t)g_blank, fifo, blankWords, words};
  for (int y = 0; y < m.vActive; y++) {
    const uint32_t *header = y == 0 ? firstHeader : g_lineHeader;
    g_list[1 + y * 2] = {(uintptr_t)header, fifo, (uint32_t)(p - header), words};
    // (最初の 1 画面が描けるまでは、まだ使わない最後のバッファの黒)
    g_list[2 + y * 2] = {(uintptr_t)g_pixels[STRIPS - 1], fifo, WIDTH, pixels};
  }
  g_listStart = (uintptr_t)g_list;
  g_list[1 + m.vActive * 2] = {(uintptr_t)&g_listStart,
                               (uintptr_t)&dma_hw->ch[g_controlChannel].al3_read_addr_trig, 1, restart};
}

void initHstx(const Mode &m) {
  reset_unreset_block_num_wait_blocking(RESET_HSTX);

  // RGB565 の 1 画素 (下位 16 ビット) から 3 レーンの TMDS を作る
  hstx_ctrl_hw->expand_tmds = 4u << HSTX_CTRL_EXPAND_TMDS_L2_NBITS_LSB | 8u << HSTX_CTRL_EXPAND_TMDS_L2_ROT_LSB |
                              5u << HSTX_CTRL_EXPAND_TMDS_L1_NBITS_LSB | 3u << HSTX_CTRL_EXPAND_TMDS_L1_ROT_LSB |
                              4u << HSTX_CTRL_EXPAND_TMDS_L0_NBITS_LSB | 29u << HSTX_CTRL_EXPAND_TMDS_L0_ROT_LSB;
  // 1 ワードから画素を scale 個、同期のシンボルは 1 つ。画素は 16 ビットずつ回して取り出すが、
  // 上下が同じなので何度回しても同じ画素になる
  hstx_ctrl_hw->expand_shift =
      (uint32_t)m.scale << HSTX_CTRL_EXPAND_SHIFT_ENC_N_SHIFTS_LSB | 16u << HSTX_CTRL_EXPAND_SHIFT_ENC_SHIFT_LSB |
      1u << HSTX_CTRL_EXPAND_SHIFT_RAW_N_SHIFTS_LSB | 0u << HSTX_CTRL_EXPAND_SHIFT_RAW_SHIFT_LSB;
  // clk_hstx 5 クロックで 10 ビット (両エッジ)
  hstx_ctrl_hw->csr = 0;
  hstx_ctrl_hw->csr = HSTX_CTRL_CSR_EXPAND_EN_BITS | 5u << HSTX_CTRL_CSR_CLKDIV_LSB |
                      5u << HSTX_CTRL_CSR_N_SHIFTS_LSB | 2u << HSTX_CTRL_CSR_SHIFT_LSB | HSTX_CTRL_CSR_EN_BITS;

  hstx_ctrl_hw->bit[PIN_CLOCK - PIN_FIRST] = HSTX_CTRL_BIT0_CLK_BITS;
  hstx_ctrl_hw->bit[(PIN_CLOCK - PIN_FIRST) ^ 1] = HSTX_CTRL_BIT0_CLK_BITS | HSTX_CTRL_BIT0_INV_BITS;
  for (uint32_t lane = 0; lane < 3; lane++) {
    const int bit = PIN_LANES[lane] - PIN_FIRST;
    const uint32_t sel =
        (lane * 10) << HSTX_CTRL_BIT0_SEL_P_LSB | (lane * 10 + 1) << HSTX_CTRL_BIT0_SEL_N_LSB;
    hstx_ctrl_hw->bit[bit] = sel;
    hstx_ctrl_hw->bit[bit ^ 1] = sel | HSTX_CTRL_BIT0_INV_BITS;
  }
  for (int pin = PIN_FIRST; pin <= PIN_LAST; pin++) {
    gpio_set_function(pin, GPIO_FUNC_HSTX);
    gpio_set_drive_strength(pin, GPIO_DRIVE_STRENGTH_4MA);
  }
}

}  // namespace

bool init(bool hd) {
  const Mode &mode = hd ? MODE_HD : MODE_SD;
  g_scale = mode.scale;
  g_queueLock = spin_lock_init(spin_lock_claim_unused(true));
  g_retiredLock = spin_lock_init(spin_lock_claim_unused(true));
  g2::StripPort port;
  port.lock = [](void *) {
    const uint32_t irq = spin_lock_blocking(g_queueLock);
    g_queueIrq[get_core_num()] = irq;
  };
  port.unlock = [](void *) { spin_unlock(g_queueLock, g_queueIrq[get_core_num()]); };
  port.send = show;
  port.wait = releaseRetired;
  port.maxInFlight = STRIPS;
  if (!g_queue.init({g2::PixelFormat::RGB565_SWAPPED, WIDTH, STRIP_ROWS, STRIPS, g_pixels, port})) return false;

  g_controlChannel = dma_claim_unused_channel(true);
  const int dataChannel = dma_claim_unused_channel(true);
  buildList(mode, dataChannel);
  initHstx(mode);

  // 走査が途切れないように、バスでは DMA を優先する
  hw_set_bits(&bus_ctrl_hw->priority, BUSCTRL_BUS_PRIORITY_DMA_R_BITS | BUSCTRL_BUS_PRIORITY_DMA_W_BITS);
  dma_channel_config c = dma_channel_get_default_config(g_controlChannel);
  channel_config_set_write_increment(&c, true);
  channel_config_set_ring(&c, true, 4);  // データチャネルの 4 つのレジスタ
  channel_config_set_high_priority(&c, true);
  dma_channel_configure(g_controlChannel, &c, &dma_hw->ch[dataChannel], g_list, sizeof(Descriptor) / 4, true);
  return true;
}

g2::StripQueue &queue() { return g_queue; }

}  // namespace dvi
