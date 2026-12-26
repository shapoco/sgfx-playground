#ifndef DVI_OUT_HPP
#define DVI_OUT_HPP

// 320x240 の画面を拡大して、DVI-D で HSTX (GPIO 12-19) に出す。
//   640x480@60Hz: 縦横 2 倍
//   1280x720@60Hz: 縦横 3 倍、左右に 160 画素ずつの黒帯
//
// 画面は STRIP_ROWS 行のストリップに分かれ、StripQueue の輪が STRIPS 個のバッファを回す。
// 描き終わったストリップは、走査中の画面の同じ位置のバッファと入れ替わる (コピーしない)。
// 外れたバッファは、走査がそこを離れてから次の描画に使う。描画と走査は同期しないので、
// 走査が描画を追い越したところで前のフレームとの境目が見える (テアリング)。
//
// 走査は DMA だけで進み、CPU も割り込みも使わない。

#include "shapoco/gfx2d/strip_queue.hpp"

namespace dvi {

constexpr int WIDTH = 320, HEIGHT = 240;
constexpr int STRIP_ROWS = 8;
constexpr int SCREEN_STRIPS = HEIGHT / STRIP_ROWS;
// 走査に 1 画面分、残りが描画用。描くコアの数 (2) 以上要る
constexpr int STRIPS = 32;
static_assert(HEIGHT % STRIP_ROWS == 0);
static_assert(STRIPS >= SCREEN_STRIPS + 2 && STRIPS <= shapoco::gfx2d::StripQueue::STRIPS_MAX);

// 同じ hd (1280x720) で initClocks() を呼んだ後に呼ぶ。黒い画面を出し始める
bool init(bool hd);

// 描画先。フレームは毎回 beginFrame(0, 0, WIDTH, HEIGHT) で始める
shapoco::gfx2d::StripQueue &queue();

}  // namespace dvi

#endif
