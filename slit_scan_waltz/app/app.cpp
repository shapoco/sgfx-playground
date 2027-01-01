// Slit-Scan Waltz: two wooden mannequins dance, and every row of the screen
// shows them at another moment.
//
// A renderer with a frame buffer would have to keep a few hundred past frames
// to do this. ShapoGFX keeps none: it renders any row of a scene directly. So
// the scene is built anew for every few rows, each time with the pose of the
// moment which those rows show (and within them every vertex is moved along
// its velocity to the moment of the row it lies on, so that the time runs on
// smoothly from row to row). The rule "draw the same picture in every strip"
// is broken on purpose.

#include "app.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "dance.hpp"
#include "shapoco/gfx2d/fonts.hpp"
#include "shapoco/gfx2d/lvfonts.hpp"
#include "shapoco/gfx3d/gfx3d.hpp"
#include "shapoco/gfx3d/shader.hpp"

namespace app {

namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;
using g3::vec3f;

namespace {

constexpr float PI = 3.14159265f;

// --- Memory ------------------------------------------------------------------

// (ARENA3D_BYTES, SPAN_CAPACITY, VERTICES_MAX, INDICES_MAX: config.hpp)

int screenW = 0, screenH = 0;

// What a core needs to build and render its bands
struct Worker {
  g3::Graphics3D g3d;
  void *arena = nullptr;
  g3::Vertex *vertices = nullptr;
  uint16_t *indices[dance::FIGURES] = {};
  int vertexCount = 0;
  int indexCount[dance::FIGURES] = {};
  // Statistics since the last report
  int bands = 0, trianglesMax = 0, verticesMax = 0, spansMax = 0, dropped = 0;
  size_t arenaMax = 0;
  long triangles = 0;
  int64_t us[4] = {};  // studio, geometry, scene, pixels
};
// Microseconds, for the statistics
int64_t now() {
#ifdef __EMSCRIPTEN__
  return 0;  // (the web build has no clock library)
#else
  return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
#endif
}
Worker workers[DRAW_CORES];

// --- Wood ----------------------------------------------------------------------

constexpr int TEX = 1 << TEX_LOG;
constexpr int TONES = 32, LIGHTS = 1 << LIGHT_LOG;
// In the vertex color (0..255); above it the color goes to that of the gloss
constexpr int LIGHT_FULL = 184;
uint8_t *grain = nullptr;       // TEX x TEX tones; the grain runs along v

struct Wood {
  uint16_t *lut;  // [light][tone] -> RGB565_SWAPPED
};
Wood woods[dance::FIGURES];

uint16_t swapped(float r, float g, float b) {
  return g2::packRgb565Swapped(g3::clamp01(r), g3::clamp01(g), g3::clamp01(b));
}

float hash2(int x, int y) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return (float)((h ^ (h >> 16)) & 0xFFFF) * (1.0f / 65535);
}

// Value noise that repeats after px, py cells
float noise(float x, float y, int px, int py) {
  const int xi = (int)std::floor(x), yi = (int)std::floor(y);
  float fx = x - (float)xi, fy = y - (float)yi;
  fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
  const auto at = [&](int i, int j) { return hash2(((i % px) + px) % px, ((j % py) + py) % py + px * 57); };
  const float a = at(xi, yi) + (at(xi + 1, yi) - at(xi, yi)) * fx;
  const float b = at(xi, yi + 1) + (at(xi + 1, yi + 1) - at(xi, yi + 1)) * fx;
  return a + (b - a) * fy;
}

void makeWood() {
  for (int y = 0; y < TEX; y++) {
    for (int x = 0; x < TEX; x++) {
      const float u = (float)x / TEX, v = (float)y / TEX;
      // Year rings: lines along v which wander
      const float warp = noise(u * 4, v * 2, 4, 2) * 1.6f + noise(u * 8, v * 4, 8, 4) * 0.35f;
      const float ring = (u * 5 + warp) - std::floor(u * 5 + warp);
      const float line = ring * ring * ring;
      const float fibre = noise(u * 64, v * 5, 64, 5) * 0.6f + noise(u * 32, v * 10, 32, 10) * 0.4f;
      const float pore = noise(u * 64, v * 16, 64, 16);
      float tone = 0.80f - line * 0.24f - (fibre - 0.5f) * 0.50f;
      if (pore > 0.86f) tone -= 0.22f;
      grain[y * TEX + x] = (uint8_t)std::clamp((int)(tone * TONES), 0, TONES - 1);
    }
  }
  // He is of walnut, she of maple
  const float dark[2][3] = {{0.25f, 0.115f, 0.06f}, {0.74f, 0.47f, 0.24f}};
  const float pale[2][3] = {{0.60f, 0.345f, 0.19f}, {0.98f, 0.80f, 0.55f}};
  for (int f = 0; f < dance::FIGURES; f++) {
    for (int l = 0; l < LIGHTS; l++) {
      const float level = (float)l * (256 / LIGHTS);
      const float lit = std::min(1.0f, level / LIGHT_FULL);
      const float gloss = std::max(0.0f, level - LIGHT_FULL) / (float)(256 - 256 / LIGHTS - LIGHT_FULL) * 0.8f;
      for (int t = 0; t < TONES; t++) {
        float c[3];
        for (int i = 0; i < 3; i++) {
          const float base = dark[f][i] + (pale[f][i] - dark[f][i]) * (float)t / (TONES - 1);
          // In the shade wood turns redder, not only darker
          const float k = std::pow(lit, i == 0 ? 0.92f : (i == 1 ? 1.08f : 1.16f));
          const float white = (i == 0) ? 1.0f : (i == 1 ? 0.97f : 0.90f);
          c[i] = base * k;
          c[i] += (white - c[i]) * gloss;
        }
        woods[f].lut[l * TONES + t] = swapped(c[0], c[1], c[2]);
      }
    }
  }
}

inline uint32_t spread(uint16_t c) {  // RGB565 to fields with room for a product
  return (c | ((uint32_t)c << 16)) & 0x07E0F81Fu;
}

// One texel and one table look-up per pixel. The vertex color carries the
// light in red and the opacity in blue (below 1: the reflection in the floor).
void woodSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const uint16_t *lut = ((const Wood *)a.user)->lut;
  const uint8_t *tex = grain;
  uint16_t *p = (uint16_t *)a.row + a.x;
  int32_t r = a.r, u = a.u, v = a.v;
  const int32_t dr = a.dr, du = a.du, dv = a.dv;
  constexpr uint32_t MASK = TEX - 1;
  const auto color = [&]() {
    const uint32_t texel = tex[((((uint32_t)v >> 16) & MASK) << TEX_LOG) | (((uint32_t)u >> 16) & MASK)];
    const int l = std::clamp((int)(r >> (24 - LIGHT_LOG)), 0, LIGHTS - 1);
    return lut[(uint32_t)l * TONES + texel];
  };
  if (a.b >= (250 << 16)) {
    for (int n = a.n; n > 0; n--) {
      *p++ = color();
      r += dr, u += du, v += dv;
    }
    return;
  }
  int32_t b = a.b;
  for (int n = a.n; n > 0; n--) {
    const uint32_t k = (uint32_t)std::clamp((int)(b >> 19), 0, 31);
    const uint32_t s = spread(__builtin_bswap16(color())), d = spread(__builtin_bswap16(*p));
    const uint32_t m = ((s * k + d * (32 - k)) >> 5) & 0x07E0F81Fu;
    *p++ = __builtin_bswap16((uint16_t)(m | (m >> 16)));
    r += dr, u += du, v += dv, b += a.db;
  }
}

