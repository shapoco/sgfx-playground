#include "core.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace vessel {

namespace {
struct SineTable {
  float v[257];
  SineTable() {
    for (int i = 0; i <= 256; i++) v[i] = std::sin((float)i * (2 * PI / 256));
  }
};
SineTable sine;
}  // namespace

float sinT(float turns) {
  const float x = (turns - (float)g3::floorInt(turns)) * 256;
  const int i = (int)x & 255;
  return sine.v[i] + (sine.v[i + 1] - sine.v[i]) * (x - (float)(int)x);
}

// ---------------------------------------------------------------------------

void *Pool::takeBytes(size_t bytes) {
  bytes = (bytes + 15) & ~(size_t)15;
  Block *best = nullptr;
  for (int i = 0; i < count_; i++) {
    Block &b = blocks_[i];
    if (b.size - b.used < bytes) continue;
    if (!best || b.size - b.used < best->size - best->used) best = &b;
  }
  if (!best) {
    std::printf("vessel: %u bytes do not fit\n", (unsigned)bytes);
    return nullptr;
  }
  void *p = best->mem + best->used;
  best->used += bytes;
  return p;
}

void *Pool::takeLargest(size_t most, size_t &bytes) {
  Block *best = &blocks_[0];
  for (int i = 1; i < count_; i++) {
    if (blocks_[i].size - blocks_[i].used > best->size - best->used) best = &blocks_[i];
  }
  bytes = std::min(best->size - best->used, most) & ~(size_t)15;
  void *p = best->mem + best->used;
  best->used += bytes;
  return p;
}

size_t Pool::left() const {
  size_t n = 0;
  for (int i = 0; i < count_; i++) n += blocks_[i].size - blocks_[i].used;
  return n;
}

// ---------------------------------------------------------------------------

void Palette::set(const Stop *stops, int n, float gain, float white) {
  static const float DITHER[4] = {0.125f, 0.625f, 0.875f, 0.375f};
  int s = 0;
  for (int i = 0; i < 256; i++) {
    const float x = (float)i / 255;
    while (s < n - 2 && x > stops[s + 1].at) s++;
    const Stop &a = stops[s], &b = stops[s + 1];
    const float k = clamp01((x - a.at) / (b.at - a.at));
    float r = mix(a.r, b.r, k) * gain, g = mix(a.g, b.g, k) * gain, l = mix(a.b, b.b, k) * gain;
    r = clamp01(r + (1 - r) * white), g = clamp01(g + (1 - g) * white), l = clamp01(l + (1 - l) * white);
    for (int p = 0; p < 4; p++) {
      const int qr = std::min(31, (int)(r * 31 + DITHER[p])), qg = std::min(63, (int)(g * 63 + DITHER[p])),
                qb = std::min(31, (int)(l * 31 + DITHER[p]));
      c[p][i] = g2::bswap16((uint16_t)(qr << 11 | qg << 5 | qb));
    }
  }
}

void mixStops(const Stop *a, const Stop *b, int n, float t, Stop *out) {
  for (int i = 0; i < n; i++) {
    out[i] = {mix(a[i].at, b[i].at, t), mix(a[i].r, b[i].r, t), mix(a[i].g, b[i].g, t), mix(a[i].b, b[i].b, t)};
  }
}

// ---------------------------------------------------------------------------
// Shaders

