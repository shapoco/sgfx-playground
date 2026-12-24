#ifndef APP_CONFIG_HPP
#define APP_CONFIG_HPP

// The application's choices on the PC (preview) and in the browser: the same
// as on the CoreP4X (../m5corep4x/config.hpp), so that the picture matches.
// Checked on the real board; the values below are tuned for it.

// The 2D contexts' scratch arenas (some 17 KB per drawing core) go to
// PSRAM, keeping the internal RAM for the strip buffers.
#define APP_CONFIG_CONTEXT_ARENAS_IN_PSRAM 1

namespace app {

// Cores that draw: 1 or 2. With 2, draw() is called on both cores at the
// same time (for different strips, `core` 0 and 1), so it must only read
// what update() prepared.
constexpr int DRAW_CORES = 2;

// Rows per strip (two strip buffers per drawing core, 480 * STRIP_ROWS
// * 2 bytes each, internal RAM first with a PSRAM fallback). 40 rows
// (38,400 bytes a buffer, 153.6 KB for four): taller strips halve the
// per-strip render() passes over the triangle records (performance
// tuning page). Measured on the board: 229 KB of internal RAM free
// after setup with 20-row strips and no network stack, so 40 rows
// plus the IRAM-placed renderer code (main/linker.lf) still fit.
constexpr int STRIP_ROWS = 40;

}  // namespace app

#endif
