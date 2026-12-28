// INSIDE: the world in the computer. Cold cubes hang in the dark, all along
// the same axes; one of them is wrong. It turns to metal and divides.

#include "kit.hpp"
#include "scenes.hpp"
#include "tumor_model.hpp"

namespace demo {
namespace {
struct State {
  Quads quads;
};
State *s;
constexpr Shot SHOTS[] = {
    {0, {2, 3, 78}, {0, 0, 0}, 0.5f},
    {7, {9, 6, 38}, {0, 0, 0}, 0.12f},
    {13, {3.0f, 1.8f, 9.0f}, {-0.2f, 0, 0}, 0.05f},
    {17, {-4, 3.0f, 10.5f}, {0, 0, 0}, -0.02f},
    {27, {-15, 9, 21}, {0, 0, 1.0f}, -0.10f},
    {34, {-9, 3, 28}, {0, 0.2f, 1.0f}, 0.06f},
};
}  // namespace

void insideEnter(Ctx &c) {
  s = c.pool.take<State>(1);
  s->quads.init(c.pool);
  c.start3d();
}

void insideUpdate(Ctx &c, float t) {
  Quads &q = s->quads;
  Stage g(c, q, t);
  g.fog = {0.010f, 0.026f, 0.050f};
  g.fogFrom = 14, g.fogTo = 75;
  g.look(SHOTS, 44, 0.5f, 120, 2);

  // The one
  const float front = (t - 17) * 0.062f;
  if (front < 0.02f) {
    const float metal = smooth(12.5f, 15.0f, t), often = smooth(4, 11, t);
    const bool red = t > 4 && hashf((uint32_t)(t * 8) + 3) < 0.25f + 0.4f * often && metal < 0.95f;
    vec3f p = {0, 0, 0};
    if (red && hashf(g.tick + 50) < 0.4f) p.x += 0.25f * (hashf(g.tick) - 0.5f) * 2;
    g2::Color gray[6], cs[6];
    static const float KEY[6] = {0.42f, 0.24f, 1.0f, 0.10f, 0.62f, 0.16f};
    g.metal(p, 200, 0.4f, 1, 0, gray);
    for (int k = 0; k < 6; k++) {
      const Rgb blue = red ? Rgb{1.0f, 0.10f, 0.05f} * (0.45f + 0.6f * KEY[k]) : Rgb{0.20f, 0.52f, 0.92f} * KEY[k];
      const g2::Color m = gray[k];
      const Rgb to = {(float)(m >> 16 & 255) / 255, (float)(m >> 8 & 255) / 255, (float)(m & 255) / 255};
      cs[k] = toColor(mixRgb(blue, to, red ? 0.3f * metal : metal));
    }
    // It swells before it divides
    q.cube(p, 0.43f * (1 + 0.10f * smooth(15.5f, 17, t) * (1 + sinT(t * 2))), 63, cs);
    if (red) g.glow(p, 1.6f, 0.16f);
  } else {
    ModelView w = {TUMOR, {nullptr, nullptr}, front};
    // The red within: one cube, growing with it, and one through each arm
    const float r = minf(front * 5.2f, 3.3f);
    const Rgb red = Rgb{1.0f, 0.085f, 0.03f} * g.pulse;
    g2::Color cs[6];
    for (int k = 0; k < 6; k++) cs[k] = toColor(red * (0.72f + 0.28f * (k == 4 || k == 2)));
    auto core = [&](const vec3f &p, const vec3f &half) { q.box(p, half, 63, cs); };
    // A side that touches a neighbor is not seen
    auto taken = [&](int x, int y, int z) {
      return (unsigned)x < 16 && (unsigned)y < 16 && (unsigned)z < 16 && front > TUMOR_TIME[(x * 16 + y) * 16 + z] * MODEL_TIME + 0.08f;
    };
    putCells(
        g, w,
        [&](const ModelCell &m, uint32_t h, float age, vec3f &, float &, uint32_t &mask, float &) {
          if (age < 1.6f || (h & 15) == 0) return false;
          for (int k = 0; k < 6; k++) {
            const int d = k & 1 ? -1 : 1;
            if (taken(m.x + (k < 2 ? d : 0), m.y + (k >> 1 == 1 ? d : 0), m.z + (k > 3 ? d : 0))) mask &= ~(1u << k);
          }
          return true;
        },
        [&](const vec3f &p, float r) { return g.out(p, r); });
    if (r > 0.5f) core({0, 0, 0}, {r - 0.4f, r - 0.4f, r - 0.4f});
    static const float ARM[6][5] = {{3.2f, 1.8f, 1.0f, 3.0f, 0.22f}, {-3.0f, 2.2f, 0.6f, 2.9f, 0.30f}, {-1.2f, -3.4f, 1.4f, 3.0f, 0.26f},
                                    {2.6f, -2.2f, 2.8f, 2.6f, 0.38f}, {-0.6f, 3.8f, 2.6f, 2.5f, 0.42f}, {0, 0.4f, 4.2f, 2.5f, 0.34f}};
    for (const auto &a : ARM) {
      const float k = minf((front - a[4]) * 6, a[3]) * 0.62f - 0.25f;
      if (k > 0.2f) core({a[0], a[1], a[2]}, {k, k, k});
    }
    if (front < 1.2f) g.glow({0, 0, 0}, 7 * minf(front * 2, 1), 0.03f * g.pulse);
  }
  // The others: larger and further apart with the distance from the middle
  const float fear = smooth(17, 30, t);
  const int others = 190 - (int)(100 * smooth(19, 26, t));  // (the one needs the time)
  for (int i = 0; i < others; i++) {
    const uint32_t h = g2::hash32((uint32_t)i * 7 + 3);
    const float a = hashf(h), b = hashf(h + 1), r = 7.5f + 42 * hashf(h + 2);
    const float y = (b * 2 - 1) * 0.75f, flat = std::sqrt(1 - y * y);
    vec3f p = {r * flat * cosT(a), r * y, r * flat * sinT(a)};
    // Drifting along one axis each, on the lattice, a step at a time
    const float drift = (t + 40 * hashf(h + 5)) * 0.16f, step = (float)g3::floorInt(drift) + smooth(0.7f, 1, fract(drift));
    const float way = (fract(step * 0.11f + hashf(h + 6)) - 0.5f) * 9;
    if (h & 1) p.x += way;
    else if (h & 2) p.y += way;
    else p.z += way;
    p = p * (1 + 0.35f * fear);
    const float half = (0.25f + 1.9f * hashf(h + 3) * hashf(h + 4)) * (0.6f + r * 0.022f);
    if (g.out(p, half * 1.75f)) continue;
    const uint32_t f = q.facing(p, {half, half, half});
    const float own = 0.55f + 0.6f * hashf(h + 9);
    static const float KEY[6] = {0.42f, 0.24f, 1.0f, 0.10f, 0.62f, 0.16f};
    g2::Color cs[6];
    for (int k = 0; k < 6; k++) cs[k] = toColor(g.fogged(Rgb{0.20f, 0.52f, 0.92f} * (KEY[k] * own), p));
    q.cube(p, half, f, cs);
  }

  g.done();
  c.glow.setColor(1.0f, 0.10f, 0.05f);
  c.glow.step(c.dt, 0.02f);
  c.post.fade = maxf(1 - smooth(0, 0.8f, t), smooth(33.4f, 34, t));
  float br = maxf(burst(t, 4.0f, 0.3f), maxf(0.6f * burst(t, 8.2f, 0.2f), maxf(0.7f * burst(t, 11.4f, 0.3f), burst(t, 12.6f, 0.5f))));
  glitch(c, maxf(br, maxf(burst(t, 17.1f, 0.5f), 0.5f * burst(t, 25, 0.3f))));
}

}  // namespace demo
