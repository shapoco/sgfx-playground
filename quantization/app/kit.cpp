#include "kit.hpp"

namespace demo {

Stage::Stage(Ctx &ctx, Quads &quads, float time) : c(ctx), q(quads), t(time) {
  tick = (int)(t * 14);
  pulse = 0.76f + 0.18f * sinT(t * 0.28f) + 0.06f * sinT(t * 1.1f);
  hot = Rgb{1.0f, 0.10f, 0.04f} * (0.75f + 0.35f * pulse);
}

void Stage::look(const vec3f &e, const vec3f &at, float roll, float fov, float zNear, float zFar) {
  eye = e;
  ahead = g3::normalize(at - eye);
  reach = std::sqrt(1.0f + (float)(c.w * c.w) / (c.h * c.h)) * std::tan(fov * 0.5f * PI / 180) * c.wide;
  slope = std::sqrt(1 + reach * reach);
  const vec3f over = {std::sin(roll), std::cos(roll), 0};
  right = g3::normalize(g3::cross(ahead, over));
  up = g3::cross(right, ahead);
  c.begin3d();
  c.perspective(fov, zNear, zFar);
  c.g3d.setClearColor({fog.r, fog.g, fog.b, 1});
  c.g3d.lookAt(eye, at, over);
  c.g3d.setMaterial(PLAIN);
  q.begin(c.g3d, eye);
}

void Stage::lookShots(const Shot *shots, int n, float fov, float zNear, float zFar, float amount) {
  int k = 0;
  while (k < n - 2 && t > shots[k + 1].t) k++;
  const Shot &a = shots[k], &b = shots[k + 1];
  const float ck = smooth(a.t, b.t, t);
  const vec3f sway = {0.25f * amount * sinT(t * 0.11f), 0.20f * amount * sinT(t * 0.083f + 0.3f), 0};
  look(mix3(a.eye, b.eye, ck) + sway, mix3(a.at, b.at, ck), mix(a.roll, b.roll, ck), fov, zNear, zFar);
}

bool Stage::project(const vec3f &p, float &x, float &y, float &depth) const {
  const vec3f d = p - eye;
  depth = g3::dot(d, ahead);
  if (depth < 0.01f) return false;
  x = c.w * 0.5f + g3::dot(d, right) / depth * c.focal;
  y = c.h * 0.5f - g3::dot(d, up) / depth * c.focal;
  return true;
}

void Stage::glow(const vec3f &p, float radius, float level) {
  float x, y, depth;
  if (project(p, x, y, depth)) c.glow.spot(x, y, minf(radius * c.focal / depth, c.h * 0.4f), level);
}

Rgb Stage::fogged(const Rgb &col, const vec3f &p) const {
  if (fogTo <= fogFrom) return col;
  return mixRgb(col, fog, clamp01((g3::dot(p - eye, ahead) - fogFrom) / (fogTo - fogFrom)));
}

void Stage::metal(const vec3f &p, uint32_t seed, float glow, float amb, float heat, g2::Color *out) const {
  const float own = 0.72f + 0.45f * (float)(seed & 255) / 255;
  const float band = fract((p.x * 0.55f + p.y * 0.35f - p.z * 0.5f) * bands - t * 0.07f);
  const float shine = band < 0.22f ? sinT(band * (0.5f / 0.22f)) : 0;
  const float far = fogTo > fogFrom ? clamp01((g3::dot(p - eye, ahead) - fogFrom) / (fogTo - fogFrom)) : 0;
  for (int i = 0; i < 6; i++) {
    const float l = key[i] * own * (0.35f + 0.65f * amb) * (0.62f + sheen * shine * (i == 4 || i == 2 ? 1 : 0.4f));
    Rgb col = tint * l + hot * (0.10f * glow * (i == 4 ? 0.4f : 1));
    col = mixRgb(col, Rgb{1.0f, 0.20f, 0.10f}, heat);
    out[i] = toColor(far > 0 ? mixRgb(col, fog, far) : col);
  }
}

void Stage::cube(const vec3f &p, float half, uint32_t seed, float heat, float amb, uint32_t mask, float glow) {
  if (half <= 0 || out(p, half * 1.75f)) return;
  mask &= q.facing(p, {half, half, half});
  if (!mask) return;
  g2::Color cs[6];
  metal(p, seed, glow, amb, heat, cs);
  q.cube(p, half, mask, cs);
}

void Blocks::init(Pool &pool, int c, int r, uint32_t seed, int most, bool aligned) {
  cols = c, rows = r;
  code = pool.take<uint8_t>(c * r);
  if (!code) return;
  for (int i = 0; i < c * r; i++) code[i] = 0;
  // The largest first, each tried at every place in a few turns
  for (int n = aligned ? 2 : most; n > 1; n--) {
    const float often = n == 4 ? 0.015f : (n == 3 ? 0.045f : (aligned ? 0.42f : 0.17f));
    for (int y = 0; y + n <= r; y++) {
      for (int x = 0; x + n <= c; x++) {
        if (aligned && ((x | y) & 1)) continue;
        if (hashf(seed * 7919 + (uint32_t)(n * 4096 + y * 64 + x)) > often) continue;
        bool free = true;
        for (int k = 0; k < n * n && free; k++) free = !code[(y + k / n) * c + x + k % n];
        if (!free) continue;
        for (int k = 0; k < n * n; k++) code[(y + k / n) * c + x + k % n] = (uint8_t)((n - 1) << 4 | (k / n) << 2 | k % n);
      }
    }
  }
}

void putCore(Stage &s, ModelView &w) {
  const Model &m = w.m;
  if (w.front <= 0) return;
  uint16_t map[160];
  int used = 0;
  for (int i = 0; i < m.coreVerts; i++) map[i] = 0xFFFF;
  for (int i = 0; i < m.coreTris; i++) {
    const uint16_t *x = m.coreTri + i * 3;
    if (w.front < m.core[x[0]].t * MODEL_TIME - 0.02f) continue;
    uint16_t k[3];
    for (int j = 0; j < 3; j++) {
      const ModelCore &a = m.core[x[j]];
      if (map[x[j]] == 0xFFFF) {
        map[x[j]] = (uint16_t)used;
        g3::Vertex &v = w.b.v[used++];
        v.position = vec3f{a.p[0] * m.unit, a.p[1] * m.unit, a.p[2] * m.unit} + w.at;
        // Waves of light run out from where it began
        const float l = 0.60f + 0.40f * sinT(a.t * MODEL_TIME * 2.2f - s.t * 0.42f);
        v.color = toColor(Rgb{1.0f, 0.085f, 0.03f} * (l * (0.55f + 0.45f * s.pulse)));
      }
      k[j] = map[x[j]];
    }
    w.b.tri(k[0], k[1], k[2]);
  }
  w.b.flush(s.c.g3d, used);
}

void glitch(Ctx &c, float g) {
  c.post.tear = g * 0.55f;
  c.post.split = (int)(g * 6 * c.unit);
}

}  // namespace demo
