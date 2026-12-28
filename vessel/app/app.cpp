// The demo behind the interface of app.hpp.
//
// Commands (-x of the preview, the serial console of a board):
//   seek T        go to T seconds of the demo
//   hold N [T]    stay in scene N at its time T; hold -1: go on
//   stats         the renderer's statistics of the last frame
//   meter         the frame rate since the last `meter`, and the slowest frame

#include "app.hpp"

#include <cstdio>
#include <cstring>

#include "core.hpp"

namespace app {

namespace {

vessel::Demo demo;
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
  const int scale = demo.ctx.quality > 1 ? 2 : 1, margin = 3 * scale;
  if (!label[0] || y >= margin + 12 * scale) return;
  g.resetTransform();
  g.translate((float)(screenW - margin), (float)(margin - y));
  g.scale((float)scale);
  g.setFont(&g2::ShapoSansMono_s08c07);
  g.setTextAlign(g2::TextAlign::RIGHT);
  g.setTextColor(g2::makeColor(255, 255, 255));
  g.setTextOutline(g2::makeColor(0, 0, 0));
  g.drawString(0, 0, label);
  g.clearTextEffects();
  g.resetTransform();
}

void command(const char *line) {
  int n = 0;
  float x = 0;
  if (std::sscanf(line, "seek %f", &x) == 1) {
    demo.seek(x);
  } else if (std::sscanf(line, "hold %d %f", &n, &x) >= 1) {
    demo.hold(n, x);
  } else if (!std::strncmp(line, "stats", 5)) {
    demo.printStats();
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
  for (size_t bytes : POOL_BLOCKS) demo.ctx.pool.add(platform::alloc(bytes, platform::Memory::FAST), bytes);
  screenW = width;
  ready = demo.init(width, height);
  if (!ready) std::printf("vessel: no memory\n");
  hooks.command = command;
}

void update(const Frame &f) {
  if (!ready) return;
  // A tap goes to the next scene
  const bool tapped = f.pointer.down && !wasDown;
  wasDown = f.pointer.down;
  if (tapped) demo.next();
  // The log for measurements: one line per scene
  const int scene = demo.scene();
  if (scene != metered) {
    if (metered >= 0 && frames > 1) {
      std::printf("vessel: scene %d %s: %.1f fps, slowest second %.1f fps, slowest frame %.0f ms, %d frames, dropped %d\n", metered,
                  vessel::SCENES[metered].name, (double)(frames / (f.time - started)), (double)slowest,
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
    if (demo.ctx.has3d) {
      const auto s = demo.ctx.g3d.getStats();
      if (s.triDropped + s.spanDropped > dropped) dropped = s.triDropped + s.spanDropped;
    }
  }
  clockNow = f.time;
  meterFrames++;
  if (meterFrames > 1 && f.dt > meterWorst) meterWorst = f.dt;
  if (SHOW_FPS) updateLabel(f.time);
  demo.update(f.time);
}

void draw(shapoco::gfx2d::Graphics2D &g, int y, int rows, int core) {
  if (!ready) return;
  demo.draw(g, y, rows, core);
  // (over the finished picture: neither torn nor faded with it)
  if (SHOW_FPS) drawLabel(g, y);
}

}  // namespace app
