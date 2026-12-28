#ifndef APP_CONFIG_HPP
#define APP_CONFIG_HPP

// The demo on the PC (preview)

#include <cstddef>

namespace app {
constexpr int DRAW_CORES = 1;
constexpr int STRIP_ROWS = 0;  // the whole screen at once (-s of the preview overrides)
#ifdef PREVIEW_SMALL           // the memory of the CYD (./preview.sh small)
constexpr size_t POOL_BLOCKS[] = {132 * 1024, 52 * 1024};
#else
constexpr size_t POOL_BLOCKS[] = {512 * 1024};
#endif
}  // namespace app
namespace vessel {
constexpr int DRAW_CORES = app::DRAW_CORES;
constexpr size_t ARENA_BYTES = 384 * 1024;
}  // namespace vessel

#endif
