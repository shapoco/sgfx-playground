#ifndef APP_CONFIG_HPP
#define APP_CONFIG_HPP

// The application's choices on the PC (preview) and in the browser: the same
// as on the CoreP4X (../m5corep4x/config.hpp), so that the picture matches.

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
