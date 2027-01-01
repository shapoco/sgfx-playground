// The choreography of the waltz: steps, hold and turns as formulas, sampled into the
// table of key poses that the demo reads from the flash.
//
//   ./make_keys.sh     # writes app/model/keys.cpp
//
// PC only.

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "../app/dance.hpp"

namespace dance {

using shapoco::gfx3d::cross;
using shapoco::gfx3d::dot;
using shapoco::gfx3d::length;
using shapoco::gfx3d::normalize;

namespace {

constexpr float PI = 3.14159265f;

vec3f mix(const vec3f &a, const vec3f &b, float t) { return a + (b - a) * t; }
float smooth(float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return t * t * (3 - 2 * t);
}

// --- Proportions (metres, of the man; the lady is scaled) ------------------

constexpr float HIP_X = 0.088f, HIP_Y = 0.905f;
constexpr float THIGH = 0.425f, SHIN = 0.405f, ANKLE = 0.075f;
constexpr float SHOULDER_X = 0.205f;
constexpr float UPPER_ARM = 0.285f, FOREARM = 0.255f;

struct PartPose {
  vec3f o, axis, side;
};

// --- The steps --------------------------------------------------------------

struct Body {
  vec3f pos;       // on the floor, under the pelvis
  float yaw;       // faces (sin yaw, 0, cos yaw)
  float leanF, leanL;  // of the spine: forward, to the left
  float rise;
};

vec3f forwardOf(float yaw) { return {std::sin(yaw), 0, std::cos(yaw)}; }
vec3f leftOf(float yaw) { return {std::cos(yaw), 0, -std::sin(yaw)}; }

// 0 in the closed hold, 1 while the lady turns under the raised arm: the
// third of the four turns
float openness(float t) {
  const float u = (t - 2 * TURN) / TURN;
  return smooth(u / 0.28f) * smooth((1 - u) / 0.28f);
}

float wrap(float t) { return t - LOOP * std::floor(t / LOOP); }

Body bodyAt(int fig, float time) {
  const float t = wrap(time);
  const float turns = std::floor(time / LOOP) * TURNS;
  // The turn is not even: it leans into the first beat of each bar
  const float bar = 2 * PI * t / (3 * BEAT);
  const float yaw = 2 * PI * (t / TURN + turns) + 0.10f * std::sin(bar);
  const float drift = 2 * PI * t / LOOP;
  const vec3f c = {0.17f * std::sin(drift), 0, 0.10f * std::sin(2 * drift)};
  const vec3f f = forwardOf(yaw), l = leftOf(yaw);
  const float open = openness(t);
  const float sway = std::sin(bar * 0.5f);
  Body b;
  b.rise = 0.022f * (1 - std::cos(bar)) - 0.040f;
  if (fig == 0) {
    b.pos = c - f * (0.185f + 0.10f * open) - l * 0.035f;
    b.yaw = yaw;
    b.leanF = -0.03f;
    b.leanL = 0.07f * sway;
  } else {
    b.pos = c + f * (0.185f + 0.17f * open) + l * (0.035f + 0.16f * open);
    b.yaw = yaw + PI;
    // Under the arm she turns once more about herself
    b.yaw -= 2 * PI * (smooth(((t - 2 * TURN) / TURN - 0.18f) / 0.64f) + std::floor(time / LOOP));
    b.leanF = -0.17f * (1 - open);
    b.leanL = -0.07f * sway * (1 - open) + 0.10f * (1 - open);
  }
  return b;
}

// The foot that leads swings on the even beats, the other one on the odd
struct Foot {
  vec3f pos;
  float yaw, pitch;
};

Foot plantOf(int fig, int side, float time) {
  const Body b = bodyAt(fig, time);
  const vec3f f = forwardOf(b.yaw), l = leftOf(b.yaw);
  const float x = (side == 0 ? 1.0f : -1.0f) * (0.085f + 0.03f * openness(wrap(time)));
  return {b.pos + l * x + f * (side == 0 ? 0.045f : -0.025f), b.yaw + (side == 0 ? 0.12f : -0.12f), 0};
}

Foot footAt(int fig, int side, float time) {
  const int parity = (fig == 0) ? side : 1 - side;
  const float b = time / BEAT - (float)parity;
  const float n = std::floor(b / 2);
  const float u = b - 2 * n;
  const Foot next = plantOf(fig, side, (2 * n + (float)parity + 1.5f) * BEAT);
  if (u >= 1) return next;
  const Foot prev = plantOf(fig, side, (2 * n + (float)parity - 0.5f) * BEAT);
  const float e = smooth(u);
  Foot r;
  r.pos = mix(prev.pos, next.pos, e);
  const float up = std::sin(PI * u);
  r.pos.y = 0.065f * up * up;
  r.yaw = prev.yaw + (next.yaw - prev.yaw) * e;
  r.pitch = 0.45f * std::sin(PI * std::min(1.0f, u * 1.15f)) * (1 - u * 0.6f);
  return r;
}

// --- The figure --------------------------------------------------------------

void place(PartPose &p, const vec3f &o, const vec3f &axis, const vec3f &sideHint) {
  p.o = o;
  p.axis = normalize(axis);
  p.side = normalize(sideHint - p.axis * dot(sideHint, p.axis));
}

// The middle joint of a limb of two bones from a to b, bent towards `pole`;
// b is brought within reach
vec3f middleJoint(const vec3f &a, vec3f &b, float l1, float l2, const vec3f &pole) {
  vec3f d = b - a;
  float dist = length(d);
  const float reach = (l1 + l2) * 0.998f;
  if (dist > reach) {
    d = d * (reach / dist);
    dist = reach;
    b = a + d;
  }
  const vec3f n = d * (1.0f / dist);
  const float x = (l1 * l1 - l2 * l2 + dist * dist) / (2 * dist);
  const float h = std::sqrt(std::max(0.0f, l1 * l1 - x * x));
  const vec3f p = normalize(pole - n * dot(pole, n));
  return a + n * x + p * h;
}

struct Torso {
  vec3f pelvis, up, f, l;       // the spine's frame
  vec3f chest, shoulder[2];
};

Torso torsoAt(int fig, const Body &b) {
  const float k = SCALE[fig];
  Torso t;
  const vec3f f = forwardOf(b.yaw), l = leftOf(b.yaw);
  t.pelvis = b.pos + vec3f{0, (HIP_Y + 0.03f) * k + b.rise, 0};
  t.up = normalize(vec3f{0, 1, 0} + f * b.leanF + l * b.leanL);
  t.l = normalize(l - t.up * dot(l, t.up));
  t.f = cross(t.l, t.up);
  t.chest = t.pelvis + t.up * (0.165f * k);
  for (int i = 0; i < 2; i++) {
    t.shoulder[i] = t.chest + t.up * (0.285f * k) + t.l * ((i == 0 ? 1.0f : -1.0f) * SHOULDER_X * k * (fig ? 0.9f : 1.0f));
  }
  return t;
}

void poseAt(float time, PartPose *poses) {
  const Body body[2] = {bodyAt(0, time), bodyAt(1, time)};
  const Torso torso[2] = {torsoAt(0, body[0]), torsoAt(1, body[1])};
  const float open = openness(wrap(time));

  // Where the hands go. The hold of the ballroom: his left hand carries her
  // right one, his right is at her shoulder blade, her left on his arm.
  const Torso &m = torso[0], &w = torso[1];
  const vec3f mid = (m.chest + w.chest) * 0.5f;
  const vec3f closedJoin = vec3f{mid.x, 1.40f + body[0].rise, mid.z} + m.l * 0.50f + m.f * 0.02f;
  // Raised above her head while she turns
  const vec3f openJoin = w.chest * 0.62f + m.chest * 0.38f + vec3f{0, 0.74f, 0} + m.l * 0.05f;
  const vec3f join = mix(closedJoin, openJoin, open);
  const vec3f herBack = w.chest + w.up * 0.17f - w.f * 0.125f + w.l * 0.05f;
  const vec3f hisArm = m.shoulder[1] - m.up * 0.03f - m.l * 0.045f + m.f * 0.055f;
  const vec3f hisFree = m.shoulder[1] - m.l * 0.44f - m.up * 0.10f + m.f * 0.12f;
  const vec3f herFree = w.shoulder[0] + w.l * 0.42f + w.up * 0.06f + w.f * 0.10f;
  const vec3f hand[2][2] = {{join, mix(herBack, hisFree, open)}, {mix(hisArm, herFree, open), join}};

  for (int fig = 0; fig < 2; fig++) {
    PartPose *p = poses + fig * POSES_PER_FIGURE;
    const Torso &t = torso[fig];
    const Body &b = body[fig];
    const float k = SCALE[fig];
    const vec3f f0 = forwardOf(b.yaw), l0 = leftOf(b.yaw), y = {0, 1, 0};

    place(p[POSE_PELVIS], t.pelvis, mix(y, t.up, 0.4f), l0);
    place(p[POSE_WAIST], t.pelvis + t.up * (0.135f * k), t.up, t.l);
    place(p[POSE_CHEST], t.chest, t.up, t.l);
    const vec3f neck = t.chest + t.up * (0.345f * k);
    place(p[POSE_NECK], neck, t.up, t.l);
    // Both look over their left shoulders, she with her head laid back
    const float look = (fig == 0 ? 0.45f : 0.75f) * (1 - open);
    const vec3f hl = t.l * std::cos(look) - t.f * std::sin(look);
    const vec3f headUp = t.up + t.l * (fig == 0 ? 0.05f : 0.24f) * (1 - open) - t.f * (fig == 0 ? -0.02f : 0.12f);
    place(p[POSE_HEAD], neck + t.up * (0.075f * k), headUp, hl);

    for (int i = 0; i < 2; i++) {
      const float sgn = (i == 0) ? 1.0f : -1.0f;
      // Arms
      PartPose *a = p + (i == 0 ? POSE_UPPER_ARM_L : POSE_UPPER_ARM_R);
      const vec3f s = t.shoulder[i];
      const bool joined = (fig == 0) == (i == 0);
      const vec3f grip = hand[fig][i];
      // The wrist stays short of what the hand holds
      const vec3f toward = normalize(grip - s);
      vec3f wrist = grip - toward * (joined ? 0.055f : 0.05f);
      const vec3f pole = t.l * (sgn * 0.9f) - y * (joined ? 0.75f : 0.30f) - t.f * 0.25f;
      const vec3f e = middleJoint(s, wrist, UPPER_ARM * k, FOREARM * k, pole);
      place(a[0], s, e - s, t.f);
      place(a[1], e, wrist - e, t.f);
      vec3f handDir = normalize(wrist - e);
      if (joined) {
        handDir = mix(handDir, y * 0.9f, 0.45f);
      } else {
        // Flat on the partner's back or arm
        const vec3f along = (fig == 0) ? (w.l * 0.8f + w.up * 0.25f) : (m.l * -0.5f - m.up * 0.1f - m.f * 0.5f);
        handDir = mix(handDir, along, 0.55f * (1 - open));
      }
      place(a[2], wrist, handDir, joined ? t.f : y);

      // Legs
      PartPose *g = p + (i == 0 ? POSE_THIGH_L : POSE_THIGH_R);
      const Foot foot = footAt(fig, i, time);
      const vec3f ff = forwardOf(foot.yaw), fl = leftOf(foot.yaw);
      const vec3f hip = t.pelvis - y * (0.03f * k) + l0 * (sgn * HIP_X * k);
      vec3f ankle = foot.pos + y * (ANKLE * k + 0.05f * std::sin(foot.pitch));
      const vec3f knee = middleJoint(hip, ankle, THIGH * k, SHIN * k, f0 + l0 * (sgn * 0.12f));
      place(g[0], hip, knee - hip, l0);
      place(g[1], knee, ankle - knee, l0);
      const vec3f toe = ff * std::cos(foot.pitch) - y * (std::sin(foot.pitch) + 0.10f);
      place(g[2], ankle - y * (0.034f * k), toe, fl);
    }
  }
}

int16_t pack(float v, float one) {
  const float q = std::round(v * one);
  if (std::fabs(q) > 32767) std::fprintf(stderr, "out of range: %f\n", (double)v);
  return (int16_t)q;
}

}  // namespace
}  // namespace dance