// Both write two pixels at a time, one from each of the two phases of the
// dither that a row has
VESSEL_HOT void reliefSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Relief &m = *(const Relief *)a.user;
  const uint16_t *const map = m.map;
  const uint16_t *lut0 = m.palette->c[(a.screenY & 1) * 3], *lut1 = m.palette->c[2 - (a.screenY & 1)];
  if (a.screenX & 1) std::swap(lut0, lut1);
  uint16_t *out = (uint16_t *)a.row + a.x;
  uint32_t u = (uint32_t)a.u, v = (uint32_t)a.v;
  const uint32_t du = (uint32_t)a.du, dv = (uint32_t)a.dv;
  const int depth = m.depth;
  // The light is held for four pixels
  int n = a.n;
  for (int k = 0; n > 0; k += 4, n -= 4) {
    const int r = (((a.r + a.dr * k) >> 16) - 128) * depth >> 4, g = (((a.g + a.dg * k) >> 16) - 128) * depth >> 4,
              b = (a.b + a.db * k) >> 16;
    const int base = b * 48 - (r + g) * 16;
    auto pixel = [&](const uint16_t *lut) __attribute__((always_inline)) {
      const uint32_t t = map[((v >> (16 - RELIEF_LOG2)) & ((RELIEF_N - 1) << RELIEF_LOG2)) | ((u >> 16) & (RELIEF_N - 1))];
      int l = (base + b * (int)((t >> 8) & 0xFC) + (int)(t & 31) * r + (int)((t >> 5) & 31) * g) >> 8;
      if ((unsigned)l > 255) l = l < 0 ? 0 : 255;
      *out++ = lut[l];
      u += du, v += dv;
    };
    pixel(lut0);
    if (n < 2) break;
    pixel(lut1);
    if (n < 3) break;
    pixel(lut0);
    if (n < 4) break;
    pixel(lut1);
  }
}

VESSEL_HOT void lightMapSpan(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const LightMap &m = *(const LightMap *)a.user;
  const int L = m.log2w;
  const uint32_t maskX = (1u << L) - 1, maskY = (1u << m.log2h) - 1;
  const uint8_t *const map = m.map;
  const uint16_t *const detail = m.detail;
  const uint16_t *lut0 = m.palette->c[(a.screenY & 1) * 3], *lut1 = m.palette->c[2 - (a.screenY & 1)];
  if (a.screenX & 1) std::swap(lut0, lut1);
  uint16_t *out = (uint16_t *)a.row + a.x;
  uint32_t u = (uint32_t)a.u, v = (uint32_t)a.v;
  const uint32_t du = (uint32_t)a.du, dv = (uint32_t)a.dv;
  auto light = [&]() __attribute__((always_inline)) {
    const uint32_t x = (u >> 16) & maskX, y = (v >> 16) & maskY;
    const uint32_t x1 = (x + 1) & maskX;
    const uint8_t *const p = map + (y << L), *const q = map + (((y + 1) & maskY) << L);
    const int fu = (u >> 12) & 15, fv = (v >> 12) & 15;
    const int top = p[x] * 16 + (p[x1] - p[x]) * fu, bottom = q[x] * 16 + (q[x1] - q[x]) * fu;
    return top * 16 + (bottom - top) * fv;  // 256ths
  };
  // The detail: finer by detailShift along u, half as much along v (the map
  // is half as high as wide)
  const int su = 16 - m.detailShift, sv = su - 1 - RELIEF_LOG2;
  auto pixel = [&](int l, const uint16_t *lut) __attribute__((always_inline)) {
    const uint32_t t = detail[((v >> sv) & ((RELIEF_N - 1) << RELIEF_LOG2)) | ((u >> su) & (RELIEF_N - 1))];
    l = (l + ((int)(t & 31) + (int)((t >> 5) & 31) - 32) * ((l >> 6) + 48)) >> 8;
    if ((unsigned)l > 255) l = l < 0 ? 0 : 255;
    *out++ = lut[l];
    u += du, v += dv;
  };
  // The light at every other pixel, the mean between
  int l = light();
  for (int n = a.n; n > 0; n -= 2) {
    u += du * 2, v += dv * 2;
    const int next = light();
    u -= du * 2, v -= dv * 2;
    pixel(l, lut0);
    if (n < 2) break;
    pixel((l + next) >> 1, lut1);
    l = next;
  }
}

// ---------------------------------------------------------------------------
// Height maps

