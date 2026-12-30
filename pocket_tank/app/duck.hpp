#ifndef POCKET_TANK_DUCK_HPP
#define POCKET_TANK_DUCK_HPP

// A rubber duck of about 12 mm: a rigid body that the water carries (it does
// not push the water back), and its picture. Millimeters and seconds; its own
// axes are x towards the beak, y up, z to its right.

#include <algorithm>

#include "optics.hpp"
#include "pose.hpp"
#include "sim.hpp"

namespace tank {

struct Duck {
  // Balls that stand for the body: the water lifts and drags them, the walls
  // stop them. (The last ones are the head and the beak.)
  struct Ball {
    vec3f at;
    float r, volume;
  };
  static constexpr int BALLS = 8;
  static constexpr Ball BODY[BALLS] = {
      {{2.6f, 0, 1.7f}, 2.2f, 0.15f}, {{2.6f, 0, -1.7f}, 2.2f, 0.15f}, {{-0.4f, 0, 2.0f}, 2.4f, 0.15f}, {{-0.4f, 0, -2.0f}, 2.4f, 0.15f},
      {{-3.4f, 0.4f, 0}, 2.2f, 0.12f}, {{-5.2f, 2.0f, 0}, 0.8f, 0.03f}, {{2.0f, 5.0f, 0}, 2.8f, 0.24f}, {{5.4f, 4.5f, 0}, 0.8f, 0.01f}};
  static constexpr float DENSITY = 0.30f;  // of all of it, in that of water
  static constexpr float SPIN = 12.0f;     // moment of inertia / mass, mm^2
  static constexpr float KEEL = -1.5f;     // height of the center of mass

  vec3f at, speed, spin;
  Quat turn;

  void reset(const Size &s) {
    at = {-s.x * 0.15f, 2, -s.z * 0.5f}, speed = spin = {0, 0, 0};
    turn = Quat::turn({0, 1, 0}, -0.6f);
  }

  // g: what pulls, in mm / s^2
  template <class S>
  void step(const S &sim, const Size &s, const vec3f &g, float dt) {
    constexpr int TURNS = 4;
    const float h = dt / TURNS;
    const vec3f cells = {S::NX / (2 * s.x), S::NY / (2 * s.y), S::NZ / s.z};
    const float mm = inv(cells.x);
    for (int pass = 0; pass < TURNS; pass++) {
      vec3f push = g, twist = {0, 0, 0};
      for (const Ball &b : BODY) {
        const vec3f r = turn.rotate(b.at - vec3f{0, KEEL, 0}), p = at + r;
        const float x = lim((p.x + s.x) * cells.x + 0.5f, 0.5f, S::NX + 0.5f), y = lim((p.y + s.y) * cells.y + 0.5f, 0.5f, S::NY + 0.5f),
                    z = lim((p.z + s.z) * cells.z + 0.5f, 0.5f, S::NZ + 0.5f);
        const float in = lim(0.5f + S::sample(sim.phi, x, y, z) * mm * 0.5f * inv(b.r), 0, 1) * b.volume * (1 / DENSITY);
        if (in <= 0) continue;
        // The velocities lie on the faces of the cells
        const vec3f flow = {S::sample(sim.u[0], lim(x + 0.5f, 1, S::NX + 0.99f), y, z) * mm, S::sample(sim.u[1], x, lim(y + 0.5f, 1, S::NY + 0.99f), z) * mm,
                            S::sample(sim.u[2], x, y, lim(z + 0.5f, 1, S::NZ + 0.99f)) * mm};
        const vec3f f = (g * -1.0f + (flow - speed - cross(spin, r)) * 12.0f) * in;
        push = push + f, twist = twist + cross(r, f);
      }
      // (the water that has to move along makes it slower to start)
      speed = speed + push * (h / 1.3f), spin = spin + twist * (h / (1.3f * SPIN));
      spin = spin * (1 - 1.5f * h);
      at = at + speed * h;
      const Quat w = {0, spin.x * 0.5f * h, spin.y * 0.5f * h, spin.z * 0.5f * h}, d = w * turn;
      turn = Quat{turn.w + d.w, turn.x + d.x, turn.y + d.y, turn.z + d.z}.unit();
      for (const Ball &b : BODY) {
        const vec3f r = turn.rotate(b.at - vec3f{0, KEEL, 0}), p = at + r;
        stop({1, 0, 0}, p.x + s.x - b.r, r), stop({-1, 0, 0}, s.x - p.x - b.r, r);
        stop({0, 1, 0}, p.y + s.y - b.r, r), stop({0, -1, 0}, s.y - p.y - b.r, r);
        stop({0, 0, 1}, p.z + s.z - b.r, r), stop({0, 0, -1}, -p.z - b.r, r);
      }
    }
    const float v = dot(speed, speed) + dot(spin, spin) + dot(at, at);
    uint32_t bits;
    std::memcpy(&bits, &v, sizeof bits);
    if ((bits & 0x7F800000u) == 0x7F800000u || v > 1e9f) reset(s);
  }