g3::Shader shaders[dance::FIGURES] = {{nullptr, woodSpan}, {nullptr, woodSpan}};
g3::Material materials[dance::FIGURES];

// --- The view ------------------------------------------------------------------

constexpr float CAMERA_DISTANCE = 6.4f, CAMERA_HEIGHT = 2.45f, TARGET_HEIGHT = 0.86f;
constexpr float FOV_Y = 20.6f * PI / 180;

struct View {
  vec3f eye, right, up, back;  // back: towards the viewer
  float focal, cx, cy;         // in pixels
  vec3f toPoint(const vec3f &p) const { return toDir(p - eye); }
  vec3f toDir(const vec3f &d) const { return {dot(d, right), dot(d, up), dot(d, back)}; }
} view;

// The light comes with the camera: from the upper left, in view space
const vec3f LIGHT = g3::normalize(vec3f{-0.52f, 0.78f, 0.50f});
const vec3f HALF = g3::normalize(LIGHT + vec3f{0, 0, 1});
const vec3f FILL = g3::normalize(vec3f{0.9f, 0.15f, 0.15f});
vec3f upInView, lightInWorld;

void setView(float yaw) {
  const vec3f target = {0, TARGET_HEIGHT, 0};
  view.eye = {CAMERA_DISTANCE * std::sin(yaw), CAMERA_HEIGHT, CAMERA_DISTANCE * std::cos(yaw)};
  view.back = g3::normalize(view.eye - target);
  view.right = {std::cos(yaw), 0, -std::sin(yaw)};
  view.up = cross(view.back, view.right);
  view.focal = (float)screenH * 0.5f / std::tan(FOV_Y * 0.5f);
  view.cx = (float)screenW * 0.5f;
  view.cy = (float)screenH * 0.5f;
  upInView = view.toDir({0, 1, 0});
  lightInWorld = view.right * LIGHT.x + view.up * LIGHT.y + view.back * LIGHT.z;
}

// --- The state of the frame -------------------------------------------------------

float danceTime = 7.8f;    // the moment of the top row
float secondsPerRow = 0;  // how much older each row is than the one above
int bandRows = BAND_ROWS;
bool reflections = true;

// The pose table at the moment of a row: two keys and the weight of the second
struct Moment {
  const dance::Key *a, *b;
  float w;
  vec3f origin(int pose) const {
    return dance::unpack(a->poses[pose].o, b->poses[pose].o, w, 1 / dance::ORIGIN_ONE);
  }
  vec3f axis(int pose) const {
    return dance::unpack(a->poses[pose].axis, b->poses[pose].axis, w, 1 / dance::AXIS_ONE);
  }
};
Moment momentOfRow(float y) {
  float k = (danceTime - secondsPerRow * y) * dance::KEY_RATE;
  k -= dance::KEYS * std::floor(k * (1.0f / dance::KEYS));
  const int i = std::min((int)k, dance::KEYS - 1);
  return {&dance::keys[i], &dance::keys[i + 1], k - (float)i};
}

// --- The studio: backdrop, and the shadows on the floor ------------------------------

// A sheet of paper that runs from the wall down over the floor, in a soft light.
// No picture of it is kept: its brightness is a sum of products of a function of
// the column and one of the row, computed every few pixels of each row and
// dithered in between.
constexpr int BACKDROP_LEVELS = 1020;  // white
constexpr int BACKDROP_ENTRIES = BACKDROP_LEVELS + 48;  // (the dither and the lamp may go above it)
uint16_t *backdropLut = nullptr;
const uint8_t BAYER[4][4] = {{0, 16, 4, 20}, {24, 8, 28, 12}, {6, 22, 2, 18}, {30, 14, 26, 10}};

constexpr int SHADE_STEP = 4;   // pixels between the samples of the shadow
constexpr int LIGHT_STEP = 16;  // and of the light, which changes slowly
constexpr int WIDTH_MAX = 480;  // (and the width is a multiple of LIGHT_STEP)
struct Column {
  float pool, glow, vignette;
};
Column columns[WIDTH_MAX / LIGHT_STEP + 1];

