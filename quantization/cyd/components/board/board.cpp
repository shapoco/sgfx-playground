// The frame loop on the Cheap Yellow Display (see board.hpp). Board glue: an
// application does not need to change this file. After the loop of
// ShapoGFX 1.26.0's example/cyd/demo3d/main/app_main.cpp.

#include "board.hpp"

#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <atomic>
#include <cstdio>

#include "console.h"
#include "device.hpp"

namespace board {

namespace g2 = shapoco::gfx2d;

namespace {

// Of each core's 2D context: the state stack and the scratch memory of
// polygons, rounded rectangles and antialiased shapes (as in the preview)
constexpr size_t ARENA2D_SCRATCH_BYTES = 16384;
constexpr uint32_t WORKER_STACK_BYTES = 8 * 1024;
constexpr int64_t LOG_INTERVAL_US = 5000 * 1000;
// The ring holds this many rows of the picture (8 strips of 8 rows): how far
// the cores may draw ahead of the transfer, and how much of a frame goes out
// while the next is built. Taller strips make it a ring of fewer, but of
// one more than the cores that draw at least.
constexpr int RING_ROWS = 64;
// A resistive panel loses a finger for moments: off the screen for this long
// is a release
constexpr int64_t RELEASE_US = 80000;
// Byte-addressable data RAM. MALLOC_CAP_INTERNAL alone may give memory of
// the ESP32's IRAM, where a write of a byte panics.
constexpr uint32_t RAM_CAPS = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;

App g_app = {};
Hooks g_hooks = {};  // of the application, once setup() has returned
Device g_device;
g2::Graphics2D g_gfx[2];  // one 2D context per drawing core
int g_w = SCREEN_W, g_h = SCREEN_H;
bool g_up = false;  // panel and 2D contexts are ready

uint32_t g_drawUs[2] = {0, 0};
TaskHandle_t g_mainTask = nullptr;
TaskHandle_t g_workerTask = nullptr;

// How the cores draw the frame (or, with TURNS, the strip) at hand
enum class Job : uint8_t {
  STRIPS,  // each core takes strips from the queue and calls draw()
  TURNS,   // the cores take turns at rows of g_shared (App::turnRows)
  STREAM,  // the application's renderer takes the strips (Hooks::drawStream)
};
Job g_job = Job::STRIPS;

// With App::turnRows: the strip all cores draw now
g2::Strip g_shared;
int g_turnRows = 0;
std::atomic<int> g_nextRow{0};  // of the strip, the first nobody has taken

// The strips of a frame are drawn by whichever core takes them first; the
// queue sends them in the order of their rows
void drawStrips(int core) {
  g2::StripQueue &queue = g_device.panel().queue();
  g2::Graphics2D &g = g_gfx[core];
  g2::Strip strip;
  for (;;) {
    const g2::StripStatus status = queue.acquire(strip);
    if (status == g2::StripStatus::DONE) break;
    if (status == g2::StripStatus::BUSY) {
      queue.waitFree();  // every strip of the ring is drawn or on its way
      continue;
    }
    const int64_t t0 = esp_timer_get_time();
    g.setTarget(strip.target);
    g.resetTransform();
    g.translate((float)-strip.x, (float)-strip.y);
    g_app.draw(g, strip.y, strip.target.height, core);
    g_drawUs[core] += (uint32_t)(esp_timer_get_time() - t0);
    queue.commit(strip);
  }
}

// A few rows of the shared strip at a time, until none are left
void drawTurns(int core) {
  g2::Graphics2D &g = g_gfx[core];
  const g2::Strip &s = g_shared;
  const int64_t t0 = esp_timer_get_time();
  for (int y; (y = g_nextRow.fetch_add(g_turnRows, std::memory_order_relaxed)) < s.target.height;) {
    g2::Surface target = s.target;
    target.height = (int16_t)std::min(g_turnRows, s.target.height - y);
    target.pixels = s.target.linePtr(y);
    g.setTarget(target);
    g.resetTransform();
    g.translate((float)-s.x, (float)-(s.y + y));
    g_app.draw(g, s.y + y, target.height, core);
  }
  g_drawUs[core] += (uint32_t)(esp_timer_get_time() - t0);
}

// What a core does when a frame (or a shared strip) is handed out
void drawJob(int core) {
  switch (g_job) {
    case Job::STREAM: {
      // (the time includes what the renderer waits for a free strip)
      const int64_t t0 = esp_timer_get_time();
      g_hooks.drawStream(g_gfx[core], core);
      g_drawUs[core] += (uint32_t)(esp_timer_get_time() - t0);
      break;
    }
    case Job::TURNS: drawTurns(core); break;
    default: drawStrips(core); break;
  }
}

void workerTask(void *) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    drawJob(1);
    xTaskNotifyGive(g_mainTask);
  }
}

