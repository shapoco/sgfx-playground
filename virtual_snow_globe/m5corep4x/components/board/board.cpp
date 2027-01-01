// The frame loop on the M5Stack CoreP4X (see board.hpp). Board glue: an
// application does not need to change this file.

#include "board.hpp"

#include <M5Unified.h>
#include <esp_heap_caps.h>
#include <esp_memory_utils.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <hal/cache_ll.h>

#include <driver/usb_serial_jtag.h>
#include <driver/usb_serial_jtag_vfs.h>

#include <algorithm>
#include <atomic>
#include <cstdio>

#include "panel_out.hpp"

namespace board {

namespace g2 = shapoco::gfx2d;

namespace {

// Works around a hardware fault of the ESP32-P4 that ESP-IDF 6.1.1 runs into
// (https://github.com/espressif/esp-idf/issues/19369). cache_hal_init() sets
// the arbitration of the L1 data cache to 2; a core that spins on one address
// can then starve the other core until its access ends in a "Store access
// fault", mostly at boot while the stacks of the first tasks are filled. 0 is
// the setting that Espressif calls safe. A constructor, because it has to be
// set before the scheduler starts. Can go once ESP-IDF has the fix.
__attribute__((constructor(101))) void fixCacheArbitration() {
  cache_ll_preload_set_strategy(1, CACHE_TYPE_DATA, CACHE_LL_ID_ALL,
                                CACHE_LL_PRELOAD_UNTIL_FETCH_DONE);
}

// Of each core's 2D context: the state stack and the scratch memory of
// polygons, rounded rectangles and antialiased shapes
constexpr size_t ARENA2D_SCRATCH_BYTES = 16384;
constexpr uint32_t WORKER_STACK_BYTES = 16 * 1024;
constexpr int64_t LOG_INTERVAL_US = 5000000;

App g_app = {};
Hooks g_hooks = {};
int g_stripRows = 0;
// The rows of the frame being drawn and the number of strips they make: the
// whole screen unless hooks.frameRows says less
int g_top = 0, g_bottom = SCREEN_H, g_strips = 0;
g2::Graphics2D g_gfx[2];  // one 2D context per drawing core

// The strips of a frame are drawn by whichever core takes them first, each
// core into the buffers of its own panel queue
std::atomic<int> g_nextStrip{0};
int g_cur[2] = {0, 0};  // the buffer each queue draws into next
uint32_t g_drawUs[2] = {0, 0};
TaskHandle_t g_mainTask = nullptr;
TaskHandle_t g_workerTask = nullptr;
// The drawing worker's stack is static (.bss, internal SRAM), never heap:
// with the network stack linked in, the internal heap's largest block was
// smaller than this stack when the task was created, so xTaskCreate placed
// it in the LP/RTC RAM heap region (0x5010xxxx) -- and ShapoGFX's PIE
// kernels fault (Load access fault) on the stack buffers of glyph
// blending there (measured: Core 1 panic in pie::blendColorsRow,
// MTVAL/SP in 0x5010xxxx, reboot loop). Internal SRAM is PIE-accessible.
alignas(16) StackType_t g_workerStack[WORKER_STACK_BYTES / sizeof(StackType_t)];
StaticTask_t g_workerTcb;

void drawStrips(int core) {
  PanelOut &out = panelOut();
  g2::Graphics2D &g = g_gfx[core];
  for (;;) {
    const int s = g_nextStrip.fetch_add(1, std::memory_order_relaxed);
    if (s >= g_strips) break;
    const int y = g_top + s * g_stripRows;
    const int rows = std::min(g_stripRows, g_bottom - y);
    const int idx = g_cur[core];
    g_cur[core] ^= 1;
    // This buffer was pushed two strips ago, and the drain before the
    // previous strip's submit waited for that
    const int64_t t0 = esp_timer_get_time();
    g.setTarget({g2::PixelFormat::RGB565_SWAPPED, (int16_t)SCREEN_W, (int16_t)rows,
                 (uint32_t)(SCREEN_W * 2), out.buffer(core, idx)});
    g.resetTransform();
    g.translate(0.0f, (float)-y);
    g_app.draw(g, y, rows, core);
    g_drawUs[core] += (uint32_t)(esp_timer_get_time() - t0);
    // Only now wait for the previous strip: it went out while this one was
    // drawn
    out.drain(core);
    out.submit(core, idx, y, rows);
  }
}

// The rows of the next frame; every strip is up for taking again
void beginFrame(bool whole) {
  int top = 0, bottom = SCREEN_H;
  if (!whole && g_hooks.frameRows) {
    g_hooks.frameRows(top, bottom);
    top = std::clamp(top, 0, SCREEN_H);
    bottom = std::clamp(bottom, top, SCREEN_H);
  }
  g_top = top;
  g_bottom = bottom;
  g_strips = (bottom - top + g_stripRows - 1) / g_stripRows;
  g_nextStrip.store(0, std::memory_order_relaxed);
}

// hooks.command: the characters that have arrived on the console, complete
// lines to the application. The USB Serial/JTAG driver's read with no
// timeout returns at once when there are none, also with no host attached.
void pollConsole() {
  static char line[256];
  static int len = 0;
  uint8_t buf[64];
  for (;;) {
    const int n = usb_serial_jtag_read_bytes(buf, sizeof(buf), 0);
    if (n <= 0) break;
    for (int i = 0; i < n; i++) {
      const char c = (char)buf[i];
      if (c == '\n' || c == '\r') {
        if (len > 0) {
          line[len] = 0;
          len = 0;
          g_hooks.command(line);
        }
      } else if (len < (int)sizeof(line) - 1) {
        line[len++] = c;
      }
    }
  }
}

void workerTask(void *) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    drawStrips(1);
    xTaskNotifyGive(g_mainTask);
  }
}

