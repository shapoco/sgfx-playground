// The frame loop on the M5Stack CoreP4X (see board.hpp). Board glue: an
// application does not need to change this file.

#include "board.hpp"

#include <M5Unified.h>
#include <driver/usb_serial_jtag.h>
#include <driver/usb_serial_jtag_vfs.h>
#include <esp_heap_caps.h>
#include <esp_memory_utils.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <hal/cache_ll.h>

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
// The rectangle of the frame being drawn and the number of strips it makes:
// the whole screen unless hooks.frameRect says less
int g_left = 0, g_top = 0, g_right = SCREEN_W, g_bottom = SCREEN_H, g_strips = 0;
g2::Graphics2D g_gfx[2];  // one 2D context per drawing core

// The strips of a frame are drawn by whichever core takes them first, each
// core into the buffers of its own panel queue
std::atomic<int> g_nextStrip{0};
int g_cur[2] = {0, 0};  // the buffer each queue draws into next
uint32_t g_drawUs[2] = {0, 0};
TaskHandle_t g_mainTask = nullptr;
TaskHandle_t g_workerTask = nullptr;
// The second drawing core's stack: static, so always in the internal SRAM.
// From the heap it could land in the LP SRAM (0x5010xxxx) when setup() has
// taken nearly all the rest, and ShapoGFX's SIMD kernels fault there.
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
    const int w = g_right - g_left;
    g.setTarget({g2::PixelFormat::RGB565_SWAPPED, (int16_t)w, (int16_t)rows, (uint32_t)(w * 2),
                 out.buffer(core, idx)});
    g.resetTransform();
    g.translate((float)-g_left, (float)-y);
    g_app.draw(g, y, rows, core);
    g_drawUs[core] += (uint32_t)(esp_timer_get_time() - t0);
    // Only now wait for the previous strip: it went out while this one was
    // drawn
    out.drain(core);
    out.submit(core, idx, g_left, y, w, rows);
  }
}

// The rows of the next frame; every strip is up for taking again
void beginFrame(bool whole) {
  int left = 0, top = 0, right = SCREEN_W, bottom = SCREEN_H;
  if (!whole && g_hooks.frameRect) {
    g_hooks.frameRect(left, top, right, bottom);
    left = std::clamp(left, 0, SCREEN_W);
    top = std::clamp(top, 0, SCREEN_H);
    right = std::clamp(right, left, SCREEN_W);
    bottom = std::clamp(bottom, top, SCREEN_H);
  }
  g_left = left;
  g_top = top;
  g_right = right;
  g_bottom = bottom;
  g_strips = (left < right) ? (bottom - top + g_stripRows - 1) / g_stripRows : 0;
  g_nextStrip.store(0, std::memory_order_relaxed);
}

// hooks.command: the characters that have arrived on the console, complete
// lines to the application. Read from the USB Serial/JTAG driver without
// waiting (installed in run(); without it read() on stdin returned nothing
// and the host's writes stalled).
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

// The motion sensor: a BMI270 or an LSM6DS3TR-C, whichever the board was built
// with. M5Unified has set it up and gives the latest reading only; a shake is
// over sooner than a few frames, so the readings are collected in the sensor's
// own FIFO and fetched together once per frame: 100 per second, up to 16 g.
constexpr int IMU_MAX = 24;
Imu g_imu[IMU_MAX];
int g_imuReadings = 0;
constexpr uint32_t IMU_HZ = 400000;
struct ImuChip {
  uint8_t address, data;  // the register the FIFO is read from
  float g, deg;           // of one step
  int axis[3], sign[3];   // the board's x, y, z (as M5Unified has them, IMU_Class.inl)
  int (*count)();         // readings waiting
} g_chip = {};

uint8_t imuRead(uint8_t reg) { return M5.In_I2C.readRegister8(g_chip.address, reg, IMU_HZ); }

