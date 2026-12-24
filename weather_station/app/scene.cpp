// The 3D meadow: sky, distant hills, individual grass blades, clouds,
// precipitation. See app.cpp for the overview and the performance notes.
//
// Lighting is baked into vertex colors on the CPU (no renderer lights):
// the palette comes from the time of day and the weather, terrain slope
// shading and distance haze are per-vertex. That keeps the vertex stage
// cheap and the colors exactly as designed.

#include "scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace app {
namespace scene {

namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;

namespace {

// ------------------------------------------------------------------ utils
float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
float lerpf(float a, float b, float t) { return a + (b - a) * t; }
float smoothstep(float a, float b, float x) {
  const float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}
float sinw(float x) { return std::sin(std::fmod(x, 6.2831853f)); }  // wrapped: fast sinf
float cosw(float x) { return std::cos(std::fmod(x, 6.2831853f)); }

struct Rgb { float r, g, b; };
Rgb lerpRgb(const Rgb &a, const Rgb &b, float t) {
  return {lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t)};
}
Rgb scaleRgb(const Rgb &a, float s) { return {a.r * s, a.g * s, a.b * s}; }
Rgb mulRgb(const Rgb &a, const Rgb &b) { return {a.r * b.r, a.g * b.g, a.b * b.b}; }
Rgb mixGray(const Rgb &a, float t) {
  const float l = 0.299f * a.r + 0.587f * a.g + 0.114f * a.b;
  return lerpRgb(a, {l, l, l}, t);
}
g2::Color toColor(const Rgb &c, int alpha = 255) {
  return g2::makeColor((int)(clampf(c.r, 0, 1) * 255.0f + 0.5f),
                       (int)(clampf(c.g, 0, 1) * 255.0f + 0.5f),
                       (int)(clampf(c.b, 0, 1) * 255.0f + 0.5f), alpha);
}

struct Rng {
  uint32_t s;
  explicit Rng(uint32_t seed) : s(seed) {}
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  float unit() { return (next() >> 8) * (1.0f / 16777216.0f); }
  float range(float lo, float hi) { return lo + (hi - lo) * unit(); }
};

float hash2(int x, int z) {
  uint32_t h = (uint32_t)(x * 374761393 + z * 668265263);
  h = (h ^ (h >> 13)) * 1274126177u;
  return ((h ^ (h >> 16)) >> 8) * (1.0f / 16777216.0f);
}
float valueNoise(float x, float z) {
  const int xi = (int)std::floor(x), zi = (int)std::floor(z);
  const float xf = x - xi, zf = z - zi;
  const float u = xf * xf * (3 - 2 * xf), v = zf * zf * (3 - 2 * zf);
  return lerpf(lerpf(hash2(xi, zi), hash2(xi + 1, zi), u),
               lerpf(hash2(xi, zi + 1), hash2(xi + 1, zi + 1), u), v);
}

// Palette derived from Env (kept out of the header: only scene.cpp needs it).
struct Palette {
  Rgb skyTop, skyHorizon, fog, sun, grassLight, cloudTint;
};
Palette paletteOf(const Env &e) {
  Palette p;
  const Rgb topNight{0.015f, 0.03f, 0.10f}, topDusk{0.16f, 0.22f, 0.48f}, topDay{0.07f, 0.34f, 0.88f};
  const Rgb horNight{0.05f, 0.08f, 0.16f}, horDusk{0.98f, 0.52f, 0.26f}, horDay{0.60f, 0.81f, 0.98f};
  p.skyTop = lerpRgb(lerpRgb(topNight, topDusk, e.dusk), topDay, e.day);
  p.skyHorizon = lerpRgb(lerpRgb(horNight, horDusk, e.dusk), horDay, e.day);
  const float gray = clampf(e.cloud * 0.75f + e.rain * 0.25f + e.fog * 0.4f, 0.0f, 0.92f);
  p.skyTop = scaleRgb(mixGray(p.skyTop, gray), 1.0f - 0.35f * gray * e.day);
  p.skyHorizon = mixGray(p.skyHorizon, gray * 0.85f);
  if (e.fog > 0) {
    const Rgb fogC = scaleRgb({0.78f, 0.82f, 0.86f}, 0.12f + 0.88f * e.day);
    p.skyHorizon = lerpRgb(p.skyHorizon, fogC, e.fog * 0.85f);
    p.skyTop = lerpRgb(p.skyTop, fogC, e.fog * 0.55f);
  }
  p.fog = p.skyHorizon;
  p.sun = lerpRgb({1.0f, 0.45f, 0.18f}, {1.0f, 0.96f, 0.86f},
                  smoothstep(0.0f, 0.45f, e.sunElev));
  p.grassLight = scaleRgb(lerpRgb({0.55f, 0.62f, 0.95f}, {1.0f, 0.98f, 0.92f}, e.day),
                          e.ambient);
  if (e.dusk > 0)
    p.grassLight = lerpRgb(p.grassLight,
                           scaleRgb({1.0f, 0.62f, 0.42f}, 0.35f + 0.5f * e.day),
                           e.dusk * 0.55f);
  const float cloudDark =
      1.0f - 0.55f * clampf(e.rain + e.thunder * 0.5f + (e.cloud - 0.6f), 0.0f, 1.0f);
  p.cloudTint = scaleRgb(lerpRgb({0.10f, 0.12f, 0.22f}, {1.0f, 1.0f, 1.0f},
                                 0.15f + 0.85f * e.day),
                         cloudDark);
  if (e.dusk > 0) p.cloudTint = lerpRgb(p.cloudTint, {0.98f, 0.62f, 0.48f}, e.dusk * 0.45f);
  if (e.flash > 0) {
    p.skyTop = lerpRgb(p.skyTop, {0.75f, 0.80f, 1.0f}, e.flash * 0.7f);
    p.skyHorizon = lerpRgb(p.skyHorizon, {0.85f, 0.88f, 1.0f}, e.flash * 0.7f);
    p.fog = p.skyHorizon;
    p.grassLight = scaleRgb(p.grassLight, 1.0f + e.flash * 1.2f);
  }
  return p;
}

// ---------------------------------------------------------------- terrain
float groundHeight(float x, float z) {
  const float d = -z;
  const float crestD = 25.0f + x * 0.34f;
  const float hill = 10.5f / (1.0f + std::exp(-(d - crestD) / 11.0f));
  const float ramp = smoothstep(1.5f, 26.0f, d);
  const float bumps = (valueNoise(x * 0.045f + 7.0f, z * 0.045f) - 0.5f) * 2.6f +
                      (valueNoise(x * 0.16f, z * 0.16f + 3.0f) - 0.5f) * 0.55f;
  return hill * (0.18f + 0.82f * ramp) + bumps * ramp - 0.35f;
}

// ------------------------------------------------------------------ seeds
constexpr int TERRAIN_COLS = 41;
constexpr int TERRAIN_ROWS = 30;
constexpr int MAX_BLADES = 3400;
constexpr int MAX_CLOUDS = 22;
constexpr int MAX_PRECIP = 420;
constexpr int MAX_FLOWERS = 240;
constexpr int MAX_STARS = 260;

struct BladeSeed { float x, z, height, width, yaw, phase, tint; };
struct CloudSeed { float x, y, z, w, speed, shade; };
struct PrecipSeed { float x, y, z, speed, phase; };
struct FlowerSeed { float x, z, phase; int color; };
struct StarSeed { float x, y, z, tw; };

// The large tables (some 190 KB with the textures and indices below) are
// allocated in init(), in PSRAM on the board: as static arrays they would take
// the internal RAM that the strip buffers and the network need
template <typename T>
void allocTable(T *&table, int count) {
  table = (T *)platform::alloc(sizeof(T) * count, platform::Memory::LARGE);
}

BladeSeed *bladeSeeds = nullptr;  // [MAX_BLADES]
CloudSeed cloudSeeds[MAX_CLOUDS];
PrecipSeed *precipSeeds = nullptr;  // [MAX_PRECIP]
FlowerSeed flowerSeeds[MAX_FLOWERS];
StarSeed starSeeds[MAX_STARS];
bool seeded = false;

void seedScene() {
  if (seeded) return;
  seeded = true;
  Rng rng(20261219u);
  for (int i = 0; i < MAX_BLADES; i++) {
    BladeSeed &b = bladeSeeds[i];
    const float d = 0.55f + 7.6f * std::pow(rng.unit(), 1.55f);
    b.z = -d;
    b.x = rng.range(-1.0f, 1.0f) * (0.40f + d * 0.58f);
    b.height = rng.range(0.15f, 0.34f) * (d < 1.2f ? 0.75f : 1.0f);
    b.width = rng.range(0.0032f, 0.0068f);
    b.yaw = rng.range(-0.85f, 0.85f);
    b.phase = rng.range(0.0f, 6.283f);
    b.tint = rng.unit();
  }
  for (int i = 0; i < MAX_CLOUDS; i++) {
    CloudSeed &c = cloudSeeds[i];
    c.z = rng.range(-210.0f, -120.0f);
    c.x = rng.range(-170.0f, 170.0f);
    c.y = rng.range(20.0f, 62.0f);
    c.w = rng.range(34.0f, 86.0f);
    c.speed = rng.range(0.5f, 1.0f);
    c.shade = rng.range(0.82f, 1.0f);
  }
  for (int i = 0; i < MAX_PRECIP; i++) {
    PrecipSeed &p = precipSeeds[i];
    p.z = rng.range(-9.0f, -0.7f);
    p.x = rng.range(-1.0f, 1.0f) * (0.5f - p.z * 0.62f);
    p.y = rng.range(0.0f, 5.0f);
    p.speed = rng.range(0.75f, 1.25f);
    p.phase = rng.range(0.0f, 6.283f);
  }
  for (int i = 0; i < MAX_FLOWERS; i++) {
    FlowerSeed &f = flowerSeeds[i];
    const float d = 0.8f + 6.5f * std::pow(rng.unit(), 1.4f);
    f.z = -d;
    f.x = rng.range(-1.0f, 1.0f) * (0.4f + d * 0.6f);
    f.phase = rng.range(0.0f, 6.283f);
    f.color = (int)(rng.unit() * 4.0f) & 3;
  }
  for (int i = 0; i < MAX_STARS; i++) {
    StarSeed &s = starSeeds[i];
    const float az = rng.range(-1.15f, 1.15f);
    const float el = rng.range(0.06f, 1.05f);
    s.x = std::sin(az) * std::cos(el) * 230.0f;
    s.y = std::sin(el) * 230.0f;
    s.z = -std::cos(az) * std::cos(el) * 230.0f;
    s.tw = rng.range(0.0f, 6.283f);
  }
}

// ------------------------------------------------------- procedural textures
constexpr int CLOUD_TEX_W = 128, CLOUD_TEX_H = 64;
uint16_t *cloudTexPixels = nullptr;
g2::Texture cloudTex = {g2::PixelFormat::ARGB4444, CLOUD_TEX_W, CLOUD_TEX_H,
                        CLOUD_TEX_W * 2, nullptr};  // pixels: init()
constexpr int GLOW_TEX = 64;
uint16_t *glowTexPixels = nullptr;
g2::Texture glowTex = {g2::PixelFormat::ARGB4444, GLOW_TEX, GLOW_TEX,
                       GLOW_TEX * 2, nullptr};  // pixels: init()

uint16_t argb4444(int a, int r, int g, int b) {
  return (uint16_t)(((a >> 4) << 12) | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4));
}
void makeTextures() {
  Rng rng(777u);
  struct Puff { float x, y, r; };
  Puff puffs[26];
  for (int i = 0; i < 26; i++) {
    const float t = i / 25.0f;
    puffs[i].x = 14.0f + t * (CLOUD_TEX_W - 28.0f) + rng.range(-5, 5);
    puffs[i].y = CLOUD_TEX_H * 0.58f - std::sin(t * 3.14159f) * 12.0f + rng.range(-4, 4);
    puffs[i].r = rng.range(9.0f, 17.0f) * (0.65f + 0.5f * std::sin(t * 3.14159f));
  }
  for (int y = 0; y < CLOUD_TEX_H; y++) {
    for (int x = 0; x < CLOUD_TEX_W; x++) {
      float a = 0.0f;
      for (const Puff &p : puffs) {
        const float dx = x - p.x, dy = (y - p.y) * 1.5f;
        const float d2 = (dx * dx + dy * dy) / (p.r * p.r);
        if (d2 < 1.0f) a = std::fmax(a, 1.0f - d2);
      }
      a = clampf(a * 1.35f, 0.0f, 1.0f); a = a * a * (3.0f - 2.0f * a);
      a *= smoothstep((float)CLOUD_TEX_H, CLOUD_TEX_H * 0.72f, (float)y) * 0.35f + 0.65f;
      const int shade = 235 + (int)(20.0f * (1.0f - (float)y / CLOUD_TEX_H));
      cloudTexPixels[y * CLOUD_TEX_W + x] = argb4444((int)(a * 255.0f), shade, shade, 255);
    }
  }
  for (int y = 0; y < GLOW_TEX; y++) {
    for (int x = 0; x < GLOW_TEX; x++) {
      const float dx = (x - GLOW_TEX / 2) / (GLOW_TEX / 2.0f);
      const float dy = (y - GLOW_TEX / 2) / (GLOW_TEX / 2.0f);
      const float d = std::sqrt(dx * dx + dy * dy);
      const float a = clampf(1.0f - d, 0.0f, 1.0f);
      // Premultiplied: additive blending adds the RGB, so the falloff
      // must live there, not only in the alpha.
      const int v = (int)(a * a * 255.0f);
      glowTexPixels[y * GLOW_TEX + x] = argb4444(v, v, v, v);
    }
  }
}

