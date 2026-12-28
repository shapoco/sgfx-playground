// TV: a living room at night and the news. The caster turns into cubes, then
// the picture does. LIVING: the same room later.

#include "caster_model.hpp"
#include "scenes.hpp"
#include "voxels.hpp"

namespace demo {
namespace {
struct State {
  Quads quads;
  g3::Vertex v[CASTER.verts];
  uint16_t index[CASTER.tris * 3];
  Blocks screen, wall;
};
State *s;
constexpr float HX = 4.8f, HY = 2.7f, CS = 0.6f;  // the screen, of 16 x 9 cells
constexpr float FLOOR = -6.2f;

float squareTime(int x, int y) {
  const float dx = x - 9.5f, dy = y - 3.5f;
  return 8.6f + std::sqrt(dx * dx + dy * dy) * 0.36f + 1.0f * g2::hash01(x, y, 15);
}

// The room without what is on: lit by the screen
void room(Stage &g, const Rgb &lit) {
  Quads &q = g.q;
  auto wall = [&](float x0, float y0, float x1, float y1, float a, float b) {
    q.fade({x0, y0, -0.2f}, {x1, y0, -0.2f}, {x1, y1, -0.2f}, {x0, y1, -0.2f}, toColor(lit * a + Rgb{0.012f, 0.013f, 0.018f}),
           toColor(lit * b + Rgb{0.012f, 0.013f, 0.018f}));
  };
  // The wall around the opening of the TV, brighter near it
  wall(-HX, HY, HX, 5.0f, 0.34f, 0.10f), wall(-HX, 5.0f, HX, 11, 0.10f, 0.01f);
  wall(-HX, FLOOR, HX, -HY, 0.12f, 0.34f);
  for (int k = -1; k < 2; k += 2) {
    const float a = k < 0 ? -HX - 2.4f : HX, b = k < 0 ? -HX : HX + 2.4f, c = k < 0 ? -18.0f : HX + 2.4f, d = k < 0 ? -HX - 2.4f : 18.0f;
    wall(a, -HY, b, HY, 0.16f, 0.16f), wall(a, HY, b, 11, 0.12f, 0.01f), wall(a, FLOOR, b, -HY, 0.05f, 0.14f);
    wall(c, -HY, d, HY, 0.05f, 0.05f), wall(c, HY, d, 11, 0.04f, 0.0f), wall(c, FLOOR, d, -HY, 0.02f, 0.05f);
  }
  // Pictures on it, a window with the night behind
  const g2::Color frame = toColor(lit * 0.05f + Rgb{0.02f, 0.02f, 0.025f});
  q.rect(-9.6f, 1.2f, -7.2f, 4.4f, -0.15f, frame), q.rect(-9.4f, 1.4f, -7.4f, 4.2f, -0.12f, toColor(lit * 0.11f));
  q.rect(-12.4f, 2.0f, -10.4f, 4.0f, -0.15f, frame), q.rect(-12.2f, 2.2f, -10.6f, 3.8f, -0.12f, toColor(lit * 0.07f));
  q.fade({8.4f, -3.0f, -0.15f}, {13.5f, -3.0f, -0.15f}, {13.5f, 6.5f, -0.15f}, {8.4f, 6.5f, -0.15f}, toColor({0.035f, 0.045f, 0.075f}), toColor({0.015f, 0.02f, 0.04f}));
  for (int i = 0; i < 12; i++) {
    const float x = 8.7f + 4.4f * hashf(i + 500), y = -2.8f + 3.0f * hashf(i + 520) * hashf(i + 540);
    q.rect(x, y, x + 0.09f, y + 0.09f, -0.12f, toColor(coldLight(i) * (0.25f + 0.5f * hashf(i + 560))));
  }
  for (int i = 0; i < 8; i++) {  // the curtain: folds
    const float x = 7.3f + i * 0.36f, k = i & 1 ? 0.13f : 0.05f;
    q.rect(x, -5.6f, x + 0.36f, 7.2f, 0.1f, toColor(lit * k + Rgb{0.02f, 0.02f, 0.028f}));
  }
  // The floor, with the light on it
  q.fade({-18, FLOOR, 13}, {18, FLOOR, 13}, {18, FLOOR, -0.2f}, {-18, FLOOR, -0.2f}, toColor(Rgb{0.012f, 0.012f, 0.016f}), toColor(lit * 0.10f + Rgb{0.012f, 0.012f, 0.016f}));
  q.fade({-3.4f, FLOOR + 0.02f, 10}, {3.4f, FLOOR + 0.02f, 10}, {4.6f, FLOOR + 0.02f, 1.8f}, {-4.6f, FLOOR + 0.02f, 1.8f}, toColor(lit * 0.05f + Rgb{0.012f, 0.012f, 0.016f}), toColor(lit * 0.34f));
}
void cabinet(Stage &g, const Rgb &lit) {
  auto dim = [&](float k) { return toColor(lit * k + Rgb{0.012f, 0.012f, 0.015f}); };
  const g2::Color wood[6] = {dim(0.06f), dim(0.06f), dim(0.42f), dim(0), dim(0.045f), dim(0)};
  g.q.box({0, -4.9f, 0.7f}, {6.4f, 0.95f, 0.85f}, 23, wood);
  for (int i = 0; i < 3; i++) g.q.rect(-6.2f + i * 4.2f, -5.7f, -2.2f + i * 4.2f, -4.15f, 1.57f, dim(0.07f));
  // A plant that nobody waters, a clock, a remote control
  for (int i = 0; i < 9; i++) {
    const float a = 0.05f + i * 0.05f, l = 1.5f + 1.5f * hashf(i + 700), x = 5.6f, y = -3.6f;
    const vec3f tip = {x + cosT(a) * l, y + sinT(a) * l * 1.1f, 0.9f + (hashf(i + 720) - 0.5f) * 1.2f};
    const vec3f m = {x + cosT(a) * l * 0.55f, y + sinT(a) * l * 0.8f, 0.9f};
    const g2::Color c = dim(0.08f + 0.10f * hashf(i + 740));
    g.q.put({x - 0.04f, y, 0.9f}, {m.x + 0.13f, m.y - 0.10f, m.z}, tip, {m.x - 0.13f, m.y + 0.10f, m.z}, c);
  }
  const g2::Color pot[6] = {dim(0.12f), dim(0.3f), dim(0.3f), 0, dim(0.10f), 0};
  g.q.box({5.6f, -3.72f, 0.9f}, {0.42f, 0.36f, 0.42f}, 23, pot);
}
void sofa(Stage &g, const Rgb &lit) {
  // Its back, in front of everything, with a rim of light
  const g2::Color dark = toColor({0.010f, 0.010f, 0.014f}), rim = toColor(lit * 0.30f + Rgb{0.01f, 0.01f, 0.014f});
  for (int i = 0; i < 3; i++) {
    const float x = -5.4f + i * 3.7f;
    g.q.rect(x, -8, x + 3.6f, -4.55f, 13.0f, dark);
    g.q.fade({x, -4.55f, 13.0f}, {x + 3.6f, -4.55f, 13.0f}, {x + 3.45f, -4.38f, 12.4f}, {x + 0.15f, -4.38f, 12.4f}, dark, rim);
  }
}
void frame(Stage &g) {
  const g2::Color c[6] = {toColor({0.03f, 0.03f, 0.035f}), toColor({0.03f, 0.03f, 0.035f}), toColor({0.05f, 0.05f, 0.06f}), toColor({0.05f, 0.05f, 0.06f}),
                          toColor({0.022f, 0.022f, 0.027f}), 0};
  g.q.box({0, HY + 0.09f, 0.1f}, {HX + 0.18f, 0.09f, 0.25f}, 31, c), g.q.box({0, -HY - 0.12f, 0.1f}, {HX + 0.18f, 0.12f, 0.25f}, 31, c);
  g.q.box({-HX - 0.09f, 0, 0.1f}, {0.09f, HY, 0.25f}, 31, c), g.q.box({HX + 0.09f, 0, 0.1f}, {0.09f, HY, 0.25f}, 31, c);
  g.q.box({0, -HY - 0.5f, 0.3f}, {0.8f, 0.45f, 0.1f}, 31, c);
}
}  // namespace

void livingEnter(Ctx &c) {
  s = c.pool.take<State>(1);
  s->quads.init(c.pool);
  s->screen.init(c.pool, 16, 9, 3);
  s->wall.init(c.pool, 26, 19, 8, 4);
  c.start3d();
}

void tvUpdate(Ctx &c, float t) {
  static const Shot SHOTS[] = {
      {0, {-3.4f, -0.8f, 21.5f}, {-0.4f, -0.8f, 0}, 0.02f},
      {5, {-1.6f, -0.2f, 13.5f}, {0, 0.0f, 0}, 0.0f},
      {14, {0.4f, 0.2f, 8.2f}, {0.2f, 0.1f, 0}, -0.02f},
  };
  Quads &q = s->quads;
  Stage g(c, q, t);
  g.look(SHOTS, 38, 1, 60, 0.4f);
  const float covered = smooth(8.6f, 12.5f, t), front = (t - 5.4f) * 0.115f;
  const Rgb lit = mixRgb(Rgb{0.42f, 0.55f, 0.74f} * (0.9f + 0.1f * hashf((uint32_t)(t * 3))), g.hot * 0.55f * g.pulse, covered);
  room(g, lit);
  cabinet(g, lit);
  frame(g);
  if (t < 13.2f) {
    // The studio
    q.fade({-9, -5, -4.4f}, {9, -5, -4.4f}, {9, 5, -4.4f}, {-9, 5, -4.4f}, toColor({0.10f, 0.20f, 0.42f}), toColor({0.03f, 0.06f, 0.16f}));
    for (int i = 0; i < 7; i++) {  // panels of light that wander
      const float x = -7 + i * 2.2f + sinT(t * 0.02f + i * 0.3f), l = 0.10f + 0.10f * hashf(i + 30);
      q.fade({x, -5, -4.3f}, {x + 0.8f, -5, -4.3f}, {x + 1.6f, 5, -4.3f}, {x + 0.8f, 5, -4.3f}, toColor(Rgb{0.4f, 0.7f, 1.1f} * l), toColor(Rgb{0.2f, 0.35f, 0.8f} * l));
    }
    // What the news is about: a picture beside him, of cubes already
    q.rect(1.5f, -0.1f, 5.4f, 2.45f, -2.6f, toColor({0.62f, 0.70f, 0.80f}));
    q.rect(1.6f, 0.0f, 5.3f, 2.35f, -2.55f, toColor({0.03f, 0.035f, 0.05f}));
    for (int i = 0; i < 22; i++) {
      const float x = 1.75f + (i % 8) * 0.43f, y = 0.1f, h = 0.5f + 1.5f * hashf(i % 8 + 90);
      if (i < 8) q.rect(x, y, x + 0.36f, y + h, -2.5f, toColor(Rgb{0.10f, 0.12f, 0.16f} * (1 + hashf(i + 80))));
      else if (hashf(i + 110) * 6 < t) q.rect(x, y + (i / 8) * 0.40f, x + 0.33f, y + (i / 8) * 0.40f + 0.33f, -2.45f, toColor(g.hot * 0.7f));
    }
    // The caster
    ModelView w = {CASTER, {s->v, s->index}, front, {-1.25f, -0.35f + 0.03f * sinT(t * 0.23f), -2.1f}};
    static const Rgb TONE[5] = {{0.95f, 0.70f, 0.57f}, {0.10f, 0.075f, 0.065f}, {0.12f, 0.14f, 0.20f}, {0.88f, 0.90f, 0.94f}, {0.5f, 0.05f, 0.06f}};
    const float nod = 0.05f * sinT(t * 0.21f) + 0.03f * sinT(t * 0.57f);
    putMesh(
        g, w,
        [&](const ModelVert &m) {
          return TONE[m.kind] * (Rgb{0.95f, 0.93f, 0.88f} * (m.glow * (0.95f / 255)) + Rgb{0.4f, 0.6f, 1.0f} * (m.rim * (0.7f / 255)) + Rgb{0.36f, 0.40f, 0.50f} * ((m.kind ? m.amb : 110 + m.amb * 0.57f) * (1.0f / 255)));
        },
        [&](const ModelVert &m, vec3f &p) {
          if (m.kind > 1 || p.y < 0.8f) return;
          p.x += nod * (p.y - 0.8f), p.z += nod * 0.6f * p.x;
        });
    putCore(g, w);
    if (front < 0.28f) {
      // The face: eyes that blink, brows, a mouth that talks; a tie
      const float x0 = w.at.x + nod * 1.3f, y0 = w.at.y + 2.05f, z = w.at.z;
      const bool shut = fract(t * 0.31f) < 0.045f;
      const g2::Color dark = toColor({0.10f, 0.06f, 0.06f}), white = toColor({0.80f, 0.78f, 0.76f}), brow = toColor({0.14f, 0.09f, 0.08f});
      for (int k = -1; k < 2; k += 2) {
        const float x = x0 + k * 0.32f;
        if (!shut) q.rect(x - 0.13f, y0 - 0.005f, x + 0.13f, y0 + 0.095f, z + 0.93f, white);
        q.rect(x - (shut ? 0.13f : 0.055f), y0 - 0.01f, x + (shut ? 0.13f : 0.055f), y0 + (shut ? 0.02f : 0.10f), z + 0.95f, dark);
        q.put({x - 0.17f, y0 + 0.20f - k * 0.02f, z + 0.95f}, {x + 0.17f, y0 + 0.20f + k * 0.02f, z + 0.95f}, {x + 0.16f, y0 + 0.26f + k * 0.01f, z + 0.95f},
              {x - 0.16f, y0 + 0.26f - k * 0.01f, z + 0.95f}, brow);
      }
      const float open = 0.02f + 0.10f * maxf(0, sinT(t * 1.9f) * sinT(t * 0.7f + 0.2f)), wide = 0.20f - open * 0.5f;
      q.rect(x0 - wide, y0 - 0.60f - open, x0 + wide, y0 - 0.56f + open * 0.3f, z + 0.96f, toColor({0.36f, 0.12f, 0.11f}));
      const float ty = w.at.y;
      q.put({w.at.x, ty - 1.5f, z + 0.93f}, {w.at.x + 0.18f, ty - 1.2f, z + 0.93f}, {w.at.x + 0.09f, ty + 0.42f, z + 0.93f}, {w.at.x - 0.09f, ty + 0.42f, z + 0.93f}, toColor({0.42f, 0.05f, 0.07f}));
      q.put({w.at.x, ty - 1.5f, z + 0.93f}, {w.at.x - 0.09f, ty + 0.42f, z + 0.93f}, {w.at.x - 0.18f, ty - 1.2f, z + 0.93f}, {w.at.x, ty - 1.5f, z + 0.93f}, toColor({0.42f, 0.05f, 0.07f}));
    }
    putCells(g, w);
    // The desk, and lines nobody can read: they run on
    q.fade({-6, -5, -0.35f}, {6, -5, -0.35f}, {6, -2.05f, -0.35f}, {-6, -2.05f, -0.35f}, toColor({0.06f, 0.10f, 0.20f}), toColor({0.22f, 0.32f, 0.50f}));
    q.rect(-HX, -2.62f, HX, -1.75f, -0.15f, toColor({0.70f, 0.75f, 0.82f}));
    q.rect(-HX, -1.75f, -2.6f, -1.40f, -0.15f, toColor({0.62f, 0.07f, 0.07f}));
    float x = -HX + 0.3f - fract(t * 0.05f) * 10;
    for (int i = 0; i < 26; i++) {
      const float l = 0.25f + 0.55f * hashf((i % 13) + 200);
      const float a = maxf(x, -HX + 0.1f), b = minf(x + l, HX - 0.1f);
      if (b > a) q.rect(a, -2.35f, b, -2.03f, -0.13f, toColor({0.10f, 0.12f, 0.16f}));
      x += l + 0.14f;
    }
  }
  putSquares(g, -HX, -HY, 0.02f, CS, 16, 9, squareTime, [](int, int, uint32_t) { return false; }, 0.02f, &s->screen);
  sofa(g, lit);
  g.done();
  float br = maxf(burst(t, 5.6f, 0.35f), maxf(0.6f * burst(t, 7.4f, 0.25f), burst(t, 8.7f, 0.4f)));
  glitch(c, br);
  c.post.fade = maxf(1 - smooth(0, 0.7f, t), smooth(13.7f, 14, t));
}

void livingUpdate(Ctx &c, float t) {
  static const Shot SHOTS[] = {
      {0, {7.5f, 0.8f, 15.5f}, {0.4f, -0.9f, 0}, -0.06f},
      {8, {9.0f, -1.6f, 11.5f}, {-0.4f, -0.6f, 0.4f}, -0.12f},
  };
  Quads &q = s->quads;
  Stage g(c, q, t + 13);
  g.t = t;
  g.look(SHOTS, 42, 1, 60, 0.4f);
  const Rgb lit = g.hot * (0.62f * g.pulse);
  // The TV, the wall around it, the cabinet under it
  putRelief(
      g, -HX - 5 * CS, -HY - 5 * CS, 0.15f, CS, 26, 19,
      [&](int x, int y) {
        const float dx = maxf(0, std::fabs(x - 12.5f) - 7.5f), dy = maxf(0, std::fabs(y - 9.0f) - 4.0f);
        const float d = std::sqrt(dx * dx + dy * dy * 1.4f) + 1.8f * g2::hash01(x, y, 21);
        return d < 1.0f ? -4.0f : (y < 3 && dx > 0 ? 99.0f : d * 2.0f - 2.0f);
      },
      [&](int x, int y, uint32_t h) {
        const float dx = (x - 12.5f) * 0.10f, dy = (y - 9.0f) * 0.16f, k = maxf(0, 1 - dx * dx - dy * dy);
        const float own = (float)(h >> 8 & 255) / 255;
        return k * (0.8f + 1.6f * own * own + 0.9f * (0.5f + 0.5f * sinT(x * 0.07f + y * 0.05f - t * 0.15f))) + (y < 5 ? 1.3f : 0);
      },
      s->wall);
  putLeaving(g, t + 9, 22, -HX, -HY, 1.6f, CS, 16, 9, 10);
  room(g, lit);
  cabinet(g, lit);
  q.rect(-HX, -HY, HX, HY, 0.02f, toColor(g.hot * g.pulse));
  g.done();
  glitch(c, maxf(burst(t, 0, 0.3f), 0.6f * burst(t, 4.4f, 0.3f)));
  c.post.fade = smooth(7.7f, 8, t);
}

}  // namespace demo
