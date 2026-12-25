// GPL-3.0-or-later (このディレクトリ。hw/NOTICE.md)
#include "show.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <new>

#include "arowana_tank.hpp"
#include "nightmare_city.hpp"
#include "plant_by_the_window.hpp"
#include "shapoco/gfx2d/fonts.hpp"
#include "snowy_mountain.hpp"

using namespace demo3d;

namespace {

// 表示中のシーンだけを、共用の場所に作る (全部を同時に置く RAM は無い)
constexpr size_t SCENE_BYTES =
    std::max({sizeof(PlantByTheWindow), sizeof(SnowyMountain), sizeof(NightmareCity), sizeof(ArowanaTank)});
constexpr size_t SCENE_ALIGN =
    std::max({alignof(PlantByTheWindow), alignof(SnowyMountain), alignof(NightmareCity), alignof(ArowanaTank)});
alignas(SCENE_ALIGN) uint8_t g_sceneRoom[SCENE_BYTES];
Scene *g_scene = nullptr;

// シーンのよく読む定数 (sram_scene*.ld) は SRAM の同じ番地に重ねてリンクしてある。シーンを作る前に
// Flash の窓から写す
extern "C" {
extern uint32_t __scene_start[];
extern const uint32_t __scene0_load[], __scene1_load[], __scene2_load[], __scene3_load[];
extern const uint8_t __scene0_size[], __scene1_size[], __scene2_size[], __scene3_size[];  // 番地が大きさ
}
const struct {
  const uint32_t *load;
  const uint8_t *size;
} SCENE_DATA[Show::SCENE_COUNT] = {{__scene0_load, __scene0_size},
                                   {__scene1_load, __scene1_size},
                                   {__scene2_load, __scene2_size},
                                   {__scene3_load, __scene3_size}};

Scene *makeScene(int index) {
  if (g_scene) g_scene->~Scene();
  std::memcpy(__scene_start, SCENE_DATA[index].load, (size_t)SCENE_DATA[index].size);
  __asm__ volatile("" ::: "memory");  // (定数として読まれる場所を書き換えた)
  switch (index) {
    case 0: return g_scene = new (g_sceneRoom) PlantByTheWindow();
    case 1: return g_scene = new (g_sceneRoom) SnowyMountain();
    case 2: return g_scene = new (g_sceneRoom) NightmareCity();
    default: return g_scene = new (g_sceneRoom) ArowanaTank();
  }
}

int wrap(int v, int n) { return (v % n + n) % n; }

const g2::GFXfont &FONT = g2::ShapoSansP_s07c05a01;
constexpr int MARGIN = 2, LINE_H = 9;

}  // namespace

bool Show::init(int width, int height, void *arena, size_t arenaBytes) {
  width_ = width, height_ = height;
  g3::Config c = g3::defaultConfig((int16_t)width, (int16_t)height, arena, arenaBytes);
  c.renderContexts = 1;
  c.spanCapacity = 256;
  g3d_.init(c);
  return g3d_.isInitialized();
}

const char *Show::sceneName() const { return g_scene->name(); }

void Show::show(int scene, int take, uint32_t nowMs) {
  finishFrame();  // (描いたフレームはまだ前のシーンを参照している)
  scene_ = wrap(scene, SCENE_COUNT);
  take_ = wrap(take, TAKE_COUNT);
  startedAt_ = nowMs;
  makeScene(scene_)->start(width_, height_, take_);
}

void Show::finishFrame() {
  if (!rendering_) return;
  g3d_.endRender();
  rendering_ = false;
  stats_ = g3d_.getStats();
}

void Show::update(uint32_t nowMs) {
  finishFrame();
  uint32_t at = nowMs - startedAt_;
  fade_ = 0;
  if (!hold_) {
    if (at >= SCENE_MS) {
      show(scene_ + 1, scene_ + 1 == SCENE_COUNT ? take_ + 1 : take_, nowMs);
      at = 0;
    }
    // 白からのフェードインと白へのフェードアウト
    const uint32_t edge = std::min(at, SCENE_MS - at);
    if (edge < FADE_MS) fade_ = (int)(255 - edge * 255 / FADE_MS);
  }

  g_scene->build(g3d_, (float)at * 0.001f);
  g3d_.beginRender();
  rendering_ = true;

  frames_++;
  const uint32_t span = nowMs - countedFrom_;
  if (span >= 1000) {
    const int fps10 = (int)((uint32_t)frames_ * 10000u / span);
    frames_ = 0;
    countedFrom_ = nowMs;
    std::snprintf(rate_, sizeof rate_, "%d.%d fps", fps10 / 10, fps10 % 10);
    std::snprintf(status_[0], sizeof status_[0], "%u / %u KB", (unsigned)(stats_.arenaUsed / 1024),
                  (unsigned)(stats_.arenaSize / 1024));
    std::snprintf(status_[1], sizeof status_[1], "%d tris, %d spans", (int)stats_.triCount, (int)stats_.spanPeak);
  }
}

void Show::label(g2::Graphics2D &g, int y, const char *text) const {
  if (y >= g.target().height || y + LINE_H + 1 < 0) return;
  g.setTextColor(g2::makeColor(255, 255, 255));
  g.setTextOutline(g2::makeColor(20, 30, 40, 150), 1, g2::OutlineShape::CROSS);
  g.drawString(MARGIN, y, text);
  g.clearTextEffects();
}

void Show::draw(g2::Graphics2D &g, int bandY) {
  if (!rendering_) return;
  const g2::Surface &target = g.target();
  g3d_.render(0, 0, (int16_t)bandY, (int16_t)width_, target.height, target, 0, 0);
  g.resetClipRect();
  g.resetTransform();
  if (fade_ > 0) {
    g.setBlend(g2::BlendMode::ALPHA, fade_);
    g.fillRect(0, 0, target.width, target.height, g2::makeColor(255, 255, 255));
  }
  g.setBlend(g2::BlendMode::ALPHA, 255);
  g.setFont(&FONT);
  label(g, height_ - MARGIN - LINE_H - bandY, rate_);
  if (info_) {
    label(g, MARGIN - bandY, sceneName());
    label(g, MARGIN + LINE_H - bandY, status_[0]);
    label(g, MARGIN + LINE_H * 2 - bandY, status_[1]);
  }
}
