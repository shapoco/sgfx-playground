#ifndef MODEL_HPP
#define MODEL_HPP

// A thing and the cubes it turns into, as assets/ makes them

#include <cstdint>

namespace demo {

constexpr float MODEL_TIME = 1.0f / 120;  // the unit of t and end; 255: never

// glow, rim, amb: the light that was computed for it; kind: of its material;
// t: when it is taken; bend: how much it moves with the thumb
struct ModelVert {
  int16_t p[3];
  uint8_t glow, rim, amb, kind, t, bend;
};
struct ModelCore {
  int16_t p[3];
  uint8_t t;
};
// mask: bits 0..5: +x -x +y -y +z -z is outside; 6: special
struct ModelCell {
  uint8_t x, y, z, mask, t, end, glow, amb;
};
struct Model {
  float cell, unit, origin[3];
  int verts, tris, coreVerts, coreTris;
  const ModelVert *vert;
  const uint16_t *tri;
  const ModelCore *core;
  const uint16_t *coreTri;
  int cellCount[3];
  const ModelCell *cells[3];
};

}  // namespace demo

#endif
