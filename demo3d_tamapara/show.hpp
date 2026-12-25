#ifndef SHOW_HPP
#define SHOW_HPP

// demo3d のシーンを順に見せる。sgfx-examples の demo3d::Demo の代わりで、シーン (scene.hpp) は
// そのまま使い、128x128 に合わない表示 (大きな fps、ロゴ) と操作だけを置き換える。
// GPL-3.0-or-later (このディレクトリ。hw/NOTICE.md)

#include "scene.hpp"

class Show {
 public:
  static constexpr int SCENE_COUNT = 4;
  static constexpr int TAKE_COUNT = 6;  // カメラワーク 3 つ。水槽は 1 巡おきに左右反転
  static constexpr uint32_t SCENE_MS = 20000, FADE_MS = 600;

  // アリーナが足りなければ false
  bool init(int width, int height, void *arena, size_t arenaBytes);
  void show(int scene, int take, uint32_t nowMs);
  void step(int scenes, int takes, uint32_t nowMs) { show(scene_ + scenes, take_ + takes, nowMs); }
  void toggleInfo() { info_ = !info_; }
  void setHold(bool hold) { hold_ = hold; }  // 自動で次へ進まない (計測用)

  // フレームを組み立てる。続けて全ての帯を draw() で描く
  void update(uint32_t nowMs);
  void draw(demo3d::g2::Graphics2D &g, int bandY);

  const char *sceneName() const;
  int take() const { return take_; }
  const demo3d::g3::Stats &stats() const { return stats_; }  // 1 つ前のフレームのもの

 private:
  void finishFrame();
  void label(demo3d::g2::Graphics2D &g, int y, const char *text) const;

  demo3d::g3::Graphics3D g3d_;
  demo3d::g3::Stats stats_ = {};
  int width_ = 0, height_ = 0;
  int scene_ = 0, take_ = 0, fade_ = 0;
  uint32_t startedAt_ = 0, countedFrom_ = 0;
  int frames_ = 0;
  bool rendering_ = false, info_ = false, hold_ = false;
  char rate_[16] = "", status_[2][32] = {"", ""};
};

#endif