// App::turnRows: core 0 takes the strips of the frame one after the other
// and both cores draw each; it goes out while the next one is drawn
void drawSharedStrips(bool twoCores) {
  g2::StripQueue &queue = g_device.panel().queue();
  for (;;) {
    const g2::StripStatus status = queue.acquire(g_shared);
    if (status == g2::StripStatus::DONE) break;
    if (status == g2::StripStatus::BUSY) {
      queue.waitFree();
      continue;
    }
    g_nextRow.store(0, std::memory_order_relaxed);
    if (twoCores) xTaskNotifyGive(g_workerTask);
    drawTurns(0);
    if (twoCores) ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    queue.commit(g_shared);
  }
}

// The serial console, polled: complete lines go to the application
void pollConsole(void (*command)(const char *line)) {
  static char line[256];
  static int len = 0;
  char in[64];
  for (int n; (n = board_console_read(in, sizeof(in))) > 0;) {
    for (int i = 0; i < n; i++) {
      const char c = in[i];
      if (c == '\r' || c == '\n') {
        if (len > 0) {
          line[len] = '\0';
          len = 0;
          command(line);
        }
      } else if (c == '\b' || c == 0x7f) {
        if (len > 0) len--;
      } else if (len < (int)sizeof(line) - 1) {
        line[len++] = c;
      }
    }
  }
}

Pointer pollTouch(int64_t now) {
  static Pointer last = {};
  static int64_t lastDown = 0;
  int x = 0, y = 0;
  if (g_device.readTouch(x, y)) {
    last = {true, (int16_t)x, (int16_t)y};
    lastDown = now;
  } else if (last.down && now - lastDown > RELEASE_US) {
    last.down = false;
  }
  return last;
}

[[noreturn]] void halt(const char *msg) {
  for (;;) {
    std::printf("board: %s\n", msg);
    vTaskDelay(pdMS_TO_TICKS(2000));
  }
}

}  // namespace

void *alloc(size_t bytes, bool /*internal*/) {
  void *p = heap_caps_aligned_alloc(16, bytes, RAM_CAPS);
  if (p) {
    std::printf("board: %u bytes of RAM\n", (unsigned)bytes);
  } else {
    std::printf("board: %u bytes did not fit (free %u, largest block %u)\n", (unsigned)bytes,
                (unsigned)heap_caps_get_free_size(RAM_CAPS), (unsigned)heap_caps_get_largest_free_block(RAM_CAPS));
  }
  return p;
}

void drawFrame() {
  if (!g_up) return;
  g2::StripQueue &queue = g_device.panel().queue();
  queue.beginFrame(0, 0, (int16_t)g_w, (int16_t)g_h);
  drawStrips(0);
  queue.flush();
}