void makeBackdrop() {
  for (int i = 0; i < BACKDROP_ENTRIES; i++) {
    const float l = std::min(1.0f, (float)i / (BACKDROP_LEVELS + 3));
    backdropLut[i] = swapped(l * (0.965f + 0.035f * l), l * (0.95f + 0.03f * l), l * (0.945f - 0.015f * l));
  }
  for (int i = 0; i <= screenW / LIGHT_STEP; i++) {
    const float u = (float)(i * LIGHT_STEP) / (float)screenW - 0.5f;
    const float px = (u + 0.03f) / 0.62f, gx = (u + 0.22f) / 0.5f;
    columns[i] = {std::exp(-px * px * 1.1f) * 0.14f, std::exp(-gx * gx) * 0.07f, 0.28f * 2.2f * u * u};
  }
}

#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("O3")))  // (the rest gains nothing from it but size)
#endif
void drawStudioRow(uint16_t *dst, int y) {
  const uint8_t *bayer = BAYER[y & 3];
  float shade[WIDTH_MAX / SHADE_STEP + 1];
  const int samples = screenW / SHADE_STEP + 1;
  int first = samples, last = -1;

  // Where the row meets the floor
  const float slope = ((float)y + 0.5f - view.cy) / view.focal;
  const float down = -view.back.y - view.up.y * slope;
  const float depth = (down < -1e-3f) ? -view.eye.y / down : 1e9f;
  if (depth < 12.0f) {
    const vec3f c = view.eye + (view.back * -1.0f - view.up * slope) * depth;
    const vec3f away = g3::normalize(vec3f{-view.back.x, 0, -view.back.z});
    const float pxPerM = view.focal / depth, mPerPx = depth / view.focal;
    const Moment m = momentOfRow((float)y + 0.5f);
    const float sx = lightInWorld.x / lightInWorld.y, sz = lightInWorld.z / lightInWorld.y;
    for (int i = 0; i < dance::BLOBS; i++) {
      const dance::Blob &blob = dance::blobs[i];
      vec3f b = m.origin(blob.from);
      if (blob.t > 0) b = b + (m.origin(blob.to) - b) * blob.t;
      if (blob.along > 0) b = b + m.axis(blob.from) * blob.along;
      // The light's shadow, which blurs with the height, and right under the
      // body the one of the studio's diffuse light
      for (int kind = 0; kind < 2; kind++) {
        const float r0 = blob.radius;
        float radius, full;
        vec3f q;
        if (kind == 0) {
          q = {b.x - sx * b.y - c.x, 0, b.z - sz * b.y - c.z};
          radius = r0 * 1.25f + b.y * 0.16f;
          full = 2.6f;
        } else {
          if (b.y > 0.5f) continue;
          q = {b.x - c.x, 0, b.z - c.z};
          radius = r0 * 1.3f + b.y * 0.5f;
          full = 2.4f;
        }
        const float dz = q.x * away.x + q.z * away.z, rr = radius * radius;
        const float rest = rr - dz * dz;
        if (rest <= 0) continue;
        const float half = std::sqrt(rest) * pxPerM, px = view.cx + dot(q, view.right) * pxPerM;
        const int i0 = std::max(0, (int)std::ceil((px - half) * (1.0f / SHADE_STEP)));
        const int i1 = std::min(samples - 1, (int)std::floor((px + half) * (1.0f / SHADE_STEP)));
        if (i0 > i1) continue;
        if (last < 0) std::memset(shade, 0, sizeof(shade));
        first = std::min(first, i0);
        last = std::max(last, i1);
        const float k = 1.0f / rr;
        const float strength = full * r0 * r0 * k, s = mPerPx * mPerPx * k, base = rest * k;
        for (int j = i0; j <= i1; j++) {
          const float d = (float)(j * SHADE_STEP) - px;
          const float f = base - d * d * s;
          if (f > 0) shade[j] += f * f * strength;
        }
      }
    }
  }

  const float v = (float)y / (float)screenH;
  const float py = (v - 0.80f) / 0.34f, gy = (v - 0.25f) / 0.5f;
  const float pool = std::exp(-py * py * 1.1f), glow = std::exp(-gy * gy);
  const float wall = 0.60f + 0.20f * g3::smoothstep(0.0f, 0.75f, v);
  const float vignette = 1 - 0.28f * 0.9f * (v - 0.5f) * (v - 0.5f);
  const auto lightAt = [&](int i) {
    const Column &c = columns[i];
    return (wall + pool * c.pool + glow * c.glow) * (vignette - c.vignette) * (BACKDROP_LEVELS * 65536.0f);
  };
  const uint16_t *lut = backdropLut;
  const auto run = [&](uint16_t *p, int32_t from, int32_t to, int pixels) {
    const int32_t dl = (to - from) / pixels;
    for (int k = 0; k < pixels; k += 4, from += dl * 4) {
      p[k] = lut[(from >> 16) + bayer[0]];
      p[k + 1] = lut[((from + dl) >> 16) + bayer[1]];
      p[k + 2] = lut[((from + dl * 2) >> 16) + bayer[2]];
      p[k + 3] = lut[((from + dl * 3) >> 16) + bayer[3]];
    }
  };
  constexpr int SHADES = LIGHT_STEP / SHADE_STEP;
  const auto shaded = [&](int i, float light) {
    return (int32_t)((i < first || i > last) ? light : light * (0.24f + 0.76f / (1 + shade[i])));
  };
  float light0 = lightAt(0);
  for (int i = 0; i < screenW / LIGHT_STEP; i++, dst += LIGHT_STEP) {
    const float light1 = lightAt(i + 1);
    const int j = i * SHADES;
    if (j > last || j + SHADES < first) {
      run(dst, (int32_t)light0, (int32_t)light1, LIGHT_STEP);
    } else {
      const float change = (light1 - light0) * (1.0f / SHADES);
      int32_t l0 = shaded(j, light0);
      for (int k = 0; k < SHADES; k++) {
        const int32_t l1 = shaded(j + k + 1, light0 + change * (float)(k + 1));
        run(dst + k * SHADE_STEP, l0, l1, SHADE_STEP);
        l0 = l1;
      }
    }
    light0 = light1;
  }
}

