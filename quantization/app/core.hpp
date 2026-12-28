#ifndef CORE_HPP
#define CORE_HPP

// What the scenes of the demo share: memory, the glow, what is done to the
// finished strips, and the timeline. Depends on ShapoGFX only.

#include <cstddef>
#include <cstdint>

#include "config.hpp"
#include "shapoco/gfx2d/graphics2d.hpp"
#include "shapoco/gfx2d/noise.hpp"
#include "shapoco/gfx3d/gfx3d.hpp"
#include "shapoco/gfx3d/shader.hpp"  // floorInt()

// Code that runs for every pixel: in internal RAM where the board says so
#ifndef DEMO_HOT
#define DEMO_HOT
#endif

namespace demo {

namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;
using g2::clamp01;
using g2::clampf;
using g3::vec3f;

constexpr float PI = 3.14159265f;

inline float smooth(float a, float b, float x) {
  x = clamp01((x - a) / (b - a));
  return x * x * (3 - 2 * x);
}
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline float fract(float x) { return x - (float)g3::floorInt(x); }
// Sine of `turns` full turns from a table: fast, about 1/1000 exact
float sinT(float turns);
inline float cosT(float turns) { return sinT(turns + 0.25f); }
inline float maxf(float a, float b) { return a > b ? a : b; }
inline float minf(float a, float b) { return a < b ? a : b; }
// exp(-x) like falloff without a library call
inline float falloff(float x) { return x <= 0 ? 1.0f : 1.0f / (1.0f + x + 0.5f * x * x); }

// ---------------------------------------------------------------------------
// Memory: blocks given at start-up, taken from in order and all given back
// at every change of scene

class Pool {
 public:
  void add(void *mem, size_t bytes) {
    if (mem && count_ < MAX) blocks_[count_++] = {(uint8_t *)mem, bytes, 0};
  }
  void reset() {
    for (int i = 0; i < count_; i++) blocks_[i].used = blocks_[i].kept;
  }
  // What was taken so far survives reset()
  void keep() {
    for (int i = 0; i < count_; i++) blocks_[i].kept = blocks_[i].used;
  }
  // From the block with the least room that is enough; nullptr: none is
  template <class T>
  T *take(size_t n) {
    return (T *)takeBytes(n * sizeof(T));
  }
  // The largest piece left, all of it but at most `most` bytes
  void *takeLargest(size_t most, size_t &bytes);
  size_t left() const;

 private:
  void *takeBytes(size_t bytes);
  static constexpr int MAX = 4;
  struct Block {
    uint8_t *mem;
    size_t size, used, kept = 0;
  };
  Block blocks_[MAX] = {};
  int count_ = 0;
};

// ---------------------------------------------------------------------------
// Glow: a picture of a quarter of the resolution, 8 bits, that fades and
// drifts from frame to frame and is added to the screen

inline uint16_t rgb565(float r, float g, float b) { return g2::packRgb565(clamp01(r), clamp01(g), clamp01(b)); }

// a + b, limited, in RGB565 (native byte order)
inline uint16_t add565(uint32_t a, uint32_t b) {
  uint32_t rb = (a & 0xF81F) + (b & 0xF81F), g = (a & 0x07E0) + (b & 0x07E0);
  uint32_t c = rb & 0x10020;
  rb |= c - (c >> 5);
  c = g & 0x0800;
  g |= c - (c >> 6);
  return (uint16_t)((rb & 0xF81F) | (g & 0x07E0));
}

class Glow {
 public:
  bool init(Pool &pool, int w, int h);
  void clear();
  // decay: what is left after a second; zoom: growth per second about the
  // middle (cx, cy: 0..1)
  void step(float dt, float decay, float zoom = 0, float cx = 0.5f, float cy = 0.5f);
  // A soft spot at screen pixel (x, y), radius in screen pixels
  void spot(float x, float y, float radius, float level);
  void setColor(float r, float g, float b);
  void draw(uint16_t *row, int y) const;

 private:
  int w_ = 0, h_ = 0, sw_ = 0;
  uint8_t *a_ = nullptr, *b_ = nullptr;
  uint16_t lut_[256];
  bool active_ = false;
};

// ---------------------------------------------------------------------------
// The strips afterwards: torn rows, split colors, fades

struct Post {
  float tear = 0;     // 0..1: rows shifted sideways
  int split = 0;      // pixels between red and cyan
  float fade = 0;     // 0..1 towards black
  uint32_t seed = 0;
};

// ---------------------------------------------------------------------------

struct Ctx {
  int w = 0, h = 0;
  float unit = 1;   // pixels per 1/240 of the height
  float wide = 1;   // factor of the vertical field of view on narrow screens
  int quality = 1;  // 1: boards with 320x240, 2: more
  Pool pool;
  g3::Graphics3D g3d;
  bool has3d = false, rendering = false;
  Glow glow;
  Post post;
  float dt = 0, now = 0;

  // In a scene's enter(), last: the renderer gets the memory that is left
  void start3d(size_t most = ARENA_BYTES);
  void perspective(float fovDegrees, float zNear, float zFar);
  float focal = 1;  // pixels, set by perspective()
  void begin3d();
  void end3d();
};

struct Scene {
  const char *name;
  float length;  // seconds
  void (*enter)(Ctx &);
  void (*update)(Ctx &, float t);  // t: from 0 to length
  void (*draw)(Ctx &, const g2::Surface &strip, int y, int rows, int core);  // nullptr: the 3D picture alone
};
extern const Scene SCENES[];
extern const int SCENE_COUNT;

class Demo {
 public:
  bool init(int w, int h);
  void update(float t);
  void draw(g2::Graphics2D &g, int y, int rows, int core);
  void seek(float t);                  // the time of the demo now
  void hold(int scene, float t);       // stays there; scene < 0: goes on
  void next();                         // to the next scene
  int scene() const { return scene_; }
  // For the music: how far it has played (held: before the start), and how
  // often that has jumped
  float playedAt(float now) const { return held_ ? -1 : now + offset_; }
  uint32_t cuts() const { return cuts_; }
  void printStats() const;
  Ctx ctx;

 private:
  void postRow(uint16_t *px, int y) const;
  float offset_ = 0, last_ = 0;
  int scene_ = -1;
  uint32_t cuts_ = 0;
  bool held_ = false, ready_ = false;
  int heldScene_ = 0;
  float heldTime_ = 0;
  uint8_t fade32_ = 0;
};

}  // namespace demo

#endif