void startImu() {
  auto set = [](uint8_t reg, uint8_t v) {
    M5.In_I2C.writeRegister8(g_chip.address, reg, v, IMU_HZ);
    vTaskDelay(1);
  };
  for (uint8_t a : {(uint8_t)0x68, (uint8_t)0x69}) {
    if (M5.Imu.getType() != m5::imu_bmi270 || M5.In_I2C.readRegister8(a, 0x00, IMU_HZ) != 0x24) continue;
    g_chip = {a, 0x26, 16.0f / 32768, 2000.0f / 32768, {0, 1, 2}, {-1, 1, -1}, [] {
                uint8_t len[2] = {};
                if (!M5.In_I2C.readRegister(g_chip.address, 0x24, len, 2, IMU_HZ)) return 0;
                return ((len[1] & 0x3F) << 8 | len[0]) / 12;
              }};
    set(0x40, 0xA8);  // ACC_CONF: 100 Hz, filter for performance
    set(0x41, 0x03);  // ACC_RANGE: 16 g
    set(0x42, 0xA8);  // GYR_CONF: 100 Hz, the same, as the frames of the FIFO have both
    set(0x43, 0x00);  // GYR_RANGE: 2000 degrees per second
    set(0x45, 0x88);  // FIFO_DOWNS: filtered, every one
    set(0x48, 0x00);  // FIFO_CONFIG_0: the newest overwrite the oldest
    set(0x49, 0xC0);  // FIFO_CONFIG_1: accelerometer and gyroscope, no headers
    set(0x7E, 0xB0);  // flush
    std::printf("board: BMI270 at 0x%02x, FIFO\n", a);
    return;
  }
  for (uint8_t a : {(uint8_t)0x6A, (uint8_t)0x6B}) {
    if (M5.Imu.getType() != m5::imu_lsm6ds3trc || M5.In_I2C.readRegister8(a, 0x0F, IMU_HZ) != 0x6A) continue;
    g_chip = {a, 0x3E, 0.488e-3f, 70e-3f, {1, 0, 2}, {-1, -1, -1}, [] {
                uint8_t st[4] = {};
                if (!M5.In_I2C.readRegister(g_chip.address, 0x3A, st, 4, IMU_HZ)) return 0;
                int words = (st[1] & 0x10) ? 0 : ((st[1] & 7) << 8 | st[0]);
                // (after an overrun the next word may be in the middle of a reading)
                for (int at = (st[3] & 3) << 8 | st[2]; at % 6 && words > 0; at++, words--) {
                  uint8_t skip[2];
                  M5.In_I2C.readRegister(g_chip.address, 0x3E, skip, 2, IMU_HZ);
                }
                return words / 6;
              }};
    set(0x10, 0x44);  // CTRL1_XL: 104 Hz, 16 g
    set(0x11, 0x4C);  // CTRL2_G: 104 Hz, 2000 degrees per second
    set(0x0A, 0x00);  // FIFO_CTRL5: bypass, which empties it
    set(0x08, 0x09);  // FIFO_CTRL3: every gyroscope and accelerometer reading
    set(0x09, 0x00);  // FIFO_CTRL4: nothing else
    set(0x0A, 0x26);  // FIFO_CTRL5: 104 Hz, the newest overwrite the oldest
    std::printf("board: LSM6DS3TR-C at 0x%02x, FIFO\n", a);
    return;
  }
  std::printf("board: unknown motion sensor, one reading per frame\n");
}

