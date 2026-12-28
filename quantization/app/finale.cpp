// MOON, CITY, EARTH: the end. Everything is rounded, and rounded again.

#include <cstring>

#include "cloud_texture.hpp"
#include "facade.hpp"
#include "scenes.hpp"
#include "voxels.hpp"

namespace demo {
namespace {
struct State {
  Quads quads;
  Voxels voxels;
  // MOON: how bright its ground is, by the angles, and as seen from the front
  uint8_t *moon, *face;
  uint16_t *bank, *wisp, *body;  // its clouds, copied from flash: read for every pixel
  Facade facade;                 // CITY
};
State *s;
constexpr int MOON_U = 32, MOON_V = 20, FACE = 24;

// Fields of dark and light on a ball
float seas(const vec3f &n, float scale, uint32_t seed) {
  const float a = g2::valueNoise(n.x * scale + 7 + n.z * 0.9f * scale, n.y * scale + 5 - n.z * 0.7f * scale, seed);
  return 0.65f * a + 0.35f * g2::valueNoise(n.x * scale * 2.3f - n.z * scale, n.y * scale * 2.3f + 11 + n.z * scale, seed + 1);
}

// A ball of quads, colors at its vertices: color(normal, number); 0: a hole
template <class Color>
void ball(Quads &q, const vec3f &m, float r, int nu, int nv, Color color) {
  constexpr int MOST = 33;
  struct Point {
    vec3f p;
    g2::Color c;
  };
  static Point rows[2][MOST];
  for (int j = 0; j <= nv; j++) {
    const float a = (float)j / nv * 0.5f;
    for (int i = 0; i <= nu && i < MOST; i++) {
      const float b = (float)i / nu;
      const vec3f n = {sinT(a) * cosT(b), cosT(a), sinT(a) * sinT(b)};
      rows[j & 1][i] = {m + n * r, color(n, j * (nu + 1) + i)};
    }
    if (!j) continue;
    const Point *u = rows[(j - 1) & 1], *d = rows[j & 1];
    for (int i = 0; i < nu; i++) {
      if (!d[i].c || !d[i + 1].c || !u[i].c || !u[i + 1].c) continue;
      q.smooth(d[i + 1].p, d[i].p, u[i].p, u[i + 1].p, d[i + 1].c, d[i].c, u[i].c, u[i + 1].c);
    }
  }
}
g2::Color scaled(g2::Color c, float k) {
  return g2::makeColorF(clamp01((c >> 16 & 255) * k / 255), clamp01((c >> 8 & 255) * k / 255), clamp01((c & 255) * k / 255));
}
// What all three need; each has memory of its own besides
void take(Ctx &c) {
  s = c.pool.take<State>(1);
  s->quads.init(c.pool);
  s->voxels.grid = c.pool.take<uint8_t>(Voxels::BYTES);
}
}  // namespace

void earthEnter(Ctx &c) {
  take(c);
  c.start3d();
}

void cityEnter(Ctx &c) {
  take(c);
  // Four kinds of buildings, 16 texels wide each; the same for those in front, darker
  Facade &f = s->facade;
  f.init(c.pool, 128, 64, false);
  for (int i = 0; i < 2; i++) {
    const Rgb wall = i ? Rgb{0.013f, 0.015f, 0.023f} : Rgb{0.050f, 0.056f, 0.080f}, glass = wall * (i ? 1.9f : 0.62f);
    const float lit = i ? 0.24f : 0.20f;
    const int x = i * 64;
    f.paint(x, 8, 2, 2, 1, 1, wall, glass, lit, 11 + i);
    f.paint(x + 16, 5, 3, 2, 2, 1, wall * 0.8f, glass, lit, 22 + i);
    f.paint(x + 32, 8, 2, 4, 1, 3, wall * 1.15f, glass, lit * 0.9f, 33 + i);
    f.paint(x + 48, 4, 4, 3, 3, 1, wall * 0.9f, glass, lit * 1.3f, 44 + i);
  }
  c.start3d();
}

void moonEnter(Ctx &c) {
  take(c);
  s->bank = c.pool.take<uint16_t>(CLOUD_BANK_W * CLOUD_BANK_H);
  s->wisp = c.pool.take<uint16_t>(CLOUD_WISP_W * CLOUD_WISP_H);
  s->body = c.pool.take<uint16_t>(CLOUD_BODY_W * CLOUD_BODY_H);
  std::memcpy(s->body, CLOUD_BODY, sizeof(CLOUD_BODY));
  std::memcpy(s->bank, CLOUD_BANK, sizeof(CLOUD_BANK));
  std::memcpy(s->wisp, CLOUD_WISP, sizeof(CLOUD_WISP));
  auto ground = [](const vec3f &n) { return (uint8_t)(255 * smooth(0.40f, 0.62f, seas(n, 2.1f, 4))); };
  s->face = c.pool.take<uint8_t>(FACE * FACE);
  for (int i = 0; i < FACE * FACE; i++) {
    const float x = (float)(i % FACE) * (2.0f / (FACE - 1)) - 1, y = (float)(i / FACE) * (2.0f / (FACE - 1)) - 1;
    s->face[i] = ground({x, y, std::sqrt(maxf(0, 1 - x * x - y * y))});
  }
  s->moon = c.pool.take<uint8_t>((MOON_U + 1) * (MOON_V + 1));
  for (int j = 0; j <= MOON_V; j++) {
    const float a = (float)j / MOON_V * 0.5f;
    for (int i = 0; i <= MOON_U; i++) {
      const float b = (float)i / MOON_U;
      s->moon[j * (MOON_U + 1) + i] = ground({sinT(a) * cosT(b), cosT(a), sinT(a) * sinT(b)});
    }
  }
  c.start3d();
}

void moonUpdate(Ctx &c, float t) {
  Quads &q = s->quads;
  Stage g(c, q, t + 2);
  g.t = t;
  g.bands = 0.05f;
  g.sheen = 0.35f;
  g.tint = {0.95f, 0.95f, 0.90f};
  static const float KEY[6] = {0.30f, 0.80f, 0.95f, 0.20f, 0.86f, 0.10f};
  for (int i = 0; i < 6; i++) g.key[i] = KEY[i];
  g.fog = {0.020f, 0.026f, 0.042f};
  const float k = t / 12;
  g.look({6 - 9 * k, -9 + 2 * k, 44 - 7 * k}, {0, -1.0f, 0}, 0.05f - 0.08f * k, 36, 5, 200);
  // From the lower left over it
  const float line = -13 + 3.0f * maxf(0, t - 2.2f);
  auto taken = [&](const vec3f &p) { return line - (p.x * 0.75f + p.y * 0.65f); };
  auto gray = [&](const vec3f &n, uint8_t ground) {
    const float l = clamp01(0.30f + 0.75f * (n.x * -0.40f + n.y * 0.35f + n.z * 0.80f));
    return (0.44f + (0.56f / 255) * ground) * l;
  };
  auto faceAt = [&](const vec3f &n) {
    const int x = (int)((clampf(n.x, -1, 1) + 1) * (0.5f * (FACE - 1)) + 0.5f), y = (int)((clampf(n.y, -1, 1) + 1) * (0.5f * (FACE - 1)) + 0.5f);
    return s->face[y * FACE + x];
  };
  // Behind the solid part of the clouds nothing is put
  constexpr float SOLID = -6.0f, BANK_Z = 16;
  auto behind = [&](const vec3f &p, float r) { return g.eye.y + (p.y + r - g.eye.y) * (g.eye.z - BANK_Z) / (g.eye.z - p.z) < SOLID - 0.2f; };
  // The clouds: a bank below, only its upper edge translucent (that is what
  // costs); two streaks across the moon. Where the moon stands behind them
  // they are bright
  {
    constexpr uint32_t FLAGS = g3::MaterialFlags::VERTEX_COLOR | g3::MaterialFlags::TEXTURE;
    static g3::Texture tex[3];  // (the renderer keeps pointers)
    static g3::Material mat[3];
    tex[0] = g2::makeSurface(g2::PixelFormat::ARGB4444, CLOUD_BANK_W, CLOUD_BANK_H, s->bank);
    tex[1] = g2::makeSurface(g2::PixelFormat::ARGB4444, CLOUD_WISP_W, CLOUD_WISP_H, s->wisp);
    tex[2] = g2::makeSurface(g2::PixelFormat::RGB565_SWAPPED, CLOUD_BODY_W, CLOUD_BODY_H, s->body);
    for (int i = 0; i < 3; i++) mat[i] = {{1, 1, 1, 1}, {0, 0, 0, 1}, &tex[i], i < 2 ? g3::BlendMode::ALPHA : g3::BlendMode::NONE, 0, 0, 0, FLAGS};
    struct Card {
      int kind;
      float y0, y1, z, wide, speed, from, level;  // wide: of one repetition of the texture
    };
    static const Card CARDS[] = {{2, -15.8f, SOLID, 16, 46, 0.0050f, 0.62f, 0.75f}, {0, SOLID, 1.0f, 16, 46, 0.0050f, 0.62f, 0.75f}, {1, 1.9f, 4.1f, 14.5f, 40, 0.0065f, 0.30f, 0.95f}, {1, 5.3f, 7.1f, 13.5f, 34, 0.0040f, 0.74f, 0.95f}};
    const float red = smooth(4, 10, t) * 0.75f;
    const Rgb moon = mixRgb(Rgb{0.92f, 0.95f, 1.0f}, Rgb{0.92f, 0.22f, 0.15f}, red);
    for (const Card &a : CARDS) {
      constexpr int NX = 7, NY = 2;
      static g3::Vertex v[(NX + 1) * (NY + 1)];
      static uint16_t index[NX * NY * 6];
      // As wide as the picture there
      const float half = (g.eye.z - a.z) * 0.325f * (float)c.w / c.h + 1.5f, mid = g.eye.x * a.z / g.eye.z;
      for (int j = 0; j <= NY; j++) {
        for (int i = 0; i <= NX; i++) {
          g3::Vertex &o = v[j * (NX + 1) + i];
          const float x = mid + ((float)i / NX * 2 - 1) * half, y = mix(a.y0, a.y1, (float)j / NY);
          // (as seen from the eye: how far from the middle of the moon)
          const float k = g.eye.z / (g.eye.z - a.z), dx = g.eye.x + (x - g.eye.x) * k, dy = g.eye.y + (y - g.eye.y) * k;
          const float near = 1 / (1 + 0.0065f * (dx * dx + dy * dy * 0.7f));
          o.position = {x, y, a.z};
          o.uv = {x / a.wide + a.from + t * a.speed, 0.985f - 0.97f * (float)j / NY};
          o.color = toColor(moon * ((0.14f + 0.86f * near) * a.level));
        }
      }
      int n = 0;
      for (int j = 0; j < NY; j++) {
        for (int i = 0; i < NX; i++) {
          const int p = j * (NX + 1) + i, k[6] = {p, p + 1, p + NX + 2, p, p + NX + 2, p + NX + 1};
          for (int e : k) index[n++] = (uint16_t)e;
        }
      }
      const g3::VertexBuffer vb = {(NX + 1) * (NY + 1), v};
      const g3::Primitive p = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)n, &vb, index, &mat[a.kind]};
      c.g3d.putPrimitive(p);
    }
  }
  if (line > -13) {
    auto color = [&](const vec3f &p, uint32_t, g2::Color *cs) {
      const float l = 0.45f + 0.75f * gray(p * (1.0f / 10), faceAt(p * (1.0f / 10)));
      for (int i = 0; i < 6; i++) cs[i] = scaled(cs[i], l);
    };
    const float swap = t - 8.0f;
    auto hull = [&](float size, int n, float from, float to) {
      const float org = -n * size * 0.5f;
      s->voxels.put(
          g, {org, org, org}, size, n, n, n,
          [&](int x, int y, int z) {
            const vec3f p = {org + (x + 0.5f) * size, org + (y + 0.5f) * size, org + (z + 0.5f) * size};
            if (p.z < -3) return -1.0f;
            const float r2 = g3::dot(p, p), in = 10.2f - size * 1.3f;
            if (r2 > 10.2f * 10.2f || r2 < in * in || behind(p, size * 0.5f)) return -1.0f;
            const float own = 1.6f * g2::hash01(x, y, z);
            const float m = swap * 3.4f - (p.x * 0.75f + p.y * 0.65f + 9.0f) - own;  // when the large ones take over
            if (m < from || m >= to) return -1.0f;
            return from > -50 ? minf(1, 0.6f + m) : (taken(p) - own) * 0.6f;
          },
          color, [](int, int, int, uint32_t, vec3f &) {});
    };
    hull(1.5f, 14, -99, 0);
    if (swap > 0) hull(3.0f, 8, 0, 99);
  }
  if (line < 13) {
    ball(q, {0, 0, 0}, 9.6f, MOON_U, MOON_V, [&](const vec3f &n, int at) {
      if (n.z < -0.25f || behind(n * 9.6f, 1.6f)) return (g2::Color)0;
      const float d = taken(n * 9.6f);
      if (d > 3.6f) return (g2::Color)0;  // (there the smaller red one is seen)
      const float l = gray(n, s->moon[at]);
      if (d > 1.6f) return toColor(g.hot * (0.25f + 0.55f * g.pulse));
      return toColor(mixRgb(Rgb{1.0f, 0.98f, 0.90f} * l, g.hot, clamp01(d * 0.6f + 0.4f)));
    });
  }
  if (line > -8) {
    ball(q, {0, 0, 0}, 8.6f, 16, 9, [&](const vec3f &n, int) { return n.z < -0.35f || behind(n * 8.6f, 3.0f) || taken(n * 8.6f) < 1.0f ? (g2::Color)0 : toColor(g.hot * (0.35f + 0.55f * g.pulse)); });
  }
  g.done();
  glitch(c, maxf(0.8f * burst(t, 2.2f, 0.4f), 0.7f * burst(t, 8.0f, 0.35f)));
  c.post.fade = maxf(1 - smooth(0, 1.2f, t), smooth(11.4f, 12, t));
}

