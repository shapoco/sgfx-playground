#ifndef POCKET_TANK_SIM_HPP
#define POCKET_TANK_SIM_HPP

// The water: incompressible flow with a free surface on a small grid
// (staggered velocities, level set, pressure by over-relaxation started from
// the last solution). No particles: the surface stays smooth, which is what
// the refraction needs, and the cost depends on the grid only.
//
// Units: cells and seconds. Sample (i, j, k) lies in the middle of cell
// (i, j, k); cells 1..NX, 1..NY, 1..NZ are the tank, 0 and N+1 lie behind its
// walls and mirror their neighbors. x is right, y up the screen, z towards
// the screen (its glass is the wall behind cell NZ).

#include <cmath>
#include <cstdint>
#include <cstring>

namespace tank {

// (the built-in ones become single instructions where there are such)
inline float big(float a, float b) { return __builtin_fmaxf(a, b); }
inline float small(float a, float b) { return __builtin_fminf(a, b); }
inline float lim(float v, float a, float b) { return small(big(v, a), b); }

inline float inv(float x) { return 1.0f / x; }
inline float root(float x) { return std::sqrt(x); }

template <int NX_, int NY_, int NZ_>
struct Sim {
  static constexpr int NX = NX_, NY = NY_, NZ = NZ_;
  static constexpr int SX = NX + 2, SY = NY + 2, SZ = NZ + 2;
  static constexpr int DY = SX, DZ = SX * SY, N = SX * SY * SZ;
  static constexpr int D[3] = {1, DY, DZ};
  static constexpr int L[3] = {NX, NY, NZ};
  static constexpr float FAR = 3.0f;  // the level set is a distance up to here

  float u[3][N];   // on the face between cell n and n - D[c]
  float phi[N];    // distance to the surface, > 0 in the water
  float p[N];
  float tmp[3][N];
  uint8_t known[3][N];
  uint16_t wet[NX * NY * NZ], band[NX * NY * NZ];
  float inv[NX * NY * NZ], rhs[NX * NY * NZ];
  int wets, bands;
  float target, lastDt, volumeNow;
  uint32_t resets;
  uint32_t us[5];  // time per part, when a clock is given
  uint32_t (*clock)();

  static constexpr int at(int i, int j, int k) { return i + SX * (j + SY * k); }

  // Calm water, `fill` of the volume, on the side of -y
  void reset(float fill = 0.5f) {
    std::memset(u, 0, sizeof u), std::memset(p, 0, sizeof p), std::memset(tmp, 0, sizeof tmp);
    for (int k = 0; k < SZ; k++)
      for (int j = 0; j < SY; j++)
        for (int i = 0; i < SX; i++) phi[at(i, j, k)] = lim(NY * fill - ((float)j - 0.5f), -FAR, FAR);
    mirror(phi);
    target = NX * NY * NZ * fill;
    volumeNow = target;
    lastDt = 0;
  }

  // One step; g in cells / s^2
  void step(float dt, const float g[3], int iterations) {
    uint32_t t0 = clock ? clock() : 0;
    auto lap = [&](int i) {
      if (clock) {
        const uint32_t t = clock();
        us[i] += t - t0, t0 = t;
      }
    };
    moveSurface(dt);
    redistance();
    lap(0);
    moveVelocity(dt, g);
    lap(1);
    project(iterations, lastDt > 0 ? dt / lastDt : 1.0f, 3.0f / dt, g, dt);
    lastDt = dt;
    lap(2);
    extend();
    slip();
    lap(3);
    // Never leave a picture of not-a-number behind
    // (by its bits: the compiler may take it that there is none)
    uint32_t bits;
    std::memcpy(&bits, &volumeNow, sizeof bits);
    if ((bits & 0x7F800000u) == 0x7F800000u || volumeNow < target * 0.3f || volumeNow > target * 1.7f) reset(target / (NX * NY * NZ)), resets++;
  }