ImuSample pollImu() {
  ImuSample s = {};
  s.type = (int)M5.Imu.getType();
  if (M5.Imu.isEnabled()) {
    // getImuData() only converts what update() has read from the sensor, and
    // M5.update() does not call that
    M5.Imu.update();
    const auto &d = M5.Imu.getImuData();
    s.valid = true;
    s.accel[0] = d.accel.x;
    s.accel[1] = d.accel.y;
    s.accel[2] = d.accel.z;
    s.gyro[0] = d.gyro.x;
    s.gyro[1] = d.gyro.y;
    s.gyro[2] = d.gyro.z;
  }
  return s;
}

Pointer pollTouch() {
  Pointer p = {};
  if (M5.Touch.getCount() > 0) {
    const auto &d = M5.Touch.getDetail(0);
    if (d.isPressed()) {
      p.down = true;
      p.x = (int16_t)d.x;
      p.y = (int16_t)d.y;
    }
  }
  return p;
}

[[noreturn]] void halt(const char *msg) {
  for (;;) {
    std::printf("board: %s\n", msg);
    vTaskDelay(pdMS_TO_TICKS(2000));
  }
}

}  // namespace

void *alloc(size_t bytes, bool internal) {
  void *p = nullptr;
  for (int i = 0; i < 2 && !p; i++, internal = !internal) {
    p = heap_caps_aligned_alloc(
        16, bytes, (internal ? MALLOC_CAP_INTERNAL : MALLOC_CAP_SPIRAM) | MALLOC_CAP_8BIT);
    // When the SRAM is used up, ESP-IDF hands out the LP SRAM as internal RAM:
    // over 20 times slower to read than the SRAM or cached PSRAM
    if (p && internal && !esp_ptr_in_dram(p)) {
      heap_caps_free(p);
      p = nullptr;
    }
    if (p) {
      std::printf("board: %u bytes in %s\n", (unsigned)bytes, internal ? "internal RAM" : "PSRAM");
    }
  }
  if (!p) std::printf("board: %u bytes did not fit\n", (unsigned)bytes);
  return p;
}

void drawFrame() {
  beginFrame(true);
  drawStrips(0);
  panelOut().drain(0);
}

