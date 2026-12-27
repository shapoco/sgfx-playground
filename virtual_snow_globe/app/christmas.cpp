// Christmas Eve virtual vignette for the M5Stack CoreP4X (480x480).
//
// A snow-covered diorama -- a brick house with a snowy roof and warm
// windows, a snowman with a red shovel, and an illuminated Christmas
// tree -- sits behind the screen as if in a box: the screen is 10 m
// wide in diorama coordinates, the ground lies 1.5 m behind the
// screen plane, and the roof and tree top rise in front of it, so
// the scene pops out of the display. The model is made in Blender
// (assets/make_diorama_blender.py -> assets/out/diorama.glb -> gltf2cpp
// -> app/model/diorama_model.hpp); falling snow (lit warm as it
// passes the windows), the tree lights, window glow and chimney
// smoke are dynamic billboard quads built here each frame.
//
// Pose: the attitude is estimated from the IMU with the same
// complementary filter as shapoco/xiamocon's imu_demo -- gyroscope
// integration plus a slow tilt correction towards the accelerometer's
// gravity direction. The viewer's eye is fixed in the world; each
// frame it is transformed into display-local coordinates with the
// conjugate attitude, and the scene is projected through the screen
// rectangle (an off-axis projection), so tilting the device looks
// like moving your head around a real diorama. ShapoGFX has no
// arbitrary-projection setter, so the off-axis projection is folded
// into the model matrix as a shear that is exactly equivalent under
// the standard perspective projection (see buildScene()).
//
// Diorama coordinates (metres): X right, Y towards the top of the
// screen, Z out of the screen. Screen plane z = 0, x/y in [-5, 5];
// ground z = -1.5, extending to +/-11 m and darkening past the
// screen rectangle (baked into its vertex colours in Blender).
//
// draw() runs per strip on both cores and only reads what update()
// built. Two scenes alternate (hooks.present) so building the next
// frame overlaps drawing the current one; everything draw() reads
// that update() rewrites is double-buffered the same way.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "app.hpp"
#include "model/diorama_model.hpp"
#include "pointer_events.hpp"
#include "shapoco/gfx3d/gfx3d.hpp"

