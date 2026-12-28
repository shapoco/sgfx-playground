#ifndef BOARD_HPP
#define BOARD_HPP

// Cheap Yellow Display (ESP32-2432S028R: ESP32 without PSRAM, 320x240 SPI
// panel in landscape, resistive touch): brings the panel and the touch
// controller up and runs the frame loop. Board glue: an application does not
// need to change this component.
//
// A frame is drawn in short strips of rows into a ring of buffers in
// internal RAM (shapoco::gfx2d::StripQueue); the strips go out to the panel
// by DMA, in the order of their rows, while the next ones are drawn. With
// two drawing cores, each strip is taken by whichever core is free.
//
// App has a few options beyond what the starter's sample uses (an upright
// screen, tall strips shared by the cores, the size of the ring): they are
// what ports of ShapoGFX's demos needed to run as fast as their own runners
// did. Zero is the starter's behavior for each.
//
// The first start shows a calibration screen (orientation, three crosses to
// tap, color order) before app.setup() is called, and keeps the result in
// NVS; a start with a finger on the screen calibrates again.

#include <cstddef>
#include <cstdint>

#include "shapoco/gfx2d/graphics2d.hpp"
#include "shapoco/gfx2d/strip_queue.hpp"

namespace board {

// The screen in landscape, as it is unless App::portrait turns it upright
// (240 x 320 then)
constexpr int SCREEN_W = 320;
constexpr int SCREEN_H = 240;

struct Pointer {
  bool down;     // touched now
  int16_t x, y;  // screen pixels, valid while down
};

// What is held down now
struct Input {
  Pointer pointer;   // one point (the panel is resistive)
  uint16_t buttons;  // bits as app::Button; this board has none (always 0)
};

// The optional entry points of an application: app::Hooks of app.hpp, which
// this component does not include. What is nullptr is not used.
struct Hooks {
  // A line typed on the serial console (UART0, where the log goes), without
  // its end, 255 characters at most. Called on core 0 before update(). The
  // console is polled once per frame, without a driver or an interrupt: what
  // arrives during one frame must fit the 128 bytes of the UART's FIFO
  // (11 ms of text at 115200 baud, so type or send a line at a time).
  void (*command)(const char *line);
  // With this set, update() builds the next frame while core 1 already
  // draws the current one (two drawing cores, turnRows 0), core 0 joins the
  // drawing after it, and present() is called once nothing is being drawn.
  // Otherwise: update(), present(), then the frame is drawn.
  void (*present)();
  // The rectangle to draw and send this frame, columns [left, right) of
  // rows [top, bottom): the whole screen on entry. The strips are then that
  // narrow, and their transform translates by (-left, -y).
  void (*frameRect)(int &left, int &top, int &right, int &bottom);
  // Stream rendering: beginStream() is called after update() in place of
  // the queue's beginFrame() (Graphics3D::beginStream() calls that itself);
  // when it returns true, drawStream() runs once on every drawing core
  // instead of the draw() calls of the frame. Not used with turnRows.
  bool (*beginStream)(shapoco::gfx2d::StripQueue &queue);
  void (*drawStream)(shapoco::gfx2d::Graphics2D &g, int core);
};

struct App {
  int drawCores;  // 1 or 2
  int stripRows;  // rows per strip, e.g. 8
  // Once, after the board is up (the panel is black until the first frame)
  void (*setup)(int width, int height);
  // Once per frame, on core 0, while nothing is being drawn (but see
  // Hooks::present)
  void (*update)(float time, float dt, const Input &input);
  // Rows [y, y + rows) of the screen into g, whose transform maps screen
  // coordinates to the strip. With two drawing cores it runs on both at the
  // same time, with core 0 and 1.
  void (*draw)(shapoco::gfx2d::Graphics2D &g, int y, int rows, int core);
  // Read once, after setup() has returned (an application assigns its hooks
  // in setup()); nullptr: none
  const Hooks *hooks;

  // --- Options; 0 / false is what the starter does ---
  // The screen upright, 240 x 320 (the touch follows)
  bool portrait;
  // Strips of the ring; 0: as many as hold 64 rows, drawCores + 1 at least.
  // 2 to 32. With turnRows, 2 are enough for two cores.
  int ringStrips;
  // Not 0: every strip is drawn by all drawing cores together, which take
  // turns at this many rows of it (draw() is then called for `turnRows`
  // rows), and goes out when all its rows are drawn. For tall strips: two
  // of them are all the ring needs, and a transfer carries many rows. With
  // 0 a strip belongs to the core that took it.
  int turnRows;
  // Bytes of each core's 2D arena (state stack and scratch memory); 0: the
  // state stack plus 16 KB of scratch; negative: no arena (no pushState(),
  // no shapes that need scratch memory)
  int arena2dBytes;
  // Do not sleep for a tick of FreeRTOS after every frame (up to 1 ms). The
  // sleep lets tasks of priority 0 and 1 run on core 0 (the idle task, an
  // application's services); without it they run only while core 0 waits
  // for the panel.
  bool noYield;
};

// Memory for the lifetime of the program, 16-byte aligned; nullptr when it
// does not fit. This board has one kind of RAM, the internal one, and no
// PSRAM: `internal` makes no difference. The free RAM is in a few pieces, so
// a block larger than the largest piece does not fit even when the sum
// would do (board::run() prints both before the first frame).
void *alloc(size_t bytes, bool internal);

// Draws and sends one frame now by calls of App::draw() on the calling
// core, and returns when it has left for the panel. For a progress display
// from inside App::setup(); not for use once setup() has returned.
void drawFrame();

// Never returns
[[noreturn]] void run(const App &app);

}  // namespace board

#endif
