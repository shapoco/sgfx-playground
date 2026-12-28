// NERVE: a field of cables that grow from the floor, signals running up
// in them. Then all of them turn round and open their eyes.

#include "scenes.hpp"

namespace vessel {
namespace {

struct Stalk {
  float x, z, height, phase;
};
constexpr int MAX = 26;
constexpr float HAZE_R = 0.11f, HAZE_G = 0.17f, HAZE_B = 0.18f;
struct State {
  Stalk stalks[MAX];
  int n;
};
State *s;
constexpr g3::Material PLAIN = {{1, 1, 1, 1}, {0, 0, 0, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0,
                                g3::MaterialFlags::VERTEX_COLOR};

}  // namespace

void nerveEnter(Ctx &c) {
  s = c.pool.take<State>(1);
  g2::Rng rng(4711);
  s->n = c.quality > 1 ? 24 : 14;
  for (int i = 0; i < s->n; i++) {
    // Golden angle: even, but in no rows; the nearest ones in front
    const float r = 0.35f + 0.78f * std::sqrt((float)i * (c.quality > 1 ? 0.75f : 1.0f)), a = i * 0.381966f + 0.10f;
    s->stalks[i] = {r * sinT(a) * 1.05f, -r * cosT(a) * 0.95f - 0.5f, 0.8f + 1.9f * g2::hash01(rng.next()), g2::hash01(rng.next())};
  }
  c.start3d();
}

void nerveUpdate(Ctx &c, float t) {
  t = hurry(t, 1, 8, 2);
  const float aware = t - 9.0f;
  const float lean = smooth(14, 18.5f, t);
  const float glide = smooth(0, 9.5f, t);
  const vec3f eye = {1.6f * (1 - glide) - 0.12f * sinT(t * 0.05f), mix(0.5f, 1.25f, glide), mix(3.1f, 2.7f, glide) + 0.5f * lean};
  const vec3f target = {0.3f * (1 - glide), mix(1.0f, 1.15f, glide), -1.2f};
  c.begin3d();
  c.perspective(58, 0.1f, 30);
  c.g3d.disableClear();
  c.g3d.lookAt(eye, target, {0.05f * sinT(t * 0.04f), 1, 0});
  c.g3d.setMaterial(PLAIN);
  c.glow.setColor(1, 0.13f, 0.06f);
  c.glow.step(c.dt, 0.03f, 0.05f);
  const g3::mat4f view = g3::mat4f::lookAt(eye, target, {0.05f * sinT(t * 0.04f), 1, 0});
  for (int i = 0; i < s->n; i++) {
    const Stalk &k = s->stalks[i];
    const float grown = smooth(k.phase * 2.5f, k.phase * 2.5f + 4, t + 1.5f);
    if (grown <= 0) continue;
    // Fewer polygons further off, none for what is out of the picture
    const float er = 0.20f * (k.phase > 0.8f ? 1.75f : 0.55f + 0.8f * k.phase) * grown;
    const bool close = er * minf(1.35f, 1 + lean) > 0.085f * (eye.z - k.z);
    const bool fine = c.quality > 1;
    const int sides = close ? (fine ? 8 : 5) : (fine ? 5 : 4), segs = close ? (fine ? 10 : 6) : (fine ? 6 : 4);
    const float turn = smooth(k.phase * 0.25f, k.phase * 0.25f + 0.5f, aware);  // towards the viewer
    const float dist = eye.z - k.z;
    const float fog = falloff(maxf(0.0f, dist - 1.4f) * 0.50f);
    // The spine: a curve from the ground to the tip
    const vec3f root = {k.x, -0.9f, k.z};
    const float sx = 0.34f * sinT(t * 0.11f + k.phase) + 0.10f * sinT(t * 0.37f + k.phase * 3),
                sz = 0.30f * cosT(t * 0.09f + k.phase * 2);
    vec3f tip = root + vec3f{sx, k.height * grown + 0.25f, sz};
    vec3f to = g3::normalize(eye - tip);
    // (up to the viewer's face, no further)
    const vec3f gap = eye - tip;
    const float room = maxf(0.0f, std::sqrt(g3::dot(gap, gap)) - 1.0f);
    tip = tip + to * minf(room, turn * 0.28f + lean * (0.55f + 0.9f * k.phase) * minf(1, dist * 0.33f));
    const vec3f a0 = view.transformPoint(root), a1 = view.transformPoint(tip);
    const float e0 = -a0.z * c.w * 0.5f / c.focal, e1 = -a1.z * c.w * 0.5f / c.focal, out = 0.3f + er * 1.3f;
    if ((a0.x > e0 + out && a1.x > e1 + out) || (a0.x < -e0 - out && a1.x < -e1 - out) || (a0.z > 0 && a1.z > 0)) continue;
    vec3f gaze = g3::normalize(g3::lerp({sx * 1.4f, 1, sz}, to, turn));
    // (a slow drift of the eyes, then fixed on the viewer)
    const vec3f mid = {root.x + sx * 0.1f, root.y + (tip.y - root.y) * 0.75f, root.z + sz * 0.1f};
    const vec3f before = tip - gaze * 0.35f;
    const float width = 0.095f * (k.phase > 0.8f ? 2.0f : 0.55f + 0.8f * k.phase);
    const float run = fract(t * 0.55f + k.phase * 3) * 1.5f;
    vec3f p = root, q = root, up = {}, side = {}, front = {};
    int ring = -1;
    float w = 0, glow = 0, h = 0;
    auto spine = [&](float a) {
      const float b = 1 - a;
      return root * (b * b * b) + mid * (3 * b * b * a) + before * (3 * b * a * a) + (tip - gaze * 0.1f) * (a * a * a);
    };
    putGrid(c.g3d, sides, segs, false, [&](int a, int j, g3::Vertex &v) {
      if (j != ring) {
        ring = j;
        h = (float)j / segs;
        p = spine(h), q = spine(h + 0.06f);
        up = g3::normalize(q - p);
        side = g3::normalize(g3::cross(up, to));
        front = g3::cross(side, up);
        w = width * (1.25f - 0.65f * h) * (1 + 0.16f * ((j & 1) ? 1 : -1));
        glow = falloff((h - run) * (h - run) * 90) * smooth(1.5f, 3, t);
        if (j == segs) w = width * 1.0f;
      }
      const float ca = cosT((float)a / sides), sa = sinT((float)a / sides);
      const vec3f n = side * ca + front * sa;
      v.position = p + n * w;
      // Light from the upper left, a rim from behind
      const float d = maxf(0, n.x * -0.5f + n.y * 0.4f + n.z * 0.6f), rim = maxf(0, n.x * 0.9f - n.z * 0.3f);
      const float l = (0.03f + 0.50f * d + 0.35f * rim * rim) * (0.30f + 0.70f * h);
      v.color = g2::makeColorF(mix(HAZE_R, l * 0.72f + glow * 0.9f, fog), mix(HAZE_G, l * 0.95f + glow * 0.12f, fog),
                               mix(HAZE_B, l * 1.0f + glow * 0.06f, fog));
    });
    if (glow >= 0 && run < 1.02f && t > 2) {
      const vec3f m = view.transformPoint(spine(minf(run, 1)));
      if (m.z < -0.3f) c.glow.spot(c.w * 0.5f - m.x / m.z * c.focal, c.h * 0.5f + m.y / m.z * c.focal, 0.16f * c.focal / -m.z, 0.16f * fog * smooth(2, 4, t));
    }
    // The eye: rings around the line of sight, each with its color
    float open = smooth(k.phase * 0.25f + 0.35f, k.phase * 0.25f + 0.50f, aware);
    const float blink = fract(t * 0.21f + k.phase * 5);
    if (blink < 0.035f) open *= 0.05f;
    const vec3f ex = g3::normalize(g3::cross({0, 1, 0.001f}, gaze)), ey = g3::cross(gaze, ex);
    static const struct {
      float angle, r, g, b;
    } RINGS[] = {{0.0f, 0, 0, 0},           {0.045f, 0.01f, 0, 0},       {0.055f, 0.85f, 0.16f, 0.06f},
                 {0.080f, 0.30f, 0.03f, 0.02f}, {0.090f, 0.92f, 0.86f, 0.78f}, {0.19f, 0.78f, 0.60f, 0.52f},
                 {0.30f, 0.30f, 0.10f, 0.09f}};
    const int around = close ? (fine ? 16 : 10) : (fine ? 9 : 7);
    // (far ones and shut ones: without the small rings)
    const int first = close && open > 0.02f ? 0 : (open > 0.02f ? 1 : 3), rings = turn < 0.9f ? 6 : 5;
    const vec3f core = tip + gaze * (er * 0.2f);
    putGrid(c.g3d, around, rings - first, false, [&](int a, int j, g3::Vertex &v) {
      const auto &r = RINGS[j + first];
      const float ca = cosT((float)a / around), sa = sinT((float)a / around), sn = j ? sinT(r.angle) : 0, cs = j ? cosT(r.angle) : 1;
      const vec3f n = gaze * cs + (ex * ca + ey * sa) * sn;
      v.position = core + n * er;
      const float d = 0.30f + 0.75f * maxf(0, n.x * -0.45f + n.y * 0.5f + n.z * 0.65f);
      // The lid: its color while the eye is shut, and above and below
      const float shut = maxf(1 - open, smooth(0.60f, 0.70f, std::fabs(sa * sn) + 0.02f));
      const float lr = 0.17f * d, lg = 0.20f * d, lb = 0.21f * d;
      v.color = g2::makeColorF(mix(HAZE_R, mix(r.r * d, lr, shut), fog), mix(HAZE_G, mix(r.g * d, lg, shut), fog),
                               mix(HAZE_B, mix(r.b * d, lb, shut), fog));
    });
    if (close && open > 0.5f) {
      c.g3d.setDepthBias(-0.004f);
      const vec3f hl = core + g3::normalize(gaze + ex * -0.22f + ey * 0.26f) * (er * 1.02f);
      putGrid(c.g3d, 7, 1, false, [&](int a, int j, g3::Vertex &v) {
        const float r = j * er * 0.10f;
        v.position = hl + ex * (cosT(a / 7.0f) * r) + ey * (sinT(a / 7.0f) * r);
        v.color = g2::makeColor(235, 240, 240);
      });
      c.g3d.setDepthBias(0);
    }
  }
  c.end3d();

  c.post.fade = maxf(1 - smooth(0, 0.7f, t), smooth(19.3f, 20, t));
  if (aware > 0.3f && aware < 2.0f) c.post.split = (int)(3 * c.unit * (1 - aware / 2));
  if (t > 3 && t < 8) c.log(t - 3, "04 NERVE    IT FEELS", BONE);
  if (t > 11.5f && t < 15.5f) c.log(t - 11.5f, "04 NERVE    IT HAS SEEN YOU", BONE);
  if (t > 17.8f) c.log(9, "04 NERVE    REJECTED", RED);
}

// The haze: lighter low down, black above
void nerveDraw(Ctx &c, const g2::Surface &strip, int y, int rows, int core) {
  for (int i = 0; i < rows; i++) {
    const float v = (float)(y + i) / c.h, l = 0.12f + 1.05f * smooth(0.0f, 0.75f, v) - 0.55f * smooth(0.72f, 1.1f, v);
    const uint16_t a = g2::bswap16(rgb565(HAZE_R * l, HAZE_G * l, HAZE_B * l)),
                   b = g2::bswap16(rgb565(HAZE_R * l + 0.016f, HAZE_G * l + 0.008f, HAZE_B * l + 0.016f));
    uint16_t *px = (uint16_t *)strip.linePtr(i);
    for (int x = 0; x < c.w; x++) px[x] = ((x ^ (y + i)) & 1) ? a : b;
  }
  if (c.rendering) c.g3d.render(core, 0, (int16_t)y, (int16_t)c.w, (int16_t)rows, strip);
}

}  // namespace vessel
