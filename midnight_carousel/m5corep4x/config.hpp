#ifndef APP_CONFIG_HPP
#define APP_CONFIG_HPP

// Midnight Carousel on the M5Stack CoreP4X, on the whole 480x480 panel

#include <cstddef>

// Options of the board layer (components/board/board.hpp): the frame loop does
// not sleep to the next tick after each frame
#define APP_CONFIG_NO_FRAME_YIELD 1

namespace app {

// Both cores draw; core 0 first builds the next frame while core 1 draws
constexpr int DRAW_CORES = 2;
// Rows per strip: 20 strips per frame
constexpr int STRIP_ROWS = 24;
// Each of the two renderer arenas (PSRAM, through the 256 KB L2 cache)
constexpr size_t ARENA_BYTES = 640 * 1024;

}  // namespace app

#endif