// How far from the band's moment a vertex may be moved, in seconds
constexpr float SHEAR_MAX = 0.5f;

// --- The dancers, in a band of rows -----------------------------------------------------

struct Frame3 {
  vec3f o, x, y, z;  // y: the axis of the part
};

float spreadOf(const Frame3 &d, const dance::Shape &sh, const vec3f &centre, float inv) {
  if (secondsPerRow == 0) return 1;
  float k = 1;
  for (int i = 0; i < 2; i++) {
    const vec3f v = d.o + d.y * sh.s[i ? sh.stations - 1 : 0];
    k = std::max(k, 1 - secondsPerRow * view.focal * inv * (v.y + centre.y * inv * v.z));
  }
  return std::min(k * 1.1f, 6.0f);
}

// The rings of one part that can reach the rows [top, bottom) of the band, as
// triangles in view space.
// p: where the part is at the moment of the band's middle row; d: how that
// changes per second
void putPart(Worker &w, int part, const Frame3 &p, const Frame3 &d, float top, float bottom, bool mirrored,
             float floorHeight, float floorSlope, const vec3f &partner) {
  const dance::Shape &sh = dance::shapes[part];
  const int fig = part / dance::PARTS_PER_FIGURE;
  const int seg = sh.segments;
  const float middle = (top + bottom) * 0.5f;
  const float focal = view.focal;

  // How far a ring of radius 1 reaches up and down on the screen: the part of
  // the screen's vertical that lies in the plane of the ring
  const vec3f centre = p.o + p.y * (sh.s[0] + sh.length * 0.5f);
  const float inv = 1.0f / -centre.z;
  const float wz = centre.y * inv;
  const float along = p.y.y + p.y.z * wz;
  const float reach = focal * inv * 1.03f * std::sqrt(std::max(0.0f, 1 + wz * wz - along * along)) *
                      std::max(sh.kx, sh.kz);

  float sy[dance::STATIONS_MAX];
  for (int i = 0; i < sh.stations; i++) {
    const float py = p.o.y + p.y.y * sh.s[i], pz = p.o.z + p.y.z * sh.s[i];
    sy[i] = view.cy + focal * py / pz;  // (pz is negative)
  }

  // A part that moves up while the time goes back down the screen is squeezed
  // towards the band's middle by the move below: look so much further for it
  const float spread = spreadOf(d, sh, centre, inv);

  // Dark where it faces the partner from close by
  const vec3f toPartner = partner - centre;
  const float pd = length(toPartner) + 1e-4f;
  const vec3f pn = toPartner * (1 / pd);
  const float occlusion = 0.42f * std::clamp((0.62f - pd) * 2.4f, 0.0f, 1.0f);

  const float uScale = PI * sh.rMax * 190.0f * TEX / 64 / (float)seg;
  const float uOffset = (float)(part * 37 % TEX), vOffset = (float)(part * 59 % TEX);

  // A ring: first its points on the screen, which decide about the quads; only
  // the vertices of quads that are seen are lit and handed to the renderer
  struct Ring {
    vec3f q[dance::SEGMENTS_MAX + 1];
    float x[dance::SEGMENTS_MAX + 1], y[dance::SEGMENTS_MAX + 1];
    int16_t index[dance::SEGMENTS_MAX + 1];  // in the vertex buffer, or -1
    float s, nr, na;
  };
  Ring rings[2];

  // From the axis to the outline where the radius is 1, and its change
  vec3f out[dance::SEGMENTS_MAX], dOut[dance::SEGMENTS_MAX];
  bool outlined = false;

  const auto placeRing = [&](Ring &g, int i, float t) {
    if (!outlined) {
      outlined = true;
      for (int j = 0; j < seg; j++) {
        out[j] = p.x * sh.cx[j] + p.z * sh.cz[j];
        if (secondsPerRow != 0) dOut[j] = d.x * sh.cx[j] + d.z * sh.cz[j];
      }
    }
    const float s = sh.s[i] + (sh.s[i + 1] - sh.s[i]) * t;
    const float r = sh.r[i] + (sh.r[i + 1] - sh.r[i]) * t;
    g.s = s;
    g.nr = sh.nr[i] + (sh.nr[i + 1] - sh.nr[i]) * t;
    g.na = sh.na[i] + (sh.na[i + 1] - sh.na[i]) * t;
    const vec3f c = p.o + p.y * s, dc = d.o + d.y * s;
    for (int j = 0; j < seg; j++) {
      vec3f q = c + out[j] * r;
      // (the depth hardly differs from that of the middle: a series instead of
      // the division 1 / -q.z)
      float e = (q.z - centre.z) * inv;
      float iz = inv * (1 + e + e * e);
      float y = view.cy - focal * q.y * iz;
      if (secondsPerRow != 0) {
        // To the moment of the row it lies on: sy(t) = y + rate (t - t0) and
        // t - t0 = -secondsPerRow (sy(t) - middle)
        const vec3f dq = dc + dOut[j] * r;
        const float rate = -focal * iz * (dq.y + q.y * iz * dq.z);
        const float k = std::max(0.35f, 1 + secondsPerRow * rate);
        const float dt = std::clamp(-secondsPerRow * (y - middle) / k, -SHEAR_MAX, SHEAR_MAX);
        q = q + dq * dt;
        e = (q.z - centre.z) * inv;
        iz = inv * (1 + e * (1 + e * (1 + e)));
        y = view.cy - focal * q.y * iz;
      }
      g.q[j] = q;
      g.x[j] = view.cx + focal * q.x * iz;
      g.y[j] = y;
      g.index[j] = -1;
    }
    g.q[seg] = g.q[0], g.x[seg] = g.x[0], g.y[seg] = g.y[0], g.index[seg] = -1;
  };

  const auto vertexOf = [&](Ring &g, int j) -> uint16_t {
    if (g.index[j] >= 0) return (uint16_t)g.index[j];
    g.index[j] = (int16_t)w.vertexCount;
    g3::Vertex *v = w.vertices + w.vertexCount++;
    const vec3f n = p.y * g.na + p.x * (g.nr * sh.nx[j]) + p.z * (g.nr * sh.nz[j]);
    const float diffuse = std::max(0.0f, dot(n, LIGHT) * 0.85f + 0.15f);
    const float sky = 0.5f + 0.5f * dot(n, upInView);
    const float fill = std::max(0.0f, dot(n, FILL));
    float light = 0.16f + 0.24f * sky + 0.60f * diffuse + 0.14f * fill * fill;
    light *= 1 - occlusion * std::max(0.0f, dot(n, pn));
    float h = std::max(0.0f, dot(n, HALF));
    h *= h, h *= h, h *= h, h *= h;
    const float level = std::min(1.0f, light) * LIGHT_FULL + h * h * 64;
    uint32_t alpha = 255;
    if (mirrored) {
      const float fade = std::max(0.0f, 1 - (floorHeight + floorSlope * g.s) * 1.25f);
      alpha = (uint32_t)(fade * fade * 88);
    }
    v->position = g.q[j];
    v->normal = n;
    v->uv = {uOffset + uScale * (float)(j <= seg / 2 ? j : seg - j), vOffset + g.s * (150.0f * TEX / 128)};
    v->color = g2::makeColor((uint8_t)std::min(255.0f, level), 0, (uint8_t)alpha);
    return (uint16_t)g.index[j];
  };

  int ready = -1;  // the station whose ring is in rings[0]
  for (int i = 0; i + 1 < sh.stations; i++) {
    const float e = reach * std::max(sh.r[i], sh.r[i + 1]) + 2.5f;
    const float wide = ((bottom - top) * 0.5f + e) * spread;
    const float lo = middle - wide, hi = middle + wide;
    const float y0 = sy[i], y1 = sy[i + 1];
    if ((y0 < lo && y1 < lo) || (y0 > hi && y1 > hi)) continue;
    // Only as much of the segment as the band can see
    float t0 = 0, t1 = 1;
    const float dy = y1 - y0;
    if (std::fabs(dy) > 1.0f) {
      const float a = (lo - y0) / dy, b = (hi - y0) / dy;
      t0 = std::max(0.0f, std::min(a, b));
      t1 = std::min(1.0f, std::max(a, b));
      if (t1 <= t0) continue;
    }
    if (w.vertexCount + 2 * (seg + 1) > VERTICES_MAX || w.indexCount[fig] + 6 * seg > INDICES_MAX) {
      w.dropped++;
      return;
    }
    if (ready != i || t0 > 0) placeRing(rings[0], i, t0);
    placeRing(rings[1], i, t1);
    Ring &a = rings[0], &b = rings[1];
    uint16_t *idx = w.indices[fig] + w.indexCount[fig];
    int n = 0;
    const float sign = mirrored ? -1.0f : 1.0f;
    const auto putTriangle = [&](Ring &r0, int j0, Ring &r1, int j1, Ring &r2, int j2) {
      const float ya = r0.y[j0], yb = r1.y[j1], yc = r2.y[j2];
      if ((ya < top && yb < top && yc < top) || (ya > bottom && yb > bottom && yc > bottom)) return;
      const float xa = r0.x[j0], xb = r1.x[j1], xc = r2.x[j2];
      // (y points down: counterclockwise is negative)
      if (((xb - xa) * (yc - ya) - (xc - xa) * (yb - ya)) * sign >= 0) return;
      const uint16_t i0 = vertexOf(r0, j0), i1 = vertexOf(r1, j1), i2 = vertexOf(r2, j2);
      idx[n++] = i0;
      idx[n++] = mirrored ? i2 : i1;
      idx[n++] = mirrored ? i1 : i2;
    };
    for (int j = 0; j < seg; j++) {
      putTriangle(a, j, b, j, b, j + 1);
      putTriangle(a, j, b, j + 1, a, j + 1);
    }
    w.indexCount[fig] += n;
    ready = -1;
    if (t1 >= 1) {
      std::swap(rings[0], rings[1]);
      ready = i + 1;
    }
  }
}

