#ifndef APP_HPP
#define APP_HPP

// The application: everything that is drawn. This directory (app/) uses
// ShapoGFX and the C++ standard library only, so the same code runs on the
// board (main/, components/board/) and in the preview on the PC (host/).
//
// The frame is drawn in strips: a few rows at a time, each sent to the panel
// while the next one is drawn. draw() is therefore called several times per
// frame, each time for other rows; it draws the whole picture in screen
// coordinates and the clipping keeps what belongs to the strip.

#include <cstddef>
#include <cstdint>
#include <ctime>

#include "shapoco/gfx2d/graphics2d.hpp"
#include "shapoco/gfx2d/strip_queue.hpp"

#include "config.hpp"  // DRAW_CORES, STRIP_ROWS: the choices that depend on the board

namespace app {

struct Pointer {
  bool down;     // touched now
  int16_t x, y;  // in screen pixels, valid while down or hover
  bool hover;    // a mouse over the screen with no button down (the web
                 // build only; a touch panel never hovers)
};

// Bits of Frame::buttons. A board reports the ones it has (see its
// AGENTS.md); the others stay 0.
enum Button : uint16_t {
  BUTTON_UP = 1 << 0,
  BUTTON_DOWN = 1 << 1,
  BUTTON_LEFT = 1 << 2,
  BUTTON_RIGHT = 1 << 3,
  BUTTON_A = 1 << 4,
  BUTTON_B = 1 << 5,
  BUTTON_X = 1 << 6,
  BUTTON_Y = 1 << 7,
};

// What the motion sensor says, along the axes of the screen: x right, y up,
// z out of the glass. accel in g (a board at rest reads the direction of up),
// gyro in degrees per second.
struct Imu {
  float accel[3], gyro[3];
};

struct Frame {
  float time;        // seconds since the start
  float dt;          // seconds since the previous update() (0 at the first)
  Pointer pointer;   // the touch panel, if the board has one
  uint16_t buttons;  // held now: a combination of Button
  int imuCount;      // readings of the motion sensor since the previous update()
  const Imu *imu;    // the oldest first
};

// Once at start-up, for a screen of width x height pixels
void setup(int width, int height);

// Once per frame, before the strips of the frame are drawn
void update(const Frame &frame);

// Draw the screen rows [y, y + rows) into g. The context comes with its
// transform set so that the drawing calls take screen coordinates, with an
// arena for pushState(), and with its state otherwise as draw() left it
// last time on this core. The target holds the whole width of the screen
// unless hooks.frameRect asked for less: its first column is then screen
// column -g.transform().tx (the transform is a translation by that and -y).
void draw(shapoco::gfx2d::Graphics2D &g, int y, int rows, int core);

// Optional entry points. An application that wants one assigns it in
// setup(); what stays nullptr is not used. The three functions above are all
// most applications need.
struct Hooks {
  // A line of text for the application: typed on the serial console of the
  // board, given to the preview with -x and to the web page with ?x=. For
  // test and measurement parameters (hold a camera, choose a scene). Called
  // between frames, like update().
  void (*command)(const char *line);

  // With this set, update() builds the NEXT frame and may run while draw()
  // calls of the previous frame are still running on another core; present()
  // is then called once no draw() is running, and makes what update() built
  // the frame that draw() draws. An application that keeps its scene in two
  // copies gains the time of update() on boards with two cores. Without it
  // update() never overlaps draw().
  void (*present)();

  // Work that core 0 does while core 1 already draws the frame that update()
  // built; core 0 then joins the drawing. For boards that draw after update()
  // and have no room for two copies of a scene. Not used together with
  // present().
  void (*meanwhile)();

  // The rectangle that can differ from the previous frame, columns
  // [left, right) of rows [top, bottom), which comes in as the whole screen.
  // A board that can send part of a frame draws and sends only that (some
  // send the whole width of those rows); others ignore it.
  void (*frameRect)(int &left, int &top, int &right, int &bottom);

  // Stream rendering (Graphics3D::beginStream()): instead of being asked
  // for strips by draw(), the renderer takes strips from the board's queue
  // itself. Boards whose panel is fed by a StripQueue call beginStream()
  // after update() and, when it returns true, drawStream() once on every
  // drawing core in place of the draw() calls of the frame; other platforms
  // (and a false return) use draw().
  bool (*beginStream)(shapoco::gfx2d::StripQueue &queue);
  void (*drawStream)(shapoco::gfx2d::Graphics2D &g, int core);
};
inline Hooks hooks = {};

}  // namespace app

// What the application may ask of the platform it runs on
namespace platform {

enum class Memory {
  FAST,   // the fastest RAM: renderer arenas, anything read every frame
  LARGE,  // where there is the most room (PSRAM on boards that have it,
          // slower): off-screen pictures, tables
};

// Memory for the lifetime of the program, 16-byte aligned; nullptr if it
// does not fit. Call from app::setup(), not per frame. A board without a
// second kind of memory gives the same for both.
void *alloc(size_t bytes, Memory kind);

// The local date and time; false while the clock has not been set (on the
// board: until main/ has set it, from the network or an RTC if there is
// one). Use this and
// not std::time(), so that the preview can show any moment (-c).
bool localTime(std::tm &out);

// Draws and shows a frame now, by calls of app::draw(): for a progress
// display from inside app::setup() when it takes seconds (a board shows
// nothing until setup() returns otherwise). Not for use after setup().
void drawFrame();

}  // namespace platform

#endif
