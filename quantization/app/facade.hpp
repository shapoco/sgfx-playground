#ifndef FACADE_HPP
#define FACADE_HPP

// The sides of buildings with many windows: a small picture computed when the
// scene begins, whose texels are windows and walls. A side is one quad,
// however many windows there are.

#include "kit.hpp"

namespace demo {

struct Facade {
  static constexpr int MOST = 24;  // quads at a time
  int w, h, n;
  uint16_t *px;
  g3::Texture tex;
  g3::Material mat;
  g3::Vertex v[MOST * 4];
  uint16_t index[MOST * 6];

  // tinted: the quads have colors of their own
  void init(Pool &pool, int w, int h, bool tinted) {
    this->w = w, this->h = h, n = 0;
    px = pool.take<uint16_t>(w * h);
    if (!px) return;
    tex = g2::makeSurface(g2::PixelFormat::RGB565_SWAPPED, (int16_t)w, (int16_t)h, px);
    mat = {{1, 1, 1, 1}, {0, 0, 0, 1}, &tex, g3::BlendMode::NONE, 0, 0, 0, (tinted ? g3::MaterialFlags::VERTEX_COLOR : 0) | g3::MaterialFlags::TEXTURE};
    for (int i = 0; i < MOST; i++) {
      static const uint8_t K[6] = {0, 1, 2, 0, 2, 3};
      for (int k = 0; k < 6; k++) index[i * 6 + k] = (uint16_t)(i * 4 + K[k]);
    }
  }
  // Windows of ww x wh texels, one every cw x ch, in x0..x0+cols*cw of the
  // picture. lit: how many are; on every fourth floor or so all in a row are
  void paint(int x0, int cols, int cw, int ch, int ww, int wh, const Rgb &wall, const Rgb &glass, float lit, uint32_t seed) {
    if (!px) return;
    for (int y = 0; y < h; y++) {
      const int floor = y / ch;
      const uint32_t f = g2::hash32(seed + floor * 131);
      const bool row = f % 9 < 2;
      const int from = (int)(f >> 8) % cols, run = cols / 3 + (int)(f >> 16) % (cols / 2 + 1);
      for (int x = 0; x < cols * cw; x++) {
        const int at = x / cw;
        Rgb col = wall;
        if (x % cw < ww && y % ch < wh) {
          const uint32_t r = g2::hash32(seed + floor * 131 + at * 17 + 7);
          col = glass;
          if (row && (at - from + cols) % cols < run) col = coldLight(f >> 4) * (0.42f + 0.22f * hashf(f + 1));
          else if (hashf(r) < lit) col = coldLight(r >> 4) * (0.25f + 0.65f * hashf(r + 1) * hashf(r + 2));
        }
        px[y * w + x0 + x] = g2::bswap16(g2::colorToRgb565(toColor(col)));
      }
    }
  }
  // Seen from outside: lower left, lower right, upper right, upper left; in
  // texels, y upwards
  void put(Stage &g, const vec3f &a, const vec3f &b, const vec3f &c, const vec3f &d, float u0, float v0, float u1, float v1, g2::Color col = 0xFFFFFFFF) {
    if (!px) return;
    if (n == MOST) flush(g);
    const vec3f p[4] = {a, b, c, d};
    for (int i = 0; i < 4; i++) {
      g3::Vertex &o = v[n * 4 + i];
      o.position = p[i];
      o.uv = {(i == 1 || i == 2 ? u1 : u0) / w, (i > 1 ? v1 : v0) / h};
      o.color = col;
    }
    n++;
  }
  void flush(Stage &g) {
    if (!n) return;
    const g3::VertexBuffer vb = {(uint16_t)(n * 4), v};
    const g3::Primitive p = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(n * 6), &vb, index, &mat};
    g.c.g3d.putPrimitive(p);
    n = 0;
  }
};

}  // namespace demo

#endif
