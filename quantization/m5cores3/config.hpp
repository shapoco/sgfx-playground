#ifndef APP_CONFIG_HPP
#define APP_CONFIG_HPP

// The demo's choices for the M5Stack CoreS3 (ESP32-S3)

#include <cstddef>

namespace app {
constexpr int DRAW_CORES = 2;
constexpr int STRIP_ROWS = 16;
// The demo's memory; every scene divides it anew. The large block is the
// renderer's and as large as on the CYD, so that it fits into the internal
// RAM: with 220 KB it was in PSRAM, and the scenes with the most triangles
// ran at 16 to 18 fps instead of 20 to 21.
constexpr size_t POOL_BLOCKS[] = {132 * 1024, 48 * 1024};
}  // namespace app
namespace demo {
constexpr int DRAW_CORES = app::DRAW_CORES;
constexpr size_t ARENA_BYTES = 190 * 1024;  // of the renderer at most
}  // namespace demo

// Options of the board layer (board.hpp)
#define APP_CONFIG_NO_FRAME_YIELD 1
#define DEMO_HOT __attribute__((section(".iram1.demo")))

#endif
