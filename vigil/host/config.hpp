#ifndef APP_CONFIG_HPP
#define APP_CONFIG_HPP

// The preview on the PC: BOARD (preview.sh) picks the board whose screen, memory and detail it has

#include <cstddef>

#if PREVIEW_BOARD == 2  // m5corep4x
#include "../m5corep4x/config.hpp"
#elif PREVIEW_BOARD == 1  // m5cores3
#include "../m5cores3/config.hpp"
#elif PREVIEW_BOARD == 3  // rp2350-touch-lcd-2
#include "../rp2350-touch-lcd-2/config.hpp"
#else
#include "../cyd/config.hpp"
#endif

#endif
