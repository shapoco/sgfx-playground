#include "core.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace demo {

namespace {
struct SineTable {
  float v[257];
  SineTable() {
    for (int i = 0; i <= 256; i++) v[i] = std::sin((float)i * (2 * PI / 256));
  }
};
SineTable sine;
}  // namespace

float sinT(float turns) {
  const float x = (turns - (float)g3::floorInt(turns)) * 256;
  const int i = (int)x & 255;
  return sine.v[i] + (sine.v[i + 1] - sine.v[i]) * (x - (float)(int)x);
}

// ---------------------------------------------------------------------------

void *Pool::takeBytes(size_t bytes) {
  bytes = (bytes + 15) & ~(size_t)15;
  Block *best = nullptr;
  for (int i = 0; i < count_; i++) {
    Block &b = blocks_[i];
    if (b.size - b.used < bytes) continue;
    if (!best || b.size - b.used < best->size - best->used) best = &b;
  }
  if (!best) {
    std::printf("quantization: %u bytes do not fit\n", (unsigned)bytes);
    return nullptr;
  }
  void *p = best->mem + best->used;
  best->used += bytes;
  return p;
}

void *Pool::takeLargest(size_t most, size_t &bytes) {
  Block *best = &blocks_[0];
  for (int i = 1; i < count_; i++) {
    if (blocks_[i].size - blocks_[i].used > best->size - best->used) best = &blocks_[i];
  }
  bytes = std::min(best->size - best->used, most) & ~(size_t)15;
  void *p = best->mem + best->used;
  best->used += bytes;
  return p;
}

size_t Pool::left() const {
  size_t n = 0;
  for (int i = 0; i < count_; i++) n += blocks_[i].size - blocks_[i].used;
  return n;
}

// ---------------------------------------------------------------------------
// Glow

bool Glow::init(Pool &pool, int w, int h) {
  sw_ = w, w_ = w / 4 + 2, h_ = h / 4 + 2;
  a_ = pool.take<uint8_t>(w_ * h_);
  b_ = pool.take<uint8_t>(w_ * h_);
  setColor(1, 1, 1);
  if (a_ && b_) clear();
  return a_ && b_;
}

void Glow::clear() {
  std::memset(a_, 0, w_ * h_);
  active_ = false;
}

void Glow::setColor(float r, float g, float b) {
  for (int i = 0; i < 256; i++) {
    const float k = (float)i / 255, w = k * k * 0.6f;
    lut_[i] = rgb565((r + (1 - r) * w) * k, (g + (1 - g) * w) * k, (b + (1 - b) * w) * k);
  }
}

DEMO_HOT void Glow::step(float dt, float decay, float zoom, float cx, float cy) {
  if (!active_) return;
  const int keep = (int)(256 * std::pow(maxf(decay, 1e-6f), dt));
  const float z = 1 / (1 + zoom * dt);
  const int32_t d = (int32_t)(z * 65536);
  const int32_t x0 = (int32_t)(cx * w_ * (1 - z) * 65536) + 32768, y0 = (int32_t)(cy * h_ * (1 - z) * 65536) + 32768;
  int any = 0;
  for (int y = 0; y < h_; y++) {
    uint8_t *o = b_ + y * w_;
    const int sy = std::max(1, std::min(h_ - 2, (int)((y0 + y * d) >> 16)));
    const uint8_t *s = a_ + sy * w_;
    int32_t x = x0;
    for (int i = 0; i < w_; i++, x += d) {
      const int sx = std::max(1, std::min(w_ - 2, (int)(x >> 16)));
      const uint8_t *p = s + sx;
      const int v = ((p[0] * 4 + p[-1] + p[1] + p[-w_] + p[w_]) * keep) >> 11;
      o[i] = (uint8_t)v;
      any |= v;
    }
  }
  std::swap(a_, b_);
  if (!any) active_ = false;
}

void Glow::spot(float x, float y, float radius, float level) {
  x *= 0.25f, y *= 0.25f;
  const float r = maxf(radius * 0.25f, 0.8f);
  const int x0 = std::max(0, (int)(x - r)), x1 = std::min(w_ - 1, (int)(x + r) + 1);
  const int y0 = std::max(0, (int)(y - r)), y1 = std::min(h_ - 1, (int)(y + r) + 1);
  const float k = 1 / (r * r);
  for (int j = y0; j <= y1; j++) {
    for (int i = x0; i <= x1; i++) {
      const float d = 1 - ((i - x) * (i - x) + (j - y) * (j - y)) * k;
      if (d <= 0) continue;
      uint8_t &p = a_[j * w_ + i];
      p = (uint8_t)std::min(255, p + (int)(d * d * level * 255));
      active_ = true;
    }
  }
}

DEMO_HOT void Glow::draw(uint16_t *row, int y) const {
  if (!active_) return;
  const uint8_t *a = a_ + (y >> 2) * w_, *b = a + w_;
  const int fy = y & 3;
  int l = a[0] * (4 - fy) + b[0] * fy;
  for (int x = 0; x < sw_; x += 4, row += 4) {
    a++, b++;
    const int n = a[0] * (4 - fy) + b[0] * fy;
    if (l | n) {
      const int d = n - l;
      int v = l * 4;
      for (int k = 0; k < 4; k++, v += d) {
        const int i = v >> 4;
        if (i) row[k] = g2::bswap16(add565(g2::bswap16(row[k]), lut_[i]));
      }
    }
    l = n;
  }
}

// ---------------------------------------------------------------------------
// 3D

void Ctx::start3d(size_t most) {
  size_t bytes;
  void *arena = pool.takeLargest(most, bytes);
  g3::Config cfg = g3::defaultConfig((int16_t)w, (int16_t)h, arena, bytes);
  cfg.spanCapacity = 200;
  cfg.renderContexts = DRAW_CORES;
  g3d.init(cfg);
  has3d = g3d.isInitialized();
}