int main() {
  using namespace dance;
  std::printf("// Made by assets/choreography.cpp (make_keys.sh): the dance, %d poses per key\n\n"
              "#include \"../dance.hpp\"\n\nnamespace dance {\n\n"
              "// {origin, axis, side} of each pose\nextern const Key keys[KEYS + 1] = {\n", (int)POSES);
  for (int i = 0; i <= KEYS; i++) {
    PartPose p[POSES];
    poseAt((float)(i % KEYS) / KEY_RATE, p);
    std::printf("{{");
    for (const PartPose &q : p) {
      const auto put = [](const vec3f &v, float one) {
        std::printf("{%d,%d,%d}", pack(v.x, one), pack(v.y, one), pack(v.z, one));
      };
      std::printf("{"), put(q.o, ORIGIN_ONE), std::printf(","), put(q.axis, AXIS_ONE), std::printf(","), put(q.side, AXIS_ONE);
      std::printf("},");
    }
    std::printf("}},\n");
  }
  // How far off the dance is half way between two keys
  float worst = 0;
  for (int i = 0; i < KEYS; i++) {
    PartPose a[POSES], b[POSES], c[POSES];
    poseAt((float)i / KEY_RATE, a), poseAt(((float)i + 1) / KEY_RATE, b), poseAt(((float)i + 0.5f) / KEY_RATE, c);
    for (int j = 0; j < POSES; j++) worst = std::max(worst, length((a[j].o + b[j].o) * 0.5f - c[j].o));
  }
  std::fprintf(stderr, "%d keys of %d bytes, at most %.1f mm off in between\n", (int)KEYS, (int)sizeof(Key), (double)worst * 1000);
  std::printf("};\n\n}  // namespace dance\n");
}
