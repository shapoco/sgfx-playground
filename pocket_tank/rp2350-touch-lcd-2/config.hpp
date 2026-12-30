#ifndef APP_CONFIG_HPP
#define APP_CONFIG_HPP

// Pocket Tank on the Waveshare RP2350-Touch-LCD-2 (320x240)

#include <cstddef>

namespace app {
constexpr int DRAW_CORES = 2;
constexpr int STRIP_ROWS = 16;
}  // namespace app

namespace tuning {
// The tank: the screen (2 inches), and a depth for a board without a case
constexpr float WIDTH_MM = 40.8f, HEIGHT_MM = 30.6f, DEPTH_MM = 15.0f;
constexpr int TILES_X = 8, TILES_Y = 6, TILES_Z = 3;
constexpr float FILL = 0.5f;
constexpr float EYE_MM = 250.0f;  // from the eye to the screen
// The water. Cells are cubes of WIDTH_MM / CELLS_X (up to 5% less high or deep)
constexpr int CELLS_X = 16, CELLS_Y = 12, CELLS_Z = 6;
constexpr float STEPS_PER_SECOND = 60, SLOWEST_STEP = 45;
constexpr int MAX_STEPS = 2, PRESSURE_ROUNDS = 8;
constexpr int MAX_VERTICES = 480, MAX_TRIANGLES = 900;
// The renderer, once: there is no room for two. The water moves on core 0
// while core 1 draws
constexpr int SCENES = 1;
constexpr size_t ARENA_BYTES = 100 * 1024;
constexpr bool ARENA_FAST = true;
// Edges of the squares are placed to one pixel, not to two
constexpr bool BY_TWOS = false;
constexpr int SPANS = 96;
}  // namespace tuning

// Options of the board layer (board.hpp)
#define APP_CONFIG_STRIPS 4
#define APP_CONFIG_ARENA2D_BYTES 4096

#endif