void Ctx::perspective(float fovDegrees, float zNear, float zFar) {
  const float t = std::tan(fovDegrees * (PI / 360)) * wide;
  focal = h * 0.5f / t;
  g3d.setPerspectiveProjection(2 * std::atan(t), (float)w / h, zNear, zFar);
}

void Ctx::begin3d() {
  if (rendering) g3d.endRender();
  rendering = false;
  g3d.beginScene();
  g3d.disableParallelLight();
  g3d.disableEnvironmentLight();
  g3d.loadIdentity();
}

void Ctx::end3d() {
  g3d.endScene();
  g3d.beginRender();
  rendering = true;
}

// ---------------------------------------------------------------------------
// The timeline

bool Demo::init(int w, int h) {
  ctx.w = w, ctx.h = h;
  ctx.unit = (float)h / 240;
  ctx.wide = maxf(1.0f, 1.25f * h / w);
  ctx.quality = h > 300 ? 2 : 1;
  ready_ = ctx.glow.init(ctx.pool, w, h);
  ctx.pool.keep();
  return ready_;
}

void Demo::seek(float t) { held_ = false, offset_ = t - last_, cuts_++; }
void Demo::hold(int scene, float t) {
  held_ = scene >= 0 && scene < SCENE_COUNT;
  heldScene_ = scene, heldTime_ = t;
  cuts_++;
}

void Demo::next() {
  held_ = false;
  if (scene_ == SCENE_COUNT - 1) return seek(0);  // from the start
  float t = 0;
  for (int i = 0; i <= scene_; i++) t += SCENES[i].length;
  seek(t);
}

void Demo::printStats() const {
  if (!ctx.has3d) return;
  const g3::Stats s = ctx.g3d.getStats();
  std::printf("quantization: %s: triangles %d, %u of %u bytes, spans %d / %d, dropped %d + %d, left %u\n",
              scene_ >= 0 ? SCENES[scene_].name : "-", s.triCount, (unsigned)s.triBytes, (unsigned)s.triBytesTotal,
              s.spanPeak, s.spanCapacity, s.triDropped, s.spanDropped, (unsigned)ctx.pool.left());
}

void Demo::update(float now) {
  if (!ready_) return;
  ctx.dt = clampf(now - last_, 0, 0.1f);
  last_ = now;
  int scene;
  float t;
  if (held_) {
    scene = heldScene_, t = heldTime_;
  } else {
    float total = 0;
    for (int i = 0; i < SCENE_COUNT; i++) total += SCENES[i].length;
    // It ends: the last picture stays
    t = clampf(now + offset_, 0, total - 0.01f);
    ctx.now = t;
    for (scene = 0; scene < SCENE_COUNT - 1 && t >= SCENES[scene].length; scene++) t -= SCENES[scene].length;
  }
  if (scene != scene_) {
    if (ctx.rendering) ctx.g3d.endRender();
    ctx.rendering = ctx.has3d = false;
    ctx.pool.reset();
    ctx.glow.clear();
    SCENES[scene].enter(ctx);
    scene_ = scene;
  }
  ctx.post = Post();
  SCENES[scene].update(ctx, t);
  ctx.post.seed = (uint32_t)(now * 24);
  fade32_ = (uint8_t)(clamp01(ctx.post.fade) * 32 + 0.5f);
}

// One finished row: shifted, split, darkened, faded
DEMO_HOT void Demo::postRow(uint16_t *px, int y) const {
  const Post &p = ctx.post;
  const int w = ctx.w;
  if (p.tear > 0) {
    // Bands of rows of different heights, a few of which are shifted
    const int band = y * 240 / ctx.h;
    const uint32_t h = g2::hash32((uint32_t)(band >> 4) * 977u + (uint32_t)(((band >> 2) & 3) * 31) + p.seed * 7919u);
    if ((h & 255) < (uint32_t)(p.tear * 200)) {
      int s = (int)((h >> 8) & 63) - 32;
      s = (int)((float)s * p.tear * ctx.unit * 1.6f);
      if (s > 0) {
        std::memmove(px + s, px, (w - s) * 2);
      } else if (s < 0) {
        std::memmove(px, px - s, (w + s) * 2);
      }
    }
  }
  if (p.split) {
    // Red from the left, in place from right to left
    const int k = p.split;
    constexpr uint16_t RED = 0x00F8;  // (swapped)
    for (int x = w - 1; x >= k; x--) px[x] = (uint16_t)((px[x] & ~RED) | (px[x - k] & RED));
  }
  if (fade32_) {
    const uint32_t b = 32 - fade32_;
    for (int x = 0; x < w; x++) {
      const uint32_t c = g2::bswap16(px[x]);
      px[x] = g2::bswap16((uint16_t)((((c & 0xF81F) * b) >> 5 & 0xF81F) | (((c & 0x07E0) * b) >> 5 & 0x07E0)));
    }
  }
}

void Demo::draw(g2::Graphics2D &g, int y, int rows, int core) {
  if (!ready_ || scene_ < 0) return;
  const g2::Surface &s = g.target();
  if (SCENES[scene_].draw) {
    SCENES[scene_].draw(ctx, s, y, rows, core);
  } else if (ctx.rendering) {
    ctx.g3d.render(core, 0, (int16_t)y, (int16_t)ctx.w, (int16_t)rows, s);
  }
  for (int i = 0; i < rows; i++) {
    uint16_t *px = (uint16_t *)s.linePtr(i);
    ctx.glow.draw(px, y + i);
  }
  for (int i = 0; i < rows; i++) postRow((uint16_t *)s.linePtr(i), y + i);
}

}  // namespace demo