void run(const App &app) {
  g_app = app;
  const int cores = std::clamp(app.drawCores, 1, 2);
  // (a strip of the queue has 255 rows at most)
  const int stripRows = std::clamp(app.stripRows, 1, SCREEN_H);
  const int strips =
      std::clamp(app.ringStrips > 0 ? app.ringStrips : std::max(RING_ROWS / stripRows, cores + 1), 2,
                 (int)g2::StripQueue::STRIPS_MAX);
  g_turnRows = std::clamp(app.turnRows, 0, stripRows);
  g_w = app.portrait ? SCREEN_H : SCREEN_W;
  g_h = app.portrait ? SCREEN_W : SCREEN_H;

  // The strip ring first, before anything breaks the RAM up. This shows the
  // calibration screen too, when one is due, and returns after it.
  if (!g_device.init(stripRows, !app.portrait, strips)) halt("panel output failed");
  if (g_device.panel().width() != g_w || g_device.panel().height() != g_h) {
    halt("the panel is not turned as asked");
  }
  for (int i = 0; i < cores && app.arena2dBytes >= 0; i++) {
    const size_t bytes =
        app.arena2dBytes > 0 ? (size_t)app.arena2dBytes : g2::Graphics2D::arenaBytes(ARENA2D_SCRATCH_BYTES);
    void *arena = alloc(bytes, true);
    if (!arena || !g_gfx[i].init(arena, bytes)) halt("no memory for the 2D context");
  }
  g_up = true;

  app.setup(g_w, g_h);
  // (the application assigns its hooks in setup())
  if (app.hooks) g_hooks = *app.hooks;
  const Hooks &hooks = g_hooks;
  const bool canStream = hooks.beginStream && hooks.drawStream && g_turnRows == 0;
  // update() of the next frame while core 1 draws this one
  const bool pipelined = hooks.present && cores == 2 && g_turnRows == 0;

  g_mainTask = xTaskGetCurrentTaskHandle();
  // Pinned to the core app_main does not run on (it runs on core 0)
  if (cores == 2 && xTaskCreatePinnedToCore(workerTask, "draw1", WORKER_STACK_BYTES, nullptr, 5,
                                            &g_workerTask, 1) != pdPASS) {
    halt("worker task not created");
  }
  std::printf("board: %dx%d, ring of %d strips of %d rows, %d core(s); RAM free %u, largest block %u\n", g_w, g_h,
              strips, stripRows, cores, (unsigned)heap_caps_get_free_size(RAM_CAPS),
              (unsigned)heap_caps_get_largest_free_block(RAM_CAPS));

  g2::StripQueue &queue = g_device.panel().queue();
  const int64_t start = esp_timer_get_time();
  int64_t prev = start, logSince = start, updateUs = 0;
  int frames = 0;
  bool first = true;
  g_drawUs[0] = g_drawUs[1] = 0;  // (drawFrame() calls of setup())

  const auto update = [&]() {
    const int64_t t0 = esp_timer_get_time();
    if (hooks.command) pollConsole(hooks.command);
    app.update((float)(t0 - start) * 1e-6f, first ? 0.0f : (float)(t0 - prev) * 1e-6f, Input{pollTouch(t0), 0});
    first = false;
    prev = t0;
    updateUs += esp_timer_get_time() - t0;
  };

  // With present(): a first frame to draw
  if (hooks.present) {
    update();
    hooks.present();
  }
  for (;;) {
    if (!hooks.present) update();

    // The cores draw strips until the frame has none left; its last ones go
    // out while the next frame is built
    if (canStream && hooks.beginStream(queue)) {
      g_job = Job::STREAM;
    } else {
      int left = 0, top = 0, right = g_w, bottom = g_h;
      if (hooks.frameRect) {
        hooks.frameRect(left, top, right, bottom);
        left = std::max(left, 0);
        top = std::max(top, 0);
        right = std::min(right, g_w);
        bottom = std::min(bottom, g_h);
      }
      // (nothing: a frame of none, and every acquire() says DONE)
      queue.beginFrame((int16_t)left, (int16_t)top, (int16_t)(right - left), (int16_t)(bottom - top));
      g_job = g_turnRows > 0 ? Job::TURNS : Job::STRIPS;
    }
    if (g_job == Job::TURNS) {
      drawSharedStrips(cores == 2);
    } else {
      if (cores == 2) xTaskNotifyGive(g_workerTask);
      if (pipelined) update();
      drawJob(0);
      if (cores == 2) ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }
    // No draw() is running now
    if (hooks.present) {
      if (!pipelined) update();
      hooks.present();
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
    if (!app.noYield) vTaskDelay(1);
  }
}

}  // namespace board
