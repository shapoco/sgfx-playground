#ifndef APP_HPP
#define APP_HPP

// The application: everything that is drawn. This directory (app/) uses
// ShapoGFX and the C++ standard library only, so the same code runs on the
// board (main/, components/board/) and in the preview on the PC (host/).
//
// The frame is drawn in strips: a few rows at a time, each sent to the
// panel while the next one is drawn. draw() is therefore called several
// times per frame, each time for other rows; it draws the whole picture
// in screen coordinates and the clipping keeps what belongs to the strip.

#include <cstddef>
#include <cstdint>
#include <ctime>

#include "shapoco/gfx2d/graphics2d.hpp"
#include "shapoco/gfx2d/strip_queue.hpp"

#include "config.hpp"  // DRAW_CORES, STRIP_ROWS

namespace app {

struct Pointer {
  bool down;     // touched now
  int16_t x, y;  // in screen pixels, valid while down or hover
  bool hover;    // a mouse over the screen with no button down
};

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

// One IMU sample in M5Unified's converted axes: +X towards the right
// edge of the screen, +Y towards the top edge, +Z out of the screen
// (right-handed). accel is in g (a still board reads the direction of
// up), gyro in degrees per second. type is m5::imu_t on the board
// (6 = BMI270, 7 = LSM6DS3TR-C), -1 in the preview.
struct ImuSample {
  bool valid;
  int type;
  float accel[3];
  float gyro[3];
};

struct Frame {
  float time;        // seconds since the start
  float dt;          // seconds since the previous update() (0 at the first)
  Pointer pointer;   // the touch panel, if the board has one
  uint16_t buttons;  // held now: a combination of Button
  ImuSample imu;     // the latest IMU sample (valid = false: none)
};

void setup(int width, int height);
void update(const Frame &frame);
void draw(shapoco::gfx2d::Graphics2D &g, int y, int rows, int core);

// Optional entry points, assigned in setup(); nullptr: not used. Only
// `command` is used by this demo (serial / preview -x lines).
struct Hooks {
  void (*command)(const char *line);
  void (*present)();
  void (*frameRows)(int &top, int &bottom);
  bool (*beginStream)(shapoco::gfx2d::StripQueue &queue);
  void (*drawStream)(shapoco::gfx2d::Graphics2D &g, int core);
};
inline Hooks hooks = {};

}  // namespace app

namespace platform {

enum class Memory {
  FAST,   // the fastest RAM: renderer arenas, anything read every frame
  LARGE,  // where there is the most room (PSRAM): tables, meshes
};

// Memory for the lifetime of the program, 16-byte aligned; nullptr if it
// does not fit. Call from app::setup(), not per frame.
void *alloc(size_t bytes, Memory kind);

// The local date and time; false while the clock has not been set.
bool localTime(std::tm &out);

// Draws and shows a frame now, by calls of app::draw(). For use inside
// app::setup() only.
void drawFrame();

}  // namespace platform

#endif
