// The generated models, how a motion is played and drawn

#include <cstring>

#include "actors.hpp"

#if VIGIL_QUALITY == 2
#include "model/brute_256.hpp"
#include "model/crawler_256.hpp"
#include "model/knight_256.hpp"
#include "model/stalker_256.hpp"
#else
#include "model/brute_128.hpp"
#include "model/crawler_128.hpp"
#include "model/knight_128.hpp"
#include "model/stalker_128.hpp"
#endif

namespace vigil {

static_assert(knight_model::ANIM_ROLL == km::ROLL && knight_model::ANIM_HURT == km::HURT && knight_model::ANIM_SPIN == km::SPIN);
static_assert(crawler_model::ANIM_DIE == cm::DIE && crawler_model::ANIM_LEAP == cm::LEAP);
static_assert(stalker_model::ANIM_DIE == sm::DIE && stalker_model::ANIM_CLAW == sm::CLAW);
static_assert(brute_model::ANIM_DIE == bm::DIE && brute_model::ANIM_SPIT == bm::SPIT);

const Model &modelOf(int who) {
#define MONSTER(m) {&m::scene, m::animations, m::ANIMATION_COUNT, {{m::NODE_NEAR0, m::NODE_NEAR1, -1, -1}, {m::NODE_FAR0, m::NODE_FAR1, -1, -1}}}
  namespace k = knight_model;
  static const Model MODELS[WHO_COUNT] = {
      {&k::scene, k::animations, k::ANIMATION_COUNT, {{k::NODE_NEAR0, k::NODE_NEAR1, k::NODE_NEAR2, k::NODE_NEAR3}, {k::NODE_FAR0, k::NODE_FAR1, k::NODE_FAR2, k::NODE_FAR3}}},
      MONSTER(crawler_model), MONSTER(stalker_model), MONSTER(brute_model)};
  return MODELS[who];
}

bool Actor::init(int w, void *memory, size_t bytes) {
  who = (uint8_t)w;
  motion = before = 0, at = 0, fade = 0, rate = 1, loop = true;
  return rig.init(*modelOf(w).scene, memory, bytes);
}

float Actor::lengthOf(int m) const { return g3::rig::durationOf(*modelOf(who).animations[m]); }

void Actor::play(int m, float fadeSeconds, bool l, float r) {
  before = motion, beforeAt = at;
  motion = m, at = 0, loop = l, rate = r;
  fade = fadeLength = fadeSeconds;
}

void Actor::keep(int m, float r) {
  if (motion != m || !loop) play(m, 0.16f, true, r);
  rate = r;
}

void Actor::advance(float dt) {
  at += dt * rate;
  if (loop) {
    const float n = lengthOf(motion);
    at = std::fmod(at, n);
    if (at < 0) at += n;
  }
  if (fade > 0) fade -= dt;
  if (flash > 0) flash -= dt;
}

void Actor::pose() {
  const auto *const *a = modelOf(who).animations;
  if (fade > 0) {
    // (what it comes from stands still meanwhile)
    rig.pose(*a[before], beforeAt, false);
    rig.blend(*a[motion], at, smooth(0, 1, 1 - fade / fadeLength), loop);
  } else {
    rig.pose(*a[motion], at, loop);
  }
}

vec3f Actor::point(int node, const vec3f &local) const {
  const mat4f m = rig.world(node);
  const vec3f q = {m.m[0] * local.x + m.m[4] * local.y + m.m[8] * local.z + m.m[12],
                   m.m[1] * local.x + m.m[5] * local.y + m.m[9] * local.z + m.m[13],
                   m.m[2] * local.x + m.m[6] * local.y + m.m[10] * local.z + m.m[14]};
  const float c = std::cos(yaw), s = std::sin(yaw);
  return {pos.x + q.x * c + q.z * s, pos.y + q.y, pos.z - q.x * s + q.z * c};
}

void Actor::put(g3::Graphics3D &g, bool nearer, unsigned parts) const {
  const Model &m = modelOf(who);
  g.pushState();
  g.translate(pos);
  g.rotate(yaw, 0, 1, 0);
  bool set = false;
  for (int i = 0; i < 4; i++) {
    const int n = m.parts[nearer ? 0 : 1][i];
    if (n < 0 || !(parts >> i & 1)) continue;
    const g3::Node &node = *m.scene->nodes[n];
    if (!set) g.setSkin(rig.joints(*node.skin), node.skin->jointCount), set = true;
    g.putMesh(*node.mesh);
  }
  g.setSkin(nullptr, 0);
  g.popState();
}

}  // namespace vigil