void packRelief(uint16_t *map, int shift) {
  constexpr int N = RELIEF_N;
  static uint8_t top[N];
  for (int x = 0; x < N; x++) top[x] = (uint8_t)map[x];
  auto slope = [shift](int d) { return (d < 0 ? std::max(-16, -(-d >> shift)) : std::min(15, d >> shift)) + 16; };
  for (int y = 0; y < N; y++) {
    const int first = map[y * N];
    for (int x = 0; x < N; x++) {
      const int h = map[y * N + x], right = x < N - 1 ? map[y * N + x + 1] : first, below = y < N - 1 ? map[(y + 1) * N + x] : top[x];
      map[y * N + x] = (uint16_t)((h >> 2) << 10 | slope(h - below) << 5 | slope(h - right));
    }
  }
}

void makeMachineMap(uint16_t *map) {
  constexpr int N = RELIEF_N;
  // Cables along v (the tunnel's length): center and radius, 1/128 of the tile
  static const struct {
    float x, r, h;
  } CABLES[] = {{10, 9, 0.75f}, {25, 5, 0.55f}, {34, 3.5f, 0.42f}, {52, 12, 0.95f}, {72, 4, 0.50f},
                {81, 4, 0.50f}, {97, 8, 0.70f}, {113, 5, 0.60f}};
  for (int y = 0; y < N; y++) {
    for (int x = 0; x < N; x++) {
      const float u = (float)x, v = (float)y;
      // The plate below, with seams
      float h = 0.16f + 0.05f * g2::valueNoise(u * 0.25f, v * 0.25f, 7);
      const int cell = (int)(v / 32);
      if (std::fabs(u - 62) < 1.2f || std::fmod(v, 32) < 1.5f) h -= 0.12f;
      for (const auto &c : CABLES) {
        const float sway = c.r < 6 ? 2.2f * sinT(v / N + c.x * 0.13f) : 0;
        float d = std::fabs(u - c.x - sway);
        d = minf(d, N - d) / c.r;
        if (d >= 1) continue;
        float k = c.h * std::sqrt(1 - d * d);
        // The thick ones are segmented like a windpipe, the thin ones wound
        if (c.r > 7) k *= 0.72f + 0.28f * std::fabs(sinT(v / 16));
        else k *= 0.90f + 0.10f * sinT(v / 8 + d);
        h = maxf(h, k);
      }
      // Clamps across, every quarter of the tile, not over the thickest
      const float band = std::fabs(std::fmod(v + (cell & 1 ? 6 : 0), 32) - 16);
      if (band < 4 && (u < 38 || u > 66)) h = maxf(h, 0.62f - 0.03f * band);
      // Bolts on them
      const float bx = std::fmod(u + 8, 21.33f) - 10, by = std::fmod(v + (cell & 1 ? 6 : 0), 32) - 16;
      const float bd = bx * bx + by * by;
      if (bd < 7 && (u < 38 || u > 66)) h = maxf(h, 0.80f - bd * 0.02f);
      map[y * N + x] = (uint16_t)(clamp01(h) * 255);
    }
  }
  packRelief(map, 2);
}

namespace {
inline float bump(float x, float y, float cx, float cy, float rx, float ry) {
  const float dx = (x - cx) / rx, dy = (y - cy) / ry;
  return std::exp(-(dx * dx + dy * dy));
}
// Height of a rounded bar from a to b
float bar(float x, float y, float ax, float ay, float bx, float by, float r0, float r1) {
  const float dx = bx - ax, dy = by - ay;
  const float t = clamp01(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy));
  const float ex = x - ax - dx * t, ey = y - ay - dy * t, r = mix(r0, r1, t);
  const float d2 = (ex * ex + ey * ey) / (r * r);
  // (with a skirt: the skin does not follow all the way down)
  return r * (d2 < 0.6f ? std::sqrt(1 - d2) : 0.632f * std::exp(-(d2 - 0.6f) * 1.25f));
}
float hand(float x, float y) {
  if (std::fabs(x) > 0.8f || std::fabs(y) > 0.9f) return 0;
  static const float F[5][6] = {// base, tip, radii
                                {-0.20f, 0.10f, -0.27f, 0.62f, 0.075f, 0.062f},
                                {-0.06f, 0.14f, -0.07f, 0.76f, 0.080f, 0.066f},
                                {0.08f, 0.12f, 0.12f, 0.70f, 0.078f, 0.064f},
                                {0.20f, 0.05f, 0.31f, 0.50f, 0.066f, 0.054f},
                                {-0.18f, -0.22f, -0.52f, 0.12f, 0.095f, 0.070f}};
  float h = 0;
  for (const auto &f : F) h = maxf(h, bar(x, y, f[0], f[1], f[2], f[3], f[4], f[5]) * 1.25f);
  h = maxf(h, 0.13f * bump(x, y, 0, -0.10f, 0.26f, 0.28f));
  // Fingertips press hardest
  for (const auto &f : F) h += 0.05f * bump(x, y, f[2], f[3], 0.06f, 0.06f);
  return h * 2.6f;
}
}  // namespace

