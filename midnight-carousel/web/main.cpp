// The application in a web page: built with Emscripten into a stand-alone
// WebAssembly module whose frame buffer viewer.js copies to a <canvas>.
// See web.mk for the build.
//
// Exports (all prefixed app_):
//   set_screen(w, h)   before init(): choose the screen size (?screen=WxH);
//                      0 when the size is not allowed (see the WEB_ macros)
//   set_clock(unixSeconds, utcOffsetMinutes)   before init(): the local time
//   init()
//   command_buffer(), command()   a line for app::hooks.command: write it as
//                      a 0-terminated string into the buffer (255 characters)
//   frame(t)           update and draw the frame at t seconds
//   get_fb(), get_width(), get_height()   RGB565_SWAPPED pixels
//   pointer_down(x, y), pointer_move(x, y), pointer_up(), pointer_hover(x, y),
//   pointer_leave()    one pointer, in screen pixels
//   buttons(mask)      the buttons held, as app::Button
//
// Macros the build may define (web.mk passes WEB_FLAGS):
//   SCREEN_W, SCREEN_H          the default screen
//   WEB_MIN_W, WEB_MIN_H, WEB_MAX_W, WEB_MAX_H   sizes set_screen() accepts
//                               (default: the default screen only)
//   WEB_MAX_PIXELS              the most pixels set_screen() accepts
//   WEB_LANDSCAPE_ONLY          1: set_screen() refuses upright screens
//   WEB_UPRIGHT_ONLY            1: set_screen() refuses screens wider than 4:5

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include <emscripten.h>

#include "app.hpp"

#ifndef WEB_MIN_W
#define WEB_MIN_W SCREEN_W
#define WEB_MIN_H SCREEN_H
#endif
#ifndef WEB_MAX_W
#define WEB_MAX_W SCREEN_W
#define WEB_MAX_H SCREEN_H
#endif
#ifndef WEB_LANDSCAPE_ONLY
#define WEB_LANDSCAPE_ONLY 0
#endif
#ifndef WEB_UPRIGHT_ONLY
#define WEB_UPRIGHT_ONLY 0
#endif

namespace g2 = shapoco::gfx2d;

namespace {

int screenW = SCREEN_W, screenH = SCREEN_H;
uint16_t *fb = nullptr;
g2::Graphics2D gfx;
app::Pointer pointer = {};
// A tap that begins and ends between two frames must still be seen down for
// one frame
bool tapPending = false, releasePending = false;
uint16_t buttonsHeld = 0;
float prevTime = 0.0f, appTime = 0.0f;
bool firstFrame = true;
bool clockSet = false;
double clockAtStart = 0.0;  // local time at time 0, as seconds since 1970
char commandLine[256];

void drawScreen() {
  const int stripRows = (app::STRIP_ROWS > 0) ? app::STRIP_ROWS : screenH;
  int left = 0, top = 0, right = screenW, bottom = screenH;
  if (app::hooks.frameRect) app::hooks.frameRect(left, top, right, bottom);
  if (left < 0) left = 0;
  if (top < 0) top = 0;
  if (right > screenW) right = screenW;
  if (bottom > screenH) bottom = screenH;
  for (int y = top; y < bottom && left < right; y += stripRows) {
    const int rows = (bottom - y < stripRows) ? bottom - y : stripRows;
    gfx.setTarget({g2::PixelFormat::RGB565_SWAPPED, (int16_t)(right - left), (int16_t)rows,
                   (uint32_t)(screenW * 2), fb + (size_t)y * screenW + left});
    gfx.resetTransform();
    gfx.translate((float)-left, (float)-y);
    app::draw(gfx, y, rows, 0);
  }
}

}  // namespace

void *platform::alloc(size_t bytes, Memory) { return std::aligned_alloc(16, (bytes + 15) & ~(size_t)15); }

bool platform::localTime(std::tm &out) {
  const std::time_t now = (std::time_t)(clockAtStart + (double)appTime);
  gmtime_r(&now, &out);  // (the offset of the time zone is in clockAtStart)
  return clockSet;
}

void platform::drawFrame() {
  if (fb) drawScreen();
}

extern "C" {

EMSCRIPTEN_KEEPALIVE uint16_t *app_get_fb() { return fb; }
EMSCRIPTEN_KEEPALIVE int app_get_width() { return screenW; }
EMSCRIPTEN_KEEPALIVE int app_get_height() { return screenH; }

EMSCRIPTEN_KEEPALIVE int app_set_screen(int w, int h) {
  if (w < WEB_MIN_W || h < WEB_MIN_H || w > WEB_MAX_W || h > WEB_MAX_H) return 0;
#ifdef WEB_MAX_PIXELS
  if ((long)w * h > (long)WEB_MAX_PIXELS) return 0;
#endif
  if (WEB_LANDSCAPE_ONLY && w < h) return 0;
  if (WEB_UPRIGHT_ONLY && h * 4 < w * 5) return 0;
  screenW = w;
  screenH = h;
  return 1;
}

EMSCRIPTEN_KEEPALIVE void app_set_clock(double unixSeconds, int utcOffsetMinutes) {
  clockAtStart = unixSeconds + 60.0 * utcOffsetMinutes;
  clockSet = true;
}

EMSCRIPTEN_KEEPALIVE void app_init() {
  fb = (uint16_t *)std::calloc((size_t)screenW * screenH, sizeof(uint16_t));
  const size_t bytes = g2::Graphics2D::arenaBytes(16384);
  gfx.init(platform::alloc(bytes, platform::Memory::FAST), bytes);
  app::setup(screenW, screenH);
}

EMSCRIPTEN_KEEPALIVE char *app_command_buffer() { return commandLine; }
EMSCRIPTEN_KEEPALIVE void app_command() {
  commandLine[sizeof(commandLine) - 1] = 0;
  if (app::hooks.command) app::hooks.command(commandLine);
}

EMSCRIPTEN_KEEPALIVE void app_frame(float t) {
  appTime = t;
  if (tapPending) {
    tapPending = false;  // the frame sees it down; the release waits for the next
  } else if (releasePending) {
    releasePending = false;
    pointer.down = false;
  }
  app::update(app::Frame{t, firstFrame ? 0.0f : t - prevTime, pointer, buttonsHeld});
  if (app::hooks.present) app::hooks.present();
  firstFrame = false;
  prevTime = t;
  drawScreen();
}

EMSCRIPTEN_KEEPALIVE void app_pointer_down(int x, int y) {
  pointer = {true, (int16_t)x, (int16_t)y, false};
  tapPending = true;
  releasePending = false;
}
EMSCRIPTEN_KEEPALIVE void app_pointer_move(int x, int y) { pointer.x = (int16_t)x, pointer.y = (int16_t)y; }
EMSCRIPTEN_KEEPALIVE void app_pointer_up() { releasePending = true; }
EMSCRIPTEN_KEEPALIVE void app_pointer_hover(int x, int y) { pointer = {false, (int16_t)x, (int16_t)y, true}; }
EMSCRIPTEN_KEEPALIVE void app_pointer_leave() { pointer.hover = false; }
EMSCRIPTEN_KEEPALIVE void app_buttons(int mask) { buttonsHeld = (uint16_t)mask; }

}  // extern "C"
