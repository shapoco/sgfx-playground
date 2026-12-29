#ifndef BOARD_HPP
#define BOARD_HPP

// M5Stack CoreS3 (ESP32-S3, 320x240 SPI panel, touch): brings the board up
// with M5Unified and runs the frame loop. Board glue: an application does
// not need to change this component.
//
// A frame is drawn in strips of rows into buffers in internal RAM; while a
// strip is drawn, the previous one goes out to the panel by SPI DMA. With
// two drawing cores, each strip is taken by whichever core is free; the
// strips of both go out over the one bus, one after the other.

#include <cstddef>
#include <cstdint>

#include "shapoco/gfx2d/graphics2d.hpp"
#include "shapoco/gfx2d/strip_queue.hpp"

namespace board {

constexpr int SCREEN_W = 320;
constexpr int SCREEN_H = 240;

struct Pointer {
  bool down;     // touched now
  int16_t x, y;  // screen pixels, valid while down
};

// What is held down now
struct Input {
  Pointer pointer;
  uint16_t buttons;  // bits as app::Button; this board has none (always 0)
};

// The optional entry points of an application (app::Hooks of app.hpp, which
// says what each is for); nullptr: not used.
struct Hooks {
  // A line typed on the serial console (the one the log goes to), without
  // its end, at most 255 characters. Read without waiting, once per frame,
  // right before update(); never read when this is nullptr.
  void (*command)(const char *line);
  // With this set and two drawing cores, update() of the next frame runs on
  // core 0 while core 1 already draws the strips of the current one; core 0
  // joins the drawing after update(), and present() is called once every
  // strip is drawn. With one drawing core: update(), present(), then the
  // strips.
  void (*present)();
  // Asked before the strips of each frame, with the whole screen: only
  // columns [left, right) of rows [top, bottom) are drawn and sent (the
  // panel keeps the rest). The strips are then that narrow, and their
  // transform translates by (-left, -y).
  void (*frameRect)(int &left, int &top, int &right, int &bottom);
  // Ignored on this board: its panel output takes whole strips from
  // buffers of its own (panel_out.hpp), not from a StripQueue, so the
  // application is always asked through draw().
  bool (*beginStream)(shapoco::gfx2d::StripQueue &queue);
  void (*drawStream)(shapoco::gfx2d::Graphics2D &g, int core);
};

struct App {
  int drawCores;  // 1 or 2
  int stripRows;  // rows per strip, e.g. 20
  // Once, after the board is up (the panel is black until the first frame)
  void (*setup)(int width, int height);
  // Once per frame, on core 0, while nothing is being drawn (unless
  // hooks->present is set, see there)
  void (*update)(float time, float dt, const Input &input);
  // Rows [y, y + rows) of the screen into g, whose transform maps screen
  // coordinates to the strip. With two drawing cores it runs on both at the
  // same time, with core 0 and 1.
  void (*draw)(shapoco::gfx2d::Graphics2D &g, int y, int rows, int core);
  // Read once, after setup() has returned (an application assigns its hooks
  // in setup()); nullptr: none
  const Hooks *hooks;

  // Options, for applications that are tuned to the last frame per second
  // (main.cpp fills them from optional APP_CONFIG_... macros of config.hpp):

  // Do not give up the rest of a tick to the other tasks of core 0 after
  // each frame (on average half a millisecond per frame). They still run
  // while the frame loop waits for the panel or for core 1; a task of
  // priority 0 on core 0 may starve.
  bool noFrameYield;
  // The scratch memory of the 2D contexts (some 17 KB per drawing core) in
  // PSRAM, for an application that needs the internal RAM itself
  bool contextArenasInPsram;
  // Blocks of internal RAM taken before the strip buffers, while the
  // internal RAM is still in one piece: reservedBlocks blocks of
  // reservedBytes each. alloc(reservedBytes, true) hands them out. For an
  // application whose large arenas must be in internal RAM: after the strip
  // buffers, a second block of 96 KB no longer fits and goes to the PSRAM.
  size_t reservedBytes;
  int reservedBlocks;  // 0 to 4
};

// Memory for the lifetime of the program, 16-byte aligned: internal RAM
// (scarce on the ESP32-S3; the log tells how much is free when the frame
// loop starts) or PSRAM (8 MB, quad SPI: slow). Falls back to the other
// kind when it does not fit; nullptr when neither has room.
void *alloc(size_t bytes, bool internal);

// Draws a whole frame by calls of app.draw() on the calling task and waits
// until it is on the panel. For use inside app.setup() only (a progress
// display while it takes long); the frame loop is not running then.
void drawFrame();

// Never returns
[[noreturn]] void run(const App &app);

}  // namespace board

#endif
