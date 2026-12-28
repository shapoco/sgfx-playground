#ifndef KIT_HPP
#define KIT_HPP

// What the scenes are built with: the camera, the metal of the cubes, models
// that turn into cubes, screens that fill with squares.

#include "cubes.hpp"
#include "model.hpp"

namespace demo {

inline vec3f mix3(const vec3f &a, const vec3f &b, float k) {
  return {mix(a.x, b.x, k), mix(a.y, b.y, k), mix(a.z, b.z, k)};
}
inline float hashf(uint32_t h) { return (float)(g2::hash32(h) & 0xFFFF) * (1.0f / 65535); }

struct Shot {
  float t;
  vec3f eye, at;
  float roll;
};

constexpr float FILL = 0.86f;  // of a cell that a cube takes

// The light of windows and lamps at night, all of it cold
inline Rgb coldLight(uint32_t h) {
  static const Rgb C[4] = {{0.52f, 0.74f, 1.0f}, {0.72f, 0.90f, 1.0f}, {0.36f, 0.62f, 0.95f}, {0.50f, 0.88f, 0.95f}};
  return C[h & 3];
}

// Which cells of a lattice join to larger ones: 2 x 2, 3 x 3, a few 4 x 4,
// here and there, so that a full screen is not the same everywhere
struct Blocks {
  uint8_t *code = nullptr;  // of each cell: bits 0-1, 2-3: how far from the first cell of its block; 4-5: size - 1; 7: joined now
  int cols = 0, rows = 0;
  // aligned: 2 x 2 at even places only. most: the largest size
  void init(Pool &pool, int cols, int rows, uint32_t seed, int most = 3, bool aligned = false);
  int size(int x, int y) const { return code ? (code[y * cols + x] >> 4 & 3) + 1 : 1; }
  // The first cell (the lowest, at the left) of the block of a cell
  int first(int x, int y) const {
    const int i = y * cols + x;
    return i - (code[i] & 3) - (code[i] >> 2 & 3) * cols;
  }
};

struct Stage {
  Ctx &c;
  Quads &q;
  float t;
  int tick;     // the clock of the glitches
  float pulse;  // of the red light, about 0.5..1
  Rgb hot;      // the red light
  vec3f eye, ahead, right, up;
  float reach, slope;
  // Metal: how much light each side gets (+x -x +y -y +z -z), its color, the
  // strength of the sheen, and turns per unit of length of the sheen's bands
  float key[6] = {0.42f, 0.55f, 0.95f, 0.16f, 0.70f, 0.10f};
  Rgb tint = {0.74f, 0.79f, 0.88f};
  float sheen = 0.75f, bands = 0.085f;
  // What the lattice fades to with the distance (fogFrom..fogTo)
  Rgb fog = {0.012f, 0.014f, 0.020f};
  float fogFrom = 0, fogTo = 0;

  Stage(Ctx &c, Quads &q, float t);
  // Opens the 3D scene with this camera
  void look(const vec3f &eye, const vec3f &at, float roll, float fov = 36, float zNear = 1, float zFar = 120);
  template <int N>
  void look(const Shot (&shots)[N], float fov = 36, float zNear = 1, float zFar = 120, float sway = 1) {
    lookShots(shots, N, fov, zNear, zFar, sway);
  }
  void done() {
    q.flush();
    c.end3d();
  }
  // Outside the picture?
  bool out(const vec3f &p, float radius) const {
    const vec3f d = p - eye;
    const float along = g3::dot(d, ahead);
    const vec3f off = d - ahead * along;
    const float most = along * reach + radius * slope;
    return along < -radius || g3::dot(off, off) > most * most;
  }
  bool project(const vec3f &p, float &x, float &y, float &depth) const;
  void glow(const vec3f &p, float radius, float level);  // radius in units of the scene
  Rgb fogged(const Rgb &col, const vec3f &p) const;
  void metal(const vec3f &p, uint32_t seed, float glow, float amb, float heat, g2::Color *out) const;
  // A cube of metal, if it can be seen
  void cube(const vec3f &p, float half, uint32_t seed, float heat = 0, float amb = 1, uint32_t mask = 63,
            float glow = 0.3f);
  void sky(const Rgb &col) { c.g3d.setClearColor({col.r, col.g, col.b, 1}); }

