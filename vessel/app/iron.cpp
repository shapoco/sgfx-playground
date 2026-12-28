// IRON: a white void, a wall of black rods. They arrive, find their
// places, breathe in waves, and the face pushes through them as through a
// pin board. Of every box only the sides that can be seen are put.

#include "scenes.hpp"

namespace vessel {
namespace {

constexpr int MAX = 24;
struct State {
  float face[MAX * MAX];
  float shade[MAX * MAX];  // light on the face's slope
  g3::Vertex v[MAX * 12];
  uint16_t index[MAX * 18];
  int n;
};
State *s;
constexpr g3::Material PLAIN = {{1, 1, 1, 1}, {0, 0, 0, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
                                g3::MaterialFlags::VERTEX_COLOR};
inline int minInt(int a, int b) { return a < b ? a : b; }
constexpr float VOID_R = 0.90f, VOID_G = 0.91f, VOID_B = 0.90f;

}  // namespace

void ironPrepare(Ctx &c, int n) {
  s = c.pool.take<State>(1);
  s->n = n;
  for (int y = 0; y < n; y++) {
    for (int x = 0; x < n; x++) {
      const float u = ((x + 0.5f) / n * 2 - 1) * 0.80f, v = (1 - (y + 0.5f) / n * 2) * 0.98f, e = 0.05f;
      s->face[y * n + x] = faceHeight(Shape::FACE, u, v);
      const float dx = faceHeight(Shape::FACE, u + e, v) - faceHeight(Shape::FACE, u - e, v);
      const float dy = faceHeight(Shape::FACE, u, v + e) - faceHeight(Shape::FACE, u, v - e);
      s->shade[y * n + x] = clampf((dx * 0.7f - dy * 0.9f) * 2.6f, -0.35f, 0.85f);
    }
  }
  for (int i = 0; i < MAX * 3; i++) {
    static const uint8_t Q[6] = {0, 1, 2, 0, 2, 3};
    for (int k = 0; k < 6; k++) s->index[i * 6 + k] = (uint16_t)(i * 4 + Q[k]);
  }
}

void ironEnter(Ctx &c) {
  ironPrepare(c, c.quality > 1 ? 22 : 16);
  c.start3d();
}

void ironPut(Ctx &c, float t) {
  const int n = s->n;
  const float arrive = t * 0.36f, face = smooth(5.0f, 9.5f, t), burst = maxf(0.0f, t - 17.2f);
  const float wave = 1 - 0.75f * face;
  const float size = 3.6f / n, half0 = size * 0.5f;
  // The camera: from the side and close, around, to the front
  const float az = mix(0.17f, -0.10f, smooth(0, 9, t)) + 0.15f * smooth(10, 17, t), el = 0.05f * sinT(t * 0.04f + 0.1f);
  const float dist = mix(3.0f, 4.0f, smooth(0, 7, t)) - 0.95f * smooth(9, 17, t) - 0.10f * beat(t, 1.0f, 4);
  const vec3f eye = {dist * sinT(az), dist * sinT(el), dist * cosT(az)};
  c.begin3d();
  c.perspective(50, 0.1f, 30);
  c.g3d.setClearColor({VOID_R, VOID_G, VOID_B, 1});
  c.g3d.lookAt(eye, {0, 0, 0.1f}, {0.02f * sinT(t * 0.06f), 1, 0});
  c.g3d.setMaterial(PLAIN);
  if (arrive > 1.16f && burst <= 0) {
    // Darkness behind, where a gap between them opens
    c.g3d.beginLayer(g3::LayerFlags::NO_DEPTH);
    putGrid(c.g3d, 1, 1, false, [&](int i, int j, g3::Vertex &v) {
      const float r = 1.8f - size * 2;
      v.position = {i ? r : -r, j ? r : -r, -0.35f};
      v.color = g2::makeColorF(0.06f, 0.06f, 0.07f);
    });
    c.g3d.beginLayer();
  }
  const g3::VertexBuffer vb = {(uint16_t)(MAX * 12), s->v};
  // Outside the face some four stand as one block, at a depth of their own
  auto depthOf = [&](int x, int y) {
    float own = 0;
    const uint32_t group = g2::hash32((uint32_t)((y >> 1) * 64 + (x >> 1)) + 321);
    if ((group & 3) == 0 && s->face[(y | 1) * n + (x | 1)] < 0.25f) x &= ~1, y &= ~1, own = 0.55f * (float)((group >> 8) & 255) / 255 - 0.12f;
    else if (s->face[y * n + x] < 0.12f) own = 0.30f * g2::hash01(x, y, 9) - 0.10f;
    const float u = (x + 0.5f) / n - 0.5f, v = (y + 0.5f) / n - 0.5f;
    const float w = sinT(std::sqrt(u * u + v * v) * 1.6f - t * 0.5f) * 0.20f + 0.10f * sinT(u * 1.3f + t * 0.23f);
    return own + w * wave + s->face[y * n + x] * 1.7f * face + 0.10f * beat(t + (x * 7 + y * 13) % 5 * 0.1f, 2.0f, 6) * (1 - face);
  };
  const auto kindOf = [](int x, int y) { return g2::hash32((uint32_t)((y >> 1) * 64 + (x >> 1)) + 321); };
  const float lightTurn = t * 0.05f;
  for (int y = 0; y < n; y++) {
    int count = 0;
    auto quad = [&](const vec3f &a, const vec3f &b, const vec3f &d, const vec3f &e, float r, float g, float l) {
      const g2::Color col = g2::makeColorF(r, g, l);
      g3::Vertex *v = s->v + count * 4;
      v[0].position = a, v[1].position = b, v[2].position = d, v[3].position = e;
      for (int k = 0; k < 4; k++) v[k].color = col;
      count++;
    };
    float left = 0;
    for (int x = 0; x < n; x++) {
      const uint32_t h = g2::hash32((uint32_t)(y * 64 + x) + 77);
      const float r0 = (float)(h & 255) / 255, r1 = (float)((h >> 8) & 255) / 255, r2 = (float)((h >> 16) & 255) / 255;
      vec3f p = {(x + 0.5f) * size - 1.8f, 1.8f - (y + 0.5f) * size, 0};
      // Not there yet: on its way from far behind the viewer
      const float k = smooth(r0 * 0.7f, r0 * 0.7f + 0.45f, arrive);
      const float z = depthOf(x, y);
      const float before = left;
      left = z;
      if (k <= 0) continue;
      // The outline is broken: some at the border are missing, or never came
      const int rim = minInt(minInt(x, n - 1 - x), minInt(y, n - 1 - y));
      if (rim == 0 && (kindOf(x, y) >> 5 & 3) != 0) continue;
      if (rim == 1 && (h >> 9 & 7) == 0) continue;
      p.x += (1 - k) * (r1 - 0.5f) * 9, p.y += (1 - k) * (r2 - 0.5f) * 7, p.z = z + (1 - k) * 6.5f;
      float half = half0;
      if (burst > 0) {
        // (every other one shrinks away)
        if (h >> 5 & 1) half *= 1 - smooth(0.1f, 0.7f, burst);
        if (half < 0.002f) continue;
        const float b = maxf(0.0f, burst - r0 * 0.5f);
        p = p + vec3f{p.x * 1.1f + (r1 - 0.5f), p.y * 1.1f + (r2 - 0.5f), 1.2f + r0 * 2} * (b * b * 1.1f);
      }
      const float deep = 0.9f + 0.5f * (1 - k) + 0.5f * r2;
      const bool loose = k < 1 || burst > 0;
      // Colors: near black, the slope of the face in gray, all paler with the
      // distance; a red one here and there, and where the eyes are
      const float pale = clamp01(0.04f + 0.14f * (dist - p.z - 2.6f)) * 0.8f;
      float lit = 0.05f + 0.07f * r1 + face * (-0.02f + 0.42f * s->face[y * n + x] * s->face[y * n + x] + 1.35f * s->shade[y * n + x] * cosT(lightTurn - 0.3f)) + 0.12f * z * wave;
      const float ex = std::fabs((x + 0.5f) / n * 2 - 1) - 0.28f, ey = (y + 0.5f) / n * 2 - 1 + 0.13f;
      const bool red = (t > 10.5f && ex * ex + ey * ey < 0.0065f);
      // The light comes from one side
      lit *= 1.55f - 1.15f * (x + 0.5f) / n;
      auto tone = [&](float l, float &r, float &g, float &b) {
        l = clamp01(l);
        r = mix(red ? 0.35f + l * 1.6f : l, VOID_R, pale), g = mix(red ? l * 0.35f : l, VOID_G, pale),
        b = mix(red ? l * 0.25f : l * 1.08f, VOID_B, pale);
      };
      float r, g, b;
      const float x0 = p.x - half, x1 = p.x + half, y0 = p.y - half, y1 = p.y + half, z1 = p.z, z0 = p.z - deep;
      tone(lit, r, g, b);
      quad({x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}, r, g, b);
      if (eye.x > x1 && (loose || rim < 3 || x == n - 1 || depthOf(x + 1, y) < z - 0.02f)) {
        tone(lit * 0.45f, r, g, b);
        quad({x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}, r, g, b);
      } else if (eye.x < x0 && (loose || rim < 3 || x == 0 || before < z - 0.02f)) {
        tone(lit * 0.45f, r, g, b);
        quad({x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}, r, g, b);
      }
      if (eye.y > y1 && (loose || rim < 3 || y == 0 || depthOf(x, y - 1) < z - 0.02f)) {
        tone(lit * 1.5f + 0.10f, r, g, b);
        quad({x0, y1, z1}, {x1, y1, z1}, {x1, y1, z0}, {x0, y1, z0}, r, g, b);
      } else if (eye.y < y0 && (loose || rim < 3 || y == n - 1 || depthOf(x, y + 1) < z - 0.02f)) {
        tone(lit * 0.25f, r, g, b);
        quad({x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1}, r, g, b);
      }
    }
    if (count) {
      const g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(count * 6), &vb, s->index, nullptr};
      c.g3d.putPrimitive(prim);
    }
  }
  c.end3d();
}

void ironUpdate(Ctx &c, float t) {
  t = hurry(t, 2, 11, 3);
  ironPut(c, t);
  // (from the white the passage ended in)
  c.post.fadeTo = 1;
  c.post.fade = maxf(1 - smooth(0, 1.2f, t), 0);
  if (t > 19) c.post.fadeTo = 0, c.post.fade = smooth(19, 20, t);
  c.post.tear = t > 16.9f && t < 17.3f ? 0.6f : 0;
  if (t > 2.5f && t < 7) c.log(t - 2.5f, "02 IRON    IT HOLDS A SHAPE", INK);
  if (t > 11 && t < 15.5f) c.log(t - 11, "02 IRON    IT CANNOT BREATHE", INK);
  if (t > 16.9f && t < 19) c.log(9, "02 IRON    REJECTED", RED);
}

}  // namespace vessel
