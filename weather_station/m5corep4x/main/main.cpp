// The entry point on the board: connects the application (../../app/) to the
// board glue (../components/board/). Board-only services of an application
// (network, HTTP, SNTP, sensors, storage) start in startServices() below, in
// tasks of their own, and hand their results to the application through
// functions it declares in app.hpp; the application itself stays free of
// ESP-IDF so that the preview on the PC (../../host/) keeps building.

#include <cstdio>
#include <ctime>

#include "app.hpp"
#include "board.hpp"
#include "network.hpp"

// Options of the board layer (see board::App in board.hpp). An application
// that wants one defines the macro as 1 in its config.hpp.
#ifndef APP_CONFIG_NO_FRAME_YIELD
#define APP_CONFIG_NO_FRAME_YIELD 0
#endif
#ifndef APP_CONFIG_CONTEXT_ARENAS_IN_PSRAM
#define APP_CONFIG_CONTEXT_ARENAS_IN_PSRAM 0
#endif

namespace {

// app::hooks as the board takes them, copied once app::setup() has run
board::Hooks hooks = {};

// Called once the board is up (M5.begin() has run, the power rails are on)
// and the application is set up; board::run() never returns, so this is the
// place. Create the tasks of the services here and return at once.
void startServices() {
  // Ethernet + optional C6 Wi-Fi, provisioning portal, SNTP (JST) and
  // the Open-Meteo fetch; see network.cpp.
  network::start();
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
  std::printf("[boot] fukuoka-weather v2 app_main reached\n");
  board::App a = {};
  a.drawCores = app::DRAW_CORES;
  a.stripRows = app::STRIP_ROWS;
  a.setup = [](int width, int height) {
    std::printf("[boot] panel up %dx%d, app setup\n", width, height);
    app::setup(width, height);
    std::printf("[boot] app setup done, starting services\n");
    const app::Hooks &h = app::hooks;
    hooks = {h.command, h.present, h.frameRows, h.beginStream, h.drawStream};
    // Serial lines for the network first ("wifi ...", "net"), the rest
    // go to the application.
    hooks.command = [](const char *line) {
      if (!network::handleCommand(line) && app::hooks.command)
        app::hooks.command(line);
    };
    startServices();
  };
  a.update = [](float time, float dt, const board::Input &in) {
    const board::Pointer &p = in.pointer;
    app::update(app::Frame{time, dt, app::Pointer{p.down, p.x, p.y, false}, in.buttons});
  };
  a.draw = app::draw;
  a.hooks = &hooks;
  a.noFrameYield = APP_CONFIG_NO_FRAME_YIELD;
  a.contextArenasInPsram = APP_CONFIG_CONTEXT_ARENAS_IN_PSRAM;
  board::run(a);
}