void run(const App &app) {
  g_app = app;
  const int cores = std::clamp(app.drawCores, 1, 2);
  // What the early initializers (ESP-Hosted's constructor runs before
  // app_main) and the system tasks have left of the internal RAM
  std::printf("board: internal RAM at run(): free %u, largest block %u\n",
              (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
              (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL |
                                                         MALLOC_CAP_8BIT));

  auto m5cfg = M5.config();
  m5cfg.internal_spk = false;
  m5cfg.internal_mic = false;
  m5cfg.internal_imu = true;  // this app estimates its pose from the IMU
  M5.begin(m5cfg);
  {
    const char *imuName = "none";
    switch (M5.Imu.getType()) {
      case m5::imu_bmi270: imuName = "BMI270"; break;
      case m5::imu_lsm6ds3trc: imuName = "LSM6DS3TR-C"; break;
      case m5::imu_none: break;
      default: imuName = "unknown"; break;
    }
    std::printf("board: IMU %s (type %d, enabled %d)\n", imuName,
                (int)M5.Imu.getType(), (int)M5.Imu.isEnabled());
  }
  M5.Display.setRotation(0);
  M5.Display.setBrightness(200);
  M5.Display.fillScreen(TFT_BLACK);
  if (M5.Display.width() != SCREEN_W || M5.Display.height() != SCREEN_H) {
    halt("this is not the 480x480 panel of a CoreP4X");
  }

  g_stripRows = std::clamp(app.stripRows, 1, SCREEN_H);
  // The strip buffers next, before the application and its services take
  // their share. They cannot go before M5.begin() (the panel framebuffer
  // is only known after it, and ESP-Hosted's constructor has already run
  // before app_main), so panel_ppa.cpp falls back to PSRAM per buffer if
  // the internal heap is too fragmented by then.
  if (!panelOut().init(M5.Display, SCREEN_W, SCREEN_H, 1, g_stripRows, cores)) {
    halt("panel output failed");
  }
  for (int i = 0; i < cores; i++) {
    const size_t bytes = g2::Graphics2D::arenaBytes(ARENA2D_SCRATCH_BYTES);
    void *arena = alloc(bytes, !app.contextArenasInPsram);
    if (!arena || !g_gfx[i].init(arena, bytes)) halt("no memory for the 2D context");
  }

  // The panel and the contexts are ready: setup() may call drawFrame()
  app.setup(SCREEN_W, SCREEN_H);
  if (app.hooks) g_hooks = *app.hooks;
  // The console's input: without the USB Serial/JTAG driver read() on
  // stdin returned nothing (v4's serial commands never arrived). With
  // it, pollConsole() reads what has arrived without waiting.
  if (g_hooks.command) {
    usb_serial_jtag_driver_config_t ucfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    usb_serial_jtag_driver_install(&ucfg);
    usb_serial_jtag_vfs_use_driver();
  }
  // update() of the next frame overlaps the drawing of the current one
  const bool pipelined = g_hooks.present && cores == 2;

  g_mainTask = xTaskGetCurrentTaskHandle();
  // Pinned to the core app_main does not run on (it runs on core 0).
  // Static creation on the internal-SRAM stack above: see g_workerStack.
  if (cores == 2) {
    g_workerTask = xTaskCreateStaticPinnedToCore(
        workerTask, "draw1", WORKER_STACK_BYTES / sizeof(StackType_t), nullptr, 5, g_workerStack,
        &g_workerTcb, 1);
    if (!g_workerTask) halt("worker task not created");
    std::printf("board: draw1 worker stack %p..%p (static, internal SRAM)\n",
                (void *)g_workerStack, (void *)(g_workerStack + WORKER_STACK_BYTES / sizeof(StackType_t)));
  }
  std::printf(
      "board: %dx%d, %d strips of %d rows, %d core(s); internal RAM free %u "
      "(largest block %u), PSRAM free %u\n",
      SCREEN_W, SCREEN_H, (SCREEN_H + g_stripRows - 1) / g_stripRows, g_stripRows, cores,
      (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
      (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
      (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));

  const int64_t start = esp_timer_get_time();
  int64_t prev = start, logSince = start, updateUs = 0;
  int frames = 0;
  bool first = true;
  g_drawUs[0] = g_drawUs[1] = 0;
  // The input, the console and update() of the application
  const auto update = [&] {
    const int64_t t0 = esp_timer_get_time();
    M5.update();
    if (g_hooks.command) pollConsole();
    app.update((float)(t0 - start) * 1e-6f, first ? 0.0f : (float)(t0 - prev) * 1e-6f, Input{pollTouch(), 0, pollImu()});
    first = false;
    prev = t0;
    updateUs += esp_timer_get_time() - t0;
  };
  // Pipelined, every turn of the loop draws the frame presented; the first
  // one is made here
  if (pipelined) {
    update();
    g_hooks.present();
  }
  for (;;) {
    // The last strip of each queue is still going out when the next frame
    // starts; its first strip takes the other buffer
    if (pipelined) {
      // Core 1 draws the frame presented while core 0 builds the next one
      // and then takes what strips are left
      beginFrame(false);
      xTaskNotifyGive(g_workerTask);
      update();
      drawStrips(0);
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      // No draw() is running now
      g_hooks.present();
    } else {
      update();
      if (g_hooks.present) g_hooks.present();
      beginFrame(false);
      if (cores == 2) xTaskNotifyGive(g_workerTask);
      drawStrips(0);
      if (cores == 2) ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }
    frames++;

    const int64_t t2 = esp_timer_get_time();
    if (t2 - logSince >= LOG_INTERVAL_US) {
      const int fps10 = (int)((int64_t)frames * 10000000 / (t2 - logSince));
      std::printf("board: %d.%d fps, us/frame: update %lld, draw core0 %u core1 %u\n", fps10 / 10,
                  fps10 % 10, updateUs / frames, (unsigned)(g_drawUs[0] / frames),
                  (unsigned)(g_drawUs[1] / frames));
      frames = 0;
      updateUs = 0;
      g_drawUs[0] = g_drawUs[1] = 0;
      logSince = t2;
    }
    // A frame that takes no time must not starve the other tasks (Wi-Fi,
    // the idle task) of core 0
    if (!app.noFrameYield) vTaskDelay(1);
  }
}

}  // namespace board