void buildBand(Worker &w, int y0, int y1) {
  w.vertexCount = 0;
  w.indexCount[0] = w.indexCount[1] = 0;
  const float top = (float)y0, bottom = (float)y1, middle = (top + bottom) * 0.5f;
  const Moment m = momentOfRow(middle);

  vec3f origins[dance::POSES], axes[dance::POSES];
  for (int i = 0; i < dance::POSES; i++) origins[i] = m.origin(i), axes[i] = m.axis(i);
  // The chests, for the shade between the two
  vec3f chest[dance::FIGURES];
  for (int f = 0; f < dance::FIGURES; f++) {
    const int i = f * dance::POSES_PER_FIGURE + dance::POSE_CHEST;
    chest[f] = view.toPoint(origins[i] + axes[i] * 0.15f);
  }

  for (int mirror = 0; mirror < 2; mirror++) {
    if (mirror && (!reflections || bottom < (float)screenH * 0.72f)) break;
    for (int i = 0; i < dance::PARTS; i++) {
      const int figure = i / dance::PARTS_PER_FIGURE;
      const int pose = figure * dance::POSES_PER_FIGURE + dance::POSE_OF_PART[i % dance::PARTS_PER_FIGURE];
      vec3f o = origins[pose], axis = axes[pose];
      // (what is far above the floor is not seen in it)
      if (mirror && o.y > 0.9f) continue;
      const dance::Shape &sh = dance::shapes[i];
      const float height = o.y, slope = axis.y;
      if (mirror) o.y = -o.y, axis.y = -axis.y;
      Frame3 v;
      v.o = view.toPoint(o);
      v.y = view.toDir(axis);
      // Anywhere near the band?
      const vec3f c = v.o + v.y * (sh.s[0] + sh.length * 0.5f);
      const float scale = view.focal / -c.z;
      const float sy = view.cy - c.y * scale;
      const float radius = (std::fabs(v.y.y) * sh.length * 0.5f + sh.length * 0.05f + sh.rMax) * scale * 1.05f + 3;
      const dance::Pose &a = m.a->poses[pose], &b = m.b->poses[pose];
      constexpr float ORIGIN_RATE = dance::KEY_RATE / dance::ORIGIN_ONE, AXIS_RATE = dance::KEY_RATE / dance::AXIS_ONE;
      if (sy + radius < top || sy - radius > bottom) {
        // Nor moving towards it?
        const float away = std::fabs(sy - middle) - radius - (bottom - top) * 0.5f;
        const float rate = (float)std::abs(b.o[1] - a.o[1]) * ORIGIN_RATE +
                           (float)std::abs(b.axis[1] - a.axis[1]) * AXIS_RATE * sh.length;
        if (away > std::fabs(secondsPerRow) * rate * scale * (radius + bottom - top)) continue;
      }

      const auto change = [](const int16_t *from, const int16_t *to, float rate) {
        return vec3f{(float)(to[0] - from[0]), (float)(to[1] - from[1]), (float)(to[2] - from[2])} * rate;
      };
      vec3f side = dance::unpack(a.side, b.side, m.w, 1 / dance::AXIS_ONE);
      vec3f dO = change(a.o, b.o, ORIGIN_RATE), dA = change(a.axis, b.axis, AXIS_RATE),
            dS = change(a.side, b.side, AXIS_RATE);
      if (mirror) side.y = -side.y, dO.y = -dO.y, dA.y = -dA.y, dS.y = -dS.y;
      v.x = view.toDir(side);
      v.z = cross(v.x, v.y);
      Frame3 d;
      d.o = view.toDir(dO);
      d.y = view.toDir(dA);
      d.x = view.toDir(dS);
      d.z = cross(d.x, v.y) + cross(v.x, d.y);
      if (mirror) {
        // The third vector of a mirrored frame points the other way
        v.z = v.z * -1.0f;
        d.z = d.z * -1.0f;
      }
      putPart(w, i, v, d, top, bottom, mirror != 0, height, slope, chest[1 - figure]);
    }
  }
}

