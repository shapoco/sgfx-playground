#include "ice.hpp"

#include <cmath>
#include <cstring>

namespace ice {
namespace {
constexpr float TILE = 26.0f;  // meters per repeat of the map
constexpr int MAX_W = 480;
constexpr int CELL = 16;

// The light on the ice, the snow and the shadows are computed once per 2 x 2
// pixels, only the mirror image for each. A row leaves them here for the row
// below it, cell by cell.
struct Light {
  uint32_t stamp[MAX_W / CELL];  // the row (and picture) a cell belongs to
  struct Pair {
    uint32_t light;  // G, R and B 5 bits apart from each other's place in RGB565, with 5 bits of fraction
    uint8_t keep;    // of the mirror image, 0..31
    int8_t shift;    // where it is read, pixels
  } pairs[MAX_W / 2];
};
Light lights[2];
uint16_t mirror[2][MAX_W];
uint8_t litRow[2][MAX_W / 2];

inline float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
inline uint16_t swap16(uint16_t v) { return (uint16_t)(v >> 8 | v << 8); }
// 4 x 4 ordered dither, 0..7 (one step of 5 bits)
const uint8_t DITHER[4][4] = {{0, 4, 1, 5}, {6, 2, 7, 3}, {1, 5, 0, 4}, {7, 3, 6, 2}};

// Light in the shadow: (3 + lit) / 19, 8 bits
const uint8_t SHADE[17] = {40, 54, 67, 81, 94, 108, 121, 135, 148, 162, 175, 189, 202, 216, 229, 243, 255};
const uint8_t KEEP_DITHER[4] = {0, 4, 6, 2};

inline float pool(float x, float z) {
  // light under the canopy, falling off over the ice
  const float r2 = x * x + z * z;
  return 1.0f / (0.55f + r2 * 0.0125f + r2 * r2 * 0.00002f);
}

// What is the same all along a row. The camera never rolls, so along a row the
// point of the ice moves evenly and its distance is constant.
struct Row {
  uint32_t stamp;
  float k, x, z, dx, dz;   // the distance along the view axis; the ice at column 0 and per column
  int refl, detail, mean, bend, level;
  uint32_t du, dv;
};
Row rows[2];

void prepare(const Uniforms &u, int screenY, Row &r) {
  const float sy = (u.cy - ((float)screenY + 0.5f)) / u.focal;
  const float down = clampf(-(u.fwd.y + u.up.y * sy), 1e-4f, 2.0f);
  const float k = r.k = u.eye.y / down;
  const float sx = (1.0f - u.cx) / u.focal;
  r.dx = k * u.right.x / u.focal, r.dz = k * u.right.z / u.focal;
  r.x = u.eye.x + k * (u.fwd.x + u.up.x * sy + u.right.x * sx);
  r.z = u.eye.z + k * (u.fwd.z + u.up.z * sy + u.right.z * sx);
  // How much is mirrored: more towards the horizon
  const float g = 1.0f - clampf(down / std::sqrt(1.0f + sy * sy), 0.0f, 1.0f);
  r.refl = (int)(256.0f * (0.34f + 0.58f * g * g * g));
  // The map fades to its mean where its texels are finer than the pixels
  const float along = k / u.focal * (512.0f / TILE);  // texels per pixel
  r.detail = (int)(256.0f * clampf(3.2f / (along * (1.0f + 0.35f / clampf(down, 0.03f, 1.0f))), 0.0f, 1.0f));
  r.mean = 52 * (256 - r.detail);
  r.bend = (int)(clampf(u.focal * 0.030f, 0.0f, 24.0f) * clampf(14.0f / k, 0.12f, 1.0f) * 256.0f);
  r.level = 0;
  for (float l = along; l > 1.0f && r.level < MIPS - 1; l *= 0.5f) r.level++;
  const float toTexel = 512.0f / TILE * 65536.0f * 2;
  r.du = (uint32_t)(int32_t)clampf(r.dx * toTexel, -2e9f, 2e9f), r.dv = (uint32_t)(int32_t)clampf(r.dz * toTexel, -2e9f, 2e9f);
}

// The place on the map, 9.16 bits
inline uint32_t onMap(float x) {
  x *= 1.0f / TILE;
  x -= (float)(int)x;
  return (uint32_t)(int32_t)(x * (512.0f * 65536.0f));
}

// The cells [c0, c1)
void shine(const Uniforms &u, const g3::SpanArgs &a, Light &out, uint32_t stamp, int c0, int c1) {
  const int x0 = c0 * CELL, count = (c1 - c0) * CELL;
  Row &row = rows[a.ctx & 1];
  if (row.stamp != stamp) prepare(u, a.screenY, row), row.stamp = stamp;
  const float k = row.k, dx = row.dx, dz = row.dz;
  const float px = row.x + dx * (float)x0, pz = row.z + dz * (float)x0;
  const int refl = row.refl, detail = row.detail, mean = row.mean, bend = row.bend;
  const uint16_t *const map = u.maps[row.level];
  const int bits = 9 - row.level, sh = 16 + row.level;
  const uint32_t mask = (1u << bits) - 1, du = row.du, dv = row.dv;
  uint32_t tu = onMap(px), tv = onMap(pz);

  const uint8_t *lit = nullptr;
  if (u.shadow && k < 32.0f) {
    uint8_t *const lits = litRow[a.ctx & 1];
    // (the map's matrix takes pairs of pixels for pixels: Uniforms::shadow)
    g3::SpanArgs whole = a;
    whole.advance(x0 - a.screenX);
    whole.z += whole.dz / 2, whole.dz *= 2;
    whole.screenX = x0 / 2, whole.n = count / 2;
    g3::DepthMapWalker w(*u.shadow, whole, 260, true);
    int l, at = 0;
    while (const int run = w.next(l)) {
      std::memset(lits + at, l, (size_t)run);
      at += run;
    }
    lit = lits;
  }

  // Colors as 0x00RR00BB and 0x00GG
  auto byte = [](float v) { return (uint32_t)(clampf(v, 0.0f, 1.0f) * 255.0f); };
  const uint32_t moonRb = byte(u.moon.x) << 16 | byte(u.moon.z), moonG = byte(u.moon.y);
  const uint32_t lampRb = byte(u.lamp.x) << 16 | byte(u.lamp.z), lampG = byte(u.lamp.y);
  // the light at which red, the strongest, is full
  const float room = 127.0f * (1.0f - clampf(u.moon.x, 0.0f, 1.0f)) / clampf(u.lamp.x, 0.05f, 1.0f);
  const int most = (int)clampf(room, 0.0f, 127.0f);
  float p0 = pool(px, pz);
  for (int i = 0; i < count;) {
    const float p1 = pool(px + dx * (float)(i + CELL), pz + dz * (float)(i + CELL));
    int32_t p = (int32_t)(p0 * 65536.0f);
    const int32_t dp = (int32_t)((p1 - p0) * (65536.0f * 2 / CELL));
    p0 = p1;
    for (const int e = i + CELL; i < e; i += 2) {
      int s = mean >> 8, shift = 0;
      if (detail) {
        const uint32_t x = tu >> sh & mask, y = tv >> sh & mask;
        const uint32_t m = map[(y >> 3) << (bits + 3) | (x >> 3) << 6 | (y & 7) << 3 | (x & 7)];
        tu += du, tv += dv;
        s = (int)((m >> 8) * (uint32_t)detail + (uint32_t)mean) >> 8;  // 0..255
        shift = (((int)(m & 255) - 128) * bend) >> 15;
      }
      int q = p >> 9;  // 1.7 light of the carousel
      p += dp;
      if (lit) q = (q * SHADE[lit[i >> 1]]) >> 8;
      if (q > most) q = most;
      // light on the snow, and a little of it inside the clear ice
      const uint32_t w = (uint32_t)(s > 241 ? 255 : s + 14);
      const uint32_t rb = (((lampRb * (uint32_t)q >> 7) & 0xFF00FFu) + moonRb) * w, g8 = ((lampG * (uint32_t)q >> 7) + moonG) * w;
      // The two never add up to more than full
      const uint32_t keep8 = ((uint32_t)(refl * (270 - s)) >> 8) + KEEP_DITHER[(a.screenY >> 1 & 1) << 1 | (i >> 1 & 1)];
      const uint32_t keep = keep8 > 255 ? 31 : keep8 >> 3;
      const uint32_t full = 960 - 31 * keep, fullG = 1984 - 63 * keep;
      uint32_t r5 = rb >> 22, b5 = (rb & 0xFFFF) >> 6, g6 = g8 >> 5;
      r5 = r5 > full ? full : r5, b5 = b5 > full ? full : b5, g6 = g6 > fullG ? fullG : g6;
      out.pairs[(x0 + i) >> 1] = {g6 << 21 | r5 << 11 | b5, (uint8_t)keep, (int8_t)shift};
    }
  }
}
}  // namespace

void span(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = *(const Uniforms *)a.user;
  if (a.n <= 0 || a.screenX < 0 || a.screenX + a.n > MAX_W) return;
  Light &light = lights[a.ctx & 1];
  const uint32_t stamp = (u.frame << 9 | (uint32_t)a.screenY >> 1) + 1;
  const int end = (a.screenX + a.n - 1) / CELL + 1;
  for (int c = a.screenX / CELL; c < end; c++) {
    if (light.stamp[c] == stamp) continue;
    int e = c;
    while (e < end && light.stamp[e] != stamp) light.stamp[e++] = stamp;
    shine(u, a, light, stamp, c, e);
    c = e;
  }

  uint16_t *const dst = (uint16_t *)a.row + a.x;
  uint16_t *const src = mirror[a.ctx & 1];
  std::memcpy(src, dst, (size_t)a.n * 2);
  uint32_t dither[4];   // of the last bit, in the fractions
  for (int i = 0; i < 4; i++) dither[i] = DITHER[a.screenY & 3][(a.screenX + i) & 3] * (4u << 21 | 4u << 11 | 4u);
  const int last = a.n - 1;
  // One product for the three colors, 0x07E0F81F apart
  auto blend = [](uint32_t c, uint32_t keep, uint32_t light) {
    c = swap16((uint16_t)c);
    const uint32_t sum = (((c | c << 16) & 0x07E0F81Fu) * keep + light) >> 5 & 0x07E0F81Fu;
    return swap16((uint16_t)(sum | sum >> 16));
  };
  auto careful = [&](int i) {
    const Light::Pair &p = light.pairs[(a.screenX + i) >> 1];
    int at = i + p.shift;
    at = at < 0 ? 0 : (at > last ? last : at);
    dst[i] = blend(src[at], p.keep, p.light + dither[i & 3]);
  };
  constexpr int REACH = 26;  // more than any shift
  int i = 0;
  const int head = REACH + (a.screenX & 1), tail = a.n - REACH;
  for (; i < a.n && i < head; i++) careful(i);
  const Light::Pair *p = &light.pairs[(a.screenX + i) >> 1];
  for (; i + 1 < tail; i += 2, p++) {
    const uint16_t *const from = src + i + p->shift;
    const uint32_t keep = p->keep, l = p->light;
    const uint32_t c0 = from[0], c1 = from[1];
    dst[i] = blend(c0, keep, l + dither[i & 3]);
    dst[i + 1] = blend(c1, keep, l + dither[(i + 1) & 3]);
  }
  for (; i < a.n; i++) careful(i);
}

void sky(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const uint16_t *const texels = (const uint16_t *)a.texture->pixels;
  uint16_t *d = (uint16_t *)a.row + a.x;
  const int w = a.log2w, sh = 16 - w;
  const uint32_t mu = (1u << w) - 1, mv = ((1u << a.log2h) - 1) << w;
  uint32_t u = (uint32_t)a.u, v = (uint32_t)a.v;
  const uint32_t du = (uint32_t)a.du, dv = (uint32_t)a.dv;
  auto next = [&] {
    const uint16_t c = texels[((v >> sh) & mv) | ((u >> 16) & mu)];
    u += du, v += dv;
    return c;
  };
  int n = a.n;
  for (; n >= 4; n -= 4, d += 4) d[0] = next(), d[1] = next(), d[2] = next(), d[3] = next();
  while (n-- > 0) *d++ = next();
}
}  // namespace ice
