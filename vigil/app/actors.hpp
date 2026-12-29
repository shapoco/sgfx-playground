#ifndef VIGIL_ACTORS_HPP
#define VIGIL_ACTORS_HPP

// The characters: their models, how a motion is played, who does what

#include "scene.hpp"

namespace vigil {

enum Who : uint8_t { KNIGHT, CRAWLER, STALKER, BRUTE, WHO_COUNT };

// The motions, by the order in assets/motions.py (models.cpp checks it)
namespace km {
enum { IDLE, WALK, RUN, STRAFE, SLASH1, SLASH2, SLASH3, THRUST, SPIN, BACK, GUARD, HURT, HEAL, CAST, BOLT, ROLL };
}
namespace cm {
enum { IDLE, RUN, LEAP, BITE, HURT, DIE };
}
namespace sm {
enum { IDLE, WALK, RUN, CLAW, STAB, DODGE, HURT, DIE };
}
namespace bm {
enum { IDLE, WALK, SLAM, SWEEP, SPIT, HURT, DIE };
}

struct Model {
  const g3::Scene *scene;
  const g3::rig::Animation *const *animations;
  int animationCount;
  // [near, far][part]: 0 the body, 1 cloth or maw, 2 arms, 3 sword; -1: none
  int8_t parts[2][4];
};
const Model &modelOf(int who);

struct Actor {
  uint8_t who = 0;
  g3::rig::Instance rig;
  vec3f pos = {0, 0, 0}, vel = {0, 0, 0};
  float yaw = 0;
  float flash = 0;  // seconds left of the glow of a hit
  // The motion and the one it takes over from
  int motion = 0, before = 0;
  float at = 0, beforeAt = 0, rate = 1, fade = 0, fadeLength = 1;
  bool loop = true;

  bool init(int who, void *memory, size_t bytes);
  void play(int motion, float fadeSeconds = 0.12f, bool loop = false, float rate = 1);
  void keep(int motion, float rate);  // a gait: starts it unless it is on
  float lengthOf(int m) const;
  bool done() const { return !loop && at >= lengthOf(motion); }
  void advance(float dt);
  void pose();                                            // sets the bones; then rig.update()
  vec3f point(int node, const vec3f &local) const;        // of a bone, in the world
  void put(g3::Graphics3D &g, bool nearer, unsigned parts) const;
};

struct Fighter : Actor {
  enum State : uint8_t { GONE, SPAWN, MOVE, ACT, DODGE, HURT, DIE };
  State state = GONE;
  float hp = 0, clock = 0, wait = 0;  // the time in the state; until the next attack
  bool struck = false;                // this attack has hit (or has been dealt with)
  bool noticed = false;               // the knight has seen it coming
  float side = 1, step = 0, sink = 0;
  uint32_t hits = 0;                  // of an enemy: the knight's attack that hit it last
  void *memory = nullptr;             // of the pose, for any kind of enemy
  size_t memoryBytes = 0;
};

struct Attack {
  int8_t motion;
  float from, to;       // when it hits
  float reach, arc;     // how far, and the cosine of half the angle
  float damage;
  float goFrom, goTo, go;  // it carries the attacker that far between these times
};

struct World {
  static constexpr int ENEMIES = VIGIL_QUALITY == 2 ? 5 : (VIGIL_QUALITY == 1 ? 4 : 3);
  Random rnd = {0x9E3779B9u};
  float time = 0;
  Fighter knight, enemies[ENEMIES];
  int target = -1;
  // of the knight
  const Attack *attack = nullptr;
  uint32_t attackId = 0;
  int combo = 0, goOn = -1;  // cuts in a row; whether another follows (-1: not yet decided)
  float breath = 0;          // until he attacks again
  float castWait = 6, boltWait = 3, healWait = 0;
  float capeSwing = 0, capeSpeed = 0;
  float spawnWait = 0.5f;
  int kills = 0;
  float bellAt = 8;
  // What the whole picture feels
  float stop = 0, slow = 0, shake = 0;

  bool init();
  void update(float dt);  // of real time
  void pose(const View &view);  // (as it was)
  void put(g3::Graphics3D &g, const View &view, int mode, float nearDistance);
  void putShadows(g3::Graphics3D &g, const View &view);
  vec3f swordTip() const, swordBase() const;

 private:
  void think(float dt);
  void thinkEnemy(Fighter &e, float dt);
  void spawn(Fighter &e);
  void strike(const Attack &a);
  void hurtEnemy(Fighter &e, float damage, const vec3f &from, bool heavy);
  void hurtKnight(float damage, const vec3f &from, bool heavy);
  void startAttack(const Attack &a);
  void blast();
  void settle(float dt);
  int alive() const;
};

// The trail of the blade, sparks, blood, smoke, magic
namespace fx {
void reset();
void update(World &w, float dt);
void put(g3::Graphics3D &g, const View &view, const World &w, bool firstPerson);
void trail(const vec3f &base, const vec3f &tip, bool on);
void sparks(const vec3f &p, const vec3f &dir, int n);
void blood(int who, const vec3f &p, const vec3f &dir, int n);
void dust(const vec3f &p, float size, int n);
void puddle(int who, const vec3f &p, float size, float seconds);
void ring(const vec3f &p, float to, float seconds, uint32_t color, bool glow);
void burst(const vec3f &p, float size, uint32_t color);  // a short star of light
void rise(const vec3f &p, uint32_t color, int n);        // motes that go up
void pillar(const vec3f &p, float seconds);
void shoot(bool holy, const vec3f &p, const vec3f &v);
struct Shot {
  bool on, holy;
  vec3f p, v;
  float age;
};
extern Shot shots[4];
}  // namespace fx

namespace camera {
void update(View &view, const World &w, int mode, float dt, float aspect, bool cut);
}

namespace sfx {
enum Sound : uint8_t { SWING, SWING2, HIT, HIT2, BLOCK, STEP, ROLL, CRAWLER_CRY, STALKER_CRY, BRUTE_CRY, BITE, CRAWLER_DIE, STALKER_DIE, BRUTE_DIE, SLAM, SPIT, SPLASH, CHARGE, BLAST, BOLT, HEAL, GRUNT, BELL, COUNT };
constexpr int RATE = 16000;
void listen(const vec3f &p);                                  // where the ears are
void play(Sound s, const vec3f &at, float volume = 1, float pitch = 1);
void setVolume(float v);
void mix(int16_t *out, int n);                                // from the task of the loudspeaker
}  // namespace sfx

}  // namespace vigil

#endif