void drawBand(Worker &w, int y0, int y1, const g2::Surface &dst, int dstY) {
  const int64_t t0 = now();
  buildBand(w, y0, y1);
  const int64_t t1 = now();
  g3::Graphics3D &g = w.g3d;
  g.setBuildRows(y0, y1 - y0);
  g.beginScene();
  g3::VertexBuffer vb = {(uint16_t)w.vertexCount, w.vertices};
  for (int f = 0; f < dance::FIGURES; f++) {
    if (!w.indexCount[f]) continue;
    g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)w.indexCount[f], &vb, w.indices[f], &materials[f]};
    g.putPrimitive(prim);
  }
  g.endScene();
  g.beginRender();
  const int64_t t2 = now();
  g.render(0, (int16_t)y0, (int16_t)screenW, (int16_t)(y1 - y0), dst, 0, (int16_t)dstY);
  g.endRender();
  w.us[1] += t1 - t0, w.us[2] += t2 - t1, w.us[3] += now() - t2;

  const g3::Stats st = g.getStats();
  w.bands++;
  w.triangles += st.triCount;
  w.trianglesMax = std::max(w.trianglesMax, st.triCount);
  w.verticesMax = std::max(w.verticesMax, w.vertexCount);
  w.spansMax = std::max(w.spansMax, st.spanPeak);
  w.arenaMax = std::max(w.arenaMax, st.arenaUsed);
  w.dropped += st.triDropped + st.spanDropped + st.badIndices;
}

// --- The show ------------------------------------------------------------------------------

// Seconds from the top of the screen to its bottom, the speed of the dance
// and that of the camera (radians per second), by the time of the show
struct Cue {
  float at, span, speed, orbit;
};
// The dance stands still for 12 of the 69.6 seconds, and the rest is four times
// its loop: every round of the show meets the same steps. It stops at 1.7 s of
// the loop, when her turn under the arm, with the two further apart, is where
// the hips and the legs are: the double helix opens widest.
constexpr float SHOW_BEGINS = 7.8f;  // in the loop of the dance
const Cue SHOW[] = {
    {0, 0, 1, 0},          {5, 0, 1, 0},           // as you would see them
    {9.5f, 2.6f, 1, 0},    {14, 2.6f, 1, 0},       // the feet lag half a turn behind
    {18, 5.2f, 1, 0},      {23.5f, 5.2f, 1, 0},    // a whole turn: wrung out
    {30, 13.0f, 1, 0},     {36.1f, 13.0f, 1, 0},   // a braid
    {38.1f, 13.0f, 0, 0},  {40, 13.0f, 0, 0.9f},   // held still and walked around:
    {46, 13.0f, 0, 0.9f},  {48.1f, 13.0f, 0, 0},   // time has become a sculpture
    {50.1f, 13.0f, 1, 0},  {57.5f, -5.2f, 1, 0},   // now the feet are ahead of the heads
    {64.5f, -5.2f, 1, 0},  {69.6f, 0, 1, 0},
};
constexpr int CUES = sizeof(SHOW) / sizeof(SHOW[0]);

