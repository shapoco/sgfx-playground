// The frame loop on the Waveshare RP2350-Touch-LCD-2 (see board.hpp), after
// example/rp2common/runner.cpp of ShapoGFX 1.26.0 (both of its modes: the ring of
// strips and the two buffers that take turns). Board glue: an application
// does not need to change this file.

#include "board.hpp"

#include <malloc.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>

#include "clocks.hpp"
#include "diag.hpp"
#include "hardware/i2c.h"
#include "hardware/spi.h"
#include "hardware/sync.h"
#include "imu_qmi8658.hpp"
#include "panel_st7789.hpp"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "shapoco/gfx2d/strip_queue.hpp"
#include "touch_cst816.hpp"

// The pins come from the board header (boards/waveshare_rp2350_touch_lcd_2.h)
#ifndef BOARD_LCD_SPI
#error "the board header does not name the panel pins (BOARD_LCD_*)"
#endif

// SPI clock of the panel: clk_peri (clk_sys / 2, 125 MHz) / 2
#ifndef BOARD_LCD_BAUD
#define BOARD_LCD_BAUD 62500000
#endif
// 1 turns the screen by 180 degrees (the USB connector on the other side)
#ifndef BOARD_LCD_FLIP
#define BOARD_LCD_FLIP 0
#endif
#ifndef BOARD_BACKLIGHT
#define BOARD_BACKLIGHT 200
#endif

extern "C" char __HeapLimit;  // (the linker script's)

