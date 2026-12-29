// The trail of the blade, sparks, blood, smoke, magic: small unlit polygons

#include "actors.hpp"

namespace vigil::fx {

Shot shots[4];

namespace {

using g3::BlendMode;
using g3::MaterialFlags::DOUBLE_SIDED;
using g3::MaterialFlags::VERTEX_COLOR;

const g3::Material GLOW = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, BlendMode::ADD, 0, 0, 0, VERTEX_COLOR | DOUBLE_SIDED};
const g3::Material SOLID = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, BlendMode::NONE, 0, 0, 0, VERTEX_COLOR | DOUBLE_SIDED};
// Smoke in steps of its opacity (a material must outlive the frame)
#define VEIL(a) {{0.62f, 0.58f, 0.50f, a}, {1, 1, 1, 1}, nullptr, BlendMode::ALPHA, 0, 0, 0, DOUBLE_SIDED}
const g3::Material SMOKE[] = {VEIL(0.06f), VEIL(0.12f), VEIL(0.18f), VEIL(0.26f), VEIL(0.34f)};
#undef VEIL
// (opaque in the middle where every pixel counts)
#define POOL(r, g, b, a) {{r, g, b, a}, {1, 1, 1, 1}, nullptr, VIGIL_QUALITY < 2 && a > .7f ? BlendMode::NONE : BlendMode::ALPHA, 0, 0, 0, DOUBLE_SIDED}
const g3::Material PUDDLE[WHO_COUNT][2] = {{POOL(0, 0, 0, .5f), POOL(0, 0, 0, .8f)},
                                           {POOL(.10f, .01f, .02f, .5f), POOL(.06f, .0f, .01f, .85f)},
                                           {POOL(.01f, .07f, .08f, .5f), POOL(.0f, .03f, .04f, .85f)},
                                           {POOL(.10f, .11f, .01f, .5f), POOL(.05f, .06f, .0f, .85f)}};
#undef POOL
constexpr uint32_t BLOOD[WHO_COUNT] = {0xFF801010u, 0xFF7A1014u, 0xFF14645Cu, 0xFF8C9018u};

constexpr int MOST = VIGIL_QUALITY == 2 ? 110 : (VIGIL_QUALITY == 1 ? 70 : 28);
enum Kind : uint8_t { NONE, SPARK, DROP, PUFF, MOTE };
struct Bit {
  Kind kind;
  vec3f p, v;
  float age, life, size;
  uint32_t color;
};
Bit bits[MOST];
int nextBit = 0;

struct Ring {
  vec3f p;
  float to, age, life;
  uint32_t color;
  bool glow;
} rings[5];
struct Pool {
  vec3f p;
  float size, age, life;
  uint8_t who;
} pools[4];
struct Star {
  vec3f p;
  float size, age, turn;
  uint32_t color;
} stars[4];
vec3f pillarAt;
float pillarAge = 9, pillarLife = 1;

constexpr int TRAIL = 9;
vec3f trailBase[TRAIL], trailTip[TRAIL];
int trailCount = 0;
Random rnd = {0x2545F491u};

uint32_t scale(uint32_t c, float k) {
  k = clampf(k, 0, 1);
  const auto q = [&](int s) { return (uint32_t)((float)(c >> s & 255) * k) << s; };
  return 0xFF000000u | q(16) | q(8) | q(0);
}

void add(const Bit &b) {
  bits[nextBit] = b;
  nextBit = (nextBit + 1) % MOST;
}

vec3f any(float r) { return {rnd.range(-r, r), rnd.range(-r, r), rnd.range(-r, r)}; }

template <int N, typename T>
T &oldest(T (&a)[N]) {
  int k = 0;
  for (int i = 1; i < N; i++) {
    if (a[i].age > a[k].age) k = i;
  }
  return a[k];
}

// A flat figure of n corners that faces the viewer
void disc(g3::Graphics3D &g, const View &view, const vec3f &p, float r, int n, float turn, uint32_t color, const g3::Material &m) {
  Corner c[8];
  for (int i = 0; i < n; i++) {
    const float a = turn + i * 2 * PI / n;
    c[i] = {p + view.right * (std::cos(a) * r) + view.up * (std::sin(a) * r), 0, 0, color};
  }
  putPolygon(g, view, c, n, m);
}

