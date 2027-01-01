// The entry point on the board: connects the application (../app/) to the
// board glue (../components/board/). Board-only services of an application
// (network, HTTP, SNTP, sensors, storage) start in startServices() below, in
// tasks of their own, and hand their results to the application through
// functions it declares in app.hpp; the application itself stays free of
// ESP-IDF so that the preview on the PC (../host/) keeps building.

#include <ctime>

#include "app.hpp"
#include "board.hpp"

// Options of the board layer that an application's config.hpp may choose by
// defining these macros (see board::App in board.hpp for each); a config.hpp
// with DRAW_CORES and STRIP_ROWS alone gets the defaults.
#ifndef APP_CONFIG_PORTRAIT
#define APP_CONFIG_PORTRAIT 0  // 1: the screen upright, 240 x 320
#endif
#ifndef APP_CONFIG_STRIPS
#define APP_CONFIG_STRIPS 0  // strips of the ring; 0: 64 rows' worth
#endif
#ifndef APP_CONFIG_TURN_ROWS
#define APP_CONFIG_TURN_ROWS 0  // rows per turn of the cores at a shared strip; 0: a strip per core
#endif
#ifndef APP_CONFIG_ARENA2D_BYTES
#define APP_CONFIG_ARENA2D_BYTES 0  // of each core's 2D context; 0: default, -1: none
#endif
#ifndef APP_CONFIG_NO_FRAME_YIELD
#define APP_CONFIG_NO_FRAME_YIELD 0  // 1: no sleep of a tick after each frame
#endif

namespace {

// app::hooks as the board takes them: filled when app::setup() has returned
board::Hooks boardHooks = {};

// Called once the board is up (panel and touch run, NVS is initialized, a
// calibration that was due is done) and the application is set up; board::run() never returns, so this is the
// place. Create the tasks of the services here and return at once.
void startServices() {
  // e.g. set the time zone, bring the network up, start SNTP, start a task
  // that fetches data and calls a function of app.hpp with it:
  //   setenv("TZ", "JST-9", 1); tzset();
}

}  // namespace

void *platform::alloc(size_t bytes, Memory kind) { return board::alloc(bytes, kind == Memory::FAST); }

void platform::drawFrame() { board::drawFrame(); }

bool platform::localTime(std::tm &out) {
  const std::time_t now = std::time(nullptr);
  localtime_r(&now, &out);
  return out.tm_year >= 2024 - 1900;  // false until something has set the clock
}

extern "C" void app_main(void) {
  board::App a = {};
  a.drawCores = app::DRAW_CORES;
  a.stripRows = app::STRIP_ROWS;
  a.setup = [](int width, int height) {
    app::setup(width, height);
    const app::Hooks &h = app::hooks;
    boardHooks = {h.command, h.present, h.frameRect, h.beginStream, h.drawStream};
    startServices();
  };
  a.update = [](float time, float dt, const board::Input &in) {
    const board::Pointer &p = in.pointer;
    app::update(app::Frame{time, dt, app::Pointer{p.down, p.x, p.y, false}, in.buttons});
  };
  a.draw = app::draw;
  a.hooks = &boardHooks;
  a.portrait = APP_CONFIG_PORTRAIT;
  a.ringStrips = APP_CONFIG_STRIPS;
  a.turnRows = APP_CONFIG_TURN_ROWS;
  a.arena2dBytes = APP_CONFIG_ARENA2D_BYTES;
  a.noYield = APP_CONFIG_NO_FRAME_YIELD;
  board::run(a);
}