 private:
  void stop(const vec3f &n, float gap, const vec3f &r) {
    if (gap >= 0) return;
    at = at - n * gap;
    const float v = dot(speed + cross(spin, r), n);
    if (v >= 0) return;
    const vec3f a = cross(r, n);
    const float j = -1.25f * v * inv(1 + dot(a, a) * (1 / SPIN));
    speed = speed + n * j, spin = spin + a * (j / SPIN);
  }

 public:
  // The picture, made in three copies one after the other: what is in the air,
  // what is seen through the glass and the water, and what is seen through the
  // surface from above. The triangles are cut where the water begins.
  static constexpr int POINTS = 164, FACES = 308, CUT = 120;
  enum Part { DRY, BEHIND_GLASS, BELOW_SURFACE, PARTS };
  struct Copy {
    g3::Vertex v[POINTS + CUT];
    float in[POINTS];  // > 0: belongs to this copy
    uint16_t index[(FACES + CUT) * 3];
    int vertices, indices;
  } copy;
  struct Point {
    vec3f at, normal, color;
  } points[POINTS];
  uint16_t faces[FACES][3];
  int pointCount, faceCount;

  void make() {
    pointCount = faceCount = 0;
    const vec3f yellow = {1.0f, 0.78f, 0.14f}, orange = {0.98f, 0.45f, 0.12f}, black = {0.07f, 0.07f, 0.08f};
    ball({0, 0, 0}, {5.4f, 3.1f, 4.1f}, 12, 7, yellow, true);
    ball({2.0f, 5.0f, 0}, {2.9f, 2.8f, 2.8f}, 10, 6, yellow, false);
    ball({4.9f, 4.5f, 0}, {1.5f, 0.55f, 1.3f}, 6, 3, orange, false);
    ball({3.95f, 5.9f, 1.45f}, {0.5f, 0.6f, 0.45f}, 5, 3, black, false);
    ball({3.95f, 5.9f, -1.45f}, {0.5f, 0.6f, 0.45f}, 5, 3, black, false);
  }

  template <class S>
  void look(const S &sim, const Uniforms &u, const vec3f &toLamp, const vec3f &up, Part part) {
    Copy &c = copy;
    const Size &s = u.size;
    const float cx = S::NX / (2 * s.x), cy = S::NY / (2 * s.y), cz = S::NZ / s.z, mm = 2 * s.x / S::NX;
    auto phi = [&](const vec3f &p) {
      return S::sample(sim.phi, lim((p.x + s.x) * cx + 0.5f, 0.5f, S::NX + 0.5f), lim((p.y + s.y) * cy + 0.5f, 0.5f, S::NY + 0.5f),
                       lim((p.z + s.z) * cz + 0.5f, 0.5f, S::NZ + 0.5f)) * mm;
    };
    for (int i = 0; i < pointCount; i++) {
      const Point &q = points[i];
      const vec3f p = at + turn.rotate(q.at - vec3f{0, KEEL, 0}), n = turn.rotate(q.normal);
      const float deep = phi(p);
      const vec3f way = unit(p - u.eye);
      // Matte: no gloss, and the light reaches softly around to the far side
      const float lamp = dot(n, toLamp) * 0.5f + 0.5f, light = 0.34f + 0.08f * n.z + 0.72f * lamp;
      const g2::Color color = packed(q.color.x * light, q.color.y * light, q.color.z * light);
      c.v[i] = {}, c.v[i].normal = {0, 0, 1}, c.v[i].color = color;
      if (part == DRY) {
        c.v[i].position = p, c.in[i] = -deep;
        continue;
      }
      float before;
      const vec3f glass = throughGlass(u, p, before);
      const float wet = phi(glass);
      if (part == BEHIND_GLASS) {
        c.v[i].position = u.eye + (glass - u.eye) * ((u.eye.z - before) * inv(u.eye.z));
        c.in[i] = std::min(deep, wet);
        continue;
      }
      // Raised by a quarter of its depth, and brought along the line of sight
      // to right before the surface
      const float d = std::max(deep, 0.0f), steep = std::max(-dot(way, up), 0.0f);
      c.v[i].position = p + up * (d * (1 - 1 / WATER)) - way * (d * (1 / WATER) * inv(std::max(steep, 0.2f)) + 0.25f - 0.02f * d);
      c.in[i] = std::min(std::min(deep, -wet), (steep - 0.2f) * 10);
    }
    cut(c);
  }