void cityUpdate(Ctx &c, float t) {
  Quads &q = s->quads;
  Stage g(c, q, t + 4);
  g.t = t;
  g.bands = 0.03f;
  static const float KEY[6] = {0.34f, 0.52f, 0.80f, 0.10f, 0.44f, 0.10f};
  for (int i = 0; i < 6; i++) g.key[i] = KEY[i];
  g.fog = {0.030f, 0.030f, 0.046f};
  g.fogFrom = 26, g.fogTo = 90;
  const float k = smooth(0, 12, t);
  g.look({-8 + 13 * k, 3.6f + 5.5f * k, 25 + 2 * k}, {-0.5f + k, 4.2f, 0}, 0.02f, 40, 1, 200);
  constexpr int NX = 28, NY = 10, NZ = 5;
  auto high = [](int x, int z) {
    const float mid = 1 - std::fabs(x - 13.5f) / 17;
    const float h = hashf(x * 16 + z + 800);
    return 1.0f + mid * mid * (2.0f + 6.6f * h * h) + (z == 2 && x == 12 ? 1.5f : 0);
  };
  // When a column is taken: from a place in the middle
  auto from = [](float x, float z) { return 1.4f + (std::fabs(x - 11.5f) + z * 0.6f) * 0.27f; };
  const float X0 = -NX * 0.5f;
  // Rounded to 1, then 2, then 4: the heap grows as it gets coarser
  const float up1 = 5.6f, up2 = 8.6f;
  auto put = [&](float size, float begin, float end, float grow) {
    const int nx = (int)(NX / size), ny = size > 1 ? (int)((NY + 2) / size) : NY + 1, nz = (int)((NZ + 2) / size);
    const float x0 = -nx * size * 0.5f, z0 = 3.0f - nz * size;
    s->voxels.put(
        g, {x0, 0, z0}, size, nx, ny, nz,
        [&](int x, int y, int z) {
          const float cx = (x + 0.5f) * size, cz = (nz - 0.5f - z) * size;
          const float wait = std::fabs(cx - 11.5f) * 0.12f + 0.5f * g2::hash01(x, y, z);
          if (t >= end + wait) return -1.0f;
          float h = 0;
          for (int i = 0; i < (int)size; i++) h = maxf(h, high(minf(cx - size * 0.5f + i, NX - 1), minf(cz, NZ - 1)));
          if ((y + 0.5f) * size > h * grow || (size < 2 && z < nz - 3 && y < 3)) return -1.0f;
          if (begin > 0) return t < begin + wait ? -1.0f : minf(1, 0.5f + (t - begin - wait) * 2);
          return (t - from(cx, cz) - 0.7f * hashf(x * 9 + (int)cz)) * 1.2f;
        });
    // The red between them
    if (t > 2) {
      const float w = minf((t - 1.4f) / 0.27f * 0.8f, NX * 0.5f);
      for (int i = 0; i < nx; i++) {
        const float cx = (i + 0.5f) * size;
        if (std::fabs(cx - 11.5f) > w - 1.5f || t < begin + 0.4f || t > end + 1) continue;
        float h = 0;
        for (int j = 0; j < (int)size; j++) h = maxf(h, high((int)minf(cx - size * 0.5f + j, NX - 1), 0));
        q.rect(x0 + i * size, 0, x0 + (i + 1) * size, maxf(0.5f, minf((float)(int)(h * grow / size + 0.5f), (float)ny) * size - size * 0.45f), 3.0f - size * 0.75f, toColor(g.hot * g.pulse));
      }
    }
  };
  if (t < up1 + 3) put(1, 0, up1, 1);
  if (t > up1 && t < up2 + 3) put(2, up1, up2, 1.12f);
  if (t > up2) put(4, up2, 99, 1.3f);
  // The side of a building that is seen, with its windows
  auto front = [&](const vec3f &m, float wide, float high, float deep, int column, uint32_t h) {
    constexpr float TEXELS = 11;  // per unit
    const float z = m.z + deep, w = minf(2 * wide * TEXELS, 15), v = (float)(h & 63);
    s->facade.put(g, {m.x - wide, m.y - high * 0.5f, z}, {m.x + wide, m.y - high * 0.5f, z}, {m.x + wide, m.y + high * 0.5f, z}, {m.x - wide, m.y + high * 0.5f, z}, column, v, column + w, v + high * TEXELS);
  };
  for (int z = 0; z < NZ; z++) {
    for (int x = 0; x < NX; x++) {
      const float age = t - from(x + 0.5f, z) - 0.7f * hashf(x * 9 + z);
      if (age > 0.9f) continue;
      const float h = high(x, z);
      if (z > 1 && h < high(x, z - 1) && h < high(x, z - 2)) continue;  // (hidden)
      const float l = 0.34f + 0.05f * (float)(g2::hash32(x + z * 40) & 3);
      const vec3f m = {X0 + x + 0.5f, h * 0.5f, 2.5f - z};
      if (g.out(m, h)) continue;
      g2::Color cs[6];
      for (int i = 0; i < 6; i++) cs[i] = toColor(g.fogged(mixRgb(Rgb{0.070f, 0.078f, 0.110f} * (0.3f + g.key[i]), g.hot * 0.7f, age > 0 ? 0.5f + 0.5f * (g.tick & 1) : 0), m));
      if (age > 0) {
        q.box(m, {l, h * 0.5f, l}, z ? 20 : 23, cs);
        continue;
      }
      q.box(m, {l, h * 0.5f, l}, z ? 4 : 7, cs);
      const uint32_t b = g2::hash32(x * 71 + z * 13 + 5);
      front(m, l, h, l, (int)(b & 3) * 16, b >> 4);
    }
  }
  s->facade.flush(g);
  // Before them the lower parts of the city, still as they were: dark, their
  // roofs in the light of the sky. The feet of the heap stand between them
  {
    static const float ROW[3][5] = {{5.4f, 1.35f, 15, 1.0f, 1.9f}, {8.8f, 1.55f, 12, 0.8f, 1.4f}, {12.8f, 1.60f, 9, 0.6f, 1.2f}};  // z, from one to the next, count, height
    const float redder = smooth(2, 9, t);
    for (int j = 2; j >= 0; j--) {
      const float *r = ROW[j];
      const int first = g3::floorInt(g.eye.x * r[0] / g.eye.z / r[1]) - (int)r[2] / 2;
      for (int i = 0; i < (int)r[2]; i++) {
        const int n = first + i;
        const uint32_t b = g2::hash32((uint32_t)(n * 97 + j * 1009 + 40000));
        const float h = r[3] + r[4] * hashf(b) * hashf(b + 1) * 1.4f, wide = r[1] * (0.34f + 0.13f * hashf(b + 2)), deep = 0.45f + 0.5f * hashf(b + 3);
        const vec3f m = {(n + 0.5f) * r[1] + 0.2f * hashf(b + 4), h * 0.5f, r[0] + 1.3f * (hashf(b + 5) - 0.5f)};
        if (g.out(m, maxf(h * 0.5f, wide) + 0.3f)) continue;
        const Rgb body = Rgb{0.013f, 0.015f, 0.023f} * (0.8f + 0.5f * hashf(b + 6)), roof = mixRgb({0.055f, 0.045f, 0.048f}, {0.085f, 0.018f, 0.014f}, redder);
        const g2::Color cs[6] = {toColor(body * 1.6f), toColor(body * 1.6f), toColor(roof), 0, toColor(body), 0};
        q.box(m, {wide, h * 0.5f, deep}, j ? 4 : 7, cs);
        front(m, wide, h, deep, 64 + (int)(b & 3) * 16, b >> 5);
      }
    }
    s->facade.flush(g);
  }
  // Far away, here and there on the horizon, more of them: black
  for (int k = 0; k < 14; k++) {
    const uint32_t b = g2::hash32(k * 53 + 7000);
    const float x = -47 + 7.0f * k + 4 * hashf(b), high = 0.9f + 1.5f * hashf(b + 1);
    const int count = 3 + (int)(b >> 8) % 4;
    for (int i = 0; i < count; i++) {
      const float mid = 1 - std::fabs((i + 0.5f) / count * 2 - 1), w = 0.30f + 0.35f * hashf(b + 10 + i), at = x + (i - count * 0.5f) * 0.95f;
      q.rect(at - w, -1.6f, at + w, -1 + high * (0.35f + 0.65f * mid) * (0.6f + 0.6f * hashf(b + 20 + i)), -38, toColor({0.006f, 0.007f, 0.011f}));
    }
  }
  // The glow of the city on the sky, and on the streets before it
  const Rgb sky = mixRgb({0.38f, 0.26f, 0.22f}, g.hot * 0.42f, smooth(2, 9, t));
  q.fade({-90, -1, -40}, {90, -1, -40}, {90, 24, -40}, {-90, 24, -40}, toColor(sky), toColor(g.fog * 0.6f));
  q.fade({-60, 0, 30}, {60, 0, 30}, {60, 0, 2.4f}, {-60, 0, 2.4f}, toColor({0.008f, 0.009f, 0.014f}), toColor(sky * 0.26f));
  putLeaving(g, t - 4, 22, -12, 1, 3, 1, 24, 7, 16);
  g.done();
  glitch(c, maxf(0.8f * burst(t, 1.4f, 0.35f), maxf(0.7f * burst(t, up1, 0.35f), 0.8f * burst(t, up2, 0.4f))));
  c.post.fade = maxf(1 - smooth(0, 1.0f, t), smooth(11.6f, 12, t));
}