int pollImu() {
  if (!g_chip.address) {
    // (M5.update() does not read the sensor)
    if (!M5.Imu.isEnabled() || !M5.Imu.update()) return 0;
    const auto &d = M5.Imu.getImuData();
    g_imu[0] = {{d.accel.x, d.accel.y, d.accel.z}, {d.gyro.x, d.gyro.y, d.gyro.z}};
    return 1;
  }
  // Both give the gyroscope's x, y, z and then the accelerometer's
  constexpr int BYTES = 12;
  static uint8_t data[BYTES * IMU_MAX];
  const int n = std::min(g_chip.count(), IMU_MAX);
  if (n <= 0 || !M5.In_I2C.readRegister(g_chip.address, g_chip.data, data, (size_t)(n * BYTES), IMU_HZ)) return 0;
  int out = 0;
  for (int i = 0; i < n; i++) {
    const uint8_t *const p = data + i * BYTES;
    if (p[1] == 0x80 && p[0] == 0) continue;  // read more than there was
    Imu &m = g_imu[out++];
    for (int k = 0; k < 3; k++) {
      auto v = [&](int at) { return (float)((int16_t)(p[at * 2] | p[at * 2 + 1] << 8) * g_chip.sign[k]); };
      m.gyro[k] = v(g_chip.axis[k]) * g_chip.deg, m.accel[k] = v(3 + g_chip.axis[k]) * g_chip.g;
    }
  }
  return out;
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

  auto m5cfg = M5.config();
  m5cfg.internal_spk = true;
  m5cfg.internal_mic = false;
  m5cfg.internal_imu = true;
  M5.begin(m5cfg);
  std::printf("board: IMU type %d, enabled %d\n", (int)M5.Imu.getType(), (int)M5.Imu.isEnabled());
  if (M5.Imu.isEnabled()) {
    M5.Imu.update();
    const auto &d = M5.Imu.getImuData();
    std::printf("board: M5Unified reads %.2f %.2f %.2f g\n", (double)d.accel.x, (double)d.accel.y, (double)d.accel.z);
    startImu();
  }
  M5.Display.setRotation(0);
  M5.Display.setBrightness(200);
  M5.Display.fillScreen(TFT_BLACK);
  if (M5.Display.width() != SCREEN_W || M5.Display.height() != SCREEN_H) {
    halt("this is not the 480x480 panel of a CoreP4X");
  }

  g_stripRows = std::clamp(app.stripRows, 1, SCREEN_H);
  // The strip buffers first, before anything breaks the internal RAM up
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
  // The console's input goes through the USB Serial/JTAG driver, and so does
  // the output once it is installed. Neither makes the frame loop wait: a read
  // takes what has arrived, and with no host reading, a print waits 50 ms
  // once and is then dropped until the host reads again.
  if (g_hooks.command) {
    usb_serial_jtag_driver_config_t cfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    cfg.tx_buffer_size = 1024;
    if (usb_serial_jtag_driver_install(&cfg) == ESP_OK) usb_serial_jtag_vfs_use_driver();
  }
  // update() of the next frame overlaps the drawing of the current one
  const bool pipelined = g_hooks.present && cores == 2;

  g_mainTask = xTaskGetCurrentTaskHandle();
  // Pinned to the core app_main does not run on (it runs on core 0), on the
  // static stack
  if (cores == 2) {
    g_workerTask = xTaskCreateStaticPinnedToCore(workerTask, "draw1",
                                                 WORKER_STACK_BYTES / sizeof(StackType_t), nullptr,
                                                 5, g_workerStack, &g_workerTcb, 1);
    if (!g_workerTask) halt("worker task not created");
  }
  std::printf("board: %dx%d, %d strips of %d rows, %d core(s); internal RAM free %u, PSRAM free %u\n",
              SCREEN_W, SCREEN_H, (SCREEN_H + g_stripRows - 1) / g_stripRows, g_stripRows, cores,
              (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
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
    const int imus = pollImu();
    g_imuReadings += imus;
    app.update((float)(t0 - start) * 1e-6f, first ? 0.0f : (float)(t0 - prev) * 1e-6f, Input{pollTouch(), 0, imus, g_imu});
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
      const Imu &m = g_imu[0];
      std::printf("board: %.1f readings/s, %.2f %.2f %.2f g, %.0f %.0f %.0f deg/s\n", (double)g_imuReadings * 1e6 / (double)(t2 - logSince), (double)m.accel[0], (double)m.accel[1],
                  (double)m.accel[2], (double)m.gyro[0], (double)m.gyro[1], (double)m.gyro[2]);
      g_imuReadings = 0;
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
