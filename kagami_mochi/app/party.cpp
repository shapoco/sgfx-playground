#include "party.hpp"

#include <cstring>

#include "app.hpp"
#include "assets.hpp"

namespace kagami {
namespace {

using g2::lerp;

constexpr int SIZE = 480, FUJI_H = 250, TEXT_H = 136, LETTER = 120, TEXT_Y = 14;
constexpr float RAY_X = 240, RAY_Y = 236;
constexpr int RAYS = 28;  // of both colors
constexpr float TAU = 6.2831853f;

// The rays: by how red (0..16), how near to the middle (0..31), dither
uint16_t rays[17][32][16];
int16_t solid[FUJI_H][2];  // from where to where the mountain's picture hides all behind it
uint8_t glow[1024];  // by the square of the distance / 256

inline uint16_t swapped(uint32_t c) { return (uint16_t)(c << 8 | (c >> 8 & 255)); }
inline uint16_t pixel(int r, int g, int b, int d) {
  return swapped((uint32_t)((r * 31 * 16 + d * 255) / (255 * 16) << 11 | (g * 63 * 16 + d * 255) / (255 * 16) << 5 | (b * 31 * 16 + d * 255) / (255 * 16)));
}

// c (low byte red, alpha on top) over what is there
inline void over(uint16_t *o, uint32_t c, int d) {
  const uint32_t a = c >> 24;
  if (a == 0) return;
  uint32_t r = c & 255, g = c >> 8 & 255, b = c >> 16 & 255;
  if (a < 255) {
    const uint32_t q = (uint16_t)(*o << 8 | *o >> 8), n = 255 - a;
    // (what is there is taken in the middle of its step)
    r = (r * a + ((q >> 11) * 8 + 2) * n) / 255, g = (g * a + ((q >> 5 & 63) * 4 + 1) * n) / 255, b = (b * a + ((q & 31) * 8 + 2) * n) / 255;
    r = r > 255 ? 255 : r, g = g > 255 ? 255 : g, b = b > 255 ? 255 : b;
  }
  *o = swapped((r * 31 * 257 + (uint32_t)(d << 12)) >> 16 << 11 | (g * 63 * 257 + (uint32_t)(d << 12)) >> 16 << 5 | (b * 31 * 257 + (uint32_t)(d << 12)) >> 16);
}

// The pixels of a picture as the screen takes them, where nothing shines
// through: they keep their dither when the picture moves
uint16_t *cook(const uint32_t *c, int rows, int top) {
  uint16_t *const o = (uint16_t *)::platform::alloc((size_t)rows * SIZE * 2, ::platform::Memory::LARGE);
  for (int y = 0; y < rows; y++)
    for (int x = 0; x < SIZE; x++) {
      uint16_t &q = o[y * SIZE + x];
      q = 0, over(&q, c[y * SIZE + x] | 0xFF000000u, DITHER[(y + top) & 3][x & 3]);
    }
  return o;
}
uint16_t *fuji, *letters;

inline float ease(float t) { return t <= 0 ? 0 : (t >= 1 ? 1 : 1 - (1 - t) * (1 - t) * (1 - t)); }
// Beyond the aim and back
inline float bounce(float t) {
  if (t <= 0) return 0;
  if (t >= 1) return 1;
  const float u = t - 1;
  return 1 + 2.7f * u * u * u + 1.7f * u * u;
}

void pass(const g3::VertexShaderContext &, const g3::VertexIn &in, uint16_t, g3::VertexOut &out) {
  constexpr float K = 1.0f / 255;
  out.color = {(float)g2::colorR(in.color) * K, (float)g2::colorG(in.color) * K, (float)g2::colorB(in.color) * K};
}

void paintRays(uint16_t *out, int y, int x0, int x1, const PartyFrame &f) {
  // Where the edges of the rays cross the row, from the left to the right
  const float dy = (float)y + 0.5f - RAY_Y, away = std::fabs(dy);  // never 0
  const PartyFrame::Fan &fan = f.fans[dy > 0];
  const int n = fan.n;
  const float *const wide = fan.wide;
  float at[RAYS / 2 + 3];
  for (int i = 0; i < n; i++) at[i] = RAY_X + fan.slope[i] * away;
  const uint8_t *const dither = DITHER[y & 3];
  int x = x0;
  for (int i = 0; i <= n && x < x1; i++) {
    const float from = i == 0 ? -1e4f : at[i - 1], to = i == n ? 1e4f : at[i];
    const int end = std::min(x1, (int)std::ceil(to - 0.5f));
    if (end <= x) continue;
    const bool red = fan.red ^ (i & 1);
    const float ka = i == 0 ? 0 : 16 / wide[i - 1], kb = i == n ? 0 : 16 / wide[i];
    const int d2 = (int)(dy * dy);
    auto near = [&](int x) {
      const int dx = x - (int)RAY_X, r2 = (dx * dx + d2) >> 8;
      return glow[r2 > 1023 ? 1023 : r2];
    };
    // The soft edges, and between them (from a to b) one color, but for the
    // glow, which is looked up for 4 pixels at a time
    auto edge = [&](int to2) {
      for (; x < to2; x++) {
        const float px = (float)x + 0.5f;
        float c = 16;
        if (i > 0) c = std::min(c, 8 + (px - from) * ka);
        if (i < n) c = std::min(c, 8 + (to - px) * kb);
        const int q = (int)c;
        out[x] = rays[red ? q : 16 - q][near(x)][dither[x & 3]];
      }
    };
    const int a = i == 0 ? x : lim((int)(from + wide[i - 1] * 0.5f) + 1, x, end), b = i == n ? end : lim((int)(to - wide[i] * 0.5f) - 1, a, end);
    edge(a);
    const auto &plain = rays[red ? 16 : 0];
    while (x < b) {
      const int stop = std::min(b, (x & ~3) + 4);
      const uint16_t *const c = plain[near(x | 2)];
      for (; x < stop; x++) out[x] = c[dither[x & 3]];
    }
    edge(end);
  }
}

void paintBack(uint16_t *out, int y, int x0, int x1, const PartyFrame &f) {
  // (when it leaps a little too high, its lowest row goes on below)
  const int row = std::min(y - (SIZE - FUJI_H) - (int)std::floor(f.fuji), FUJI_H - 1);
  if (row < 0) return paintRays(out, y, x0, x1, f);
  // (no rays where nothing of them is seen)
  const int a = lim(solid[row][0], x0, x1), b = lim(solid[row][1], a, x1);
  if (x0 < a) paintRays(out, y, x0, a, f);
  if (b < x1) paintRays(out, y, b, x1, f);
  const uint32_t *const c = (const uint32_t *)asset_fuji + row * SIZE;
  const uint8_t *const dither = DITHER[y & 3];
  for (int x = x0; x < a; x++) over(out + x, c[x], dither[x & 3]);
  std::memcpy(out + a, fuji + row * SIZE + a, (size_t)(b - a) * 2);
  for (int x = b; x < x1; x++) over(out + x, c[x], dither[x & 3]);
}

}  // namespace

void paintParty(uint16_t *out, int y, const PartyFrame &f, const Shadows &s) {
  // The chord of the circle
  const float dy = (float)y + 0.5f - f.cy, in = f.r * f.r - dy * dy;
  int a = 0, b = 0;
  if (in > 0) {
    const float w = std::sqrt(in);
    a = std::clamp((int)std::lround(f.cx - w), 0, SIZE), b = std::clamp((int)std::lround(f.cx + w), 0, SIZE);
  }
  if (f.inside) {
    if (a > 0) paintRoom(out, y, 0, a, s);
    if (a < b) paintBack(out, y, a, b, f);
    if (b < SIZE) paintRoom(out + b, y, b, SIZE, s);
  } else {
    if (a > 0) paintBack(out, y, 0, a, f);
    if (a < b) paintRoom(out + a, y, a, b, s);
    if (b < SIZE) paintBack(out, y, b, SIZE, f);
  }
  // A golden rim
  constexpr float RIM = 9;
  const float outer = (f.r + RIM) * (f.r + RIM) - dy * dy;
  if (outer <= 0) return;
  const float w = std::sqrt(outer);
  const int p = std::clamp((int)std::lround(f.cx - w), 0, SIZE), q = std::clamp((int)std::lround(f.cx + w), 0, SIZE);
  if (in <= 0) a = b = std::clamp((int)f.cx, p, q);
  const uint8_t *const dither = DITHER[y & 3];
  for (int x = p; x < a; x++) out[x] = pixel(255, 214, 96, dither[x & 3]);
  for (int x = b; x < q; x++) out[x] = pixel(255, 214, 96, dither[x & 3]);
}

void paintLetters(uint16_t *out, int y, const PartyFrame &f) {
  const uint32_t *const text = (const uint32_t *)asset_text;
  const uint8_t *const dither = DITHER[y & 3];
  // The stripe of light: only on the gold (bright, and yellow)
  auto lit = [&](uint32_t c, int x) {
    const float d = std::fabs((float)(x + (y - TEXT_Y) / 2) - f.glint);
    if (d > 22 || (c & 255) < 170 || (c >> 16 & 255) + 20 > (c & 255)) return c;
    const uint32_t k = (uint32_t)((1 - d / 22) * 220);
    auto up = [k](uint32_t v) { return v + ((255 - v) * k >> 8); };
    return up(c & 255) | up(c >> 8 & 255) << 8 | up(c >> 16 & 255) << 16 | (c & 0xFF000000u);
  };
  for (int i = 0; i < 4; i++) {
    const PartyFrame::Letter &l = f.letters[i];
    if (l.scale <= 0.02f) continue;
    if (l.scale == 1 && l.y == 0) {
      const int row = y - TEXT_Y;
      if (row < 0 || row >= TEXT_H) continue;
      const uint32_t *const c = text + row * SIZE;
      const uint16_t *const done = letters + row * SIZE;
      const float middle = f.glint - (float)(row / 2);
      for (int x = i * LETTER; x < (i + 1) * LETTER; x++)
        if (c[x] >> 24 == 255 && std::fabs((float)x - middle) > 24) out[x] = done[x];
        else if (c[x] >> 24) over(out + x, lit(c[x], x), dither[x & 3]);
      continue;
    }
    const float k = 1 / l.scale, cx = ((float)i + 0.5f) * LETTER, cy = TEXT_Y + TEXT_H * 0.5f + l.y;
    const float v = ((float)y + 0.5f - cy) * k + TEXT_H * 0.5f;
    if (v < 0 || v >= TEXT_H) continue;
    const uint32_t *const c = text + (int)v * SIZE + i * LETTER;
    const float w = LETTER * 0.5f * l.scale;
    const int x0 = std::max(0, (int)std::ceil(cx - w)), x1 = std::min(SIZE, (int)std::floor(cx + w));
    for (int x = x0; x < x1; x++) {
      const float u = ((float)x + 0.5f - cx) * k + LETTER * 0.5f;
      if (u >= 0 && u < LETTER) over(out + x, c[(int)u], dither[x & 3]);
    }
  }
}

void Party::init() {
  fuji = cook((const uint32_t *)asset_fuji, FUJI_H, SIZE - FUJI_H), letters = cook((const uint32_t *)asset_text, TEXT_H, TEXT_Y);
  for (int y = 0; y < FUJI_H; y++) {
    const uint32_t *const c = (const uint32_t *)asset_fuji + y * SIZE;
    int from = 0;
    for (int x = 0; x <= SIZE; x++) {
      if (x < SIZE && c[x] >> 24 == 255) continue;
      if (x - from > solid[y][1] - solid[y][0]) solid[y][0] = (int16_t)from, solid[y][1] = (int16_t)x;
      from = x + 1;
    }
  }
  for (int i = 0; i < 1024; i++) {
    const float r = std::sqrt((float)i * 256) / 340.0f;
    glow[i] = (uint8_t)lim(31 * (1 - r) + 0.5f, 0, 31);
  }
  for (int red = 0; red <= 16; red++)
    for (int near = 0; near < 32; near++) {
      const float t = (float)near / 31, k = (float)red / 16;
      const float w = t * t * 0.85f;
      // Crimson and paper white, both golden towards the middle
      const vec3f a = {lerp(184, 238, w), lerp(8, 66, w), lerp(26, 34, w)}, b = {lerp(250, 255, w), lerp(243, 236, w), lerp(230, 168, w)};
      const vec3f c = b + (a - b) * k;
      for (int d = 0; d < 16; d++) rays[red][near][d] = pixel((int)c.x, (int)c.y, (int)c.z, d);
    }
  for (int i = 0; i < PAPERS; i++) {
    static constexpr uint8_t Q[6] = {0, 1, 2, 0, 2, 3};
    for (int k = 0; k < 6; k++) index_[i * 6 + k] = (uint16_t)(i * 4 + Q[k]);
  }
  random_.s = 77777;
  shader_ = {};
  shader_.vertex = pass;
  material_ = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0, (uint8_t)(g3::MaterialFlags::VERTEX_COLOR | g3::MaterialFlags::DOUBLE_SIDED), &shader_};
}

