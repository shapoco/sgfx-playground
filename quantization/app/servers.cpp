// The server room: the aisle, three racks, the aisle again when it has spread.
// The floor is a dark mirror: what stands on it is drawn a second time,
// upside down and dimmer.

#include "kit.hpp"
#include "scenes.hpp"

#include <initializer_list>

namespace demo {
namespace {

struct State {
  Quads quads;
};
State *s;

constexpr float AISLE = 0.62f, DEPTH = 0.60f, HIGH = 2.05f;  // half the width; of a rack: along the aisle, up

// A side of the aisle: u along it (away from the start), v up, w out of the wall
struct Wall {
  Quads &q;
  bool left, mirror;
  vec3f at(float u, float v, float w) const { return {left ? -AISLE + w : AISLE - w, mirror ? -v : v, -u}; }
  void rect(float u0, float v0, float u1, float v1, float w, const Rgb &low, const Rgb &high) const {
    const float k = mirror ? 0.30f : 1.0f;
    const g2::Color a = toColor(low * k), b = &low == &high ? a : toColor(high * k);
    if (left != mirror) q.fade(at(u0, v0, w), at(u1, v0, w), at(u1, v1, w), at(u0, v1, w), a, b);
    else q.fade(at(u1, v0, w), at(u0, v0, w), at(u0, v1, w), at(u1, v1, w), a, b);
  }
  void rect(float u0, float v0, float u1, float v1, float w, const Rgb &c) const { rect(u0, v0, u1, v1, w, c, c); }
};

// How far the red has come: of the lamps, 0..1
struct Room {
  Stage &g;
  float bad;
  int wrong = -1;  // of the units of a rack: the one with the lamp
  float wrongLevel = 0;
};

Rgb lampColor(const Room &r, uint32_t h) {
  const float t = r.g.t;
  if (hashf(h + 77) < r.bad) {
    const float on = (g2::hash32(h + (uint32_t)(t * (3 + (h & 3)))) & 3) ? 1.0f : 0.25f;
    return Rgb{1.0f, 0.10f, 0.05f} * on;
  }
  const uint32_t kind = h >> 5 & 15;
  // Most blink with the traffic, some are always on
  const float on = (h >> 9 & 3) == 0 ? 1.0f : ((g2::hash32(h * 31 + (uint32_t)(t * (4 + (h >> 11 & 7)))) & 3) ? 1.0f : 0.12f);
  // All is well: nothing but cold colors
  const Rgb c = kind < 8 ? Rgb{0.20f, 0.88f, 1.0f} : (kind < 13 ? Rgb{0.25f, 0.50f, 1.0f} : Rgb{0.75f, 0.92f, 1.0f});
  return c * on;
}

// One rack; detail 0: far, 1: near, 2: filling the picture
void putRack(const Room &r, const Wall &w, float u, uint32_t seed, int detail) {
  Stage &g = r.g;
  const bool plain = detail < 0 || w.mirror;
  const float light = 0.80f + 0.4f * hashf(seed);
  auto shade = [&](float gray, float v) {
    const float l = gray * light * (0.35f + 0.65f * v / HIGH);
    const Rgb c = mixRgb(Rgb{0.80f, 0.92f, 1.10f} * l, Rgb{1.1f, 0.12f, 0.06f} * l, 0.55f * r.bad);
    return g.fogged(c, {0, 0, -u});
  };
  float v = 0.10f;
  for (int i = 0; v < HIGH - 0.12f && i < 24; i++) {
    const uint32_t h = g2::hash32(seed * 131 + i);
    const float high = detail > 0 ? 0.085f * (1 + (h & 3) % 3) : (detail ? 0.48f : 0.36f);
    const float top = minf(v + high, HIGH - 0.06f) - 0.012f;
    const float gray = 0.10f + 0.16f * (float)(h >> 4 & 15) / 15;
    if ((h >> 8 & 15) != 0) {  // (else an empty bay)
      // The lamps
      const int lamps = detail > 0 ? 2 + (h >> 12 & 3) : (detail < 0 && w.mirror ? 1 : 2);
      const float size = detail > 1 ? 0.0075f : (detail > 0 ? 0.010f : 0.014f);
      for (int k = 0; k < lamps; k++) {
        const float x = u + 0.090f + k * 0.030f + (h >> 14 & 1) * 0.26f * (detail < 2), y = (v + top) * 0.5f + ((h >> 15 & 1) ? 0.012f : 0);
        Rgb c = lampColor(r, h + k * 7919);
        if (i == r.wrong && k == 1 && !w.mirror) {
          c = mixRgb(Rgb{0.10f, 0.02f, 0.02f}, Rgb{1.0f, 0.10f, 0.05f}, r.wrongLevel);
          g.glow(w.at(x, y, 0.02f), 0.05f, r.wrongLevel * 0.30f);
        }
        w.rect(x, y - size, x + size * 2, y + size, 0.016f, c);
      }
      if (detail > 1 && !w.mirror) {
        // Handles, a grille of slots, the plate
        for (float x : {0.055f, DEPTH - 0.075f}) w.rect(u + x, v + 0.012f, u + x + 0.018f, top - 0.012f, 0.014f, shade(0.45f, v), shade(0.75f, v));
        const int slots = 9;
        if (h & 1) {
          for (int k = 0; k < slots; k++) {
            const float x = u + 0.24f + k * 0.030f;
            w.rect(x, v + 0.018f, x + 0.018f, top - 0.018f, 0.004f, shade(0.02f, v));
          }
        } else {
          for (int k = 0; k < 4; k++) {
            const float x = u + 0.24f + k * 0.068f;
            w.rect(x, v + 0.014f, x + 0.060f, top - 0.014f, 0.006f, shade(gray * 0.5f, v), shade(gray * 1.9f, v));
            w.rect(x + 0.006f, v + 0.02f, x + 0.012f, top - 0.02f, 0.008f, shade(0.6f, v));
          }
        }
      }
      if (detail > 0) w.rect(u + 0.045f, v, u + DEPTH - 0.045f, top, 0, shade(gray * 0.75f, v), shade(gray * 1.35f, v + 0.2f));
      else w.rect(u + 0.045f, v, u + DEPTH - 0.045f, top, 0, shade(gray, v + 0.1f));
    }
    v += high;
  }
  if (detail >= 0 || !w.mirror) w.rect(u, 0, u + 0.035f, HIGH, 0.012f, shade(0.10f, 0), shade(0.42f, HIGH));
  if (!plain) w.rect(u + DEPTH - 0.035f, 0, u + DEPTH, HIGH, 0.012f, shade(0.08f, 0), shade(0.34f, HIGH));
  if (detail > 0) w.rect(u, 0, u + DEPTH, HIGH, -0.06f, shade(0.025f, 0.2f), shade(0.04f, HIGH));
}

void aisle(Room &r, float from, float eyeU) {
  Stage &g = r.g;
  // Lamps in the ceiling, and on the floor what they leave there
  for (int k = 0; k < 9; k++) {
    const float u = (g3::floorInt(eyeU / 1.8f) + k) * 1.8f + 0.5f;
    if (u < eyeU + 0.3f) continue;
    const bool dead = hashf(k + 40 + g3::floorInt(eyeU / 1.8f)) < 0.2f;
    const float level = dead ? 0.10f : 0.80f;
    const Rgb c = g.fogged(mixRgb(Rgb{0.75f, 0.88f, 1.0f}, Rgb{0.9f, 0.10f, 0.05f}, 0.7f * r.bad) * level, {0, 0, -u});
    g.q.put({-0.16f, 2.6f, -u - 1.0f}, {0.16f, 2.6f, -u - 1.0f}, {0.16f, 2.6f, -u}, {-0.16f, 2.6f, -u}, toColor(c));
    g.q.put({-0.16f, -2.6f, -u}, {0.16f, -2.6f, -u}, {0.16f, -2.6f, -u - 1.0f}, {-0.16f, -2.6f, -u - 1.0f}, toColor(c * 0.22f));
    // The trays with the cables under it
    for (float x : {-0.45f, 0.36f}) {
      if (k > 4) break;
      const g2::Color cs[6] = {toColor(g.fogged(Rgb{0.07f, 0.08f, 0.10f}, {0, 0, -u})), toColor(g.fogged(Rgb{0.05f, 0.06f, 0.07f}, {0, 0, -u})), 0,
                               toColor(g.fogged(Rgb{0.025f, 0.028f, 0.034f}, {0, 0, -u})), toColor(Rgb{0.05f, 0.05f, 0.06f}), 0};
      g.q.box({x, 2.34f, -u - 0.4f}, {0.07f, 0.03f, 0.88f}, 27, cs);
    }
  }
  const int first = g3::floorInt((eyeU + 0.55f - from) / DEPTH);
  for (int i = 0; i < 11; i++) {
    const int n = first + i;
    const float u = from + n * DEPTH;
    for (int side = 0; side < 2; side++) {
      const uint32_t seed = (uint32_t)(n * 2 + side + 100);
      putRack(r, {g.q, side == 0, false}, u, seed, i < 3 ? 1 : (i < 5 ? 0 : -1));
      if (i < 5) putRack(r, {g.q, side == 0, true}, u, seed, -1);
    }
  }
  // The dark behind the far ones and those in the floor
  for (int side = 0; side < 2; side++) {
    const Wall up = {g.q, side == 0, false}, down = {g.q, side == 0, true};
    for (int i = 0; i < 13; i += 5) {
      const float u0 = from + (first + (i ? i : 0)) * DEPTH, u1 = from + (first + (i + 5 < 13 ? i + 5 : 13)) * DEPTH;
      const Rgb c = g.fogged(mixRgb(Rgb{0.024f, 0.028f, 0.034f}, Rgb{0.033f, 0.004f, 0.002f}, 0.55f * r.bad), {0, 0, -(u0 + u1) * 0.5f});
      if (i) up.rect(u0 - (i == 5 ? 2 * DEPTH : 0), 0, u1, HIGH, -0.061f, c);
      if (!i) down.rect(u0, 0, u1, HIGH, -0.06f, c);
    }
  }
}

}  // namespace

void serversEnter(Ctx &c) {
  s = c.pool.take<State>(1);
  s->quads.init(c.pool);
  c.start3d();
}

void corridorUpdate(Ctx &c, float t) {
  Stage g(c, s->quads, t);
  g.fogFrom = 2.0f, g.fogTo = 8.5f, g.fog = {0.010f, 0.014f, 0.020f};
  const float u = t * 0.20f;
  g.look({0.10f * sinT(t * 0.05f), 0.13f + 0.012f * sinT(t * 0.13f), -u}, {0.02f, 0.62f, -u - 3}, 0.03f * sinT(t * 0.04f), 62, 0.08f, 20);
  Room r = {g, 0};
  aisle(r, 0, u);
  g.done();
  c.post.fade = maxf(1 - smooth(0.3f, 3.0f, t), smooth(13.6f, 14, t));
}

void rackUpdate(Ctx &c, float t) {
  // Three of them: 0..6 from below, 6..12 another, 12..22 the one
  Stage g(c, s->quads, t);
  g.fogFrom = 0.8f, g.fogTo = 4, g.fog = {0.010f, 0.014f, 0.020f};
  Room r = {g, 0};
  const float wall = -AISLE;
  uint32_t seed = 101;
  constexpr float LU = 0.128f;  // the lamp: along the rack
  if (t < 6) {
    const float k = t / 6;
    g.look({wall + 0.85f, 0.22f + 0.05f * k, 0.10f - 0.10f * k}, {wall, 0.95f + 0.05f * k, -0.42f}, -0.10f, 48, 0.05f, 12);
  } else if (t < 12) {
    const float k = (t - 6) / 6;
    seed = 164;
    g.look({wall + 0.62f, 1.62f - 0.10f * k, -0.86f}, {wall, 1.12f - 0.12f * k, -0.22f}, 0.08f, 46, 0.05f, 12);
  } else {
    seed = 212;
    const float k = t - 12, zoom = smooth(7.0f, 10.0f, k), in = zoom * zoom * zoom;
    // Irregular, and more and more on
    const float often = 0.25f + 0.6f * smooth(4, 9, k);
    r.wrong = 9;
    r.wrongLevel = k < 0.8f ? 0 : (hashf((uint32_t)(k * 9) + 7) < often ? 1.0f : 0.05f);
    // Where that lamp is
    float v = 0.10f, y = 0;
    for (int i = 0; i <= r.wrong; i++) {
      const uint32_t h = g2::hash32(seed * 131 + i);
      const float high = 0.085f * (1 + (h & 3) % 3), top = v + high - 0.012f;
      y = (v + top) * 0.5f + ((h >> 15 & 1) ? 0.012f : 0);
      v += high;
    }
    const vec3f lamp = {wall + 0.016f, y, -LU};
    const vec3f wide = {wall + 0.95f - 0.02f * k, y - 0.03f, -0.30f}, close = {wall + 0.022f, y, -LU};
    const vec3f eye = {mix(wide.x, close.x, 1 - (1 - in) * (1 - in)), mix(wide.y, close.y, zoom), mix(wide.z, close.z, zoom)};
    g.look(eye, mix3({wall, y, -0.30f}, lamp, zoom) - vec3f{0.05f, 0, 0}, 0.25f * in, 44, 0.004f, 12);
    c.glow.setColor(1.0f, 0.12f, 0.06f);
    c.glow.step(c.dt, 0.001f);
    c.post.fade = smooth(9.7f, 10, k);
    glitch(c, maxf(0.7f * burst(k, 3.9f, 0.2f), burst(k, 8.8f, 1.2f) > 0 ? 0.5f * smooth(8.8f, 10, k) : 0));
  }
  Wall w = {g.q, true, false};
  for (int i = -2; i < 3; i++) {
    Room other = r;
    if (i) other.wrong = -1;
    if (t > 20.0f && i) continue;
    putRack(other, w, i * DEPTH, seed + i, i == 0 || (t < 12 && i == 1) ? 2 : 1);
  }
  g.done();
  if (t < 0.4f) c.post.fade = 1 - t / 0.4f;
}

void redCorridorUpdate(Ctx &c, float t) {
  Stage g(c, s->quads, t);
  const float bad = clamp01(t / 7.0f);
  g.fogFrom = 2.0f, g.fogTo = 8.5f, g.fog = {0.012f + 0.05f * bad, 0.012f, 0.016f};
  const float u = 9 + t * 0.32f;
  g.look({-0.12f, 1.15f - 0.05f * t, -u}, {0.05f, 0.85f, -u - 3}, 0.10f + 0.02f * t, 62, 0.08f, 20);
  Room r = {g, bad * bad * 0.96f};
  aisle(r, 0, u);
  g.done();
  glitch(c, 0.6f * maxf(burst(t, 2.6f, 0.25f), burst(t, 5.4f, 0.4f)));
}

}  // namespace demo
