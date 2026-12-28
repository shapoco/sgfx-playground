// DUST: after the storm, silence. A few thousand points drift together into
// the head. No renderer: the points are turned, projected and added to the
// rows by the demo itself.

#include "scenes.hpp"

namespace vessel {
namespace {

struct Mote {
  int8_t x, y, z;     // 1/100
  int8_t nx, ny, nz;  // 1/127
  uint8_t r0, r1;     // random
};
struct State {
  Mote *motes;
  int n;
};
State *s;

}  // namespace

void dustEnter(Ctx &c) {
  s = c.pool.take<State>(1);
  s->n = c.quality > 1 ? 15000 : 5600;
  s->motes = c.pool.take<Mote>(s->n);
  c.points.init(c.pool, s->n, c.w, c.h);
  c.points.size = c.quality > 1 ? 2 : 1;
  g2::Rng rng(99);
  int i = 0;
  for (int tries = 0; i < s->n && tries < s->n * 4; tries++) {
    const float a = g2::hash01(rng.next()), b = g2::hash01(rng.next());
    float x, y, z, nx, ny, nz;
    if ((tries & 7) > 1) {
      // The face: the height field, thicker where it is steep
      x = (a * 2 - 1) * 0.66f, y = (b * 2 - 1) * 0.92f;
      const float e = 0.012f, h = faceHeight(Shape::FACE, x, y);
      if (h < 0.20f) continue;
      nx = (faceHeight(Shape::FACE, x - e, y) - faceHeight(Shape::FACE, x + e, y)) / (2 * e);
      ny = (faceHeight(Shape::FACE, x, y - e) - faceHeight(Shape::FACE, x, y + e)) / (2 * e);
      nx *= 1.5f, ny *= 1.5f, nz = 1;
      z = h - 0.25f;
    } else {
      // The back of the skull
      const float az = a, cy = b * 2 - 1, sn = std::sqrt(1 - cy * cy);
      nx = sn * cosT(az), ny = cy, nz = -std::fabs(sn * sinT(az));
      x = nx * 0.60f, y = ny * 0.70f + 0.17f, z = nz * 0.70f + 0.02f;
      if (y < -0.35f) continue;
    }
    const float k = g3::inverseSqrt(nx * nx + ny * ny + nz * nz) * 127;
    s->motes[i++] = {(int8_t)(x * 100), (int8_t)(y * 100), (int8_t)(z * 100), (int8_t)(nx * k), (int8_t)(ny * k), (int8_t)(nz * k),
                     (uint8_t)(g2::hash32((uint32_t)i) >> 9), (uint8_t)(g2::hash32((uint32_t)i + 90001) >> 13)};
  }
  s->n = i;
}

void dustUpdate(Ctx &c, float t) {
  t = hurry(t, 0, 8, 2);
  Points &p = c.points;
  p.begin();
  const float yaw = 0.105f * sinT(t * 0.055f - 0.12f), cy = cosT(yaw), sy = sinT(yaw);
  const float pitch = 0.02f * sinT(t * 0.05f), cp = cosT(pitch), sp = sinT(pitch);
  const float dist = 3.1f - 1.45f * smooth(5, 15.5f, t), f = c.h * 1.25f / c.wide;
  const float gone = maxf(0.0f, t - 15.5f);
  const float light = t * 0.06f + 0.4f, lx = sinT(light) * 0.85f, lz = 0.25f + 0.45f * cosT(light) * cosT(light), ly = 0.35f;
  const float fadeIn = smooth(0, 2, t);
  const int n = s->n;
  for (int i = 0; i < n; i++) {
    const Mote &m = s->motes[i];
    constexpr float U = 0.01f, V = 1.0f / 127, R = 1.0f / 255;
    float x = m.x * U, y = m.y * U, z = m.z * U;
    const float r0 = m.r0 * R, r1 = m.r1 * R;
    const float r2 = (float)((uint32_t)(m.r0 * 73 + m.r1 * 151 + m.x * 37 + m.y * 91) * 2654435761u >> 24) * R;
    // Still on its way: around in a wide, slow whirl
    float away = 1 - smooth(1.0f + r0 * 4, 5.0f + r0 * 4, t);
    if (away > 0) {
      const float a = r1 + t * 0.035f, far = 0.8f + 1.6f * r0;
      x += (far * cosT(a) - x) * away, z += (far * sinT(a) - z) * away, y += ((r2 - 0.5f) * (0.5f + r0) * 1.2f - y + 0.25f * sinT(a * 2)) * away;
    }
    float dim = 1;
    if (gone > 0) {
      // Taken by the wind, from one side on
      const float g = gone - (0.66f - x) * 1.3f - r0 * 0.6f;
      if (g > 0) x += g * g * (0.9f + r1), y += g * (r0 - 0.35f) * 0.6f + 0.10f * sinT(g * 0.6f + r1) * g, z += (r1 - 0.5f) * g, dim = falloff(g * 0.8f);
    }
    const float tx = x * cy + z * sy, tz = z * cy - x * sy;
    const float ty = y * cp - tz * sp, tz2 = tz * cp + y * sp;
    const float nx = (m.nx * cy + m.nz * sy) * V, nz = (m.nz * cy - m.nx * sy) * V, ny = m.ny * V;
    float l;
    if (nz < 0.02f && away < 0.5f && gone <= 0) {
      l = 0.05f * smooth(-0.6f, 0, nz);  // turned away: nearly hidden
      if (l < 0.01f) continue;
    } else {
      l = maxf(0, nx * lx + ny * ly + nz * lz), l = 0.06f + 1.75f * l * (0.4f + 0.6f * l);
      l = l * (1 - away) + 0.30f * away;
    }
    const float k = f / (dist - tz2);
    const int sxp = (int)(c.w * 0.5f + tx * k), syp = (int)(c.h * 0.5f - ty * k);
    p.put(sxp, syp, (int)(l * dim * fadeIn * 127));
  }
  p.end();
  p.setColor(0.80f, 0.90f, 1.0f, 0.5f);

  // The eyes light up, once the face is there
  c.glow.setColor(1, 0.10f, 0.05f);
  c.glow.step(c.dt, 0.02f, 0.10f);
  const float on = smooth(10.5f, 11.2f, t) * (1 - smooth(15.5f, 17, t));
  if (on > 0) {
    for (int e = -1; e <= 1; e += 2) {
      const float x = e * 0.225f, y = 0.13f, z = 0.28f;
      const float tx = x * cy + z * sy, tz = z * cy - x * sy, k = f / (dist - tz);
      const float px = c.w * 0.5f + tx * k, py = c.h * 0.5f - y * k;
      c.glow.spot(px, py, 0.07f * k, on * (0.05f + 0.10f * beat(t, 1.0f, 3)));
      c.glow.spot(px, py, 0.022f * k, on * 0.40f);
    }
  }
  if (t > 5.5f && t < 10) c.log(t - 5.5f, "06 DUST    IT NEEDS NO BODY", BONE);
  if (t > 12 && t < 16) c.log(t - 12, "06 DUST    IT IS ALREADY HERE", BONE);
}

}  // namespace vessel
