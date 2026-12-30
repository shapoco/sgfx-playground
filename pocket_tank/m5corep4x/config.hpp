#ifndef APP_CONFIG_HPP
#define APP_CONFIG_HPP

// Pocket Tank on the M5Stack CoreP4X (ESP32-P4, 480x480)

#include <cstddef>

namespace app {
constexpr int DRAW_CORES = 2;
constexpr int STRIP_ROWS = 40;
}  // namespace app

namespace tuning {
// The tank: the screen, and the board behind it
constexpr float WIDTH_MM = 43.5f, HEIGHT_MM = 43.5f, DEPTH_MM = 23.5f;
constexpr int TILES_X = 8, TILES_Y = 8, TILES_Z = 4;
constexpr float FILL = 0.5f;
constexpr float EYE_MM = 250.0f;  // from the eye to the screen
// The water. Cells are cubes of WIDTH_MM / CELLS_X (up to 5% less high or deep)
constexpr int CELLS_X = 16, CELLS_Y = 16, CELLS_Z = 9;
constexpr float STEPS_PER_SECOND = 60, SLOWEST_STEP = 45;
constexpr int MAX_STEPS = 2, PRESSURE_ROUNDS = 8;
constexpr int MAX_VERTICES = 1400, MAX_TRIANGLES = 2600;
// The renderer, twice: one frame is built while the other is drawn
constexpr int SCENES = 2;
constexpr size_t ARENA_BYTES = 320 * 1024;
constexpr bool ARENA_FAST = false;
// Edges of the squares are placed to two pixels: finer than one can see on
// a large screen, and faster
constexpr bool BY_TWOS = true;
constexpr int SPANS = 200;
}  // namespace tuning

// Options of the board layer (board.hpp)
#define APP_CONFIG_NO_FRAME_YIELD 1

#endif
