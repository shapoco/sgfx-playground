#include "look.hpp"

#include <cstddef>
#include <cstring>

#include "app.hpp"
#include "assets.hpp"

namespace kagami {

const uint8_t DITHER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

namespace {

// Where most of the light comes from: through the glass, from above and a
// little from the left
const vec3f TO_LIGHT = unit({-0.36f, 0.60f, 0.72f});

// Roughly x^(1/2.2) and back: light is added up as it is, but multiplied with
// the colors as the screen takes them
constexpr int CURVE = 512;  // for 0..2
float curve[CURVE + 2];
inline float seen(float light) {
  const float x = lim(light, 0, 1.999f) * (CURVE / 2);
  const int i = (int)x;
  return curve[i] + (curve[i + 1] - curve[i]) * (x - (float)i);
}

// How much a ball takes of the light at p with the normal n; 0 beyond REACH radii
constexpr float REACH = 5.0f;
// (1 / the square root to 0.2 %: the ESP32-P4 takes 24 cycles for a division
// and as many for a root, and this is asked for some 30 000 times a frame)
inline float rootInverse(float x) {
  uint32_t i;
  std::memcpy(&i, &x, 4);
  i = 0x5F3759DFu - (i >> 1);
  float y;
  std::memcpy(&y, &i, 4);
  return y * (1.5f - 0.5f * x * y * y);
}
inline float hidden(const vec3f &d, float d2, float r2, float farInverse, const vec3f &n) {
  const float w = 1 - d2 * farInverse;  // farInverse: 1 / (r2 * REACH * REACH)
  if (w <= 0) return 0;
  const float side = dot(d, n);
  // (a ball halfway below the horizon still counts a little)
  if (side < 0 && side * side >= 0.0144f * d2) return 0;
  const float l = rootInverse(d2 + 0.02f), c = (side * l + 0.12f) * 0.893f;
  if (c <= 0) return 0;
  const float cover = std::min(r2 * l * l, 1.0f), from = std::max(dot(d, TO_LIGHT) * l, 0.0f);
  return c * cover * (0.50f + 1.15f * from) * w;
}
inline float left(float hiddenSum) { return 1 / (1 + hiddenSum * (1.25f + 1.3f * hiddenSum)); }

// The palettes with the light: how much of a color is seen, 0..255, by light
// times shade (256: as it is); in the shade a little warmer, where light goes
// through the stuff
struct Ramp {  // (times the steps of the channel on the screen: 31, 63, 31)
  uint16_t c[640][4];
} ramps[3];

struct Cloth {
  const uint32_t *texels, *palette;
  const Ramp *ramp;
  uint32_t width;
} cloths[KINDS];

// red: the light, green and blue: the way of the light along the surface,
// which makes the bumps; u and v in texels
void matte(const g3::SpanShaderContext &, g3::SpanArgs &a) {
  const Cloth &c = *(const Cloth *)a.user;
  uint16_t *out = (uint16_t *)a.row + a.x;
  const uint8_t *const dither = DITHER[a.screenY & 3];
  int32_t u = a.u, v = a.v, r = a.r, g = a.g - (128 << 16), b = a.b - (128 << 16);
  const uint32_t *const texels = c.texels, *const palette = c.palette;
  const Ramp &ramp = *c.ramp;
  const uint32_t width = c.width;
  int x = a.screenX;
  // The texel is taken a little beside, by another way for each pixel: from
  // a distance the steps between the texels blur
  static constexpr int32_t JU[4] = {-24576, 8192, 24576, -8192}, JV[4] = {-8192, 24576, -24576, 8192};
  const int row = a.screenY & 1;
  for (int n = a.n; n > 0; n--, x++) {
    const int k = ((x & 1) << 1 | row);
    const uint32_t at = (uint32_t)((v + JV[k]) >> 16) * width + (uint32_t)((u + JU[k]) >> 16), t = texels[at];
    const int32_t bump = (int32_t)(int8_t)(t >> 16) * (g >> 16) + ((int32_t)t >> 24) * (b >> 16);
    int32_t l = (r >> 8) + bump;  // 0..255 in 8.8
    l = l < 0 ? 0 : l;
    int m = (int)((uint32_t)l * (t & 255) >> 15);  // 200 * 170 are 256 or so
    if (m > 639) m = 639;
    const uint32_t p = palette[t >> 8 & 255];
    const uint16_t *const scale = ramp.c[m];
    const uint32_t d = (uint32_t)dither[x & 3] << 12;
    // (0..65025 to 0..31 and 0..63, rounded by the dither)
    const uint32_t q = ((p & 255) * scale[0] + d) >> 16 << 11 | ((p >> 8 & 255) * scale[1] + d) >> 16 << 5 | ((p >> 16 & 255) * scale[2] + d) >> 16;
    *out++ = (uint16_t)(q << 8 | q >> 8);
    u += a.du, v += a.dv, r += a.dr, g += a.dg, b += a.db;
  }
}

void pass(const g3::VertexShaderContext &, const g3::VertexIn &in, uint16_t, g3::VertexOut &out) {
  constexpr float K = 1.0f / 255;
  out.color = {(float)g2::colorR(in.color) * K, (float)g2::colorG(in.color) * K, (float)g2::colorB(in.color) * K};
}

// The room's gray with the shadow, as pixels
uint16_t grays[16][256];  // by the dither

const float *const probe = (const float *)asset_probe;

// Where on the walls' maps, one behind the other, every 4th pixel of the
// screen looks: the first of 4 places and how far towards the others (0..128)
struct Knot {
  uint16_t at;
  uint8_t u, v;
  bool side;
};
Knot *knots;

void layKnots() {
  constexpr int N = Shadows::KNOTS, LONG = Shadows::LONG, SHORT = Shadows::SHORT;
  constexpr float CM = 2 * HALF / 480, RIM = HALF * EYE / (EYE + DEPTH);
  knots = (Knot *)::platform::alloc(sizeof(Knot) * N * N, ::platform::Memory::LARGE);
  auto lay = [](Knot &k, size_t map, int wide, int high, float x, float y) {
    x = lim(x * 2 - 0.5f, 0, (float)wide - 1.01f), y = lim(y * 2 - 0.5f, 0, (float)high - 1.01f);
    const int i = (int)x, j = (int)y;
    k = {(uint16_t)(map + (size_t)(j * wide + i)), (uint8_t)((x - (float)i) * 128), (uint8_t)((y - (float)j) * 128), wide == SHORT};
  };
  for (int j = 0; j < N; j++)
    for (int i = 0; i < N; i++) {
      const float X = ((float)(i * 4) + 0.5f - 240) * CM, Y = (239.5f - (float)(j * 4)) * CM, ax = std::fabs(X), ay = std::fabs(Y);
      const float far = std::max(std::max(ax, ay), RIM), k = HALF / far, deep = EYE * (k - 1);
      Knot &o = knots[j * N + i];
      if (far <= RIM) lay(o, offsetof(Shadows, back), LONG, LONG, X * k + HALF, Y * k + HALF);
      else if (ax >= ay) lay(o, offsetof(Shadows, sides) + (X > 0) * sizeof(Shadows::sides[0]), SHORT, LONG, deep, Y * k + HALF);
      else lay(o, offsetof(Shadows, floors) + (Y > 0) * sizeof(Shadows::floors[0]), LONG, SHORT, X * k + HALF, deep);
    }
}

}  // namespace

void Look::init() {
  layKnots();
  for (int i = 0; i < CURVE + 2; i++) curve[i] = std::pow((float)i * (2.0f / CURVE), 1 / 2.2f);
  const uint8_t *files[KINDS] = {asset_sanpo_mesh, asset_cake1_mesh, asset_cake2_mesh, asset_daidai_mesh};
  const uint8_t *textures[KINDS] = {asset_sanpo_tex, asset_cake_tex, asset_cake_tex, asset_daidai_tex};
  // wood, rice, peel: how warm the shade is
  static constexpr float WARM[3][3] = {{1.02f, 0.97f, 0.90f}, {1.00f, 0.965f, 0.90f}, {1.03f, 0.93f, 0.80f}};
  for (int k = 0; k < 3; k++)
    for (int i = 0; i < 640; i++) {
      const float x = (float)i / 256;
      // Straight up to 0.8, then ever flatter towards 1
      const float y = x < 0.8f ? x : 1 - 0.2f * std::exp(-(x - 0.8f) / 0.2f);
      const float shade = lim((0.95f - x) / 0.75f, 0, 1);
      auto byte = [&](int c) { return (uint8_t)(lim(y * (1 + (WARM[k][c] - 1) * shade), 0, 1) * 255 + 0.5f); };
      ramps[k].c[i][0] = (uint16_t)(byte(0) * 31), ramps[k].c[i][1] = (uint16_t)(byte(1) * 63), ramps[k].c[i][2] = (uint16_t)(byte(2) * 31);
    }
  for (int k = 0; k < KINDS; k++) {
    const uint32_t *f = (const uint32_t *)files[k];
    Mesh &m = meshes_[k];
    m.vertices = (int)f[0], m.triangles = (int)f[1];
    m.v = (const FileVertex *)(f + 2), m.index = (const uint16_t *)(m.v + m.vertices);
    Plane *planes = (Plane *)::platform::alloc(sizeof(Plane) * (size_t)m.triangles, ::platform::Memory::LARGE);
    for (int i = 0; i < m.triangles; i++) {
      const vec3f a = m.v[m.index[i * 3]].at, b = m.v[m.index[i * 3 + 1]].at, c = m.v[m.index[i * 3 + 2]].at, n = cross(b - a, c - a);
      planes[i] = {n, dot(n, a)};
    }
    m.planes = planes;
    Cloth &c = cloths[k];
    c.width = k == SANPO ? 768 : 512;
    c.texels = (const uint32_t *)textures[k];
    c.palette = c.texels + c.width * (k == SANPO ? 768 : 256);
    c.ramp = &ramps[k == SANPO ? 0 : (k == DAIDAI ? 2 : 1)];
    shaders_[k] = {};
    shaders_[k].vertex = pass, shaders_[k].span = matte, shaders_[k].user = &c, shaders_[k].flags = g3::ShaderFlags::UV;
    materials_[k] = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0, g3::MaterialFlags::VERTEX_COLOR, &shaders_[k]};
  }
  for (int d = 0; d < 16; d++)
    for (int i = 0; i < 256; i++) {
      const int five = (i * 31 * 16 + d * 255) / (255 * 16), six = (i * 63 * 16 + d * 255) / (255 * 16);
      const uint16_t c = (uint16_t)(five << 11 | six << 5 | five);
      grays[d][i] = (uint16_t)(c << 8 | c >> 8);
    }
  // The parts as heaps of balls
  int n = 0;
  auto ball = [&](float x, float y, float z, float r) { balls_[n++] = {{x, y, z}, r}; };
  first_[SANPO] = n;
  for (int i = 0; i < 4; i++)
    for (int j = 0; j < 4; j++) {
      const bool corner = (i == 0 || i == 3) && (j == 0 || j == 3);
      const float s = corner ? 0.90f : 1.0f;
      ball(((float)i - 1.5f) * 2.0f * s, 2.05f, ((float)j - 1.5f) * 2.0f * s, 0.80f);
    }
  for (int i = 0; i < 12; i++) ball((i & 1) ? 1.35f : -1.35f, -1.45f + 1.35f * (float)(i >> 2), (i & 2) ? 1.35f : -1.35f, 1.2f);
  auto cake = [&](float R, float H) {
    ball(0, 0, 0, H);
    for (int i = 0; i < 6; i++) ball((R - H) * std::cos((float)i * 1.0472f), 0, (R - H) * std::sin((float)i * 1.0472f), H * 0.97f);
  };
  first_[CAKE1] = n, cake(3.3f, 1.45f);
  first_[CAKE2] = n, cake(2.45f, 1.2f);
  first_[DAIDAI] = n, ball(0, 0, 0, 1.72f);
  // (the leaf: assets/make_parts.py, turned by 0.55)
  ball(1.4f, 2.1f, -0.85f, 0.42f), ball(2.3f, 2.0f, -1.4f, 0.36f);
  first_[KINDS] = n;
}

