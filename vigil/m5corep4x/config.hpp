#ifndef BOARD_CONFIG_HPP
#define BOARD_CONFIG_HPP

// The demo's choices for this board

#include <cstddef>

namespace app {
constexpr int DRAW_CORES = 2;
constexpr int STRIP_ROWS = 40;
// The renderer's memory, and whether there are two of it: then one core
// builds the next frame while the other draws the last one
constexpr size_t ARENA_BYTES = 320 * 1024;
constexpr bool TWO_SCENES = true;
constexpr int SPANS = 160;  // per row and core
}  // namespace app

#define VIGIL_QUALITY 2

// Options of the board layer (board.hpp)
#define APP_CONFIG_NO_FRAME_YIELD 1

#endif
