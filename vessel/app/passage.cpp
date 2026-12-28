// PASSAGE: through the machine it was heard in. A pipe of few polygons
// with the relief shader: the vertex colors are the light, the picture is in
// the height map.

#include "scenes.hpp"

namespace vessel {

bool Passage::init(Ctx &c) {
  map = c.pool.take<uint16_t>(RELIEF_N * RELIEF_N);
  palette = c.pool.take<Palette>(1);
  if (!map || !palette) return false;
  makeMachineMap(map);
  relief = {map, palette, 170};
  shader = g3::Shader{nullptr, reliefSpan, &relief, g3::ShaderFlags::UV};
  material = g3::Material{{1, 1, 1, 1}, {0, 0, 0, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
                          g3::MaterialFlags::VERTEX_COLOR | g3::MaterialFlags::DOUBLE_SIDED, &shader};
  return true;
}

namespace {
constexpr float STEP = 0.5f;  // from ring to ring
inline vec3f center(float s) {
  return {1.5f * sinT(s * 0.031f) + 0.5f * sinT(s * 0.083f), 1.1f * sinT(s * 0.043f + 0.2f), -s};
}
}  // namespace

void putPassage(Ctx &c, Passage &p, const Flight &f) {
  const int segs = c.quality > 1 ? 26 : 16, rings = c.quality > 1 ? 30 : 20;
  c.perspective(70, 0.03f, 40);
  const vec3f here = center(f.at), eye = here + vec3f{0.12f * sinT(f.time * 0.11f), 0.10f * sinT(f.time * 0.17f), 0};
  const vec3f ahead = center(f.at + 1.8f) + vec3f{f.shake * sinT(f.time * 7.3f), f.shake * sinT(f.time * 9.1f), 0};
  c.g3d.setClearColor({f.white, f.white, f.white, 1});
  c.g3d.lookAt(eye, ahead, {sinT(f.roll), cosT(f.roll), 0});
  c.g3d.setMaterial(p.material);
  const int first = (int)(f.at / STEP);
  const vec3f lamp = eye + vec3f{0.35f, 0.30f, -0.9f}, runner = center(f.at + f.pulse);
  vec3f mid = {}, along = {};
  float narrow = 1;
  const vec3f forward = g3::normalize(ahead - eye);
  int ring = -1;
  putGrid(c.g3d, segs, rings, false, [&](int i, int j, g3::Vertex &v) {
    // The first two rings lie closer: polygons that reach behind the camera
    // are not drawn
    const int k = first + j;
    const float s = j == 0 ? f.at + 0.06f : k * STEP + (j == 1 ? maxf(0.0f, 0.2f - (k * STEP - f.at)) : 0);
    if (j != ring) {
      ring = j;
      mid = center(s);
      along = g3::normalize(center(s + 0.25f) - center(s - 0.25f));
      // Ribs of three kinds, and the way itself wide and narrow
      const uint32_t kind = g2::hash32((uint32_t)(k >> 2) + 5) & 3;
      narrow = (k & 3) == 0 ? (kind == 0 ? 0.55f : (kind == 1 ? 0.88f : 0.76f)) : 1.0f;
      narrow *= 1 + f.hall * (0.5f + 0.5f * sinT(s * 0.045f + 0.45f));
      narrow += f.squeeze * (0.24f * sinT(s * 0.16f - f.time * 0.7f) - 0.10f);
      if (narrow < 0.45f) narrow = 0.45f;
    }
    const float turns = (float)(i % segs) / segs;
    const float ca = cosT(turns), sa = sinT(turns);
    float r = narrow;
    // Lumps, the same for a ring and side on every visit
    r += (g2::hash01((uint32_t)(k * 64 + i % segs)) - 0.5f) * (0.10f + 0.10f * f.squeeze);
    const vec3f n = {-ca, -sa, 0}, tu = {-sa, ca, 0};
    v.position = mid + vec3f{ca * r, sa * r, 0};
    if (j < 5) {
      // (nothing reaches behind the camera, however the pipe bends)
      const float depth = g3::dot(v.position - eye, forward), least = 0.05f + 0.02f * j;
      if (depth < least) v.position = v.position + forward * (least - depth);
    }
    v.normal = n;
    v.uv = {(float)i / segs * (RELIEF_N * 3), (s / STEP - (float)(first & ~3)) * (RELIEF_N / 4)};
    // Both lights, as seen from the wall
    vec3f d = lamp - v.position;
    float q = f.head / (0.10f + g3::dot(d, d) * 0.55f);
    float lu = g3::dot(d, tu) * q, lv = g3::dot(d, along) * q, ln = g3::dot(d, n) * q;
    if (f.pulseLight > 0) {
      d = runner - v.position;
      q = f.pulseLight / (0.25f + g3::dot(d, d) * 0.6f);
      lu += g3::dot(d, tu) * q, lv += g3::dot(d, along) * q, ln += g3::dot(d, n) * q;
    }
    const float fog = falloff((float)j * 0.055f) * smooth((float)rings, rings * 0.6f, (float)j);
    v.color = lightColor(lu * fog, lv * fog, ln * fog);
  });
}

namespace {
Passage *pipe;
constexpr Stop STEEL[] = {{0, 0.00f, 0.00f, 0.01f}, {0.22f, 0.02f, 0.06f, 0.08f}, {0.50f, 0.12f, 0.25f, 0.27f},
                          {0.78f, 0.50f, 0.62f, 0.58f}, {1, 1.0f, 1.0f, 0.92f}};
}  // namespace

void passageEnter(Ctx &c) {
  pipe = c.pool.take<Passage>(1);
  pipe->init(c);
  c.start3d();
}

void passageUpdate(Ctx &c, float t) {
  t = hurry(t, 8.5f, 14.5f, 2);
  // It speeds up on the beats, then falls
  const float fall = smooth(13, 18, t);
  Flight f = {};
  f.time = t;
  f.at = 3 + t * 1.7f + fall * fall * 6;
  f.roll = 0.05f * sinT(t * 0.05f) + 0.45f * smooth(7, 13, t) + fall * 0.6f;
  f.shake = 0.03f * beat(t, 1.0f) + 0.07f * fall;
  f.head = 0.62f * smooth(0, 1.2f, t) * (0.90f + 0.10f * sinT(t * 3.1f) * sinT(t * 7.7f));
  f.pulse = fract(t / 2) * 11 - 0.5f;
  f.pulseLight = 0.9f * smooth(3, 5, t);
  f.squeeze = 0.35f * smooth(10, 18, t);
  f.hall = 1.5f * smooth(5, 9, t) * (1 - smooth(12.5f, 16, t));
  f.white = 0.9f * smooth(16.6f, 18, t) * smooth(16.6f, 18, t);
  pipe->palette->set(STEEL, 5, 1, f.white);
  c.begin3d();
  putPassage(c, *pipe, f);
  c.end3d();

  if (t > 3 && t < 8.5f) {
    const bool cut = fract(t * 1.5f) < 0.1f;
    if (!cut) c.text("VESSEL", 0.5f, 0.38f, 3, BONE, g2::TextAlign::CENTER, (int)((t - 3) * 9));
    c.post.tear = maxf(0.5f * (1 - smooth(3, 3.6f, t)), smooth(7.9f, 8.5f, t));
    c.post.split = t < 3.5f || t > 8 ? (int)(3 * c.unit) : (int)(2 * c.unit * beat(t, 1.0f));
  }
  if (t > 10 && t < 15.5f) c.log(t - 10, "SEARCHING FOR A VESSEL", BONE);
  c.post.scan = false;
}

}  // namespace vessel