// One wall: a map of W x H places, half a centimeter apart. A ball well away
// from the wall has a shadow without detail: on every other place only.
template <int W, int H>
static void shade(uint8_t (&map)[H][W], const vec3f &origin, const vec3f &a, const vec3f &b, const vec3f &n, const vec3f *at, const float *r, int balls, float *sum) {
  constexpr int CW = W / 2, CH = H / 2;
  constexpr float HIGH = 2.4f;
  static float wide[CH + 2][CW + 2];
  std::memset(sum, 0, sizeof(float) * W * H);
  std::memset(wide, 0, sizeof wide);
  bool some = false;
  auto add = [&](float *o, int stride, int w, int h, float cell, const vec3f &d, float up, float radius) {
    const float reach = radius * REACH, x = dot(d, a) / cell - 0.5f, y = dot(d, b) / cell - 0.5f;
    // (never quite inside the wall)
    const float high = std::max(up, radius * 0.35f), rim = std::sqrt(reach * reach - high * high) / cell;
    const int i0 = std::max(0, (int)std::ceil(x - rim)), i1 = std::min(w - 1, (int)std::floor(x + rim));
    const int j0 = std::max(0, (int)std::ceil(y - rim)), j1 = std::min(h - 1, (int)std::floor(y + rim));
    const float r2 = radius * radius, farInverse = 1 / (reach * reach);
    // hidden(), for a ball in front of a plane
    const float light = high * dot(n, TO_LIGHT), alongA = dot(a, TO_LIGHT) * cell, alongB = dot(b, TO_LIGHT) * cell;
    for (int j = j0; j <= j1; j++) {
      const float v = y - (float)j, base = v * v * cell * cell + high * high, lit = light + alongB * v;
      float *const row = o + j * stride;
      for (int i = i0; i <= i1; i++) {
        const float u = x - (float)i, d2 = base + u * u * cell * cell, w1 = 1 - d2 * farInverse;
        if (w1 <= 0) continue;
        const float l = rootInverse(d2 + 0.02f);
        row[i] += (high * l + 0.12f) * 0.893f * std::min(r2 * l * l, 1.0f) * (0.50f + 1.15f * std::max((lit + alongA * u) * l, 0.0f)) * w1;
      }
    }
  };
  for (int k = 0; k < balls; k++) {
    const vec3f d = at[k] - origin;
    const float up = dot(d, n);
    if (up >= r[k] * REACH * 0.96f) continue;
    if (up > HIGH) add(&wide[1][1], CW + 2, CW, CH, 1.0f, d, up, r[k]), some = true;
    else add(sum, W, W, H, 0.5f, d, up, r[k]);
  }
  if (some) {
    for (int j = 1; j <= CH; j++) wide[j][0] = wide[j][1], wide[j][CW + 1] = wide[j][CW];
    std::memcpy(wide[0], wide[1], sizeof wide[0]), std::memcpy(wide[CH + 1], wide[CH], sizeof wide[0]);
    // Each place lies a quarter of the way to the next one of the wide ones
    for (int j = 0; j < H; j++) {
      const float *const p = wide[j / 2 + 1], *const q = wide[j / 2 + ((j & 1) ? 2 : 0)];
      float *const o = sum + j * W;
      float before = p[0] * 0.1875f + q[0] * 0.0625f, here = p[1] * 0.1875f + q[1] * 0.0625f;
      for (int i = 0; i < CW; i++) {
        const float next = p[i + 2] * 0.1875f + q[i + 2] * 0.0625f;
        o[i * 2] += here * 3 + before, o[i * 2 + 1] += here * 3 + next;
        before = here, here = next;
      }
    }
  }
  uint8_t *const o = (uint8_t *)map;
  for (int i = 0; i < W * H; i++) o[i] = sum[i] > 0 ? (uint8_t)(255 * seen(left(sum[i])) + 0.5f) : 255;
}

