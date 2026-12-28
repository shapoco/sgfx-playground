// MONITOR: the desk in the corner of the server room. A square for every
// node; the red ones spread, the alarm comes on, then the squares are no
// longer nodes.

#include "kit.hpp"
#include "scenes.hpp"

namespace demo {
namespace {
struct State {
  Quads quads;
  Blocks blocks;
};
State *s;
constexpr float HX = 3.2f, HY = 1.8f;  // half of the screen
constexpr int RACKS = 6, NX = 2, NY = 14;  // nodes: racks of 2 x 14
constexpr int CX = 16, CY = 9;         // squares
constexpr float CS = 0.4f;
constexpr Shot SHOTS[] = {
    {0, {-2.6f, 1.0f, 9.6f}, {0.2f, -0.5f, 0}, 0.05f},
    {7, {-1.0f, 0.5f, 6.6f}, {0, 0, 0}, 0.02f},
    {14, {0.5f, 0.1f, 4.3f}, {0.1f, 0.05f, 0}, -0.02f},
};
// Of a node at a place of the screen
float badTime(float x, float y, uint32_t h) {
  const float dx = (x - 0.35f) * 2.7f, dy = (y - 0.20f) * 2.7f, r2 = dx * dx + dy * dy;
  return 1.2f + std::sqrt(r2) * 0.66f - 0.022f * r2 + 1.5f * hashf(h + 8);
}
float squareTime(int x, int y) {
  const float dx = x - 11.0f, dy = y - 5.5f;
  return 7.6f + std::sqrt(dx * dx + dy * dy) * 0.36f + 1.0f * g2::hash01(x, y, 5);
}

// --- What is on the screen: no words, only what they would stand in
constexpr float Z1 = 0.008f, Z2 = 0.014f, Z3 = 0.020f, Z4 = 0.026f;
Rgb ink(float bad) { return mixRgb({0.20f, 0.60f, 0.72f}, {0.85f, 0.20f, 0.13f}, bad); }

// The head, and the map of the nodes: a rack is a panel, its servers lie flat
// in it as in the room behind. Some bays are empty, some servers are off
void nodes(Stage &g, float bad, float blink) {
  Quads &q = g.q;
  const float t = g.t;
  const Rgb line = ink(bad);
  q.rect(-HX, 1.50f, HX, HY, Z1, toColor(line * 0.13f));
  q.rect(-HX, 1.485f, HX, 1.50f, Z2, toColor(line * 0.55f));
  q.rect(-3.06f, 1.58f, -2.92f, 1.72f, Z2, toColor(line));
  q.rect(-2.84f, 1.61f, -1.95f, 1.69f, Z2, toColor(line * 0.80f));
  static const float TAB[4] = {0.52f, 0.40f, 0.61f, 0.35f};
  float x = -1.55f;
  for (int i = 0; i < 4; i++) {
    q.rect(x, 1.625f, x + TAB[i], 1.675f, Z2, toColor(line * (i ? 0.33f : 0.75f)));
    if (!i) q.rect(x - 0.05f, 1.50f, x + TAB[i] + 0.05f, 1.525f, Z2, toColor(line));
    x += TAB[i] + 0.20f;
  }
  // (the state of all, at the right)
  q.rect(2.10f, 1.57f, 3.06f, 1.73f, Z2, toColor(mixRgb({0.05f, 0.24f, 0.30f}, Rgb{0.80f, 0.07f, 0.04f} * (0.6f + 0.4f * blink), bad > 0.35f ? 1 : 0)));
  q.rect(2.34f, 1.625f, 2.94f, 1.675f, Z3, toColor({0.80f, 0.86f, 0.90f}));
  q.rect(2.18f, 1.61f, 2.26f, 1.69f, Z3, toColor({0.80f, 0.86f, 0.90f}));

  constexpr float W = 0.70f, PITCH = 0.76f, X0 = -3.06f, Y0 = -1.66f;
  for (int r = 0; r < RACKS; r++) {
    // (an aisle after every second one)
    const float rx = X0 + r * PITCH + (r >> 1) * 0.05f;
    int down = 0;
    for (int y = 0; y < NY; y++) {
      const float y0 = Y0 + 0.05f + y * 0.198f + (y > 6 ? 0.09f : 0);
      // Here and there one server of the full width
      const bool wide = hashf(r * 40 + y + 700) < 0.16f;
      for (int n = 0; n < (wide ? 1 : NX); n++) {
        const uint32_t h = g2::hash32((uint32_t)(r * 64 + y * 2 + n) + 60);
        const float a = rx + 0.05f + n * 0.31f, b = a + (wide ? 0.60f : 0.29f), at = badTime((a + b) * 0.5f, y0, h);
        const float age = t - at;
        const uint32_t kind = h >> 7 & 15;
        if (kind == 0) continue;  // an empty bay
        Rgb col;
        if (kind < 3 && age < 1.5f) {
          col = {0.030f, 0.060f, 0.078f};  // off
        } else if (age > 0) {
          down++;
          // First it struggles, then it is red; a few no longer answer
          if (age < 0.6f) col = ((g.tick >> 1) + h) & 1 ? Rgb{1.0f, 0.55f, 0.30f} : Rgb{0.40f, 0.05f, 0.03f};
          else col = (h >> 12 & 7) == 0 ? Rgb{0.17f, 0.025f, 0.02f} : Rgb{0.90f, 0.085f, 0.045f} * (0.60f + 0.25f * hashf(h + 4) + 0.15f * blink);
        } else {
          const float work = hashf(h + (uint32_t)(t * 1.3f + hashf(h + 1)));
          col = mixRgb({0.055f, 0.24f, 0.33f}, {0.20f, 0.66f, 0.76f}, work * work);
        }
        q.rect(a, y0, b, y0 + 0.150f, Z2, toColor(col));
        // The one that carries most: a mark at its end
        if (kind > 12 && age < 0) q.rect(b - 0.05f, y0 + 0.035f, b - 0.02f, y0 + 0.115f, Z3, toColor({0.75f, 0.92f, 1.0f}));
      }
    }
    const float ill = clamp01(down * 0.12f);
    const Rgb edge = mixRgb({0.20f, 0.60f, 0.72f}, {0.95f, 0.14f, 0.08f}, ill);
    q.rect(rx, Y0, rx + W, 1.23f, Z1, toColor(mixRgb({0.024f, 0.070f, 0.092f}, {0.105f, 0.016f, 0.015f}, ill)));
    q.rect(rx, 1.23f, rx + W, 1.255f, Z2, toColor(edge * 0.8f));
    q.rect(rx, 1.31f, rx + 0.26f + 0.16f * hashf(r + 90), 1.37f, Z2, toColor(edge * 0.7f));
    q.rect(rx + W - 0.10f, 1.30f, rx + W, 1.38f, Z2, toColor(edge));
  }
}

// At the right: load and temperature over time, two dials, the log
void side(Stage &g, float bad, float blink) {
  Quads &q = g.q;
  const float t = g.t, X0 = 1.72f, X1 = 3.06f;
  const Rgb line = ink(bad);
  auto panel = [&](float y0, float y1) {
    q.rect(X0, y0, X1, y1, Z1, toColor(mixRgb({0.024f, 0.070f, 0.092f}, {0.085f, 0.016f, 0.015f}, bad)));
    q.rect(X0, y1 - 0.02f, X1, y1, Z2, toColor(line * 0.45f));
  };
  panel(0.38f, 1.38f);
  for (int i = 1; i < 4; i++) q.rect(X0 + 0.06f, 0.38f + i * 0.22f, X1 - 0.06f, 0.386f + i * 0.22f, Z2, toColor(line * 0.20f));
  // Two curves that move to the left: calm, until they are not
  constexpr int N = 14;
  const float step = (X1 - X0 - 0.12f) / N, speed = 2.4f, shift = fract(t * speed);
  const int base = (int)(t * speed);
  for (int k = 0; k < 2; k++) {
    auto value = [&](int i) {
      const float when = (float)(base + i - N) / speed, wild = smooth(1.5f, 6.5f, when);
      const float r = hashf((uint32_t)((base + i + 400) * 2 + k));
      return clampf((k ? 0.22f : 0.36f) + (r - 0.5f) * (0.16f + 0.42f * wild) + (k ? 0.52f : 0.30f) * wild, 0.03f, 0.97f);
    };
    const Rgb col = k ? mixRgb({0.55f, 0.80f, 0.95f}, {1.0f, 0.45f, 0.30f}, bad) : line;
    float last = value(0);
    for (int i = 0; i < N; i++) {
      const float next = value(i + 1), x0 = maxf(X0 + 0.06f, X0 + 0.06f + (i - shift) * step), x1 = X0 + 0.06f + (i + 1 - shift) * step;
      const float from = i ? last : mix(last, next, shift), y0 = 0.42f + from * 0.86f, y1 = 0.42f + next * 0.86f;
      if (!k) q.fade({x0, 0.40f, Z2}, {x1, 0.40f, Z2}, {x1, y1, Z2}, {x0, y0, Z2}, toColor(col * 0.05f), toColor(col * 0.34f));
      const float w = 0.016f + 0.35f * minf(std::fabs(y1 - y0), 0.10f);
      q.put({x0, y0 - w, Z3}, {x1, y1 - w, Z3}, {x1, y1 + w, Z3}, {x0, y0 + w, Z3}, toColor(col));
      last = next;
    }
  }
  // The dials: how many answer, how hot it is
  panel(-0.42f, 0.28f);
  for (int k = 0; k < 2; k++) {
    const float cx = X0 + 0.35f + k * 0.64f, cy = -0.13f, full = k ? 0.35f + 0.6f * bad : 1 - 0.85f * bad;
    constexpr int M = 9;
    for (int i = 0; i < M; i++) {
      const float a = 0.5f - (i + 0.06f) * 0.5f / M, b = 0.5f - (i + 0.94f) * 0.5f / M, r0 = 0.17f, r1 = 0.265f;
      const bool on = (i + 0.5f) / M < full + 0.03f * sinT(t * 0.7f + k * 0.3f);
      q.put({cx + r0 * cosT(a), cy + r0 * sinT(a), Z2}, {cx + r0 * cosT(b), cy + r0 * sinT(b), Z2}, {cx + r1 * cosT(b), cy + r1 * sinT(b), Z2},
            {cx + r1 * cosT(a), cy + r1 * sinT(a), Z2}, toColor(on ? line * (0.65f + 0.35f * blink) : line * 0.16f));
    }
    q.rect(cx - 0.09f, cy - 0.02f, cx + 0.09f, cy + 0.055f, Z2, toColor(Rgb{0.80f, 0.86f, 0.90f} * 0.8f));
    q.rect(cx - 0.14f, cy - 0.17f, cx + 0.14f, cy - 0.13f, Z2, toColor(line * 0.40f));
  }
  // The log: lines come in at the bottom, faster and faster
  panel(-1.66f, -0.52f);
  const float count = t * 0.8f + 7.5f * smooth(1.5f, 9, t) * t / 9, up = fract(count);
  const int newest = (int)count;
  for (int i = 0; i < 8; i++) {
    const uint32_t h = g2::hash32((uint32_t)(newest - i) + 5000);
    const float y = -1.60f + (i + smooth(0, 0.25f, up) - 1) * 0.138f;
    if (y < -1.63f || y > -0.64f) continue;
    const bool ill = hashf(h) < bad * 1.1f - i * 0.03f;
    const Rgb c0 = ill ? Rgb{0.95f, 0.14f, 0.08f} : Rgb{0.30f, 0.62f, 0.72f};
    q.rect(X0 + 0.07f, y, X0 + 0.13f, y + 0.06f, Z2, toColor(c0));
    q.rect(X0 + 0.19f, y + 0.01f, X0 + 0.38f, y + 0.05f, Z2, toColor(c0 * 0.40f));
    q.rect(X0 + 0.44f, y + 0.01f, X0 + 0.70f + 0.52f * hashf(h + 1), y + 0.05f, Z2, toColor(c0 * 0.62f));
  }
}

// A window over it all, and a sign that needs no words
void alarmWindow(Stage &g, float blink) {
  Quads &q = g.q;
  const float in = smooth(6.2f, 6.45f, g.t), W = 1.42f * in, H = 0.92f * in;
  const Rgb red = {1.0f, 0.12f, 0.06f};
  const g2::Color a = toColor(red * (0.50f + 0.50f * blink)), b = toColor({0.045f, 0.010f, 0.010f}), dim = toColor(red * 0.30f), pale = toColor({0.80f, 0.74f, 0.72f});
  auto box = [&](float x0, float y0, float x1, float y1, float z, g2::Color col) { q.rect(x0 * in, y0 * in, x1 * in, y1 * in, z, col); };
  q.rect(-W - 0.02f, -H - 0.02f, W + 0.02f, H + 0.02f, Z4 + 0.004f, a);
  q.rect(-W, -H, W, H, Z4 + 0.008f, b);
  // The head of the window with stripes
  for (int i = 0; i < 12; i++) {
    const float x = -1.42f + i * 0.2367f, e = 0.10f;
    q.put({x * in, 0.72f * in, Z4 + 0.012f}, {(x + 0.13f) * in, 0.72f * in, Z4 + 0.012f}, {minf(x + 0.13f + e, 1.42f) * in, H, Z4 + 0.012f}, {(x + e) * in, H, Z4 + 0.012f}, a);
  }
  // The triangle: a frame of three bars, and the mark
  const float cx = -0.78f, cy = -0.02f;
  const vec3f o[3] = {{cx, cy + 0.56f, 0}, {cx - 0.52f, cy - 0.36f, 0}, {cx + 0.52f, cy - 0.36f, 0}};
  for (int i = 0; i < 3; i++) {
    const vec3f m = {cx, cy - 0.05f, 0}, &p = o[i], &n = o[(i + 1) % 3];
    const vec3f p1 = m + (p - m) * 0.74f, n1 = m + (n - m) * 0.74f;
    const float z = Z4 + 0.014f;
    q.put({p.x * in, p.y * in, z}, {n.x * in, n.y * in, z}, {n1.x * in, n1.y * in, z}, {p1.x * in, p1.y * in, z}, a);
  }
  q.put({(cx - 0.030f) * in, (cy - 0.06f) * in, Z4 + 0.014f}, {(cx + 0.030f) * in, (cy - 0.06f) * in, Z4 + 0.014f}, {(cx + 0.048f) * in, (cy + 0.20f) * in, Z4 + 0.014f}, {(cx - 0.048f) * in, (cy + 0.20f) * in, Z4 + 0.014f}, a);
  box(cx - 0.035f, cy - 0.19f, cx + 0.035f, cy - 0.11f, Z4 + 0.014f, a);
  // What it says, and nobody will press the button
  static const float LINE[4] = {1.10f, 1.38f, 1.25f, 0.62f};
  box(-0.12f, 0.42f, 0.86f, 0.53f, Z4 + 0.014f, pale);
  for (int i = 0; i < 4; i++) box(-0.12f, 0.24f - i * 0.13f, -0.12f + LINE[i], 0.29f - i * 0.13f, Z4 + 0.014f, dim);
  box(-0.12f, -0.62f, 0.52f, -0.42f, Z4 + 0.014f, a), box(0.64f, -0.62f, 1.28f, -0.42f, Z4 + 0.014f, dim);
  box(0.04f, -0.54f, 0.36f, -0.50f, Z4 + 0.018f, b), box(0.80f, -0.54f, 1.12f, -0.50f, Z4 + 0.018f, b);
}
}  // namespace

void monitorEnter(Ctx &c) {
  s = c.pool.take<State>(1);
  s->quads.init(c.pool);
  s->blocks.init(c.pool, CX, CY, 14);
  c.start3d();
}

void monitorUpdate(Ctx &c, float t) {
  Quads &q = s->quads;
  Stage g(c, q, t);
  g.bands = 0.16f;
  g.fog = {0.012f, 0.010f, 0.014f};
  g.look(SHOTS, 42, 0.3f, 40, 0.3f);
  const float bad = smooth(1, 8, t), alarm = t > 6.2f ? 1.0f : 0.0f;
  const float blink = alarm * (0.5f + 0.5f * sinT(t * 0.5f + 0.2f));
  const Rgb lit = mixRgb({0.10f, 0.20f, 0.24f}, {0.36f, 0.04f, 0.02f}, bad);
  // The room behind: racks out of focus are bars of lamps
  for (int i = 0; i < 13; i++) {
    const float x = -11 + i * 1.8f, l = 0.6f + 0.4f * hashf(i + 9);
    const Rgb c0 = Rgb{0.028f, 0.032f, 0.040f} * l;
    q.fade({x, -5, -7}, {x + 1.6f, -5, -7}, {x + 1.6f, 5, -7}, {x, 5, -7}, toColor(c0 * 0.6f), toColor(c0 * 1.8f));
    for (int k = 0; k < 9; k++) {
      const uint32_t h = g2::hash32((uint32_t)(i * 16 + k) + 900);
      const float y = -3.2f + k * 0.85f + 0.3f * hashf(h), lx = x + 0.2f + 1.0f * hashf(h + 1);
      const float on = (g2::hash32(h + (uint32_t)(t * 5)) & 3) ? 1.0f : 0.2f;
      const Rgb lc = hashf(h + 2) < 0.4f + 0.6f * bad ? Rgb{0.70f, 0.06f, 0.03f} : Rgb{0.10f, 0.38f, 0.55f};
      q.rect(lx, y, lx + 0.09f, y + 0.09f, -6.9f, toColor(lc * on));
    }
  }
  // The desk, lit by the screen, with what somebody left there
  q.fade({-7, -2.75f, 4.5f}, {7, -2.75f, 4.5f}, {7, -2.75f, -1.6f}, {-7, -2.75f, -1.6f}, toColor(lit * 0.10f), toColor(lit * 0.75f));
  const Rgb k0 = lit * 0.45f + Rgb{0.03f, 0.03f, 0.035f};
  g2::Color dark[6] = {toColor(k0 * 0.5f), toColor(k0 * 0.5f), toColor(k0 * 1.2f), 0, toColor(k0 * 0.35f), 0};
  q.box({0, -2.45f, -0.3f}, {0.35f, 0.32f, 0.15f}, 23, dark);
  q.box({0, -2.70f, -0.1f}, {1.0f, 0.05f, 0.5f}, 23, dark);
  q.box({-0.4f, -2.66f, 2.1f}, {1.5f, 0.08f, 0.45f}, 23, dark);
  for (int i = 0; i < 24; i++) {  // the keys
    const float x = -1.80f + (i % 8) * 0.355f, z = 1.82f + (i / 8) * 0.27f;
    q.put({x, -2.56f, z + 0.20f}, {x + 0.29f, -2.56f, z + 0.20f}, {x + 0.29f, -2.56f, z}, {x, -2.56f, z}, toColor(k0 * (1.7f - 0.3f * (i / 8))));
  }
  for (int i = 0; i < 8; i++) {  // a mug
    const float a = i / 8.0f, b = (i + 1) / 8.0f, r = 0.30f;
    const vec3f m = {3.3f, -2.75f, 0.9f};
    const float l = 0.25f + maxf(0, -sinT(a + 0.06f)) * 1.6f + maxf(0, -cosT(a + 0.06f)) * 0.5f;
    q.put({m.x + r * cosT(b), m.y, m.z + r * sinT(b)}, {m.x + r * cosT(a), m.y, m.z + r * sinT(a)}, {m.x + r * cosT(a), m.y + 0.72f, m.z + r * sinT(a)},
          {m.x + r * cosT(b), m.y + 0.72f, m.z + r * sinT(b)}, toColor((lit + Rgb{0.02f, 0.02f, 0.03f}) * l));
  }
  // The monitor
  g2::Color rim[6];
  for (int i = 0; i < 6; i++) rim[i] = toColor(Rgb{0.05f, 0.055f, 0.065f} * (i == 2 ? 2.2f : 1));
  q.box({0, 0, -0.12f}, {HX + 0.14f, HY + 0.14f, 0.11f}, 63, rim);
  q.rect(-HX, -HY, HX, HY, 0.0f, toColor(mixRgb({0.015f, 0.045f, 0.060f}, {0.10f, 0.012f, 0.012f}, bad * 0.8f + 0.2f * blink)));
  const bool covered = t > 13.4f;
  if (!covered) {
    nodes(g, bad, blink);
    side(g, bad, blink);
    if (alarm > 0 && t < 12.5f) alarmWindow(g, blink);
  }
  if (t > 7.5f) {
    putSquares(g, -HX, -HY, 0.06f, CS, CX, CY, squareTime, [](int, int, uint32_t) { return false; }, 0.02f, &s->blocks);
  }
  g.done();
  float br = maxf(0.6f * burst(t, 6.2f, 0.25f), maxf(burst(t, 7.7f, 0.4f), 0.7f * burst(t, 10.6f, 0.3f)));
  glitch(c, maxf(br, 0.8f * smooth(13.5f, 14, t)));
  c.post.fade = 1 - smooth(0, 0.6f, t);
}

}  // namespace demo