  // Along one axis, anywhere in the water; cells per second
  float fastest() const {
    float v = 0;
    for (int n = 0; n < N; n++)
      if (phi[n] > 0) v = big(v, big(std::fabs(u[0][n]), big(std::fabs(u[1][n]), std::fabs(u[2][n]))));
    return v;
  }

  // Trilinear; x, y, z in cells
  static inline float sample(const float *f, float x, float y, float z) {
    const int i = (int)x, j = (int)y, k = (int)z;
    x -= (float)i, y -= (float)j, z -= (float)k;
    const float *a = f + at(i, j, k), *b = a + DZ;
    const float a0 = a[0] + x * (a[1] - a[0]), a1 = a[DY] + x * (a[DY + 1] - a[DY]);
    const float b0 = b[0] + x * (b[1] - b[0]), b1 = b[DY] + x * (b[DY + 1] - b[DY]);
    const float c0 = a0 + y * (a1 - a0), c1 = b0 + y * (b1 - b0);
    return c0 + z * (c1 - c0);
  }

 private:
#define TANK_CELLS                 \
  for (int k = 1; k <= NZ; k++)    \
    for (int j = 1; j <= NY; j++)  \
      for (int i = 1, n = at(1, j, k); i <= NX; i++, n++)

  static void mirror(float *f) {
    for (int k = 1; k <= NZ; k++)
      for (int j = 1; j <= NY; j++) {
        float *r = f + at(0, j, k);
        r[0] = r[1], r[NX + 1] = r[NX];
      }
    for (int k = 1; k <= NZ; k++) {
      std::memcpy(f + at(0, 0, k), f + at(0, 1, k), SX * sizeof(float));
      std::memcpy(f + at(0, NY + 1, k), f + at(0, NY, k), SX * sizeof(float));
    }
    std::memcpy(f, f + DZ, DZ * sizeof(float));
    std::memcpy(f + DZ * (NZ + 1), f + DZ * NZ, DZ * sizeof(float));
  }

  void moveSurface(float dt) {
    float *q = tmp[0];
    const float h = 0.5f * dt;
    bands = 0;
    TANK_CELLS {
      if (std::fabs(phi[n]) >= FAR - 0.05f) {
        q[n] = phi[n];
        continue;
      }
      band[bands++] = (uint16_t)n;
      const float x = (float)i - h * (u[0][n] + u[0][n + 1]), y = (float)j - h * (u[1][n] + u[1][n + DY]),
                  z = (float)k - h * (u[2][n] + u[2][n + DZ]);
      q[n] = sample(phi, lim(x, 0.5f, NX + 0.5f), lim(y, 0.5f, NY + 0.5f), lim(z, 0.5f, NZ + 0.5f));
    }
    std::memcpy(phi, q, sizeof phi);
    mirror(phi);
  }

  // Back to a distance, by a step along its gradient, and to the volume there
  // was at the start
  void redistance() {
    float *const q = tmp[1];
    float v = 0, area = 0;
    TANK_CELLS {
      const float *const f = phi + n;
      const float c = f[0];
      // Outward the slope counts that leads away from the surface
      const float side = c >= 0 ? 1.0f : -1.0f;
      const float mx = big(big(side * (c - f[-1]), side * (c - f[1])), 0.0f);
      const float my = big(big(side * (c - f[-DY]), side * (c - f[DY])), 0.0f);
      const float mz = big(big(side * (c - f[-DZ]), side * (c - f[DZ])), 0.0f);
      // (the sign is soft near the surface, so that this does not move it)
      const float s = std::fabs(c) > 1.5f ? side : c * tank::inv(root(c * c + 0.5f));
      const float d = lim(c - 0.4f * s * (root(mx * mx + my * my + mz * mz) - 1.0f), -FAR, FAR);
      q[n] = d;
      const float in = lim(d + 0.5f, 0.0f, 1.0f);
      v += in;
      area += (in > 0 && in < 1) ? 1.0f : 0.0f;
    }
    volumeNow = v;
    const float more = lim((target - v) / big(area, 1.0f), -0.4f, 0.4f);
    TANK_CELLS phi[n] = lim(q[n] + more, -FAR, FAR);
    mirror(phi);
  }