float faceHeight(Shape s, float x, float y) {
  if (s == Shape::HANDS) {
    // Two of them, one higher, turned outwards
    const float c = 0.96f, d = 0.26f;
    const float lx = (x + 0.50f) * 1.55f, ly = (y + 0.10f) * 1.55f, rx = (0.50f - x) * 1.55f, ry = (y - 0.16f) * 1.55f;
    return maxf(hand(lx * c - ly * d, lx * d + ly * c), hand(rx * c - ry * d, rx * d + ry * c));
  }
  const bool scream = s == Shape::SCREAM;
  const float ax = std::fabs(x);
  // The skull: narrower towards the chin
  const float yy = scream ? (y < 0 ? y * 0.90f : y) : y;
  const float w = 0.60f - (yy < 0.1f ? 0.26f * (0.1f - yy) * (0.1f - yy) + 0.10f * (0.1f - yy) : 0);
  const float ex = x / w, ey = (yy - 0.02f) / 0.86f;
  const float d2 = ex * ex + ey * ey;
  float h = d2 < 0.80f ? std::sqrt(1 - d2) : 0.447f * std::exp(-(d2 - 0.80f) * 2.5f);
  h *= 0.62f;
  const float eyeY = 0.13f;
  // Brow, cheek bones, temples
  h += 0.10f * bump(ax, y, 0.17f, eyeY + (scream ? 0.17f : 0.13f) - ax * (scream ? 0.35f : 0.0f), 0.18f, 0.055f);
  h += 0.07f * bump(ax, y, 0.34f, -0.08f, 0.13f, 0.10f);
  h -= 0.06f * bump(ax, y, 0.52f, 0.30f, 0.10f, 0.18f);
  h -= 0.07f * bump(ax, y, 0.36f, -0.36f, 0.10f, 0.16f);
  // Eyes: sockets, and lids closed over the balls, or nothing in them
  h -= (scream ? 0.24f : 0.15f) * bump(ax, y, 0.225f, eyeY, scream ? 0.115f : 0.125f, scream ? 0.105f : 0.085f);
  if (!scream) {
    h += 0.095f * bump(ax, y, 0.225f, eyeY - 0.005f, 0.078f, 0.052f);
    h -= 0.045f * bump(ax, y, 0.225f, eyeY - 0.045f - (ax - 0.225f) * (ax - 0.225f) * -2.0f, 0.10f, 0.012f);
  }
  // Nose: ridge, tip, wings
  const float ny = clamp01((0.20f - y) / 0.36f);
  if (y > -0.24f && y < 0.26f) {
    const float nw = 0.045f + 0.045f * ny;
    h += (0.05f + 0.15f * ny) * std::exp(-x * x / (nw * nw)) * smooth(-0.24f, -0.17f, y) * smooth(0.27f, 0.12f, y);
  }
  h += 0.05f * bump(ax, y, 0.075f, -0.15f, 0.04f, 0.04f);
  h -= 0.07f * bump(ax, y, 0.045f, -0.205f, 0.030f, 0.020f);
  if (scream) {
    // The mouth: a hole with a rim
    const float mx = x / 0.165f, my = (y + 0.50f) / 0.235f, m2 = mx * mx + my * my;
    h += 0.10f * std::exp(-(m2 - 1.25f) * (m2 - 1.25f) * 3.0f);
    h -= 0.60f * (m2 < 1 ? 1 - m2 * m2 * 0.75f : 0.25f * std::exp(-(m2 - 1) * 5));
    h += 0.08f * bump(x, y, 0, -0.84f, 0.16f, 0.06f);
  } else {
    // Lips with the line between them
    h += 0.075f * bump(x, y, 0, -0.355f, 0.145f, 0.038f) + 0.085f * bump(x, y, 0, -0.45f, 0.125f, 0.045f);
    h -= 0.085f * bump(x, y, 0, -0.400f + x * x * 0.4f, 0.17f, 0.013f);
    h -= 0.03f * bump(x, y, 0, -0.27f, 0.03f, 0.05f);
    h -= 0.04f * bump(x, y, 0, -0.54f, 0.13f, 0.035f);
    h += 0.09f * bump(x, y, 0, -0.68f, 0.13f, 0.09f);
  }
  return h < 0 ? 0 : h;
}

