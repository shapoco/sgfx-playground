// The three cameras: behind the knight, through his eyes, everybody from above

#include "actors.hpp"

namespace vigil::camera {

namespace {
float yaw = PI, turn = 0, tilt = 0, eyeY = 1.6f, fov = 0.9f, roll = 0;
vec3f center = {0, 0, 0}, focus = {0, 0, 0};
}  // namespace

void update(View &view, const World &w, int mode, float dt, float aspect, bool cut) {
  const Fighter &k = w.knight;
  const float t = w.time;
  const vec3f jolt = vec3f{std::sin(t * 71), std::sin(t * 83 + 1), std::sin(t * 67 + 2)} * w.shake;
  const auto ease = [&](float rate) { return cut ? 1.0f : 1 - std::exp(-dt * rate); };
  // Where the fight is
  vec3f sum = {0, 0, 0};
  float weight = 0;
  for (const auto &e : w.enemies) {
    if (e.state == Fighter::GONE || e.state == Fighter::DIE) continue;
    const vec3f d = flat(e.pos - k.pos);
    const float q = 1 / (1 + dot(d, d));
    sum = sum + d * q, weight += q;
  }
  if (mode == 0) {
    float want = k.state == Fighter::DODGE ? yaw : k.yaw;
    if (weight > 0 && length(sum) > 0.1f * weight) want = yawOf(sum * (1 / weight) + heading(k.yaw) * 0.8f);
    const float d = wrapAngle(want - yaw);
    yaw = wrapAngle(yaw + d * ease(2.2f));
    focus = lerp(focus, k.pos, ease(9));
    const vec3f f = heading(yaw);
    vec3f eye = focus - f * 2.75f + vec3f{-f.z, 0, f.x} * 0.35f + vec3f{0, 2.55f, 0};
    // (kept inside; what it loses in distance it gains in height)
    const vec3f in = {clampf(eye.x, -4.25f, 4.25f), eye.y, clampf(eye.z, -6.3f, 8.5f)};
    const float lost = length(in - eye);
    eye = in, eye.y += lost * 0.45f;
    view.set(eye + jolt, focus + f * 1.05f + vec3f{0, 0.85f, 0} + jolt * 0.5f, jolt.x * 0.2f, 0.98f, aspect);
  } else if (mode == 1) {
    const Fighter *e = w.target >= 0 ? &w.enemies[w.target] : nullptr;
    float want = k.state == Fighter::DODGE && k.motion == km::ROLL ? yaw : k.yaw, down = -0.10f;
    if (e && e->state != Fighter::GONE) {
      const vec3f d = e->pos + vec3f{0, e->who == CRAWLER ? 0.4f : 1.1f, 0} - (k.pos + vec3f{0, 1.65f, 0});
      down = clampf(std::atan2(d.y, length(flat(d))), -0.42f, 0.45f);
    }
    yaw = wrapAngle(yaw + wrapAngle(want - yaw) * ease(9));
    tilt += (down - tilt) * ease(5);
    float y = 1.66f, lean = 0;
    if (k.state == Fighter::DODGE) {
      const float x = std::sin(clampf(k.at / 0.6f, 0, 1) * PI);
      if (k.motion == km::ROLL) y -= 0.95f * x, lean = 0.35f * x;
    } else if (k.state == Fighter::HURT) {
      lean = 0.22f * std::sin(clampf(k.at / 0.5f, 0, 1) * PI);
    } else if (k.state == Fighter::ACT && k.motion == km::CAST && k.at > 0.8f) {
      y -= 0.36f * smooth(0.8f, 0.95f, k.at) * smooth(1.7f, 1.4f, k.at);
    } else if (k.motion == km::RUN) {
      y += 0.045f * std::cos(k.at / 0.60f * 4 * PI);
    } else if (k.motion == km::WALK) {
      y += 0.02f * std::cos(k.at / 0.96f * 4 * PI);
    }
    eyeY += (y - eyeY) * ease(18);
    roll += (lean - roll) * ease(12);
    // (leans back from what is about to touch his visor)
    static float back = 0;
    float need = 0;
    for (const auto &o : w.enemies) {
      if (o.state == Fighter::GONE || o.state == Fighter::DIE || dot(o.pos - k.pos, heading(yaw)) < 0) continue;
      const float room = length(flat(o.pos - k.pos)) - (o.who == BRUTE ? 1.45f : 1.05f);
      if (-room > need) need = -room;
    }
    back += (clampf(need, 0, 0.8f) - back) * ease(8);
    const vec3f eye = k.pos + heading(yaw) * (0.10f - back) + vec3f{0, eyeY, 0} + jolt * 0.6f;
    const vec3f f = heading(yaw) * std::cos(tilt) + vec3f{0, std::sin(tilt), 0};
    view.set(eye, eye + f + jolt * 0.3f, roll, 1.12f, aspect);
  } else {
    // High up in the nave, slowly around; as narrow as everybody fits in
    vec3f lo = k.pos, hi = k.pos;
    for (const auto &e : w.enemies) {
      if (e.state == Fighter::GONE) continue;
      lo.x = lo.x < e.pos.x ? lo.x : e.pos.x, lo.z = lo.z < e.pos.z ? lo.z : e.pos.z;
      hi.x = hi.x > e.pos.x ? hi.x : e.pos.x, hi.z = hi.z > e.pos.z ? hi.z : e.pos.z;
    }
    const vec3f middle = {(lo.x + hi.x) / 2, 0.6f, (lo.z + hi.z) / 2};
    center = lerp(center, middle, ease(1.8f));
    turn = t * 0.07f;
    vec3f eye = {3.3f * std::cos(turn), 6.1f, 7.0f * std::sin(turn)};
    // The widest angle anybody is seen at from the middle of the picture
    View v;
    v.set(eye, center, 0, 1, aspect);
    float most = 0;
    const auto fit = [&](const Fighter &f, float r) {
      for (int i = 0; i < 2; i++) {
        const vec3f d = vec3f{f.pos.x, i ? 1.9f : 0.0f, f.pos.z} - v.eye;
        const float z = dot(d, v.forward);
        if (z < 0.5f) continue;
        const float x = (std::fabs(dot(d, v.right)) + r) / (z * aspect), y = (std::fabs(dot(d, v.up)) + r * 0.4f) / z;
        most = x > most ? x : most, most = y > most ? y : most;
      }
    };
    fit(k, 0.6f);
    for (const auto &e : w.enemies) {
      if (e.state != Fighter::GONE) fit(e, 0.7f);
    }
    fov += (clampf(2 * std::atan(most) + 0.03f, 0.55f, 1.35f) - fov) * ease(2.5f);
    view.set(eye + jolt * 0.7f, center + jolt * 0.7f, 0, fov, aspect);
  }
}

}  // namespace vigil::camera