  void moveVelocity(float dt, const float g[3]) {
    const float q = 0.25f * dt, slow = FRICTION * dt;
    for (int c = 0; c < 3; c++) {
      const int a = (c + 1) % 3, b = (c + 2) % 3, dc = D[c], da = D[a], db = D[b];
      const float *const uc = u[c], *const ua = u[a], *const ub = u[b];
      float *const out = tmp[c];
      const float push = g[c] * dt;
      TANK_CELLS {
        const int at_[3] = {i, j, k};
        if (at_[c] == 1 || big(phi[n], phi[n - dc]) < -1.0f) {
          out[n] = 0;
          continue;
        }
        float x[3] = {(float)i, (float)j, (float)k};
        x[c] -= dt * uc[n];
        x[a] -= q * (ua[n] + ua[n + da] + ua[n - dc] + ua[n + da - dc]);
        x[b] -= q * (ub[n] + ub[n + db] + ub[n - dc] + ub[n + db - dc]);
        x[c] = lim(x[c], 1.0f, L[c] + 0.99f);
        x[a] = lim(x[a], 0.5f, L[a] + 0.5f);
        x[b] = lim(x[b], 0.5f, L[b] + 0.5f);
        const float now = sample(uc, x[0], x[1], x[2]);
        out[n] = now - lim(now, -slow, slow) + push;
      }
    }
    for (int c = 0; c < 3; c++) {
      TANK_CELLS u[c][n] = tmp[c][n];
      // the wall on the far side
      const int a = (c + 1) % 3, b = (c + 2) % 3;
      for (int m = 0; m < L[a] + 2; m++)
        for (int l = 0; l < L[b] + 2; l++) u[c][(L[c] + 1) * D[c] + m * D[a] + l * D[b]] = 0;
    }
  }

  static constexpr float AHEAD = 0.10f;    // see project()
  static constexpr float FRICTION = 3.8f;  // cells / s^2 (0.01 m/s^2): ends the last, slow motion

  // The pressure outside follows from the place of the surface between two
  // samples (ghost fluid): without it the surface would be a staircase. (A
  // lower limit pushes wrongly where the surface passes right by a sample,
  // and keeps the water trembling.)
  static inline float ghost(float air, float water) { return small(-air * tank::inv(big(water, 0.001f)), 300.0f); }