// ---------------------------------------------------------------------------
// Points

void Points::init(Pool &pool, int capacity, int w, int h) {
  *this = Points();
  raw_ = pool.take<Raw>(capacity);
  sorted_ = pool.take<uint16_t>(capacity);
  start_ = pool.take<uint16_t>(h + 2);
  if (!raw_ || !sorted_ || !start_) return;
  capacity_ = capacity, w_ = w, h_ = h;
  std::memset(start_, 0, (h + 2) * sizeof(uint16_t));
  setColor(1, 1, 1);
}

void Points::begin() { count_ = 0; }

void Points::end() {
  if (!capacity_) return;
  std::memset(start_, 0, (h_ + 2) * sizeof(uint16_t));
  uint16_t *const next = start_ + 1;  // (becomes the end of each row as it fills)
  for (int i = 0; i < count_; i++) next[raw_[i].y + 1 <= h_ ? raw_[i].y + 1 : h_]++;
  for (int y = 1; y <= h_; y++) next[y] = (uint16_t)(next[y] + next[y - 1]);
  for (int i = 0; i < count_; i++) sorted_[next[raw_[i].y]++] = raw_[i].v;
}

void Points::setColor(float r, float g, float b, float hot) {
  for (int i = 0; i < 128; i++) {
    const float k = (float)i / 127, w = hot * k * k;
    lut_[i] = rgb565((r + (1 - r) * w) * k, (g + (1 - g) * w) * k, (b + (1 - b) * w) * k);
  }
}

VESSEL_HOT void Points::drawRow(uint16_t *row, int y) const {
  const uint16_t *p = sorted_ + start_[y], *const end = sorted_ + start_[y + 1];
  for (; p != end; p++) {
    const int x = *p & 511;
    const uint32_t c = lut_[*p >> 9];
    row[x] = g2::bswap16(add565(g2::bswap16(row[x]), c));
    if (size > 1 && x + 1 < w_) row[x + 1] = g2::bswap16(add565(g2::bswap16(row[x + 1]), c));
  }
}

VESSEL_HOT void Points::draw(uint16_t *row, int y) const {
  if (!count_) return;
  drawRow(row, y);
  if (size > 1 && y > 0) drawRow(row, y - 1);
}

// ---------------------------------------------------------------------------
// Glow

bool Glow::init(Pool &pool, int w, int h) {
  sw_ = w, w_ = w / 4 + 2, h_ = h / 4 + 2;
  a_ = pool.take<uint8_t>(w_ * h_);
  b_ = pool.take<uint8_t>(w_ * h_);
  setColor(1, 1, 1);
  if (a_ && b_) clear();
  return a_ && b_;
}

void Glow::clear() {
  std::memset(a_, 0, w_ * h_);
  active_ = false;
}

void Glow::setColor(float r, float g, float b) {
  for (int i = 0; i < 256; i++) {
    const float k = (float)i / 255, w = k * k * 0.6f;
    lut_[i] = rgb565((r + (1 - r) * w) * k, (g + (1 - g) * w) * k, (b + (1 - b) * w) * k);
  }
}

