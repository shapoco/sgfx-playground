#ifndef POCKET_TANK_POSE_HPP
#define POCKET_TANK_POSE_HPP

// How the board is held, and where the eye is as seen from it. The method is
// that of virtual_snow_globe (a complementary filter, as in the imu_demo of
// shapoco/xiamocon). The eye stays where it is in the room while the board is
// turned; at the start, and at every tap, it is taken to be right in front of
// the screen, however the board is held.

#include <algorithm>
#include <cmath>

#include "app.hpp"
#include "shapoco/gfx3d/gfx3d.hpp"

namespace tank {

struct Quat {
  float w = 1, x = 0, y = 0, z = 0;
  Quat operator*(const Quat &o) const {
    return {w * o.w - x * o.x - y * o.y - z * o.z, w * o.x + x * o.w + y * o.z - z * o.y, w * o.y - x * o.z + y * o.w + z * o.x,
            w * o.z + x * o.y - y * o.x + z * o.w};
  }
  Quat conjugate() const { return {w, -x, -y, -z}; }
  Quat unit() const {
    const float k = 1.0f / (std::sqrt(w * w + x * x + y * y + z * z) + 1e-12f);
    return {w * k, x * k, y * k, z * k};
  }
  shapoco::gfx3d::vec3f rotate(const shapoco::gfx3d::vec3f &v) const {
    const shapoco::gfx3d::vec3f q = {x, y, z}, t = cross(q, v) * 2.0f;
    return v + t * w + cross(q, t);
  }
  static Quat turn(const shapoco::gfx3d::vec3f &axis, float angle) {
    const float l = std::sqrt(dot(axis, axis)), s = l > 1e-9f ? std::sin(angle * 0.5f) / l : 0;
    return {std::cos(angle * 0.5f), axis.x * s, axis.y * s, axis.z * s};
  }
};

class Pose {
  using vec3f = shapoco::gfx3d::vec3f;
  static constexpr float DEG = 3.14159265f / 180;

 public:
  // The acceleration the sensor feels, in g, along the axes of the screen
  vec3f accel() const { return held_ ? turn_.conjugate().rotate({0, 0, 1}) : accel_; }

  vec3f eye(float distance) const {
    vec3f e = smooth_.conjugate().rotate(toEye_);
    // Never far off to the side, nor behind the screen
    constexpr float LEAST = 0.5f;
    if (e.z < LEAST) {
      const float side = std::sqrt(e.x * e.x + e.y * e.y) + 1e-6f, k = std::sqrt(1 - LEAST * LEAST) / side;
      e = {e.x * k, e.y * k, LEAST};
    }
    return e * distance;
  }

  void face() { toEye_ = turn_.rotate({0, 0, 1}); }
  void release() { held_ = false, known_ = false; }

  // For the preview: pitch 90 is upright, roll turns the picture clockwise,
  // yaw turns the board about the vertical
  void hold(float pitch, float roll, float yaw) {
    if (!held_) toEye_ = Quat::turn({1, 0, 0}, 90 * DEG).rotate({0, 0, 1});
    held_ = true;
    turn_ = Quat::turn({0, 0, 1}, yaw * DEG) * Quat::turn({1, 0, 0}, pitch * DEG) * Quat::turn({0, 0, 1}, -roll * DEG);
    smooth_ = turn_;
  }

  void update(const app::Frame &f) {
    if (held_) return;
    const float dt = std::min(std::max(f.dt, 0.0f), 0.1f);
    // Between two samples of the sensor the last one holds
    if (f.imu.valid) {
      const vec3f a = {f.imu.accel[0], f.imu.accel[1], f.imu.accel[2]};
      // At rest the noise of the sensor would keep the water trembling (0.003 g
      // moves it by half a millimeter): what differs less from the mean than
      // DEAD is left out, and more is let through less that much
      constexpr float DEAD = 0.02f;
      if (!known_) mean_ = a;
      mean_ = mean_ + (a - mean_) * (1 - std::exp(-dt / 0.5f));
      const vec3f d = a - mean_;
      const float off = std::sqrt(dot(d, d));
      accel_ = off > DEAD ? a - d * (DEAD / off) : mean_;
      gyro_ = {f.imu.gyro[0], f.imu.gyro[1], f.imu.gyro[2]};
    }
    const float strength = std::sqrt(dot(accel_, accel_));
    if (!known_) {
      if (f.imu.valid && strength > 0.5f) {
        const vec3f up = accel_ * (1 / strength);
        const vec3f axis = cross(up, {0, 0, 1});
        const float s = std::sqrt(dot(axis, axis));
        turn_ = s > 1e-5f ? Quat::turn(axis, std::atan2(s, up.z)) : (up.z > 0 ? Quat{} : Quat{0, 1, 0, 0});
        smooth_ = turn_;
        face();
        known_ = true;
      }
      return;
    }
    // At rest the sensor shows its own error
    if (dot(gyro_, gyro_) < 9 && std::fabs(strength - 1) < 0.08f) {
      still_ += dt;
      if (still_ > 0.4f) bias_ = bias_ + (gyro_ - bias_) * (1 - std::exp(-dt / 1.5f));
    } else {
      still_ = 0;
    }
    const vec3f w = (gyro_ - bias_) * (0.5f * dt * DEG);
    turn_ = (turn_ * Quat{1, w.x, w.y, w.z}).unit();
    if (std::fabs(strength - 1) < 0.15f) {
      const vec3f up = accel_ * (1 / strength), have = turn_.conjugate().rotate({0, 0, 1});
      const vec3f axis = cross(up, have);
      const float s = std::sqrt(dot(axis, axis));
      if (s > 1e-6f) turn_ = (turn_ * Quat::turn(axis, std::atan2(s, dot(up, have)) * (1 - std::exp(-dt / 0.7f)))).unit();
    }
    const float k = 1 - std::exp(-dt / 0.045f);
    Quat s = smooth_;
    if (s.w * turn_.w + s.x * turn_.x + s.y * turn_.y + s.z * turn_.z < 0) s = {-s.w, -s.x, -s.y, -s.z};
    smooth_ = Quat{s.w + (turn_.w - s.w) * k, s.x + (turn_.x - s.x) * k, s.y + (turn_.y - s.y) * k, s.z + (turn_.z - s.z) * k}.unit();
  }

 private:
  Quat turn_ = Quat::turn({1, 0, 0}, 90 * DEG), smooth_ = turn_;  // from the board to the room; upright without a sensor
  vec3f toEye_ = {0, -1, 0};
  vec3f accel_ = {0, 1, 0}, mean_ = {0, 1, 0}, gyro_ = {}, bias_ = {};
  float still_ = 0;
  bool known_ = false, held_ = false;
};

}  // namespace tank

#endif
