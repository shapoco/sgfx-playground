// MERCURY: liquid metal in a dark room with red light. Metaballs of
// positive and negative strength: the drops flow into a head, and the
// negative ones dent it where the eyes and the mouth are to be.

#include "scenes.hpp"

namespace vessel {
namespace {

constexpr int ENV_W = 128, ENV_H = 64, DROPS = 7;
struct State {
  uint16_t env[ENV_W * ENV_H];
  g2::Texture texture;
  g3::Material chrome, bar;
};
State *s;

}  // namespace

void mercuryEnter(Ctx &c) {
  s = c.pool.take<State>(1);
  for (int j = 0; j < ENV_H; j++) {
    for (int i = 0; i < ENV_W; i++) {
      const vec3f d = g3::envMapDir((i + 0.5f) / ENV_W, (j + 0.5f) / ENV_H);
      // A soft room: dark, one broad cold light above and to the left of the
      // viewer, a narrow one behind the thing, a red glow along the horizon
      const vec3f key = {-0.50f, 0.62f, 0.60f}, back = {0.72f, 0.35f, -0.60f};
      const float k = smooth(0.62f, 1.0f, g3::dot(d, key)), e = smooth(0.80f, 0.98f, g3::dot(d, back));
      const float sky = 0.03f + 0.13f * smooth(0.0f, 1, d.y);
      float r = sky + k * 1.05f + e * 0.55f, g = sky * 1.2f + k * 1.08f + e * 0.62f, b = sky * 1.45f + k * 1.10f + e * 0.70f;
      const float horizon = falloff((d.y + 0.05f) * (d.y + 0.05f) * 26) * (0.35f + 0.65f * smooth(0.6f, -0.6f, d.z));
      r += horizon * 0.62f, g += horizon * 0.05f, b += horizon * 0.03f;
      const float floor = smooth(-0.10f, -0.9f, d.y);
      r += 0.09f * floor, g += 0.03f * floor, b += 0.04f * floor;
      s->env[j * ENV_W + i] = g2::bswap16(rgb565(r, g, b));
    }
  }
  s->texture = g2::makeTexture(g2::PixelFormat::RGB565_SWAPPED, ENV_W, ENV_H, s->env);
  s->chrome = g3::Material{{1, 1, 1, 1}, {0, 0, 0, 1}, &s->texture, g3::BlendMode::NONE, 0, 0, 0,
                           g3::MaterialFlags::TEXTURE | g3::MaterialFlags::ENV_MAP};
  s->bar = g3::Material{{1, 1, 1, 1}, {0, 0, 0, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
                        g3::MaterialFlags::VERTEX_COLOR | g3::MaterialFlags::DOUBLE_SIDED};
  c.start3d();
}

void mercuryUpdate(Ctx &c, float t) {
  t = hurry(t, 1, 8, 2), t = hurry(t, 12.5f, 15.5f, 1);
  const float head = smooth(8, 12, t) * (1 - smooth(16.4f, 17.6f, t)), fall = smooth(17, 20, t);
  const float az = 0.08f * sinT(t * 0.045f) + 0.02f * sinT(t * 0.21f);
  const float dist = 4.3f - 1.1f * smooth(9, 16, t);
  const vec3f eye = {dist * sinT(az), 0.25f - 0.5f * smooth(0, 14, t) * 0.6f, dist * cosT(az)};
  g3::Metaball balls[DROPS + 6];
  int n = 0;
  // The drops, and where in the head each of them ends up
  static const float HEAD[DROPS][4] = {{0, 0.42f, 0, 0.74f},     {0, -0.02f, 0.10f, 0.62f}, {0, -0.50f, 0.16f, 0.40f},
                                       {-0.30f, 0.12f, 0.18f, 0.36f}, {0.30f, 0.12f, 0.18f, 0.36f}, {0, 0.02f, 0.62f, 0.20f},
                                       {0, -0.72f, 0.24f, 0.26f}};
  for (int i = 0; i < DROPS; i++) {
    const float p = i * 0.37f, r = 0.36f + 0.05f * (i & 3);
    const float orbit = 0.95f + 0.25f * sinT(t * 0.07f + p);
    const vec3f loose = {orbit * sinT(t * 0.083f + p), 0.62f * sinT(t * 0.119f + p * 2.1f), orbit * 0.7f * cosT(t * 0.083f + p * 1.3f)};
    vec3f at = g3::lerp(loose, {HEAD[i][0], HEAD[i][1], HEAD[i][2]}, head);
    at.y += -5.5f * fall * fall * (0.6f + 0.14f * i);
    const float pulse = 1 + 0.10f * beat(t + i * 0.07f, 1.0f, 3) * (1 - 0.7f * head);
    balls[n++] = {at, mix(r, HEAD[i][3], head) * pulse, 1};
  }
  const float dent = smooth(10, 12.5f, t) * (1 - smooth(16, 16.8f, t));
  if (dent > 0.02f) {
    const float gape = smooth(13.5f, 15.5f, t);
    balls[n++] = {{-0.29f, 0.16f, 0.84f}, 0.21f, -5.0f * dent};
    balls[n++] = {{0.29f, 0.16f, 0.84f}, 0.21f, -5.0f * dent};
    balls[n++] = {{0, 0.02f, 0.80f}, 0.15f, 1.2f * dent};
    balls[n++] = {{0, -0.46f - 0.08f * gape, 0.80f}, 0.20f + 0.10f * gape, -(1.2f + 2.4f * gape) * dent};
  }
  c.begin3d();
  c.perspective(46, 0.1f, 30);
  c.g3d.setClearColor({0.012f, 0.010f, 0.016f, 1});
  c.g3d.lookAt(eye, {0, 0, 0});
  // The tubes of light of the room, behind
  c.g3d.beginLayer(g3::LayerFlags::NO_DEPTH);
  c.g3d.setMaterial(s->bar);
  const int bars = 23;
  putGrid(c.g3d, 1, bars * 2 - 1, false, [&](int i, int j, g3::Vertex &v) {
    const int k = j / 2;
    // (on an arc about the middle, wider than any view of it)
    const float turn = 0.5f + (k - (bars - 1) * 0.5f) * 0.026f + ((k * 7) % 5 - 2) * 0.004f + ((j & 1) ? -0.0014f : 0.0014f);
    const float on = 0.06f + 0.55f * beat(t + ((k * 5) % bars) * 0.087f, 2.0f, 2.5f) * (0.4f + 0.6f * smooth(0, 3, t));
    v.position = {sinT(turn) * 5.5f, i ? 5.5f : -5.5f, cosT(turn) * 5.5f};
    const float l = (j & 1) == 0 || true ? on * (i ? 1.0f : 0.25f) : 0;
    v.color = g2::makeColorF(l, l * 0.07f, l * 0.05f);
  });
  c.g3d.beginLayer();
  c.g3d.setMaterial(s->chrome);
  g3::MetaballParams p;
  p.cellSize = c.quality > 1 ? 0.12f : 0.18f;
  p.reach = 1.9f;
  c.g3d.putMetaballs(balls, n, p);
  c.end3d();

  c.glow.setColor(1, 0.10f, 0.05f);
  c.glow.step(c.dt, 0.02f);
  if (dent > 0.5f) {
    const float g = 0.16f * beat(t, 1.0f, 3) * dent;
    for (int e = -1; e <= 1; e += 2) c.glow.spot(c.w * 0.5f + (e * 0.27f - az * 5) * c.focal / (dist - 0.7f), c.h * 0.5f - 0.28f * c.focal / (dist - 0.7f), 10 * c.unit, g);
  }
  c.post.fade = maxf(1 - smooth(0, 1, t), smooth(19.2f, 20, t));
  if (t > 3 && t < 8) c.log(t - 3, "03 MERCURY    IT FLOWS", BONE);
  if (t > 12 && t < 16) c.log(t - 12, "03 MERCURY    IT FORGETS", BONE);
  if (t > 16.4f && t < 18.6f) c.log(9, "03 MERCURY    REJECTED", RED), c.post.tear = t < 16.8f ? 0.6f : 0;
}

}  // namespace vessel
