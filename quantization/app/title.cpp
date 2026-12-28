// TITLE: white letters on black. A part of them is rounded to squares; that
// is where it ends.

#include "scenes.hpp"
#include "title_font.hpp"

namespace demo {
namespace {
struct State {
  uint16_t *px;  // the letters, w x h
  int w, h, top, cell, cols, rows, x0;
  uint8_t cover[80 * 14];  // of each cell, 0..255
  uint8_t on[80 * 14];     // 1: rounded
  uint8_t level;           // 0..32
};
State *s;
constexpr float T_IN = 1.5f, T_ROUND = 6.0f, T_LAST = 9.0f;
}  // namespace

void titleEnter(Ctx &c) {
  s = c.pool.take<State>(1);
  const bool large = c.w > 400;
  s->w = c.w, s->cell = large ? 7 : 5, s->rows = large ? 8 : 8, s->h = s->rows * s->cell;
  s->top = (c.h - s->h) / 2;
  s->cols = s->w / s->cell, s->x0 = 0;
  s->px = c.pool.take<uint16_t>(s->w * s->h);
  void *arena = c.pool.take<uint8_t>(g2::Graphics2D::arenaBytes(2048));
  if (!s->px || !arena) return;
  for (int i = 0; i < s->w * s->h; i++) s->px[i] = 0;
  g2::Graphics2D g;
  g.init(arena, g2::Graphics2D::arenaBytes(2048));
  g.setTarget(g2::makeSurface(g2::PixelFormat::RGB565_SWAPPED, (int16_t)s->w, (int16_t)s->h, s->px, s->w * 2));
  g.setFont(large ? &fonts::Title48 : &fonts::Title32);
  g.setTextAlign(g2::TextAlign::CENTER);
  g.setTextColor(g2::makeColor(255, 255, 255));
  g.drawString(s->w * 0.5f, large ? 2.0f : 1.0f, "QUANTIZATION");
  for (int y = 0; y < s->rows; y++) {
    for (int x = 0; x < s->cols; x++) {
      int sum = 0;
      for (int j = 0; j < s->cell; j++) {
        for (int i = 0; i < s->cell; i++) sum += g2::bswap16(s->px[(y * s->cell + j) * s->w + x * s->cell + i]) >> 5 & 63;
      }
      s->cover[y * 80 + x] = (uint8_t)(sum * 4 / (s->cell * s->cell));
    }
  }
}

void titleUpdate(Ctx &c, float t) {
  s->level = (uint8_t)(32 * smooth(T_IN, T_IN + 2.6f, t));
  // From the end of the last word towards the first, in jumps
  const float way = t < T_ROUND ? 0 : minf(1, ((int)((t - T_ROUND) * 5) + 1) / ((T_LAST - T_ROUND) * 5));
  for (int y = 0; y < s->rows; y++) {
    for (int x = 0; x < s->cols; x++) {
      const float u = (float)x / s->cols, own = g2::hash01(x, y, 77);
      const float want = way * (smooth(0.50f, 0.98f, u) * 1.15f + 0.05f);
      s->on[y * 80 + x] = own < want;
    }
  }
  const float busy = t > T_ROUND && t < T_LAST ? 1.0f : 0.0f;
  const float g = busy * (g2::hash32((uint32_t)(t * 7) + 5) % 3 == 0 ? 0.5f : 0.0f);
  c.post.tear = g, c.post.split = (int)(g * 5 * c.unit);
}

void titleDraw(Ctx &c, const g2::Surface &strip, int y0, int rows, int) {
  for (int r = 0; r < rows; r++) {
    uint16_t *px = (uint16_t *)strip.linePtr(r);
    for (int x = 0; x < c.w; x++) px[x] = 0;
    const int y = y0 + r - s->top;
    if (y < 0 || y >= s->h || !s->px) continue;
    const uint16_t *from = s->px + y * s->w;
    const uint32_t a = s->level;
    auto dim = [a](uint16_t p) {
      const uint32_t v = g2::bswap16(p);
      return g2::bswap16((uint16_t)((((v & 0xF81F) * a) >> 5 & 0xF81F) | (((v & 0x07E0) * a) >> 5 & 0x07E0)));
    };
    const int cy = y / s->cell, in = y % s->cell;
    for (int x = 0; x < s->w; x++) {
      const int cx = x / s->cell;
      if (cx < s->cols && s->on[cy * 80 + cx]) {
        // A square, or nothing: there is no gray any more
        const bool gap = in == s->cell - 1 || x % s->cell == s->cell - 1;
        px[x] = !gap && s->cover[cy * 80 + cx] > 96 ? 0xFFFF : 0;
      } else {
        px[x] = dim(from[x]);
      }
    }
  }
}

}  // namespace demo
