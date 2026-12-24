// The entry point on the board: connects the application (../../app/) to the
// board glue (../components/board/). No network services in this demo.

#include <cstdio>
#include <ctime>

#include "app.hpp"
#include "board.hpp"

#ifndef APP_CONFIG_NO_FRAME_YIELD
#define APP_CONFIG_NO_FRAME_YIELD 0
#endif
#ifndef APP_CONFIG_CONTEXT_ARENAS_IN_PSRAM
#define APP_CONFIG_CONTEXT_ARENAS_IN_PSRAM 0
#endif

namespace {
board::Hooks hooks = {};
}  // namespace

void *platform::alloc(size_t bytes, Memory kind) {
  return board::alloc(bytes, kind == Memory::FAST);
}

void platform::drawFrame() { board::drawFrame(); }

bool platform::localTime(std::tm &out) {
  const std::time_t now = std::time(nullptr);
  localtime_r(&now, &out);
  return out.tm_year >= 2024 - 1900;
}

extern "C" void app_main(void) {
  std::printf("[boot] christmas vignette app_main reached\n");
  board::App a = {};
  a.drawCores = app::DRAW_CORES;
  a.stripRows = app::STRIP_ROWS;
  a.setup = [](int width, int height) {
    std::printf("[boot] panel up %dx%d, app setup\n", width, height);
    app::setup(width, height);
    std::printf("[boot] app setup done\n");
    const app::Hooks &h = app::hooks;
    hooks = {h.command, h.present, h.frameRows, h.beginStream, h.drawStream};
  };
  a.update = [](float time, float dt, const board::Input &in) {
    const board::Pointer &p = in.pointer;
    app::ImuSample imu = {};
    imu.valid = in.imu.valid;
    imu.type = in.imu.type;
    for (int i = 0; i < 3; i++) {
      imu.accel[i] = in.imu.accel[i];
      imu.gyro[i] = in.imu.gyro[i];
    }
    app::update(app::Frame{time, dt, app::Pointer{p.down, p.x, p.y, false},
                           in.buttons, imu});
  };
  a.draw = app::draw;
  a.hooks = &hooks;
  a.noFrameYield = APP_CONFIG_NO_FRAME_YIELD;
  a.contextArenasInPsram = APP_CONFIG_CONTEXT_ARENAS_IN_PSRAM;
  board::run(a);
}