// In over the edge it falls away from
void Party::drop(Paper &p, const vec3f &down, bool first) {
  constexpr float FAR = 14;
  p.at = {random_(-12, 12), random_(-12, 12), random_(-DEPTH, 5)};
  const vec3f c = {0, 0, -5};
  p.at = p.at - down * (dot(p.at - c, down) + FAR);
  p.wait = first ? random_(0.15f, 3.2f) : random_(0, 0.5f);
  p.axis = random_.way(), p.angle = random_(0, TAU), p.spin = random_(3, 9) * (random_() < 0.5f ? -1.0f : 1.0f);
  p.sway = random_(0.4f, 1.3f), p.phase = random_(0, TAU), p.size = random_(0.24f, 0.42f), p.fall = random_(5.0f, 8.5f);
}

void Party::start(float cx, float cy) {
  state_ = ON, t_ = 0, cx_ = cx, cy_ = cy;
  for (Paper &p : papers_) drop(p, {0, -1, 0}, true);
}

void Party::stop(float cx, float cy) {
  if (state_ == ON) state_ = ENDING, t_ = 0, cx_ = cx, cy_ = cy;
}

void Party::update(float dt, const vec3f &down) {
  if (state_ == OFF) return;
  t_ += dt, turn_ += dt * 0.30f;
  if (turn_ > TAU) turn_ -= TAU;
  if (state_ == ENDING && t_ > 0.55f) state_ = OFF;
  const vec3f side = unit(std::fabs(down.y) > 0.7f ? cross(down, {0, 0, 1}) : cross(down, {0, 1, 0}));
  const float fast = state_ == ENDING ? 5.0f : 1.0f;
  for (Paper &p : papers_) {
    if ((p.wait -= dt) > 0) continue;
    p.phase += dt * 2.6f, p.angle += p.spin * dt;
    p.at = p.at + (down * (p.fall * fast * (0.8f + 0.3f * std::sin(p.phase * 2))) + side * (std::cos(p.phase) * p.sway * 2.2f)) * dt;
    if (dot(p.at - vec3f{0, 0, -5}, down) > 14 && state_ == ON) drop(p, down, false);
  }
}

