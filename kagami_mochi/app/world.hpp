#ifndef KAGAMI_WORLD_HPP
#define KAGAMI_WORLD_HPP

// The box and what lies in it. Centimeters and seconds, as if the box were
// 20 cm wide: at the true size of the board a part would fall through it in
// three frames. x right, y up, z out of the glass, which is the plane z = 0.
// The measures are also in assets/ (common.py, make_parts.py, make_sanpo*.py).

#include <algorithm>
#include <cmath>

#include "shapoco/gfx3d/gfx3d.hpp"

namespace kagami {

namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;
using g3::vec3f;

constexpr float HALF = 10.0f, DEPTH = 13.0f, EYE = 36.0f;

enum Kind { SANPO, CAKE1, CAKE2, DAIDAI, KINDS };

inline float lim(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float len(const vec3f &v) { return std::sqrt(dot(v, v)); }
inline vec3f unit(const vec3f &v) { return v * (1.0f / (len(v) + 1e-9f)); }

struct Quat {
  float w = 1, x = 0, y = 0, z = 0;
  Quat operator*(const Quat &o) const {
    return {w * o.w - x * o.x - y * o.y - z * o.z, w * o.x + x * o.w + y * o.z - z * o.y, w * o.y - x * o.z + y * o.w + z * o.x,
            w * o.z + x * o.y - y * o.x + z * o.w};
  }
  Quat conjugate() const { return {w, -x, -y, -z}; }
  Quat unit() const {
    const float k = 1.0f / std::sqrt(w * w + x * x + y * y + z * z);
    return {w * k, x * k, y * k, z * k};
  }
  vec3f rotate(const vec3f &v) const {
    const vec3f q = {x, y, z}, t = cross(q, v) * 2.0f;
    return v + t * w + cross(q, t);
  }
  static Quat turn(const vec3f &axis, float angle) {
    const float l = len(axis), s = l > 1e-9f ? std::sin(angle * 0.5f) / l : 0;
    return {std::cos(angle * 0.5f), axis.x * s, axis.y * s, axis.z * s};
  }
};

struct Pose {
  vec3f at = {0, 0, 0};
  Quat turn;
  vec3f operator()(const vec3f &p) const { return at + turn.rotate(p); }
};

// Of a repeatable kind
struct Random {
  uint32_t s = 0x9E3779B9u;
  uint32_t bits() { return s ^= s << 13, s ^= s >> 17, s ^= s << 5; }
  float operator()() { return (float)(bits() >> 8) * (1.0f / 16777216); }
  float operator()(float lo, float hi) { return lo + (hi - lo) * (*this)(); }
  vec3f way() {
    vec3f v;
    do v = {(*this)(-1, 1), (*this)(-1, 1), (*this)(-1, 1)};
    while (dot(v, v) > 1 || dot(v, v) < 0.01f);
    return unit(v);
  }
};

}  // namespace kagami

#endif
