#include "optics.hpp"

#include <algorithm>

#include "config.hpp"
#include "sim.hpp"

namespace tank {
namespace {

inline float clamp01(float v) { return lim(v, 0.0f, 1.0f); }

// Gray levels as pixels (RGB565, bytes swapped), 0..255 and beyond
constexpr int GRAYS = 320;
uint16_t grays[GRAYS];
// Two neighbors of one level, dithered, for even and odd rows
uint32_t pairs[2][GRAYS];
// Added to the level before the lower bits are cut off: by row and column
constexpr uint8_t DITHER[2][2] = {{0, 2}, {3, 1}};

inline float lightAt(const Uniforms &u, int wall, float a, float b) {
  const float ka = wall == BACK || wall == BOTTOM || wall == TOP ? u.mapX : u.mapZ;
  const float kb = wall == BOTTOM || wall == TOP ? u.mapZ : u.mapY;
  const float x = lim(a * ka - 0.5f, 0.0f, MAP - 1.001f), y = lim(b * kb - 0.5f, 0.0f, MAP - 1.001f);
  const int i = (int)x, j = (int)y;
  const float fx = x - (float)i, fy = y - (float)j;
  const float *r = &u.light->v[wall][j][i];
  const float p = r[0] + fx * (r[1] - r[0]), q = r[MAP] + fx * (r[MAP + 1] - r[MAP]);
  return p + fy * (q - p);
}

}  // namespace

// From p within the tank along `way`: x walls carry (z, y), y walls (x, z),
// the back wall (x, y)
__attribute__((always_inline)) inline Hit traceInline(const Uniforms &u, const vec3f &p, const vec3f &way) {
  const Size &s = u.size;
  constexpr float NEVER = 1e9f;
  const float tx = way.x > 1e-6f ? (s.x - p.x) * inv(way.x) : (way.x < -1e-6f ? (-s.x - p.x) * inv(way.x) : NEVER);
  const float ty = way.y > 1e-6f ? (s.y - p.y) * inv(way.y) : (way.y < -1e-6f ? (-s.y - p.y) * inv(way.y) : NEVER);
  const float tz = way.z > 1e-6f ? -p.z * inv(way.z) : (way.z < -1e-6f ? (-s.z - p.z) * inv(way.z) : NEVER);
  Hit h;
  if (tz <= tx && tz <= ty) {
    h.a = (p.x + way.x * tz + s.x) * u.invTileX, h.b = (p.y + way.y * tz + s.y) * u.invTileY;
    h.wall = way.z > 0 ? (int)GLASS : (int)BACK;
    if (h.wall == GLASS) {
      h.light = 0, h.a = h.b = 0;
      return h;
    }
  } else if (tx <= ty) {
    h.a = -(p.z + way.z * tx) * u.invTileZ, h.b = (p.y + way.y * tx + s.y) * u.invTileY;
    h.wall = way.x > 0 ? RIGHT : LEFT;
  } else {
    h.a = (p.x + way.x * ty + s.x) * u.invTileX, h.b = -(p.z + way.z * ty) * u.invTileZ;
    h.wall = way.y > 0 ? TOP : BOTTOM;
  }
  h.light = lightAt(u, h.wall, h.a, h.b);
  return h;
}

Hit trace(const Uniforms &u, const vec3f &p, const vec3f &way) { return traceInline(u, p, way); }

float roomTowards(const vec3f &way, const vec3f &toLamp) {
  float c = std::max(0.0f, dot(way, toLamp));
  c *= c, c *= c, c *= c, c *= c, c *= c;
  return 0.04f + 40.0f * c * c;
}

namespace {

// The line of sight behind the glass or the surface, as it follows from what
// comes from the vertices
struct Ray {
  vec3f p, way;
  float keep, add;  // light = keep * wall + add
};

template <Seen SEEN>
inline Ray rayAt(const Uniforms &u, const g3::SpanArgs &a, int i) {
  Ray r;
  const vec3f s = {u.left + ((float)(a.screenX + i) + 0.5f) * u.mmPerPixel, u.top - ((float)a.screenY + 0.5f) * u.mmPerPixel, 0};
  vec3f way = s - u.eye;
  if constexpr (SEEN == AIR) return {s, way, 1, 0};
  if constexpr (SEEN == THROUGH_GLASS || SEEN == UNDERSIDE) {
    // Snell's law at the flat glass
    const float across = way.x * way.x + way.y * way.y, all = across + way.z * way.z;
    const float ez = way.z;
    way.z = -root(WATER * WATER * all - across);
    if constexpr (SEEN == THROUGH_GLASS) {
      const float f = 1 + ez * inv(root(all)), f2 = f * f;
      return {s, way, 0.98f * (1 - f2 * f2 * f), 0};
    }
  }
  const float z = (float)g3::SpanArgs::step(a.z, a.dz, i) * (1.0f / (1 << 24));
  const float height = (u.viewOrigin - u.depthK * inv(u.depthC - z)) * u.viewScale;  // z of the point
  if constexpr (SEEN == SURFACE) {
    r.p = s + way * (height * inv(way.z));
  } else {
    const float depth = clamp01(1 - (height - LAYER_FROM) * (1 / LAYER)) * u.size.z;
    r.p = s + way * (-depth * inv(way.z));
  }
  // (p may lie a little outside the tank, beyond the end of the triangle:
  // trace() carries on evenly there, which a limit here would not)
  r.way.x = (float)g3::SpanArgs::step(a.u, a.du, i) * (1.0f / (65536 * DIR_UNIT));
  r.way.y = (float)g3::SpanArgs::step(a.v, a.dv, i) * (1.0f / (65536 * DIR_UNIT));
  const float coarse = (float)g3::SpanArgs::step(a.r, a.dr, i) * (2.0f / (255 * 65536.0f)) - 1.0f;
  const float rest = 1 - r.way.x * r.way.x - r.way.y * r.way.y;
  // (the color has 8 bits only: it tells the sign, the rest follows)
  r.way.z = std::fabs(coarse) < 0.2f || rest < 0.02f ? coarse : (coarse < 0 ? -root(rest) : root(rest));
  r.keep = (float)g3::SpanArgs::step(a.g, a.dg, i) * (1.0f / (255 * 65536.0f));
  r.add = (float)g3::SpanArgs::step(a.b, a.db, i) * (1.0f / (255 * 65536.0f));
  return r;
}

// Between two rays, half way
inline Ray middle(const Ray &a, const Ray &b) {
  return {(a.p + b.p) * 0.5f, (a.way + b.way) * 0.5f, (a.keep + b.keep) * 0.5f, (a.add + b.add) * 0.5f};
}

// Squares of the checkerboard: the lighter ones, and how much darker the others are
constexpr float LIGHT_SQUARE = 235.0f, DARK_SQUARE = 0.60f;

inline int level(float v) { return (int)(lim(v, 0.0f, 300.0f) * 65536.0f); }

// n pixels of a wall: a and b its place in squares, l and d the levels of a
// light and a dark square, all 16.16 with their steps. (Rows start at an even
// address of 4 bytes, so the column of the dither follows from the address.)
inline void paint(uint16_t *out, int row, int n, int32_t a, int32_t da, int32_t b, int32_t db, int32_t l, int32_t dl, int32_t d, int32_t dd) {
  const uint8_t *const dither = DITHER[row];
  auto single = [&] {
    const int32_t c = ((a ^ b) & 65536) ? l : d;
    *out = grays[(c >> 16) + dither[((uintptr_t)out >> 1) & 1]];
    out++, a += da, b += db, l += dl, d += dd, n--;
  };
  if (((uintptr_t)out & 2) && n > 0) single();
  const uint32_t *const two = pairs[row];
  // Two pixels of the square the first of them lies in
  auto couple = [&] {
    const int32_t c = ((a ^ b) & 65536) ? l : d;
    *(uint32_t *)out = two[c >> 16];
    out += 2, a += da * 2, b += db * 2, l += dl * 2, d += dd * 2, n -= 2;
  };
  while (n >= 8) {
    const int32_t a1 = a + da * 7, b1 = b + db * 7;
    if (!(((a ^ a1) | (b ^ b1)) >> 16)) {
      // Mostly eight pixels lie within one square: two levels will do
      const bool light = ((a ^ b) & 65536) != 0;
      const int32_t c = light ? l : d, dc = light ? dl : dd;
      const uint32_t p = two[(c + dc * 2) >> 16], q = two[(c + dc * 6) >> 16];
      uint32_t *const o = (uint32_t *)out;
      o[0] = p, o[1] = p, o[2] = q, o[3] = q;
      out += 8, n -= 8;
      a += da * 8, b += db * 8, l += dl * 8, d += dd * 8;
    } else if (tuning::BY_TWOS) {
      for (int i = 0; i < 4; i++) couple();
    } else {
      for (int i = 0; i < 8; i++) single();
    }
  }
  if (tuning::BY_TWOS) {
    while (n >= 2) couple();
  }
  while (n > 0) single();
}

// The pixels [from, n) of the 2^LOG2 between two rays that meet the same wall
template <int LOG2>
inline void fill(uint16_t *out, int row, int from, int n, const Ray &r, const Hit &h, const Ray &s, const Hit &k) {
  constexpr float STEP = 1.0f / (1 << LOG2);
  const float lp = h.light * r.keep * LIGHT_SQUARE, lq = k.light * s.keep * LIGHT_SQUARE;
  // (the glass as a mirror from inside shows the dark room: no light, no squares)
  const int32_t l = level(lp + r.add * 255), d = level(lp * DARK_SQUARE + r.add * 255);
  const int32_t dl = (level(lq + s.add * 255) - l) >> LOG2, dd = (level(lq * DARK_SQUARE + s.add * 255) - d) >> LOG2;
  const int32_t da = (int32_t)((k.a - h.a) * (65536 * STEP)), db = (int32_t)((k.b - h.b) * (65536 * STEP));
  paint(out + from, row, n - from, (int32_t)(h.a * 65536) + da * from, da, (int32_t)(h.b * 65536) + db * from, db, l + dl * from, dl, d + dd * from, dd);
}

// The same for any two rays. Where they end on different walls, the stretch is
// halved until the edge is found; so it is on the walls beside, where the
// squares crowd towards the back.
template <int LOG2>
void stretch(const Uniforms &u, uint16_t *out, int row, int from, int n, const Ray &r, const Hit &h, const Ray &s, const Hit &k) {
  if constexpr (LOG2 > (tuning::BY_TWOS ? 1 : 0)) {
    if (h.wall != k.wall || (LOG2 > 3 && (h.wall == LEFT || h.wall == RIGHT))) {
      constexpr int HALF = 1 << (LOG2 - 1);
      const Ray m = middle(r, s);
      const Hit e = traceInline(u, m.p, m.way);
      if (from < HALF) stretch<LOG2 - 1>(u, out, row, from, std::min(n, HALF), r, h, m, e);
      if (n > HALF) stretch<LOG2 - 1>(u, out + HALF, row, std::max(from - HALF, 0), n - HALF, m, e, s, k);
      return;
    }
    if constexpr (LOG2 == 5) {
      // Along the other walls the place moves evenly, but not the light
      constexpr int HALF = 1 << (LOG2 - 1);
      const Ray m = middle(r, s);
      Hit e = {h.wall, (h.a + k.a) * 0.5f, (h.b + k.b) * 0.5f, 0};
      if (h.wall != GLASS) e.light = lightAt(u, e.wall, e.a, e.b);
      if (from < HALF) fill<LOG2 - 1>(out, row, from, std::min(n, HALF), r, h, m, e);
      if (n > HALF) fill<LOG2 - 1>(out + HALF, row, std::max(from - HALF, 0), n - HALF, m, e, s, k);
      return;
    }
    fill<LOG2>(out, row, from, n, r, h, s, k);
  } else {
    fill<LOG2>(out, row, from, n, r, h, r, h);
  }
}

template <Seen SEEN>
void shade(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Uniforms &u = *(const Uniforms *)a.user;
  uint16_t *const out = (uint16_t *)a.row + a.x;
  const int row = a.screenY & 1;
  constexpr int LOG2 = SEEN == AIR || SEEN == THROUGH_GLASS ? 5 : 4, RUN = 1 << LOG2;
  // Behind the glass and the air the rays start at the same columns in every
  // row (they are known everywhere), or bright spots would show streaks
  constexpr bool ANYWHERE = SEEN == AIR || SEEN == THROUGH_GLASS;
  int i = ANYWHERE ? -(a.screenX & (RUN - 1)) : 0;
  Ray r = rayAt<SEEN>(u, a, i);
  Hit h = traceInline(u, r.p, r.way);
  for (; i < a.n; i += RUN) {
    const int n = std::min(RUN, a.n - i), from = std::max(-i, 0);
    // The end of a short rest is taken nearer: farther out lies outside the triangle
    const int far = ANYWHERE || n > RUN / 2 ? RUN : (n > RUN / 4 ? RUN / 2 : RUN / 4);
    const Ray s = rayAt<SEEN>(u, a, i + far);
    const Hit k = traceInline(u, s.p, s.way);
    if (far == RUN) stretch<LOG2>(u, out + i, row, from, n, r, h, s, k);
    else if (far == RUN / 2) stretch<LOG2 - 1>(u, out + i, row, 0, n, r, h, s, k);
    else stretch<LOG2 - 2>(u, out + i, row, 0, n, r, h, s, k);
    r = s, h = k;
  }
}

// The vertices tell all: see Quick
void quick(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  // red: a light square / 2, green: a dark one / 2 (8 bits, up to 510)
  constexpr int SHIFT = 6;  // of DIR_UNIT
  static_assert((1 << SHIFT) == (int)DIR_UNIT);
  auto up = [](int32_t v) { return v < 0 ? 0 : (v > (149 << 16) ? 299 << 16 : v * 2); };
  const int32_t r1 = g3::SpanArgs::step(a.r, a.dr, a.n), g1 = g3::SpanArgs::step(a.g, a.dg, a.n);
  const int32_t l = up(a.r), d = up(a.g);
  // (a division only where the light is not even)
  int32_t dl = a.dr * 2, dd = a.dg * 2;
  if (up(r1) != r1 * 2 || l != a.r * 2) dl = (up(r1) - l) / a.n;
  if (up(g1) != g1 * 2 || d != a.g * 2) dd = (up(g1) - d) / a.n;
  paint((uint16_t *)a.row + a.x, a.screenY & 1, a.n, a.u >> SHIFT, a.du >> SHIFT, a.v >> SHIFT, a.dv >> SHIFT, l, dl, d, dd);
}

void pass(const g3::VertexShaderContext &, const g3::VertexIn &in, uint16_t, g3::VertexOut &out) {
  constexpr float K = 1.0f / 255;
  out.color = {(float)g2::colorR(in.color) * K, (float)g2::colorG(in.color) * K, (float)g2::colorB(in.color) * K};
}

}  // namespace

g3::Shader shaderFor(Seen seen, const Uniforms *u) {
  static constexpr g3::SpanShader SPANS[] = {shade<AIR>, shade<THROUGH_GLASS>, shade<SURFACE>, shade<UNDERSIDE>, quick, nullptr};
  g3::Shader s = {};
  s.vertex = pass, s.span = SPANS[seen], s.user = (void *)u;
  s.flags = g3::ShaderFlags::UV;
  return s;
}

void quickVertex(g3::Vertex &v, const Hit &h, float keep, float add) {
  const float l = h.light * keep * LIGHT_SQUARE;
  auto half = [add](float v) { return (int)std::min((v + add * 255) * 0.5f + 0.5f, 255.0f); };
  v.uv = {h.a * DIR_UNIT, h.b * DIR_UNIT};
  v.color = g2::makeColor(half(l), half(l * DARK_SQUARE), 0);
}

void initShaders() {
  for (int i = 0; i < GRAYS; i++) {
    const int g = std::min(i, 255) >> 2;
    const uint16_t c = (uint16_t)((g >> 1) << 11 | g << 5 | g >> 1);
    grays[i] = (uint16_t)(c << 8 | c >> 8);
  }
  for (int row = 0; row < 2; row++)
    for (int i = 0; i < GRAYS; i++) pairs[row][i] = grays[std::min(i + DITHER[row][0], GRAYS - 1)] | (uint32_t)grays[std::min(i + DITHER[row][1], GRAYS - 1)] << 16;
}

void setSize(Uniforms &u, const Size &s) {
  u.size = s;
  u.invTileX = (float)s.tilesX / (2 * s.x), u.invTileY = (float)s.tilesY / (2 * s.y), u.invTileZ = (float)s.tilesZ / s.z;
  u.mapX = (float)MAP / (float)s.tilesX, u.mapY = (float)MAP / (float)s.tilesY, u.mapZ = (float)MAP / (float)s.tilesZ;
}

// All light comes in through the glass, from a wide soft lamp and a dim room:
// each place of a wall adds up what it sees of them through the opening. The
// rim of the tank thus throws a soft shadow, and the corners are darker.
void bakeLight(LightMap &map, const Size &s, const vec3f &toLamp) {
  constexpr int GRID = 14;
  for (int wall = 0; wall < WALLS; wall++)
    for (int j = 0; j < MAP; j++)
      for (int i = 0; i < MAP; i++) {
        const float a = ((float)i + 0.5f) / MAP, b = ((float)j + 0.5f) / MAP;
        static constexpr vec3f NORMAL[WALLS] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}};
        const vec3f p = onWall(s, wall, a, b), n = NORMAL[wall];
        float sum = 0;
        for (int y = 0; y < GRID; y++)
          for (int x = 0; x < GRID; x++) {
            const vec3f o = {(((float)x + 0.5f) * 2 / GRID - 1) * s.x, (((float)y + 0.5f) * 2 / GRID - 1) * s.y, 0.6f};
            const vec3f d = o - p;
            const float r2 = dot(d, d) + 1.0f, r = inv(root(r2));
            const float facing = dot(d, n) * r;
            if (facing <= 0) continue;
            float lamp = std::max(0.0f, dot(d, toLamp) * r);
            lamp *= lamp, lamp *= lamp, lamp *= lamp, lamp *= lamp;
            sum += facing * (d.z * r) * inv(r2) * (0.22f + 2.6f * lamp);
          }
        sum *= 4 * s.x * s.y / (GRID * GRID) / 3.14159f;
        // What the walls throw on each other
        const float in = wall == BACK ? 1.0f : a;
        map.v[wall][j][i] = 0.30f + 0.08f * (1 - in) + sum * 2.1f;
      }
}

}  // namespace tank
