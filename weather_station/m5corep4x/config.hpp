#ifndef APP_CONFIG_HPP
#define APP_CONFIG_HPP

// The application's choices for the M5Stack CoreP4X (the board build).

// The scratch memory of the 2D contexts (some 18 KB per drawing core) goes to
// PSRAM: the network needs the internal RAM
#define APP_CONFIG_CONTEXT_ARENAS_IN_PSRAM 1

namespace app {

// Cores that draw: 1 or 2. With 2, draw() is called on both cores at the
// same time (for different strips, `core` 0 and 1), so it must only read
// what update() prepared.
constexpr int DRAW_CORES = 2;

// Rows per strip (the board allocates the strip buffers in internal RAM:
// 480 * STRIP_ROWS * 2 bytes each, two per drawing core)
constexpr int STRIP_ROWS = 40;

}  // namespace app

#endif
