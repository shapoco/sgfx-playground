// The entry point on the board: connects the application (../app/) to the
// board glue (../board/). Board-only services of an application (sensors on
// the I2C bus, the IMU, a clock that something sets) start in
// startServices() below and hand their results to the application through
// functions it declares in app.hpp; the application itself stays free of the
// Pico SDK so that the preview on the PC (../host/) keeps building.

#include <ctime>

#include "app.hpp"
#include "board.hpp"

// Board options an application's config.hpp may choose with a #define (see
// board::App in board.hpp for what each does). Most applications define
// none of them.
#ifndef APP_CONFIG_STRIPS
#define APP_CONFIG_STRIPS 0  // 0: the ring of 8 strips; 2: two tall buffers that take turns
#endif
#ifndef APP_CONFIG_TURN_ROWS
#define APP_CONFIG_TURN_ROWS 0  // with 2 strips: rows a core takes at a time (0: half a strip)
#endif
#ifndef APP_CONFIG_PORTRAIT
#define APP_CONFIG_PORTRAIT 0  // 1: the screen upright, 240x320
#endif
#ifndef APP_CONFIG_TOUCH
#define APP_CONFIG_TOUCH 1  // 0: the touch controller is not read
#endif

#ifndef APP_CONFIG_ARENA2D_BYTES
#define APP_CONFIG_ARENA2D_BYTES 0  // 0: 16 KB of scratch memory per core; negative: no arena
#endif

namespace {

// app::hooks as the board takes them, copied when app::setup() has returned
board::Hooks hooks = {};

// Called once the board is up (clocks, panel, touch, stdio over USB) and the
// application is set up, on core 0 before the frame loop; board::run() never
// returns, so this is the place. There is no operating system: set up
// timers or interrupts here (add_repeating_timer_ms() etc.) and return at
// once. Core 1 draws when DRAW_CORES is 2.
void startServices() {
  // e.g. set the time zone and the clock (the board has no clock source of
  // its own: until something calls settimeofday(), platform::localTime() is
  // false):
  //   setenv("TZ", "JST-9", 1); tzset();
  //   timeval tv = {secondsSince1970Utc, 0}; settimeofday(&tv, nullptr);
}

}  // namespace

// Before setup() has returned only
void platform::drawFrame() { board::drawFrame(); }

// One kind of RAM on this board: both kinds come from the same heap
void *platform::alloc(size_t bytes, Memory kind) { return board::alloc(bytes, kind == Memory::FAST); }

// The C library's clock counts from 1970-01-01 at power-up (the SDK's
// gettimeofday() is the time since boot plus what settimeofday() set)
bool platform::localTime(std::tm &out) {
  const std::time_t now = std::time(nullptr);
  localtime_r(&now, &out);
  return out.tm_year >= 2024 - 1900;  // false until something has set the clock
}

int main() {
  board::App a = {};
  a.drawCores = app::DRAW_CORES;
  a.stripRows = app::STRIP_ROWS;
  a.setup = [](int width, int height) {
    app::setup(width, height);
    const app::Hooks &h = app::hooks;
    hooks = {h.command, h.present, h.meanwhile, h.frameRect, h.beginStream, h.drawStream};
    startServices();
  };
  a.update = [](float time, float dt, const board::Input &in) {
    const board::Pointer &p = in.pointer;
    // (a touch panel never hovers)
    app::Frame f = {time, dt, app::Pointer{p.down, p.x, p.y, false}, in.buttons, {}};
    f.imu.valid = in.imu.valid;
    for (int i = 0; i < 3; i++) f.imu.accel[i] = in.imu.accel[i], f.imu.gyro[i] = in.imu.gyro[i];
    app::update(f);
  };
  a.draw = app::draw;
  a.hooks = &hooks;
  a.strips = APP_CONFIG_STRIPS;
  a.turnRows = APP_CONFIG_TURN_ROWS;
  a.portrait = APP_CONFIG_PORTRAIT != 0;
  a.noTouch = APP_CONFIG_TOUCH == 0;
  a.arena2dBytes = APP_CONFIG_ARENA2D_BYTES;
  board::run(a);
}