// ------------------------------------------------------------ vertex pools
// Rebuilt every frame; two copies so a frame can be built while the
// previous one is still being drawn. Allocated once in init().
struct Pools {
  g3::Vertex *terrain = nullptr;
  g3::Vertex *grass = nullptr;    // 4 verts per blade
  g3::Vertex *sky = nullptr;      // sky bands + ridges + sun/moon + clouds
  g3::Vertex *points = nullptr;   // stars, flowers, snow
  g3::Vertex *lines = nullptr;    // rain
};
Pools pools[2];
uint16_t *terrainIdx = nullptr;  // [(TERRAIN_COLS - 1) * (TERRAIN_ROWS - 1) * 6]
uint16_t *grassIdx = nullptr;  // [MAX_BLADES * 6]
constexpr int MAX_QUADS = 682;
uint16_t *quadIdx = nullptr;  // [MAX_QUADS * 6], generic quads (sky/clouds), 4 verts each
int screenW = 480, screenH = 480;
int bladeBudgetAuto = 3400;
int bladeBudgetFixed = 0;

g3::Material matVertexColor(bool doubleSided = false) {
  g3::Material m = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE,
                    0, 0, 0,
                    g3::MaterialFlags::VERTEX_COLOR |
                        (doubleSided ? g3::MaterialFlags::DOUBLE_SIDED : 0u)};
  return m;
}