 private:
  void lookShots(const Shot *shots, int n, float fov, float zNear, float zFar, float sway);
};

// The triangles of a mesh that `skip` does not leave out
struct Batch {
  g3::Vertex *v;
  uint16_t *index;
  int n = 0;
  void tri(uint16_t a, uint16_t b, uint16_t c) { index[n++] = a, index[n++] = b, index[n++] = c; }
  void flush(g3::Graphics3D &g, int verts) {
    if (!n) return;
    const g3::VertexBuffer vb = {(uint16_t)verts, v};
    const g3::Primitive p = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)n, &vb, index, nullptr};
    g.putPrimitive(p);
    n = 0;
  }
};

// A model on its way into cubes at `front` (0: nothing yet, about 2: closed
// up). Room for its vertices and indices comes from the scene.
struct ModelView {
  const Model &m;
  Batch b;
  float front;
  vec3f at = {0, 0, 0};
};
// Its mesh: shade(vertex) gives the color, move(vertex, position) may move it
template <class Shade, class Move>
void putMesh(Stage &s, ModelView &w, Shade shade, Move move) {
  const Model &m = w.m;
  auto snap = [&](float v, float o) { return (float)g3::floorInt((v - o) / m.cell + 0.5f) * m.cell + o; };
  for (int i = 0; i < m.verts; i++) {
    const ModelVert &a = m.vert[i];
    vec3f p = {a.p[0] * m.unit, a.p[1] * m.unit, a.p[2] * m.unit};
    move(a, p);
    Rgb col = shade(a);
    const float d = a.t * MODEL_TIME - w.front;
    if (d < 0.13f) {
      // Rounding begins: the vertex flickers between where it is and the
      // nearest point of the lattice
      const uint32_t h = g2::hash32((uint32_t)(i * 131 + s.tick * 7919));
      if ((float)(h & 255) > (d - 0.01f) * 2400) p = {snap(p.x, m.origin[0]), snap(p.y, m.origin[1]), snap(p.z, m.origin[2])};
      col = mixRgb(col, s.hot, 0.65f * clamp01(1 - d * 9));
    }
    w.b.v[i].position = p + w.at;
    w.b.v[i].color = toColor(col);
  }
  for (int i = 0; i < m.tris; i++) {
    const uint16_t *x = m.tri + i * 3;
    int last = m.vert[x[0]].t;
    if (m.vert[x[1]].t > last) last = m.vert[x[1]].t;
    if (m.vert[x[2]].t > last) last = m.vert[x[2]].t;
    if (w.front > last * MODEL_TIME + 0.035f) continue;
    w.b.tri(x[0], x[1], x[2]);
  }
  w.b.flush(s.c.g3d, m.verts);
}
// The red inside, as far as it has been taken
void putCore(Stage &s, ModelView &w);

// Its cubes. adjust(cell, seed, age, p, half, mask, heat) may change those of
// the smallest size; hidden(p, radius): not to be seen
template <class Adjust, class Hidden>
void putCells(Stage &s, const ModelView &w, Adjust adjust, Hidden hidden) {
  const Model &m = w.m;
  for (int l = 0; l < 3; l++) {
    const float size = m.cell * (float)(1 << l), gap = FILL + (l > 0 ? 0.03f : 0) + (l > 1 ? 0.02f : 0);
    for (int i = 0; i < m.cellCount[l]; i++) {
      const ModelCell &a = m.cells[l][i];
      const float from = a.t * MODEL_TIME;
      if (w.front < from) break;  // (in the order of time)
      const float end = a.end == 255 ? 99 : a.end * MODEL_TIME;
      if (w.front >= end) continue;
      const uint32_t h = g2::hash32((uint32_t)(a.x | a.y << 6 | a.z << 12) + (uint32_t)(size / m.cell * 80));
      vec3f p = {m.origin[0] + (a.x + 0.5f) * size, m.origin[1] + (a.y + 0.5f) * size, m.origin[2] + (a.z + 0.5f) * size};
      const float age = (w.front - from) * (1 / 0.05f);
      float half = size * 0.5f * gap, heat = 0;
      uint32_t mask = a.mask;
      if (l > 0) {
        // It closes up from eight and draws together
        const float k0 = smooth(0, 1, age);
        half = size * 0.5f * mix(1.0f, gap, k0);
        heat = 0.16f * (1 - k0) * (1 - k0);
      } else if (adjust(a, h, age, p, half, mask, heat)) {
      } else if (age < 1.6f) {
        // It breaks through: too large, out of its place, red
        const uint32_t j = g2::hash32(h + (uint32_t)s.tick * 31);
        const float k0 = clamp01(age / 1.6f);
        half *= k0 < 0.3f ? 0.4f + 2.4f * k0 : 1.12f - 0.12f * (k0 - 0.3f) / 0.7f;
        if ((j & 7) == 0) p = p + vec3f{(float)((int)(j >> 4 & 2) - 1), (float)((int)(j >> 5 & 2) - 1), 0} * (m.cell * 0.5f);
        mask = 63;
        heat = 0.9f * (1 - k0) * (1 - k0);
      } else if ((h & 15) == 0) {
        // Some never find rest
        p.z += 0.22f * (0.5f + 0.5f * sinT(s.t * 0.2f + (h >> 8 & 255) / 255.0f)) * size;
        mask = 63;
      }
      p = p + w.at;
      if (hidden(p, half * 1.75f)) continue;
      if (end < 9 && end - w.front < 0.03f && half < size * 0.5f) half = mix(half, size * 0.5f, 1 - (end - w.front) / 0.03f);
      const uint32_t f = mask & s.q.facing(p, {half, half, half});
      if (!f) continue;
      g2::Color cs[6];
      s.metal(p, h, a.glow * (1.0f / 255), a.amb * (1.0f / 255), heat, cs);
      s.q.cube(p, half, f, cs);
    }
  }
}
inline void putCells(Stage &s, const ModelView &w) {
  putCells(
      s, w, [](const ModelCell &, uint32_t, float, vec3f &, float &, uint32_t &, float &) { return false; },
      [&](const vec3f &p, float r) { return s.out(p, r); });
}

