#include "sim.hpp"

#include <cstring>

namespace kagami {
namespace {

// --- What the parts are, for the collisions. Rounded shapes: a point, a disk
// or a box with a skin of some thickness around it.
struct Shape {
  enum Type : uint8_t { POINT, DISK, BOX } type;
  vec3f at;    // of the part
  vec3f half;  // BOX; DISK: x is the radius (its axis is y)
  float skin;
};
struct Matter {
  float mass;
  vec3f center;   // of mass
  vec3f inertia;  // about it, per mass
  float bounce, friction;
  int shapes;
  Shape shape[2];
};
constexpr float R1 = 3.3f, H1 = 1.45f, R2 = 2.45f, H2 = 1.2f, RD = 1.72f;
constexpr Matter MATTER[KINDS] = {
    {75, {0, 0.35f, 0}, {5.2f, 6.6f, 5.2f}, 0.30f, 0.45f, 2,
     {{Shape::BOX, {0, 1.74f, 0}, {3.75f, 0.01f, 3.75f}, 0.15f}, {Shape::BOX, {0, -0.45f, 0}, {2.47f, 2.0f, 2.47f}, 0.15f}}},
    {130, {0, 0, 0}, {2.75f, 4.5f, 2.75f}, 0.16f, 0.60f, 1, {{Shape::DISK, {0, 0, 0}, {R1 - H1, 0, 0}, H1}}},
    {65, {0, 0, 0}, {1.6f, 2.5f, 1.6f}, 0.16f, 0.60f, 1, {{Shape::DISK, {0, 0, 0}, {R2 - H2, 0, 0}, H2}}},
    {32, {0, 0, 0}, {1.18f, 1.18f, 1.18f}, 0.45f, 0.45f, 1, {{Shape::POINT, {0, -0.02f, 0}, {0, 0, 0}, RD - 0.08f}}}};

// The corners of the sanpo: they meet the walls
constexpr int CORNERS = 24;
vec3f corners[CORNERS];

struct Placed {
  Shape::Type type;
  vec3f at, axis, half;
  Quat turn;
  float skin;
};
inline Placed placed(const Pose &p, const Shape &s) { return {s.type, p(s.at), p.turn.rotate({0, 1, 0}), s.half, p.turn, s.skin}; }

// The place of the core of a shape nearest to p
inline vec3f nearest(const Placed &s, const vec3f &p) {
  const vec3f d = p - s.at;
  if (s.type == Shape::POINT) return s.at;
  if (s.type == Shape::DISK) {
    vec3f q = d - s.axis * dot(d, s.axis);
    const float l = len(q);
    if (l > s.half.x) q = q * (s.half.x / l);
    return s.at + q;
  }
  vec3f q = s.turn.conjugate().rotate(d);
  q = {lim(q.x, -s.half.x, s.half.x), lim(q.y, -s.half.y, s.half.y), lim(q.z, -s.half.z, s.half.z)};
  return s.at + s.turn.rotate(q);
}

inline void around(const vec3f &n, vec3f &t, vec3f &b) {
  t = unit(std::fabs(n.x) < 0.7f ? cross(n, vec3f{1, 0, 0}) : cross(n, vec3f{0, 1, 0}));
  b = cross(n, t);
}

// By the inertia of a part, turned as it is
inline vec3f spun(const Pose &p, const Matter &m, const vec3f &w) {
  const vec3f l = p.turn.conjugate().rotate(w);
  return p.turn.rotate({l.x * m.inertia.x * m.mass, l.y * m.inertia.y * m.mass, l.z * m.inertia.z * m.mass});
}

constexpr vec3f WALL_N[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
constexpr float WALL_D[6] = {HALF, HALF, HALF, HALF, DEPTH, 0};  // dot(n, p) + d >= 0 inside

}  // namespace

void Sim::tell(Event::Type t, int part, float strength, const vec3f &at) {
  if (eventCount < EVENTS) events[eventCount++] = {t, (uint8_t)part, strength, at};
}

// --- Bodies

vec3f Sim::turnInverse(const Body &b, const vec3f &t) const {
  const vec3f l = b.pose.turn.conjugate().rotate(t);
  const float *i = b.in;
  return b.pose.turn.rotate({i[0] * l.x + i[3] * l.y + i[4] * l.z, i[3] * l.x + i[1] * l.y + i[5] * l.z, i[4] * l.x + i[5] * l.y + i[2] * l.z});
}

// Mass and inertia of what belongs to it, from the places in the world; the
// body then has its center there, and no turn of its own
void Sim::weigh(int n) {
  Body &b = bodies_[n];
  float mass = 0;
  vec3f c = {0, 0, 0};
  for (int k = 0; k < KINDS; k++)
    if (parts_[k].body == n) c = c + parts_[k].world(MATTER[k].center) * MATTER[k].mass, mass += MATTER[k].mass;
  c = c * (1 / mass);
  float m[6] = {};
  for (int k = 0; k < KINDS; k++) {
    if (parts_[k].body != n) continue;
    const Matter &a = MATTER[k];
    const vec3f d = parts_[k].world(a.center) - c;
    const float r2 = dot(d, d);
    const vec3f x = spun(parts_[k].world, a, {1, 0, 0}), y = spun(parts_[k].world, a, {0, 1, 0}), z = spun(parts_[k].world, a, {0, 0, 1});
    m[0] += x.x + a.mass * (r2 - d.x * d.x), m[1] += y.y + a.mass * (r2 - d.y * d.y), m[2] += z.z + a.mass * (r2 - d.z * d.z);
    m[3] += y.x - a.mass * d.x * d.y, m[4] += z.x - a.mass * d.x * d.z, m[5] += z.y - a.mass * d.y * d.z;
  }
  const float A = m[1] * m[2] - m[5] * m[5], B = m[4] * m[5] - m[3] * m[2], C = m[3] * m[5] - m[1] * m[4];
  const float det = 1 / (m[0] * A + m[3] * B + m[4] * C);
  b.in[0] = A * det, b.in[1] = (m[0] * m[2] - m[4] * m[4]) * det, b.in[2] = (m[0] * m[1] - m[3] * m[3]) * det;
  b.in[3] = B * det, b.in[4] = C * det, b.in[5] = (m[3] * m[4] - m[0] * m[5]) * det;
  b.pose = {c, Quat{}};
  b.mass = mass, b.inv = 1 / mass, b.used = true;
  for (int k = 0; k < KINDS; k++)
    if (parts_[k].body == n) parts_[k].local = {parts_[k].world.at - c, parts_[k].world.turn};
}

void Sim::place(int n) {
  const Body &b = bodies_[n];
  for (Part &p : parts_)
    if (p.body == n) p.world = {b.pose(p.local.at), (b.pose.turn * p.local.turn).unit()};
}

void Sim::reset(uint32_t seed) {
  random_.s = seed * 2654435761u | 1;
  for (int i = 0; i < 16; i++) random_.bits();
  for (int i = 0; i < CORNERS; i++) {
    const int level = i / 8, k = i % 8;
    const float h = level < 2 ? 3.9f : 2.62f, c = level < 2 ? 1.15f : 0.72f;
    const float a = (k & 1) ? h : h - c, b = (k & 1) ? h - c : h;
    corners[i] = {(k & 2) ? a : -a, level == 0 ? 2.62f : (level == 1 ? 1.66f : -2.6f), (k & 4) ? b : -b};
  }
  ports_[0] = {SANPO, {0, 1.89f, 0}, {0, 1, 0}, 0, -1};
  ports_[1] = {CAKE1, {0, -H1 + 0.03f, 0}, {0, -1, 0}, 0, -1};
  ports_[2] = {CAKE1, {0, H1 - 0.05f, 0}, {0, 1, 0}, 0, -1};
  ports_[3] = {CAKE2, {0, -H2 + 0.03f, 0}, {0, -1, 0}, 0, -1};
  ports_[4] = {CAKE2, {0, H2 - 0.05f, 0}, {0, 1, 0}, 0, -1};
  ports_[5] = {DAIDAI, {0, -1.62f, 0}, {0, -1, 0}, 0, -1};
  jointCount_ = 0, complete_ = false, completeFor_ = 0, eventCount = 0;
  // Thrown in: one in each quarter
  int quarter[4] = {0, 1, 2, 3};
  for (int i = 3; i > 0; i--) std::swap(quarter[i], quarter[random_.bits() % (unsigned)(i + 1)]);
  for (int k = 0; k < KINDS; k++) {
    const int q = quarter[k];
    Part &p = parts_[k];
    p.world.at = {((q & 1) ? 4.8f : -4.8f) + random_(-.4f, .4f), ((q & 2) ? 4.8f : -4.6f) + random_(-.4f, .4f), -DEPTH / 2 + random_(-1, 1)};
    p.world.turn = Quat::turn(random_.way(), random_(0.3f, 2.8f));
    p.body = k, p.quiet = 1;
    bodies_[k] = {};
    weigh(k);
    bodies_[k].v = random_.way() * 30.0f, bodies_[k].w = random_.way() * 2.0f;
  }
}

// --- Joints

uint32_t Sim::side(int j) const {
  uint32_t set = 1u << ports_[joints_[j].b].part;
  for (int round = 0; round < JOINTS; round++)
    for (int i = 0; i < jointCount_; i++) {
      if (i == j) continue;
      const uint32_t a = 1u << ports_[joints_[i].a].part, b = 1u << ports_[joints_[i].b].part;
      if (set & (a | b)) set |= a | b;
    }
  return set;
}

void Sim::join(int a, int b) {
  // What is lighter comes to what is heavier
  if (bodies_[parts_[ports_[a].part].body].mass < bodies_[parts_[ports_[b].part].body].mass) std::swap(a, b);
  const int A = parts_[ports_[a].part].body, B = parts_[ports_[b].part].body;
  Body &p = bodies_[A], &q = bodies_[B];
  // Both go on as one, with the momentum they had
  const float mass = p.mass + q.mass;
  const vec3f v = (p.v * p.mass + q.v * q.mass) * (1 / mass), c = (p.pose.at * p.mass + q.pose.at * q.mass) * (1 / mass);
  vec3f spin = cross(p.pose.at - c, p.v * p.mass) + cross(q.pose.at - c, q.v * q.mass);
  for (int k = 0; k < KINDS; k++)
    if (parts_[k].body == A || parts_[k].body == B) {
      const Body &o = bodies_[parts_[k].body];
      const vec3f d = parts_[k].world(MATTER[k].center) - o.pose.at;
      spin = spin + spun(parts_[k].world, MATTER[k], o.w) + cross(d, cross(o.w, d) * MATTER[k].mass);
    }
  for (Part &k : parts_)
    if (k.body == B) k.body = A;
  q.used = false;
  weigh(A);
  p.v = v, p.w = turnInverse(p, spin);
  ports_[a].joint = ports_[b].joint = jointCount_;
  joints_[jointCount_++] = {a, b, 0};
  tell(Event::SNAP, ports_[b].part, 0, portAt(ports_[a]));
}

// What has just snapped together slides into its exact place
void Sim::settle(float h) {
  const float k = 1 - std::exp(-h / 0.022f);
  for (int j = 0; j < jointCount_; j++) {
    const Port &a = ports_[joints_[j].a], &b = ports_[joints_[j].b];
    const vec3f pa = portAt(a), pb = portAt(b), na = portNormal(a) * -1.0f, nb = portNormal(b), gap = pa - pb;
    const vec3f axis = cross(nb, na);
    const float s = len(axis);
    if (s < 1e-4f && dot(gap, gap) < 1e-6f) continue;
    const Quat turn = s > 1e-6f ? Quat::turn(axis, std::atan2(s, dot(nb, na)) * k) : Quat{};
    const uint32_t far = side(j);
    const int body = parts_[a.part].body;
    Body &o = bodies_[body];
    for (int i = 0; i < KINDS; i++)
      if (far >> i & 1) {
        Pose &w = parts_[i].world;
        w.at = pb + turn.rotate(w.at - pb) + gap * k, w.turn = (turn * w.turn).unit();
      }
    // (its velocity is that of the center, which moves a little)
    const vec3f c = o.pose.at;
    weigh(body);
    o.v = o.v + cross(o.w, o.pose.at - c);
  }
}

void Sim::part(int j, float kick) {
  const Joint gone = joints_[j];
  const uint32_t far = side(j);
  Port &a = ports_[gone.a], &b = ports_[gone.b];
  const vec3f at = portAt(a), n = portNormal(a);
  const int A = parts_[a.part].body;
  int B = 0;
  while (bodies_[B].used) B++;
  const Body old = bodies_[A];
  for (int i = 0; i < KINDS; i++)
    if (far >> i & 1) parts_[i].body = B;
  bodies_[B] = {};
  weigh(A), weigh(B);
  Body &p = bodies_[A], &q = bodies_[B];
  p.w = q.w = old.w;
  p.v = old.v + cross(old.w, p.pose.at - old.pose.at), q.v = old.v + cross(old.w, q.pose.at - old.pose.at);
  const float share = 2 * p.mass / (p.mass + q.mass);
  p.v = p.v - n * (kick * (2 - share)), q.v = q.v + n * (kick * share);
  p.w = p.w + random_.way() * (kick * 0.03f), q.w = q.w + random_.way() * (kick * 0.05f);
  a.cold = b.cold = tune.rest;
  a.joint = b.joint = -1;
  joints_[j] = joints_[--jointCount_];
  if (j < jointCount_) ports_[joints_[j].a].joint = ports_[joints_[j].b].joint = j;
  tell(Event::BREAK, b.part, 0, at);
}

void Sim::magnets(float h) {
  for (Port &p : ports_) p.cold = std::max(0.0f, p.cold - h);
  for (int i = 0; i < PORTS; i++)
    for (int j = i + 1; j < PORTS; j++) {
      Port &a = ports_[i], &b = ports_[j];
      if (a.joint >= 0 || b.joint >= 0 || a.cold > 0 || b.cold > 0) continue;
      const int A = parts_[a.part].body, B = parts_[b.part].body;
      if (A == B) continue;
      const vec3f pa = portAt(a), pb = portAt(b), d = pb - pa;
      const float r = len(d);
      if (r > tune.reach) continue;
      Body &p = bodies_[A], &q = bodies_[B];
      const vec3f na = portNormal(a), nb = portNormal(b), ra = pa - p.pose.at, rb = pb - q.pose.at;
      const float facing = -dot(na, nb);
      const vec3f slip = q.v + cross(q.w, rb) - p.v - cross(p.w, ra);
      if (r < 0.55f && facing > 0.78f && dot(slip, slip) < 400 * 400) {
        join(i, j);
        continue;
      }
      const float fade = 1 - r / tune.reach;
      const float m = p.mass * q.mass / (p.mass + q.mass);
      // Stronger the closer; and what is near is slowed down, or it would fly past
      const float force = m * tune.pull * fade * fade * (3 - 2 * fade) / (0.35f + 0.65f * r);
      const float close = lim(1.6f - r * 0.5f, 0, 1);
      const vec3f f = (d * (force / (r + 0.15f)) + slip * (m * 14.0f * close)) * h;
      p.v = p.v + f * p.inv, q.v = q.v - f * q.inv;
      p.w = p.w + turnInverse(p, cross(ra, f)), q.w = q.w - turnInverse(q, cross(rb, f));
      // They turn to face each other
      const vec3f way = unit(cross(na, nb * -1.0f)), spin = q.w - p.w;
      const float need = facing < 0 ? 1.0f : std::sqrt(std::max(0.0f, 1 - facing * facing));
      const vec3f t = (way * (need * tune.pull * 1.1f * fade * fade * m) + spin * (m * 3.0f * 14.0f * close)) * h;
      p.w = p.w + turnInverse(p, t), q.w = q.w - turnInverse(q, t);
    }
}

// --- Contacts

void Sim::touch(int pa, int pb, const vec3f &at, const vec3f &n, float depth) {
  if (contactCount_ >= CONTACTS) return;
  Contact &c = contacts_[contactCount_++];
  c.pa = pa, c.pb = pb, c.a = parts_[pa].body, c.b = pb < 0 ? -1 : parts_[pb].body;
  c.at = at, c.n = n, c.depth = depth;
  c.bounce = pb < 0 ? MATTER[pa].bounce : MATTER[pa].bounce * MATTER[pb].bounce * 2.0f;
  c.friction = pb < 0 ? MATTER[pa].friction : std::sqrt(MATTER[pa].friction * MATTER[pb].friction);
}

void Sim::collide() {
  contactCount_ = 0;
  constexpr float NEAR = 0.04f;
  for (int k = 0; k < KINDS; k++) {
    const Pose &p = parts_[k].world;
    const float reach = k == SANPO ? 5.6f : (k == CAKE1 ? 3.5f : 2.6f);
    for (int w = 0; w < 6; w++) {
      const vec3f n = WALL_N[w];
      const float high = dot(n, p.at) + WALL_D[w];
      if (high > reach) continue;
      auto point = [&](const vec3f &q, float skin) {
        const float gap = dot(n, q) + WALL_D[w] - skin;
        if (gap < NEAR) touch(k, -1, q - n * skin, n, -gap);
      };
      if (k == SANPO) {
        for (const vec3f &c : corners) point(p(c), 0);
      } else {
        const Placed s = placed(p, MATTER[k].shape[0]);
        if (s.type == Shape::POINT) {
          point(s.at, s.skin);
          continue;
        }
        // The lowest place of the rim, and three more around it, which carry
        // the cake when it lies flat
        vec3f d = (n - s.axis * dot(n, s.axis)) * -1.0f;
        d = len(d) > 1e-4f ? unit(d) : p.turn.rotate({1, 0, 0});
        const vec3f e = cross(s.axis, d);
        point(s.at + d * s.half.x, s.skin), point(s.at - d * s.half.x, s.skin);
        point(s.at + e * s.half.x, s.skin), point(s.at - e * s.half.x, s.skin);
      }
    }
  }
  for (int a = 0; a < KINDS; a++)
    for (int b = a + 1; b < KINDS; b++) {
      if (parts_[a].body == parts_[b].body) continue;
      const vec3f d = parts_[a].world.at - parts_[b].world.at;
      if (dot(d, d) > 10.0f * 10.0f) continue;
      for (int i = 0; i < MATTER[a].shapes; i++) {
        const Placed s = placed(parts_[a].world, MATTER[a].shape[i]), t = placed(parts_[b].world, MATTER[b].shape[0]);
        // From one to the other and back: this ends at the nearest places
        vec3f q = t.at, p = nearest(s, q);
        for (int n = 0; n < 14; n++) {
          const vec3f r = nearest(t, p), o = nearest(s, r);
          const vec3f m = o - p;
          p = o, q = r;
          if (dot(m, m) < 1e-7f) break;
        }
        const float skins = s.skin + t.skin;
        vec3f n = p - q;
        float l = len(n);
        if (l > skins + NEAR) continue;
        if (l < 1e-3f) {
          // One core in the other: out by the shortest way there is
          n = s.type == Shape::BOX && i == 0 ? s.axis * (dot(s.axis, t.at - s.at) > 0 ? -1.0f : 1.0f) : unit(d);
          l = 0;
        } else {
          n = n * (1 / l);
        }
        touch(a, b, q + n * (t.skin - (skins - l) * 0.5f), n, skins - l);
        // More places to rest on, when flat meets flat
        if (t.type != Shape::DISK) continue;
        vec3f u, v;
        u = n - t.axis * dot(n, t.axis);
        u = len(u) > 1e-3f ? unit(u) : t.turn.rotate({1, 0, 0}), v = cross(t.axis, u);
        for (int m = 0; m < 4; m++) {
          const vec3f rim = t.at + (m & 1 ? v : u) * (m & 2 ? -t.half.x : t.half.x);
          const vec3f o = nearest(s, rim), g = o - rim;
          const float e = len(g);
          if (e < 1e-3f || e > skins + NEAR) continue;
          touch(a, b, rim + g * (t.skin / e), g * (1 / e), skins - e);
        }
      }
    }
}

void Sim::solve(float h) {
  for (Body &b : bodies_) b.v0 = b.v, b.w0 = b.w;
  auto slip = [&](const Contact &c) {
    vec3f s = bodies_[c.a].v + cross(bodies_[c.a].w, c.ra);
    if (c.b >= 0) s = s - bodies_[c.b].v - cross(bodies_[c.b].w, c.rb);
    return s;
  };
  auto push = [&](Contact &c, const vec3f &j) {
    Body &a = bodies_[c.a];
    a.v = a.v + j * a.inv, a.w = a.w + turnInverse(a, cross(c.ra, j));
    if (c.b < 0) return;
    Body &b = bodies_[c.b];
    b.v = b.v - j * b.inv, b.w = b.w - turnInverse(b, cross(c.rb, j));
  };
  auto ease = [&](const Contact &c, const vec3f &n) {
    const vec3f x = cross(c.ra, n);
    float k = bodies_[c.a].inv + dot(x, turnInverse(bodies_[c.a], x));
    if (c.b >= 0) {
      const vec3f y = cross(c.rb, n);
      k += bodies_[c.b].inv + dot(y, turnInverse(bodies_[c.b], y));
    }
    return 1 / k;
  };
  float hard[KINDS] = {}, softer[KINDS] = {};
  vec3f where[KINDS] = {};
  for (int i = 0; i < contactCount_; i++) {
    Contact &c = contacts_[i];
    c.ra = c.at - bodies_[c.a].pose.at;
    c.rb = c.b >= 0 ? c.at - bodies_[c.b].pose.at : vec3f{0, 0, 0};
    around(c.n, c.t[0], c.t[1]);
    c.mn = ease(c, c.n), c.mt[0] = ease(c, c.t[0]), c.mt[1] = ease(c, c.t[1]);
    c.jn = c.jt[0] = c.jt[1] = 0;
    const float v = dot(slip(c), c.n);
    // Apart by a gap: may close it, no more. Too deep: out, at a gentle pace
    c.aim = c.depth < 0 ? c.depth / h : std::min(std::max(c.depth - 0.01f, 0.0f) * 0.18f / h, 60.0f);
    if (v < -25 && c.depth > -0.02f) c.aim = std::max(c.aim, -v * c.bounce);
    if (c.depth > -0.02f && -v > 0) {
      float &most = c.b < 0 ? hard[c.pa] : softer[c.pa];
      if (-v > most) most = -v, where[c.pa] = c.at;
      if (c.b >= 0) softer[c.pb] = std::max(softer[c.pb], -v), where[c.pb] = c.at;
    }
  }
  for (int round = 0; round < 8; round++)
    for (int i = 0; i < contactCount_; i++) {
      Contact &c = contacts_[i];
      vec3f s = slip(c);
      const float jn = std::max(0.0f, c.jn + (c.aim - dot(s, c.n)) * c.mn);
      push(c, c.n * (jn - c.jn));
      c.jn = jn;
      s = slip(c);
      const float most = c.friction * c.jn;
      const float x = c.jt[0] - dot(s, c.t[0]) * c.mt[0], y = c.jt[1] - dot(s, c.t[1]) * c.mt[1];
      const float l = std::sqrt(x * x + y * y), k = l > most ? most / (l + 1e-9f) : 1;
      push(c, c.t[0] * (x * k - c.jt[0]) + c.t[1] * (y * k - c.jt[1]));
      c.jt[0] = x * k, c.jt[1] = y * k;
    }
  for (int k = 0; k < KINDS; k++) {
    Part &p = parts_[k];
    p.quiet += h;
    const bool wall = hard[k] >= softer[k];
    const float v = std::max(hard[k], softer[k]);
    if (v > 22 && p.quiet > 0.045f) tell(wall ? Event::HIT_WALL : Event::HIT_PART, k, v, where[k]), p.quiet = 0;
    else if (v > 8) p.quiet = std::min(p.quiet, 0.03f);  // it rolls or lies
  }
}

// What every joint had to pass on: the change of the momentum beyond it, less
// what the contacts there gave
void Sim::loads(float h) {
  int worst = -1;
  const float w = lim((shaken_ - tune.calm) / (tune.wild - tune.calm), 0, 1);
  float most = tune.firm + (tune.hold - tune.firm) * std::sqrt(w);
  for (int j = 0; j < jointCount_; j++) {
    const uint32_t far = side(j);
    const Port &a = ports_[joints_[j].a];
    const Body &o = bodies_[parts_[a.part].body];
    const vec3f at = portAt(a), dv = o.v - o.v0, dw = o.w - o.w0;
    vec3f J = {0, 0, 0}, L = {0, 0, 0};
    float mass = 0;
    for (int k = 0; k < KINDS; k++) {
      if (!(far >> k & 1)) continue;
      const Matter &m = MATTER[k];
      const vec3f c = parts_[k].world(m.center), p = (dv + cross(dw, c - o.pose.at)) * m.mass;
      J = J + p, L = L + cross(c - at, p) + spun(parts_[k].world, m, dw), mass += m.mass;
    }
    for (int i = 0; i < contactCount_; i++) {
      const Contact &c = contacts_[i];
      const vec3f p = c.n * c.jn + c.t[0] * c.jt[0] + c.t[1] * c.jt[1];
      if (far >> c.pa & 1) J = J - p, L = L - cross(c.at - at, p);
      if (c.pb >= 0 && (far >> c.pb & 1)) J = J + p, L = L + cross(c.at - at, p);
    }
    const float m = mass * (o.mass - mass) / o.mass;
    float &load = joints_[j].load;
    load = load * std::exp(-h / 0.012f) + (len(J) + 0.35f * len(L)) / m;
    worstLoad = std::max(worstLoad, load);
    if (load > most) most = load, worst = j;
  }
  if (worst < 0 || (complete_ && completeFor_ < tune.grace)) return;
  if (complete_) {
    // The finished work goes to pieces altogether
    const vec3f at = middle();
    while (jointCount_ > 0) part(jointCount_ - 1, 70);
    complete_ = false;
    tell(Event::RUIN, SANPO, 0, at);
    for (Port &p : ports_) p.cold = tune.rest * 1.6f;
  } else {
    part(worst, 35);
  }
}

void Sim::chain(char out[8]) const {
  static constexpr char NAME[] = "S12D";
  int n = 0, port = 0;
  out[n++] = 'S';
  while (ports_[port].joint >= 0 && n < 5) {
    const Joint &j = joints_[ports_[port].joint];
    const int other = j.a == port ? j.b : j.a, part = ports_[other].part;
    out[n++] = NAME[part];
    if (part == DAIDAI || part == SANPO) break;
    port = part == CAKE1 ? 3 - other : 7 - other;
  }
  out[n] = 0;
}

void Sim::check() {
  if (complete_ || jointCount_ < JOINTS) return;
  char c[8];
  chain(c);
  if (std::strcmp(c, "S12D")) return;
  complete_ = true, completeFor_ = 0;
  tell(Event::COMPLETE, SANPO, 0, middle());
}

vec3f Sim::middle() const { return bodies_[parts_[SANPO].body].pose.at; }

float Sim::energy() const {
  float e = 0;
  for (const Body &b : bodies_)
    if (b.used) e += b.mass * dot(b.v, b.v) * 0.5f;
  return e;
}

void Sim::step(const Motion &in) {
  const float h = STEP;
  // At more than 1 g the sensor feels a shake
  const float a = len(in.accel);
  vec3f pull = in.accel * -tune.gravity;
  if (a > 1.15f) pull = pull * (1 + (tune.shake - 1) * lim((a - 1.15f) * 2, 0, 1));
  shaken_ = std::max(shaken_ * (1 - h / 0.25f), std::fabs(a - 1));
  // The box turns under what flies in it
  const vec3f o = in.gyro, more = o - gyro_;
  gyro_ = o;
  const vec3f middle = {0, 0, -DEPTH / 2};
  for (Body &b : bodies_) {
    if (!b.used) continue;
    const vec3f r = b.pose.at - middle;
    b.v = b.v + (pull - cross(o, b.v) * 2.0f - cross(o, cross(o, r))) * h - cross(more, r);
    b.w = b.w - more - cross(o, b.w) * h;
    // The air, a little
    b.v = b.v * (1 - 0.15f * h), b.w = b.w * (1 - 0.6f * h);
    const float v = len(b.v), w = len(b.w);
    if (v > 900) b.v = b.v * (900 / v);
    if (w > 45) b.w = b.w * (45 / w);
  }
  magnets(h);
  collide();
  solve(h);
  loads(h);
  for (int n = 0; n < KINDS; n++) {
    Body &b = bodies_[n];
    if (!b.used) continue;
    b.pose.at = b.pose.at + b.v * h;
    const Quat w = {0, b.w.x * 0.5f * h, b.w.y * 0.5f * h, b.w.z * 0.5f * h}, d = w * b.pose.turn;
    b.pose.turn = Quat{b.pose.turn.w + d.w, b.pose.turn.x + d.x, b.pose.turn.y + d.y, b.pose.turn.z + d.z}.unit();
    place(n);
  }
  settle(h);
  if (complete_) completeFor_ += h;
  check();
  // Never lost for good
  for (const Part &p : parts_)
    if (!(std::fabs(p.world.at.x) < 40 && std::fabs(p.world.at.y) < 40 && std::fabs(p.world.at.z) < 60)) {
      reset(random_.bits());
      break;
    }
}

void Sim::assemble(int order, const Pose &sanpo) {
  reset(1);
  eventCount = 0;
  const int by[2][6] = {{0, 1, 2, 3, 4, 5}, {0, 3, 4, 1, 2, 5}};
  parts_[SANPO].world = sanpo;
  weigh(SANPO);
  bodies_[SANPO].v = bodies_[SANPO].w = {0, 0, 0};
  for (int j = 0; j < JOINTS; j++) {
    const int a = by[order & 1][j * 2], b = by[order & 1][j * 2 + 1], k = ports_[b].part;
    parts_[k].world.turn = parts_[ports_[a].part].world.turn * Quat::turn({0, 1, 0}, 0.8f * (float)k);
    parts_[k].world.at = portAt(ports_[a]) - parts_[k].world.turn.rotate(ports_[b].at);
    weigh(k);
    bodies_[k].v = bodies_[k].w = {0, 0, 0};
    join(a, b);
  }
  check();
}

}  // namespace kagami