void putTris(g3::Graphics3D &g3d, const g3::Vertex *verts, int vertCount,
             const uint16_t *idx, int idxCount, const g3::Material &mat) {
  g3::VertexBuffer vb = {(uint16_t)vertCount, verts};
  g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)idxCount,
                        &vb, idx, &mat};
  g3d.putPrimitive(prim);
}

}  // namespace

namespace {
void codeToSky(int code, float &cloud, float &rain, float &snow, float &fog,
               float &thunder) {
  cloud = 0.12f; rain = snow = fog = thunder = 0.0f;
  if (code == 1) cloud = 0.3f;
  else if (code == 2) cloud = 0.55f;
  else if (code == 3) cloud = 0.92f;
  else if (code == 45 || code == 48) { cloud = 0.85f; fog = 1.0f; }
  else if (code >= 51 && code <= 57) { cloud = 0.9f; rain = 0.35f; }
  else if (code == 61 || code == 80) { cloud = 0.9f; rain = 0.55f; }
  else if (code == 63 || code == 81) { cloud = 0.95f; rain = 0.8f; }
  else if (code == 65 || code == 82 || code == 66 || code == 67) { cloud = 1.0f; rain = 1.0f; }
  else if (code == 71 || code == 85) { cloud = 0.9f; snow = 0.5f; }
  else if (code == 73 || code == 86) { cloud = 0.95f; snow = 0.8f; }
  else if (code == 75 || code == 77) { cloud = 1.0f; snow = 1.0f; }
  else if (code >= 95) { cloud = 1.0f; rain = 0.9f; thunder = 1.0f; }
}
}  // namespace

