#ifndef VESSEL_CORE_HPP
#define VESSEL_CORE_HPP

// What the scenes of the demo share: memory, palettes, height maps, the
// relief shader, additive points, the glow buffer, post-processing of the
// strips and the timeline. Depends on ShapoGFX only (SHAPOGFX3D_SHADER=1).

#include <cstddef>
#include <cstdint>

#include "config.hpp"
#include "shapoco/gfx2d/fonts.hpp"
#include "shapoco/gfx2d/graphics2d.hpp"
#include "shapoco/gfx2d/noise.hpp"
#include "shapoco/gfx3d/gfx3d.hpp"
#include "shapoco/gfx3d/shader.hpp"

// Code that runs for every pixel: in internal RAM where the board says so
#ifndef VESSEL_HOT
#define VESSEL_HOT
#endif

namespace vessel {

namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;
using g2::clamp01;
using g2::clampf;
using g2::lerp;
using g2::vec2f;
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
// Palettes: 256 brightness levels to a color, in 4 phases of an ordered
// dither, in the byte order of the target

struct Stop {
  float at;       // 0..1
  float r, g, b;  // 0..1
};

struct Palette {
  uint16_t c[4][256];
  // gain: factor of the result; white: moved towards white by that
  void set(const Stop *stops, int n, float gain = 1, float white = 0);
  static int phase(int x, int y) { return ((x ^ y) & 1) * 2 + (y & 1); }
};
void mixStops(const Stop *a, const Stop *b, int n, float t, Stop *out);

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

// ---------------------------------------------------------------------------
// Relief: a tiled height map, lit per pixel. The vertex colors carry the
// direction to the light in the space of the surface (along u, along v, away
// from it), already scaled by its strength there: distance, fog and color
// changes cost nothing more per pixel.

constexpr int RELIEF_LOG2 = 7, RELIEF_N = 1 << RELIEF_LOG2;

// A texel: the height (6 bits) and how much it falls towards the next texel
// along v and along u (5 bits each, 16 = level): one load per pixel
struct Relief {
  const uint16_t *map;  // RELIEF_N x RELIEF_N
  const Palette *palette;
  int depth = 128;  // of the relief, 128: slopes as they are
};
void reliefSpan(const g3::SpanShaderContext &, g3::SpanArgs &a);
// The vertex color of a light: along u, v and the normal
inline g2::Color lightColor(float lu, float lv, float ln) {
  auto q = [](float v) { return (int)clampf(128 + v * 127, 1, 255); };
  return g2::makeColor(q(lu), q(lv), (int)(clamp01(ln) * 255));
}

// From heights of 0..255 to texels, in place; slopes in steps of 1 << shift
void packRelief(uint16_t *map, int shift);

// The machine's inside: cables, ribs, bolts
void makeMachineMap(uint16_t *map);

// ---------------------------------------------------------------------------
// The face: heights of N x N points, x and y -1..1 (y up), 0..1 above the
// plane it comes out of

enum class Shape : uint8_t { FACE, SCREAM, HANDS };
float faceHeight(Shape s, float x, float y);

// A light map: brightness of a surface, computed per texel on the CPU and
// read bilinearly by the shader, which adds a fine relief
struct LightMap {
  uint8_t *map;
  int log2w, log2h;
  const Palette *palette;
  const uint16_t *detail;  // RELIEF_N x RELIEF_N texels as Relief's, or nullptr
  int detailShift = 1;    // times as many texels of the detail, log2
};
void lightMapSpan(const g3::SpanShaderContext &, g3::SpanArgs &a);

// ---------------------------------------------------------------------------
// Points added to the picture, sorted by row: thousands per frame

class Points {
 public:
  void init(Pool &pool, int capacity, int w, int h);
  void clear() { *this = Points(); }
  void begin();
  // level: 0..127
  void put(int x, int y, int level) {
    if ((unsigned)x >= (unsigned)w_ || (unsigned)y >= (unsigned)h_ || count_ >= capacity_ || level <= 0) return;
    if (level > 127) level = 127;
    raw_[count_++] = {(uint16_t)y, (uint16_t)(x | level << 9)};
  }
  void end();
  int count() const { return count_; }
  void setColor(float r, float g, float b, float hot = 0);  // of level 127; hot: turns white towards it
  int size = 1;                                             // pixels of a point: 1, or 2
  void draw(uint16_t *row, int y) const;

