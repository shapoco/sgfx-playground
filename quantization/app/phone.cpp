// PHONE: a hand with a phone in the dark. The timeline fills with squares, the
// squares leave the screen as cubes, and the phone, the fingers and the arm
// are rounded to the lattice: first their vertices flicker to it, then cubes
// break through the skin, then what is left between them is a red glow.
// The cubes close up to larger ones where it began.

#include "hand_model.hpp"
#include "kit.hpp"
#include "scenes.hpp"

namespace demo {
namespace {

constexpr float S = 0.8f;  // of the model
constexpr float PX = 3.6f, PY = 7.2f, PZ = 0.4f;  // half of the phone
constexpr int COLS = 9, ROWS = 18;                // cells of its screen
constexpr int OX = 8, OY = 24;                    // the first of them among the cells of the model

struct State {
  g3::Vertex v[HAND.verts];
  uint16_t index[HAND.tris * 3];
  Quads quads;
  Blocks screen;
};
State *s;

// Where the scene is
constexpr float T_SQUARES = 7.0f, T_FULL = 12.5f, T_RISE = 14.0f, T_END = 38.0f;

// One flick of the thumb every PERIOD seconds: how far the page has moved
constexpr float PERIOD = 2.1f;
float pageAt(float t) {
  const float n = (float)g3::floorInt(t / PERIOD), f = t - n * PERIOD;
  return (n + 1 - falloff(maxf(f - 0.10f, 0) * 5.5f)) * 5.2f;
}
// Angle in turns and height of the thumb
void thumbAt(float t, float &turn, float &lift) {
  const float f = fract(t / PERIOD) * PERIOD;
  const float up = smooth(0, 0.24f, f), back = smooth(0.62f, 1.35f, f);
  turn = mix(-0.030f, 0.038f, up * (1 - back));
  lift = 0.55f * smooth(0.18f, 0.40f, f) * (1 - smooth(1.2f, 1.6f, f));
}

constexpr Shot SHOTS[] = {
    {0, {-3.5f, -6.0f, 24.0f}, {-1.0f, -1.2f, 0}, 0.34f},
    {7, {-1.0f, -4.0f, 18.5f}, {-0.3f, 0.0f, 0}, 0.28f},
    {13, {0.6f, -1.0f, 12.5f}, {0.2f, 0.9f, 0.4f}, 0.20f},
    {18.5f, {-11.5f, -5.5f, 13.0f}, {-0.6f, -1.0f, 0.4f}, 0.12f},
    {25, {-15.0f, -8.0f, 16.0f}, {-1.4f, -3.4f, -0.8f}, 0.05f},
    {31, {-11.0f, -12.0f, 26.0f}, {-1.6f, -4.6f, -1.2f}, -0.06f},
    {38, {-6.0f, -14.0f, 36.0f}, {-1.6f, -5.0f, -1.6f}, -0.10f},
};

void page(Quads &q, float t, float white) {
  // The timeline: cards without a word that could be read
  const float scroll = pageAt(minf(t, T_FULL + 1));
  constexpr float CARD = 4.6f;
  const Rgb paper = Rgb{0.80f, 0.86f, 0.93f} * white;
  q.rect(-PX + 0.18f, -PY + 0.3f, PX - 0.18f, PY - 0.3f, PZ + 0.01f, toColor(paper));
  const int first = g3::floorInt(scroll / CARD);
  auto bar = [&](float x0, float x1, float y1, float h, const Rgb &c, float z) {
    float y0 = y1 - h;
    y0 = maxf(y0, -PY + 0.3f), y1 = minf(y1, PY - 0.95f);
    if (y1 - y0 > 0.02f) q.rect(x0, y0, x1, y1, z, toColor(c * white));
  };
  for (int i = first; i < first + 5; i++) {
    const uint32_t h = g2::hash32((uint32_t)i * 71 + 5);
    const float top = PY - 1.05f + scroll - i * CARD;
    const float hue = (float)(h & 255) / 255;
    const Rgb pic = mixRgb({0.16f, 0.24f, 0.34f}, {0.52f, 0.42f, 0.32f}, hue);
    bar(-3.2f, 3.2f, top + 0.12f, 0.04f, {0.55f, 0.60f, 0.66f}, PZ + 0.02f);
    bar(-3.1f, -2.4f, top - 0.15f, 0.70f, mixRgb(pic, {0.7f, 0.7f, 0.7f}, 0.35f), PZ + 0.02f);
    bar(-2.1f, -0.3f + hue, top - 0.18f, 0.22f, {0.20f, 0.23f, 0.27f}, PZ + 0.02f);
    bar(-2.1f, 2.6f - hue, top - 0.58f, 0.15f, {0.45f, 0.50f, 0.55f}, PZ + 0.02f);
    bar(-2.1f, 1.2f + hue, top - 0.86f, 0.15f, {0.45f, 0.50f, 0.55f}, PZ + 0.02f);
    // The picture: hills or a face, in two pieces
    bar(-2.1f, 3.0f, top - 1.20f, 2.75f, pic, PZ + 0.02f);
    if (h & 256) {
      bar(-2.1f, 3.0f, top - 2.75f, 1.20f, pic * 0.55f, PZ + 0.03f);
      bar(1.3f, 2.1f, top - 1.55f, 0.75f, {0.86f, 0.78f, 0.60f}, PZ + 0.03f);
    } else {
      bar(-0.3f, 1.2f, top - 1.60f, 1.25f, {0.62f, 0.50f, 0.42f}, PZ + 0.03f);
      bar(-0.9f, 1.8f, top - 2.95f, 1.00f, {0.12f, 0.13f, 0.17f}, PZ + 0.03f);
    }
  }
  // Its head: stays
  q.rect(-PX + 0.18f, PY - 0.95f, PX - 0.18f, PY - 0.3f, PZ + 0.04f, toColor(Rgb{0.60f, 0.68f, 0.78f} * white));
  q.rect(-0.9f, PY - 0.70f, 0.9f, PY - 0.52f, PZ + 0.05f, toColor(Rgb{0.25f, 0.30f, 0.36f} * white));
}

// When a cell of the screen shows a square: from a few seeds outwards
float squareTime(int x, int y) {
  static const float SEED[3][3] = {{6.5f, 11.0f, 0}, {1.5f, 6.0f, 1.3f}, {5.0f, 2.0f, 2.2f}};
  float t = 99;
  for (const auto &k : SEED) {
    const float dx = x - k[0], dy = (y - k[1]) * 0.8f;
    t = minf(t, k[2] + std::sqrt(dx * dx + dy * dy) * 0.42f);
  }
  return T_SQUARES + t + 1.3f * g2::hash01(x, y, 3) + 0.4f;
}

}  // namespace

void phoneEnter(Ctx &c) {
  s = c.pool.take<State>(1);
  s->quads.init(c.pool);
  s->screen.init(c.pool, COLS, ROWS, 5, 2, true);
  c.start3d();
}

void phoneUpdate(Ctx &c, float t) {
  Quads &q = s->quads;
  Stage g(c, q, t);
  g.look(SHOTS);

  // How far it has come, in the units of the model: from the screen (0) to
  // the elbow (1), and then until all has closed up
  const float front = t < T_RISE ? -1 : 0.02f + maxf(0, t - T_RISE) * 0.060f;
  const int tick = g.tick;
  const float pulse = g.pulse;
  const Rgb hot = g.hot;

  ModelView view = {HAND, {s->v, s->index}, front};
  const bool body = front < 0.10f;

  // Light: the screen's, white until the squares cover it, then red
  const float covered = smooth(T_SQUARES + 1, T_FULL, t);
  const float flicker = covered > 0 && covered < 1 && (g2::hash32((uint32_t)tick) & 7) == 0 ? 0.55f : 1.0f;
  const Rgb screenLight = mixRgb(Rgb{0.86f, 0.95f, 1.08f} * flicker, Rgb{0.85f, 0.08f, 0.04f} * pulse, covered);
  const Rgb rimLight = {0.34f, 0.44f, 0.60f}, ambient = {0.17f, 0.175f, 0.20f};

  // Behind the phone nothing is seen
  auto hidden = [&](const vec3f &p, float radius) {
    if (g.out(p, radius)) return true;
    if (p.z > -PZ || g.eye.z < 1) return false;
    const float k = g.eye.z / (g.eye.z - p.z);
    const float x = g.eye.x + (p.x - g.eye.x) * k, y = g.eye.y + (p.y - g.eye.y) * k;
    return std::fabs(x) < PX - 0.3f - radius && std::fabs(y) < PY - 0.3f - radius;
  };

  // (What stands before the rest comes first: hidden parts cost less then)
  // --- Squares in the timeline, and the red between them
  if (t > T_SQUARES && body) {
    putSquares(g, -PX, -PY, PZ + 0.07f, S, COLS, ROWS, squareTime,
               [&](int, int, uint32_t h) { return front > 0.03f + (h >> 8 & 15) * 0.001f; }, 0.02f, &s->screen);
  }

  // --- The cubes
  if (front > 0) {
    putCells(
        g, view,
        [&](const ModelCell &m, uint32_t, float, vec3f &p, float &half, uint32_t &mask, float &heat) {
          if (!(m.mask & 64)) return false;
          // The screen: columns that rise and sink
          const float w = smooth(0, 3.5f, t - T_RISE);
          // (its cells start at the lower left corner of the phone; some are
          // joined already, and the model joins the rest later)
          const int cx = m.x - OX, cy = m.y - OY;
          auto block = [&](int x, int y) { return (unsigned)x < (unsigned)COLS && (unsigned)y < (unsigned)ROWS && s->screen.size(x, y) > 1; };
          auto rise = [&](int x, int y) {
            const bool big = block(x, y);
            if (big) x &= ~1, y &= ~1;
            const float wave = 0.5f + 0.5f * sinT((x + OX + 0.5f) * (S * 0.09f) + (y + OY + 0.5f) * (S * 0.055f) - t * 0.16f);
            const float own = (float)(g2::hash32((uint32_t)((x + OX) * 64 + y + OY)) & 255) / 255;
            return wave * 1.3f + own * own * 1.5f + (big ? 0.5f * S : 0);
          };
          const float up = rise(cx, cy);
          p.z += 0.12f + w * up;
          mask = 16;
          if (block(cx, cy)) {
            if ((cx | cy) & 1) {
              mask = 0;
              return true;
            }
            p = p + vec3f{0.5f * S, 0.5f * S, -0.5f * S};
            half = S * (FILL + 0.03f);
            mask = 31;
          } else {
            // (no sides towards a higher one)
            if (rise(cx + 1, cy) < up) mask |= 1;
            if (rise(cx - 1, cy) < up) mask |= 2;
            if (rise(cx, cy + 1) < up) mask |= 4;
            if (rise(cx, cy - 1) < up) mask |= 8;
          }
          heat = 0.3f * (1 - smooth(0, 0.8f, t - T_RISE));
          return true;
        },
        hidden);
    // Those that leave the screen for the room
    const float since = t - T_RISE - 1.0f;
    for (int i = 0; i < 44; i++) {
      const uint32_t h = g2::hash32((uint32_t)i * 977 + 13);
      const float life = 7.0f + (h & 7) * 0.6f, at0 = since - (float)(h >> 3 & 255) / 255 * life;
      if (at0 < 0) continue;
      const float n0 = (float)g3::floorInt(at0 / life), u = at0 / life - n0;
      const uint32_t o = g2::hash32(h + (uint32_t)n0 * 101);
      const float size = S * ((o >> 20 & 7) == 0 ? 2.0f : ((o >> 20 & 3) == 1 ? 0.5f : 1.0f));
      const vec3f p = {-PX + S * (0.5f + (float)(o % COLS)), -PY + S * (0.5f + (float)((o >> 8) % ROWS)),
                       PZ + 1.0f + u * u * 13 + u * 3};
      const float half = size * 0.5f * FILL * smooth(0, 0.08f, u) * (1 - smooth(0.85f, 1, u));
      if (half < 0.02f || hidden(p, half * 1.75f)) continue;
      g2::Color cs[6];
      g.metal(p, o, 0.8f * (1 - u), 1, 0.4f * (1 - smooth(0, 0.2f, u)), cs);
      q.cube(p, half, 63, cs);
    }
  }
  // --- The hand
  float turn = 0, lift = 0;
  if (t < T_FULL) thumbAt(t, turn, lift);
  const float calm = 1 - smooth(T_FULL - 1.5f, T_FULL, t);
  turn *= calm, lift *= calm;
  static const Rgb TONE[3] = {{0.86f, 0.62f, 0.50f}, {0.17f, 0.18f, 0.22f}, {1.0f, 0.78f, 0.69f}};
  putMesh(
      g, view,
      [&](const ModelVert &m) {
        return TONE[m.kind] * (screenLight * (m.glow * (1.8f / 255)) + rimLight * (m.rim * (1.0f / 255)) +
                               ambient * (m.amb * (1.0f / 255)));
      },
      [&](const ModelVert &m, vec3f &p) {
        if (!m.bend || calm <= 0) return;
        constexpr float X = -4.9f, Y = -3.9f;  // its joint
        const float w = m.bend * (1.0f / 255), an = turn * w;
        const float x = p.x - X, y = p.y - Y, cs = cosT(an), sn = sinT(an);
        p = {X + x * cs - y * sn, Y + x * sn + y * cs, p.z + lift * w};
      });
  putCore(g, view);

  // --- The phone
  const g2::Color red = toColor(hot * pulse);
  if (body) {
    const Rgb shell = {0.055f, 0.060f, 0.070f};
    const g2::Color cs[6] = {toColor(shell * 1.6f), toColor(shell * 2.6f), toColor(shell * 2.4f),
                             toColor(shell),        toColor(shell * 0.35f), toColor(shell)};
    q.box({0, 0, 0}, {PX, PY, PZ}, 63, cs);
    if (t < T_FULL + 1.8f) page(q, t, flicker);
  } else {
    const g2::Color cs[6] = {red, red, red, red, red, red};
    q.box({0, 0, 0}, {PX - 0.3f, PY - 0.3f, PZ - 0.1f}, 63, cs);
  }

  q.flush();
  c.end3d();

  float br = maxf(burst(t, T_SQUARES + 0.4f, 0.5f), maxf(burst(t, T_RISE, 0.7f), burst(t, T_RISE + 3.2f, 0.35f)));
  br = maxf(br, maxf(0.6f * burst(t, T_FULL - 2.2f, 0.3f), 0.6f * burst(t, T_RISE + 9.0f, 0.35f)));
  glitch(c, br);
  c.post.fade = maxf(1 - smooth(0, 1.5f, t), smooth(T_END - 1.2f, T_END - 0.1f, t));
}

// The same place, later
void handUpdate(Ctx &c, float t) { phoneUpdate(c, t + T_RISE); }

}  // namespace demo