void Look::cast(Shadows &s, const Pose (&poses)[KINDS]) {
  static vec3f at[BALLS];
  static float r[BALLS], sum[Shadows::LONG * Shadows::LONG];
  for (int k = 0; k < KINDS; k++)
    for (int i = first_[k]; i < first_[k + 1]; i++) at[i] = poses[k](balls_[i].at), r[i] = balls_[i].r;
  const int n = first_[KINDS];
  const vec3f X = {1, 0, 0}, Y = {0, 1, 0}, IN = {0, 0, -1};
  shade(s.back, {-HALF, -HALF, -DEPTH}, X, Y, {0, 0, 1}, at, r, n, sum);
  shade(s.sides[0], {-HALF, -HALF, 0}, IN, Y, {1, 0, 0}, at, r, n, sum);
  shade(s.sides[1], {HALF, -HALF, 0}, IN, Y, {-1, 0, 0}, at, r, n, sum);
  shade(s.floors[0], {-HALF, -HALF, 0}, X, IN, {0, 1, 0}, at, r, n, sum);
  shade(s.floors[1], {-HALF, HALF, 0}, X, IN, {0, -1, 0}, at, r, n, sum);
  // On the screen
  const uint8_t *const m = s.back[0];
  uint16_t *o = s.seen[0];
  for (const Knot *k = knots, *const end = knots + Shadows::KNOTS * Shadows::KNOTS; k < end; k++) {
    const uint8_t *const q = m + k->at, *const p = q + (k->side ? Shadows::SHORT : Shadows::LONG);
    const uint32_t u = k->u, v = k->v;
    const uint32_t x = ((q[0] * (128 - u) + q[1] * u) * (128 - v) + (p[0] * (128 - u) + p[1] * u) * v) >> 6;  // 255 * 256
    *o++ = (uint16_t)(x + (x >> 8));
  }
}

