// SKIN: a sheet something presses against from behind. The shapes are
// height fields; the light on them is computed per texel of a small map (as
// smooth as the numbers are, not as the polygons), read bilinearly by the
// shader. The mesh is moved by the same heights.

#include "scenes.hpp"

#include <algorithm>

namespace vessel {

void makeSkinDetail(uint16_t *map) {
  constexpr int N = RELIEF_N;
  auto wrap = [](float x, float y, float scale, uint32_t seed) {
    // value noise that repeats with the tile
    const int cells = (int)(N / scale);
    const float u = x / scale, v = y / scale;
    const int xi = (int)u, yi = (int)v;
    const float fx = smooth(0, 1, u - xi), fy = smooth(0, 1, v - yi);
    auto at = [&](int a, int b) { return g2::hash01(a % cells, b % cells, seed); };
    return mix(mix(at(xi, yi), at(xi + 1, yi), fx), mix(at(xi, yi + 1), at(xi + 1, yi + 1), fx), fy);
  };
  for (int y = 0; y < N; y++) {
    for (int x = 0; x < N; x++) {
      const float a = wrap((float)x, (float)y, 32, 1), b = wrap((float)x, (float)y, 16, 2);
      const float c = wrap((float)x, (float)y, 8, 3), d = wrap((float)x, (float)y, 4, 4);
      // Folds, soft veins where two noises meet, pores
      const float q = a + b * 0.6f - 0.8f, vein = falloff(q * q * 60);
      map[y * N + x] = (uint16_t)(clamp01(0.10f + 0.20f * vein + 0.20f * b + 0.24f * c + 0.16f * d) * 255);
    }
  }
  packRelief(map, 1);
}

bool Skin::init(Ctx &c, bool hands, uint16_t *sharedDetail) {
  light = c.pool.take<uint8_t>(128 * 64);
  if (!light) return false;
  for (int k = 0; k < 3; k++) {
    key[k] = nullptr, weight[k] = 0;
    if (k == 2 && !hands) continue;
    key[k] = c.pool.take<uint16_t>(KX * KY);
    if (!key[k]) return false;
    for (int y = 0; y < KY; y++) {
      for (int x = 0; x < KX; x++) {
        const float u = (x + 0.5f) / KX * 1.5f, v = (31.5f - y) / 31.5f * 1.12f;
        key[k][y * KX + x] = (uint16_t)(clampf(faceHeight((Shape)k, u, v), 0, 1.9f) * 32768);
      }
    }
  }
  detail = sharedDetail;
  if (!detail) {
    detail = c.pool.take<uint16_t>(RELIEF_N * RELIEF_N);
    if (!detail) return false;
    makeSkinDetail(detail);
  }
  palette = c.pool.take<Palette>(1);
  if (!palette) return false;
  time = swell = handShift = 0;
  lx = -0.6f, ly = 0.7f, lz = 0.9f;
  map = LightMap{light, 7, 6, palette, detail, 1};
  shader = g3::Shader{nullptr, lightMapSpan, &map, g3::ShaderFlags::UV};
  material = g3::Material{{1, 1, 1, 1}, {0, 0, 0, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
                          g3::MaterialFlags::VERTEX_COLOR | g3::MaterialFlags::DOUBLE_SIDED, &shader};
  return true;
}

float Skin::height(int x, int y) const {
  x = x < 0 ? 0 : (x > 127 ? 127 : x), y = y < 0 ? 0 : (y > 63 ? 63 : y);
  const int half = x < 64 ? 63 - x : x - 64;
  float h = 0;
  for (int k = 0; k < 3; k++) {
    if (weight[k] <= 0) continue;
    int yy = y;
    if (k == 2) {
      yy += x < 64 ? (int)handShift : -(int)handShift;
      yy = yy < 0 ? 0 : (yy > 63 ? 63 : yy);
    }
    h += weight[k] * (float)key[k][yy * KX + half];
  }
  return h * (1.0f / 32768);
}

// The brightness of the 128 x 64 texels
VESSEL_HOT void Skin::shade(float gain) {
  static float rows[2][129], sx[128];
  for (int x = 0; x < 128; x++) sx[x] = swell * (sinT(x * 0.011f + time * 0.13f) + 0.5f * sinT(x * 0.027f - time * 0.21f));
  auto fill = [&](float *out, int y) {
    const float sy = swell * sinT(y * 0.023f + time * 0.17f);
    if (y > 63) y = 63;
    for (int x = 0; x < 128; x++) out[x] = sx[x] * sy;
    for (int k = 0; k < 3; k++) {
      if (weight[k] <= 0) continue;
      const float w = weight[k] * (1.0f / 32768);
      int yl = y, yr = y;
      if (k == 2) {
        yl = std::max(0, std::min(63, y + (int)handShift));
        yr = std::max(0, std::min(63, y - (int)handShift));
      }
      const uint16_t *l = key[k] + yl * KX, *r = key[k] + yr * KX;
      for (int x = 0; x < 64; x++) out[63 - x] += w * l[x], out[64 + x] += w * r[x];
    }
    out[128] = out[127];
  };
  fill(rows[0], 0);
  // 1 / sqrt(1 + s), s the squared slope up to 16
  static float tilt[257];
  if (tilt[0] == 0) {
    for (int i = 0; i <= 256; i++) tilt[i] = 1 / std::sqrt(1 + i * (1.0f / 16));
  }
  // The light changes slowly along the sheet: exact at every 8th texel, linear
  // in between. L: towards the lamp, H: halfway to a viewer above, both of
  // unit length; and how strong it is.
  struct Lamp {
    float lx, ly, lz, hx, hy, hz, power;
  };
  static Lamp lamps[17];
  for (int y = 0; y < 64; y++) {
    const float *a = rows[y & 1], *b = rows[(y + 1) & 1];
    fill(rows[(y + 1) & 1], y + 1);
    // No light gets into the open mouth
    const float my = (1.12f - y * (2.24f / 63) + 0.50f) * (1 / 0.215f);
    const float hole = weight[1] > 0 && my * my < 1 ? std::sqrt(1 - my * my) * 0.150f * (64 / 1.5f) * minf(1, weight[1]) : 0;
    uint8_t *o = light + y * 128;
    const float v = 1.12f - y * (2.24f / 63);
    for (int i = 0; i <= 16; i++) {
      const float u = (i * 8 - 63.5f) * (1.5f / 64);
      const float dx = lx - u, dy = ly - v, d2 = dx * dx + dy * dy + lz * lz, k = g3::inverseSqrt(d2);
      Lamp &m = lamps[i];
      m.lx = dx * k, m.ly = dy * k, m.lz = lz * k;
      const float h = g3::inverseSqrt(2 + 2 * m.lz);
      m.hx = m.lx * h, m.hy = m.ly * h, m.hz = (m.lz + 1) * h;
      const float ex = u * (1 / 1.5f), ey = v * (1 / 1.12f);
      m.power = gain * 200 * minf(1.3f, 2.0f / (0.9f + d2)) * (1.0f - 0.50f * clamp01(ex * ex * 0.6f + ey * ey * 0.5f));
    }
    const int mouth0 = (int)(63.5f - hole), mouth1 = (int)(63.5f + hole);
    for (int i = 0; i < 16; i++) {
      Lamp m = lamps[i];
      const Lamp &n = lamps[i + 1];
      constexpr float E = 1.0f / 8;
      const Lamp d = {(n.lx - m.lx) * E, (n.ly - m.ly) * E, (n.lz - m.lz) * E, (n.hx - m.hx) * E,
                      (n.hy - m.hy) * E, (n.hz - m.hz) * E, (n.power - m.power) * E};
      for (int x = i * 8; x < i * 8 + 8; x++) {
        const float nx = (a[x] - a[x + 1]) * 42.7f, ny = (b[x] - a[x]) * 28.1f;
        const float s2 = (nx * nx + ny * ny) * 16;
        const float t = tilt[s2 < 256 ? (int)s2 : 256];
        // The lamp, a little of a second light from the other side, and the
        // highlight of something wet
        float c = (nx * m.lx + ny * m.ly + m.lz) * t, e = (m.lz - nx * m.lx - ny * m.ly) * t;
        float h = (nx * m.hx + ny * m.hy + m.hz) * t;
        if (c < 0) c = 0;
        if (e < 0) e = 0;
        if (h < 0) h = 0;
        h *= h, h *= h, h *= h, h *= h, h *= h;
        const float l = (c * 0.50f + e * 0.15f + h * 0.55f) * m.power + 5;
        o[x] = (uint8_t)(l > 255 ? 255 : (int)l);
        m.lx += d.lx, m.ly += d.ly, m.lz += d.lz, m.hx += d.hx, m.hy += d.hy, m.hz += d.hz, m.power += d.power;
      }
    }
    for (int x = mouth0 + 1; hole > 0 && x <= mouth1; x++) {
      const int edge = std::min(x - mouth0, mouth1 + 1 - x);
      o[x] = (uint8_t)(edge > 3 ? o[x] >> 5 : o[x] >> edge);
    }
  }
}

void putSkin(Ctx &c, Skin &s, vec3f eye, vec3f target, float roll) {
  const int nx = c.quality > 1 ? 18 : 14, ny = c.quality > 1 ? 24 : 18;
  c.perspective(46, 0.05f, 20);
  c.g3d.setClearColor({0, 0, 0, 1});
  c.g3d.lookAt(eye, target, {sinT(roll), cosT(roll), 0});
  c.g3d.setMaterial(s.material);
  putGrid(c.g3d, nx, ny, true, [&](int i, int j, g3::Vertex &v) {
    const float x = (float)i / nx, y = (float)j / ny;
    const float tx = 1 + x * 125.5f, ty = 1 + y * 61;
    // (the outermost columns reach further: no edge in sight)
    v.position = {(x - 0.5f) * 3 + (i == 0 ? -1.2f : (i == nx ? 1.2f : 0)), (0.5f - y) * 2.24f + (j == 0 ? 0.6f : (j == ny ? -0.6f : 0)), s.height((int)tx, (int)ty) * 0.62f};
    v.normal = {0, 0, 1};
    v.uv = {tx, ty};
    v.color = g3::VERTEX_WHITE;
  });
}

namespace {
Skin *sheet;
// Black rubber, then flesh from within
constexpr Stop RUBBER[] = {{0, 0.00f, 0.00f, 0.00f}, {0.25f, 0.05f, 0.05f, 0.06f}, {0.55f, 0.22f, 0.20f, 0.20f},
                           {0.80f, 0.62f, 0.56f, 0.52f}, {1, 1.0f, 0.97f, 0.92f}};
constexpr Stop FLESH[] = {{0, 0.03f, 0.00f, 0.00f}, {0.25f, 0.20f, 0.02f, 0.02f}, {0.55f, 0.52f, 0.13f, 0.09f},
                          {0.80f, 0.88f, 0.52f, 0.40f}, {1, 1.0f, 0.93f, 0.85f}};
}  // namespace

void skinEnter(Ctx &c) {
  sheet = c.pool.take<Skin>(1);
  sheet->init(c, true);
  c.start3d();
}

void skinUpdate(Ctx &c, float t) {
  Skin &s = *sheet;
  s.time = t;
  s.swell = 0.035f + 0.03f * beat(t, 1.0f, 2);
  // Hands feel their way, let go; then the face, resting, breathing; then it
  // screams without a sound
  const float push = smooth(3, 5.5f, t) * (1 - smooth(8.4f, 10.2f, t));
  s.weight[2] = push * (0.80f + 0.12f * sinT(t * 0.9f));
  s.handShift = 5 + 7 * smooth(5.5f, 8.8f, t);
  const float face = smooth(8.2f, 11.5f, t), scream = smooth(16.6f, 18.0f, t);
  const float breath = 1 + 0.05f * sinT(t * 0.33f);
  s.weight[0] = face * (1 - scream) * breath;
  s.weight[1] = scream * (1.08f + 0.05f * sinT(t * 4.1f));
  s.lx = 0.85f * sinT(0.10f + t * 0.040f), s.ly = 0.62f * cosT(t * 0.025f);
  Stop stops[5];
  mixStops(RUBBER, FLESH, 5, smooth(15.5f, 18.2f, t), stops);
  s.palette->set(stops, 5);
  s.shade(smooth(0, 3, t) * (1.05f + 0.12f * beat(t, 1.0f, 3)));

  // The camera comes nearer, and at the end goes into the mouth
  const float in = smooth(21.0f, 24.8f, t);
  vec3f eye = {0.75f * sinT(0.08f + t * 0.022f), 0.22f * sinT(t * 0.031f), 2.35f - 0.35f * smooth(4, 18, t)};
  vec3f to = {0, 0, 0.2f};
  if (t > 8.6f && t < 13) eye.z += 0.12f * smooth(8.6f, 9.4f, t) * (1 - smooth(9.4f, 13, t));
  eye = g3::lerp(eye, {0, -0.50f, 0.52f}, in * in);
  to = g3::lerp(to, {0, -0.52f, -0.3f}, in);
  c.begin3d();
  putSkin(c, s, eye, to, 0.012f * sinT(t * 0.07f) + 0.05f * in);
  c.end3d();

  c.post.fade = t > 24.85f ? 1 : 0;
  if (scream > 0.2f) c.post.tear = 0.25f * beat(t, 1.0f), c.post.split = (int)(2.5f * c.unit * beat(t, 1.0f));
  if (t > 3.5f && t < 8.5f) c.log(t - 3.5f, "05 SKIN    SOMETHING IS BEHIND IT", BONE);
  if (t > 11.5f && t < 16) c.log(t - 11.5f, "05 SKIN    IT REMEMBERS A FACE", BONE);
  if (t > 18 && t < 23) c.log(9, "05 SKIN    IT WANTS OUT", BONE);
}

}  // namespace vessel
