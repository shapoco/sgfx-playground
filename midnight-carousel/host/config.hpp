#ifndef APP_CONFIG_HPP
#define APP_CONFIG_HPP

// Midnight Carousel on the PC (preview) and in the browser: strips and render
// contexts as on the CoreP4X (../m5corep4x/config.hpp), so that what depends
// on them (the blur across the edges of the strips) looks as it does there

#include <cstddef>

namespace app {

constexpr int DRAW_CORES = 2;
constexpr int STRIP_ROWS = 24;
// Each of the two renderer arenas
constexpr size_t ARENA_BYTES = 640 * 1024;

}  // namespace app

#endif
