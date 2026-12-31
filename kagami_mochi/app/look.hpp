#ifndef KAGAMI_LOOK_HPP
#define KAGAMI_LOOK_HPP

// The picture of the box and of the parts in it. The light of the empty box
// was computed beforehand (assets/make_room.py): the walls as a picture, the
// space between them as the light from 6 directions at 7 x 7 x 5 places. What
// the parts take from each other and from the walls is added here: each part
// is a heap of balls for that, and a ball hides so much of the light as it
// covers of the view.

#include "world.hpp"
#include "shapoco/gfx3d/shader.hpp"

namespace kagami {

// Of the walls, by the parts; squares of half a centimeter
struct Shadows {
  static constexpr int LONG = 40, SHORT = 26;
  uint8_t back[LONG][LONG];         // [y][x]
  uint8_t sides[2][LONG][SHORT];    // left, right: [y][depth]
  uint8_t floors[2][SHORT][LONG];   // bottom, top: [depth][x]
  // The same as the screen sees it, at every 4th pixel: 0..65535
  static constexpr int KNOTS = 121;
  uint16_t seen[KNOTS][KNOTS];
};

// A part as it is drawn in one frame
struct Dressed {
  static constexpr int VERTICES = 1300, TRIANGLES = 1200;
  g3::Vertex v[VERTICES];
  uint16_t index[TRIANGLES * 3];  // of the triangles that face the eye
  int indices;
};

class Look {
 public:
  void init();
  void cast(Shadows &s, const Pose (&poses)[KINDS]);
  // After cast(): the vertices of a part in the box, lit
  void dress(int part, const Pose (&poses)[KINDS], float gain, Dressed &out);
  int vertices(int part) const { return meshes_[part].vertices; }
  const g3::Material &material(int part) const { return materials_[part]; }

 private:
  struct FileVertex {
    vec3f at, normal, tangent;
    float hand;
    g3::vec2f uv;
  };
  struct Plane {
    vec3f n;
    float d;
  };
  struct Mesh {
    const Plane *planes;
    const FileVertex *v;
    const uint16_t *index;
    int vertices, triangles;
  } meshes_[KINDS];
  struct Ball {
    vec3f at;
    float r;
  };
  static constexpr int BALLS = 48;
  Ball balls_[BALLS];
  int first_[KINDS + 1];
  vec3f light(const vec3f &p, const vec3f &n) const;
  g3::Shader shaders_[KINDS];
  g3::Material materials_[KINDS];
};

// Pixels [x0, x1) of a row of the box without the parts, into out (pixel x0
// first; RGB565, bytes swapped)
void paintRoom(uint16_t *out, int y, int x0, int x1, const Shadows &s);

// For smooth gradients in 5 and 6 bits: 0..15 by row and column
extern const uint8_t DITHER[4][4];

}  // namespace kagami

#endif
