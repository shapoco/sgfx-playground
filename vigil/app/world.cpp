// Who does what: the knight and the creatures fight by themselves

#include "actors.hpp"
#include "app.hpp"

namespace vigil {

namespace {

// How far the fight goes: clear of the pews and the altar
constexpr float LIMIT_X = 3.15f, LIMIT_Z0 = -5.5f, LIMIT_Z1 = 7.4f;
constexpr float RADIUS[WHO_COUNT] = {0.38f, 0.50f, 0.42f, 0.72f};
constexpr int ALIVE = VIGIL_QUALITY == 2 ? 5 : 3;  // at once, besides those that are sinking into the floor
constexpr float HEALTH[WHO_COUNT] = {100, 30, 58, 130};
constexpr float HEIGHT[WHO_COUNT] = {1.2f, 0.5f, 1.3f, 1.25f};

constexpr Attack SLASHES[3] = {{km::SLASH1, 0.22f, 0.36f, 2.05f, 0.35f, 14, 0.10f, 0.34f, 0.55f},
                               {km::SLASH2, 0.17f, 0.33f, 2.05f, 0.20f, 14, 0.08f, 0.30f, 0.50f},
                               {km::SLASH3, 0.28f, 0.39f, 2.20f, 0.70f, 30, 0.14f, 0.38f, 0.75f}};
constexpr Attack THRUST = {km::THRUST, 0.26f, 0.38f, 2.60f, 0.85f, 22, 0.18f, 0.32f, 1.20f};
constexpr Attack SPIN = {km::SPIN, 0.30f, 0.70f, 2.10f, -1.0f, 24, 0.2f, 0.6f, 0.4f};

struct EnemyAttack {
  int8_t motion;
  float from, to, reach, arc, damage, goFrom, goTo, go;
  float near, far;  // the distances it is used from
  bool heavy;
};
constexpr EnemyAttack LEAP = {cm::LEAP, 0.52f, 0.84f, 0.95f, 0.2f, 9, 0.42f, 0.84f, 2.6f, 2.1f, 3.6f, false};
constexpr EnemyAttack BITE = {cm::BITE, 0.32f, 0.44f, 1.35f, 0.5f, 7, 0.24f, 0.36f, 0.45f, 0.0f, 1.5f, false};
constexpr EnemyAttack CLAW = {sm::CLAW, 0.38f, 0.74f, 1.65f, 0.4f, 11, 0.28f, 0.70f, 0.9f, 0.0f, 2.1f, false};
constexpr EnemyAttack STAB = {sm::STAB, 0.48f, 0.60f, 2.30f, 0.8f, 14, 0.42f, 0.54f, 0.5f, 1.5f, 2.7f, true};
constexpr EnemyAttack SLAM = {bm::SLAM, 0.76f, 0.88f, 2.25f, 0.2f, 20, 0.60f, 0.80f, 0.5f, 0.0f, 2.3f, true};
constexpr EnemyAttack SWEEP = {bm::SWEEP, 0.52f, 0.76f, 2.15f, 0.1f, 15, 0.45f, 0.65f, 0.4f, 0.0f, 2.1f, true};
constexpr EnemyAttack SPIT = {bm::SPIT, 9, 9, 0, 0, 0, 0, 0, 0, 3.0f, 9.0f, false};

const EnemyAttack *attackOf(int who, int motion) {
  if (who == CRAWLER) return motion == cm::LEAP ? &LEAP : motion == cm::BITE ? &BITE : nullptr;
  if (who == STALKER) return motion == sm::CLAW ? &CLAW : motion == sm::STAB ? &STAB : nullptr;
  return motion == bm::SLAM ? &SLAM : motion == bm::SWEEP ? &SWEEP : motion == bm::SPIT ? &SPIT : nullptr;
}

constexpr int DIES[WHO_COUNT] = {0, cm::DIE, sm::DIE, bm::DIE}, HURTS[WHO_COUNT] = {0, cm::HURT, sm::HURT, bm::HURT};
constexpr sfx::Sound CRIES[] = {sfx::GRUNT, sfx::CRAWLER_CRY, sfx::STALKER_CRY, sfx::BRUTE_CRY};
constexpr sfx::Sound DEATHS[] = {sfx::GRUNT, sfx::CRAWLER_DIE, sfx::STALKER_DIE, sfx::BRUTE_DIE};

void turnTo(Fighter &f, float yaw, float rate, float dt) {
  const float d = wrapAngle(yaw - f.yaw), m = rate * dt;
  f.yaw = wrapAngle(f.yaw + clampf(d, -m, m));
}

float dist(const vec3f &a, const vec3f &b) { return length(flat(a - b)); }

// The part of a lunge that falls into the frame just played
float lunge(float at, float dt, float from, float to, float go) {
  if (to <= from) return 0;  // (stands still)
  const float a = clampf((at - dt - from) / (to - from), 0, 1), b = clampf((at - from) / (to - from), 0, 1);
  return go * (b - a);
}

int8_t handNode = -1, chestNode = -1, capeNodes[3];

}  // namespace

bool World::init() {
  size_t most = 0;
  for (int w = CRAWLER; w < WHO_COUNT; w++) {
    const size_t n = g3::rig::Instance::bytes(*modelOf(w).scene);
    if (n > most) most = n;
  }
  const size_t own = g3::rig::Instance::bytes(*modelOf(KNIGHT).scene);
  void *m = platform::alloc(own, platform::Memory::LARGE);
  if (!m || !knight.init(KNIGHT, m, own)) return false;
  for (auto &e : enemies) {
    e.memory = platform::alloc(most, platform::Memory::LARGE), e.memoryBytes = most;
    if (!e.memory || !e.init(CRAWLER, e.memory, most)) return false;
    e.state = Fighter::GONE;
  }
  handNode = (int8_t)knight.rig.nodeIndex("handR");
  chestNode = (int8_t)knight.rig.nodeIndex("chest");
  capeNodes[0] = (int8_t)knight.rig.nodeIndex("cape1");
  capeNodes[1] = (int8_t)knight.rig.nodeIndex("cape2");
  capeNodes[2] = (int8_t)knight.rig.nodeIndex("cape3");
  knight.state = Fighter::MOVE;
  knight.hp = HEALTH[KNIGHT];
  knight.pos = {0, 0, 1.5f}, knight.yaw = PI;
  fx::reset();
  return true;
}

vec3f World::swordTip() const { return knight.point(handNode, {0, -0.04f, 1.10f}); }
vec3f World::swordBase() const { return knight.point(handNode, {0, -0.04f, 0.30f}); }

int World::alive() const {
  int n = 0;
  for (const auto &e : enemies) n += e.state != Fighter::GONE && e.state != Fighter::DIE;
  return n;
}

void World::spawn(Fighter &e) {
  // Which kind: at most one brute, the crawlers come most often
  bool brute = false;
  int stalkers = 0;
  for (const auto &o : enemies) {
    if (o.state == Fighter::GONE || &o == &e) continue;
    brute |= o.who == BRUTE, stalkers += o.who == STALKER;
  }
  const float r = rnd.unit();
  int who = r < 0.45f ? CRAWLER : (r < 0.80f ? STALKER : BRUTE);
  if (who == BRUTE && (brute || time < 12)) who = CRAWLER;
  if (who == STALKER && stalkers >= 2) who = CRAWLER;
  if (kills == 0 && time < 3) who = &e == enemies ? STALKER : CRAWLER;
  // (the memory of its pose is large enough for each kind)
  void *const memory = e.memory;
  const size_t bytes = e.memoryBytes;
  e = Fighter();
  e.memory = memory, e.memoryBytes = bytes;
  e.init(who, memory, bytes);
  for (int k = 0; k < 8; k++) {
    e.pos = {rnd.range(-LIMIT_X, LIMIT_X), 0, rnd.range(LIMIT_Z0, LIMIT_Z1)};
    if (dist(e.pos, knight.pos) > 2.8f && dist(e.pos, knight.pos) < 7) break;
  }
  e.yaw = yawOf(knight.pos - e.pos);
  e.hp = HEALTH[who];
  e.state = Fighter::SPAWN;
  e.side = rnd.chance(0.5f) ? 1.0f : -1.0f;
  e.wait = rnd.range(0.4f, 1.6f);
  if (who == CRAWLER) {
    // From the vault
    e.pos.y = 6.5f;
    e.play(cm::LEAP, 0);
    e.at = 0.5f, e.rate = 0.12f;
  } else {
    // Out of a pool of black water
    e.pos.y = who == BRUTE ? -2.0f : -2.1f;
    e.play(0, 0, true);
    fx::puddle(who, {e.pos.x, 0, e.pos.z}, who == BRUTE ? 1.15f : 0.8f, 3.2f);
  }
  sfx::play(CRIES[who], e.pos, 0.6f, rnd.range(0.9f, 1.1f));
}

void World::startAttack(const Attack &a) {
  attack = &a;
  attackId++;
  knight.state = Fighter::ACT, knight.clock = 0, knight.struck = false;
  knight.play(a.motion, 0.07f, false);
}

void World::hurtEnemy(Fighter &e, float damage, const vec3f &from, bool heavy) {
  if (e.state == Fighter::GONE || e.state == Fighter::DIE) return;
  e.hp -= damage * rnd.range(0.85f, 1.2f);
  e.flash = 0.10f;
  const vec3f away = normalize(flat(e.pos - from) + vec3f{0.001f, 0, 0});
  const vec3f at = e.pos + vec3f{0, HEIGHT[e.who], 0} - away * (RADIUS[e.who] * 0.6f);
  fx::blood(e.who, at, away, heavy ? 14 : 8);
  fx::sparks(at, away, heavy ? 6 : 3);
  fx::burst(at, heavy ? 0.65f : 0.42f, 0xFFFFE8C0u);
  sfx::play(heavy ? sfx::HIT2 : sfx::HIT, e.pos, 1, rnd.range(0.9f, 1.1f));
  stop = heavy ? 0.085f : 0.05f;
  if (heavy && shake < 0.07f) shake = 0.07f;
  if (e.hp <= 0) {
    e.state = Fighter::DIE, e.clock = 0, e.pos.y = e.pos.y < 0 ? 0 : e.pos.y;
    e.play(DIES[e.who], 0.06f);
    e.vel = away * (e.who == CRAWLER ? 3.2f : (e.who == STALKER ? 1.8f : 0.5f));
    sfx::play(DEATHS[e.who], e.pos, 1, rnd.range(0.92f, 1.08f));
    fx::blood(e.who, at, away, 12);
    kills++;
    if (e.who == BRUTE || rnd.chance(0.12f)) slow = 0.55f;
    return;
  }
  // The brute only staggers from heavy blows
  if (e.who == BRUTE && !(heavy && rnd.chance(0.5f))) return;
  e.state = Fighter::HURT, e.clock = 0;
  e.play(HURTS[e.who], 0.05f);
  e.vel = away * (e.who == BRUTE ? 0.8f : (heavy ? 3.4f : 2.0f));
}

void World::strike(const Attack &a) {
  const vec3f f = heading(knight.yaw);
  for (auto &e : enemies) {
    if (e.state == Fighter::GONE || e.state == Fighter::DIE || e.hits == attackId || e.pos.y > 1.4f || e.pos.y < -1.0f) continue;
    const vec3f d = flat(e.pos - knight.pos);
    const float n = length(d);
    if (n > a.reach + RADIUS[e.who] * 0.6f || dot(d, f) < a.arc * n) continue;
    if (e.state == Fighter::DODGE && e.clock < 0.4f) continue;
    e.hits = attackId;
    hurtEnemy(e, a.damage, knight.pos, a.damage > 20);
  }
}

void World::hurtKnight(float damage, const vec3f &from, bool heavy) {
  if (knight.state == Fighter::DODGE) return;
  const vec3f away = normalize(flat(knight.pos - from) + vec3f{0.001f, 0, 0});
  const vec3f at = knight.pos + vec3f{0, 1.25f, 0} - away * 0.3f;
  if (knight.state == Fighter::ACT && knight.motion == km::GUARD) {
    fx::sparks(at, away * -1, 12);
    fx::burst(at, 0.6f, 0xFFFFD890u);
    sfx::play(sfx::BLOCK, knight.pos, 1.2f, rnd.range(0.92f, 1.08f));
    knight.vel = away * (heavy ? 2.6f : 1.4f);
    stop = 0.05f;
    // Straight into an answer
    breath = 0;
    return;
  }
  knight.hp -= damage;
  if (knight.hp < 6) knight.hp = 6;  // he does not die
  knight.flash = 0.12f;
  fx::sparks(at, away, 7);
  fx::burst(at, 0.45f, 0xFFFF9060u);
  sfx::play(sfx::BLOCK, knight.pos, 1.3f, 0.78f);
  sfx::play(sfx::GRUNT, knight.pos, 0.9f, rnd.range(0.95f, 1.05f));
  shake = heavy ? 0.14f : 0.08f;
  // Magic is not broken off, nor a heavy blow by a light one
  if (knight.state == Fighter::ACT && (knight.motion == km::CAST || (!heavy && knight.motion == km::SLASH3))) return;
  knight.state = Fighter::HURT, knight.clock = 0;
  knight.play(km::HURT, 0.05f);
  knight.vel = away * (heavy ? 3.6f : 2.0f);
}

void World::blast() {
  const vec3f p = knight.pos + heading(knight.yaw) * 0.5f;
  fx::ring(p, 4.4f, 0.55f, 0xFFFFE9A8u, true);
  fx::ring(p, 3.0f, 0.75f, 0xFF90B8FFu, true);
  fx::pillar(p, 0.8f);
  fx::dust(p, 1.2f, 6);
  fx::rise(p, 0xFFFFE090u, 14);
  sfx::play(sfx::BLAST, p);
  shake = 0.20f;
  attackId++;
  for (auto &e : enemies) {
    if (e.state == Fighter::GONE || e.state == Fighter::DIE || dist(e.pos, p) > 4.3f || e.pos.y < -1.0f) continue;
    hurtEnemy(e, 46, p, true);
  }
}

void World::think(float dt) {
  Fighter &k = knight;
  k.clock += dt;
  castWait -= dt, boltWait -= dt, healWait -= dt, breath -= dt;

  // Whom: the nearest, and rather the one he already fights
  int best = -1;
  float bestScore = 1e9f;
  int close = 0;
  for (int i = 0; i < ENEMIES; i++) {
    const Fighter &e = enemies[i];
    if (e.state == Fighter::GONE || e.state == Fighter::DIE || e.pos.y < -1.2f) continue;
    const float d = dist(e.pos, k.pos);
    if (d < 3.6f && e.pos.y < 1) close++;
    const float s = d - (i == target ? 0.8f : 0) + 0.4f * std::fabs(wrapAngle(yawOf(e.pos - k.pos) - k.yaw)) + (e.pos.y > 1.5f ? 3 : 0);
    if (s < bestScore) bestScore = s, best = i;
  }
  target = best;
  Fighter *t = best >= 0 ? &enemies[best] : nullptr;
  const vec3f to = t ? flat(t->pos - k.pos) : vec3f{0, 0, 0};
  const float d = t ? length(to) : 99;

  // What is about to hit him?
  if (k.state == Fighter::MOVE || (k.state == Fighter::ACT && attack && !k.struck && k.clock < attack->from * 0.6f)) {
    for (auto &e : enemies) {
      if (e.state != Fighter::ACT || e.noticed) continue;
      const EnemyAttack *a = attackOf(e.who, e.motion);
      if (!a || a->from > 5) continue;
      const float left = a->from - e.at, n = dist(e.pos, k.pos);
      if (left > 0.30f || left < 0.02f || n > a->reach + a->go + 0.5f) continue;
      e.noticed = true;
      const float r = rnd.unit();
      if (r < 0.42f) {
        // Roll: to the side, or past it; where there is room
        const vec3f away = normalize(flat(k.pos - e.pos) + vec3f{0.001f, 0, 0});
        const float turn = rnd.chance(0.5f) ? 1.0f : -1.0f;
        vec3f dir = normalize(away * rnd.range(0.0f, 0.8f) + vec3f{away.z * turn, 0, -away.x * turn});
        const vec3f end = k.pos + dir * 2.8f;
        if (std::fabs(end.x) > LIMIT_X || end.z < LIMIT_Z0 || end.z > LIMIT_Z1) {
          dir = normalize(vec3f{away.z * -turn, 0, -away.x * -turn} + normalize(vec3f{0, 0, 1} - flat(k.pos)) * 0.8f);
        }
        k.state = Fighter::DODGE, k.clock = 0, k.vel = {0, 0, 0};
        k.yaw = yawOf(dir);
        k.play(km::ROLL, 0.05f);
        attack = nullptr;
        fx::dust(k.pos, 0.4f, 2);
        sfx::play(sfx::ROLL, k.pos);
        return;
      }
      if (r < 0.62f) {
        k.yaw = yawOf(e.pos - k.pos);
        k.state = Fighter::ACT, k.clock = 0, attack = nullptr;
        k.play(km::GUARD, 0.05f);
        return;
      }
      if (r < 0.74f) {
        k.state = Fighter::DODGE, k.clock = 0, k.vel = {0, 0, 0};
        k.play(km::BACK, 0.05f);
        attack = nullptr;
        return;
      }
    }
  }

  vec3f go = {0, 0, 0};
  switch (k.state) {
    case Fighter::MOVE: {
      if (!t) {
        // Nobody left: he goes back to the middle and waits
        const vec3f home = vec3f{0, 0, 1.0f} - k.pos;
        if (length(flat(home)) > 0.6f) {
          turnTo(k, yawOf(home), 4, dt);
          go = heading(k.yaw) * 1.1f;
        }
        if (k.hp < 70 && healWait <= 0) {
          k.state = Fighter::ACT, k.clock = 0, k.struck = false, attack = nullptr;
          k.play(km::HEAL), healWait = 12;
          return;
        }
        break;
      }
      turnTo(k, yawOf(to), 8, dt);
      const bool facing = dot(heading(k.yaw), to) > 0.9f * d;
      if (k.hp < 40 && healWait <= 0 && d > 2.6f) {
        k.state = Fighter::ACT, k.clock = 0, k.struck = false, attack = nullptr;
        k.play(km::HEAL), healWait = 12;
        return;
      }
      if (castWait <= 0 && close >= (ENEMIES > 3 ? 3 : 2)) {
        k.state = Fighter::ACT, k.clock = 0, k.struck = false, attack = nullptr;
        k.play(km::CAST, 0.12f), castWait = rnd.range(13, 20);
        sfx::play(sfx::CHARGE, k.pos);
        return;
      }
      if (boltWait <= 0 && facing && d > 3.4f && d < 8 && t->state != Fighter::SPAWN) {
        k.state = Fighter::ACT, k.clock = 0, k.struck = false, attack = nullptr;
        k.play(km::BOLT, 0.1f), boltWait = rnd.range(6, 10);
        return;
      }
      if (facing && breath <= 0 && t->pos.y < 1.0f && t->pos.y > -0.8f) {
        if (d < 2.0f + RADIUS[t->who] * 0.4f) {
          combo = 0;
          startAttack(close >= 2 && rnd.chance(0.40f) ? SPIN : (rnd.chance(0.2f) ? THRUST : SLASHES[0]));
          return;
        }
        if (d < 3.1f && rnd.chance(3.0f * dt)) {
          startAttack(THRUST);
          return;
        }
      }
      if (d > 3.4f) {
        go = heading(k.yaw) * 4.0f;
      } else if (d > 1.75f + RADIUS[t->who] * 0.4f) {
        go = heading(k.yaw) * (breath > 0 ? 0.0f : 1.7f);
      }
      if (breath > 0 && d < 3.4f) {
        // Around it, watching
        const vec3f f = heading(k.yaw);
        go = vec3f{f.z, 0, -f.x} * (k.side * 1.0f) - f * (d < 1.6f ? 0.8f : 0.0f);
      }
      break;
    }
    case Fighter::ACT:
      if (attack) {
        const Attack &a = *attack;
        if (t && k.at < a.from) turnTo(k, yawOf(to), 7, dt);
        const float reachLeft = t ? d - 0.95f - RADIUS[t->who] * 0.5f : 1.0f;
        const float l = lunge(k.at, dt, a.goFrom, a.goTo, a.go);
        if (reachLeft > 0) k.pos = k.pos + heading(k.yaw) * (l < reachLeft ? l : reachLeft);
        if (!k.struck && k.at >= a.goFrom) {
          k.struck = true;
          sfx::play(a.damage > 20 ? sfx::SWING2 : sfx::SWING, k.pos, 0.8f, rnd.range(0.92f, 1.1f));
        }
        if (k.at >= a.from && k.at - dt <= a.to) {
          strike(a);
          if (&a == &SLASHES[2] && k.at - dt < a.from) {
            const vec3f p = k.pos + heading(k.yaw) * 1.35f;
            fx::dust(p, 0.5f, 3), fx::sparks(p, {0, 1, 0}, 5);
            sfx::play(sfx::SLAM, p, 0.45f, 1.5f);
            if (shake < 0.06f) shake = 0.06f;
          }
        }
        // The next cut of the row
        const bool cut = &a >= &SLASHES[0] && &a <= &SLASHES[1];
        if (cut && k.at > 0.46f && t && d < 2.7f && combo < 2) {
          if (goOn < 0) goOn = rnd.chance(0.8f);
          if (goOn == 1) {
            combo++;
            startAttack(SLASHES[combo]);
            goOn = -1;
            return;
          }
        }
      } else if (k.motion == km::CAST) {
        if (k.at < 0.85f && rnd.chance(18 * dt)) fx::rise(swordTip(), 0xFFFFE8A0u, 1);
        if (!k.struck && k.at >= 0.92f) k.struck = true, blast();
      } else if (k.motion == km::BOLT) {
        if (t) turnTo(k, yawOf(to), 8, dt);
        if (!k.struck && k.at >= 0.30f) {
          k.struck = true;
          const vec3f p = k.pos + heading(k.yaw) * 0.75f + vec3f{0, 1.35f, 0};
          const vec3f aim = t ? t->pos + vec3f{0, HEIGHT[t->who], 0} - p : heading(k.yaw);
          fx::shoot(true, p, normalize(aim) * 9.0f);
          fx::burst(p, 0.5f, 0xFFB0D0FFu);
          sfx::play(sfx::BOLT, p);
        }
      } else if (k.motion == km::HEAL) {
        if (!k.struck && k.at >= 0.62f) {
          k.struck = true, k.hp = HEALTH[KNIGHT];
          fx::rise(k.pos, 0xFF80FFA0u, 22), fx::ring(k.pos, 0.95f, 0.7f, 0xFF60E090u, true);
          sfx::play(sfx::HEAL, k.pos);
        }
      }
      if (k.done()) {
        // A breath between two attacks
        breath = attack ? rnd.range(0.15f, 0.8f) : 0.1f;
        k.side = rnd.chance(0.5f) ? 1.0f : -1.0f;
        k.state = Fighter::MOVE, k.clock = 0, goOn = -1, attack = nullptr;
        k.play(km::IDLE, 0.15f, true);
      }
      break;
    case Fighter::DODGE: {
      const float l = k.motion == km::ROLL ? lunge(k.at, dt, 0.03f, 0.56f, 2.8f) : -lunge(k.at, dt, 0.10f, 0.40f, 1.5f);
      k.pos = k.pos + heading(k.yaw) * l;
      if (k.done()) {
        k.state = Fighter::MOVE, k.clock = 0, breath = 0;
        k.play(km::IDLE, 0.12f, true);
      }
      break;
    }
    case Fighter::HURT:
      if (k.done()) {
        k.state = Fighter::MOVE, k.clock = 0, breath = 0.1f;
        k.play(km::IDLE, 0.15f, true);
      }
      break;
    default: break;
  }
  if (k.state == Fighter::MOVE) {
    // The gait that goes with the speed; the feet keep to the ground
    k.vel = lerp(k.vel, go, clampf(dt * 9, 0, 1));
    const float ahead = dot(k.vel, heading(k.yaw)), v = length(k.vel);
    if (v < 0.25f) k.keep(km::IDLE, 1);
    else if (std::fabs(ahead) < 0.6f * v) k.keep(km::STRAFE, (k.vel.x * std::cos(k.yaw) - k.vel.z * std::sin(k.yaw)) / 1.05f);
    else if (v > 2.5f) k.keep(km::RUN, v / 4.8f);
    else k.keep(km::WALK, ahead / 1.08f);
    k.step += v * dt;
    if (k.step > (v > 2.5f ? 1.3f : 0.55f)) k.step = 0, sfx::play(sfx::STEP, k.pos, v > 2.5f ? 0.55f : 0.35f, rnd.range(0.9f, 1.1f));
  } else {
    k.vel = k.vel * clampf(1 - dt * 6, 0, 1);
  }
  k.pos = k.pos + k.vel * dt;
}

void World::thinkEnemy(Fighter &e, float dt) {
  e.clock += dt, e.wait -= dt;
  const vec3f to = flat(knight.pos - e.pos);
  const float d = length(to);
  const int who = e.who;
  switch (e.state) {
    case Fighter::SPAWN:
      if (who == CRAWLER) {
        e.vel.y -= 12 * dt;
        e.pos.y += e.vel.y * dt;
        if (e.pos.y <= 0) {
          e.pos.y = 0, e.vel = {0, 0, 0};
          fx::dust(e.pos, 0.6f, 4);
          sfx::play(sfx::SLAM, e.pos, 0.4f, 1.6f);
          e.state = Fighter::MOVE, e.clock = 0;
          e.at = 0.84f, e.rate = 1;
        }
      } else {
        const float s = clampf(e.clock / 1.5f, 0, 1);
        e.pos.y = (who == BRUTE ? -2.0f : -2.1f) * (1 - s * s * (3 - 2 * s));
        turnTo(e, yawOf(to), 2, dt);
        if (rnd.chance(8 * dt)) fx::blood(who, {e.pos.x, 0.05f, e.pos.z}, {0, 1.2f, 0}, 2);
        if (s >= 1) e.pos.y = 0, e.state = Fighter::MOVE, e.clock = 0;
      }
      return;
    case Fighter::MOVE: {
      if (who == CRAWLER && !e.loop && !e.done()) return;  // still getting up
      turnTo(e, yawOf(to), who == BRUTE ? 2.2f : 5.0f, dt);
      int busy = 0;
      for (const auto &o : enemies) busy += o.state == Fighter::ACT;
      const bool facing = dot(heading(e.yaw), to) > 0.85f * d;
      if (e.wait <= 0 && facing && busy < 2) {
        const EnemyAttack *a = nullptr;
        if (who == CRAWLER) a = d < BITE.far ? &BITE : (d > LEAP.near && d < LEAP.far ? &LEAP : nullptr);
        else if (who == STALKER) a = d > STAB.near && d < STAB.far && rnd.chance(0.4f) ? &STAB : (d < CLAW.far ? &CLAW : nullptr);
        else a = d < SLAM.far ? (rnd.chance(0.5f) ? &SLAM : &SWEEP) : (d > SPIT.near && d < SPIT.far && rnd.chance(0.7f * dt) ? &SPIT : nullptr);
        if (a) {
          e.state = Fighter::ACT, e.clock = 0, e.struck = false, e.noticed = false;
          e.play(a->motion, 0.10f);
          if (rnd.chance(0.55f)) sfx::play(CRIES[who], e.pos, 0.8f, rnd.range(0.85f, 1.15f));
          return;
        }
      }
      // A creature that sees a blow coming hops back
      if (who == STALKER && knight.state == Fighter::ACT && attack && knight.at < attack->from && d < 2.4f && e.hits != attackId) {
        e.hits = attackId;  // (thinks about it once)
        if (rnd.chance(0.30f)) {
          e.state = Fighter::DODGE, e.clock = 0;
          e.play(sm::DODGE, 0.05f);
          return;
        }
        e.hits = 0;
      }
      // Come nearer when it is its turn, circle until then
      const float hold = who == CRAWLER ? 2.9f : (who == STALKER ? 2.6f : 1.8f);
      const float want = e.wait > 0 || busy >= 2 ? hold : (who == CRAWLER ? 1.2f : (who == STALKER ? 1.5f : 1.6f));
      const vec3f f = d > 0.01f ? to * (1 / d) : vec3f{0, 0, 1}, s = vec3f{f.z, 0, -f.x} * e.side;
      const float fast = who == CRAWLER ? 3.6f : (who == STALKER ? (d > 4 ? 4.0f : 1.5f) : 0.95f);
      vec3f go = f * (clampf((d - want) * 2, -0.6f, 1) * fast);
      if (d < hold + 1.0f && who != BRUTE) go = go + s * (who == CRAWLER ? 1.5f : 0.75f);
      if (rnd.chance(0.25f * dt)) e.side = -e.side;
      e.vel = lerp(e.vel, go, clampf(dt * 6, 0, 1));
      const float v = length(flat(e.vel));
      const float sign = dot(e.vel, heading(e.yaw)) < -0.2f ? -1.0f : 1.0f;
      if (who == CRAWLER) v > 0.3f ? e.keep(cm::RUN, sign * clampf(v / 2.9f, 0.4f, 1.6f)) : e.keep(cm::IDLE, 1);
      else if (who == STALKER) v > 2.4f ? e.keep(sm::RUN, v / 3.9f) : (v > 0.25f ? e.keep(sm::WALK, sign * v / 1.33f) : e.keep(sm::IDLE, 1));
      else v > 0.2f ? e.keep(bm::WALK, sign * v / 0.64f) : e.keep(bm::IDLE, 1);
      if (who == BRUTE) {
        e.step += v * dt;
        if (e.step > 0.42f) e.step = 0, sfx::play(sfx::STEP, e.pos, 0.9f, 0.5f);
      }
      e.pos = e.pos + e.vel * dt;
      return;
    }
    case Fighter::ACT: {
      const EnemyAttack *a = attackOf(who, e.motion);
      if (!a) break;
      if (e.at < a->from - 0.18f) turnTo(e, yawOf(to), who == BRUTE ? 2.0f : 5.0f, dt);
      const float l = lunge(e.at, dt, a->goFrom, a->goTo, a->go);
      if (d > RADIUS[who] + 0.45f) e.pos = e.pos + heading(e.yaw) * l;
      if (a == &SPIT) {
        if (!e.struck && e.at >= 0.64f) {
          e.struck = true;
          const vec3f p = e.pos + heading(e.yaw) * 0.75f + vec3f{0, 1.15f, 0};
          const float t = clampf(d / 6.0f, 0.35f, 1.4f);
          const vec3f aim = knight.pos + knight.vel * 0.3f + vec3f{0, 0.7f, 0} - p;
          fx::shoot(false, p, vec3f{aim.x / t, aim.y / t + 4.9f * t, aim.z / t});
          sfx::play(sfx::SPIT, p);
        }
      } else if (e.at >= a->from && e.at - dt <= a->to) {
        if (a == &SLAM && e.at - dt < a->from + 0.04f && e.at >= a->from + 0.04f) {
          const vec3f p = e.pos + heading(e.yaw) * 1.3f;
          fx::dust(p, 0.9f, 7), fx::ring(p, 1.7f, 0.35f, 0xFF8A8070u, false);
          sfx::play(sfx::SLAM, p);
          if (shake < 0.12f) shake = 0.12f;
        }
        if (!e.struck && d < a->reach + 0.25f && dot(heading(e.yaw), to) > a->arc * d) {
          e.struck = true;
          if (who == CRAWLER) sfx::play(sfx::BITE, e.pos);
          hurtKnight(a->damage, e.pos, a->heavy);
        }
      }
      if (e.done()) e.state = Fighter::MOVE, e.clock = 0, e.wait = rnd.range(0.8f, 2.8f), e.play(0, 0.15f, true);
      return;
    }
    case Fighter::DODGE:
      e.pos = e.pos - heading(e.yaw) * lunge(e.at, dt, 0.12f, 0.44f, 2.0f);
      if (e.done()) e.state = Fighter::MOVE, e.clock = 0, e.wait = rnd.range(0, 0.6f), e.play(0, 0.15f, true);
      return;
    case Fighter::HURT:
      e.pos = e.pos + e.vel * dt;
      e.vel = e.vel * clampf(1 - dt * 7, 0, 1);
      if (e.done()) e.state = Fighter::MOVE, e.clock = 0, e.wait = rnd.range(0.1f, 1.0f), e.play(0, 0.15f, true);
      return;
    case Fighter::DIE:
      e.pos = e.pos + e.vel * dt;
      e.vel = e.vel * clampf(1 - dt * 5, 0, 1);
      if (e.clock > 1.7f && e.clock - dt <= 1.7f) fx::puddle(who, {e.pos.x, 0, e.pos.z}, who == BRUTE ? 1.5f : 1.05f, 3.4f);
      if (e.clock > 2.2f) e.pos.y = -(e.clock - 2.2f) * (who == BRUTE ? 0.75f : 0.5f);
      if (e.clock > 4.0f) {
        e.state = Fighter::GONE;
        fx::rise({e.pos.x, 0, e.pos.z}, 0xFF9080A0u, 5);
      }
      return;
    default: return;
  }
}

// Nobody inside another, nobody in the walls
void World::settle(float dt) {
  (void)dt;
  for (int i = 0; i < ENEMIES; i++) {
    Fighter &a = enemies[i];
    if (a.state == Fighter::GONE || a.state == Fighter::DIE || a.pos.y > 1) continue;
    for (int j = -1; j < i; j++) {
      Fighter &b = j < 0 ? knight : enemies[j];
      if (b.state == Fighter::GONE || b.state == Fighter::DIE) continue;
      const vec3f d = flat(a.pos - b.pos);
      const float n = length(d), r = RADIUS[a.who] + RADIUS[b.who];
      if (n >= r || n < 0.001f || (j < 0 && knight.state == Fighter::DODGE)) continue;
      const vec3f push = d * ((r - n) / n);
      const float share = a.who == BRUTE ? 0.15f : (b.who == BRUTE ? 0.85f : (j < 0 ? 0.7f : 0.5f));
      a.pos = a.pos + push * share, b.pos = b.pos - push * (1 - share);
    }
    a.pos.x = clampf(a.pos.x, -LIMIT_X - 0.2f, LIMIT_X + 0.2f), a.pos.z = clampf(a.pos.z, LIMIT_Z0 - 0.3f, LIMIT_Z1 + 0.3f);
  }
  knight.pos.x = clampf(knight.pos.x, -LIMIT_X, LIMIT_X), knight.pos.z = clampf(knight.pos.z, LIMIT_Z0, LIMIT_Z1);
}

void World::update(float real) {
  if (stop > 0) {
    // The blow lands: everything stands for a moment
    stop -= real;
    real *= 0.06f;
  }
  if (slow > 0) slow -= real, real *= 0.35f;
  shake *= std::exp(-real * 7);
  // In steps: a slow frame must not jump over a blow
  while (real > 0.0001f) {
    const float dt = real > 0.034f ? 0.034f : real;
    real -= dt;
    time += dt;
    knight.advance(dt);
    for (auto &e : enemies) {
      if (e.state != Fighter::GONE) e.advance(dt);
    }
    think(dt);
    for (auto &e : enemies) thinkEnemy(e, dt);
    settle(dt);
    // Shots that arrive
    for (auto &s : fx::shots) {
      if (!s.on) continue;
      if (s.holy) {
        for (auto &e : enemies) {
          if (e.state == Fighter::GONE || e.state == Fighter::DIE || dist(e.pos, s.p) > RADIUS[e.who] + 0.25f || s.p.y > e.pos.y + HEIGHT[e.who] + 0.7f) continue;
          hurtEnemy(e, 24, s.p - s.v * 0.1f, true);
          fx::burst(s.p, 0.9f, 0xFFB0D0FFu), fx::ring({s.p.x, 0, s.p.z}, 0.9f, 0.3f, 0xFF90B8FFu, true);
          s.on = false;
          break;
        }
      } else if (dist(knight.pos, s.p) < 0.5f && s.p.y < 1.9f && knight.state != Fighter::DODGE) {
        s.on = false;
        hurtKnight(10, s.p - s.v * 0.2f, false);
        fx::blood(BRUTE, s.p, {0, 1, 0}, 10);
        sfx::play(sfx::SPLASH, s.p);
      }
    }
    // They keep coming
    spawnWait -= dt;
    if (spawnWait <= 0) {
      const int n = alive();
      for (auto &e : enemies) {
        if (e.state != Fighter::GONE || n >= ALIVE) continue;
        spawn(e);
        break;
      }
      spawnWait = n < 2 ? rnd.range(0.5f, 1.2f) : rnd.range(1.5f, 4.0f);
    }
    if (time > bellAt) bellAt = time + rnd.range(45, 80), sfx::play(sfx::BELL, {0, 7, 20}, 1.6f);
    fx::update(*this, dt);
  }
}

void World::pose(const View &view) {
  Fighter &k = knight;
  k.pose();
  // The cape hangs from the chest: gravity and the wind of the way he goes
  const float ahead = dot(k.vel, heading(k.yaw));
  float want = clampf(ahead * 0.16f, -0.12f, 0.75f);
  if (k.state == Fighter::DODGE) want = k.motion == km::ROLL ? 0.2f : -0.1f;
  capeSpeed += ((want - capeSwing) * 60 - capeSpeed * 9) * 0.033f;
  capeSwing += capeSpeed * 0.033f;
  k.rig.update();
  const mat4f m = k.rig.world(chestNode);
  // (the pitch of the chest: where its up axis leans)
  const float pitch = std::atan2(m.m[6], m.m[5] > 0.05f ? m.m[5] : 0.05f);
  const float wave = 0.05f * std::sin(time * 5) * (0.3f + std::fabs(ahead) * 0.4f);
  const float a = clampf(-pitch - 0.0f, -0.9f, 1.2f);
  k.rig.rotate(capeNodes[0], clampf(a + capeSwing * 0.6f + 0.17f, -0.05f, 1.35f), {1, 0, 0});
  k.rig.rotate(capeNodes[1], clampf(capeSwing * 0.5f + wave, -0.2f, 0.7f), {1, 0, 0});
  k.rig.rotate(capeNodes[2], clampf(capeSwing * 0.35f + wave * 1.5f, -0.2f, 0.6f), {1, 0, 0});
  k.rig.update();
  for (auto &e : enemies) {
    // (who was out of the picture a frame ago, with some margin, is not needed)
    float d;
    if (e.state == Fighter::GONE || !view.sees(e.pos + vec3f{0, 0.8f, 0}, 2.2f, d)) continue;
    e.pose();
    e.rig.update();
  }
}

namespace {
void light(g3::Graphics3D &g, const Actor &a) {
  const float s = chapel::sunAt(a.pos + vec3f{0, 1, 0});
  const float f = a.flash > 0 ? 0.9f : 0;
  if (a.who == KNIGHT) {
    g.enableEnvironmentLight({0.48f + s * 0.26f + f, 0.50f + s * 0.22f + f * 0.8f, 0.56f + s * 0.14f + f * 0.6f, 1});
    g.enableParallelLight(SUN, {0.30f + s * 0.80f, 0.28f + s * 0.70f, 0.26f + s * 0.50f, 1});
  } else {
    // Wet hides: little from all around, much from one side
    g.enableEnvironmentLight({0.44f + s * 0.20f + f, 0.45f + s * 0.17f + f * 0.8f, 0.49f + s * 0.12f + f * 0.6f, 1});
    g.enableParallelLight(SUN, {0.70f + s * 0.65f, 0.70f + s * 0.58f, 0.72f + s * 0.42f, 1});
  }
}
}  // namespace

void World::put(g3::Graphics3D &g, const View &view, int mode, float nearDistance) {
  float d;
  if (mode == 1) {
    // Through his eyes: the arms and the sword, held a little higher
    light(g, knight);
    Actor hands = knight;
    hands.pos = knight.pos + vec3f{0, 0.17f, 0} + heading(knight.yaw) * 0.10f;
    if (knight.state != Fighter::DODGE) hands.put(g, true, 0b1100);
  } else if (view.sees(knight.pos + vec3f{0, 0.95f, 0}, 1.3f, d)) {
    light(g, knight);
    const bool nearer = d < nearDistance * 1.6f;
    if (VIGIL_QUALITY == 2) {
      knight.put(g, nearer, 0b1111);
    } else {
      // The cape and the sword catch the eye, the armour does with less
      knight.put(g, nearer, 0b1010), knight.put(g, false, 0b0101);
    }
  }
  // Only so many of the finer ones, the nearest: the memory for triangles is small
  constexpr int FINE = VIGIL_QUALITY == 2 ? ENEMIES : 0;
  int nearer = 0;
  for (const auto &e : enemies) {
    if (e.state == Fighter::GONE) continue;
    const float r = e.who == CRAWLER ? 1.0f : 1.35f;
    if (!view.sees(e.pos + vec3f{0, e.who == CRAWLER ? 0.5f : 1.0f, 0}, r, d)) continue;
    light(g, e);
    const bool fine = d < nearDistance && nearer < FINE;
    nearer += fine;
    e.put(g, fine, 0b11);
  }
  g.disableEnvironmentLight(), g.disableParallelLight();
}

void World::putShadows(g3::Graphics3D &g, const View &view) {
  static const g3::Material SHADOW = {{0.02f, 0.02f, 0.03f, 0.30f}, {0, 0, 0, 1}, nullptr, g3::BlendMode::ALPHA, 0, 0, 0, 0};
  const auto put = [&](const Fighter &f, float rx, float rz) {
    float d;
    if (f.pos.y < -0.6f || !view.sees({f.pos.x, 0, f.pos.z}, 1, d)) return;
    const float k = 1 / (1 + f.pos.y * 0.5f), c = std::cos(f.yaw), s = std::sin(f.yaw);
    // Two, one in the other, for a soft edge
    for (int l = 0; l < (VIGIL_QUALITY ? 2 : 1); l++) {
      Corner p[8];
      const float w = k * (l ? 0.72f : 1.08f);
      for (int i = 0; i < 8; i++) {
        const float a = -(i + 0.5f) * PI / 4, x = std::cos(a) * -rx * w, z = std::sin(a) * -rz * w;
        p[i] = {{f.pos.x + x * c + z * s, 0.010f + l * 0.003f, f.pos.z - x * s + z * c}, 0, 0, 0xFFFFFFFFu};
      }
      putPolygon(g, view, p, 8, SHADOW);
    }
  };
  put(knight, 0.42f, 0.40f);
  for (const auto &e : enemies) {
    if (e.state == Fighter::GONE || (e.state == Fighter::DIE && e.clock > 1.8f)) continue;
    put(e, e.who == BRUTE ? 0.85f : 0.45f, e.who == BRUTE ? 0.6f : (e.who == CRAWLER ? 0.75f : 0.55f));
  }
}

}  // namespace vigil
