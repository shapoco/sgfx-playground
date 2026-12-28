// SIGNAL: a line on a dead channel becomes a stack of lines, and there is
// a face under them. A floating horizon: the lines are followed from the
// front to the back, and per column only what rises above all before is seen.

#include <algorithm>

#include "scenes.hpp"

namespace vessel {
namespace {

constexpr int N = 64;
struct State {
  uint8_t face[N * N], scream[N * N];
};
State *s;

inline float sample(const uint8_t *m, float x, float y) {
  if (x < 0 || y < 0 || x >= N - 1.01f || y >= N - 1.01f) return 0;
  const int xi = (int)x, yi = (int)y;
  const float fx = x - (float)xi, fy = y - (float)yi;
  const uint8_t *p = m + yi * N + xi;
  const float a = p[0] + (p[1] - p[0]) * fx, b = p[N] + (p[N + 1] - p[N]) * fx;
  return a + (b - a) * fy;
}

}  // namespace

void signalEnter(Ctx &c) {
  s = c.pool.take<State>(1);
  for (int y = 0; y < N; y++) {
    for (int x = 0; x < N; x++) {
      const float u = (x - 31.5f) / 31.5f * 1.0f, v = (31.5f - y) / 31.5f * 1.05f;
      // (the features more than the skull they are on: the sockets go deep)
      const float hollow = falloff(((std::fabs(u) - 0.225f) * (std::fabs(u) - 0.225f) * 1.3f + (v - 0.13f) * (v - 0.13f) * 2.4f) * 60);
      const float lips = falloff((u * u * 0.22f + (v + 0.41f) * (v + 0.41f) * 6) * 90);
      s->face[y * N + x] = (uint8_t)(clamp01(faceHeight(Shape::FACE, u, v) * 1.10f - 0.24f * hollow - 0.12f * lips) * 255);
      s->scream[y * N + x] = (uint8_t)(clamp01(faceHeight(Shape::SCREAM, u, v)) * 255);
    }
  }
  c.points.init(c.pool, c.quality > 1 ? 32000 : 11500, c.w, c.h);
  c.points.setColor(0.86f, 0.92f, 0.95f, 0.5f);
}

void signalUpdate(Ctx &c, float t) {
  t = hurry(t, 3, 13, 2);
  Points &p = c.points;
  p.begin();
  const int lines = c.quality > 1 ? 52 : 38;
  const float spread = smooth(4.5f, 9.0f, t) * (1 - smooth(17.0f, 17.7f, t));
  const float appear = smooth(8.0f, 13.5f, t);
  const bool wrong = (t > 14.5f && t < 14.72f) || (t > 16.0f && t < 16.9f);
  const float yaw = 0.30f * sinT(t * 0.07f);
  const int margin = (int)(c.w * mix(0.0f, 0.14f, smooth(4.5f, 7.0f, t)));
  static int16_t horizon[512];
  for (int x = 0; x < c.w; x++) horizon[x] = 32000;
  const float faceW = 62.0f / (c.h * 0.95f);
  // The signal: quiet, with a pulse running through at every second beat
  const float pulseAt = fract(t / 2) * 1.5f - 0.25f;
  for (int j = lines - 1; j >= 0; j--) {
    // (from the front, the lowest)
    const float k = (float)j / (lines - 1);
    if (j != lines / 2 && spread <= 0) continue;
    const float base = c.h * (0.5f + 0.02f + (k - 0.5f) * 0.80f * spread);
    const float dist = k - 0.5f;
    const float rowY = mix(0.0f, 63.0f, k);
    float last = -1;
    const float phase = t * 0.9f + j * 3.7f;
    const float hum = 2.2f + 3.0f * beat(t, 1.0f) * (1 - appear);
    int lit = (int)(127 * (j == lines / 2 ? 1.0f : smooth(std::fabs(dist) - 0.08f, std::fabs(dist) + 0.08f, spread * 0.6f)));
    lit = (int)(lit * (0.55f + 0.45f * k));
    if (t < 1.2f) lit = (int)(lit * smooth(0.2f, 1.2f, t));
    // The slow part at every 4th column, linear in between
    float hs = 0, hNext = 0, fs = 0, fNext = 0;
    const uint32_t seed = (uint32_t)(j * 7177) + (uint32_t)(t * 20) * 911u;
    auto slow = [&](int x, float &h, float &f) {
      const float u = (float)x / c.w - 0.5f;
      const float env = falloff(u * u * 26);
      h = (sinT(u * 7 + phase * 0.21f) * sinT(u * 11.3f - phase * 0.13f)) * hum * env;
      const float d = (u + 0.5f - pulseAt) * 26;
      if (d > -3 && d < 3 && spread < 0.6f) h += 34 * sinT(d * 0.33f) * falloff(d * d * 0.7f) * (1 - spread);
      f = 0;
      if (appear > 0) {
        float fx = 31.5f + (x - c.w * 0.5f) * faceW;
        fx += yaw * sample(s->face, fx, rowY) * (26.0f / 255);
        f = sample(wrong ? s->scream : s->face, fx, rowY) * (1.0f / 255);
        h += f * 50 * appear;
      }
    };
    const float slant = 9.0f * sinT(t * 0.16f);  // the light goes from side to side
    slow(margin, hNext, fNext);
    for (int x = margin; x < c.w - margin; x++) {
      const int q4 = (x - margin) & 3;
      if (q4 == 0) {
        hs = hNext, fs = fNext;
        slow(x + 4, hNext, fNext);
      }
      const float w4 = q4 * 0.25f;
      float h = hs + (hNext - hs) * w4;
      // (and a hash per column: the noise of the channel)
      h += (float)(((uint32_t)(x * 131) + seed) * 2654435761u >> 24) * (1.1f / 255) - 0.55f;
      int level = lit;
      if (appear > 0) level = (int)(level * clampf(1 + appear * (0.9f * (fs + (fNext - fs) * w4) - 0.62f + (fNext - fs) * slant), 0.10f, 1.4f));
      const int end = std::min(x - margin, c.w - margin - 1 - x);
      if (margin > 0 && end < 48) level = level * end / 48;
      const float y = base - h * c.unit;
      const int yi = (int)y, from = last < 0 ? yi : (int)last;
      last = y;
      if (yi < horizon[x]) {
        // The piece between the last column's height and this one
        int a = yi < from ? yi : from + 1, b = yi < from ? from - 1 : yi;
        if (from == yi) a = b = yi;
        if (b >= horizon[x]) b = horizon[x] - 1;
        for (int q = a; q <= b; q++) p.put(x, q, level);
        horizon[x] = (int16_t)yi;
      }
    }
  }
  p.end();

  c.glow.setColor(1, 0.12f, 0.06f);
  c.glow.step(c.dt, 0.05f);
  if (wrong) {
    const float g = 0.22f;
    for (int e = -1; e <= 1; e += 2) c.glow.spot(c.w * 0.5f + (e * 0.215f - yaw * 0.10f) * c.h * 0.5f, c.h * 0.43f, c.h * 0.055f, g);
  }
  if (wrong) c.post.tear = 0.7f, c.post.split = (int)(3 * c.unit);
  else c.post.tear = 0.35f * smooth(0.6f, 1, beat(t, 4.0f, 3)) * smooth(4, 6, t);

  if (t > 2 && t < 7) c.log(t - 2, "CARRIER DETECTED", DIM);
  if (t > 9 && t < 14.5f) c.log(t - 9, "01 SIGNAL    IT HAS NO BODY", BONE);
  if (t > 16.0f && t < 17.6f) c.log(9, "01 SIGNAL    REJECTED", RED);
}

}  // namespace vessel
