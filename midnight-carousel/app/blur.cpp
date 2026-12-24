#include "blur.hpp"

namespace blur {
namespace {
constexpr uint32_t MASK = 0x07E0F81Fu, ROUND4 = 0x00200801u * 2, ROUND32 = 0x00200801u * 16;
constexpr int MARGIN = 4;  // rows, above and below
inline uint32_t swap(uint32_t v) { return (v >> 8 & 0xFF) | (v & 0xFF) << 8; }
inline uint32_t spread(uint16_t p) { const uint32_t c = swap(p); return (c | c << 16) & MASK; }
inline uint16_t pack(uint32_t s) { return (uint16_t)swap((s | s >> 16) & 0xFFFF); }
}  // namespace

size_t workBytes(int w, int h) { return (size_t)(w / 2) * ((h + 2 * MARGIN) / 2 + 1) * 4; }

void run(const g3::DepthOfField &dof, uint16_t *const *rows, int w, int h, const uint16_t *depth, void *work) {
  const int hw = w / 2, first = MARGIN / 2, count = h / 2 + 3;  // half rows -2 .. h / 2
  uint32_t *const img = (uint32_t *)work;
  // Every second pixel of every second row, the mean of four across
  for (int i = 0; i < count; i++) {
    const uint16_t *r = rows[2 * i];
    uint32_t *out = img + (size_t)i * hw;
    uint32_t b = spread(r[0]), a = b, c = b;           // columns j - 2, j - 1, j
    for (int j = 0; j < hw; j++) {
      const uint32_t d = j + 1 < hw ? spread(r[2 * j + 2]) : c;
      out[j] = ((a + b + c + d + ROUND4) >> 2) & MASK;
      a = b, b = c, c = d;
    }
  }
  const uint8_t *const lut = dof.weights;
  constexpr int SH = g3::DepthOfField::LUT_SHIFT;
  for (int y = 0; y < h; y += 2) {
    const uint32_t *p = img + (size_t)(y / 2 + first - 2) * hw;   // of four down: y / 2 - 2 .. + 1
    const uint32_t *q = p + hw, *u = q + hw, *v = u + hw;
    uint16_t *d0 = rows[y + MARGIN], *d1 = rows[y + 1 + MARGIN];
    const uint16_t *z0 = depth + (size_t)y * w, *z1 = z0 + w;
    for (int j = 0; j < hw; j++, d0 += 2, d1 += 2, z0 += 2, z1 += 2) {
      const uint32_t a = lut[z0[0] >> SH] >> 1, b = lut[z0[1] >> SH] >> 1, c = lut[z1[0] >> SH] >> 1, d = lut[z1[1] >> SH] >> 1;
      if (!(a | b | c | d)) continue;
      const uint32_t s = ((p[j] + q[j] + u[j] + v[j] + ROUND4) >> 2) & MASK;
      if ((a & b & c & d) == 32) {
        const uint16_t o = pack(s);
        d0[0] = d0[1] = d1[0] = d1[1] = o;
      } else {
        auto put = [s](uint16_t &t, uint32_t k) { t = pack(((spread(t) * (32 - k) + s * k + ROUND32) >> 5) & MASK); };
        if (a) put(d0[0], a);
        if (b) put(d0[1], b);
        if (c) put(d1[0], c);
        if (d) put(d1[1], d);
      }
    }
  }
}
}  // namespace blur
