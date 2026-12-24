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

struct Frame {
  float time;        // seconds since the start
  float dt;          // seconds since the previous update() (0 at the first)
  Pointer pointer;   // the touch panel, if the board has one
  uint16_t buttons;  // held now: a combination of Button
};

// Once at start-up, for a screen of width x height pixels
void setup(int width, int height);

// Once per frame, before the strips of the frame are drawn
void update(const Frame &frame);

// Draw the screen rows [y, y + rows) into g. The context comes with its
// transform set so that the drawing calls take screen coordinates, with an
// arena for pushState(), and with its state otherwise as draw() left it
// last time on this core.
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

  // The rows that can differ from the previous frame, [top, bottom), which
  // come in as the whole screen. A board that can send part of a frame
  // draws and sends only those; others ignore it.
  void (*frameRows)(int &top, int &bottom);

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


// --- Weather station data (filled by main/ on the board, by host/ in the
// preview). Plain data only, so app/ stays free of ESP-IDF headers.
struct HourlyForecast {
  int hour = 0;        // 0..23, JST
  float temp = 0.0f;   // deg C
  int code = 0;        // WMO weather code (Open-Meteo)
  int precipProb = -1; // %, -1: unknown
};
struct DailyForecast {
  int month = 1, day = 1, weekday = 0;  // weekday: 0 = Sunday
  int code = 0;
  float hi = 0.0f, lo = 0.0f;
  int precipProb = -1;
};
struct Weather {
  bool valid = false;
  float temp = 0.0f, feels = 0.0f, humidity = 0.0f;
  float windMs = 0.0f, windDir = 0.0f;  // m/s, degrees (from)
  float precipMm = 0.0f;
  int code = 0;
  bool isDay = true;
  int cloudCover = -1;  // %, -1: unknown (derived from code)
  float sunriseHour = 6.2f, sunsetHour = 17.8f;  // JST, fractional
  char updated[24] = "";  // "12/19 15:40" (JST), empty when unknown
  HourlyForecast hourly[6];
  int hourlyCount = 0;
  DailyForecast daily[5];
  int dailyCount = 0;
};
struct NetStatus {
  int state = 0;  // 0 offline, 1 Ethernet, 2 Wi-Fi, 3 setup AP, 4 connecting
  char detail[72] = "";  // IP address, AP name, ... (UTF-8, shown as is)
};
void setWeather(const Weather &w);
void setNetStatus(const NetStatus &n);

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
