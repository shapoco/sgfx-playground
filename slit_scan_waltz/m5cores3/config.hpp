#ifndef BOARD_CONFIG_HPP
#define BOARD_CONFIG_HPP

// The demo's choices for this board

#include <cstddef>

namespace app {
constexpr int DRAW_CORES = 2;
constexpr int STRIP_ROWS = 16;
// Per core: the triangles of one band of rows, the vertices of a band, and its
// indices for each of the two figures (the log tells how much is used)
constexpr size_t ARENA3D_BYTES = 64 * 1024;
constexpr int SPAN_CAPACITY = 80;
constexpr int VERTICES_MAX = 560;
constexpr int INDICES_MAX = 1200;
constexpr int BAND_ROWS = 8;  // rows per scene
constexpr int TEX_LOG = 6;     // the wood's texture has 2^this rows and columns
constexpr int LIGHT_LOG = 7;   // and 2^this steps of light
constexpr bool FINE_SHAPES = false;
}  // namespace app

// Options of the board layer (board.hpp)
#define APP_CONFIG_CONTEXT_ARENAS_IN_PSRAM 1
#define APP_CONFIG_NO_FRAME_YIELD 1

#endif
