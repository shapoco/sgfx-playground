// The last vessel: an eye, over the whole screen. The iris is a relief of
// fibers in polar coordinates, the lids are skin.

#include "scenes.hpp"

namespace vessel {
namespace {

struct State {
  uint16_t *fibers, *skin;  // RELIEF_N x RELIEF_N
  Palette iris, ring, white, lid;
  Relief ringRelief, irisRelief, whiteRelief, lidRelief;
  g3::Shader ringShader, irisShader, whiteShader, lidShader;
  g3::Material ringMat, irisMat, whiteMat, lidMat, plain, shine;
};
State *s;

constexpr Stop IRIS[] = {{0, 0.02f, 0.00f, 0.00f}, {0.25f, 0.13f, 0.05f, 0.05f}, {0.55f, 0.36f, 0.33f, 0.34f},
                         {0.80f, 0.68f, 0.70f, 0.70f}, {1, 0.95f, 0.98f, 0.96f}};
// Around the pupil: the red of all the media before
constexpr Stop RING[] = {{0, 0.05f, 0.00f, 0.00f}, {0.25f, 0.34f, 0.02f, 0.01f}, {0.55f, 0.90f, 0.12f, 0.06f},
                         {0.80f, 1.0f, 0.40f, 0.22f}, {1, 1.0f, 0.85f, 0.70f}};
constexpr Stop WHITE[] = {{0, 0.05f, 0.01f, 0.01f}, {0.3f, 0.34f, 0.17f, 0.15f}, {0.6f, 0.72f, 0.58f, 0.52f},
                          {0.85f, 0.95f, 0.90f, 0.84f}, {1, 1, 1, 1}};
constexpr Stop LID[] = {{0, 0.00f, 0.00f, 0.00f}, {0.25f, 0.06f, 0.05f, 0.05f}, {0.55f, 0.27f, 0.22f, 0.21f},
                        {0.80f, 0.68f, 0.58f, 0.53f}, {1, 1.0f, 0.95f, 0.90f}};

void material(g3::Material &m, g3::Shader &sh, Relief &r, const uint16_t *map, const Palette *p, int depth) {
  r = Relief{map, p, depth};
  sh = g3::Shader{nullptr, reliefSpan, &r, g3::ShaderFlags::UV};
  m = g3::Material{{1, 1, 1, 1}, {0, 0, 0, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
                   g3::MaterialFlags::VERTEX_COLOR | g3::MaterialFlags::DOUBLE_SIDED, &sh};
}

}  // namespace

void eyeEnter(Ctx &c) {
  constexpr int N = RELIEF_N;
  // (one map in the small block of memory: more is left for the triangles)
  uint16_t *fibers = c.pool.take<uint16_t>(N * N), *skin = c.pool.take<uint16_t>(N * N);
  s = c.pool.take<State>(1);
  s->fibers = fibers, s->skin = skin;
  for (int y = 0; y < N; y++) {
    for (int x = 0; x < N; x++) {
      // Fibers along v (the radius), waving, thicker towards the outside
      const float v = (float)y / N;
      const float w = x + 2.5f * sinT(v * 1.0f + x * (3.0f / N)) + 1.2f * sinT(v * 2.0f + x * (7.0f / N));
      const float a = 0.5f + 0.5f * sinT(w * (16.0f / N)), b = 0.5f + 0.5f * sinT(w * (37.0f / N) + v),
                  d = g2::hash01(x, y >> 3, 5);
      float h = 0.25f + 0.40f * a * a + 0.25f * b + 0.10f * d;
      // The ruff around the pupil
      h += 0.25f * falloff(std::fabs(v - 0.30f - 0.05f * a) * 22);
      s->fibers[y * N + x] = (uint16_t)(clamp01(h) * 255);
    }
  }
  packRelief(s->fibers, 2);
  makeSkinDetail(s->skin);
  s->white.set(WHITE, 5);
  s->ring.set(RING, 5);
  material(s->ringMat, s->ringShader, s->ringRelief, s->fibers, &s->ring, 200);
  s->lid.set(LID, 5);
  material(s->irisMat, s->irisShader, s->irisRelief, s->fibers, &s->iris, 200);
  material(s->whiteMat, s->whiteShader, s->whiteRelief, s->skin, &s->white, 40);
  material(s->lidMat, s->lidShader, s->lidRelief, s->skin, &s->lid, 130);
  s->plain = g3::Material{{1, 1, 1, 1}, {0, 0, 0, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
                          g3::MaterialFlags::VERTEX_COLOR | g3::MaterialFlags::DOUBLE_SIDED};
  s->shine = s->plain, s->shine.blendMode = g3::BlendMode::ADD;
  c.start3d();
}

void eyeUpdate(Ctx &c, float t) {
  // Shut, open, looking about, on you; the pupil narrows; shut
  float open = smooth(0.8f, 2.6f, t) * 1.0f;
  if (t > 5.2f && t < 5.5f) open *= 0.15f + 0.85f * std::fabs(t - 5.35f) / 0.15f;
  const float look = smooth(6.4f, 6.8f, t);
  const float jump = (float)((int)(t * 1.4f));  // the eye moves in leaps
  float gx = (g2::hash01((uint32_t)jump) - 0.5f) * 0.55f * (1 - look), gy = (g2::hash01((uint32_t)jump + 50) - 0.5f) * 0.22f * (1 - look);
  gx += 0.008f * sinT(t * 1.7f), gy += 0.006f * sinT(t * 2.3f);
  const float pupil = (0.24f - 0.13f * smooth(7.2f, 7.9f, t) + 0.016f * sinT(t * 0.5f) + 0.02f * beat(t, 1.0f, 3)) * (1 + 1.5f * smooth(9.2f, 12.0f, t));
  const float iris = 0.60f;
  s->iris.set(IRIS, 5, 1);
  c.begin3d();
  c.perspective(45, 0.1f, 20);
  const float near = 2.55f - 0.65f * smooth(6.6f, 10.5f, t) - 1.62f * smooth(10.2f, 12.6f, t) * smooth(10.2f, 12.6f, t);
  c.g3d.setClearColor({0, 0, 0, 1});
  const float to = smooth(9.5f, 11.5f, t);
  c.g3d.lookAt({gx * to, gy * to, near}, {gx * to, gy * to, 0}, {0.03f * sinT(t * 0.05f + 0.1f), 1, 0});
  const int segs = c.quality > 1 ? 32 : 20;
  auto wrap = [&](int i) { return (float)(i % segs) / segs; };
  // The white, the iris, the pupil, all nearly flat, drawn in that order
  c.g3d.beginLayer(g3::LayerFlags::NO_DEPTH);
  c.g3d.setMaterial(s->whiteMat);
  putGrid(c.g3d, segs, 2, false, [&](int i, int j, g3::Vertex &v) {
    static const float R[] = {0.97f, 1.35f, 1.9f}, L[] = {1.25f, 1.25f, 0.55f};
    const float a = wrap(i), r = iris * R[j] + (j == 2 ? 0.22f : 0);
    v.position = {gx * (j == 2 ? 0.5f : 1) + r * cosT(a), gy + r * sinT(a), 0};
    v.uv = {(float)i / segs * 256, j * 40.0f};
    const float top = 0.5f + 0.5f * sinT(a);
    v.color = lightColor(0.3f * cosT(a), 0.2f, L[j] * (1.0f - 0.45f * top));
  });
  c.g3d.setMaterial(s->irisMat);
  putGrid(c.g3d, segs, 3, false, [&](int i, int j, g3::Vertex &v) {
    const float a = wrap(i), k = j / 3.0f, r = mix(pupil * 0.96f, iris, k);
    v.position = {gx + r * cosT(a), gy + r * sinT(a), 0};
    v.uv = {(float)i / segs * 256, 24 + k * 100};
    // Brighter opposite the lamp, as light through the cornea falls
    const float caustic = 0.62f + 0.38f * cosT(a - 0.83f);
    static const float L[] = {0.55f, 1.0f, 0.85f, 0.12f};
    v.color = lightColor(0.8f * sinT(a - 0.1f), 0.2f, L[j] * caustic * 1.1f);
  });
  // (the inner part once more in red, over it: its rim is ragged by the fibers' light)
  c.g3d.setMaterial(s->ringMat);
  putGrid(c.g3d, segs * 2, 1, false, [&](int i, int j, g3::Vertex &v) {
    const float a = (float)(i % (segs * 2)) / (segs * 2);
    const float r = j ? mix(pupil, iris, 0.20f + 0.16f * g2::hash01((uint32_t)(i % (segs * 2)) + 7)) : pupil * 0.96f;
    v.position = {gx + r * cosT(a), gy + r * sinT(a), 0};
    v.uv = {(float)i / (segs * 2) * 256, 24 + (j ? 36.0f : 0)};
    v.color = lightColor(0.8f * sinT(a - 0.1f), 0.2f, (j ? 0.45f : 0.95f) * (0.65f + 0.35f * cosT(a - 0.83f)));
  });
  c.g3d.setMaterial(s->plain);
  putGrid(c.g3d, segs, 1, false, [&](int i, int j, g3::Vertex &v) {
    const float a = wrap(i), r = j ? pupil : 0;
    v.position = {gx + r * cosT(a), gy + r * sinT(a), 0};
    v.color = g2::makeColor(2, 0, 0);
  });
  // What it mirrors: a window, and someone who stands before it
  // bent over the ball, brightest in the middle, its light on top of the iris
  const float mx = gx * 0.7f - 0.21f, my = gy * 0.7f + 0.23f;
  auto bend = [&](float x, float y) { return vec3f{mx + x * (1 - 1.6f * y * y) + 0.10f * y, my + y * (1 - 1.6f * x * x) - 0.12f * x, 0}; };
  c.g3d.setMaterial(s->shine);
  for (int p = 0; p < 4; p++) {
    const float x0 = (p & 1) ? 0.008f : -0.135f, y0 = (p & 2) ? 0.045f : -0.150f, w = 0.127f, h = (p & 2) ? 0.105f : 0.187f;
    putGrid(c.g3d, 3, 3, false, [&](int i, int j, g3::Vertex &v) {
      const float x = x0 + w * i / 3, y = y0 + h * j / 3;
      v.position = bend(x, y);
      const float l = 0.60f * (1 - smooth(11.6f, 12.3f, t)) * falloff((x * x + y * y) * 16);
      v.color = g2::makeColorF(l * 0.80f, l * 0.94f, l);
    });
  }
  c.g3d.setMaterial(s->plain);
  const g2::Color dark = g2::makeColor(4, 2, 3);
  putGrid(c.g3d, 10, 1, false, [&](int i, int j, g3::Vertex &v) {
    v.position = bend(0.012f + j * 0.021f * cosT(i * 0.1f), 0.032f + j * 0.027f * sinT(i * 0.1f));
    v.color = dark;
  });
  putGrid(c.g3d, 1, 5, false, [&](int i, int j, g3::Vertex &v) {
    static const float Y[] = {0.016f, -0.002f, -0.012f, -0.026f, -0.080f, -0.152f}, W[] = {0.010f, 0.012f, 0.036f, 0.049f, 0.054f, 0.050f};
    v.position = bend(0.012f + (i ? W[j] : -W[j]), Y[j]);
    v.color = dark;
  });

  // The lids: from the edge of the opening outwards
  c.g3d.beginLayer(g3::LayerFlags::NO_DEPTH);
  c.g3d.setMaterial(s->lidMat);
  const float squint = 1 - 0.18f * smooth(7.4f, 8.2f, t);
  putGrid(c.g3d, segs, 5, true, [&](int i, int j, g3::Vertex &v) {
    static const float OUT[] = {0, 0.05f, 0.22f, 0.60f, 1.2f, 2.0f};
    const float a = wrap(i), ca = cosT(a), sa = sinT(a);
    const float almond = sa * std::fabs(sa) * 0.35f + sa * 0.65f;
    const float ex = 1.12f * ca, ey = almond * (sa > 0 ? 0.70f * squint : 0.52f) * open + 0.05f * ca * ca - 0.05f * (1 - open);
    v.position = {ex + ca * OUT[j] * 1.25f, ey + sa * OUT[j] + (j == 1 ? (sa > 0 ? 0.02f : -0.02f) : 0), 0};
    v.uv = {v.position.x * 70 + 500, v.position.y * 70 + 500};
    // A wet rim, a fold above it, darkness further out
    static const float L[] = {1.25f, 0.60f, 1.35f, 0.95f, 0.45f, 0.05f};
    const float px = v.position.x, py = v.position.y;
    v.color = lightColor(-0.7f * L[j], -0.7f * L[j], L[j] * (0.75f + 0.25f * sa) * falloff((px * px + py * py) * 0.12f));
  });
  c.end3d();

  c.post.fade = 1 - smooth(0, 1.2f, t);
  if (t > 3 && t < 6.2f) c.log(t - 3, "07 ...", BONE);
  if (t > 7.6f && t < 11.5f) c.log(t - 7.6f, "07 VESSEL FOUND", RED);
  if (t > 7.2f && t < 7.5f) c.post.split = (int)(4 * c.unit);
  c.post.fade = maxf(c.post.fade, smooth(12.4f, 12.9f, t));
}

// ---------------------------------------------------------------------------

void endEnter(Ctx &c) { c.points.init(c.pool, 3000, c.w, c.h); }

void endUpdate(Ctx &c, float t) {
  // The line of the beginning, flat
  Points &p = c.points;
  p.begin();
  const float half = smooth(0, 0.5f, t) * (1 - smooth(8.4f, 9.0f, t)) * c.w * 0.5f;
  const int y0 = (int)(c.h * 0.52f);
  for (int x = (int)(c.w * 0.5f - half); x < (int)(c.w * 0.5f + half); x++) {
    const uint32_t h = g2::hash32((uint32_t)(x + (int)(t * 20) * 977));
    // One more beat, after all is over
    const float d = (x / (float)c.w - (t - 7.2f) * 0.9f) * 26;
    const int y = y0 + ((h & 31) == 0 ? 1 : 0) - (d > -3 && d < 3 ? (int)(38 * c.unit * sinT(d * 0.33f) * falloff(d * d * 0.7f)) : 0);
    static int before = 0;
    if (x == (int)(c.w * 0.5f - half)) before = y;
    for (int q = y < before ? y : before; q <= (y < before ? before : y); q++) p.put(x, q, 110);
    before = y;
  }
  p.end();
  p.setColor(0.86f, 0.92f, 0.95f);
  if (t > 1 && t < 6.8f) {
    c.text("VESSEL", 0.5f, 0.28f, 2, BONE, g2::TextAlign::CENTER, (int)((t - 1) * 10));
    if (t > 2) c.text("REAL TIME ON SHAPOGFX", 0.5f, 0.58f, 0, DIM, g2::TextAlign::CENTER, (int)((t - 2) * 24));
    if (t > 3) c.text("RESPECT TO THE DEMOSCENE OF 2010", 0.5f, 0.66f, 0, DIM, g2::TextAlign::CENTER, (int)((t - 3) * 24));
  }
}

}  // namespace vessel