  // No water leaves this faster than `most`, cells per second: beyond a few cells
  // per step (violent shaking) the surface would tear and lose its volume
  void project(int iterations, float scale, float most, const float grav[3], float dt) {
    // What the surface will have risen by at the end of the step weighs on it
    // already now, in part. Without that the shortest waves the grid can hold
    // (about 17 Hz) are too fast for the step: they grow by themselves, and
    // water at rest never comes to rest. `weigh`: per side of a cell.
    float weigh[6];
    for (int d = 0; d < 6; d++) weigh[d] = AHEAD * dt * dt * big((d & 1) ? -grav[d >> 1] : grav[d >> 1], 0.0f);
    wets = 0;
    float *const b = rhs;
    TANK_CELLS {
      if (phi[n] <= 0) {
        p[n] = 0;
        continue;
      }
      float g = 0, out = 0;
      const float f = phi[n];
      const float q[6] = {phi[n - 1], phi[n + 1], phi[n - DY], phi[n + DY], phi[n - DZ], phi[n + DZ]};
      const float v[6] = {-u[0][n], u[0][n + 1], -u[1][n], u[1][n + DY], -u[2][n], u[2][n + DZ]};
      const bool in[6] = {i > 1, i < NX, j > 1, j < NY, k > 1, k < NZ};
      for (int d = 0; d < 6; d++) {
        if (!in[d]) continue;
        if (q[d] > 0) {
          g += 1.0f, out += v[d];
        } else {
          const float near = 1.0f + ghost(q[d], f), yields = tank::inv(1.0f + weigh[d] * near);
          g += near * yields, out += v[d] * yields;
        }
      }
      p[n] *= scale;
      wet[wets] = (uint16_t)n;
      inv[wets] = g > 0 ? tank::inv(g) : 0.0f;
      b[wets] = -out;
      wets++;
    }
    // Samples behind the walls hold 0, so the sum needs no test
    const float w = 1.7f;
    for (int it = 0; it < iterations; it++)
      for (int m = 0; m < wets; m++) {
        float *const c = p + wet[m];
        const float s = c[-1] + c[1] + c[-DY] + c[DY] + c[-DZ] + c[DZ] + b[m];
        *c += w * (s * inv[m] - *c);
      }
    for (int c = 0; c < 3; c++) {
      const int dc = D[c];
      float *const uc = u[c];
      TANK_CELLS {
        const int at_[3] = {i, j, k};
        if (at_[c] == 1) continue;
        const float f1 = phi[n], f0 = phi[n - dc];
        if (f1 > 0) {
          if (f0 > 0) {
            uc[n] -= p[n] - p[n - dc];
          } else {
            const float near = 1.0f + ghost(f0, f1);
            uc[n] = (uc[n] - p[n] * near) * tank::inv(1.0f + weigh[2 * c] * near);
          }
        } else if (f0 > 0) {
          const float near = 1.0f + ghost(f1, f0);
          uc[n] = (uc[n] + p[n - dc] * near) * tank::inv(1.0f + weigh[2 * c + 1] * near);
        }
        uc[n] = lim(uc[n], -most, most);
      }
    }
  }

  // The velocity goes on into the air, two cells far
  void extend() {
    for (int c = 0; c < 3; c++) {
      const int dc = D[c];
      uint8_t *const o = known[c];
      float *const uc = u[c];
      std::memset(o, 0, N);
      int todo = 0;
      TANK_CELLS {
        const int at_[3] = {i, j, k};
        if (at_[c] == 1) continue;
        const float f = big(phi[n], phi[n - dc]);
        if (f > 0) o[n] = 1;
        else if (f > -FAR + 0.05f) band[todo++] = (uint16_t)n;
        else uc[n] = 0;
      }
      for (int layer = 1; layer <= 2; layer++) {
        int left = 0;
        for (int m = 0; m < todo; m++) {
          const int n = band[m];
          float s = 0;
          int count = 0;
          for (int d = 0; d < 3; d++) {
            const int e = D[d];
            if ((uint8_t)(o[n - e] - 1) < layer) s += uc[n - e], count++;
            if ((uint8_t)(o[n + e] - 1) < layer) s += uc[n + e], count++;
          }
          if (count) {
            static constexpr float SHARE[7] = {0, 1, 1 / 2.f, 1 / 3.f, 1 / 4.f, 1 / 5.f, 1 / 6.f};
            uc[n] = s * SHARE[count], o[n] = (uint8_t)(layer + 1);
          } else {
            band[left++] = (uint16_t)n;
          }
        }
        todo = left;
      }
      for (int m = 0; m < todo; m++) uc[band[m]] = 0;
    }
  }

  // Along the walls the water slips
  void slip() {
    for (int c = 0; c < 3; c++)
      for (int d = 0; d < 3; d++) {
        if (d == c) continue;
        const int a = 3 - c - d, top = L[d] * D[d];
        float *const f = u[c];
        for (int m = 0; m < L[a] + 2; m++)
          for (int l = 0; l < L[c] + 2; l++) {
            const int n = m * D[a] + l * D[c];
            f[n] = f[n + D[d]], f[n + top + D[d]] = f[n + top];
          }
      }
  }
#undef TANK_CELLS
};

}  // namespace tank

#endif
