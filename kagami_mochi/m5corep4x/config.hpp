#ifndef APP_CONFIG_HPP
#define APP_CONFIG_HPP

// Kagami Mochi on the M5Stack CoreP4X (ESP32-P4, 480x480)

#include <cstddef>

namespace app {
constexpr int DRAW_CORES = 2;
constexpr int STRIP_ROWS = 40;
}  // namespace app

namespace tuning {
// The renderer, twice: one frame is built while the other is drawn
constexpr size_t ARENA_BYTES = 384 * 1024;
constexpr int SPANS = 200;
}  // namespace tuning

// Options of the board layer (board.hpp)
#define APP_CONFIG_NO_FRAME_YIELD 1

#endif
