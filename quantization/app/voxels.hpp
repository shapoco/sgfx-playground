#ifndef VOXELS_HPP
#define VOXELS_HPP

// Anything that can say for a point of a lattice whether it is in it, as
// cubes: for things too simple to need a model.

#include <utility>

#include "kit.hpp"

namespace demo {

struct Voxels {
  static constexpr int BYTES = 4096;
  uint8_t *grid;  // BYTES; 0: nothing, else how far it has come (1..255)
  // Puts the cells of nx x ny x nz of `size` at org. age(x, y, z): < 0 not
  // there; from 0 on it breaks through, at rest from 1 on. color(p, seed,
  // cs) may change the metal; move(x, y, z, seed, p): its place
  template <class Age, class Color, class Move>
  void put(Stage &s, const vec3f &org, float size, int nx, int ny, int nz, Age age, Color color, Move move, float fill = FILL) {
    const int sx = (ny + 2) * (nz + 2), sy = nz + 2;
    if (sx * (nx + 2) > BYTES) return;
    for (int i = 0; i < sx * (nx + 2); i++) grid[i] = 0;
    for (int x = 0; x < nx; x++) {
      for (int y = 0; y < ny; y++) {
        for (int z = 0; z < nz; z++) {
          const float a = age(x, y, z);
          if (a >= 0) grid[(x + 1) * sx + (y + 1) * sy + z + 1] = (uint8_t)(1 + minf(a, 1) * 254);
        }
      }
    }
    const int step[6] = {sx, -sx, sy, -sy, 1, -1};
    // From the near side to the far one: what is hidden costs the renderer
    // least when it comes last
    const vec3f mid = {org.x + nx * size * 0.5f, org.y + ny * size * 0.5f, org.z + nz * size * 0.5f}, to = s.eye - mid;
    const int count[3] = {nx, ny, nz}, back[3] = {to.x > 0, to.y > 0, to.z > 0};
    const float far[3] = {std::fabs(to.x) / nx, std::fabs(to.y) / ny, std::fabs(to.z) / nz};
    int o[3] = {0, 1, 2};
    if (far[o[0]] < far[o[1]]) std::swap(o[0], o[1]);
    if (far[o[1]] < far[o[2]]) std::swap(o[1], o[2]);
    if (far[o[0]] < far[o[1]]) std::swap(o[0], o[1]);
    int at[3];
    for (int i = 0; i < count[o[0]]; i++) {
      at[o[0]] = back[o[0]] ? count[o[0]] - 1 - i : i;
      for (int j = 0; j < count[o[1]]; j++) {
        at[o[1]] = back[o[1]] ? count[o[1]] - 1 - j : j;
        for (int l = 0; l < count[o[2]]; l++) {
          at[o[2]] = back[o[2]] ? count[o[2]] - 1 - l : l;
          const int x = at[0], y = at[1], z = at[2];
          const uint8_t *g = grid + (x + 1) * sx + (y + 1) * sy + z + 1;
          if (!*g) continue;
          uint32_t mask = 0;
          for (int k = 0; k < 6; k++) mask |= g[step[k]] != 255 ? 1u << k : 0;
          if (!mask) continue;
          const uint32_t h = g2::hash32((uint32_t)(x | y << 6 | z << 12) + (uint32_t)(size * 64));
          vec3f p = {org.x + (x + 0.5f) * size, org.y + (y + 0.5f) * size, org.z + (z + 0.5f) * size};
          const float k0 = (float)*g * (1.0f / 255);
          float half = size * 0.5f * fill, heat = 0;
          if (k0 < 1) {
            const uint32_t r = g2::hash32(h + (uint32_t)s.tick * 31);
            half *= k0 < 0.3f ? 0.4f + 2.4f * k0 : 1.12f - 0.12f * (k0 - 0.3f) / 0.7f;
            if ((r & 7) == 0) p = p + vec3f{(float)((int)(r >> 4 & 2) - 1), (float)((int)(r >> 5 & 2) - 1), 0} * (size * 0.4f);
            heat = 0.85f * (1 - k0) * (1 - k0);
            mask = 63;
          }
          move(x, y, z, h, p);
          if (s.out(p, half * 1.75f)) continue;
          mask &= s.q.facing(p, {half, half, half});
          if (!mask) continue;
          g2::Color cs[6];
          s.metal(p, h, 0.3f, 1, heat, cs);
          color(p, h, cs);
          s.q.cube(p, half, mask, cs);
        }
      }
    }
  }
  template <class Age>
  void put(Stage &s, const vec3f &org, float size, int nx, int ny, int nz, Age age) {
    put(s, org, size, nx, ny, nz, age, [](const vec3f &, uint32_t, g2::Color *) {}, [](int, int, int, uint32_t, vec3f &) {});
  }
};

// Out of a screen or a wall that faces +z: cells of one layer that rise from
// it by height(x, y, seed), from when(x, y) on. Blocks join when all their
// cells are at rest
template <class When, class Height>
void putRelief(Stage &s, float x0, float y0, float z, float size, int cols, int rows, When when, Height height, Blocks &blocks) {
  auto seed = [](int x, int y) { return g2::hash32((uint32_t)(y * 16 + x)); };
  for (int y = 0; y < rows; y++) {
    for (int x = 0; x < cols; x++) {
      const float age = (s.t - when(x, y)) * 1.6f;
      if (age < 0) continue;
      const uint32_t h = seed(x, y);
      const int n = blocks.size(x, y);
      if (n > 1) {
        const int i = y * cols + x, first = blocks.first(x, y);
        if (first == i) {
          float last = 0;
          for (int k = 0; k < n * n; k++) last = maxf(last, when(x + k % n, y + k / n));
          const float since = (s.t - last - 1.2f - 1.5f * hashf(h + 9)) * 1.6f;
          blocks.code[i] = (uint8_t)((blocks.code[i] & 0x7F) | (since > 0 ? 0x80 : 0));
          if (since > 0) {
            // (it closes up from its cells and draws together)
            const float k = smooth(0, 1, since), half = n * size * 0.5f * mix(1.0f, FILL + 0.05f, k);
            s.cube({x0 + (x + n * 0.5f) * size, y0 + (y + n * 0.5f) * size, z + height(x, y, h) - size * 0.3f * (n - 1)}, half, h + 5, 0.16f * (1 - k), 1, 31, 0.6f);
          }
        }
        if (blocks.code[first] & 0x80) continue;
      }
      const float up = height(x, y, h) * smooth(0, 4, age);
      const vec3f p = {x0 + (x + 0.5f) * size, y0 + (y + 0.5f) * size, z + up};
      // (no sides towards a neighbor that is higher)
      uint32_t mask = 31;
      if (age > 4) {
        const int dx = p.x < s.eye.x ? 1 : -1, dy = p.y < s.eye.y ? 1 : -1;
        auto over = [&](int i, int j) {
          return i >= 0 && i < cols && j >= 0 && j < rows && blocks.size(i, j) == 1 && (s.t - when(i, j)) * 1.6f > 4 && height(i, j, seed(i, j)) >= up;
        };
        if (over(x + dx, y)) mask &= ~3u;
        if (over(x, y + dy)) mask &= ~12u;
      }
      float half = size * 0.5f * FILL, heat = 0;
      if (age < 1) {
        half *= age < 0.3f ? 0.4f + 2.4f * age : 1.12f - 0.12f * (age - 0.3f) / 0.7f;
        heat = 0.8f * (1 - age) * (1 - age);
      }
      s.cube(p, half, h, heat, 1, mask, 0.6f);
    }
  }
}

// Cubes that leave a rectangle of the plane z and come towards the viewer
void putLeaving(Stage &s, float since, int count, float x0, float y0, float z, float size, int cols, int rows, float way);

}  // namespace demo

#endif