VESSEL_HOT void Glow::step(float dt, float decay, float zoom, float cx, float cy) {
  if (!active_) return;
  const int keep = (int)(256 * std::pow(maxf(decay, 1e-6f), dt));
  const float z = 1 / (1 + zoom * dt);
  const int32_t d = (int32_t)(z * 65536);
  const int32_t x0 = (int32_t)(cx * w_ * (1 - z) * 65536) + 32768, y0 = (int32_t)(cy * h_ * (1 - z) * 65536) + 32768;
  int any = 0;
  for (int y = 0; y < h_; y++) {
    uint8_t *o = b_ + y * w_;
    const int sy = std::max(1, std::min(h_ - 2, (int)((y0 + y * d) >> 16)));
    const uint8_t *s = a_ + sy * w_;
    int32_t x = x0;
    for (int i = 0; i < w_; i++, x += d) {
      const int sx = std::max(1, std::min(w_ - 2, (int)(x >> 16)));
      const uint8_t *p = s + sx;
      const int v = ((p[0] * 4 + p[-1] + p[1] + p[-w_] + p[w_]) * keep) >> 11;
      o[i] = (uint8_t)v;
      any |= v;
    }
  }
  std::swap(a_, b_);
  if (!any) active_ = false;
}

void Glow::spot(float x, float y, float radius, float level) {
  x *= 0.25f, y *= 0.25f;
  const float r = maxf(radius * 0.25f, 0.8f);
  const int x0 = std::max(0, (int)(x - r)), x1 = std::min(w_ - 1, (int)(x + r) + 1);
  const int y0 = std::max(0, (int)(y - r)), y1 = std::min(h_ - 1, (int)(y + r) + 1);
  const float k = 1 / (r * r);
  for (int j = y0; j <= y1; j++) {
    for (int i = x0; i <= x1; i++) {
      const float d = 1 - ((i - x) * (i - x) + (j - y) * (j - y)) * k;
      if (d <= 0) continue;
      uint8_t &p = a_[j * w_ + i];
      p = (uint8_t)std::min(255, p + (int)(d * d * level * 255));
      active_ = true;
    }
  }
}

VESSEL_HOT void Glow::draw(uint16_t *row, int y) const {
  if (!active_) return;
  const uint8_t *a = a_ + (y >> 2) * w_, *b = a + w_;
  const int fy = y & 3;
  int l = a[0] * (4 - fy) + b[0] * fy;
  for (int x = 0; x < sw_; x += 4, row += 4) {
    a++, b++;
    const int n = a[0] * (4 - fy) + b[0] * fy;
    if (l | n) {
      const int d = n - l;
      int v = l * 4;
      for (int k = 0; k < 4; k++, v += d) {
        const int i = v >> 4;
        if (i) row[k] = g2::bswap16(add565(g2::bswap16(row[k]), lut_[i]));
      }
    }
    l = n;
  }
}

// ---------------------------------------------------------------------------
// 3D

GridRow gridRow;

void putGridRow(g3::Graphics3D &g, int cols, bool flip) {
  static uint16_t indices[2][(GRID_MAX + 1) * 2];
  static bool ready = false;
  if (!ready) {
    for (int i = 0; i <= GRID_MAX; i++) {
      indices[0][i * 2] = indices[1][i * 2 + 1] = (uint16_t)i;
      indices[0][i * 2 + 1] = indices[1][i * 2] = (uint16_t)(GRID_MAX + 1 + i);
    }
    ready = true;
  }
  static const g3::VertexBuffer VB = {(GRID_MAX + 1) * 2, gridRow.v[0]};
  const g3::Primitive p = {g3::PrimitiveType::TRIANGLE_STRIP, 0, (uint16_t)((cols + 1) * 2), &VB, indices[flip], nullptr};
  g.putPrimitive(p);
}

void Ctx::start3d(size_t most) {
  size_t bytes;
  void *arena = pool.takeLargest(most, bytes);
  g3::Config cfg = g3::defaultConfig((int16_t)w, (int16_t)h, arena, bytes);
  cfg.spanCapacity = 200;
  cfg.renderContexts = DRAW_CORES;
  g3d.init(cfg);
  has3d = g3d.isInitialized();
}

