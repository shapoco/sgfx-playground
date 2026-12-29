#ifndef BOARD_CONFIG_HPP
#define BOARD_CONFIG_HPP

// The demo's choices for this board

#include <cstddef>

namespace app {
constexpr int DRAW_CORES = 2;
constexpr int STRIP_ROWS = 32;
// The renderer's memory, and whether there are two of it: then one core
// builds the next frame while the other draws the last one
constexpr size_t ARENA_BYTES = 150 * 1024;
constexpr bool TWO_SCENES = false;
constexpr int SPANS = 128;  // per row and core
}  // namespace app

#define VIGIL_QUALITY 1
#define VIGIL_FINE_DISTANCE 1.8f  // (its cache for the flash is small)

// Options of the board layer (board.hpp)
#define APP_CONFIG_STRIPS 2
#define APP_CONFIG_TURN_ROWS 4
#define APP_CONFIG_ARENA2D_BYTES 4096

#endif
