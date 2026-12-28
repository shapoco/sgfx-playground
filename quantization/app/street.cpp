// STREET: every screen of a corner at night, and one on a table. WALKER: who
// passed there. TOWERS: from below.

#include "facade.hpp"
#include "scenes.hpp"
#include "voxels.hpp"
#include "walker_model.hpp"

namespace demo {
namespace {
struct State {
  Quads quads;
  Voxels voxels;
  g3::Vertex v[WALKER.coreVerts];
  uint16_t index[WALKER.coreTris * 3];
  Blocks panels[7], order;
  Facade facade[3];  // TOWERS
};
State *s;

struct Panel {
  float x, y, z, size;
  int cols, rows;
  float from;  // when its squares begin
  uint8_t kind;
};
constexpr Panel PANELS[] = {
    {-7.0f, 4.6f, 0.0f, 0.75f, 14, 8, 2.2f, 0},   // the large one
    {7.9f, 1.6f, 1.6f, 0.55f, 2, 14, 3.6f, 1},    // upright signs
    {10.4f, 2.8f, 0.6f, 0.60f, 3, 9, 1.6f, 2},
    {-12.3f, 1.4f, 2.0f, 0.60f, 3, 11, 3.0f, 1},
    {-5.6f, 0.45f, 0.8f, 0.42f, 5, 6, 4.3f, 2},   // windows of shops
    {-2.6f, 0.45f, 0.8f, 0.42f, 5, 6, 3.2f, 0},
    {1.2f, 0.45f, 0.8f, 0.42f, 9, 6, 2.6f, 2},
};
float panelTime(const Panel &p, int x, int y) {
  const uint32_t h = g2::hash32((uint32_t)(p.from * 100));
  const float dx = x - (float)(h % p.cols), dy = y - (float)((h >> 8) % p.rows);
  return p.from + std::sqrt(dx * dx + dy * dy) * 0.24f + 0.8f * g2::hash01(x, y, p.cols);
}
// An advertisement: colors that move, nothing to read
void advert(Stage &g, const Panel &p, float t) {
  const float w = p.cols * p.size, h = p.rows * p.size;
  static const Rgb A[3] = {{0.10f, 0.42f, 0.62f}, {0.75f, 0.50f, 0.22f}, {0.58f, 0.62f, 0.60f}}, B[3] = {{0.42f, 0.16f, 0.46f}, {0.60f, 0.16f, 0.24f}, {0.30f, 0.42f, 0.40f}};
  const float k = 0.5f + 0.5f * sinT(t * 0.09f + p.x);
  g.q.fade({p.x, p.y, p.z}, {p.x + w, p.y, p.z}, {p.x + w, p.y + h, p.z}, {p.x, p.y + h, p.z}, toColor(mixRgb(A[p.kind], B[p.kind], k)), toColor(mixRgb(B[p.kind], A[p.kind], k)));
  for (int i = 0; i < 4; i++) {
    const float a = hashf((uint32_t)(p.x * 10) + i * 7), b = hashf((uint32_t)(p.x * 10) + i * 7 + 1);
    const float x = p.x + w * (0.08f + 0.5f * a), y = p.y + h * (0.10f + 0.20f * i), slide = 0.10f * w * sinT(t * 0.13f + i * 0.2f);
    g.q.rect(maxf(p.x + 0.05f, x + slide), y, minf(p.x + w - 0.05f, x + slide + w * (0.2f + 0.3f * b)), y + h * 0.09f, p.z + 0.02f, toColor(mixRgb({0.9f, 0.9f, 0.85f}, A[(p.kind + i) % 3], b)));
  }
}
// The wet street gives the light back
void wet(Stage &g, float x0, float x1, float z, const Rgb &c, float strength) {
  g.q.fade({x0 - 0.3f, 0.01f, z + 9}, {x1 + 0.3f, 0.01f, z + 9}, {x1, 0.01f, z}, {x0, 0.01f, z}, toColor({0.012f, 0.013f, 0.018f}), toColor(c * strength + Rgb{0.012f, 0.013f, 0.018f}));
}

// Kind 0: rows of wide windows, 1: tall narrow ones, 2: bands of glass
void house(Stage &g, float x0, float x1, float h, float z, uint32_t seed, int kind) {
  g.q.fade({x0, 0, z}, {x1, 0, z}, {x1, h, z}, {x0, h, z}, toColor({0.045f, 0.048f, 0.060f}), toColor({0.022f, 0.026f, 0.040f}));
  static const float K[3][4] = {{1.30f, 1.02f, 1.35f, 0.62f}, {0.62f, 0.30f, 1.75f, 1.15f}, {0.95f, 0.91f, 1.15f, 0.50f}};  // from one to the next, wide, floor, high
  const float *k = K[kind];
  const int nx = (int)((x1 - x0 - 0.5f) / k[0]), ny = (int)((h - 5) / k[2]);
  const float left = (x0 + x1 - nx * k[0]) * 0.5f;
  for (int j = 0; j < ny; j++) {
    const uint32_t f = g2::hash32(seed * 131 + j);
    const float y = 4.6f + j * k[2];
    // The glass of a floor in one piece, dark; the lit ones on it
    if (kind != 1) g.q.rect(left, y, left + nx * k[0], y + k[3], z + 0.02f, toColor(Rgb{0.030f, 0.040f, 0.055f} * (0.8f + 0.6f * hashf(f))));
    // On some floors they still work: lit from end to end, or nearly
    const bool late = f % 5 == 0;
    const int from = late ? (int)(f >> 8) % (nx / 2 + 1) : 0, to = late ? from + nx / 3 + (int)(f >> 16) % (nx / 2 + 1) : 0;
    for (int i = 0; i < nx; i++) {
      const uint32_t r = g2::hash32(f + i);
      const bool on = late ? i >= from && i < to : (r & 15) < 2;
      if (!on && (kind != 1 || (r & 3) == 0)) continue;
      const float x = left + i * k[0] + (k[0] - k[1]) * 0.5f;
      const Rgb c = on ? coldLight(late ? f >> 4 : r >> 4) * (late ? 0.62f : 0.35f + 0.4f * hashf(r)) : Rgb{0.030f, 0.040f, 0.055f};
      g.q.rect(x, y, x + k[1], y + k[3], z + 0.04f, toColor(c));
    }
  }
}

// Someone who stands and looks up: a shape against the light
void bystander(Stage &g, float x, float z, float k, float face) {
  const g2::Color c = toColor({0.006f, 0.006f, 0.009f}), e = toColor(g.hot * 0.12f * face + Rgb{0.05f, 0.055f, 0.07f});
  auto part = [&](float x0, float x1, float x2, float x3, float y0, float y1, g2::Color col) {
    g.q.put({x + x0 * k, y0 * k, z}, {x + x1 * k, y0 * k, z}, {x + x2 * k, y1 * k, z}, {x + x3 * k, y1 * k, z}, col);
  };
  part(-0.24f, -0.03f, -0.02f, -0.22f, 0, 0.85f, c), part(0.03f, 0.24f, 0.22f, 0.02f, 0, 0.85f, c);
  part(-0.24f, 0.24f, 0.30f, -0.30f, 0.80f, 1.42f, c), part(-0.30f, 0.30f, 0.10f, -0.10f, 1.42f, 1.54f, e);
  part(-0.10f, 0.10f, 0.14f, -0.14f, 1.50f, 1.66f, c), part(-0.14f, 0.14f, 0.09f, -0.09f, 1.66f, 1.80f, c);
}
}  // namespace

void streetEnter(Ctx &c) {
  s = c.pool.take<State>(1);
  s->quads.init(c.pool);
  s->voxels.grid = c.pool.take<uint8_t>(Voxels::BYTES);
  for (int i = 0; i < 7; i++) s->panels[i].init(c.pool, PANELS[i].cols, PANELS[i].rows, 20 + i, i ? 3 : 4);
  s->order.init(c.pool, 11, 7, 31);
  c.start3d();
}

void streetUpdate(Ctx &c, float t) {
  Quads &q = s->quads;
  Stage g(c, q, t);
  if (t < 8) {
    static const Shot SHOTS[] = {
        {0, {-5.5f, 1.1f, 19.0f}, {-0.6f, 5.0f, 0}, 0.03f},
        {8, {3.0f, 1.3f, 16.0f}, {0.8f, 5.0f, 0}, -0.03f},
    };
    g.fog = {0.012f, 0.014f, 0.024f};
    g.look(SHOTS, 50, 1, 80, 0.4f);
    house(g, -9.0f, 6.4f, 17, -0.2f, 11, 0), house(g, 6.9f, 16, 13, 0.2f, 57, 2), house(g, -18, -9.4f, 14.5f, 1.4f, 93, 1);
    q.fade({-24, 0, 26}, {24, 0, 26}, {24, 0, 0}, {-24, 0, 0}, toColor({0.010f, 0.011f, 0.015f}), toColor({0.030f, 0.032f, 0.040f}));
    for (const Panel &p : PANELS) {
      const float w = p.cols * p.size, h = p.rows * p.size, full = smooth(p.from, p.from + 2.8f, t);
      q.rect(p.x - 0.15f, p.y - 0.15f, p.x + w + 0.15f, p.y + h + 0.15f, p.z - 0.05f, toColor({0.015f, 0.015f, 0.02f}));
      if (full < 1) advert(g, p, t);
      putSquares(g, p.x, p.y, p.z + 0.06f, p.size, p.cols, p.rows, [&](int x, int y) { return panelTime(p, x, y); }, [](int, int, uint32_t) { return false; }, 0.02f, &s->panels[&p - PANELS]);
      const Rgb lit = mixRgb(p.kind == 1 ? Rgb{0.66f, 0.40f, 0.24f} : Rgb{0.36f, 0.44f, 0.56f}, g.hot * g.pulse, full);
      wet(g, p.x, p.x + w, p.z + 0.4f + (p.y > 4 ? 2.6f : 0), lit, p.y > 4 ? 0.26f : 0.34f);
    }
    // Those who look
    bystander(g, -1.4f, 6.5f, 1.0f, t / 8), bystander(g, 1.3f, 8.0f, 1.06f, t / 8), bystander(g, 4.2f, 5.2f, 0.94f, t / 8), bystander(g, -4.0f, 9.0f, 1.0f, t / 8);
    glitch(c, maxf(0.7f * burst(t, 1.7f, 0.3f), maxf(0.6f * burst(t, 3.3f, 0.2f), 0.7f * burst(t, 5.2f, 0.3f))));
    c.post.fade = 1 - smooth(0, 0.6f, t);
  } else {
    // The tablet for orders on a table
    const float u = t - 8;
    g.look({-1.5f + 0.35f * u, 1.7f, 7.0f - 0.55f * u}, {0.1f, 0.15f, 0}, 0.06f - 0.02f * u, 40, 0.5f, 50);
    auto when = [](int x, int y) { return 8.5f + std::sqrt((float)((x - 6) * (x - 6) + (y - 1) * (y - 1))) * 0.26f + 0.7f * g2::hash01(x, y, 33); };
    const float full = smooth(8.8f, 11.2f, t);
    const Rgb lit = mixRgb({0.55f, 0.50f, 0.42f}, g.hot * g.pulse, full);
    for (int i = 0; i < 5; i++) {  // lamps over other tables, far away
      const float x = -9 + i * 4.3f, y = 3.4f + 0.5f * hashf(i + 300);
      q.fade({x - 0.7f, y, -9}, {x + 0.7f, y, -9}, {x + 0.25f, y + 0.6f, -9}, {x - 0.25f, y + 0.6f, -9}, toColor({0.55f, 0.36f, 0.16f}), toColor({0.10f, 0.07f, 0.04f}));
      q.fade({x - 1.8f, -2.2f, -9.2f}, {x + 1.8f, -2.2f, -9.2f}, {x + 0.6f, y, -9.2f}, {x - 0.6f, y, -9.2f}, toColor({0.028f, 0.022f, 0.018f}), toColor({0.09f, 0.065f, 0.04f}));
    }
    q.fade({-9, -1.62f, 6}, {9, -1.62f, 6}, {9, -1.62f, -2.5f}, {-9, -1.62f, -2.5f}, toColor(Rgb{0.05f, 0.036f, 0.026f}), toColor(Rgb{0.10f, 0.07f, 0.05f}));
    q.fade({-1.9f, -1.60f, 4.0f}, {1.9f, -1.60f, 4.0f}, {2.3f, -1.60f, 0.3f}, {-2.3f, -1.60f, 0.3f}, toColor(Rgb{0.05f, 0.036f, 0.026f}), toColor(lit * 0.42f));
    const g2::Color cs[6] = {toColor({0.06f, 0.06f, 0.07f}), toColor({0.06f, 0.06f, 0.07f}), toColor({0.12f, 0.11f, 0.11f}), 0, toColor({0.03f, 0.03f, 0.035f}), 0};
    q.box({0, 0, -0.12f}, {2.35f, 1.55f, 0.10f}, 31, cs), q.box({0, -1.58f, -0.3f}, {1.2f, 0.05f, 0.6f}, 31, cs);
    const g2::Color sauce[6] = {toColor(lit * 0.2f), toColor(lit * 0.34f), toColor(lit * 0.5f), 0, toColor(lit * 0.10f), 0};
    q.box({-3.3f, -1.1f, 0.5f}, {0.24f, 0.52f, 0.24f}, 31, sauce), q.box({-2.75f, -1.25f, 0.1f}, {0.2f, 0.37f, 0.2f}, 31, sauce), q.box({3.2f, -1.2f, 0.2f}, {0.3f, 0.42f, 0.3f}, 31, sauce);
    q.rect(-2.2f, -1.4f, 2.2f, 1.4f, 0, toColor({0.86f, 0.80f, 0.70f}));
    q.rect(-2.2f, 1.05f, 2.2f, 1.4f, 0.01f, toColor({0.52f, 0.14f, 0.10f}));
    for (int i = 0; i < 8; i++) {  // dishes
      const float x = -2.05f + (i % 4) * 1.05f, y = 0.02f - (i / 4) * 1.15f;
      const Rgb dish = mixRgb({0.56f, 0.28f, 0.12f}, {0.44f, 0.46f, 0.18f}, hashf(i + 410));
      q.rect(x, y, x + 0.95f, y + 0.72f, 0.01f, toColor({0.26f, 0.17f, 0.12f}));
      q.rect(x + 0.2f, y + 0.14f, x + 0.75f, y + 0.58f, 0.02f, toColor({0.85f, 0.84f, 0.80f})), q.rect(x + 0.30f, y + 0.22f, x + 0.65f, y + 0.50f, 0.03f, toColor(dish));
      q.rect(x, y - 0.12f, x + 0.55f, y - 0.05f, 0.01f, toColor({0.35f, 0.28f, 0.24f}));
    }
    putSquares(g, -2.2f, -1.4f, 0.04f, 0.4f, 11, 7, when, [](int, int, uint32_t) { return false; }, 0.02f, &s->order);
    glitch(c, maxf(burst(t, 8, 0.2f), maxf(0.7f * burst(t, 9.2f, 0.3f), smooth(11.4f, 12, t))));
  }
  g.done();
}

void walkerUpdate(Ctx &c, float t) {
  static const Shot SHOTS[] = {
      {0, {16, 2.6f, 30}, {0.4f, 10.2f, 0}, 0.05f},
      {9, {-5, 5.0f, 33}, {0.6f, 10.8f, 0}, -0.04f},
  };
  Quads &q = s->quads;
  Stage g(c, q, t + 3);
  g.t = t;
  g.bands = 0.045f;
  static const float KEY[6] = {0.30f, 0.62f, 0.95f, 0.12f, 0.52f, 0.10f};
  for (int i = 0; i < 6; i++) g.key[i] = KEY[i];
  g.fog = {0.012f, 0.014f, 0.022f};
  g.look(SHOTS, 40, 2, 160, 1);
  ModelView w = {WALKER, {s->v, s->index}, 0.76f + t * 0.026f};
  putCells(g, w);
  putCore(g, w);
  // The street behind: what is left of its screens
  static const float FAR[9][5] = {{-46, 14, 16, 12, 0}, {-22, 6, 6, 24, 1}, {-8, 18, 20, 11, 0}, {18, 8, 7, 26, 1}, {30, 12, 14, 9, 0}, {48, 5, 6, 22, 1}, {-62, 6, 7, 20, 1}, {-34, 3, 8, 6, 1}, {6, 3, 9, 7, 0}};
  for (int i = 0; i < 9; i++) {
    const float *f = FAR[i];
    const float l = 0.45f + 0.35f * sinT(t * 0.05f + i * 0.37f);
    q.rect(f[0], f[1], f[0] + f[2], f[1] + f[3], -40, toColor(g.hot * (0.42f * l)));
    const int nx = (int)(f[2] / 4 + 0.7f), ny = (int)(f[3] / 4);
    for (int k = 0; k < nx * ny; k++) {
      const float x = f[0] + (k % nx + 0.1f) * f[2] / nx, y = f[1] + (k / nx + 0.1f) * f[3] / ny;
      q.rect(x, y, x + 0.8f * f[2] / nx, y + 0.8f * f[3] / ny, -39.8f, toColor(Rgb{0.09f, 0.095f, 0.115f} * (0.5f + hashf(i * 50 + k))));
    }
    q.fade({f[0], 0.02f, -4}, {f[0] + f[2], 0.02f, -4}, {f[0] + f[2], 0.02f, -39}, {f[0], 0.02f, -39}, toColor({0.012f, 0.013f, 0.018f}), toColor(g.hot * (0.16f * l)));
  }
  q.fade({-90, 0, 24}, {90, 0, 24}, {90, 0, -40}, {-90, 0, -40}, toColor({0.012f, 0.013f, 0.018f}), toColor({0.030f, 0.024f, 0.030f}));
  // What drips from the umbrella is square as well
  for (int i = 0; i < 34; i++) {
    const uint32_t h = g2::hash32(i * 31 + 5);
    const float u = fract(t * (0.55f + 0.25f * hashf(h)) + hashf(h + 1));
    const vec3f p = {-14 + 28 * hashf(h + 2), 24 * (1 - u), -9 + 18 * hashf(h + 3)};
    if (p.y < 18 && std::fabs(p.x - 0.6f) < 5.4f && std::fabs(p.z) < 5.4f) continue;
    g.cube(p, 0.10f, h, 0.0f, 1, 63, 0);
  }
  // On the wet ground, its shadow
  q.fade({-5, 0.05f, 9}, {6, 0.05f, 9}, {4.5f, 0.05f, -1.5f}, {-4, 0.05f, -1.5f}, toColor({0.010f, 0.011f, 0.015f}), toColor(g.hot * 0.13f));
  g.done();
  glitch(c, maxf(burst(t, 0, 0.35f), maxf(0.5f * burst(t, 3.1f, 0.2f), 0.6f * burst(t, 6.6f, 0.25f))));
  c.post.fade = smooth(8.7f, 9, t);
}

void towersEnter(Ctx &c) {
  s = c.pool.take<State>(1);
  s->quads.init(c.pool);
  s->voxels.grid = c.pool.take<uint8_t>(Voxels::BYTES);
  const Rgb wall = {0.020f, 0.024f, 0.036f}, glass = {0.040f, 0.048f, 0.070f};
  for (int i = 0; i < 3; i++) s->facade[i].init(c.pool, 64, 64, true);
  s->facade[0].paint(0, 16, 4, 4, 3, 2, wall, glass, 0.30f, 5);
  s->facade[1].paint(0, 16, 4, 8, 2, 6, wall, glass, 0.34f, 6);
  s->facade[2].paint(0, 8, 8, 4, 7, 2, wall, glass, 0.32f, 7);
  c.start3d();
}

void towersUpdate(Ctx &c, float t) {
  Quads &q = s->quads;
  Stage g(c, q, t + 5);
  g.t = t;
  g.bands = 0.012f;
  static const float KEY[6] = {0.22f, 0.40f, 0.30f, 0.62f, 0.55f, 0.16f};
  for (int i = 0; i < 6; i++) g.key[i] = KEY[i];
  g.tint = {0.56f, 0.62f, 0.74f};
  g.fog = {0.050f, 0.060f, 0.090f};
  g.fogFrom = 40, g.fogTo = 330;
  const float a = 0.02f + t * 0.006f;
  g.look({0, 0, 0}, {18 * sinT(a), 52, -14 * cosT(a)}, 0.3f + 0.02f * t, 74, 1, 400);
  struct Tower {
    float x, z, half, high, from;
  };
  static const Tower T[] = {{-34, -30, 14, 150, 3.4f}, {24, -44, 16, 200, 1.0f}, {42, 4, 13, 120, 5.0f}, {-30, 16, 12, 105, 6.0f}, {4, 40, 17, 165, 4.2f}, {-8, -74, 14, 230, 2.2f}};
  for (int i = 0; i < 6; i++) {
    const Tower &w = T[i];
    const int n = w.high > 160 ? 3 : 4;
    const float size = w.half * 2 / n, rows = w.high / size;
    // From the top down
    const float way = clamp01((t - w.from) / 6.5f), line = w.high * (1 - way);
    const vec3f m = {w.x, line * 0.5f, w.z}, half = {w.half, line * 0.5f, w.half};
    if (line > 1) {
      const uint32_t f = g.q.facing(m, half);
      // Its windows: each tower has floors and windows of its own. In pieces of
      // some floors: they do not repeat above each other, and the renderer
      // drops what crosses the plane of the eye
      static const struct {
        float floor;  // height
        int floors;   // of the picture
        int cell, across;  // texels of a window with its wall, windows
      } K[3] = {{4.25f, 16, 4, 14}, {5.5f, 8, 4, 15}, {3.75f, 16, 8, 8}};
      const auto &b = K[i % 3];
      Facade &face = s->facade[i % 3];
      const int step = b.floors / 2;
      const float piece = b.floor * step;
      for (int p = 0; p * piece < line; p++) {
        const float y0 = p * piece, y1 = minf(line, y0 + piece), v0 = (float)((p & 1) * 32), v1 = v0 + (y1 - y0) / piece * 32;
        const uint32_t h = g2::hash32(i * 100 + p);
        for (int side = 0; side < 2; side++) {
          if (!(f & (side ? 3 : 48))) continue;
          const float u0 = (float)((int)(h >> (side * 8) & 15) * b.cell) - 0.5f, u1 = u0 + (float)(b.across * b.cell) + 1;
          const float far = 1 - 0.55f * clamp01((y0 + y1) * 0.5f / 230);
          const g2::Color col = toColor(Rgb{far, far, far} * (side ? 1.0f : 0.8f));
          // Near the eye in two halves, or the windows would be bent
          const int parts = p < 4 ? 2 : 1;
          const float k = side ? (f & 1 ? 1.0f : -1.0f) : (f & 16 ? 1.0f : -1.0f);
          for (int j = 0; j < parts; j++) {
            const float a = ((float)j / parts * 2 - 1) * w.half, e = ((j + 1.0f) / parts * 2 - 1) * w.half;
            const float ua = mix(u0, u1, (float)j / parts), ue = mix(u0, u1, (j + 1.0f) / parts);
            if (side) {
              const float x = w.x + k * w.half, za = w.z - k * a, ze = w.z - k * e;
              face.put(g, {x, y0, za}, {x, y0, ze}, {x, y1, ze}, {x, y1, za}, ua, v0, ue, v1, col);
            } else {
              const float z = w.z + k * w.half, xa = w.x + k * a, xe = w.x + k * e;
              face.put(g, {xa, y0, z}, {xe, y0, z}, {xe, y1, z}, {xa, y1, z}, ua, v0, ue, v1, col);
            }
          }
        }
      }
      face.flush(g);
    }
    if (way > 0) {
      const Rgb red = g.fogged(g.hot * (0.9f * g.pulse), {w.x, w.high * 0.6f, w.z});
      g2::Color cs[6];
      for (int k = 0; k < 6; k++) cs[k] = toColor(red);
      const float r = w.half * 0.80f;
      q.box({w.x, (line + w.high) * 0.5f, w.z}, {r, (w.high - line) * 0.5f - size * 0.2f, r}, 59, cs);
      s->voxels.put(
          g, {w.x - w.half, 0, w.z - w.half}, size, n, (int)rows, n,
          [&](int x, int y, int z) { return (((y + 0.5f) * size - line) / size - 1.5f * g2::hash01(x + i * 9, y, z)) * 0.7f; },
          [](const vec3f &, uint32_t, g2::Color *) {},
          [&](int x, int y, int z, uint32_t h, vec3f &p) {
            // They do not stay in line
            if ((h & 7) == 0) p.x += (x < 2 ? -1 : 1) * size * 0.35f * way;
            if ((h & 0x70) == 0) p.z += (z < 2 ? -1 : 1) * size * 0.35f * way;
            (void)y;
          });
    }
  }
  g.sky(g.fog);
  g.done();
  glitch(c, maxf(burst(t, 0.9f, 0.35f), maxf(0.6f * burst(t, 5.0f, 0.25f), 0.7f * burst(t, 9.0f, 0.3f))));
  c.post.fade = maxf(1 - smooth(0, 0.5f, t), smooth(11.5f, 12, t));
}

}  // namespace demo
