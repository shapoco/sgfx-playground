#ifndef BOARD_CONFIG_HPP
#define BOARD_CONFIG_HPP

// The demo's choices for this board

#include <cstddef>

namespace app {
constexpr int DRAW_CORES = 2;
constexpr int STRIP_ROWS = 16;
// The renderer's memory, and whether there are two of it: then one core
// builds the next frame while the other draws the last one
constexpr size_t ARENA_BYTES = 70 * 1024;  // (two of 74 KB do not fit)
constexpr bool TWO_SCENES = true;
constexpr int SPANS = 80;  // per row and core
}  // namespace app

#define VIGIL_QUALITY 0

// Options of the board layer (board.hpp)
#define APP_CONFIG_ARENA2D_BYTES 4096
#define APP_CONFIG_NO_FRAME_YIELD 1
#define VIGIL_TEXTURE_LEVEL 1

#endif
