#ifndef KAGAMI_SIM_HPP
#define KAGAMI_SIM_HPP

// How the four parts move: rigid bodies in the box, with magnets where they
// belong together. Parts that have snapped together are one body (nothing
// inside can wobble or drift); each joint knows the blow it had to pass on,
// and gives way when that is too much.

#include "world.hpp"

namespace kagami {

// What can be tuned while it runs (serial command `set`)
struct Tuning {
  float gravity = 981;     // cm/s^2 for 1 g of the sensor
  float shake = 1.0f;      // how much more than gravity a shake counts
  float pull = 3000;       // of the magnets when they touch, cm/s^2
  float reach = 4.6f;      // cm
  // The blow a joint stands, cm/s. In so small a box a fall is as hard as a
  // shake: so it is the shaking, as the sensor feels it, that weakens the
  // joints, from `calm` (g beyond gravity) down to `hold` at `wild`
  float hold = 420, firm = 2600;
  float calm = 0.7f, wild = 2.6f;
  float rest = 0.7f;       // seconds a magnet does nothing after it was torn off
  float grace = 1.6f;      // seconds the finished work cannot break
};

// One reading of the motion sensor, axes as the box
struct Motion {
  vec3f accel;  // g; at rest it points up
  vec3f gyro;   // rad/s
};

struct Event {
  enum Type : uint8_t { HIT_WALL, HIT_PART, SNAP, BREAK, COMPLETE, RUIN } type;
  uint8_t part;
  float strength;  // HIT: speed, cm/s
  vec3f at;
};

class Sim {
 public:
  static constexpr int PORTS = 6, JOINTS = 3, EVENTS = 32;
  static constexpr float STEP = 1.0f / 240;
  Tuning tune;

  void reset(uint32_t seed);
  // Moves on by STEP
  void step(const Motion &m);
  Pose pose(int part) const { return parts_[part].world; }
  bool complete() const { return complete_; }
  // The finished work, or part of it, for a look (command `make`)
  void assemble(int order, const Pose &sanpo);
  vec3f middle() const;  // of the assembly that holds the sanpo

  Event events[EVENTS];
  int eventCount = 0;
  // For tests
  float shaken() const { return shaken_; }
  int joints() const { return jointCount_; }
  float energy() const;
  float worstLoad = 0;
  // The parts in the order they hang together, from the sanpo: "S12D"
  void chain(char out[8]) const;

 private:
  struct Port {
    int part;
    vec3f at, normal;  // of the part
    float cold;        // seconds until it pulls again
    int joint;         // -1: free
  };
  struct Part {
    Pose world, local;  // local: in its assembly
    int body;
    float quiet;  // since the last sound
  };
  struct Body {
    bool used;
    Pose pose;  // at: the center of mass
    vec3f v, w;
    float mass, inv;
    float in[6];  // the inverse inertia, own axes: xx yy zz xy xz yz
    vec3f v0, w0;  // before the contacts of this step
  };
  struct Joint {
    int a, b;  // ports
    float load;
  };
  struct Contact {
    int a, b;    // bodies; b -1: a wall
    int pa, pb;  // parts
    vec3f at, n;  // n: from b to a
    float depth, bounce, friction;
    vec3f ra, rb, t[2];
    float mn, mt[2], jn, jt[2], aim;
  };
  static constexpr int CONTACTS = 96;

  vec3f turnInverse(const Body &b, const vec3f &t) const;
  void gather(int body);
  void weigh(int body);
  void place(int body);
  vec3f portAt(const Port &p) const { return parts_[p.part].world(p.at); }
  vec3f portNormal(const Port &p) const { return parts_[p.part].world.turn.rotate(p.normal); }
  uint32_t side(int joint) const;  // the parts beyond its port b
  void magnets(float h);
  void join(int a, int b);
  void settle(float h);
  void part(int joint, float kick);
  void collide();
  void touch(int pa, int pb, const vec3f &at, const vec3f &n, float depth);
  void solve(float h);
  void loads(float h);
  void check();
  void tell(Event::Type t, int part, float strength, const vec3f &at);

  Part parts_[KINDS];
  Body bodies_[KINDS];
  Port ports_[PORTS];
  Joint joints_[JOINTS];
  int jointCount_ = 0;
  Contact contacts_[CONTACTS];
  int contactCount_ = 0;
  vec3f gyro_ = {0, 0, 0};
  float shaken_ = 0;  // g beyond gravity, the most of the last moments
  bool complete_ = false;
  float completeFor_ = 0;
  Random random_;
};

}  // namespace kagami

#endif
