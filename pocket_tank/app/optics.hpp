#ifndef POCKET_TANK_OPTICS_HPP
#define POCKET_TANK_OPTICS_HPP

// Light in the tank: what a line of sight meets, the light on the inner walls,
// and the shaders. Millimeters; x right, y up, z out of the glass, which is
// the plane z = 0; the tank reaches down to z = -depth.

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "shapoco/gfx3d/gfx3d.hpp"
#include "shapoco/gfx3d/shader.hpp"
#include "sim.hpp"

namespace tank {

namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;
using g3::vec3f;

constexpr float WATER = 1.333f;  // refractive index

struct Size {
  float x, y, z;               // half the width, half the height, the depth
  int tilesX, tilesY, tilesZ;  // squares of the checkerboard
};

// The inner walls, and the glass seen from inside
enum Wall { LEFT, RIGHT, BOTTOM, TOP, BACK, WALLS, GLASS = WALLS };

constexpr int MAP = 24;  // texels of the light on a wall, each way
struct LightMap {
  float v[WALLS][MAP][MAP];
};

// The place (a, b), each 0..1, on a wall
inline vec3f onWall(const Size &s, int wall, float a, float b) {
  switch (wall) {
    case LEFT: return {-s.x, (2 * b - 1) * s.y, -a * s.z};
    case RIGHT: return {s.x, (2 * b - 1) * s.y, -a * s.z};
    case BOTTOM: return {(2 * a - 1) * s.x, -s.y, -b * s.z};
    case TOP: return {(2 * a - 1) * s.x, s.y, -b * s.z};
    default: return {(2 * a - 1) * s.x, (2 * b - 1) * s.y, -s.z};
  }
}

// Where a line meets the walls
struct Hit {
  int wall;
  float a, b;  // the place on the wall, in squares
  float light;
};

// What the shaders read; one per frame that is drawn
struct Uniforms {
  Size size;
  vec3f eye;
  float mmPerPixel, left, top;  // from pixels to the plane of the glass
  float depthK, depthC;         // from the depth of the renderer: distance = K / (C - z)
  float viewScale;              // millimeters per unit of that distance
  float viewOrigin;             // the distance of the glass
  float invTileX, invTileY, invTileZ;
  float mapX, mapY, mapZ;  // texels per square
  const LightMap *light;
};

// The underside of the surface is drawn where the glass makes it appear, in a
// thin layer before the glass that keeps the order of the true depths
constexpr float LAYER = 2.0f, LAYER_FROM = 0.3f;
// Directions go through the texture coordinates in this unit
constexpr float DIR_UNIT = 64.0f;

// The shaders. SURFACE and UNDERSIDE follow the bent line of sight from every
// 16th pixel to the wall it meets; QUICK takes the place on the wall and its
// light from the vertices, for triangles whose corners all see the same wall.
// PLAIN shows the colors of the vertices.
enum Seen { AIR, THROUGH_GLASS, SURFACE, UNDERSIDE, QUICK, PLAIN, SHADERS };

inline vec3f unit(const vec3f &v) { return v * inv(root(dot(v, v)) + 1e-12f); }

inline g2::Color packed(float r, float g, float b) {
  auto byte = [](float v) { return (int)(lim(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
  return g2::makeColor(byte(r), byte(g), byte(b));
}

// Where on the glass the light of a point in the water leaves towards the eye,
// and how far before the glass the point is drawn, in the thin layer
inline vec3f throughGlass(const Uniforms &u, const vec3f &p, float &before) {
  const float depth = std::max(-p.z, 0.0f);
  const float dx = p.x - u.eye.x, dy = p.y - u.eye.y, all = root(dx * dx + dy * dy) + 1e-6f;
  float r = all * u.eye.z * inv(u.eye.z + depth * (1 / WATER));
  for (int m = 0; m < 2; m++) {
    const float sine2 = r * r * inv(r * r + u.eye.z * u.eye.z) * (1 / (WATER * WATER));
    r = all - depth * root(sine2 * inv(1 - sine2));
  }
  before = LAYER_FROM + LAYER * (1 - depth * inv(u.size.z));
  const float k = r * inv(all);
  return {u.eye.x + dx * k, u.eye.y + dy * k, 0};
}

void bakeLight(LightMap &map, const Size &size, const vec3f &toLamp);
void setSize(Uniforms &u, const Size &size);
Hit trace(const Uniforms &u, const vec3f &p, const vec3f &way);
// Of the room, seen through the glass from inside
float roomTowards(const vec3f &way, const vec3f &toLamp);
void initShaders();
// What QUICK wants of a vertex that sees `h`
void quickVertex(g3::Vertex &v, const Hit &h, float keep, float add);
g3::Shader shaderFor(Seen seen, const Uniforms *u);

}  // namespace tank

#endif