void Party::frame(PartyFrame &f) const {
  f.on = state_ != OFF;
  if (!f.on) return;
  f.cx = cx_, f.cy = cy_;
  for (int below = 0; below < 2; below++) {
    PartyFrame::Fan &fan = f.fans[below];
    // Angles from the middle, 0 to the left, over the side the rows lie on
    constexpr float EACH = TAU / RAYS;
    const float base = below ? turn_ + TAU / 2 : turn_;
    const int first = (int)std::ceil(base / EACH);
    static_assert(RAYS % 4 == 0 && RAYS / 2 + 1 <= PartyFrame::Fan::MOST);
    fan.n = 0;
    for (int k = 0; k <= RAYS / 2; k++) {
      // (below, the angles run from the right to the left)
      const int i = below ? RAYS / 2 - k : k;
      const float a = (float)(first + i) * EACH - base;
      if (a >= TAU / 2 - 1e-4f || a <= 1e-4f) continue;
      const float cot = std::cos(a) / std::sin(a);
      if (fan.n == 0) fan.red = ((first + i + (below ? 0 : -1)) & 1) != 0;
      fan.slope[fan.n] = below ? cot : -cot;
      fan.wide[fan.n++] = std::sqrt(1 + cot * cot);  // as wide as one pixel across the edge
    }
  }
  f.inside = state_ == ON;
  f.r = state_ == ON ? 760 * ease(t_ / 0.75f) * std::min(1.0f, t_ * 6) : 760 * ease(t_ / 0.55f);
  f.fuji = state_ == ON ? 250 * (1 - bounce((t_ - 0.10f) / 0.75f)) : 0;
  for (int i = 0; i < 4; i++) {
    PartyFrame::Letter &l = f.letters[i];
    if (state_ == ON) {
      // Out of the picture onto it
      const float t = (t_ - 0.45f - 0.17f * (float)i) / 0.30f;
      l.scale = t <= 0 ? 0 : (t >= 1 ? 1 : 2.6f - 1.6f * bounce(t)), l.y = 0;
    } else {
      l.scale = 1, l.y = t_ * t_ * 1800 * (1 + 0.25f * (float)(i * 7 % 4)) + 0.01f;
      l.scale = std::max(0.0f, 1 - t_ * 1.2f);
    }
  }
  const float g = std::fmod(t_ + 1.6f, 3.4f);
  f.glint = -60 + g * 640;
}

int Party::papers(g3::Vertex *v) const {
  int n = 0;
  const vec3f lamp = unit({-0.3f, 0.7f, 0.9f});
  for (const Paper &p : papers_) {
    if (p.wait > 0) continue;
    const Quat q = Quat::turn(p.axis, p.angle);
    const vec3f a = q.rotate({p.size, 0, 0}), b = q.rotate({0, p.size * 0.72f, 0}), c = q.rotate({0, 0, 1});
    // Like metal: dark, but for the moment it faces the lamp
    const float facing = std::fabs(dot(c, lamp)), s = facing * facing * facing * facing;
    const float k = 0.72f + 0.28f * facing;
    const g2::Color color = g2::makeColor((int)lerp(240 * k, 255, s), (int)lerp(180 * k, 247, s), (int)lerp(58 * k, 190, s));
    const vec3f at[4] = {p.at - a - b, p.at + a - b, p.at + a + b, p.at - a + b};
    for (int i = 0; i < 4; i++) {
      v[i] = {};
      v[i].position = at[i], v[i].normal = {0, 0, 1}, v[i].color = color;
    }
    v += 4, n++;
  }
  return n;
}

}  // namespace kagami
