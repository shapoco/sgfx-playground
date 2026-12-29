#ifndef VIGIL_SCENE_HPP
#define VIGIL_SCENE_HPP

// What the parts of the demo share: the view, small math, the random numbers.
// Meters, y up; the altar is at -z. A character faces +z at yaw 0.

#include <cmath>
#include <cstdint>

#include "config.hpp"
#include "shapoco/gfx3d/gfx3d.hpp"
#include "shapoco/gfx3d/rig.hpp"

#ifndef VIGIL_QUALITY
#define VIGIL_QUALITY 1  // 0: CYD, 1: CoreS3 and RP2350, 2: CoreP4X
#endif

namespace vigil {

namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;
using g3::cross;
using g3::dot;
using g3::length;
using g3::lerp;
using g3::mat4f;
using g3::normalize;
using g3::vec3f;

constexpr float PI = 3.14159265f;
constexpr float HALF_X = 5.0f, HALF_Z = 9.0f;  // the chapel's floor
constexpr vec3f SUN = {-0.8071f, -0.5765f, -0.1268f};

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float smooth(float a, float b, float x) {
  const float t = clampf((x - a) / (b - a), 0, 1);
  return t * t * (3 - 2 * t);
}
inline float wrapAngle(float a) {
  while (a > PI) a -= 2 * PI;
  while (a < -PI) a += 2 * PI;
  return a;
}
inline vec3f flat(const vec3f &v) { return {v.x, 0, v.z}; }
inline vec3f heading(float yaw) { return {std::sin(yaw), 0, std::cos(yaw)}; }
inline float yawOf(const vec3f &d) { return std::atan2(d.x, d.z); }

struct Random {
  uint32_t s;
  uint32_t next() {
    s ^= s << 13, s ^= s >> 17, s ^= s << 5;
    return s;
  }
  float unit() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }
  float range(float a, float b) { return a + (b - a) * unit(); }
  bool chance(float p) { return unit() < p; }
};

struct View {
  vec3f eye, forward, right, up;
  float tanX, tanY;  // of half the angles of view
  float zNear;

  void set(const vec3f &from, const vec3f &at, float roll, float fovY, float aspect);
  // A sphere: false when none of it is in the picture. depth: of its center
  bool sees(const vec3f &c, float r, float &depth) const;
  float depthOf(const vec3f &p) const { return dot(p - eye, forward); }
};

// A polygon of up to 8 points, cut at the near plane (the renderer drops
// triangles that cross it) and put with the material
struct Corner {
  vec3f p;
  float u, v;
  uint32_t color;
};
void putPolygon(g3::Graphics3D &g, const View &view, const Corner *c, int n, const g3::Material &m);

namespace chapel {
void put(g3::Graphics3D &g, const View &view);                   // opaque, unlit
void putLight(g3::Graphics3D &g, const View &view, float time);  // the beams, the dust
float sunAt(const vec3f &p);                                     // 0..1: how much a beam lights p
}  // namespace chapel

}  // namespace vigil

#endif