void Look::dress(int part, const Pose (&poses)[KINDS], float gain, Dressed &out) {
  const Mesh &m = meshes_[part];
  const Pose &pose = poses[part];
  // The balls that come near at all, in the axes of the part
  static struct Near {
    vec3f at;
    float r2, farInverse;
  } near[BALLS];
  int count = 0;
  static constexpr float SIZE[KINDS] = {5.4f, 3.5f, 2.6f, 3.6f};
  const Quat back = pose.turn.conjugate();
  for (int k = 0; k < KINDS; k++) {
    if (k == part) continue;
    for (int i = first_[k]; i < first_[k + 1]; i++) {
      const vec3f d = back.rotate(poses[k](balls_[i].at) - pose.at);
      const float r = balls_[i].r, far = r * REACH * 0.8f + SIZE[part];
      if (dot(d, d) < far * far) near[count++] = {d, r * r, 1 / (r * r * REACH * REACH)};
    }
  }
  // (hidden() takes the light in the axes of the box: so turn what it gets)
  const vec3f ax = pose.turn.rotate({1, 0, 0}), ay = pose.turn.rotate({0, 1, 0}), az = pose.turn.rotate({0, 0, 1});
  auto turned = [&](const vec3f &v) { return ax * v.x + ay * v.y + az * v.z; };
  for (int i = 0; i < count; i++) near[i].at = turned(near[i].at) + pose.at;
  const vec3f eye = {0, 0, EYE};
  // The triangles that face the eye, and the vertices they need
  const vec3f from = back.rotate(eye - pose.at);
  static uint8_t used[Dressed::VERTICES];
  std::memset(used, 0, (size_t)m.vertices);
  uint16_t *o = out.index;
  const uint16_t *q3 = m.index;
  for (const Plane *f = m.planes, *const end = f + m.triangles; f < end; f++, q3 += 3) {
    if (dot(f->n, from) <= f->d) continue;
    o[0] = q3[0], o[1] = q3[1], o[2] = q3[2], o += 3;
    used[q3[0]] = used[q3[1]] = used[q3[2]] = 1;
  }
  out.indices = (int)(o - out.index);
  constexpr int NX = 7, NY = 7, NZ = 5;
  for (int i = 0; i < m.vertices; i++) {
    if (!used[i]) continue;
    const FileVertex &f = m.v[i];
    g3::Vertex &v = out.v[i];
    const vec3f p = turned(f.at) + pose.at, toEye = eye - p;
    vec3f n = turned(f.normal);
    v.position = p, v.normal = {0, 0, 1}, v.uv = f.uv;
    const float facing = dot(n, toEye);
    // The far end of a bevel is lit as if it were turned towards the eye: the
    // bevels are narrower than a pixel, and a dark end shows as a row of dots
    if (facing < 0) {
      const float q = rootInverse(dot(toEye, toEye)), c = facing * q;
      n = unit(n - toEye * (q * (c - std::min(-c * 2.5f, 1.2f))));
    }
    // The light of the empty box
    const float x = lim((p.x * (1 / (HALF * 0.93f)) + 1) * ((NX - 1) * 0.5f), 0, NX - 1.001f), y = lim((p.y * (1 / (HALF * 0.93f)) + 1) * ((NY - 1) * 0.5f), 0, NY - 1.001f),
                z = lim((p.z + DEPTH * 0.95f) * ((NZ - 1) / (DEPTH * 0.9f)), 0, NZ - 1.001f);
    const int xi = (int)x, yi = (int)y, zi = (int)z;
    const float fx = x - (float)xi, fy = y - (float)yi, fz = z - (float)zi;
    const float *q = probe + ((zi * NY + yi) * NX + xi) * 6;
    const int sx = n.x < 0, sy = 2 + (n.y < 0), sz = 4 + (n.z < 0);
    const float wx = n.x * n.x, wy = n.y * n.y, wz = n.z * n.z;
    auto corner = [&](const float *c) { return c[sx] * wx + c[sy] * wy + c[sz] * wz; };
    auto line = [&](const float *c) {
      const float s = corner(c);
      return s + (corner(c + 6) - s) * fx;
    };
    auto plane = [&](const float *c) {
      const float s = line(c);
      return s + (line(c + NX * 6) - s) * fy;
    };
    float light = plane(q);
    light += (plane(q + NX * NY * 6) - light) * fz;
    // More of a lamp than six directions can tell
    light *= gain * (0.74f + 0.44f * dot(n, TO_LIGHT));
    // What the others hide
    float sum = 0;
    for (int k = 0; k < count; k++) {
      const vec3f d = near[k].at - p;
      sum += hidden(d, dot(d, d), near[k].r2, near[k].farInverse, n);
    }
    // and the walls close by, which lie in the shade of the part itself
    auto wall = [&](float gap, float facing) {
      if (facing > 0 && gap < 3.0f) sum += facing * 0.9f / (1 + std::max(gap, 0.0f) * std::max(gap, 0.0f) * 1.6f);
    };
    wall(HALF - p.x, n.x), wall(HALF + p.x, -n.x), wall(HALF - p.y, n.y), wall(HALF + p.y, -n.y), wall(DEPTH + p.z, -n.z);
    const float open = left(sum), level = seen(light * open);
    // The bumps: the lamp along the surface
    const vec3f t = turned(f.tangent), b = cross(n, t) * f.hand;
    const float k = 62.0f * (0.35f + 0.65f * open) * std::min(level, 1.0f);
    auto byte = [](float v) { return (int)lim(v, 0, 255); };
    v.color = g2::makeColor(byte(level * 150.0f + 0.5f), byte(128.5f + dot(t, TO_LIGHT) * k), byte(128.5f + dot(b, TO_LIGHT) * k));
  }
}

