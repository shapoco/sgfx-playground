// The chapel: planar tiles with their light baked in, the beams and the dust

#include "model/chapel_data.hpp"
#include "scene.hpp"

namespace vigil {

void View::set(const vec3f &from, const vec3f &at, float roll, float fovY, float aspect) {
  eye = from;
  forward = normalize(at - from);
  right = normalize(cross(forward, vec3f{0, 1, 0}));
  up = cross(right, forward);
  if (roll != 0) {
    const float c = std::cos(roll), s = std::sin(roll);
    const vec3f r = right * c + up * s;
    up = up * c - right * s, right = r;
  }
  tanY = std::tan(fovY * 0.5f), tanX = tanY * aspect;
  zNear = 0.08f;
}

bool View::sees(const vec3f &c, float r, float &depth) const {
  const vec3f d = c - eye;
  depth = dot(d, forward);
  if (depth < zNear - r) return false;
  // (distance to a side plane: (|x| - depth tan) cos; cos >= 0.7 is taken as 1 / (1 + tan))
  const float x = std::fabs(dot(d, right)), y = std::fabs(dot(d, up));
  return x - depth * tanX < r * (1 + tanX) && y - depth * tanY < r * (1 + tanY);
}

void putPolygon(g3::Graphics3D &g, const View &view, const Corner *c, int n, const g3::Material &m) {
  static const uint16_t FAN[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
  const float limit = view.zNear * 1.05f;
  g3::Vertex v[10];
  float d[9];
  bool inside = true;
  for (int i = 0; i < n; i++) inside &= (d[i] = view.depthOf(c[i].p)) > limit;
  int k = 0;
  const auto emit = [&](const vec3f &p, float u, float w, uint32_t color) {
    v[k].position = p, v[k].normal = {0, 1, 0}, v[k].uv = {u, w}, v[k].color = color;
    k++;
  };
  for (int i = 0; i < n; i++) {
    const Corner &a = c[i];
    if (inside || d[i] > limit) emit(a.p, a.u, a.v, a.color);
    if (inside) continue;
    const int j = i + 1 < n ? i + 1 : 0;
    if ((d[i] > limit) == (d[j] > limit)) continue;
    const Corner &b = c[j];
    const float t = (limit * 1.001f - d[i]) / (d[j] - d[i]);
    emit(lerp(a.p, b.p, t), a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t, t < 0.5f ? a.color : b.color);
  }
  if (k < 3) return;
  const g3::VertexBuffer vb = {(uint16_t)k, v};
  const g3::Primitive p = {g3::PrimitiveType::TRIANGLE_FAN, 0, (uint16_t)k, &vb, FAN, &m};
  g.putPrimitive(p);
}

namespace chapel {

namespace {

using namespace chapel_data;

// How far away the finer texture is used, by the texels per pixel
#ifndef VIGIL_FINE_DISTANCE
#define VIGIL_FINE_DISTANCE (VIGIL_QUALITY == 2 ? 6.0f : 2.8f)
#endif
constexpr float FINE_DISTANCE = VIGIL_FINE_DISTANCE;

const g3::Material BEAM = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::ADD, 0, 0, 0,
                           g3::MaterialFlags::VERTEX_COLOR | g3::MaterialFlags::DOUBLE_SIDED};

constexpr float WINDOWS[] = {-6.75f, -2.25f, 2.25f, 6.75f};
constexpr float WINDOW_Y = 3.45f, BEAM_W = 0.70f, BEAM_H = 1.35f;

uint32_t gray(float r, float g, float b) {
  const auto q = [](float x) { return (uint32_t)clampf(x * 255, 0, 255); };
  return 0xFF000000u | q(r) << 16 | q(g) << 8 | q(b);
}

}  // namespace

void put(g3::Graphics3D &g, const View &view) {
  for (int i = 0; i < TILES; i++) {
    const Tile &t = tiles[i];
    const vec3f d = view.eye - t.center;
    if (dot(d, t.normal) <= 0) continue;
    float depth;
    if (!view.sees(t.center, t.radius, depth)) continue;
    const float distance = length(d);
    // Small things and what is steep to the view have more texels than pixels
    const float slant = dot(d, t.normal) / distance;
    const g3::Material &m = materials[t.texture][distance * (1.35f - slant * 0.6f) < FINE_DISTANCE ? 0 : 1];
    Corner c[8];
    // Texture coordinates are linear inside a span: split what reaches towards
    // the viewer along the rows. (Floors need no split: a row has one depth)
    int split = 1;
    if (t.count == 4 && t.kind != FLOOR && slant < 0.8f) {
      const float near = distance - t.radius;
      split = near < 0.6f * t.radius ? 4 : (near < 2.2f * t.radius ? 2 : 1);
      if (t.kind == PROP && split > 2) split = 2;
      if (t.radius < 0.5f) split = 1;
      if (VIGIL_QUALITY == 0) split = near < 0.6f * t.radius && t.radius >= 0.5f && t.kind != PROP ? 2 : 1;
    }
    for (int s = 0; s < split; s++) {
      if (split == 1) {
        for (int k = 0; k < t.count; k++) c[k] = {t.pos[k], t.uv[k].x, t.uv[k].y, 0xFFFFFFFFu};
        putPolygon(g, view, c, t.count, m);
        break;
      }
      // (corners: 0 top left, 1 bottom left, 2 bottom right, 3 top right)
      const float a = (float)s / split, b = (float)(s + 1) / split;
      c[0] = {lerp(t.pos[0], t.pos[3], a), a, 0, 0xFFFFFFFFu};
      c[1] = {lerp(t.pos[1], t.pos[2], a), a, 1, 0xFFFFFFFFu};
      c[2] = {lerp(t.pos[1], t.pos[2], b), b, 1, 0xFFFFFFFFu};
      c[3] = {lerp(t.pos[0], t.pos[3], b), b, 0, 0xFFFFFFFFu};
      putPolygon(g, view, c, 4, m);
    }
  }
}

float sunAt(const vec3f &p) {
  const float t = (HALF_X - p.x) / -SUN.x;  // back along the ray to the wall
  const float y = p.y - SUN.y * t, z = p.z - SUN.z * t;
  float best = 0;
  for (float w : WINDOWS) {
    const float k = smooth(1.25f, 0.75f, std::fabs(z - w)) * smooth(1.9f, 1.2f, std::fabs(y - WINDOW_Y));
    if (k > best) best = k;
  }
  return best;
}

void putLight(g3::Graphics3D &g, const View &view, float time) {
  static const float TINT[4][3] = {{.62f, .78f, 1.0f}, {1.0f, .80f, .60f}, {.95f, .80f, .98f}, {.78f, 1.0f, .80f}};
  for (int w = 0; w < 4; w++) {
    // A ribbon along the beam, turned about its axis to the viewer
    const vec3f from = {HALF_X - 0.05f, WINDOW_Y, WINDOWS[w]};
    const float len = (WINDOW_Y + 1.2f) / -SUN.y;
    const vec3f to = from + SUN * len, middle = lerp(from, to, 0.5f);
    float depth;
    if (!view.sees(middle, len * 0.5f + 0.4f, depth)) continue;
    const vec3f e = view.eye - from;
    const vec3f off = e - SUN * dot(e, SUN);
    const float axis = length(off);
    // (fades away when the viewer comes into it)
    const float power = 0.42f * smooth(VIGIL_QUALITY == 2 ? 0.6f : 1.5f, VIGIL_QUALITY == 2 ? 2.2f : 3.2f, axis) * (0.9f + 0.1f * std::sin(time * 0.35f + w * 1.7f));
    if (power < (VIGIL_QUALITY == 2 ? 0.02f : (VIGIL_QUALITY == 1 ? 0.08f : 0.16f))) continue;
    const vec3f side = cross(SUN, off) * (1 / axis);
    // Its half width there: the window's ellipse seen from that side
    const float half = std::sqrt(side.z * side.z * BEAM_W * BEAM_W + (1 - side.z * side.z) * BEAM_H * BEAM_H * 0.67f) * 1.05f;
    static const float X[] = {-1, -0.45f, 0.1f, 0.55f, 1}, A[] = {0, 0.85f, 1, 0.75f, 0};
    constexpr int STEP = VIGIL_QUALITY ? 1 : 2;  // (the edges and the middle are enough for the CYD)
    for (int i = 0; i < 4; i += STEP) {
      uint32_t near[2], far[2];
      for (int k = 0; k < 2; k++) {
        const float a = A[i + k * STEP] * power, *t = TINT[(w + i + k) & 3];
        near[k] = gray(a * t[0] * 1.15f, a * t[1] * 1.10f, a * t[2]);
        far[k] = gray(a * t[0] * .62f, a * t[1] * .55f, a * t[2] * .45f);
      }
      const vec3f p = side * (half * X[i]), q = side * (half * X[i + STEP]);
      const Corner c[4] = {{from + p, 0, 0, near[0]}, {to + p, 0, 0, far[0]}, {to + q, 0, 0, far[1]}, {from + q, 0, 0, near[1]}};
      putPolygon(g, view, c, 4, BEAM);
    }
  }
  // Dust: motes that drift through the beams
  constexpr int MOTES = VIGIL_QUALITY == 2 ? 80 : (VIGIL_QUALITY == 1 ? 44 : 24);
  static g3::Vertex v[MOTES];
  static const g3::VertexBuffer vb = {MOTES, v};
  static uint16_t index[MOTES];
  int n = 0;
  for (int i = 0; i < MOTES; i++) {
    const float a = i * 2.399f, h = std::fmod(i * 0.6180f + time * (0.006f + 0.004f * (i % 3)), 1.0f);
    const float r = std::sqrt(std::fmod(i * 0.7548f, 1.0f)) * 0.85f;
    vec3f p = vec3f{HALF_X, WINDOW_Y, WINDOWS[i & 3]} + SUN * (0.4f + 5.2f * h);
    const float turn = a + 0.5f * std::sin(time * 0.13f + i);
    p.y += std::sin(turn) * r * BEAM_H + 0.12f * std::sin(time * 0.31f + i * 1.3f);
    p.z += std::cos(turn) * r * BEAM_W + 0.10f * std::sin(time * 0.23f + i * 2.1f);
    if (p.y < 0.03f) continue;
    const float d = view.depthOf(p);
    if (d < 0.4f || d > 11) continue;
    const float glint = (0.45f + 0.4f * std::sin(time * (0.9f + 0.1f * (i % 7)) + i * 3.7f)) * smooth(11, 4, d);
    if (glint < 0.06f) continue;
    v[n].position = p, v[n].color = gray(glint, glint * .92f, glint * .74f);
    index[n] = (uint16_t)n, n++;
  }
  if (!n) return;
  g.setPointSize(VIGIL_QUALITY == 2 ? 2 : 1);
  const g3::Primitive p = {g3::PrimitiveType::POINTS, 0, (uint16_t)n, &vb, index, &BEAM};
  g.putPrimitive(p);
}

}  // namespace chapel
}  // namespace vigil