void Ctx::perspective(float fovDegrees, float zNear, float zFar) {
  const float t = std::tan(fovDegrees * (PI / 360)) * wide;
  focal = h * 0.5f / t;
  g3d.setPerspectiveProjection(2 * std::atan(t), (float)w / h, zNear, zFar);
}

void Ctx::begin3d() {
  if (rendering) g3d.endRender();
  rendering = false;
  g3d.beginScene();
  g3d.disableParallelLight();
  g3d.disableEnvironmentLight();
  g3d.loadIdentity();
}

void Ctx::end3d() {
  g3d.endScene();
  g3d.beginRender();
  rendering = true;
}

void Ctx::text(const char *s, float x, float y, int size, g2::Color c, g2::TextAlign a, int chars) {
  if (textCount < TEXT_MAX) texts[textCount++] = {s, x, y, size, c, a, chars};
}

void Ctx::log(float t, const char *line, g2::Color c) {
  if (t < 0) return;
  text(line, 0.045f, 0.89f, 1, c, g2::TextAlign::LEFT, (int)(t * 22));
}

// ---------------------------------------------------------------------------
// The timeline

bool Demo::init(int w, int h) {
  ctx.w = w, ctx.h = h;
  ctx.unit = (float)h / 240;
  ctx.wide = maxf(1.0f, 1.25f * h / w);
  ctx.quality = h > 300 ? 2 : 1;
  ready_ = ctx.glow.init(ctx.pool, w, h);
  ctx.pool.keep();
  return ready_;
}

void Demo::seek(float t) { held_ = false, offset_ = t - last_; }
void Demo::hold(int scene, float t) {
  held_ = scene >= 0 && scene < SCENE_COUNT;
  heldScene_ = scene, heldTime_ = t;
}

void Demo::next() {
  held_ = false;
  float t = 0;
  for (int i = 0; i <= scene_; i++) t += SCENES[i].length;
  seek(t);
}

void Demo::printStats() const {
  if (!ctx.has3d) return;
  const g3::Stats s = ctx.g3d.getStats();
  std::printf("vessel: %s: triangles %d, %u of %u bytes, spans %d / %d, dropped %d + %d, points %d, left %u\n",
              scene_ >= 0 ? SCENES[scene_].name : "-", s.triCount, (unsigned)s.triBytes, (unsigned)s.triBytesTotal,
              s.spanPeak, s.spanCapacity, s.triDropped, s.spanDropped, ctx.points.count(), (unsigned)ctx.pool.left());
}

void Demo::update(float now) {
  if (!ready_) return;
  ctx.dt = clampf(now - last_, 0, 0.1f);
  last_ = now;
  int scene;
  float t;
  if (held_) {
    scene = heldScene_, t = heldTime_;
  } else {
    float total = 0;
    for (int i = 0; i < SCENE_COUNT; i++) total += SCENES[i].length;
    t = std::fmod(now + offset_, total);
    if (t < 0) t += total;
    ctx.now = t;
    for (scene = 0; scene < SCENE_COUNT - 1 && t >= SCENES[scene].length; scene++) t -= SCENES[scene].length;
  }
  if (scene != scene_) {
    if (ctx.rendering) ctx.g3d.endRender();
    ctx.rendering = ctx.has3d = false;
    ctx.pool.reset();
    ctx.points.clear();
    ctx.glow.clear();
    SCENES[scene].enter(ctx);
    scene_ = scene;
  }
  ctx.post = Post();
  ctx.textCount = 0;
  SCENES[scene].update(ctx, t);
  ctx.post.seed = (uint32_t)(now * 24);
  fade32_ = (uint8_t)(clamp01(ctx.post.fade) * 32 + 0.5f);
}