Env makeEnv(float hour, bool clockSet, const Weather &w, int codeOverride,
            float flash) {
  Env e;
  e.hour = hour;
  e.clockSet = clockSet;
  e.flash = flash;
  e.code = (codeOverride >= 0) ? codeOverride : (w.valid ? w.code : 1);
  codeToSky(e.code, e.cloud, e.rain, e.snow, e.fog, e.thunder);
  if (codeOverride < 0 && w.valid && w.cloudCover >= 0)
    e.cloud = clampf(w.cloudCover / 100.0f, 0.0f, 1.0f);
  e.windMs = w.valid ? clampf(w.windMs, 0.0f, 20.0f) : 2.0f;
  if (e.thunder > 0) e.windMs = std::fmax(e.windMs, 6.0f);

  const float sunrise = w.valid ? w.sunriseHour : 6.2f;
  const float sunset = w.valid ? w.sunsetHour : 17.8f;
  const float dayLen = std::fmax(1.0f, sunset - sunrise);
  const float t = (hour - sunrise) / dayLen;  // 0 sunrise, 1 sunset
  if (t >= 0.0f && t <= 1.0f) {
    e.sunElev = std::sin(t * 3.14159265f) * 0.85f;
  } else {
    const float past = (t < 0.0f) ? -t : t - 1.0f;
    e.sunElev = -std::fmin(0.6f, past * 1.6f + 0.02f);
  }
  e.sunAzim = clampf(t * 2.0f - 1.0f, -1.15f, 1.15f);
  e.day = smoothstep(-0.06f, 0.22f, e.sunElev);
  e.dusk = (1.0f - smoothstep(0.02f, 0.38f, e.sunElev)) *
           smoothstep(-0.22f, 0.0f, e.sunElev);
  const float gray = clampf(e.cloud * 0.75f + e.rain * 0.25f + e.fog * 0.4f, 0.0f, 0.92f);
  e.ambient = (0.23f + 0.77f * e.day) * (1.0f - 0.38f * gray);
  if (e.snow > 0) e.ambient *= 1.08f;
  e.ambient += flash * 0.9f;
  return e;
}

void setBladeBudget(int blades) { bladeBudgetFixed = blades; }
int bladeBudget() { return bladeBudgetFixed > 0 ? bladeBudgetFixed : bladeBudgetAuto; }

void init(int width, int height) {
  screenW = width;
  screenH = height;
  allocTable(bladeSeeds, MAX_BLADES);
  allocTable(precipSeeds, MAX_PRECIP);
  allocTable(cloudTexPixels, CLOUD_TEX_W * CLOUD_TEX_H);
  allocTable(glowTexPixels, GLOW_TEX * GLOW_TEX);
  allocTable(terrainIdx, (TERRAIN_COLS - 1) * (TERRAIN_ROWS - 1) * 6);
  allocTable(grassIdx, MAX_BLADES * 6);
  allocTable(quadIdx, MAX_QUADS * 6);
  cloudTex.pixels = cloudTexPixels;
  glowTex.pixels = glowTexPixels;
  seedScene();
  makeTextures();
  for (int i = 0; i < 2; i++) {
    Pools &p = pools[i];
    p.terrain = (g3::Vertex *)platform::alloc(
        sizeof(g3::Vertex) * TERRAIN_COLS * TERRAIN_ROWS, platform::Memory::LARGE);
    p.grass = (g3::Vertex *)platform::alloc(sizeof(g3::Vertex) * MAX_BLADES * 4,
                                            platform::Memory::LARGE);
    p.sky = (g3::Vertex *)platform::alloc(sizeof(g3::Vertex) * 1024,
                                          platform::Memory::LARGE);
    p.points = (g3::Vertex *)platform::alloc(
        sizeof(g3::Vertex) * (MAX_STARS + MAX_FLOWERS + MAX_PRECIP),
        platform::Memory::LARGE);
    p.lines = (g3::Vertex *)platform::alloc(sizeof(g3::Vertex) * MAX_PRECIP * 2,
                                            platform::Memory::LARGE);
  }
  int n = 0;
  for (int r = 0; r < TERRAIN_ROWS - 1; r++) {
    for (int c = 0; c < TERRAIN_COLS - 1; c++) {
      const uint16_t a = (uint16_t)(r * TERRAIN_COLS + c);
      const uint16_t b = a + 1, d = a + TERRAIN_COLS, e = d + 1;
      terrainIdx[n++] = a; terrainIdx[n++] = b; terrainIdx[n++] = d;
      terrainIdx[n++] = b; terrainIdx[n++] = e; terrainIdx[n++] = d;
    }
  }
  n = 0;
  for (int i = 0; i < MAX_BLADES; i++) {
    const uint16_t a = (uint16_t)(i * 4);
    grassIdx[n++] = a; grassIdx[n++] = a + 1; grassIdx[n++] = a + 2;
    grassIdx[n++] = a + 1; grassIdx[n++] = a + 3; grassIdx[n++] = a + 2;
  }
  n = 0;
  for (int i = 0; i < MAX_QUADS; i++) {
    const uint16_t a = (uint16_t)(i * 4);
    quadIdx[n++] = a; quadIdx[n++] = a + 1; quadIdx[n++] = a + 2;
    quadIdx[n++] = a + 1; quadIdx[n++] = a + 3; quadIdx[n++] = a + 2;
  }
}

namespace {

// Which pool a FrameScene uses: by address parity of the two instances in
// app.cpp (they are a static array of 2).
int poolIndex(const FrameScene &fs) {
  static const FrameScene *first = nullptr;
  if (!first) first = &fs;
  return (&fs == first) ? 0 : 1;
}

struct QuadWriter {
  g3::Vertex *v;
  int count = 0;  // quads
  void quad(float x0, float y0, float x1, float y1, float z,
            g2::Color cBottom, g2::Color cTop) {
    g3::Vertex *q = v + count * 4;
    q[0] = {{x0, y0, z}, {0, 0, 1}, {0, 1}, cBottom};
    q[1] = {{x1, y0, z}, {0, 0, 1}, {1, 1}, cBottom};
    q[2] = {{x0, y1, z}, {0, 0, 1}, {0, 0}, cTop};
    q[3] = {{x1, y1, z}, {0, 0, 1}, {1, 0}, cTop};
    count++;
  }
};

Rgb grassAlbedo(float tint, float patch) {
  // Deep green -> bright yellow-green (Bliss meadow).
  const Rgb deep{0.07f, 0.42f, 0.08f}, mid{0.18f, 0.65f, 0.12f},
      bright{0.50f, 0.80f, 0.18f};
  Rgb c = (tint < 0.5f) ? lerpRgb(deep, mid, tint * 2.0f)
                         : lerpRgb(mid, bright, (tint - 0.5f) * 2.0f);
  return scaleRgb(c, 0.85f + 0.3f * patch);
}

}  // namespace

