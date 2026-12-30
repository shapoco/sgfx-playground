#ifndef BOARD_HPP
#define BOARD_HPP

// Waveshare RP2350-Touch-LCD-2 (RP2350A, 240x320 ST7789T3 panel on SPI used
// in landscape as 320x240, CST816D touch): sets the clocks, brings the panel
// and the touch controller up and runs the frame loop. Board glue: an
// application does not need to change this directory.
//
// A frame is sent to the panel as a stream of short strips through a ring
// of 8 buffers (shapoco::gfx2d::StripQueue): each drawing core takes the
// next rows of the frame with a free buffer and draws them, and the DMA's
// completion interrupt sends the drawn strips in the order of their rows.
// With two drawing cores, core1 takes strips as well.
//
// Or, with App::strips = 2, two tall buffers take turns: a strip is drawn by
// both cores at the same time (each its half, or a few rows at a time, see
// App::turnRows) while the strip before goes out.

#include <cstddef>
#include <cstdint>

#include "shapoco/gfx2d/graphics2d.hpp"
#include "shapoco/gfx2d/strip_queue.hpp"

namespace board {

// The screen in landscape; App::portrait swaps the two
constexpr int SCREEN_W = 320;
constexpr int SCREEN_H = 240;

struct Pointer {
  bool down;     // touched now
  int16_t x, y;  // screen pixels, valid while down
};

// What the motion sensor says, along the axes of the screen: x right, y up,
// z out of the glass. accel in g (a board at rest reads the direction of up),
// gyro in degrees per second.
struct Imu {
  bool valid;
  float accel[3], gyro[3];
};

// What is held down now, and how the board is held
struct Input {
  Pointer pointer;
  uint16_t buttons;  // bits as app::Button; this board has none (always 0)
  Imu imu;
};

// The optional entry points of the application (app::Hooks of app.hpp, which
// has their contracts); nullptr: not used
struct Hooks {
  // A line typed on the console the log goes to (USB), without its line
  // end, between frames
  void (*command)(const char *line);
  // After update(), before the frame's strips are drawn. This board calls
  // it right after update(): update() never overlaps draw() here.
  void (*present)();
  // Runs on core 0 while core 1 already draws the frame; core 0 joins the
  // drawing when it returns. With the ring of strips and two cores; otherwise
  // it runs before the drawing.
  void (*meanwhile)();
  // The rectangle to draw and send in this frame, columns [left, right) of
  // rows [top, bottom); it comes in as the whole screen. The strips are then
  // that narrow, and their transform translates by (-left, -y). An empty
  // rectangle skips the frame's drawing.
  void (*frameRect)(int &left, int &top, int &right, int &bottom);
  // Stream rendering, with the ring of strips only (App::strips above 2):
  // when beginStream() returns true, drawStream() runs once on every
  // drawing core in place of the draw() calls of the frame (frameRect is
  // then not asked: the renderer begins the frame itself)
  bool (*beginStream)(shapoco::gfx2d::StripQueue &queue);
  void (*drawStream)(shapoco::gfx2d::Graphics2D &g, int core);
};

struct App {
  int drawCores;  // 1 or 2
  int stripRows;  // rows per strip, e.g. 8
  // Once, after the board is up (the panel is black until the first frame)
  void (*setup)(int width, int height);
  // Once per frame, on core 0, while nothing is being drawn
  void (*update)(float time, float dt, const Input &input);
  // Rows [y, y + rows) of the screen into g, whose transform maps screen
  // coordinates to the strip. With two drawing cores it runs on both at the
  // same time, with core 0 and 1.
  void (*draw)(shapoco::gfx2d::Graphics2D &g, int y, int rows, int core);
  // Read once, after setup() has returned (so setup() may fill it in);
  // nullptr: no hooks
  const Hooks *hooks;

  // Options; zero is the default of each (main.cpp fills them from the
  // APP_CONFIG_* macros an application's config.hpp may define).
  // Strip buffers. 0: the ring of 8. 3 to 32: a ring of that many. 2: two
  // buffers of stripRows rows (up to the whole screen) that take turns,
  // each strip drawn by both cores at once: core 0 the upper half and core
  // 1 the lower half, or by turnRows. For pictures that draw faster in
  // tall strips than in many short ones.
  int strips;
  // With strips = 2: the cores take this many rows of the strip at a time
  // until none are left, for pictures whose work is uneven down the screen.
  // 0: halves.
  int turnRows;
  // The screen upright, 240x320 (touch coordinates follow)
  bool portrait;
  // Leave the touch controller alone (reading it takes a fraction of a
  // millisecond of every frame); Input::pointer is then never down
  bool noTouch;
  // The arena of each drawing core's 2D context (the state stack, and
  // scratch memory for polygons, rounded rectangles and antialiased
  // shapes), in bytes. 0: the stack and 16 KB of scratch memory, as the
  // preview has, so that what is drawn there is drawn here. Negative: no
  // arena (text, rectangles and images still draw; pushState() does not).
  int arena2dBytes;
};

// Memory for the lifetime of the program, 16-byte aligned, from the heap;
// nullptr when it does not fit. The board has one kind of RAM (520 KB, no
// PSRAM), so `internal` makes no difference.
void *alloc(size_t bytes, bool internal);

// Draws and sends one whole frame now by calls of App::draw() on the calling
// core, and waits until it has left: for a progress display from inside
// App::setup(). Not for use after setup() has returned.
void drawFrame();

// Never returns
[[noreturn]] void run(const App &app);

}  // namespace board

#endif
