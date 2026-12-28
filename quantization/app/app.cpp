// The demo behind the interface of app.hpp.
//
// Commands (-x of the preview, the serial console of a board):
//   seek T        go to T seconds of the demo
//   hold N [T]    stay in scene N at its time T; hold -1: go on
//   stats         the renderer's statistics of the last frame
//   volume N      of the music, 0..100
//   music         how far the music is behind the demo
//   meter         the frame rate since the last `meter`, and the slowest frame

#include "app.hpp"

#include <cstdio>
#include <cstring>

#include "core.hpp"
#include "music.hpp"
#include "serif_font.hpp"

namespace app {

namespace {

demo::Demo show;
bool ready = false;
bool wasDown = false;

// The frame rate by scene: average and the slowest frame
int metered = -1, frames = 0;
float started = 0, worst = 0;
// ... the slowest second, and what did not fit into the renderer's memory
float secondFrom = 0, slowest = 0;
int secondFrames = 0, dropped = 0;
int meterFrames = 0;
float meterFrom = 0, meterWorst = 0, clockNow = 0;

// The frame rate at the upper right corner, every half second
constexpr bool SHOW_FPS = true;
int screenW = 0;
float labelFrom = 0;
int labelFrames = 0;
char label[16] = "";

void updateLabel(float now) {
  labelFrames++;
  if (now - labelFrom < 0.5f) return;
  std::snprintf(label, sizeof(label), "%.1f fps", (double)(labelFrames / (now - labelFrom)));
  labelFrom = now, labelFrames = 0;
}

void drawLabel(shapoco::gfx2d::Graphics2D &g, int y) {
  namespace g2 = shapoco::gfx2d;
  const bool large = show.ctx.quality > 1;
  const int margin = large ? 6 : 3;
  if (!label[0] || y >= margin + (large ? 30 : 16)) return;
  g.resetTransform();
  g.translate((float)(screenW - margin), (float)(margin - y));
  g.setFont(large ? &fonts::Serif22 : &fonts::Serif11);
  g.setTextAlign(g2::TextAlign::RIGHT);
  g.setTextColor(g2::makeColor(150, 152, 158));
  g.drawString(0, 0, label);
  g.clearTextEffects();
  g.resetTransform();
}

void command(const char *line) {
  int n = 0;
  float x = 0;
  if (std::sscanf(line, "seek %f", &x) == 1) {
    show.seek(x);
  } else if (std::sscanf(line, "hold %d %f", &n, &x) >= 1) {
    show.hold(n, x);
  } else if (!std::strncmp(line, "stats", 5)) {
    show.printStats();
  } else if (std::sscanf(line, "volume %f", &x) == 1) {
    music::setVolume(x / 100);
  } else if (!std::strncmp(line, "music", 5)) {
    float behind;
    music::status(behind, n);
    std::printf("music: demo at %.2f s, %.0f ms behind it, %d jumps\n", (double)show.ctx.now, (double)(behind * 1000), n);
  } else if (!std::strncmp(line, "meter", 5)) {
    if (meterFrames > 1) {
      std::printf("meter: %.1f fps, slowest %.1f ms\n", (double)(meterFrames / (clockNow - meterFrom)),
                  (double)(meterWorst * 1000));
    }
    meterFrames = 0, meterFrom = clockNow, meterWorst = 0;
  }
}

}  // namespace

void setup(int width, int height) {
  for (size_t bytes : POOL_BLOCKS) show.ctx.pool.add(platform::alloc(bytes, platform::Memory::FAST), bytes);
  screenW = width;
  ready = show.init(width, height);
  if (!ready) std::printf("quantization: no memory\n");
  hooks.command = command;
}

void update(const Frame &f) {
  if (!ready) return;
  // A tap goes to the next scene
  const bool tapped = f.pointer.down && !wasDown;
  wasDown = f.pointer.down;
  if (tapped) show.next();
  // The log for measurements: one line per scene
  const int scene = show.scene();
  if (scene != metered) {
    if (metered >= 0 && frames > 1) {
      std::printf("quantization: scene %d %s: %.1f fps, slowest second %.1f fps, slowest frame %.0f ms, %d frames, dropped %d\n", metered,
                  demo::SCENES[metered].name, (double)(frames / (f.time - started)), (double)slowest,
                  (double)(worst * 1000), frames, dropped);
    }
    metered = scene, frames = 0, started = f.time, worst = 0;
    secondFrom = f.time, secondFrames = 0, slowest = 999, dropped = 0;
  } else {
    // (the first frames of a scene include its preparation)
    if (++frames > 2 && f.dt > worst) worst = f.dt;
    if (++secondFrames > 1 && f.time - secondFrom >= 1) {
      const float fps = secondFrames / (f.time - secondFrom);
      if (fps < slowest) slowest = fps;
      secondFrom = f.time, secondFrames = 0;
    }
    if (show.ctx.has3d) {
      const auto s = show.ctx.g3d.getStats();
      if (s.triDropped + s.spanDropped > dropped) dropped = s.triDropped + s.spanDropped;
    }
  }
  clockNow = f.time;
  meterFrames++;
  if (meterFrames > 1 && f.dt > meterWorst) meterWorst = f.dt;
  if (SHOW_FPS) updateLabel(f.time);
  show.update(f.time);
  music::follow(show.playedAt(f.time), show.cuts());
}

void draw(shapoco::gfx2d::Graphics2D &g, int y, int rows, int core) {
  if (!ready) return;
  show.draw(g, y, rows, core);
  // (over the finished picture: neither torn nor faded with it)
  if (SHOW_FPS) drawLabel(g, y);
}

}  // namespace app
