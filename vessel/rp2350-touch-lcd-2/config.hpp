#ifndef APP_CONFIG_HPP
#define APP_CONFIG_HPP

// The demo's choices for the Waveshare RP2350-Touch-LCD-2

#include <cstddef>

namespace app {
constexpr int DRAW_CORES = 2;
constexpr int STRIP_ROWS = 32;
// The demo's memory; every scene divides it anew
constexpr size_t POOL_BLOCKS[] = {250 * 1024};
}  // namespace app
namespace vessel {
constexpr int DRAW_CORES = app::DRAW_CORES;
constexpr size_t ARENA_BYTES = 190 * 1024;  // of the renderer at most
}  // namespace vessel

// Options of the board layer (board.hpp)
#define APP_CONFIG_STRIPS 2
#define APP_CONFIG_TURN_ROWS 4
#define APP_CONFIG_ARENA2D_BYTES 4096

#endif
