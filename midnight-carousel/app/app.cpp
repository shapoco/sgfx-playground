// Midnight Carousel behind the interface of app.hpp.
//
// Commands (serial console of the board, -x of the preview):
//   seek T           go to second T of the show
//   hold 0|1         stop the time
//   stats            the renderer's statistics
//   tap X Y          a firework there
//   NAME 0|1         shadow, dof, mirror, snow, ice, sky
#include "app.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <new>

#include "pointer_events.hpp"
#include "show.hpp"

namespace app {
namespace {
show::Show *demo = nullptr;
bool ready = false;
PointerEvents events;
int downX, downY, lastX, lastY;
float downAt;
bool moved;
float since = 0;
int frames = 0;
void command(const char *line) {
  float t;
  int x, y;
  char name[16];
  if (std::sscanf(line, "seek %f", &t) == 1) demo->seek(t);
  else if (std::sscanf(line, "hold %d", &x) == 1) demo->hold(x != 0);
  else if (std::sscanf(line, "tap %d %d", &x, &y) == 2) demo->tap(x, y);
  else if (!std::strncmp(line, "stats", 5)) demo->printStats();
  else if (std::sscanf(line, "%15s %d", name, &x) == 2) demo->feature(name, x != 0);
}
}  // namespace

void setup(int width, int height) {
  void *mem = platform::alloc(sizeof(show::Show), platform::Memory::LARGE);
  if (!mem) return;
  demo = new (mem) show::Show;
  ready = demo->init(width, height);
  if (!ready) std::printf("show: out of memory\n");
  hooks.command = command;
  hooks.present = [] { if (ready) demo->present(); };
}

void update(const Frame &f) {
  if (!ready) return;
  const Pointer &p = f.pointer;
  switch (events.next(p)) {
    case PointerEvents::DOWN:
      downX = lastX = p.x, downY = lastY = p.y, downAt = f.time, moved = false;
      break;
    case PointerEvents::MOVE:
      if (std::abs(p.x - downX) + std::abs(p.y - downY) > 12) moved = true;
      if (moved) demo->drag((float)(p.x - lastX), (float)(p.y - lastY));
      lastX = p.x, lastY = p.y;
      break;
    case PointerEvents::UP:
      if (!moved && f.time - downAt < 0.6f) demo->tap(downX, downY);
      break;
    default: break;
  }
  frames++;
  if (f.time - since >= 1.0f) {
    demo->setFps((float)frames / (f.time - since));
    since = f.time, frames = 0;
  }
  demo->update(f.time, f.dt);
}

void draw(shapoco::gfx2d::Graphics2D &g, int y, int rows, int core) {
  if (!ready) {
    g.clear(shapoco::gfx2d::Colors::BLACK);
    return;
  }
  demo->draw(g, y, rows, core);
}
}  // namespace app
