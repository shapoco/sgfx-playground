#ifndef APP_CONFIG_HPP
#define APP_CONFIG_HPP

// The demo's choices for the M5Stack CoreP4X (ESP32-P4, 480x480)

#include <cstddef>

namespace app {
constexpr int DRAW_CORES = 2;
constexpr int STRIP_ROWS = 40;
// The demo's memory; every scene divides it anew. No piece of internal RAM is
// large enough for all: the large block ends up in PSRAM, and what is read all
// the time (tables, light maps) in the small ones, from the internal RAM.
constexpr size_t POOL_BLOCKS[] = {700 * 1024, 30 * 1024, 30 * 1024};
}  // namespace app
namespace vessel {
constexpr int DRAW_CORES = app::DRAW_CORES;
constexpr size_t ARENA_BYTES = 400 * 1024;  // of the renderer at most
}  // namespace vessel

// Options of the board layer (board.hpp)
#define APP_CONFIG_NO_FRAME_YIELD 1

#endif
