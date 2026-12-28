#ifndef CUBES_HPP
#define CUBES_HPP

// The cubes of the demo: boxes along the axes of one lattice. Only the sides
// that face the eye are put, four vertices each, in batches.

#include "core.hpp"

namespace demo {

struct Rgb {
  float r, g, b;
};
inline Rgb operator+(const Rgb &a, const Rgb &b) { return {a.r + b.r, a.g + b.g, a.b + b.b}; }
inline Rgb operator*(const Rgb &a, float k) { return {a.r * k, a.g * k, a.b * k}; }
inline Rgb operator*(const Rgb &a, const Rgb &b) { return {a.r * b.r, a.g * b.g, a.b * b.b}; }
inline Rgb mixRgb(const Rgb &a, const Rgb &b, float t) { return a * (1 - t) + b * t; }
inline g2::Color toColor(const Rgb &c) { return g2::makeColorF(clamp01(c.r), clamp01(c.g), clamp01(c.b)); }

// Vertex colors as they are, no lights
extern const g3::Material PLAIN;

class Quads {
 public:
  static constexpr int MAX = 32;
  bool init(Pool &pool);
  void begin(g3::Graphics3D &g, const vec3f &eye) { g_ = &g, eye_ = eye, n_ = 0; }
  // Counterclockwise as seen from the front
  void put(const vec3f &a, const vec3f &b, const vec3f &c, const vec3f &d, g2::Color col) {
    g3::Vertex *v = v_ + n_ * 4;
    v[0].position = a, v[1].position = b, v[2].position = c, v[3].position = d;
    v[0].color = v[1].color = v[2].color = v[3].color = col;
    if (++n_ == MAX) flush();
  }
  // With a color for the edge a-b and one for c-d
  void fade(const vec3f &a, const vec3f &b, const vec3f &c, const vec3f &d, g2::Color ab, g2::Color cd) {
    g3::Vertex *v = v_ + n_ * 4;
    v[0].position = a, v[1].position = b, v[2].position = c, v[3].position = d;
    v[0].color = v[1].color = ab, v[2].color = v[3].color = cd;
    if (++n_ == MAX) flush();
  }
  void smooth(const vec3f &a, const vec3f &b, const vec3f &c, const vec3f &d, g2::Color ca, g2::Color cb, g2::Color cc, g2::Color cd) {
    g3::Vertex *v = v_ + n_ * 4;
    v[0].position = a, v[1].position = b, v[2].position = c, v[3].position = d;
    v[0].color = ca, v[1].color = cb, v[2].color = cc, v[3].color = cd;
    if (++n_ == MAX) flush();
  }
  // A rectangle that faces +z
  void rect(float x0, float y0, float x1, float y1, float z, g2::Color col) {
    put({x0, y0, z}, {x1, y0, z}, {x1, y1, z}, {x0, y1, z}, col);
  }
  // The sides of `mask` (bits 0..5: +x -x +y -y +z -z) that face the eye;
  // half: half the length of an edge; colors: one for each of the six
  void cube(const vec3f &m, float half, uint32_t mask, const g2::Color *colors) {
    box(m, {half, half, half}, mask, colors);
  }
  void box(const vec3f &m, const vec3f &half, uint32_t mask, const g2::Color *colors);
  uint32_t facing(const vec3f &m, const vec3f &half) const {
    const float x = eye_.x - m.x, y = eye_.y - m.y, z = eye_.z - m.z;
    return (x > half.x ? 1u : 0) | (x < -half.x ? 2u : 0) | (y > half.y ? 4u : 0) | (y < -half.y ? 8u : 0) |
           (z > half.z ? 16u : 0) | (z < -half.z ? 32u : 0);
  }
  void flush();

 private:
  g3::Graphics3D *g_ = nullptr;
  g3::Vertex *v_ = nullptr;
  uint16_t *index_ = nullptr;
  vec3f eye_;
  int n_ = 0;
};

}  // namespace demo

#endif