float showTime = 0, span = 0, speed = 1, orbit = 0, yaw = 0;
bool manual = false;       // the finger or the console has taken over
float manualFor = 0;       // seconds left of that; negative: until "auto"
float fixedSpan = 0, fixedSpeed = 1, fixedOrbit = 0;
int fixedBand = 0;
float lastTime = 0, nextStatsAt = 5;
Pointer previous = {};
float touchMoved = 0;

char caption[64] = "";
struct Tick {
  float y;
  char label[12];
};
Tick ticks[24];
int tickCount = 0;

void step(float dt) {
  if (manual) {
    span += (fixedSpan - span) * std::min(1.0f, dt * 8);
    speed += (fixedSpeed - speed) * std::min(1.0f, dt * 5);
    orbit = fixedOrbit;
    if (manualFor > 0) {
      manualFor -= dt;
      if (manualFor <= 0) {
        // The show begins again with the loop of the dance
        manual = false;
        showTime = danceTime - SHOW_BEGINS - dance::LOOP;
        if (showTime < -dance::LOOP) showTime += dance::LOOP;
      }
    }
  } else {
    showTime += dt;
    if (showTime >= SHOW[CUES - 1].at) showTime -= SHOW[CUES - 1].at;
    int i = 0;
    while (i + 2 < CUES && showTime >= SHOW[i + 1].at) i++;
    const Cue &a = SHOW[i], &b = SHOW[i + 1];
    const float k = g3::smoothstep(a.at, b.at, showTime);
    const float s = a.span + (b.span - a.span) * k;
    // (it may come from where a finger left it)
    span += (s - span) * std::min(1.0f, dt * 6);
    speed = a.speed + (b.speed - a.speed) * k;
    orbit = a.orbit + (b.orbit - a.orbit) * k;
  }
  danceTime += speed * dt;
  danceTime -= dance::LOOP * std::floor(danceTime / dance::LOOP);
  yaw += orbit * dt;
  yaw -= 2 * PI * std::floor(yaw / (2 * PI));
}

void touch(const Pointer &p) {
  if (p.down && !previous.down) {
    touchMoved = 0;
    if (!manual) fixedSpan = span, fixedSpeed = 1, fixedOrbit = 0;
    std::printf("app: touch at (%d, %d)\n", p.x, p.y);
  } else if (p.down) {
    // (as if the screen had 480 rows)
    const float unit = 480.0f / (float)screenH;
    const float dx = (float)(p.x - previous.x) * unit, dy = (float)(p.y - previous.y) * unit;
    touchMoved += std::fabs(dx) + std::fabs(dy);
    if (touchMoved > 8) {
      manual = true;
      fixedSpan = std::clamp(fixedSpan + dy * 0.03f, -dance::LOOP, dance::LOOP);
      yaw -= dx * 0.01f;
    }
  } else if (previous.down && touchMoved <= 8) {
    // A tap stops the time, another one lets it go on
    manual = true;
    fixedSpeed = (fixedSpeed > 0.5f) ? 0.0f : 1.0f;
  }
  if (p.down || previous.down) manualFor = 12;
  previous = p;
}

void command(const char *line) {
  float v = 0;
  if (std::sscanf(line, "span %f", &v) == 1) fixedSpan = v, manual = true, manualFor = -1;
  else if (std::sscanf(line, "speed %f", &v) == 1) fixedSpeed = v, manual = true, manualFor = -1;
  else if (std::sscanf(line, "orbit %f", &v) == 1) fixedOrbit = v, manual = true, manualFor = -1;
  else if (std::sscanf(line, "yaw %f", &v) == 1) yaw = v;
  else if (std::sscanf(line, "time %f", &v) == 1) danceTime = v;
  else if (std::sscanf(line, "show %f", &v) == 1) showTime = v, manual = false;
  else if (std::sscanf(line, "band %f", &v) == 1) fixedBand = (int)v;
  else if (std::sscanf(line, "mirror %f", &v) == 1) reflections = v != 0;
  else if (!std::strcmp(line, "auto")) manual = false;
  else std::printf("app: span|speed|orbit|yaw|time|show|band|mirror N, auto\n");
}

int frames = 0;
void report() {
  long tri = 0;
  int64_t us[4] = {};
  int bands = 0, triMax = 0, verts = 0, spans = 0, dropped = 0;
  size_t arena = 0;
  for (Worker &w : workers) {
    tri += w.triangles, bands += w.bands, dropped += w.dropped;
    triMax = std::max(triMax, w.trianglesMax);
    verts = std::max(verts, w.verticesMax);
    spans = std::max(spans, w.spansMax);
    arena = std::max(arena, w.arenaMax), w.arenaMax = 0;
    for (int i = 0; i < 4; i++) us[i] += w.us[i], w.us[i] = 0;
    w.triangles = 0;
    w.bands = w.trianglesMax = w.verticesMax = w.spansMax = w.dropped = 0;
  }
  std::printf("app: show %.1f span %.2f s, bands of %d rows, %ld triangles/band (max %d), vertices max %d, "
              "spans max %d, arena max %u of %u, dropped %d\n",
              (double)showTime, (double)span, bandRows, bands ? tri / bands : 0, triMax, verts, spans,
              (unsigned)arena, (unsigned)ARENA3D_BYTES, dropped);
  const int f = std::max(1, frames);
  std::printf("app: ms/frame of both cores: studio %.1f, geometry %.1f, scene %.1f, pixels %.1f\n",
              (double)us[0] / f / 1000, (double)us[1] / f / 1000, (double)us[2] / f / 1000, (double)us[3] / f / 1000);
  frames = 0;
}