// A glow: bright in the middle, nothing at the rim
void halo(g3::Graphics3D &g, const View &view, const vec3f &p, float r, uint32_t color, int n = 6) {
  if (view.depthOf(p) < 0.25f) return;
  for (int i = 0; i < n; i++) {
    const float a = i * 2 * PI / n, b = (i + 1) * 2 * PI / n;
    const Corner c[3] = {{p, 0, 0, color},
                         {p + view.right * (std::cos(a) * r) + view.up * (std::sin(a) * r), 0, 0, 0xFF000000u},
                         {p + view.right * (std::cos(b) * r) + view.up * (std::sin(b) * r), 0, 0, 0xFF000000u}};
    putPolygon(g, view, c, 3, GLOW);
  }
}

}  // namespace

void reset() {
  for (auto &b : bits) b.kind = NONE;
  for (auto &r : rings) r.age = 9, r.life = 1;
  for (auto &p : pools) p.age = 9, p.life = 1;
  for (auto &s : stars) s.age = 9;
  for (auto &s : shots) s.on = false;
  trailCount = 0, pillarAge = 9;
}

void sparks(const vec3f &p, const vec3f &dir, int n) {
  for (int i = 0; i < n; i++) {
    add({SPARK, p, dir * rnd.range(0.5f, 3.0f) + any(2.4f) + vec3f{0, 1.4f, 0}, 0, rnd.range(0.18f, 0.42f), 0, 0xFFFFC860u});
  }
}

void blood(int who, const vec3f &p, const vec3f &dir, int n) {
  for (int i = 0; i < n; i++) {
    add({DROP, p + any(0.08f), dir * rnd.range(0.4f, 2.6f) + any(1.1f) + vec3f{0, rnd.range(0.6f, 2.4f), 0}, 0, rnd.range(0.5f, 0.9f),
         rnd.range(0.022f, 0.055f), scale(BLOOD[who], rnd.range(0.6f, 1.0f))});
  }
}

void dust(const vec3f &p, float size, int n) {
  for (int i = 0; i < n; i++) {
    const float a = rnd.range(0, 2 * PI);
    add({PUFF, vec3f{p.x, 0.10f, p.z} + vec3f{std::cos(a), 0, std::sin(a)} * (size * 0.4f), vec3f{std::cos(a) * size * 1.4f, 0.35f, std::sin(a) * size * 1.4f}, 0,
         rnd.range(0.6f, 1.0f), size * rnd.range(0.28f, 0.45f), 0});
  }
}

void puddle(int who, const vec3f &p, float size, float seconds) { oldest(pools) = {{p.x, 0, p.z}, size, 0, seconds, (uint8_t)who}; }
void ring(const vec3f &p, float to, float seconds, uint32_t color, bool glow) { oldest(rings) = {{p.x, 0.03f, p.z}, to, 0, seconds, color, glow}; }
void burst(const vec3f &p, float size, uint32_t color) { oldest(stars) = {p, size, 0, rnd.range(0, PI), color}; }
void pillar(const vec3f &p, float seconds) { pillarAt = p, pillarAge = 0, pillarLife = seconds; }
void rise(const vec3f &p, uint32_t color, int n) {
  for (int i = 0; i < n; i++) {
    const float a = rnd.range(0, 2 * PI), r = n > 1 ? rnd.range(0.15f, 0.7f) : 0.08f;
    add({MOTE, p + vec3f{std::cos(a) * r, rnd.range(0, 0.8f), std::sin(a) * r}, {rnd.range(-.1f, .1f), rnd.range(0.7f, 1.9f), rnd.range(-.1f, .1f)}, 0, rnd.range(0.5f, 1.1f),
         rnd.range(0.03f, 0.06f), color});
  }
}
void shoot(bool holy, const vec3f &p, const vec3f &v) {
  for (auto &s : shots) {
    if (!s.on) {
      s = {true, holy, p, v, 0};
      return;
    }
  }
}

void trail(const vec3f &base, const vec3f &tip, bool on) {
  if (!on) {
    if (trailCount > 0) trailCount--;
    return;
  }
  for (int i = TRAIL - 1; i > 0; i--) trailBase[i] = trailBase[i - 1], trailTip[i] = trailTip[i - 1];
  trailBase[0] = base, trailTip[0] = tip;
  if (trailCount < TRAIL) trailCount++;
}