void build(FrameScene &fs, float time, float dt) {
  (void)dt;
  Pools &pool = pools[poolIndex(fs)];
  const Env &e = fs.env;
  const Palette pal = paletteOf(e);
  g3::Graphics3D &g3d = fs.g3d;
  if (!g3d.isInitialized()) {
    // Arena in PSRAM: on the ESP32-P4 (256 KB L2 cache) arenas there are
    // as fast as in internal RAM (ShapoGFX performance notes), and the
    // internal RAM stays free for strip buffers and the network stack.
    constexpr size_t ARENA_BYTES = 640 * 1024;
    void *arena = platform::alloc(ARENA_BYTES, platform::Memory::LARGE);
    g3::Config cfg = g3::defaultConfig((int16_t)screenW, (int16_t)screenH,
                                       arena, ARENA_BYTES);
    cfg.renderContexts = DRAW_CORES;
    cfg.spanCapacity = 768;
    g3d.init(cfg);
    g3d.setPerspectiveProjection(55.0f * 3.14159265f / 180.0f,
                                 (float)screenW / (float)screenH, 0.08f, 420.0f);
  }
  fs.time = time;
  const int blades = clampf((float)bladeBudget(), 300.0f, (float)MAX_BLADES);
  fs.bladeCount = blades;

  // Camera at grass height, gently breathing/swaying.
  const float eyeY = groundHeight(0.0f, 0.0f) + 0.38f + 0.018f * sinw(time * 0.45f);
  const float eyeX = 0.05f * sinw(time * 0.11f);
  const float lookX = 0.35f * sinw(time * 0.07f + 1.3f);
  g3d.setClearColor({pal.skyHorizon.r, pal.skyHorizon.g, pal.skyHorizon.b, 1.0f});
  g3d.beginScene();
  g3d.loadIdentity();
  g3d.lookAt({eyeX, eyeY, 0.0f}, {lookX, eyeY + 0.10f, -10.0f});

  const float hazeDensity = 0.0026f + e.fog * 0.055f + e.rain * 0.006f +
                            e.snow * 0.010f;
  auto haze = [&](const Rgb &c, float dist) {
    const float t = 1.0f - std::exp(-dist * hazeDensity);
    return lerpRgb(c, pal.fog, clampf(t, 0.0f, 0.88f));
  };
  // Sun direction (for terrain slope shading), pointing from the sun.
  const float sunX = e.sunAzim * 0.75f;
  const float sunY = std::fmax(0.06f, e.sunElev);
  const float sunZ = -0.55f;
  const float sunLen = std::sqrt(sunX * sunX + sunY * sunY + sunZ * sunZ);

  // ---------------------------------------------------------- sky layer
  g3d.beginLayer(g3::LayerFlags::NO_DEPTH);
  {
    QuadWriter qw{pool.sky, 0};
    // Sky gradient in horizontal bands at z = -240.
    const float bandY[] = {-30.0f, 2.0f, 14.0f, 34.0f, 75.0f, 190.0f};
    for (int i = 0; i < 5; i++) {
      const float t0 = std::pow(clampf((bandY[i] + 30.0f) / 220.0f, 0.0f, 1.0f), 0.55f);
      const float t1 = std::pow(clampf((bandY[i + 1] + 30.0f) / 220.0f, 0.0f, 1.0f), 0.55f);
      qw.quad(-300.0f, bandY[i], 300.0f, bandY[i + 1], -240.0f,
              toColor(lerpRgb(pal.skyHorizon, pal.skyTop, t0)),
              toColor(lerpRgb(pal.skyHorizon, pal.skyTop, t1)));
    }
    const g3::Material matSky = matVertexColor();
    putTris(g3d, pool.sky, qw.count * 4, quadIdx, qw.count * 6, matSky);

    // Stars (points), fading with daylight and cloud.
    const float starAlpha = (1.0f - e.day) * (1.0f - e.cloud * 0.9f) *
                            (1.0f - e.dusk * 0.7f);
    int pointCount = 0;
    if (starAlpha > 0.03f) {
      for (int i = 0; i < MAX_STARS; i++) {
        const StarSeed &s = starSeeds[i];
        const float tw = 0.65f + 0.35f * sinw(time * 2.2f + s.tw * 7.0f);
        const float b = starAlpha * tw;
        pool.points[pointCount++] = {{s.x, s.y + eyeY, s.z}, {0, 0, 1}, {0, 0},
                                     toColor({b, b, b * 1.05f})};
      }
      g3::Material mat = matVertexColor();
      mat.blendMode = g3::BlendMode::ADD;
      g3::VertexBuffer vb = {(uint16_t)pointCount, pool.points};
      g3::Primitive prim = {g3::PrimitiveType::POINTS, 0, (uint16_t)pointCount,
                            &vb, nullptr, &mat};
      // POINTS take indices too; use a 0..n-1 index buffer in quadIdx area
      // is wrong (quad pattern), so build identity indices once.
      static uint16_t identity[MAX_STARS + MAX_FLOWERS + MAX_PRECIP];
      static bool identityReady = false;
      if (!identityReady) {
        for (int i = 0; i < MAX_STARS + MAX_FLOWERS + MAX_PRECIP; i++)
          identity[i] = (uint16_t)i;
        identityReady = true;
      }
      prim.indices = identity;
      g3d.setPointSize(2);
      g3d.putPrimitive(prim);
    }

    // Sun / moon: glow sprite + disc, hidden by thick cloud.
    const bool showSun = e.sunElev > -0.08f;
    const float bodyAzim = showSun ? e.sunAzim : -e.sunAzim * 0.7f;
    const float bodyElev = showSun ? e.sunElev
                                   : clampf(-e.sunElev * 1.1f + 0.12f, 0.08f, 0.75f);
    const float bx = bodyAzim * 150.0f;
    const float by = eyeY + bodyElev * 150.0f;
    const float bz = -215.0f;
    const float clear = 1.0f - clampf(e.cloud * 1.35f - 0.10f, 0.0f, 1.0f);
    if (clear > 0.02f) {
      QuadWriter gw{pool.sky, 0};
      const Rgb glowC = showSun ? pal.sun : Rgb{0.75f, 0.82f, 1.0f};
      const float glowR = showSun ? 46.0f : 26.0f;
      const int glowA = (int)(255.0f * clear * (showSun ? 0.55f : 0.4f));
      gw.quad(bx - glowR, by - glowR, bx + glowR, by + glowR, bz,
              toColor(glowC, glowA), toColor(glowC, glowA));
      g3::Material matGlow = matVertexColor();
      matGlow.texture = &glowTex;
      matGlow.flags |= g3::MaterialFlags::TEXTURE;
      matGlow.blendMode = g3::BlendMode::ADD;
      putTris(g3d, pool.sky, 4, quadIdx, 6, matGlow);
      // Disc: a fan of triangles in the sky pool after the glow quad.
      const int seg = 24;
      const float discR = showSun ? 8.5f : 7.0f;
      g3::Vertex *dv = pool.sky + 4;
      const Rgb discC = showSun ? scaleRgb(pal.sun, 1.0f)
                                : Rgb{0.92f, 0.94f, 0.98f};
      dv[0] = {{bx, by, bz + 1.0f}, {0, 0, 1}, {0.5f, 0.5f},
               toColor(discC, (int)(255.0f * clear))};
      for (int i = 0; i <= seg; i++) {
        const float a = i * 6.2831853f / seg;
        dv[1 + i] = {{bx + discR * std::cos(a), by + discR * std::sin(a), bz + 1.0f},
                     {0, 0, 1}, {0, 0}, toColor(discC, (int)(255.0f * clear))};
      }
      static uint16_t fanIdx[24 * 3];
      static bool fanReady = false;
      if (!fanReady) {
        for (int i = 0; i < 24; i++) {
          fanIdx[i * 3] = 0;
          fanIdx[i * 3 + 1] = (uint16_t)(1 + i);
          fanIdx[i * 3 + 2] = (uint16_t)(2 + i);
        }
        fanReady = true;
      }
      g3::Material matDisc = matVertexColor();
      matDisc.blendMode = g3::BlendMode::ALPHA;
      putTris(g3d, dv, seg + 2, fanIdx, seg * 3, matDisc);
    }

    // Clouds: alpha-textured billboards drifting with the wind.
    const int cloudCount = (int)std::lround(3.0f + e.cloud * (MAX_CLOUDS - 3));
    {
      QuadWriter cw{pool.sky, 0};
      const float drift = time * (0.55f + e.windMs * 0.35f);
      for (int i = 0; i < cloudCount; i++) {
        const CloudSeed &c = cloudSeeds[i];
        float x = std::fmod(c.x + drift * c.speed + 220.0f, 440.0f) - 220.0f;
        const float w = c.w, h = c.w * 0.42f;
        const Rgb tint = scaleRgb(pal.cloudTint, c.shade);
        const Rgb bottom = scaleRgb(tint, 0.78f);
        const int alpha = (int)(235.0f * clampf(0.35f + e.cloud, 0.0f, 1.0f));
        cw.quad(x - w / 2, c.y - h / 2, x + w / 2, c.y + h / 2, c.z,
                toColor(bottom, alpha), toColor(tint, alpha));
      }
      g3::Material matCloud = matVertexColor();
      matCloud.texture = &cloudTex;
      matCloud.flags |= g3::MaterialFlags::TEXTURE;
      matCloud.blendMode = g3::BlendMode::ALPHA;
      putTris(g3d, pool.sky, cw.count * 4, quadIdx, cw.count * 6, matCloud);
    }

    // Distant ridges (silhouette strips), hazier with distance.
    for (int ridge = 0; ridge < 2; ridge++) {
      const float z = ridge == 0 ? -205.0f : -158.0f;
      const float baseH = ridge == 0 ? 17.0f : 11.0f;
      const float seedOff = ridge == 0 ? 31.0f : 57.0f;
      Rgb c = mulRgb(Rgb{0.16f, 0.38f, 0.20f}, pal.grassLight);
      c = lerpRgb(c, pal.fog, ridge == 0 ? 0.45f : 0.28f);
      if (e.snow > 0.2f) c = lerpRgb(c, scaleRgb({0.9f, 0.93f, 0.97f}, e.ambient), e.snow * 0.55f);
      QuadWriter rw{pool.sky, 0};
      const int seg = 28;
      for (int i = 0; i < seg; i++) {
        const float x0 = -260.0f + 520.0f * i / seg;
        const float x1 = -260.0f + 520.0f * (i + 1) / seg;
        auto ridgeH = [&](float x) {
          return baseH * (0.45f + 0.85f * valueNoise(x * 0.012f + seedOff, seedOff)) -
                 x * 0.012f;
        };
        // One quad per segment with the top edge following the profile:
        // approximate with a quad whose top is the segment average; the
        // profile steps are small at this distance.
        const float top = (ridgeH(x0) + ridgeH(x1)) * 0.5f + eyeY;
        rw.quad(x0, -6.0f, x1, top, z, toColor(c), toColor(scaleRgb(c, 1.06f)));
      }
      const g3::Material matRidge = matVertexColor();
      putTris(g3d, pool.sky, rw.count * 4, quadIdx, rw.count * 6, matRidge);
    }
  }

  // -------------------------------------------------------- terrain layer
  g3d.beginLayer(0);
  {
    for (int r = 0; r < TERRAIN_ROWS; r++) {
      const float d = 0.35f * std::exp(r * 0.205f);  // 0.35 .. ~133 m
      const float z = -d;
      for (int cix = 0; cix < TERRAIN_COLS; cix++) {
        const float u = cix / (TERRAIN_COLS - 1.0f) * 2.0f - 1.0f;
        const float x = u * (1.2f + d * 0.78f);
        const float y = groundHeight(x, z);
        // Slope shading from the height gradient.
        const float eps = 0.6f + d * 0.02f;
        const float dhx = (groundHeight(x + eps, z) - groundHeight(x - eps, z)) / (2 * eps);
        const float dhz = (groundHeight(x, z + eps) - groundHeight(x, z - eps)) / (2 * eps);
        float nx = -dhx, ny = 1.0f, nz = -dhz;
        const float nl = std::sqrt(nx * nx + ny * ny + nz * nz);
        nx /= nl; ny /= nl; nz /= nl;
        const float diffuse = clampf((nx * sunX + ny * sunY + nz * sunZ) / sunLen, 0.0f, 1.0f);
        const float patch = valueNoise(x * 0.11f + 3.0f, z * 0.11f);
        const float patch2 = valueNoise(x * 0.025f, z * 0.025f + 9.0f);
        Rgb albedo = grassAlbedo(clampf(patch2 * 0.8f + patch * 0.35f, 0.0f, 1.0f), patch);
        if (e.rain > 0) albedo = scaleRgb(mixGray(albedo, 0.12f), 1.0f - 0.18f * e.rain);
        if (e.snow > 0.15f) {
          const float cover = e.snow * clampf(ny * 1.15f - 0.1f, 0.0f, 1.0f);
          albedo = lerpRgb(albedo, {0.92f, 0.94f, 0.98f}, cover * 0.9f);
        }
        const float shade = 0.42f + 0.58f * diffuse * (1.0f - e.cloud * 0.75f);
        Rgb col = mulRgb(albedo, scaleRgb(pal.grassLight, shade / std::fmax(0.2f, e.ambient) * e.ambient));
        col = haze(col, d);
        pool.terrain[r * TERRAIN_COLS + cix] = {
            {x, y, z}, {nx, ny, nz}, {0, 0}, toColor(col)};
      }
    }
    const g3::Material matTerrain = matVertexColor();
    putTris(g3d, pool.terrain, TERRAIN_COLS * TERRAIN_ROWS, terrainIdx,
            (TERRAIN_COLS - 1) * (TERRAIN_ROWS - 1) * 6, matTerrain);
  }

  // ---------------------------------------------------------- grass blades
  {
    const float windAmp = 0.018f + e.windMs * 0.012f;
    const float gustT = time * (1.1f + e.windMs * 0.22f);
    for (int i = 0; i < blades; i++) {
      const BladeSeed &b = bladeSeeds[i];
      const float gy = groundHeight(b.x, b.z);
      const float sway = sinw(gustT + b.phase + b.x * 0.55f + b.z * 0.8f) +
                         0.5f * sinw(gustT * 2.7f + b.phase * 3.1f);
      const float bend = sway * windAmp * b.height * 2.2f;
      const float lean = 0.10f * b.height;  // natural forward lean
      const float dx = std::cos(b.yaw) * b.width;
      const float dz = std::sin(b.yaw) * b.width;
      const float tipX = b.x + bend + lean * 0.4f;
      const float tipZ = b.z + bend * 0.35f;
      const float midX = b.x + bend * 0.45f;
      const float midZ = b.z + bend * 0.16f;
      const float midY = gy + b.height * 0.62f;
      const float patch = valueNoise(b.x * 0.14f + 3.0f, b.z * 0.14f);
      Rgb albedo = grassAlbedo(clampf(b.tint * 0.75f + patch * 0.4f, 0.0f, 1.0f), patch);
      if (e.snow > 0.15f) albedo = lerpRgb(albedo, {0.88f, 0.91f, 0.96f}, e.snow * 0.45f);
      if (e.rain > 0) albedo = scaleRgb(albedo, 1.0f - 0.15f * e.rain);
      Rgb baseC = haze(mulRgb(scaleRgb(albedo, 0.68f), pal.grassLight), -b.z);
      Rgb tipC = haze(mulRgb(scaleRgb(albedo, 1.28f), pal.grassLight), -b.z);
      g3::Vertex *v = pool.grass + i * 4;
      v[0] = {{b.x - dx, gy, b.z - dz}, {0, 1, 0}, {0, 1}, toColor(baseC)};
      v[1] = {{b.x + dx, gy, b.z + dz}, {0, 1, 0}, {1, 1}, toColor(baseC)};
      v[2] = {{midX - dx * 0.35f, midY, midZ - dz * 0.35f}, {0, 1, 0}, {0, 0}, toColor(tipC)};
      v[3] = {{midX + dx * 0.35f, midY, midZ + dz * 0.35f}, {0, 1, 0}, {1, 0}, toColor(tipC)};
      // Pointed tip: pull the top edge up to a near-point by moving both
      // top vertices towards the tip position.
      v[2].position.x = lerpf(v[2].position.x, tipX, 0.82f);
      v[2].position.z = lerpf(v[2].position.z, tipZ, 0.82f);
      v[2].position.y = gy + b.height;
      v[3].position.x = lerpf(v[3].position.x, tipX, 0.82f);
      v[3].position.z = lerpf(v[3].position.z, tipZ, 0.82f);
      v[3].position.y = gy + b.height * 0.97f;
    }
    const g3::Material matGrass = matVertexColor(true);
    putTris(g3d, pool.grass, blades * 4, grassIdx, blades * 6, matGrass);
  }

  // ------------------------------------------------- flowers (points)
  if (e.snow < 0.3f) {
    static const Rgb flowerColors[4] = {
        {1.0f, 1.0f, 1.0f}, {1.0f, 0.85f, 0.25f}, {1.0f, 0.55f, 0.75f}, {0.75f, 0.6f, 1.0f}};
    int n = 0;
    const int flowers = (int)(MAX_FLOWERS * (1.0f - e.rain * 0.5f));
    for (int i = 0; i < flowers; i++) {
      const FlowerSeed &f = flowerSeeds[i];
      const float sway = sinw(time * 1.6f + f.phase + f.x * 0.5f) * 0.02f *
                         (0.5f + e.windMs * 0.18f);
      Rgb c = mulRgb(flowerColors[f.color], pal.grassLight);
      c = haze(c, -f.z);
      pool.points[n++] = {{f.x + sway, groundHeight(f.x, f.z) + 0.20f, f.z},
                          {0, 1, 0}, {0, 0}, toColor(c)};
    }
    static uint16_t identity[MAX_STARS + MAX_FLOWERS + MAX_PRECIP];
    static bool identityReady = false;
    if (!identityReady) {
      for (int i = 0; i < MAX_STARS + MAX_FLOWERS + MAX_PRECIP; i++)
        identity[i] = (uint16_t)i;
      identityReady = true;
    }
    g3::Material mat = matVertexColor();
    g3::VertexBuffer vb = {(uint16_t)n, pool.points};
    g3::Primitive prim = {g3::PrimitiveType::POINTS, 0, (uint16_t)n, &vb,
                          identity, &mat};
    g3d.setPointSize(3);
    g3d.putPrimitive(prim);
  }

  // ------------------------------------------------------- precipitation
  const float precipIntensity = std::fmax(e.rain, e.snow);
  if (precipIntensity > 0.03f) {
    const int count = (int)(MAX_PRECIP * precipIntensity);
    if (e.rain >= e.snow) {
      const float fall = 7.5f;
      const float slant = 0.06f + e.windMs * 0.035f;
      const Rgb c = scaleRgb({0.75f, 0.85f, 1.0f}, 0.25f + 0.75f * e.ambient);
      for (int i = 0; i < count; i++) {
        const PrecipSeed &p = precipSeeds[i];
        float y = std::fmod(p.y - time * fall * p.speed, 5.0f);
        if (y < 0) y += 5.0f;
        const float gy = groundHeight(p.x, p.z);
        const float y0 = gy + 0.15f + y;
        const float len = 0.30f * p.speed;
        pool.lines[i * 2] = {{p.x, y0, p.z}, {0, 1, 0}, {0, 0}, toColor(c, 170)};
        pool.lines[i * 2 + 1] = {{p.x - slant * len * 3.0f, y0 + len, p.z},
                                 {0, 1, 0}, {0, 0}, toColor(c, 60)};
      }
      static uint16_t lineIdx[MAX_PRECIP * 2];
      static bool lineReady = false;
      if (!lineReady) {
        for (int i = 0; i < MAX_PRECIP * 2; i++) lineIdx[i] = (uint16_t)i;
        lineReady = true;
      }
      g3::Material mat = matVertexColor();
      mat.blendMode = g3::BlendMode::ALPHA;
      mat.diffuse.a = 0.75f;
      g3::VertexBuffer vb = {(uint16_t)(count * 2), pool.lines};
      g3::Primitive prim = {g3::PrimitiveType::LINES, 0, (uint16_t)(count * 2),
                            &vb, lineIdx, &mat};
      g3d.putPrimitive(prim);
    } else {
      const Rgb c = scaleRgb({0.95f, 0.97f, 1.0f}, 0.3f + 0.7f * e.ambient);
      for (int i = 0; i < count; i++) {
        const PrecipSeed &p = precipSeeds[i];
        float y = std::fmod(p.y - time * 0.85f * p.speed, 5.0f);
        if (y < 0) y += 5.0f;
        const float drift = sinw(time * 0.9f + p.phase) * 0.25f +
                            std::fmod(time * e.windMs * 0.12f, 2.0f) - 1.0f;
        pool.points[i] = {{p.x + drift * 0.4f,
                           groundHeight(p.x, p.z) + 0.12f + y, p.z},
                          {0, 1, 0}, {0, 0}, toColor(c, 220)};
      }
      static uint16_t identity[MAX_STARS + MAX_FLOWERS + MAX_PRECIP];
      static bool identityReady = false;
      if (!identityReady) {
        for (int i = 0; i < MAX_STARS + MAX_FLOWERS + MAX_PRECIP; i++)
          identity[i] = (uint16_t)i;
        identityReady = true;
      }
      g3::Material mat = matVertexColor();
      mat.blendMode = g3::BlendMode::ALPHA;
      g3::VertexBuffer vb = {(uint16_t)count, pool.points};
      g3::Primitive prim = {g3::PrimitiveType::POINTS, 0, (uint16_t)count, &vb,
                            identity, &mat};
      g3d.setPointSize(3);
      g3d.putPrimitive(prim);
    }
  }

  g3d.endScene();
  g3d.beginRender();
  fs.built = true;
}

