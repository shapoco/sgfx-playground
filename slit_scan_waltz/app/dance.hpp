#ifndef DANCE_HPP
#define DANCE_HPP

// Two artist's mannequins waltzing: the shapes of their parts, and the dance as
// a table of key poses in the flash (model/keys.cpp, made by
// assets/choreography.cpp). The renderer asks for the pose of any moment, dozens
// of different moments per frame.

#include <cstddef>
#include <cstdint>

#include "shapoco/gfx3d/math3d.hpp"

namespace dance {

using shapoco::gfx3d::vec3f;

// --- The shape of the parts: bodies of revolution turned on a lathe -------

constexpr int STATIONS_MAX = 9;
constexpr int SEGMENTS_MAX = 14;

struct Shape {
  int stations;
  int segments;             // around
  float s[STATIONS_MAX];    // along the axis, in metres from the origin
  float r[STATIONS_MAX];    // radius there
  float kx, kz;             // cross-section: an ellipse with these factors
  // Derived by init()
  float nr[STATIONS_MAX], na[STATIONS_MAX];  // normal: radial and axial share
  float cx[SEGMENTS_MAX + 1], cz[SEGMENTS_MAX + 1];  // the section's outline
  float nx[SEGMENTS_MAX + 1], nz[SEGMENTS_MAX + 1];  // and its normals
  float length, rMax;
};

enum PartId {
  HEAD, NECK, CHEST, WAIST, PELVIS,
  SHOULDER_L, UPPER_ARM_L, ELBOW_L, FOREARM_L, HAND_L,
  SHOULDER_R, UPPER_ARM_R, ELBOW_R, FOREARM_R, HAND_R,
  HIP_L, THIGH_L, KNEE_L, SHIN_L, FOOT_L,
  HIP_R, THIGH_R, KNEE_R, SHIN_R, FOOT_R,
  PARTS_PER_FIGURE
};
constexpr int FIGURES = 2;
constexpr int PARTS = PARTS_PER_FIGURE * FIGURES;

// The parts that move on their own. The balls of the joints share the pose of the
// limb that begins at them.
enum PoseId {
  POSE_HEAD, POSE_NECK, POSE_CHEST, POSE_WAIST, POSE_PELVIS,
  POSE_UPPER_ARM_L, POSE_FOREARM_L, POSE_HAND_L,
  POSE_UPPER_ARM_R, POSE_FOREARM_R, POSE_HAND_R,
  POSE_THIGH_L, POSE_SHIN_L, POSE_FOOT_L,
  POSE_THIGH_R, POSE_SHIN_R, POSE_FOOT_R,
  POSES_PER_FIGURE
};
constexpr int POSES = POSES_PER_FIGURE * FIGURES;
extern const uint8_t POSE_OF_PART[PARTS_PER_FIGURE];

// Where a part is: the origin and two unit vectors of its frame, the axis
// and the side (the third is their cross product), in fixed point
struct Pose {
  int16_t o[3], axis[3], side[3];
};
constexpr float ORIGIN_ONE = 8192;  // a metre
constexpr float AXIS_ONE = 16384;   // the length of a unit vector

struct Key {
  Pose poses[POSES];
};

inline vec3f unpack(const int16_t *v, float scale) {
  return {(float)v[0] * scale, (float)v[1] * scale, (float)v[2] * scale};
}
// Between two keys, w: the weight of the second
inline vec3f unpack(const int16_t *a, const int16_t *b, float w, float scale) {
  const float u = (1 - w) * scale;
  w *= scale;
  return {(float)a[0] * u + (float)b[0] * w, (float)a[1] * u + (float)b[1] * w, (float)a[2] * u + (float)b[2] * w};
}

// Spheres that stand in for the bodies when the floor's shadow is computed: on
// the line between the origins of two poses, or along the axis of the first
constexpr int BLOBS_PER_FIGURE = 15;
constexpr int BLOBS = BLOBS_PER_FIGURE * FIGURES;
struct Blob {
  uint8_t from, to;
  float t, along;
  float radius;
};

constexpr float SCALE[FIGURES] = {1.0f, 0.94f};  // the lady is smaller

constexpr float BEAT = 0.6f;              // seconds (100 bpm: a slow waltz)
constexpr float TURN = 6 * BEAT;          // the couple turns once in two bars
constexpr int TURNS = 4;
constexpr float LOOP = TURN * TURNS;      // the dance repeats after this
constexpr int KEYS_PER_TURN = 108;
constexpr int KEYS = KEYS_PER_TURN * TURNS;
constexpr float KEY_RATE = KEYS / LOOP;   // keys per second

extern Shape shapes[PARTS];
extern Blob blobs[BLOBS];
extern const Key keys[KEYS + 1];  // the last is equal to the first

// Fills the shapes and the blobs
void init();

}  // namespace dance

#endif