// The scale of time at the left edge, and the words below
void layoutScale() {
  tickCount = 0;
  const float perRow = std::fabs(secondsPerRow);
  if (perRow * (float)screenH > 0.3f) {
    const float whole = perRow * (float)screenH;
    const float every = whole > 10 ? 2.0f : (whole > 4 ? 1.0f : 0.5f);
    for (int i = 1; i < 24; i++) {
      const float y = (float)i * every / perRow;
      if (y > (float)screenH * 0.93f) break;
      Tick &t = ticks[tickCount++];
      t.y = y;
      const float s = (float)i * every * (secondsPerRow > 0 ? -1.0f : 1.0f);
      std::snprintf(t.label, sizeof(t.label), every < 1 ? "%+.1f s" : "%+.0f s", (double)s);
    }
  }
  if (std::fabs(span) < 0.05f) {
    std::snprintf(caption, sizeof(caption), "1 frame = 1 moment");
  } else {
    std::snprintf(caption, sizeof(caption), "1 frame = %d moments", screenH);
  }
}

}  // namespace

void setup(int width, int height) {
  screenW = width;
  screenH = height;
  bool ok = true;
  // First what is read for every pixel
  grain = (uint8_t *)platform::alloc(TEX * TEX, platform::Memory::FAST);
  backdropLut = (uint16_t *)platform::alloc(BACKDROP_ENTRIES * 2, platform::Memory::FAST);
  for (Wood &w : woods) {
    w.lut = (uint16_t *)platform::alloc(LIGHTS * TONES * 2, platform::Memory::FAST);
    ok = ok && w.lut;
  }
  for (Worker &w : workers) {
    w.arena = platform::alloc(ARENA3D_BYTES, platform::Memory::FAST);
    w.vertices = (g3::Vertex *)platform::alloc(VERTICES_MAX * sizeof(g3::Vertex), platform::Memory::FAST);
    ok = ok && w.arena && w.vertices;
    for (uint16_t *&p : w.indices) {
      p = (uint16_t *)platform::alloc(INDICES_MAX * sizeof(uint16_t), platform::Memory::FAST);
      ok = ok && p;
    }
    if (!ok) break;
    g3::Config cfg = g3::defaultConfig((int16_t)width, (int16_t)height, w.arena, ARENA3D_BYTES);
    cfg.spanCapacity = SPAN_CAPACITY;
    w.g3d.init(cfg);
    w.g3d.setPerspectiveProjection(FOV_Y, (float)width / (float)height, 1.0f, 20.0f);
    w.g3d.disableClear();
  }
  if (!ok || !grain || !backdropLut || width > WIDTH_MAX || width % LIGHT_STEP) {
    std::printf("app: out of memory\n");
    screenW = 0;
    return;
  }
  for (int f = 0; f < dance::FIGURES; f++) {
    shaders[f].user = &woods[f];
    shaders[f].flags = g3::ShaderFlags::UV;
    materials[f] = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0, g3::MaterialFlags::VERTEX_COLOR};
    materials[f].shader = &shaders[f];
  }
  makeWood();
  makeBackdrop();
  dance::init();
  hooks.command = command;
}

void update(const Frame &frame) {
  if (!screenW) return;
  touch(frame.pointer);
  float dt = frame.time - lastTime;
  lastTime = frame.time;
  // (the preview may jump to a moment: in steps, as the show would get there)
  while (dt > 0) {
    step(std::min(dt, 0.05f));
    dt -= 0.05f;
  }
  secondsPerRow = span / (float)screenH;
  if (std::fabs(span) < 0.02f) secondsPerRow = 0;
  bandRows = fixedBand > 0 ? std::min(fixedBand, STRIP_ROWS) : BAND_ROWS;
  setView(yaw);
  layoutScale();
  frames++;
  if (frame.time >= nextStatsAt) {
    nextStatsAt = frame.time + 5;
    report();
  }
}

void draw(g2::Graphics2D &g, int y, int rows, int core) {
  if (!screenW) return;
  const g2::Surface &dst = g.target();
  const int64_t t0 = now();
  for (int i = 0; i < rows; i++) drawStudioRow((uint16_t *)dst.linePtr(i), y + i);
  workers[core].us[0] += now() - t0;
  // The legs and feet move fastest up and down, which needs shorter bands where the
  // time runs fast down the screen
  int band = bandRows;
  if (!fixedBand && std::fabs(span) > 4 && y >= screenH * 9 / 16 && y < screenH * 9 / 10) band = BAND_ROWS / 2;
  for (int i = 0; i < rows; i += band) {
    drawBand(workers[core], y + i, y + std::min(rows, i + band), dst, i);
  }

  const bool large = screenH >= 400;
  const int left = large ? 14 : 6, textX = large ? 28 : 15, tick = large ? 9 : 5, textH = large ? 18 : 11;
  const g2::Color ink = g2::makeColor(48, 42, 38);
  if (large) g.setFont(&g2::DejaVuSans16);
  else g.setFont(&g2::ShapoSansP_s12c09a01w02);
  g.setTextColor(ink);
  g.setTextAlign(g2::TextAlign::LEFT);
  g.fillRect(left, 0, 1, screenH, g2::makeColor(48, 42, 38, 90));
  for (int i = 0; i < tickCount; i++) {
    const int ty = (int)ticks[i].y;
    if (ty + textH < y || ty - textH >= y + rows) continue;
    g.fillRect(left, ty, tick, 1, ink);
    g.drawString(textX, ty - textH / 2, ticks[i].label);
  }
  if (y < textH + 10) {
    g.fillRect(left, 0, tick, 2, ink);
    g.drawString(textX, 4, "now");
  }
  if (y + rows > screenH - textH - 14) {
    g.setTextAlign(g2::TextAlign::RIGHT);
    g.drawString(screenW - left, screenH - textH - (large ? 10 : 5), caption);
  }
}

}  // namespace app