 private:
  struct Raw {
    uint16_t y, v;
  };
  void drawRow(uint16_t *row, int y) const;
  Raw *raw_ = nullptr;
  uint16_t *sorted_ = nullptr, *start_ = nullptr;
  int capacity_ = 0, count_ = 0, w_ = 0, h_ = 0;
  uint16_t lut_[128];
};

// ---------------------------------------------------------------------------
// Glow: a picture of a quarter of the resolution, 8 bits, that fades and
// drifts from frame to frame and is added to the screen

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
  bool active() const { return active_; }

 private:
  int w_ = 0, h_ = 0, sw_ = 0;
  uint8_t *a_ = nullptr, *b_ = nullptr;
  uint16_t lut_[256];
  bool active_ = false;
};

// ---------------------------------------------------------------------------
// The strips afterwards: torn rows, split colors, scan lines, fades

struct Post {
  float tear = 0;     // 0..1: rows shifted sideways
  int split = 0;      // pixels between red and cyan
  float fade = 0;     // 0..1 towards fadeWhite
  float fadeTo = 0;   // gray level of the fade
  bool scan = false;  // darker odd rows
  uint32_t seed = 0;
};

constexpr g2::Color INK_COLOR = g2::makeColor(14, 14, 18);  // text without a shadow
struct Text {
  const char *str;
  float x, y;  // 0..1 of the screen
  int size;    // 0 small, 1 medium, 2 large, 3 twice as large, 4: three times
  g2::Color color;
  g2::TextAlign align;
  int chars;  // how many are typed so far, -1: all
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
  Points points;
  Glow glow;
  Post post;
  float dt = 0, now = 0;
  static constexpr int TEXT_MAX = 8;
  Text texts[TEXT_MAX];
  int textCount = 0;

  // In a scene's enter(), last: the renderer gets the memory that is left
  void start3d(size_t most = ARENA_BYTES);
  void perspective(float fovDegrees, float zNear, float zFar);
  float focal = 1;  // pixels, set by perspective()
  void begin3d();
  void end3d();
  void text(const char *s, float x, float y, int size, g2::Color c, g2::TextAlign a = g2::TextAlign::LEFT,
            int chars = -1);
  // One line of the log at the lower left, typed from t = 0 on
  void log(float t, const char *line, g2::Color c);
};

// Rows of quads: f(i, j, vertex) gives the vertices of a grid of cols x rows
// quads. Only two rows of them are held at a time.
constexpr int GRID_MAX = 64;
struct GridRow {
  g3::Vertex v[2][GRID_MAX + 1];
};
extern GridRow gridRow;
void putGridRow(g3::Graphics3D &g, int cols, bool flip);
template <class F>
void putGrid(g3::Graphics3D &g, int cols, int rows, bool flip, F f) {
  for (int j = 0; j <= rows; j++) {
    for (int i = 0; i <= cols; i++) f(i, j, gridRow.v[j & 1][i]);
    if (j) putGridRow(g, cols, flip != ((j & 1) == 0));
  }
}

struct Scene {
  const char *name;
  float length;  // seconds
  void (*enter)(Ctx &);
  void (*update)(Ctx &, float t);  // t: from 0 to length
  void (*draw)(Ctx &, const g2::Surface &strip, int y, int rows, int core);  // nullptr: the 3D picture alone
};
extern const Scene SCENES[];
extern const int SCENE_COUNT;

constexpr float BEAT = 0.5f;  // seconds
// 1 at each beat, falling off until the next one
inline float beat(float t, float period = BEAT, float sharp = 5) {
  return falloff(fract(t / period) * period * sharp * 2);
}

// The part from a to b of a scene in `by` seconds less
inline float hurry(float t, float a, float b, float by) {
  const float len = b - a - by;
  return t < a ? t : (t < a + len ? a + (t - a) * (b - a) / len : t + by);
}

class Demo {
 public:
  bool init(int w, int h);
  void update(float t);
  void draw(g2::Graphics2D &g, int y, int rows, int core);
  void seek(float t);                  // the time of the demo now
  void hold(int scene, float t);       // stays there; scene < 0: goes on
  void next();                         // to the next scene
  int scene() const { return scene_; }
  void printStats() const;
  Ctx ctx;

 private:
  void postRow(uint16_t *px, int y) const;
  float offset_ = 0, last_ = 0;
  int scene_ = -1;
  bool held_ = false, ready_ = false;
  int heldScene_ = 0;
  float heldTime_ = 0;
  uint8_t fade32_ = 0;
};

}  // namespace vessel

#endif