// A screen that faces +z: squares over it from when(x, y) on, red between
// them. gone(x, y, seed): that one has left it as a cube. The squares of a
// block join some time after the last of them has come
template <class When, class Gone>
void putSquares(Stage &s, float x0, float y0, float z, float size, int cols, int rows, When when, Gone gone,
                float lift = 0.02f, Blocks *blocks = nullptr) {
  const g2::Color red = toColor(s.hot * s.pulse);
  auto square = [&](float cx, float cy, float wide, uint32_t h, float age) {
    // (one of a block draws together from the whole of its cells)
    const float r = wide * 0.5f * (wide > size ? mix(1.0f, FILL + 0.05f, smooth(0, 3, age)) : FILL * (age < 1 ? (g2::hash32(h + s.tick) & 3) * 0.33f : 1));
    if (r <= 0) return;
    g2::Color cs[6];
    s.metal({cx, cy, 0}, h, 0, 0.9f, wide > size ? 0.5f * (1 - smooth(0, 4, age)) : clamp01(1.2f - age * 0.5f), cs);
    s.q.rect(cx - r, cy - r, cx + r, cy + r, z + lift, cs[4]);
  };
  for (int y = 0; y < rows; y++) {
    int run = -1;
    for (int x = 0; x <= cols; x++) {
      const float from = x < cols ? when(x, y) : 1e9f;
      const bool on = s.t > from;
      if (on && run < 0) run = x;
      if (!on && run >= 0) {
        s.q.rect(x0 + run * size, y0 + y * size, x0 + x * size, y0 + (y + 1) * size, z, red);
        run = -1;
      }
      const uint32_t h = g2::hash32((uint32_t)(y * 16 + x));
      const int n = x < cols && blocks ? blocks->size(x, y) : 1;
      if (n > 1) {
        const int i = y * cols + x, first = blocks->first(x, y);
        if (first == i) {
          float last = from;
          for (int k = 1; k < n * n && last < s.t; k++) last = maxf(last, when(x + k % n, y + k / n));
          const float age = (s.t - last - 0.25f - 0.8f * hashf(h + 9)) * 5;
          blocks->code[i] = (uint8_t)((blocks->code[i] & 0x7F) | (age > 0 ? 0x80 : 0));
          if (age > 0 && !gone(x, y, h)) square(x0 + (x + n * 0.5f) * size, y0 + (y + n * 0.5f) * size, n * size, h + 5, age);
        }
        if (blocks->code[first] & 0x80) continue;
      }
      if (!on || gone(x, y, h)) continue;
      square(x0 + (x + 0.5f) * size, y0 + (y + 0.5f) * size, size, h, (s.t - from) * 5);
    }
  }
}

// The picture breaks where something begins
void glitch(Ctx &c, float strength);
inline float burst(float t, float at, float len) { return t >= at && t < at + len ? 1 - (t - at) / len : 0.0f; }

}  // namespace demo

#endif