void earthUpdate(Ctx &c, float t) {
  // 0..20: up from the lights; 20..32: the globe
  Quads &q = s->quads;
  Stage g(c, q, t + 1);
  g.t = t;
  g.bands = 0.16f;
  g.sheen = 0.5f;
  static const float KEY[6] = {0.98f, 0.12f, 0.58f, 0.14f, 0.26f, 0.10f};
  for (int i = 0; i < 6; i++) g.key[i] = KEY[i];
  g.fog = {0.004f, 0.005f, 0.009f};
  // The height over the ground grows by the same factor every second; one
  // unit of the scene is the height, so nothing gets too large or small
  constexpr float R = 1.0f;
  const float height = std::exp(mix(-7.6f, 0.75f, smooth(-4, 20, t) * 1.0744f - 0.0744f)) * (1 + 0.55f * smooth(20, 30, t));
  const float unit = 1 / height, radius = R * unit;
  // The ground straight below is (0, 0, 0), the center of the globe below it
  const vec3f mid = {0, -radius, 0};
  const float tilt = smooth(0, 17, t);  // from the horizon to straight down
  const float turn = t * 0.008f;
  const vec3f from = {0, 1, 0};
  const vec3f at = {0.0f, mix(0.80f, 0, tilt) - 0.10f * (1 - tilt), -1.0f + 0.9995f * tilt};
  const float voxel = t - 18.0f;
  // At the end around it, to where three sides of a cube are seen
  const float round = smooth(18.5f, 27.5f, t);
  const float down = 0.150f * round, side = 0.115f * smooth(19.5f, 29, t);
  const vec3f out = {sinT(down) * sinT(side) * 1.0f, cosT(down), sinT(down) * cosT(side)};
  const float far = 2.2f * radius + 4;
  if (round > 0) g.look(mid + out * (radius + 1), mid + vec3f{0, 0, -0.0005f * radius}, 0, 50, 0.08f, minf(far, 6000));
  else g.look(from, {at.x, at.y - tilt, at.z}, 0, 50, 0.08f, minf(far, 6000));

  auto place = [&](float theta, float phi, float lift) {
    // theta: angle at the center, turns; for small ones without cancellation
    const float st = sinT(theta), h = sinT(theta * 0.5f), y = -2 * h * h;
    const float r = radius * (1 + lift);
    return vec3f{r * st * cosT(phi), radius * y + radius * lift, r * st * sinT(phi)};
  };
  constexpr float TURN = 1 / (2 * PI);
  auto land = [&](const vec3f &n) { return seas(n, 1.6f, 21); };
  // How far the cubes have come, radians
  const float wave = height * 1.35f * smooth(2.0f, 14, t) * smooth(1.8f, 5, t);
  // Lights along streets, highways, coasts: the same density at every height
  if (voxel < 3) {
    constexpr float EACH = 0.0030f;  // of the logarithm of the distance
    const float l0 = std::log(maxf(height * 0.06f, wave)), l1 = minf(std::log(4 * height + 0.02f), 0.45f);
    int i = (int)((l0 + 10) / EACH);
    const int last = (int)((l1 + 10) / EACH);
    float l = i * EACH - 10, th = std::exp(l);
    const float turnCos = cosT(turn), turnSin = sinT(turn);
    for (; i < last; i++, l += EACH, th *= 1 + EACH + EACH * EACH * 0.5f) {
      const uint32_t h = g2::hash32(i * 13 + 1);
      const float ph = hashf(h);
      float x = th * cosT(ph), z = th * sinT(ph);
      // On a grid as wide as the distance asks for
      const float grid = std::ldexp(0.30f, g3::floorInt(l * 1.4427f));
      if (h & 0x10000) x = (float)g3::floorInt(x / grid + 0.5f) * grid;
      else z = (float)g3::floorInt(z / grid + 0.5f) * grid;
      const float r = std::sqrt(x * x + z * z);
      if (r < 1e-6f || r < wave) continue;
      // (as place(), the direction being at hand)
      const float half = sinT(r * (0.5f * TURN)), flat = radius * sinT(r * TURN) / r;
      const vec3f p = {flat * (x * turnCos - z * turnSin), -2 * half * half * radius, flat * (x * turnSin + z * turnCos)};
      if (g.out(p, 0)) continue;
      const vec3f n = g3::normalize(p - mid);
      if (g3::dot(g.eye - p, n) <= 0 || (th > 0.05f && land(n) < 0.47f)) continue;  // behind; on the sea
      const float dist = g3::length(p - g.eye), dot = 0.0025f * dist * (0.7f + 0.9f * hashf(h + 2));
      const float tw = 0.75f + 0.25f * sinT(t * 0.9f + ph * 7);
      const Rgb col = ((h & 0x700) ? coldLight(h >> 11) : Rgb{0.86f, 0.94f, 1.0f}) * tw;
      const vec3f u = g.right * dot, v = g.up * dot, m = p + n * (dot * 2);
      q.put(m - u - v, m + u - v, m + u + v, m - u + v, toColor(col));
    }
  }
  // The cubes on the ground: a lattice that doubles whenever the height has
  // doubled. Eight close up, and are one
  if (t > 1.8f && voxel < 3) {
    const float l = std::log2(height * 0.225f), level = (float)g3::floorInt(l), f = l - level;
    const float cell = std::exp2(level + 1) * 0.5f;  // radians
    const float close = smooth(0.80f, 1, f), fresh = 1 - smooth(0, 0.14f, f);
    const float fill = mix(0.86f, 1.0f, maxf(close, fresh));
    const int n = 1 + (int)(minf(wave, height * 1.1f) / cell);
    for (int z = -n; z < n; z++) {
      for (int x = -n; x < n; x++) {
        const float cx = (x + 0.5f) * cell, cz = (z + 0.5f) * cell, r = std::sqrt(cx * cx + cz * cz);
        const uint32_t h = g2::hash32((uint32_t)(x * 71 + z * 1931) + (uint32_t)((int)level * 577));
        const float age = (wave * (0.80f + 0.35f * hashf(h)) - r) / (0.22f * wave);
        if (age < 0 || r > 1.35f) continue;
        const float gone = voxel - (1 - std::cos(r)) * 1.3f - 0.3f;
        if (gone > 0.5f) continue;
        const vec3f g0 = place(r * TURN, std::atan2(cz, cx) * TURN, 0);
        const float e = cell * unit, own = hashf(h + 1);
        const float half = e * 0.5f * fill * (age < 1 ? 0.5f + 0.6f * age - 0.1f * age * age : 1);
        const vec3f m = g0 + vec3f{0, e * (0.15f + 0.9f * own * own * (1 - close)), 0};
        if (g.out(m, e)) continue;
        g.cube(m, half, h, age < 1 ? 0.7f * (1 - age) : 0.10f * fresh, 1, 31, 0.5f);
      }
    }
  }
  if (voxel > 0) {
    // The globe itself, rounded to 12, 8, 4 and at last to 2: there it stays, the red
    // between the eight, which move apart a little
    static const struct {
      int n;
      float from, to;
    } LEVEL[] = {{12, 0.3f, 5.5f}, {8, 5.5f, 8.0f}, {4, 8.0f, 9.8f}, {2, 9.8f, 99}};
    for (const auto &l : LEVEL) {
      if (voxel < l.from || voxel > l.to + (l.n > 4 ? 1.6f : 0)) continue;
      const float size = 2.04f * radius / l.n, spread = l.n > 4 ? 1.6f : 0.0f;
      const float inside = radius * (l.n > 8 ? 0.90f : (l.n > 2 ? 0.72f : 0.88f)) * (l.n < 12 ? 1 : smooth(0.3f, 3.0f, voxel));
      g2::Color cs[6];
      const float apart = l.n == 2 ? smooth(11.2f, 11.9f, voxel) : 0;
      for (int i = 0; i < 6; i++) cs[i] = toColor(g.hot * (g.pulse + 0.35f * apart));
      const float org = -l.n * size * 0.5f;
      s->voxels.put(
          g, mid + vec3f{org, org, org}, size, l.n, l.n, l.n,
          [&](int x, int y, int z) {
            const vec3f p = {org + (x + 0.5f) * size, org + (y + 0.5f) * size, org + (z + 0.5f) * size};
            const float d = g3::length(p) / radius;
            if (l.n > 2 && (d > 1.02f || d < 1.0f - 2.5f / l.n)) return -1.0f;
            if (l.n > 2 && g3::dot(p, out) < -0.35f * radius) return -1.0f;
            const float way = (1 - p.y / radius) * 0.5f + 0.5f * g2::hash01(x, y, z);  // from the point below outwards
            const float a = voxel - l.from - way * (l.n == 12 ? 2.6f : spread);
            if (a < 0 || voxel > l.to + way * spread) return -1.0f;
            return l.n == 12 ? a * 1.6f : minf(1, 0.5f + a * 1.5f);
          },
          [&](const vec3f &p, uint32_t, g2::Color *k) {
            const float shade = l.n > 4 ? 0.62f + 0.75f * smooth(0.46f, 0.54f, land(g3::normalize(p - mid))) : 1.0f;
            for (int i = 0; i < 6; i++) k[i] = scaled(k[i], shade);
          },
          [](int, int, int, uint32_t, vec3f &) {}, l.n > 4 ? 0.88f : 0.94f - 0.05f * apart);
      if (l.n == 12 || l.n == 8) ball(q, mid, inside, 14, 8, [&](const vec3f &, int) { return cs[0]; });
      else if (l.n > 1) q.box(mid, {inside, inside, inside}, 63, cs);
    }
  }
  // The globe: rings around the point below, each wider than the last
  // (it draws back and turns red as the cubes take over)
  if (voxel < 2.9f) {
    constexpr int RINGS = 14, SIDES = 22;
    const float back = -0.10f * smooth(0.2f, 2.0f, voxel), over = smooth(0, 1.6f, voxel);
    struct Point {
      vec3f p;
      g2::Color c;
    };
    static Point rows[2][SIDES + 1];
    for (int j = 0; j <= RINGS; j++) {
      const float k = (float)j / RINGS, first = 0.25f * height;
      const float a = j ? minf(first * std::exp(k * std::log(maxf(3.0f / first, 2.0f))), 3.0f) * TURN : 0;
      for (int i = 0; i <= SIDES; i++) {
        const vec3f p = place(a, (float)i / SIDES + turn, back), n = g3::normalize(p - mid), v = g3::normalize(g.eye - p);
        const float ground = smooth(0.46f, 0.54f, land(n)), day = clamp01(n.x * 1.3f - 0.45f);
        Rgb col = mixRgb({0.014f, 0.022f, 0.046f}, {0.040f, 0.038f, 0.036f}, ground) + mixRgb({0.05f, 0.14f, 0.32f}, {0.26f, 0.24f, 0.18f}, ground) * day;
        // Air: blue where the look grazes it
        const float graze = 1 - clamp01(g3::dot(v, n));
        col = col + Rgb{0.07f, 0.16f, 0.36f} * (graze * graze * graze * 0.8f * smooth(3, 14, t));
        col = mixRgb(col, g.hot * (0.75f * g.pulse), a * (2 * PI) < wave * 0.9f ? 1 : over);  // under the cubes
        rows[j & 1][i] = {p, toColor(col)};
      }
      if (!j) continue;
      const Point *u = rows[(j - 1) & 1], *d = rows[j & 1];
      // (at the point below u is one point)
      for (int i = 0; i < SIDES; i++) q.smooth(d[i + 1].p, d[i].p, u[i].p, u[i + 1].p, d[i + 1].c, d[i].c, u[i].c, u[i + 1].c);
    }
  }
  g.done();
  float br = maxf(0.6f * burst(t, 1.5f, 0.3f), maxf(0.8f * burst(t, 18.5f, 0.4f), 0.8f * burst(t, 23.5f, 0.35f)));
  br = maxf(br, maxf(0.8f * burst(t, 26, 0.3f), maxf(0.8f * burst(t, 27.8f, 0.3f), burst(t, 29.2f, 0.4f))));
  glitch(c, br);
  c.post.fade = maxf(1 - smooth(0, 1.2f, t), smooth(30.4f, 31.9f, t));
}

}  // namespace demo