void update(World &w, float dt) {
  (void)w;
  for (auto &b : bits) {
    if (!b.kind) continue;
    if ((b.age += dt) > b.life) {
      b.kind = NONE;
      continue;
    }
    if (b.kind == SPARK || b.kind == DROP) b.v.y -= 9.8f * dt;
    if (b.kind == PUFF) b.v = b.v * (1 - dt * 3);
    b.p = b.p + b.v * dt;
    if (b.p.y < 0.015f && b.kind != MOTE) b.p.y = 0.015f, b.v = {0, 0, 0};
  }
  for (auto &r : rings) r.age += dt;
  for (auto &p : pools) p.age += dt;
  for (auto &s : stars) s.age += dt;
  pillarAge += dt;
  for (auto &s : shots) {
    if (!s.on) continue;
    s.age += dt;
    if (!s.holy) s.v.y -= 9.8f * dt;
    s.p = s.p + s.v * dt;
    if (rnd.chance(16 * dt)) {
      if (s.holy) add({MOTE, s.p + any(0.1f), any(0.4f), 0, 0.4f, 0.05f, 0xFF90B8FFu});
      else add({DROP, s.p + any(0.06f), s.v * 0.3f, 0, 0.5f, 0.035f, 0xFFA8B020u});
    }
    if (s.p.y < 0.05f) {
      s.on = false;
      if (!s.holy) blood(BRUTE, {s.p.x, 0.1f, s.p.z}, {0, 1, 0}, 9), puddle(BRUTE, s.p, 0.6f, 2.5f), sfx::play(sfx::SPLASH, s.p);
    }
    if (std::fabs(s.p.x) > 4.7f || std::fabs(s.p.z) > 8.6f) s.on = false, burst(s.p, 0.7f, s.holy ? 0xFFB0D0FFu : 0xFFA0B020u);
  }
}