  // The share of the lamp's light it leaves to a place on a wall
  float shadow(const vec3f &p, const vec3f &toLamp) const {
    float left = 1;
    for (int m = 0; m < 2; m++) {
      const vec3f d = (m ? head : middle) - p;
      const float along = dot(d, toLamp);
      if (along < 0) continue;
      const float r = m ? 2.8f : 4.0f, off2 = dot(d, d) - along * along, soft = 1.0f + along * 0.14f;
      const float most = r + soft;
      if (off2 > most * most) continue;
      const float t = lim((root(std::max(off2, 0.0f)) - r + soft) * inv(2 * soft), 0, 1);
      left = std::min(left, t * t * (3 - 2 * t));
    }
    return left;
  }
  void place() { middle = at + turn.rotate({0, -KEEL, 0}), head = at + turn.rotate(vec3f{2.0f, 5.0f - KEEL, 0}); }

 private:
  vec3f middle, head;

  void ball(const vec3f &c, const vec3f &r, int around, int rows, const vec3f &color, bool tail) {
    const int from = pointCount;
    for (int j = 0; j <= rows; j++) {
      const bool pole = j == 0 || j == rows;
      const float b = 3.14159265f * (float)j / (float)rows;
      for (int i = 0; i < (pole ? 1 : around); i++) {
        const float a = 6.2831853f * (float)i / (float)around;
        const vec3f o = {std::sin(b) * std::cos(a), -std::cos(b), std::sin(b) * std::sin(a)};
        vec3f p = {o.x * r.x, o.y * r.y, o.z * r.z}, n = unit({o.x / r.x, o.y / r.y, o.z / r.z});
        if (tail) {
          // The back is drawn out and up to the tail, the bottom is flat
          const float t = std::max(-o.x - 0.35f, 0.0f);
          p.y += t * t * 7.0f, p.x -= t * 1.2f, p.z *= 1 - 0.6f * t;
          p.y = std::max(p.y, -2.3f);
        }
        points[pointCount++] = {c + p, n, color};
      }
    }
    auto id = [&](int j, int i) { return from + (j == 0 ? 0 : (j == rows ? 1 + around * (rows - 1) : 1 + around * (j - 1) + i % around)); };
    auto face = [&](int x, int y, int z) { faces[faceCount][0] = (uint16_t)x, faces[faceCount][1] = (uint16_t)y, faces[faceCount][2] = (uint16_t)z, faceCount++; };
    for (int j = 0; j < rows; j++)
      for (int i = 0; i < around; i++) {
        if (j > 0) face(id(j, i), id(j + 1, i), id(j, i + 1));
        if (j < rows - 1) face(id(j, i + 1), id(j + 1, i), id(j + 1, i + 1));
      }
  }

  static g2::Color between(g2::Color a, g2::Color b, int t) {
    auto mix = [t](int x, int y) { return x + (((y - x) * t) >> 8); };
    return g2::makeColor(mix(g2::colorR(a), g2::colorR(b)), mix(g2::colorG(a), g2::colorG(b)), mix(g2::colorB(a), g2::colorB(b)));
  }

  void cut(Copy &c) {
    c.vertices = pointCount, c.indices = 0;
    for (int f = 0; f < faceCount; f++) {
      const uint16_t *const t = faces[f];
      const int in = (c.in[t[0]] > 0) + (c.in[t[1]] > 0) + (c.in[t[2]] > 0);
      if (in == 0) continue;
      int corner[4], n = 0;
      if (in == 3) {
        corner[0] = t[0], corner[1] = t[1], corner[2] = t[2], n = 3;
      } else {
        if (c.vertices + 2 > POINTS + CUT) continue;
        for (int m = 0; m < 3; m++) {
          const int a = t[m], b = t[(m + 1) % 3];
          const float p = c.in[a], q = c.in[b];
          if (p > 0) corner[n++] = a;
          if ((p > 0) != (q > 0)) {
            const float s = p * inv(p - q);
            g3::Vertex &v = c.v[c.vertices];
            v = c.v[a];
            v.color = between(c.v[a].color, c.v[b].color, (int)(s * 256));
            v.position = c.v[a].position + (c.v[b].position - c.v[a].position) * s;
            corner[n++] = c.vertices++;
          }
        }
      }
      if (c.indices + 6 > (FACES + CUT) * 3) return;
      for (int m = 2; m < n; m++)
        c.index[c.indices++] = (uint16_t)corner[0], c.index[c.indices++] = (uint16_t)corner[m - 1], c.index[c.indices++] = (uint16_t)corner[m];
    }
  }
};

}  // namespace tank

#endif
