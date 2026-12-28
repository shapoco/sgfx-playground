// DINER: someone at a table in a restaurant, the meal, the light over it

#include "diner_model.hpp"
#include "kit.hpp"
#include "scenes.hpp"

namespace demo {
namespace {
struct State {
  Quads quads;
  g3::Vertex v[DINER.coreVerts];
  uint16_t index[DINER.coreTris * 3];
};
State *s;
}  // namespace

void dinerEnter(Ctx &c) {
  s = c.pool.take<State>(1);
  s->quads.init(c.pool);
  c.start3d();
}

void dinerUpdate(Ctx &c, float t) {
  static const Shot SHOTS[] = {
      {0, {7.5f, 13.5f, 24}, {-0.8f, 8.2f, 0}, 0.04f},
      {9, {14.5f, 11.0f, 15.5f}, {-1.2f, 8.8f, 0}, -0.03f},
  };
  Quads &q = s->quads;
  Stage g(c, q, t + 6);
  g.t = t;
  g.bands = 0.05f;
  g.tint = {0.80f, 0.77f, 0.74f};  // the lamp is warm
  static const float KEY[6] = {0.62f, 0.26f, 1.05f, 0.08f, 0.46f, 0.10f};
  for (int i = 0; i < 6; i++) g.key[i] = KEY[i];
  g.look(SHOTS, 42, 1, 90, 1);
  ModelView w = {DINER, {s->v, s->index}, 0.64f + t * 0.024f};
  putCells(g, w);
  putCore(g, w);
  const Rgb warm = {0.62f, 0.44f, 0.26f};
  // The room: the wall with its panels, a window, the floor
  for (int i = 0; i < 9; i++) {
    const float x = -36 + i * 8.0f, l = 0.10f / (1 + 0.004f * (x + 4) * (x + 4));
    q.fade({x, 0, -17}, {x + 7.7f, 0, -17}, {x + 7.7f, 9, -17}, {x, 9, -17}, toColor(warm * (l * 0.7f + 0.02f)), toColor(warm * (l * 1.6f + 0.03f)));
    q.fade({x - 0.15f, 9.4f, -17}, {x + 7.85f, 9.4f, -17}, {x + 7.85f, 26, -17}, {x - 0.15f, 26, -17}, toColor(Rgb{0.26f, 0.26f, 0.28f} * (l * 1.8f + 0.04f)), toColor({0.012f, 0.012f, 0.014f}));
  }
  q.fade({-40, 0, 20}, {40, 0, 20}, {40, 0, -17}, {-40, 0, -17}, toColor({0.030f, 0.022f, 0.016f}), toColor({0.050f, 0.036f, 0.024f}));
  // Other tables: where the red is, somebody sits
  for (int i = 0; i < 4; i++) {
    const float x = -23 + i * 14.5f, z = -11.5f;
    const Rgb d = Rgb{0.05f, 0.045f, 0.045f};
    const g2::Color cs[6] = {toColor(d), toColor(d), toColor(d * 2.2f), 0, toColor(d * 0.7f), 0};
    q.box({x, 7.0f, z}, {3.4f, 0.3f, 2.4f}, 31, cs), q.box({x, 3.4f, z}, {0.4f, 3.4f, 0.4f}, 31, cs);
    for (int k = 0; k < 11; k++) {  // cubes heaped as a person
      static const int8_t AT[11][2] = {{0, 5}, {1, 5}, {0, 6}, {1, 6}, {0, 7}, {1, 7}, {-1, 7}, {2, 7}, {0, 8}, {1, 8}, {1, 9}};
      const vec3f p = {x - 5.8f + AT[k][0] * 1.35f, AT[k][1] * 1.35f - 1.0f, z};
      if (k < 9 && !(k & 1)) q.rect(p.x, p.y - 0.6f, p.x + 1.35f, p.y + 0.6f, z - 0.6f, toColor(g.hot * (0.5f * g.pulse)));
      g.cube(p, 0.58f, i * 16 + k, 0, 0.25f, 31, 0.4f);
    }
  }
  // The lamp
  const float sway = 0.25f * sinT(t * 0.13f);
  constexpr int N = 10;
  for (int i = 0; i < N; i++) {
    const float a = (float)i / N, b = (float)(i + 1) / N, x = 2.2f + sway, y = 16.6f;
    const vec3f a0 = {x + 2.5f * cosT(a), y, 2.5f * sinT(a)}, b0 = {x + 2.5f * cosT(b), y, 2.5f * sinT(b)};
    const vec3f a1 = {x + 0.6f * cosT(a), y + 1.7f, 0.6f * sinT(a)}, b1 = {x + 0.6f * cosT(b), y + 1.7f, 0.6f * sinT(b)};
    q.fade(b0, a0, a1, b1, toColor({0.09f, 0.08f, 0.075f}), toColor({0.035f, 0.032f, 0.032f}));
    q.fade(a0, b0, {x + 0.4f * cosT(b), y + 0.8f, 0.4f * sinT(b)}, {x + 0.4f * cosT(a), y + 0.8f, 0.4f * sinT(a)}, toColor(warm * 0.9f), toColor({1.0f, 0.92f, 0.70f}));
  }
  g.done();
  glitch(c, maxf(burst(t, 0, 0.3f), maxf(0.5f * burst(t, 4.0f, 0.2f), 0.7f * burst(t, 7.3f, 0.25f))));
  c.post.fade = smooth(8.7f, 9, t);
}

}  // namespace demo