namespace app {
namespace {

namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;
using g3::vec3f;

constexpr float PI = 3.14159265358979f;
constexpr float DEG = PI / 180.0f;

// The screen in diorama metres, and the virtual camera distance of
// the equivalent standard projection (see buildScene()).
constexpr float SCREEN_HALF_M = 5.0f;
constexpr float CAM_D = 12.0f;
// The viewer's eye in world coordinates, relative to the screen
// centre in the reference pose (board flat, screen up): a little
// towards the bottom edge and 14.5 m out, as if peering in.
vec3f eyeWorld = {0.0f, -11.0f, 12.6f};

float clampf(float v, float lo, float hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}
float lerpf(float a, float b, float t) { return a + (b - a) * t; }
vec3f vadd(const vec3f &a, const vec3f &b) {
  return {a.x + b.x, a.y + b.y, a.z + b.z};
}
vec3f vscale(const vec3f &a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float vdot(const vec3f &a, const vec3f &b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}
vec3f vcross(const vec3f &a, const vec3f &b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
          a.x * b.y - a.y * b.x};
}
float vlen(const vec3f &a) { return std::sqrt(vdot(a, a)); }
vec3f vunit(const vec3f &a) {
  const float l = vlen(a);
  return l > 1e-9f ? vscale(a, 1.0f / l) : vec3f{0, 0, 1};
}

// ------------------------------------------------------------- attitude
struct Quat {
  float w = 1, x = 0, y = 0, z = 0;
  Quat operator*(const Quat &o) const {
    return {w * o.w - x * o.x - y * o.y - z * o.z,
            w * o.x + x * o.w + y * o.z - z * o.y,
            w * o.y - x * o.z + y * o.w + z * o.x,
            w * o.z + x * o.y - y * o.x + z * o.w};
  }
  Quat conjugate() const { return {w, -x, -y, -z}; }
  Quat normalized() const {
    const float l = std::sqrt(w * w + x * x + y * y + z * z);
    return l > 1e-9f ? Quat{w / l, x / l, y / l, z / l} : Quat{};
  }
  vec3f rotate(const vec3f &v) const {
    const vec3f qv{x, y, z};
    const vec3f t = vscale(vcross(qv, v), 2.0f);
    return vadd(vadd(v, vscale(t, w)), vcross(qv, t));
  }
  static Quat axisAngle(const vec3f &axis, float angle) {
    const vec3f a = vunit(axis);
    const float s = std::sin(angle * 0.5f);
    return {std::cos(angle * 0.5f), a.x * s, a.y * s, a.z * s};
  }
};

// Attitude of the device: rotates device-local vectors to the world
// (reference) frame. Identity = board flat, screen up, top edge away
// from the viewer -- the pose the eye position above assumes.
Quat attitude;
Quat attitudeSmooth;  // lightly smoothed copy for the eye transform
bool attitudeInit = false;
bool manualPose = false;  // `pose` command (preview): ignore the IMU
float imuFlip[3] = {1, 1, 1};
float imuGain = 1.0f;  // scales the tilt response of the eye
vec3f gyroBias = {};   // deg/s, learned while still
float stillTime = 0;
ImuSample lastImu = {false, -1, {0, 0, 1}, {0, 0, 0}};
vec3f eyeLocal = eyeWorld;

// Re-define the reference pose from the accelerometer alone: the
// smallest rotation that brings the measured up direction to world
// +Z. Yaw around gravity cannot be observed without a magnetometer,
// so this is also the drift reset (tap).
void resetAttitude() {
  if (lastImu.valid) {
    vec3f a = {lastImu.accel[0] * imuFlip[0], lastImu.accel[1] * imuFlip[1],
               lastImu.accel[2] * imuFlip[2]};
    if (vlen(a) > 0.5f) {
      a = vunit(a);
      const vec3f axis = vcross(a, {0, 0, 1});
      const float s = vlen(axis);
      const float c = clampf(a.z, -1.0f, 1.0f);
      attitude = s > 1e-6f ? Quat::axisAngle(axis, std::atan2(s, c))
                           : Quat{};
    } else {
      attitude = Quat{};
    }
  } else {
    attitude = Quat{};
  }
  attitudeSmooth = attitude;
  attitudeInit = true;
  std::printf("christmas: pose reset\n");
}

void updateAttitude(const Frame &frame) {
  if (frame.imu.valid) lastImu = frame.imu;
  if (manualPose) return;
  if (!attitudeInit) resetAttitude();
  const float dt = clampf(frame.dt, 0.0f, 0.1f);
  if (!frame.imu.valid || dt <= 0) return;

  vec3f accel = {frame.imu.accel[0] * imuFlip[0],
                 frame.imu.accel[1] * imuFlip[1],
                 frame.imu.accel[2] * imuFlip[2]};
  vec3f gyro = {frame.imu.gyro[0] * imuFlip[0],
                frame.imu.gyro[1] * imuFlip[1],
                frame.imu.gyro[2] * imuFlip[2]};

  // Learn the gyro bias while the board is still (also the yaw-drift
  // defence: there is no magnetometer to correct yaw absolutely).
  const float aLen = vlen(accel);
  if (vlen(gyro) < 3.0f && aLen > 0.92f && aLen < 1.08f) {
    stillTime += dt;
    if (stillTime > 0.4f) {
      const float k = 1.0f - std::exp(-dt / 1.5f);
      gyroBias = vadd(gyroBias, vscale(vadd(gyro, vscale(gyroBias, -1)), k));
    }
  } else {
    stillTime = 0;
  }
  gyro = vadd(gyro, vscale(gyroBias, -1));

  // Gyroscope integration (small-angle quaternion, as in imu_demo).
  const float half = dt * 0.5f * DEG;
  const Quat qGyro{1.0f, gyro.x * half, gyro.y * half, gyro.z * half};
  attitude = (attitude * qGyro).normalized();

  // Tilt correction towards the accelerometer's up direction. The
  // reference demo uses a fixed 0.02 per sample; here the gain is a
  // time constant so it does not depend on the frame rate.
  if (aLen > 0.85f && aLen < 1.15f) {
    const vec3f aMeas = vscale(accel, 1.0f / aLen);
    const vec3f gBody = attitude.conjugate().rotate({0, 0, 1});
    const vec3f cross = vcross(aMeas, gBody);
    const float crossLen = vlen(cross);
    if (crossLen > 1e-6f) {
      const float err = std::atan2(crossLen, vdot(aMeas, gBody));
      const float alpha = 1.0f - std::exp(-dt / 0.7f);
      const Quat qCorr = Quat::axisAngle(cross, err * alpha);
      // The axis is in device coordinates: multiplied from the right, like
      // the gyro's step
      attitude = (attitude * qCorr).normalized();
    }
  }

  // Light smoothing for display (jitter), short enough not to lag.
  const float k = 1.0f - std::exp(-dt / 0.045f);
  Quat s = attitudeSmooth;
  if (s.w * attitude.w + s.x * attitude.x + s.y * attitude.y +
          s.z * attitude.z <
      0) {
    s = {-s.w, -s.x, -s.y, -s.z};
  }
  attitudeSmooth = Quat{lerpf(s.w, attitude.w, k), lerpf(s.x, attitude.x, k),
                        lerpf(s.y, attitude.y, k), lerpf(s.z, attitude.z, k)}
                       .normalized();
}

// The eye in display-local coordinates, with the tilt response
// scaled by imuGain and clamped so extreme poses stay sane.
vec3f computeEyeLocal() {
  vec3f e = attitudeSmooth.conjugate().rotate(eyeWorld);
  if (imuGain != 1.0f) {
    e = vadd(eyeWorld, vscale(vadd(e, vscale(eyeWorld, -1)), imuGain));
  }
  e.x = clampf(e.x, -13.0f, 13.0f);
  e.y = clampf(e.y, -13.0f, 13.0f);
  e.z = clampf(e.z, 5.0f, 22.0f);
  return e;
}

// ------------------------------------------------------- dynamic quads
// Soft round sprite texture for snow, lights and glows (ARGB4444).
constexpr int DOT_TEX = 32;
uint16_t dotData[DOT_TEX * DOT_TEX];
g2::Texture dotTex;

void initDotTexture() {
  for (int y = 0; y < DOT_TEX; y++) {
    for (int x = 0; x < DOT_TEX; x++) {
      const float dx = (x + 0.5f) / DOT_TEX * 2 - 1;
      const float dy = (y + 0.5f) / DOT_TEX * 2 - 1;
      const float d2 = dx * dx + dy * dy;
      float a = d2 >= 1 ? 0 : (1 - d2) * (1 - d2);
      const int alpha = (int)(a * 15 + 0.5f);
      dotData[y * DOT_TEX + x] =
          (uint16_t)((alpha << 12) | (15 << 8) | (15 << 4) | 15);
    }
  }
  dotTex = {g2::PixelFormat::ARGB4444, DOT_TEX, DOT_TEX, DOT_TEX * 2,
            dotData};
}

constexpr int SNOW_MAX = 260;
constexpr int LIGHTS = 56;
constexpr int GLOW_QUADS = 20;  // window glow, pool, star, smoke
constexpr int DYN_QUADS = SNOW_MAX + LIGHTS + GLOW_QUADS;
g3::Vertex dynVerts[2][DYN_QUADS * 4];
uint16_t dynIndices[DYN_QUADS * 6];
int dynQuadCount[2] = {0, 0};

int snowCount = 200;
bool lightsOn = true;
bool lightsBlink = true;

struct Rgb {
  float r, g, b;
};
g2::Color packRgb(const Rgb &c) {
  return g2::makeColor((int)(clampf(c.r, 0, 1) * 255),
                       (int)(clampf(c.g, 0, 1) * 255),
                       (int)(clampf(c.b, 0, 1) * 255));
}

// Deterministic per-particle pseudo-random in [0, 1).
float hash01(int i, int salt) {
  uint32_t h = (uint32_t)(i * 2654435761u + salt * 40503u + 0x9e3779b9u);
  h ^= h >> 13;
  h *= 0x5bd1e995u;
  h ^= h >> 15;
  return (h & 0xffffff) / 16777216.0f;
}

// One billboard quad parallel to the screen plane (the vignette's
// window), centred at c with half-size hs, in diorama coordinates.
int putQuad(g3::Vertex *verts, int quad, const vec3f &c, float hs,
            const Rgb &col) {
  g3::Vertex *v = verts + quad * 4;
  const g2::Color packed = packRgb(col);
  const float dx[4] = {-hs, hs, hs, -hs};
  const float dy[4] = {-hs, -hs, hs, hs};
  const float u[4] = {0, 1, 1, 0};
  const float w[4] = {1, 1, 0, 0};
  for (int i = 0; i < 4; i++) {
    v[i].position = {c.x + dx[i], c.y + dy[i], c.z};
    v[i].normal = {0, 0, 1};
    v[i].uv = {u[i], w[i]};
    v[i].color = packed;
  }
  return quad + 1;
}

// Window centres (diorama metres) for the snow lighting.
constexpr vec3f WINDOWS[3] = {
    {-2.40f, -1.12f, -0.05f},  // front left
    {0.60f, -1.12f, -0.05f},   // front right
    {-0.85f, -1.15f, 1.68f},  // dormer
};

int buildDynamicQuads(int scene, float now) {
  g3::Vertex *verts = dynVerts[scene];
  int quad = 0;
  // Snow falls along world down, expressed in device coordinates,
  // so tilting the board slants the snowfall a little.
  const vec3f upDevice = attitudeSmooth.conjugate().rotate({0, 0, 1});
  for (int i = 0; i < snowCount; i++) {
    const float bx = -6.8f + 13.6f * hash01(i, 1);
    const float by = -5.8f + 10.6f * hash01(i, 2);
    const float speed = 0.55f + 0.55f * hash01(i, 3);
    const float phase = hash01(i, 4);
    const float fallH = 5.9f;  // z from 4.4 down to the ground
    const float fallen = std::fmod(now * speed + phase * fallH, fallH);
    vec3f p{bx + 0.20f * std::sin(now * 0.7f + phase * 17.0f) -
                upDevice.x * fallen * 0.30f,
            by + 0.12f * std::cos(now * 0.55f + phase * 23.0f) -
                upDevice.y * fallen * 0.30f,
            4.4f - fallen};
    // Warm where the window light catches it (in front of the house),
    // dim blue-white elsewhere.
    float warm = 0;
    if (p.y < 0.4f) {
      for (const vec3f &wpos : WINDOWS) {
        const vec3f d = vadd(p, vscale(wpos, -1));
        warm += std::exp(-vdot(d, d) / 1.5f);
      }
      warm = clampf(warm, 0, 1);
    }
    const float size = 0.045f + 0.065f * hash01(i, 5);
    const Rgb col{lerpf(0.30f, 1.05f, warm), lerpf(0.38f, 0.84f, warm),
                  lerpf(0.55f, 0.55f, warm)};
    quad = putQuad(verts, quad, p, size, col);
  }
  // Tree lights: a spiral of coloured bulbs that twinkle.
  if (lightsOn) {
    static const Rgb palette[5] = {{1.0f, 0.25f, 0.18f},
                                   {1.0f, 0.72f, 0.25f},
                                   {0.35f, 1.0f, 0.45f},
                                   {0.35f, 0.60f, 1.0f},
                                   {1.0f, 0.45f, 0.75f}};
    for (int i = 0; i < LIGHTS; i++) {
      const float t = (float)i / (LIGHTS - 1);  // 0 bottom .. 1 top
      const float z = -0.85f + t * 3.95f;
      const float radius = lerpf(1.30f, 0.26f, t);
      const float a = t * 5.5f * 2 * PI + 0.7f;
      const vec3f p{2.80f + radius * std::cos(a),
                    -1.45f + radius * std::sin(a), z};
      float tw = 1.0f;
      if (lightsBlink) {
        const float s = 0.5f + 0.5f * std::sin(now * 2.6f + i * 2.39f);
        tw = 0.45f + 0.85f * s * s;
      }
      const Rgb base = palette[i % 5];
      quad = putQuad(verts, quad, p, 0.135f,
                     {base.r * tw, base.g * tw, base.b * tw});
    }
    // Star glow.
    const float tw = 0.75f + 0.25f * std::sin(now * 3.1f);
    quad = putQuad(verts, quad, {2.80f, -1.45f, 3.42f}, 0.40f,
                   {0.55f * tw, 0.40f * tw, 0.14f * tw});
  }
  // Window glow and the pool of light on the snow in front.
  const float flicker = 0.92f + 0.08f * std::sin(now * 7.3f) *
                                     std::sin(now * 3.1f + 1.7f);
  for (const vec3f &wpos : WINDOWS) {
    quad = putQuad(verts, quad, {wpos.x, wpos.y - 0.35f, wpos.z}, 0.95f,
                   {0.46f * flicker, 0.27f * flicker, 0.08f * flicker});
  }
  {
    // Horizontal ellipse just above the ground (not a billboard):
    // written by hand into the same buffer.
    g3::Vertex *v = verts + quad * 4;
    const g2::Color packed =
        packRgb({0.30f * flicker, 0.18f * flicker, 0.05f * flicker});
    const float cx = -0.85f, cy = -3.0f, rx = 2.9f, ry = 1.9f, z = -1.34f;
    const float dx[4] = {-rx, rx, rx, -rx};
    const float dy[4] = {-ry, -ry, ry, ry};
    const float u[4] = {0, 1, 1, 0};
    const float w[4] = {1, 1, 0, 0};
    for (int i = 0; i < 4; i++) {
      v[i].position = {cx + dx[i], cy + dy[i], z};
      v[i].normal = {0, 0, 1};
      v[i].uv = {u[i], w[i]};
      v[i].color = packed;
    }
    quad++;
  }
  // Chimney smoke: soft puffs rising and drifting, fading out.
  for (int i = 0; i < 9; i++) {
    const float t = std::fmod(now * 0.16f + i / 9.0f, 1.0f);
    const vec3f p{0.20f + 0.55f * t + 0.12f * std::sin(now + i * 2.1f),
                  0.50f + 0.35f * t, 3.85f + 1.7f * t};
    const float fade = (1 - t) * 0.16f;
    quad = putQuad(verts, quad, p, 0.22f + 0.55f * t,
                   {fade * 0.85f, fade * 0.90f, fade * 1.05f});
  }
  return quad;
}

// ------------------------------------------------------------ scene
int screenW = 480, screenH = 480;
g3::Graphics3D g3d[2];
int sceneFront = 0, sceneBack = 1;
PointerEvents pointerEvents;
float pointerDownAt = -1;
bool debugOverlay = false;

struct FrameFx {
  float time = 0;
  vec3f eye = eyeWorld;
  ImuSample imu = {false, -1, {0, 0, 1}, {0, 0, 0}};
  bool debug = false;
};
FrameFx fxBuilt, fxDraw;

uint64_t perfBuildUs = 0, perfDrawUs[2] = {0, 0};
int perfFrames = 0, perfStrips[2] = {0, 0};
float statsNext = 0;
uint64_t nowUs() {
  return (uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

void buildScene(float now) {
  const uint64_t t0 = nowUs();
  eyeLocal = computeEyeLocal();
  fxBuilt = {now, eyeLocal, lastImu, debugOverlay};
  dynQuadCount[sceneBack] = buildDynamicQuads(sceneBack, now);

  g3::Graphics3D &g = g3d[sceneBack];
  g.beginScene();
  g.loadIdentity();
  // Moonlight from the upper front-left, cool ambient. The warm
  // window light is baked into the ground's vertex colours and the
  // dynamic glow quads (the renderer has no point lights).
  g.enableEnvironmentLight({0.60f, 0.65f, 0.84f, 1});
  g.enableParallelLight({0.45f, 0.35f, -0.82f}, {0.55f, 0.62f, 0.85f, 1});

  // Off-axis projection through the screen rectangle, folded into
  // the model matrix. A point v (diorama metres) seen from eye e
  // crosses the screen plane z=0 at
  //   s = (e.z*v.x - e.x*v.z, e.z*v.y - e.y*v.z) / (e.z - v.z).
  // The shear p = (v.x - e.x/e.z*v.z, v.y - e.y/e.z*v.z, D/e.z*v.z)
  // under the standard perspective camera at (0,0,D) with half-angle
  // atan(5/D) projects to exactly s/5 in NDC, for any D.
  const vec3f &e = eyeLocal;
  g3::mat4f shear = g3::mat4f::identity();
  shear.m[8] = -e.x / e.z;   // p.x -= (e.x/e.z) * v.z
  shear.m[9] = -e.y / e.z;   // p.y -= (e.y/e.z) * v.z
  shear.m[10] = CAM_D / e.z;
  g.translate(0, 0, -CAM_D);
  g.transform(shear);

  // The model: glTF is +Y up, the diorama frame is +Z out of the
  // screen, so rotate +90 degrees about X (model Y -> diorama Z,
  // model Z -> diorama -Y). Dynamic quads are already in diorama
  // coordinates and are put without this rotation.
  g.pushState();
  g.transform(g3::mat4f::rotation(PI / 2, {1, 0, 0}));
  g.putScene(diorama_model::scene);
  g.popState();

  g3::Material dynMat = {{1, 1, 1, 1},
                         {1, 1, 1, 1},
                         &dotTex,
                         g3::BlendMode::ADD,
                         0,
                         0,
                         0,
                         g3::MaterialFlags::TEXTURE |
                             g3::MaterialFlags::VERTEX_COLOR |
                             g3::MaterialFlags::DOUBLE_SIDED};
  g.setMaterial(dynMat);
  g3::VertexBuffer vb = {(uint16_t)(dynQuadCount[sceneBack] * 4),
                         dynVerts[sceneBack]};
  g3::Primitive prim = {g3::PrimitiveType::TRIANGLES, 0,
                        (uint16_t)(dynQuadCount[sceneBack] * 6), &vb,
                        dynIndices, &dynMat};
  g.putPrimitive(prim);
  g.endScene();
  g.beginRender();
  perfBuildUs += nowUs() - t0;
  perfFrames++;
}

void presentScene() {
  const int t = sceneFront;
  sceneFront = sceneBack;
  sceneBack = t;
  fxDraw = fxBuilt;
}

const char *imuTypeName(int type) {
  switch (type) {
    case 6: return "BMI270";
    case 7: return "LSM6DS3TR-C";
    case 0: return "none";
    default: return "unknown";
  }
}

void printStats() {
  const g3::Stats st = g3d[sceneFront].getStats();
  std::printf(
      "christmas: tris %d dropped %d spans peak %d dropped %d arena "
      "%u/%u snow %d lights %s\n",
      st.triCount, st.triDropped, st.spanPeak, st.spanDropped,
      (unsigned)st.arenaUsed, (unsigned)st.arenaSize, snowCount,
      lightsOn ? (lightsBlink ? "blink" : "on") : "off");
  std::printf(
      "christmas: imu %s valid %d accel %.3f %.3f %.3f gyro %.1f %.1f "
      "%.1f eye %.2f %.2f %.2f flip %.0f %.0f %.0f gain %.2f%s\n",
      imuTypeName(lastImu.type), (int)lastImu.valid, lastImu.accel[0],
      lastImu.accel[1], lastImu.accel[2], lastImu.gyro[0],
      lastImu.gyro[1], lastImu.gyro[2], eyeLocal.x, eyeLocal.y,
      eyeLocal.z, imuFlip[0], imuFlip[1], imuFlip[2], imuGain,
      manualPose ? " (manual pose)" : "");
}

void onCommand(const char *line) {
  char cmd[32] = "";
  std::sscanf(line, "%31s", cmd);
  if (!std::strcmp(cmd, "pose")) {
    float pitch = 0, roll = 0, yaw = 0;
    char arg[16] = "";
    if (std::sscanf(line, "%*s %15s", arg) == 1 &&
        !std::strcmp(arg, "auto")) {
      manualPose = false;
      attitudeInit = false;
      std::printf("christmas: pose from IMU\n");
    } else if (std::sscanf(line, "%*s %f %f %f", &pitch, &roll, &yaw) >= 2) {
      // pitch: top edge towards (+) / away from (-) the viewer;
      // roll: right edge down (+); yaw: clockwise seen from front (+)
      attitude = Quat::axisAngle({0, 0, 1}, -yaw * DEG) *
                 Quat::axisAngle({1, 0, 0}, pitch * DEG) *
                 Quat::axisAngle({0, 1, 0}, roll * DEG);
      attitudeSmooth = attitude;
      attitudeInit = true;
      manualPose = true;
      std::printf("christmas: manual pose pitch %.1f roll %.1f yaw %.1f\n",
                  pitch, roll, yaw);
    } else {
      std::printf("usage: pose PITCH ROLL [YAW] | pose auto\n");
    }
  } else if (!std::strcmp(cmd, "reset") || !std::strcmp(cmd, "imureset")) {
    manualPose = false;
    resetAttitude();
  } else if (!std::strcmp(cmd, "imuflip")) {
    char axis[8] = "";
    if (std::sscanf(line, "%*s %7s", axis) == 1 && axis[0] >= 'x' &&
        axis[0] <= 'z') {
      imuFlip[axis[0] - 'x'] = -imuFlip[axis[0] - 'x'];
      attitudeInit = false;
      std::printf("christmas: imu flip %.0f %.0f %.0f\n", imuFlip[0],
                  imuFlip[1], imuFlip[2]);
    } else {
      std::printf("usage: imuflip x|y|z\n");
    }
  } else if (!std::strcmp(cmd, "snow")) {
    int n = -1;
    if (std::sscanf(line, "%*s %d", &n) == 1 && n >= 0 && n <= SNOW_MAX) {
      snowCount = n;
      std::printf("christmas: snow %d\n", snowCount);
    } else {
      std::printf("usage: snow 0..%d\n", SNOW_MAX);
    }
  } else if (!std::strcmp(cmd, "lights")) {
    char arg[16] = "";
    if (std::sscanf(line, "%*s %15s", arg) == 1) {
      if (!std::strcmp(arg, "off")) lightsOn = false;
      else if (!std::strcmp(arg, "on")) lightsOn = true, lightsBlink = false;
      else if (!std::strcmp(arg, "blink")) lightsOn = true, lightsBlink = true;
      std::printf("christmas: lights %s\n",
                  lightsOn ? (lightsBlink ? "blink" : "on") : "off");
    } else {
      std::printf("usage: lights on|off|blink\n");
    }
  } else if (!std::strcmp(cmd, "eye")) {
    float x = 0, y = 0, z = 0;
    if (std::sscanf(line, "%*s %f %f %f", &x, &y, &z) == 3 && z > 3) {
      eyeWorld = {x, y, z};
      std::printf("christmas: eye %.2f %.2f %.2f\n", x, y, z);
    } else {
      std::printf("usage: eye X Y Z (metres, Z > 3)\n");
    }
  } else if (!std::strcmp(cmd, "gain")) {
    float v = 0;
    if (std::sscanf(line, "%*s %f", &v) == 1 && v >= 0 && v <= 3) {
      imuGain = v;
      std::printf("christmas: imu gain %.2f\n", imuGain);
    } else {
      std::printf("usage: gain 0..3\n");
    }
  } else if (!std::strcmp(cmd, "debug")) {
    char arg[16] = "";
    if (std::sscanf(line, "%*s %15s", arg) == 1)
      debugOverlay = !std::strcmp(arg, "on");
    else
      debugOverlay = !debugOverlay;
    std::printf("christmas: debug %s\n", debugOverlay ? "on" : "off");
  } else if (!std::strcmp(cmd, "stats")) {
    printStats();
  } else if (!std::strcmp(cmd, "help")) {
    std::printf(
        "commands: pose P R [Y]|auto | reset | imuflip x|y|z | snow N | "
        "lights on|off|blink | eye X Y Z | gain X | debug [on|off] | "
        "stats\n");
  }
}

// Night sky behind the diorama (visible past the ground's edge when
// tilted): gradient bands, stars and a moon, drawn per strip.
g2::Color skyBand[240];
struct Star {
  int x, y;
  float phase;
};
Star stars[90];

void initSky() {
  for (int i = 0; i < 240; i++) {
    const float t = i / 239.0f;
    skyBand[i] = packRgb({lerpf(0.03f, 0.10f, t), lerpf(0.05f, 0.13f, t),
                          lerpf(0.14f, 0.30f, t)});
  }
  for (int i = 0; i < 90; i++) {
    stars[i] = {(int)(hash01(i, 11) * 480), (int)(hash01(i, 12) * 300),
                hash01(i, 13) * 6.28f};
  }
}

void drawSky(g2::Graphics2D &g, int y, int rows, float now) {
  g.setBlend(g2::BlendMode::NONE, 255);
  for (int yy = y; yy < y + rows && yy < screenH; yy += 2)
    g.fillRect(0, yy, screenW, 2, skyBand[std::min(yy / 2, 239)]);
  // Moon, upper left.
  if (y < 110 && y + rows > 20) {
    g.setBlend(g2::BlendMode::ALPHA, 70);
    g.fillCircle(72, 64, 34, g2::makeColor(190, 205, 235));
    g.setBlend(g2::BlendMode::NONE, 255);
    g.fillCircle(72, 64, 24, g2::makeColor(232, 238, 250));
    g.fillCircle(64, 56, 5, g2::makeColor(205, 214, 232));
    g.fillCircle(82, 74, 4, g2::makeColor(205, 214, 232));
  }
  for (const Star &s : stars) {
    if (s.y < y || s.y >= y + rows) continue;
    const float tw = 0.45f + 0.55f * (0.5f + 0.5f * std::sin(now * 2.2f + s.phase));
    g.setBlend(g2::BlendMode::ALPHA, (int)(200 * tw));
    g.fillRect(s.x, s.y, 2, 2, g2::makeColor(220, 230, 255));
  }
  g.setBlend(g2::BlendMode::NONE, 255);
}

}  // namespace

void setup(int width, int height) {
  screenW = width;
  screenH = height;
  hooks.command = onCommand;
  hooks.present = presentScene;
  initDotTexture();
  initSky();
  for (int i = 0; i < DYN_QUADS; i++) {
    uint16_t *idx = dynIndices + i * 6;
    const uint16_t base = (uint16_t)(i * 4);
    idx[0] = base;
    idx[1] = base + 1;
    idx[2] = base + 2;
    idx[3] = base;
    idx[4] = base + 2;
    idx[5] = base + 3;
  }
  constexpr size_t ARENA_BYTES = 768 * 1024;
  const float fov = 2.0f * std::atan(SCREEN_HALF_M / CAM_D);
  for (int i = 0; i < 2; i++) {
    void *arena = platform::alloc(ARENA_BYTES, platform::Memory::LARGE);
    g3::Config cfg =
        g3::defaultConfig((int16_t)width, (int16_t)height, arena, ARENA_BYTES);
    cfg.renderContexts = DRAW_CORES;
    cfg.spanCapacity = 512;
    g3d[i].init(cfg);
    g3d[i].disableClear();  // the 2D night sky is drawn first
    g3d[i].setPerspectiveProjection(fov, (float)width / (float)height, 3.0f,
                                   45.0f);
  }
  std::printf(
      "christmas: setup done; hold the board flat and tap to reset the "
      "pose, long-press for debug\n");
}

void update(const Frame &frame) {
  const float now = frame.time;
  updateAttitude(frame);
  // Tap: re-define the reference pose. Long press: debug overlay.
  const auto ev = pointerEvents.next(frame.pointer);
  if (ev == PointerEvents::DOWN) pointerDownAt = now;
  if (ev == PointerEvents::UP && pointerDownAt >= 0) {
    if (now - pointerDownAt < 0.4f) {
      manualPose = false;
      resetAttitude();
    } else {
      debugOverlay = !debugOverlay;
      std::printf("christmas: debug %s\n", debugOverlay ? "on" : "off");
    }
    pointerDownAt = -1;
  }
  buildScene(now);
  if (now >= statsNext) {
    statsNext = now + 5.0f;
    printStats();
    const int n = perfFrames > 0 ? perfFrames : 1;
    std::printf(
        "christmas: perf us/frame build %llu | draw core0 %llu core1 "
        "%llu strips %d/%d\n",
        (unsigned long long)(perfBuildUs / n),
        (unsigned long long)(perfDrawUs[0] / n),
        (unsigned long long)(perfDrawUs[1] / n), perfStrips[0] / n,
        perfStrips[1] / n);
    perfBuildUs = 0;
    perfDrawUs[0] = perfDrawUs[1] = 0;
    perfFrames = 0;
    perfStrips[0] = perfStrips[1] = 0;
  }
}

void draw(g2::Graphics2D &g, int y, int rows, int core) {
  const uint64_t t0 = nowUs();
  drawSky(g, y, rows, fxDraw.time);
  g3d[sceneFront].render(core, 0, (int16_t)y, (int16_t)screenW,
                         (int16_t)rows, g.target(), 0, 0);
  if (fxDraw.debug && y < 92) {
    char line[96];
    g.setBlend(g2::BlendMode::ALPHA, 150);
    g.fillRect(0, 0, screenW, 92, g2::makeColor(0, 0, 10));
    g.setBlend(g2::BlendMode::NONE, 255);
    g.setTextColor(g2::makeColor(255, 255, 255));
    std::snprintf(line, sizeof(line), "IMU %s accel %.2f %.2f %.2f",
                  imuTypeName(fxDraw.imu.type), fxDraw.imu.accel[0],
                  fxDraw.imu.accel[1], fxDraw.imu.accel[2]);
    g.drawString(10, 8, line);
    std::snprintf(line, sizeof(line), "gyro %.0f %.0f %.0f  eye %.1f %.1f %.1f",
                  fxDraw.imu.gyro[0], fxDraw.imu.gyro[1], fxDraw.imu.gyro[2],
                  fxDraw.eye.x, fxDraw.eye.y, fxDraw.eye.z);
    g.drawString(10, 34, line);
    const g3::Stats st = g3d[sceneFront].getStats();
    std::snprintf(line, sizeof(line), "tris %d dropped %d spans %d/%d",
                  st.triCount, st.triDropped, st.spanPeak, st.spanDropped);
    g.drawString(10, 60, line);
  }
  if (core >= 0 && core < 2) {
    perfDrawUs[core] += nowUs() - t0;
    perfStrips[core]++;
  }
}

}  // namespace app