void render(FrameScene &fs, g2::Graphics2D &g, int y, int rows, int core,
            int screenW_) {
  if (!fs.built) {
    g.clear(g2::makeColor(20, 60, 30));
    return;
  }
  fs.g3d.render(core, 0, (int16_t)y, (int16_t)screenW_, (int16_t)rows,
                g.target());
}

void logStats(FrameScene &fs, float fps) {
  const g3::Stats st = fs.g3d.getStats();
  std::printf(
      "weather: %.1f fps, blades %d, triangles %d (dropped %d), arena %u/%u, "
      "spans %d/%d (dropped %d)\n",
      (double)fps, fs.bladeCount, st.triCount, st.triDropped,
      (unsigned)st.arenaUsed, (unsigned)st.arenaSize, st.spanPeak,
      st.spanCapacity, st.spanDropped);
  // Adaptive quality: hold well above 20 fps, grow detail when there is
  // headroom. Only in auto mode.
  if (bladeBudgetFixed == 0 && fps > 0) {
    if (fps < 26.0f && bladeBudgetAuto > 900)
      bladeBudgetAuto = (int)(bladeBudgetAuto * 0.82f);
    else if (fps > 44.0f && bladeBudgetAuto < MAX_BLADES)
      bladeBudgetAuto = std::min(MAX_BLADES, (int)(bladeBudgetAuto * 1.12f) + 40);
  }
}

}  // namespace scene
}  // namespace app