void put(g3::Graphics3D &g, const View &view, const World &w, bool firstPerson) {
  // On the floor
  for (const auto &p : pools) {
    if (p.age > p.life) continue;
    const float k = smooth(0, 0.5f, p.age) * smooth(p.life, p.life - 0.8f, p.age);
    if (k < 0.05f) continue;
    float d;
    if (!view.sees(p.p, p.size, d)) continue;
    for (int l = VIGIL_QUALITY ? 0 : 1; l < 2; l++) {  // (the CYD: no rim)
      Corner c[8];
      for (int i = 0; i < 8; i++) {
        const float a = -i * PI / 4, r = p.size * k * (l ? 0.72f : 1.0f) * (1 + 0.12f * std::sin(i * 2.6f + p.p.x * 5 + w.time * (1.2f + i * 0.13f)));
        c[i] = {{p.p.x + std::cos(a) * r, 0.014f + l * 0.004f, p.p.z + std::sin(a) * r}, 0, 0, 0xFFFFFFFFu};
      }
      putPolygon(g, view, c, 8, PUDDLE[p.who][l]);
    }
  }
  for (const auto &r : rings) {
    const float t = r.age / r.life;
    if (t >= 1) continue;
    const float outer = r.to * (1 - (1 - t) * (1 - t)), inner = outer * (0.55f + 0.35f * t);
    const uint32_t c1 = scale(r.color, (1 - t) * (r.glow ? 1.0f : 0.5f));
    constexpr int N = VIGIL_QUALITY ? 14 : 9;
    for (int i = 0; i < N; i++) {
      const float a = i * 2 * PI / N, b = (i + 1) * 2 * PI / N;
      const vec3f u = {std::cos(a), 0, std::sin(a)}, v = {std::cos(b), 0, std::sin(b)};
      const Corner c[4] = {{r.p + u * inner, 0, 0, 0xFF000000u}, {r.p + v * inner, 0, 0, 0xFF000000u}, {r.p + v * outer, 0, 0, c1}, {r.p + u * outer, 0, 0, c1}};
      putPolygon(g, view, c, 4, GLOW);
    }
  }
  // The way of the blade
  if (trailCount > 1) {
    const int n = trailCount;
    const auto at = [](const vec3f *a, int count, int i, float t) {  // (Catmull-Rom: few frames, round cuts)
      const vec3f &p1 = a[i], &p2 = a[i + 1], &p0 = a[i > 0 ? i - 1 : 0], &p3 = a[i + 2 < count ? i + 2 : count - 1];
      return (p1 * 2 + (p2 - p0) * t + (p0 * 2 - p1 * 5 + p2 * 4 - p3) * (t * t) + (p1 * 3 - p0 - p2 * 3 + p3) * (t * t * t)) * 0.5f;
    };
    const int fine = VIGIL_QUALITY == 0 ? 1 : 2;
    vec3f b0 = trailBase[0], t0 = trailTip[0];
    for (int i = 0; i < (n - 1) * fine; i++) {
      const float k = (float)(i + 1) / fine;
      const int s = i / fine;
      const vec3f b1 = at(trailBase, n, s, k - s), t1 = at(trailTip, n, s, k - s);
      const float f0 = 1 - (float)i / ((TRAIL - 1) * fine), f1 = 1 - (float)(i + 1) / ((TRAIL - 1) * fine);
      const Corner c[4] = {{b0, 0, 0, scale(0xFF101828u, f0 * f0)}, {b1, 0, 0, scale(0xFF101828u, f1 * f1)}, {t1, 0, 0, scale(0xFF8498B8u, f1 * f1)}, {t0, 0, 0, scale(0xFF8498B8u, f0 * f0)}};
      putPolygon(g, view, c, 4, GLOW);
      b0 = b1, t0 = t1;
    }
  }
  for (const auto &b : bits) {
    if (!b.kind) continue;
    const float d = view.depthOf(b.p);
    if (d < 0.3f) continue;
    const float left = 1 - b.age / b.life;
    if (b.kind == SPARK) {
      // A needle along its way
      const vec3f back = b.v * -0.035f, side = normalize(cross(back, view.forward)) * 0.007f * (1 + d * 0.25f);
      const Corner c[3] = {{b.p + side, 0, 0, scale(b.color, left * 1.6f)}, {b.p - side, 0, 0, scale(b.color, left * 1.6f)}, {b.p + back, 0, 0, 0xFF301000u}};
      putPolygon(g, view, c, 3, GLOW);
    } else if (b.kind == DROP) {
      const float r = b.size * (0.4f + 0.6f * left);
      disc(g, view, b.p, r, 3, b.p.x * 9 + b.age * 7, b.color, SOLID);
    } else if (b.kind == MOTE) {
      disc(g, view, b.p, b.size * (0.5f + left), 4, 0, scale(b.color, left), GLOW);
    } else {
      const int a = (int)(left * 4.99f);
      disc(g, view, b.p, b.size * (1.6f - left * 0.9f), 6, b.p.x, 0xFFFFFFFFu, SMOKE[a]);
    }
  }
  for (const auto &s : stars) {
    const float t = s.age / 0.14f;
    if (t >= 1 || view.depthOf(s.p) < 0.4f) continue;
    const vec3f p = s.p - normalize(s.p - view.eye) * 0.25f;
    const float r = s.size * (0.6f + 0.7f * t);
    for (int i = 0; i < 4; i++) {
      const float a = s.turn + i * PI / 4, l = r * (i & 1 ? 0.6f : 1.0f);
      const vec3f u = (view.right * std::cos(a) + view.up * std::sin(a)) * l, v = (view.right * -std::sin(a) + view.up * std::cos(a)) * (r * 0.09f * (1 - t));
      const Corner c[4] = {{p + u, 0, 0, 0xFF000000u}, {p + v, 0, 0, scale(s.color, 1.2f - t)}, {p - u, 0, 0, 0xFF000000u}, {p - v, 0, 0, scale(s.color, 1.2f - t)}};
      putPolygon(g, view, c, 4, GLOW);
    }
  }
  for (const auto &s : shots) {
    if (!s.on) continue;
    if (s.holy) {
      halo(g, view, s.p, 0.42f, 0xFF88B0FFu);
      disc(g, view, s.p, 0.11f, 6, s.age * 9, 0xFFFFFFFFu, GLOW);
    } else {
      disc(g, view, s.p, 0.14f, 6, s.age * 5, 0xFF98A018u, SOLID);
      disc(g, view, s.p - view.forward * 0.02f + view.up * 0.04f - view.right * 0.03f, 0.06f, 5, s.age * 5, 0xFFE0E870u, SOLID);
    }
  }
  if (pillarAge < pillarLife && !firstPerson) {
    const float t = pillarAge / pillarLife, r = 0.75f * (1 - t * 0.6f);
    const uint32_t c0 = scale(0xFFFFE8B0u, (1 - t) * 0.8f);
    const vec3f u = {0, 5.5f, 0}, s = view.right * r;
    for (int i = -1; i <= 1; i += 2) {
      const Corner c[4] = {{pillarAt, 0, 0, c0}, {pillarAt + s * (float)i, 0, 0, 0xFF000000u}, {pillarAt + s * (float)i + u, 0, 0, 0xFF000000u}, {pillarAt + u, 0, 0, scale(c0, 0.25f)}};
      putPolygon(g, view, c, 4, GLOW);
    }
  }
  // The gathering of a spell on the blade, or in the palm
  const Fighter &k = w.knight;
  if (k.state == Fighter::ACT && k.motion == km::CAST && k.at > 0.15f && k.at < 0.95f) {
    const float p = smooth(0.15f, 0.8f, k.at);
    halo(g, view, lerp(w.swordBase(), w.swordTip(), 0.75f), 0.2f + 0.5f * p, scale(0xFFFFE090u, 0.4f + 0.6f * p));
  }
}

}  // namespace vigil::fx
