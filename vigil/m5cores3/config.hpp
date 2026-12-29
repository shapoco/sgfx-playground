#ifndef BOARD_CONFIG_HPP
#define BOARD_CONFIG_HPP

// The demo's choices for this board

#include <cstddef>

namespace app {
constexpr int DRAW_CORES = 2;
constexpr int STRIP_ROWS = 16;
// The renderer's memory, and whether there are two of it: then one core
// builds the next frame while the other draws the last one
constexpr size_t ARENA_BYTES = 96 * 1024;
constexpr bool TWO_SCENES = true;
constexpr int SPANS = 96;  // per row and core
}  // namespace app

#define VIGIL_QUALITY 1

// Options of the board layer (board.hpp)
// The arenas in internal RAM, taken before the strip buffers
#define APP_CONFIG_RESERVED_BYTES (96 * 1024)
#define APP_CONFIG_RESERVED_BLOCKS 2
#define APP_CONFIG_CONTEXT_ARENAS_IN_PSRAM 1
#define APP_CONFIG_NO_FRAME_YIELD 1

#endif