// --- The walls

void paintRoom(uint16_t *out, int y, int x0, int x1, const Shadows &s) {
  const uint8_t *g = asset_room + y * 480 + x0;
  const uint8_t *const dither = DITHER[y & 3];
  const uint16_t *const tone[4] = {grays[dither[0]], grays[dither[1]], grays[dither[2]], grays[dither[3]]};
  const uint16_t *const above = s.seen[y >> 2], *const below = s.seen[(y >> 2) + 1];
  const uint32_t w = (uint32_t)y & 3;
  auto at = [&](int k) { return (int32_t)((above[k] * (4 - w) + below[k] * w) >> 2); };
  int x = x0;
  while (x < x1) {
    const int k = x >> 2, end = std::min(k * 4 + 4, x1);
    int32_t l = at(k);
    const int32_t step = (at(k + 1) - l) >> 2;
    if (end - x == 4) {
      out[0] = tone[0][(uint32_t)(g[0] * l + 32768) >> 16];
      out[1] = tone[1][(uint32_t)(g[1] * (l + step) + 32768) >> 16];
      out[2] = tone[2][(uint32_t)(g[2] * (l + step * 2) + 32768) >> 16];
      out[3] = tone[3][(uint32_t)(g[3] * (l + step * 3) + 32768) >> 16];
      out += 4, g += 4, x += 4;
    } else {
      for (l += step * (x & 3); x < end; x++, l += step) *out++ = tone[x & 3][(uint32_t)(*g++ * l + 32768) >> 16];
    }
  }
}

}  // namespace kagami
