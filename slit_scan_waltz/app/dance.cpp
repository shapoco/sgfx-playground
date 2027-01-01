#include "dance.hpp"

#include <algorithm>
#include <cmath>

#include "config.hpp"

namespace dance {

Shape shapes[PARTS];
Blob blobs[BLOBS];

namespace {

constexpr float PI = 3.14159265f;

struct Profile {
  int n;
  float s[STATIONS_MAX], r[STATIONS_MAX];
  float kx, kz;
  int segments;
};

Profile ball(float r, int segments = 8) {
  Profile p = {5, {}, {}, 1, 1, segments};
  for (int i = 0; i < 5; i++) {
    const float a = PI * (float)i / 4;
    p.s[i] = -r * std::cos(a);
    p.r[i] = std::max(0.0005f, r * std::sin(a));
  }
  return p;
}

Profile profileOf(int part, bool lady) {
  const float w = lady ? 0.90f : 1.0f;  // slimmer shoulders, limbs
  switch (part) {
    case HEAD:
      return {9, {0, 0.012f, 0.045f, 0.09f, 0.135f, 0.175f, 0.21f, 0.232f, 0.24f},
              {0.001f, 0.032f, 0.060f, 0.080f, 0.092f, 0.093f, 0.074f, 0.040f, 0.001f}, 0.86f, 1.0f, 12};
    case NECK:
      return {4, {-0.02f, 0.01f, 0.07f, 0.11f}, {0.050f, 0.043f, 0.038f, 0.040f}, w, w, 8};
    case CHEST:
      // From the waist up to the shoulders
      return lady ? Profile{9, {0, 0.02f, 0.07f, 0.13f, 0.19f, 0.25f, 0.30f, 0.335f, 0.35f},
                            {0.02f, 0.078f, 0.102f, 0.128f, 0.146f, 0.146f, 0.128f, 0.08f, 0.02f}, 1.02f, 0.76f, 12}
                  : Profile{9, {0, 0.02f, 0.07f, 0.13f, 0.19f, 0.25f, 0.30f, 0.335f, 0.35f},
                            {0.02f, 0.090f, 0.118f, 0.140f, 0.160f, 0.168f, 0.150f, 0.09f, 0.02f}, 1.08f, 0.72f, 12};
    case WAIST: return ball(lady ? 0.070f : 0.080f, 10);
    case PELVIS:
      return {8, {-0.09f, -0.075f, -0.04f, 0.0f, 0.045f, 0.085f, 0.105f, 0.115f},
              {0.03f, 0.085f, 0.128f, 0.140f, 0.126f, 0.098f, 0.07f, 0.02f}, lady ? 1.08f : 1.02f, 0.80f, 12};
    case SHOULDER_L: case SHOULDER_R: return ball(0.052f * w);
    case ELBOW_L: case ELBOW_R: return ball(0.036f * w, 8);
    case HIP_L: case HIP_R: return ball(0.066f, 10);
    case KNEE_L: case KNEE_R: return ball(0.046f * w);
    case UPPER_ARM_L: case UPPER_ARM_R:
      return {7, {0.03f, 0.045f, 0.09f, 0.15f, 0.21f, 0.25f, 0.262f},
              {0.02f, 0.038f, 0.046f, 0.043f, 0.035f, 0.029f, 0.012f}, w, w, 8};
    case FOREARM_L: case FOREARM_R:
      return {7, {0.018f, 0.03f, 0.075f, 0.13f, 0.19f, 0.235f, 0.25f},
              {0.012f, 0.031f, 0.039f, 0.034f, 0.026f, 0.021f, 0.010f}, w, w, 8};
    case HAND_L: case HAND_R:
      return {7, {0.0f, 0.015f, 0.04f, 0.075f, 0.11f, 0.145f, 0.16f},
              {0.010f, 0.022f, 0.034f, 0.040f, 0.033f, 0.019f, 0.003f}, 1.0f, 0.48f, 8};
    case THIGH_L: case THIGH_R:
      return {7, {0.03f, 0.05f, 0.11f, 0.20f, 0.30f, 0.37f, 0.39f},
              {0.03f, 0.062f, 0.078f, 0.072f, 0.055f, 0.044f, 0.018f}, lady ? 0.97f : 1.0f, 1.0f, 10};
    case SHIN_L: case SHIN_R:
      return {7, {0.022f, 0.038f, 0.10f, 0.18f, 0.28f, 0.37f, 0.395f},
              {0.016f, 0.042f, 0.055f, 0.050f, 0.034f, 0.027f, 0.012f}, w, w, 8};
    default:  // FOOT: the axis runs from the heel to the toes
      return {8, {-0.065f, -0.055f, -0.02f, 0.03f, 0.09f, 0.14f, 0.175f, 0.185f},
              {0.006f, 0.028f, 0.041f, 0.043f, 0.042f, 0.036f, 0.018f, 0.003f}, 1.0f, 0.78f, 8};
  }
}

void initShape(Shape &sh, const Profile &p, float scale) {
  // Fewer sides where a limb is only some pixels wide
  const int segments = app::FINE_SHAPES ? p.segments : std::max(6, p.segments * 2 / 3 / 2 * 2);
  sh.stations = p.n;
  sh.segments = segments;
  sh.kx = p.kx;
  sh.kz = p.kz;
  sh.rMax = 0;
  for (int i = 0; i < p.n; i++) {
    sh.s[i] = p.s[i] * scale;
    sh.r[i] = p.r[i] * scale;
    sh.rMax = std::max(sh.rMax, sh.r[i] * std::max(p.kx, p.kz));
    const int a = std::max(0, i - 1), b = std::min(p.n - 1, i + 1);
    const float ds = p.s[b] - p.s[a], dr = p.r[b] - p.r[a];
    const float l = 1.0f / std::sqrt(ds * ds + dr * dr);
    sh.nr[i] = ds * l;
    sh.na[i] = -dr * l;
  }
  // The very ends are round: their normals follow the axis
  sh.nr[0] = 0.25f, sh.na[0] = -0.97f;
  sh.nr[p.n - 1] = 0.25f, sh.na[p.n - 1] = 0.97f;
  sh.length = sh.s[p.n - 1] - sh.s[0];
  for (int i = 0; i <= segments; i++) {
    const float a = 2 * PI * (float)(i % segments) / (float)segments;
    const float c = std::cos(a), s = std::sin(a);
    sh.cx[i] = c * p.kx;
    sh.cz[i] = s * p.kz;
    const float nx = c / p.kx, nz = s / p.kz, l = 1.0f / std::sqrt(nx * nx + nz * nz);
    sh.nx[i] = nx * l;
    sh.nz[i] = nz * l;
  }
}

}  // namespace

const uint8_t POSE_OF_PART[PARTS_PER_FIGURE] = {
    POSE_HEAD,       POSE_NECK,       POSE_CHEST,     POSE_WAIST,     POSE_PELVIS,  //
    POSE_UPPER_ARM_L, POSE_UPPER_ARM_L, POSE_FOREARM_L, POSE_FOREARM_L, POSE_HAND_L,
    POSE_UPPER_ARM_R, POSE_UPPER_ARM_R, POSE_FOREARM_R, POSE_FOREARM_R, POSE_HAND_R,
    POSE_THIGH_L,    POSE_THIGH_L,    POSE_SHIN_L,    POSE_SHIN_L,    POSE_FOOT_L,
    POSE_THIGH_R,    POSE_THIGH_R,    POSE_SHIN_R,    POSE_SHIN_R,    POSE_FOOT_R,
};

void init() {
  for (int f = 0; f < FIGURES; f++) {
    for (int i = 0; i < PARTS_PER_FIGURE; i++) {
      initShape(shapes[f * PARTS_PER_FIGURE + i], profileOf(i, f == 1), SCALE[f]);
    }
    const float k = SCALE[f];
    const auto pose = [&](int i) { return (uint8_t)(f * POSES_PER_FIGURE + i); };
    Blob *b = blobs + f * BLOBS_PER_FIGURE;
    *b++ = {pose(POSE_HEAD), pose(POSE_HEAD), 0, 0.12f * k, 0.10f};
    *b++ = {pose(POSE_CHEST), pose(POSE_CHEST), 0, 0.18f * k, 0.17f};
    *b++ = {pose(POSE_PELVIS), pose(POSE_PELVIS), 0, 0, 0.15f};
    for (int i = 0; i < 2; i++) {
      const int arm = i ? POSE_UPPER_ARM_R : POSE_UPPER_ARM_L, leg = i ? POSE_THIGH_R : POSE_THIGH_L;
      const uint8_t shoulder = pose(arm), elbow = pose(arm + 1), wrist = pose(arm + 2);
      const uint8_t hip = pose(leg), knee = pose(leg + 1), ankle = pose(leg + 2);
      *b++ = {shoulder, wrist, 0.3f, 0, 0.07f};
      *b++ = {elbow, wrist, 0.6f, 0, 0.06f};
      *b++ = {hip, knee, 0.55f, 0, 0.09f};
      *b++ = {knee, ankle, 0.35f, 0, 0.07f};
      *b++ = {knee, ankle, 0.85f, 0, 0.055f};
      *b++ = {ankle, ankle, 0, 0.05f * k, 0.075f};
    }
  }
}

}  // namespace dance