namespace board {

namespace g2 = shapoco::gfx2d;

namespace {

// The ring by default: 8 strips of App::stripRows rows. With 8 rows (40 KB)
// it was as fast as two strips of 80 rows (100 KB) in the library's demo3d
// on this board; with 4 strips of 8 rows the cores waited for the panel
// more often.
constexpr int DEFAULT_STRIPS = 8;
// Of each core's 2D context by default: the state stack and this much
// scratch memory for polygons, rounded rectangles and antialiased shapes.
// The same as the preview's (host/main.cpp).
constexpr size_t ARENA2D_SCRATCH_BYTES = 16384;
constexpr uint64_t LOG_INTERVAL_US = 5000000;
constexpr int LINE_MAX = 255;  // of a command line

App g_app = {};
Hooks g_hooks = {};  // the application's, from the end of setup() on
St7789Panel g_panel;
Cst816Touch g_touch;
Qmi8658 g_imu;
bool g_touchOk = false, g_imuOk = false;
g2::Graphics2D g_gfx[2];  // one 2D context per drawing core
int g_w = SCREEN_W, g_h = SCREEN_H, g_stripRows = 0;
bool g_ring = true;  // a ring of strips (the queue); false: two buffers

// Microseconds per frame, summed over the log interval
struct Stats {
  uint64_t meanwhileUs = 0, updateUs = 0, draw0Us = 0, draw1Us = 0, joinUs = 0, drainUs = 0;
  // Each core's waits for a free strip of the ring (part of its drawing)
  uint64_t waitUs[2] = {0, 0};
  int frames = 0;
};
Stats g_stats;

// What core1 does in the frame: written by core0 before the FIFO push, read
// by core1 after the pop, and not touched by core0 again until core1 pushes
// back
struct Job {
  uint16_t *pixels;
  int y, rows;
};
Job g_job = {};         // two buffers, halves: core1's rows
Job g_strip = {};       // two buffers, turns: the strip both cores take rows of
int g_turnRows = 0;
std::atomic<int> g_nextRow{0};  // the first row of g_strip nobody has taken
bool g_streaming = false;       // the ring: Hooks::drawStream() draws the frame
// Two buffers: the columns of the frame, set before its first strip
int g_frameX = 0, g_frameW = 0;

// The rows [y, y + rows) of the frame's columns into pixels (a row is
// g_frameW pixels)
void drawRows(int core, uint16_t *pixels, int y, int rows) {
  if (rows <= 0) return;
  g2::Graphics2D &g = g_gfx[core];
  g.setTarget({g2::PixelFormat::RGB565_SWAPPED, (int16_t)g_frameW, (int16_t)rows, (uint32_t)(g_frameW * 2), pixels});
  g.resetTransform();
  g.translate((float)-g_frameX, (float)-y);
  g_app.draw(g, y, rows, core);
}

// The ring: take strips of the frame until none are left
void drawStrips(int core) {
  g2::StripQueue &q = g_panel.queue();
  g2::Graphics2D &g = g_gfx[core];
  g2::Strip s;
  for (;;) {
    const g2::StripStatus st = q.acquire(s);
    if (st == g2::StripStatus::DONE) return;
    if (st == g2::StripStatus::BUSY) {
      const uint64_t t0 = time_us_64();
      q.waitFree();
      g_stats.waitUs[core] += time_us_64() - t0;
      continue;
    }
    diagMark(core, Phase::DRAW, s.y);
    g.setTarget(s.target);
    g.resetTransform();
    g.translate((float)-s.x, (float)-s.y);
    g_app.draw(g, s.y, s.target.height, core);
    __dmb();  // the pixels written before the strip is handed to the DMA
    q.commit(s);
  }
}

// Two buffers: take rows of the strip until none are left
void drawTurns(int core) {
  const Job &s = g_strip;
  for (int r; (r = g_nextRow.fetch_add(g_turnRows)) < s.rows;) {
    drawRows(core, s.pixels + r * g_frameW, s.y + r, std::min(g_turnRows, s.rows - r));
  }
}

// core1's stack, larger than the SDK's 2 KB (PICO_CORE1_STACK_SIZE is 0, so
// SCRATCH_X is left to core0's stack, which grows down into it from
// SCRATCH_Y: 8 KB)
constexpr size_t CORE1_STACK_BYTES = 8192;
uint32_t g_core1Stack[CORE1_STACK_BYTES / 4];

// Microseconds core1 drew, handed back through the FIFO
void core1Main() {
  for (;;) {
    diagMark(1, Phase::IDLE, 0);
    (void)multicore_fifo_pop_blocking();
    __dmb();  // see the frame (or the strip) as core0 set it up
    const uint64_t t0 = time_us_64();
    if (g_ring) {
      if (g_streaming) {
        diagMark(1, Phase::DRAW, 0);
        g_hooks.drawStream(g_gfx[1], 1);
      } else {
        drawStrips(1);
      }
    } else {
      diagMark(1, Phase::DRAW, g_job.y);
      if (g_turnRows > 0) {
        drawTurns(1);
      } else {
        drawRows(1, g_job.pixels, g_job.y, g_job.rows);
      }
    }
    __dmb();  // the pixels written before core0 hands them to the DMA
    multicore_fifo_push_blocking((uint32_t)(time_us_64() - t0));
  }
}

// The rectangle of the frame (Hooks::frameRect, within the screen); false
// when it is empty
bool frameRect(int &left, int &top, int &right, int &bottom) {
  if (!g_hooks.frameRect) return true;
  g_hooks.frameRect(left, top, right, bottom);
  left = std::max(left, 0);
  top = std::max(top, 0);
  right = std::min(right, g_w);
  bottom = std::min(bottom, g_h);
  return left < right && top < bottom;
}

// The application's work beside the drawing
void meanwhile() {
  if (!g_hooks.meanwhile) return;
  diagMark(0, Phase::UPDATE, 1);
  const uint64_t t0 = time_us_64();
  g_hooks.meanwhile();
  g_stats.meanwhileUs += time_us_64() - t0;
}

// One frame, drawn by `cores` cores (core1 must be running for 2). Its last
// strip is left in flight.
void drawOneFrame(int cores) {
  const uint64_t d0 = time_us_64();
  if (g_ring) {
    // Both cores take strips until the frame has none left; the renderer
    // takes them itself when the application streams (it begins the frame)
    g2::StripQueue &q = g_panel.queue();
    g_streaming = g_hooks.beginStream && g_hooks.drawStream && g_hooks.beginStream(q);
    if (!g_streaming) {
      int left = 0, top = 0, right = g_w, bottom = g_h;
      if (!frameRect(left, top, right, bottom)) return;
      q.beginFrame((int16_t)left, (int16_t)top, (int16_t)(right - left), (int16_t)(bottom - top));
    }
    if (cores == 2) {
      __dmb();
      multicore_fifo_push_blocking(0);
    }
    meanwhile();
    if (g_streaming) {
      diagMark(0, Phase::DRAW, 0);
      g_hooks.drawStream(g_gfx[0], 0);
    } else {
      drawStrips(0);
    }
    const uint64_t d1 = time_us_64();
    g_stats.draw0Us += d1 - d0;
    if (cores == 2) {
      diagMark(0, Phase::WAIT_CORE1, 0);
      g_stats.draw1Us += multicore_fifo_pop_blocking();
      __dmb();
      g_stats.joinUs += time_us_64() - d1;
    }
    return;
  }

  meanwhile();
  // Two buffers that take turns, free running across frames: the last strip
  // of a frame is still going out when the next frame starts, so its first
  // strip takes the other buffer
  static int cur = 0;
  int left = 0, top = 0, right = g_w, bottom = g_h;
  if (!frameRect(left, top, right, bottom)) return;
  g_frameX = left;
  g_frameW = right - left;
  for (int y = top; y < bottom; y += g_stripRows) {
    const int rows = std::min(g_stripRows, bottom - y);
    const int idx = cur;
    cur ^= 1;
    uint16_t *buf = g_panel.buffer(idx);

    // The buffer was last pushed two strips ago, and the drain before the
    // previous strip's submit waited for that
    const uint64_t s0 = time_us_64();
    uint64_t s1;
    if (cores == 2) {
      const int upper = rows / 2;
      g_job = {buf + upper * g_frameW, y + upper, rows - upper};
      g_strip = {buf, y, rows};
      g_nextRow.store(0);
      __dmb();
      multicore_fifo_push_blocking(0);
      diagMark(0, Phase::DRAW, y);
      if (g_turnRows > 0) {
        drawTurns(0);
      } else {
        drawRows(0, buf, y, upper);
      }
      s1 = time_us_64();
      diagMark(0, Phase::WAIT_CORE1, y);
      g_stats.draw1Us += multicore_fifo_pop_blocking();
      __dmb();
    } else {
      diagMark(0, Phase::DRAW, y);
      drawRows(0, buf, y, rows);  // (in one piece: no one to share with)
      s1 = time_us_64();
    }
    const uint64_t s2 = time_us_64();
    diagMark(0, Phase::WAIT_PANEL, y);
    // Only now wait for the previous strip: it went out while this one was
    // drawn
    g_panel.drain();
    if (y == top) g_panel.beginFrame(top, bottom, left, right);
    const uint64_t s3 = time_us_64();
    __dmb();  // the pixels in memory before the DMA reads them
    g_panel.submit(idx, rows, g_frameW);

    g_stats.draw0Us += s1 - s0;
    g_stats.joinUs += s2 - s1;
    g_stats.drainUs += s3 - s2;
  }
}

// The characters typed on the console since the last frame; a complete line
// goes to the application. Returns at once when there are none.
void pollConsole() {
  static char line[LINE_MAX + 1];
  static int len = 0;
  // (at most a line per frame, so that pasted text cannot hold a frame up)
  for (int n = 0; n <= LINE_MAX; n++) {
    const int c = getchar_timeout_us(0);
    if (c < 0) return;  // PICO_ERROR_TIMEOUT: nothing more
    if (c == '\r' || c == '\n') {
      if (len == 0) continue;  // (the second half of CR LF, an empty line)
      line[len] = 0;
      len = 0;
      g_hooks.command(line);
      return;
    }
    if (len < LINE_MAX) line[len++] = (char)c;
  }
}

// One pointer, in screen pixels. The touch reports the panel's portrait
// coordinates; the landscape screen has x along the touch's y (Waveshare's
// demo maps them so too).
Pointer pollTouch() {
  Pointer p = {};
  int tx = 0, ty = 0;
  if (!g_touchOk || !g_touch.read(tx, ty)) return p;
  int x = std::clamp(g_app.portrait ? tx : ty, 0, g_w - 1);
  int y = std::clamp(g_app.portrait ? ty : g_h - 1 - tx, 0, g_h - 1);
  if (BOARD_LCD_FLIP) {
    x = g_w - 1 - x;
    y = g_h - 1 - y;
  }
  p.down = true;
  p.x = (int16_t)x;
  p.y = (int16_t)y;
  return p;
}

// What malloc() can still give: the free blocks of the heap and the part
// of it never taken
size_t heapLeft() { return (size_t)mallinfo().fordblks + (size_t)(&__HeapLimit - (char *)sbrk(0)); }

[[noreturn]] void halt(const char *msg) {
  for (;;) {
    std::printf("board: %s\n", msg);
    sleep_ms(2000);
  }
}

}  // namespace

void *alloc(size_t bytes, bool) {
  // malloc() aligns to 8 bytes; the block is never freed, so the pointer
  // may be moved up
  void *p = std::malloc(bytes + 8);
  if (!p) {
    std::printf("board: %u bytes did not fit (heap left %u)\n", (unsigned)bytes, (unsigned)heapLeft());
    return nullptr;
  }
  p = (void *)(((uintptr_t)p + 15) & ~(uintptr_t)15);
  std::printf("board: %u bytes, heap left %u\n", (unsigned)bytes, (unsigned)heapLeft());
  return p;
}

void drawFrame() {
  drawOneFrame(1);
  if (g_ring) {
    g_panel.queue().flush();
  } else {
    g_panel.drain();
  }
  g_stats = Stats();
}

void run(const App &app) {
  // 250 MHz at 1.20 V, clk_peri at 125 MHz (see clocks.hpp); before stdio
  const bool clockOk = initClocks(defaultClockConfig());
  stdio_init_all();
  g_app = app;
  const int cores = std::clamp(app.drawCores, 1, 2);
  const int strips = (app.strips == 0) ? DEFAULT_STRIPS : std::clamp(app.strips, 2, (int)g2::StripQueue::STRIPS_MAX);
  g_ring = strips > 2;
  g_w = app.portrait ? BOARD_LCD_WIDTH : BOARD_LCD_HEIGHT;
  g_h = app.portrait ? BOARD_LCD_HEIGHT : BOARD_LCD_WIDTH;
  // (a strip of the queue has 255 rows at most)
  g_stripRows = std::clamp(app.stripRows, 1, g_ring ? std::min(g_h, 255) : g_h);
  g_turnRows = g_ring ? 0 : std::max(app.turnRows, 0);

  // The panel first: its reset also resets the touch controller. The strip
  // buffers with it, before anything breaks the heap up
  PanelConfig pc = {};
  pc.spi = SPI_INSTANCE(BOARD_LCD_SPI);
  pc.sckPin = BOARD_LCD_SCK_PIN;
  pc.mosiPin = BOARD_LCD_MOSI_PIN;
  pc.csPin = BOARD_LCD_CS_PIN;
  pc.dcPin = BOARD_LCD_DC_PIN;
  pc.rstPin = BOARD_LCD_RST_PIN;
  pc.blPin = BOARD_LCD_BL_PIN;
  pc.nativeW = BOARD_LCD_WIDTH;
  pc.nativeH = BOARD_LCD_HEIGHT;
  pc.baud = BOARD_LCD_BAUD;
  pc.landscape = !app.portrait;
  pc.flip = BOARD_LCD_FLIP != 0;
  pc.backlight = BOARD_BACKLIGHT;
  const bool panelOk = g_panel.init(pc, g_stripRows, strips);
  if (panelOk) {
    g_panel.clear();
    g_panel.setBacklight(pc.backlight);
  }

  if (!app.noTouch) {
    TouchConfig tc = {};
    tc.i2c = I2C_INSTANCE(BOARD_TOUCH_I2C);
    tc.sdaPin = BOARD_TOUCH_SDA_PIN;
    tc.sclPin = BOARD_TOUCH_SCL_PIN;
    tc.addr = BOARD_TOUCH_ADDR;
    tc.baud = 400000;
    g_touchOk = g_touch.init(tc);
    g_imuOk = g_imu.init(tc.i2c);
  }

  // Give a USB terminal a moment to attach, so that the header is seen
  sleep_ms(1500);
  const ClockReport &cr = clockReport();
  std::printf("board: %dx%d, %d strips of %d rows%s, %d core(s)\n", g_w, g_h, strips, g_stripRows,
              g_ring ? " (ring)" : "", cores);
  std::printf("board: clk_sys %lu Hz%s, clk_peri %lu Hz, SPI %lu Hz, QMI timing 0x%08lx -> 0x%08lx\n",
              (unsigned long)cr.sysHz, clockOk ? "" : " (not as asked)", (unsigned long)cr.periHz,
              (unsigned long)g_panel.baud(), (unsigned long)cr.qmiTimingBefore, (unsigned long)cr.qmiTimingAfter);
  if (app.noTouch) {
    std::printf("board: touch not used\n");
  } else {
    std::printf("board: touch %s, chip id 0x%02x\n", g_touchOk ? "ok" : "does not answer", g_touch.chipId());
  }
  std::printf("board: IMU %s, address 0x%02x\n", g_imuOk ? "QMI8658" : "does not answer", g_imu.address());
  diagReport();
  if (!panelOk) halt("the strip buffers did not fit");

  for (int i = 0; i < cores && app.arena2dBytes >= 0; i++) {
    const size_t bytes =
        app.arena2dBytes > 0 ? (size_t)app.arena2dBytes : g2::Graphics2D::arenaBytes(ARENA2D_SCRATCH_BYTES);
    void *arena = alloc(bytes, true);
    if (!arena || !g_gfx[i].init(arena, bytes)) halt("no memory for the 2D context");
  }

  app.setup(g_w, g_h);
  // (only now: the application fills its hooks in during setup(), and
  // drawFrame() from inside setup() uses none)
  if (app.hooks) g_hooks = *app.hooks;
  std::printf("board: heap left %u\n", (unsigned)heapLeft());
  if (cores == 2) multicore_launch_core1_with_stack(core1Main, g_core1Stack, sizeof(g_core1Stack));

  const uint64_t start = time_us_64();
  uint64_t prev = start, logSince = start;
  bool first = true;
  g_stats = Stats();
  diagStartWatchdog();
  for (;;) {
    diagFeedWatchdog();
    diagMark(0, Phase::UPDATE, 0);
    // (the last strips of the frame before are still going out)
    const uint64_t t0 = time_us_64();
    if (g_hooks.command) pollConsole();
    Input input = {pollTouch(), 0, {}};
    input.imu.valid = g_imuOk && g_imu.read(input.imu.accel, input.imu.gyro);
    app.update((float)(t0 - start) * 1e-6f, first ? 0.0f : (float)(t0 - prev) * 1e-6f, input);
    // Nothing is being drawn now, so what update() built can be shown at
    // once
    if (g_hooks.present) g_hooks.present();
    first = false;
    prev = t0;
    g_stats.updateUs += time_us_64() - t0;

    drawOneFrame(cores);
    g_stats.frames++;

    diagMark(0, Phase::END_FRAME, 0);
    const uint64_t now = time_us_64();
    if (now - logSince >= LOG_INTERVAL_US) {
      const Stats &s = g_stats;
      const int n = s.frames;
      const int fps10 = (int)((uint64_t)n * 10000000 / (now - logSince));
      if (g_ring) {
        std::printf("board: %d.%d fps, us/frame: update %llu, draw core0 %llu (its other work %llu) core1 %llu, of which waiting for a "
                    "strip %llu / %llu\n",
                    fps10 / 10, fps10 % 10, s.updateUs / n, (s.draw0Us - s.meanwhileUs) / n, s.meanwhileUs / n, s.draw1Us / n, s.waitUs[0] / n,
                    s.waitUs[1] / n);
      } else {
        std::printf("board: %d.%d fps, us/frame: update %llu, draw core0 %llu core1 %llu, wait core1 %llu, wait "
                    "panel %llu\n",
                    fps10 / 10, fps10 % 10, s.updateUs / n, s.draw0Us / n, s.draw1Us / n, s.joinUs / n,
                    s.drainUs / n);
      }
      g_stats = Stats();
      logSince = now;
    }
  }
}

}  // namespace board
