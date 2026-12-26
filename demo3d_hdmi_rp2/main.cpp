// ShapoGFX の demo3d を RP2350 で動かし、DVI-D で出力する。
// 両コアで描き、走査は DMA が進める (dvi_out.hpp)。
//
// GPIO20: 起動時に High (開放) なら 640x480@60Hz、Low なら 1280x720@60Hz
// GPIO28 と GND の間のスイッチ: 次のシーンへ (押さなくても 20 秒ごとに次へ進む)

#include <cstdio>
#include <cstdlib>

#include "clocks.hpp"
#include "demo3d.hpp"
#include "dvi_out.hpp"
#include "hardware/gpio.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"

namespace {

namespace g2 = shapoco::gfx2d;

constexpr uint PIN_RESOLUTION = 20;
constexpr uint PIN_BUTTON = 28;
constexpr uint32_t DEBOUNCE_US = 30000;
constexpr uint32_t LOG_INTERVAL_US = 5000000;

demo3d::Demo g_demo;
g2::Graphics2D g_gfx[2];  // コアごと
uint32_t g_drawUs[2], g_waitUs[2];
uint32_t g_core1Stack[8192 / 4];

volatile bool g_pressed = false;

// 押した瞬間を割り込みで拾う (フレームごとに見ると、短い押下を逃す)。
// 直前の変化から間がないものはチャタリングとみなす
void onButton(uint, uint32_t events) {
  static uint32_t lastEdge = 0;
  const uint32_t now = time_us_32();
  if ((events & GPIO_IRQ_EDGE_FALL) && now - lastEdge >= DEBOUNCE_US) g_pressed = true;
  lastEdge = now;
}

// フレームのストリップを、なくなるまで取って描く。両コアで同時に呼ぶ
void __not_in_flash_func(drawStrips)(int core) {
  g2::StripQueue &queue = dvi::queue();
  g2::Graphics2D &g = g_gfx[core];
  const uint32_t start = time_us_32();
  g2::Strip strip;
  for (;;) {
    const g2::StripStatus status = queue.acquire(strip);
    if (status == g2::StripStatus::DONE) break;
    if (status == g2::StripStatus::BUSY) {
      const uint32_t t = time_us_32();
      queue.waitFree();
      g_waitUs[core] += time_us_32() - t;
      continue;
    }
    g.setTarget(strip.target);
    g_demo.draw(g, strip.y, core);
    queue.commit(strip);
  }
  g_drawUs[core] += time_us_32() - start;
}

void core1Main() {
  for (;;) {
    multicore_fifo_pop_blocking();
    drawStrips(1);
    multicore_fifo_push_blocking(0);
  }
}

void initInput(uint pin) {
  gpio_init(pin);
  gpio_pull_up(pin);
  sleep_us(100);  // プルアップで上がるまで
}

[[noreturn]] void halt(const char *message) {
  for (;;) {
    std::printf("demo3d: %s\n", message);
    sleep_ms(1000);
  }
}

}  // namespace

int main() {
  initInput(PIN_RESOLUTION);
  const bool hd = !gpio_get(PIN_RESOLUTION);
  initClocks(hd);
  stdio_init_all();
  if (!dvi::init(hd)) halt("DVI output failed to start");

  void *arena = std::malloc(demo3d::Demo::ARENA_BYTES);
  if (!arena || !g_demo.init(dvi::WIDTH, dvi::HEIGHT, arena, demo3d::Demo::ARENA_BYTES, 2)) {
    halt("no memory for the renderer");
  }

  initInput(PIN_BUTTON);
  gpio_set_irq_enabled_with_callback(PIN_BUTTON, GPIO_IRQ_EDGE_FALL | GPIO_IRQ_EDGE_RISE, true, onButton);

  multicore_reset_core1();  // (デバッガが core0 だけをリセットしたとき、core1 は前のまま動いている)
  multicore_launch_core1_with_stack(core1Main, g_core1Stack, sizeof(g_core1Stack));

  uint64_t logSince = time_us_64();
  uint32_t updateUs = 0, frames = 0;
  for (;;) {
    const uint64_t now = time_us_64();
    if (g_pressed) {
      g_pressed = false;
      g_demo.pointerDown(0, 0);
    }
    g_demo.update((float)now * 1e-6f);
    updateUs += (uint32_t)(time_us_64() - now);

    dvi::queue().beginFrame(0, 0, dvi::WIDTH, dvi::HEIGHT);
    multicore_fifo_push_blocking(0);
    drawStrips(0);
    multicore_fifo_pop_blocking();
    frames++;

    const uint32_t elapsed = (uint32_t)(time_us_64() - logSince);
    if (elapsed >= LOG_INTERVAL_US) {
      const uint32_t fps10 = (uint32_t)(frames * 10000000ull / elapsed);
      const auto &s = g_demo.stats();
      std::printf("%s: %lu.%lu fps, us/frame: update %lu, draw %lu / %lu, of which waiting %lu / %lu; "
                  "arena %u / %u, dropped %d + %d\n",
                  g_demo.sceneName(), fps10 / 10, fps10 % 10, updateUs / frames, g_drawUs[0] / frames,
                  g_drawUs[1] / frames, g_waitUs[0] / frames, g_waitUs[1] / frames, (unsigned)s.arenaUsed,
                  (unsigned)s.arenaSize, s.triDropped, s.spanDropped);
      logSince += elapsed;
      updateUs = frames = 0;
      g_drawUs[0] = g_drawUs[1] = g_waitUs[0] = g_waitUs[1] = 0;
    }
  }
}
