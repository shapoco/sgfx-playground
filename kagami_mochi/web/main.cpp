// The application in a web page: a stand-alone WebAssembly module (build.sh).
// kagami.js shows its pictures, plays its sounds and tells it how the phone, or
// the box on the screen of a PC, moves.

#include <cstdlib>
#include <cstring>

#include <emscripten.h>

#include "app.hpp"
#include "sfx.hpp"

namespace g2 = shapoco::gfx2d;
namespace sfx = kagami::sfx;

namespace {
constexpr int W = 480, H = 480, READINGS = 32;
uint16_t strips[W * H];
uint32_t picture[W * H];
g2::Graphics2D gfx;
app::Imu motion[READINGS];
char line[256];
sfx::Cue cue;
float before = 0;
}  // namespace

void *platform::alloc(size_t bytes, Memory) { return std::aligned_alloc(16, (bytes + 15) & ~(size_t)15); }
bool platform::localTime(std::tm &) { return false; }
void platform::drawFrame() {}

extern "C" {

EMSCRIPTEN_KEEPALIVE void app_init() {
  const size_t bytes = g2::Graphics2D::arenaBytes(16384);
  gfx.init(platform::alloc(bytes, platform::Memory::FAST), bytes);
  app::setup(W, H);
}

// Readings of the motion since the last frame go here (at most 32 of 6 floats: g, degrees per second)
EMSCRIPTEN_KEEPALIVE float *app_motion() { return motion[0].accel; }

// Returns the picture, 480 x 480, RGBA
EMSCRIPTEN_KEEPALIVE uint32_t *app_frame(float t, int readings) {
  app::Frame f = {};
  f.time = t, f.dt = t - before, f.imuCount = readings, f.imu = motion;
  before = t;
  app::update(f);
  app::hooks.present();
  for (int y = 0; y < H; y += app::STRIP_ROWS) {
    gfx.setTarget({g2::PixelFormat::RGB565_SWAPPED, W, app::STRIP_ROWS, W * 2, strips + y * W});
    gfx.resetTransform();
    gfx.translate(0, (float)-y);
    app::draw(gfx, y, app::STRIP_ROWS, 0);
  }
  for (int i = 0; i < W * H; i++) {
    const uint32_t c = (uint32_t)(strips[i] >> 8 | (strips[i] & 255) << 8), r = c >> 11, g = c >> 5 & 63, b = c & 31;
    picture[i] = 0xFF000000u | (b << 3 | b >> 2) << 16 | (g << 2 | g >> 4) << 8 | (r << 3 | r >> 2);
  }
  return picture;
}

EMSCRIPTEN_KEEPALIVE char *app_line() { return line; }
EMSCRIPTEN_KEEPALIVE void app_command() { app::hooks.command(line); }

EMSCRIPTEN_KEEPALIVE int app_sounds() { return sfx::COUNT; }
EMSCRIPTEN_KEEPALIVE int app_sound_length(int n) { return sfx::decode((sfx::Sound)n, nullptr, 0); }
EMSCRIPTEN_KEEPALIVE int16_t *app_sound(int n) {
  static int16_t *out = nullptr;
  std::free(out);
  const int length = app_sound_length(n);
  out = (int16_t *)std::malloc((size_t)length * 2);
  sfx::decode((sfx::Sound)n, out, length);
  return out;
}
// The next sound to be played, -1 if there is none, and how
EMSCRIPTEN_KEEPALIVE int app_cue() { return sfx::take(cue) ? cue.sound : -1; }
EMSCRIPTEN_KEEPALIVE float app_cue_volume() { return cue.volume; }
EMSCRIPTEN_KEEPALIVE float app_cue_pitch() { return cue.pitch; }

}  // extern "C"
