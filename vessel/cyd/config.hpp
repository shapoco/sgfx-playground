#ifndef APP_CONFIG_HPP
#define APP_CONFIG_HPP

// The demo's choices for the Cheap Yellow Display (ESP32, no PSRAM)

#include <cstddef>

namespace app {
constexpr int DRAW_CORES = 2;
constexpr int STRIP_ROWS = 32;
// The demo's memory; every scene divides it anew
constexpr size_t POOL_BLOCKS[] = {132 * 1024, 52 * 1024};
}  // namespace app
namespace vessel {
constexpr int DRAW_CORES = app::DRAW_CORES;
constexpr size_t ARENA_BYTES = 126 * 1024;  // of the renderer at most
}  // namespace vessel

// Options of the board layer (board.hpp)
#define APP_CONFIG_STRIPS 2
#define APP_CONFIG_TURN_ROWS 4
#define APP_CONFIG_ARENA2D_BYTES 4096
#define APP_CONFIG_NO_FRAME_YIELD 1
// The shaders and the strips' effects run from internal RAM
#define VESSEL_HOT __attribute__((section(".iram1.vessel")))

#endif