// One finished row: shifted, split, darkened, faded
VESSEL_HOT void Demo::postRow(uint16_t *px, int y) const {
  const Post &p = ctx.post;
  const int w = ctx.w;
  if (p.tear > 0) {
    // Bands of rows of different heights, a few of which are shifted
    const int band = y * 240 / ctx.h;
    const uint32_t h = g2::hash32((uint32_t)(band >> 4) * 977u + (uint32_t)(((band >> 2) & 3) * 31) + p.seed * 7919u);
    if ((h & 255) < (uint32_t)(p.tear * 200)) {
      int s = (int)((h >> 8) & 63) - 32;
      s = (int)((float)s * p.tear * ctx.unit * 1.6f);
      if (s > 0) {
        std::memmove(px + s, px, (w - s) * 2);
      } else if (s < 0) {
        std::memmove(px, px - s, (w + s) * 2);
      }
    }
  }
  if (p.split) {
    // Red from the left, in place from right to left
    const int k = p.split;
    constexpr uint16_t RED = 0x00F8;  // (swapped)
    for (int x = w - 1; x >= k; x--) px[x] = (uint16_t)((px[x] & ~RED) | (px[x - k] & RED));
  }
  if (p.scan && (y & 1)) {
    for (int x = 0; x < w; x++) {
      const uint32_t c = g2::bswap16(px[x]);
      px[x] = g2::bswap16((uint16_t)(c - ((c >> 2) & 0x39E7)));
    }
  }
  if (fade32_) {
    const uint32_t a = fade32_, b = 32 - a;
    const uint32_t v = (uint32_t)(clamp01(p.fadeTo) * 31);
    const uint32_t rb = (v << 11 | v) * a, g = (v << 6) * a;
    for (int x = 0; x < w; x++) {
      const uint32_t c = g2::bswap16(px[x]);
      px[x] = g2::bswap16((uint16_t)((((c & 0xF81F) * b + rb) >> 5 & 0xF81F) | (((c & 0x07E0) * b + g) >> 5 & 0x07E0)));
    }
  }
}

void Demo::draw(g2::Graphics2D &g, int y, int rows, int core) {
  if (!ready_ || scene_ < 0) return;
  const g2::Surface &s = g.target();
  if (SCENES[scene_].draw) {
    SCENES[scene_].draw(ctx, s, y, rows, core);
  } else if (ctx.rendering) {
    ctx.g3d.render(core, 0, (int16_t)y, (int16_t)ctx.w, (int16_t)rows, s);
  }
  for (int i = 0; i < rows; i++) {
    uint16_t *px = (uint16_t *)s.linePtr(i);
    ctx.points.draw(px, y + i);
    ctx.glow.draw(px, y + i);
  }
  for (int i = 0; i < ctx.textCount; i++) {
    const Text &t = ctx.texts[i];
    static const int HEIGHT[] = {13, 20, 28, 56, 84};
    const int big = ctx.quality > 1 ? 2 : 1;
    const int top = (int)(t.y * ctx.h);
    if (y >= top + HEIGHT[t.size] * big + 4 || y + rows <= top - 2) continue;
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%s", t.str);
    if (t.chars >= 0 && t.chars < (int)std::strlen(buf)) {
      buf[t.chars] = '_', buf[t.chars + 1] = 0;
    }
    g.resetTransform();
    const float k = (float)((t.size == 3 ? 2 : (t.size == 4 ? 3 : 1)) * big);
    g.translate(t.x * ctx.w, (float)(top - y));
    g.scale(k);
    if (t.size == 0) g.setFont(&g2::ShapoSansP_s08c07);
    else if (t.size == 1) g.setFont(&g2::ShapoSansP_s12c09a01w02);
    else g.setFont(&g2::ShapoSquareRoundP_s27c22a01w04);
    g.setTextAlign(t.align);
    g.setTextColor(t.color);
    // (readable over anything)
    if (t.size < 2) g.setTextOutline(t.color == INK_COLOR ? g2::makeColor(232, 234, 232) : g2::makeColor(0, 0, 0));
    g.drawString(0, 0, buf);
    g.clearTextEffects();
    g.resetTransform();
  }
  for (int i = 0; i < rows; i++) postRow((uint16_t *)s.linePtr(i), y + i);
}

}  // namespace vessel
