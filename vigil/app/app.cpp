// VIGIL behind the interface of app.hpp.
//
// Commands (-x of the preview, the serial console of a board):
//   view N        0 behind the knight, 1 through his eyes, 2 from above
//   show W M [T]  look at motion M of character W (0 knight .. 3 brute), standing at T seconds; show -1: the fight
//   turn A        of the camera of `show`, degrees
//   stats         the renderer's statistics of the last frame
//   meter         frame rates since the last `meter`, and the share of the seconds and frames at 20 fps or more
//   volume N      0..100
//   without BITS  leave out: 1 characters, 2 chapel, 4 shadows, 8 effects, 16 light; 32 the fight stands still

#include "app.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "actors.hpp"
#include "model/label_font.hpp"

namespace app {

using namespace vigil;

namespace {

World world;
g3::Graphics3D renderers[2];
int building = 0, showing = 0;
bool ready = false;
int W = 0, H = 0;

View view;
int mode = 0;
bool cut = true, wasDown = false;
float nearDistance = 5;  // up to here the finer models

int without = 0;
int showWho = -1, showMotion = 0;
float showAt = -1, showTurn = 40;

// What the corners say, for the frame that is built and the one that is drawn
char labels[2][2][20];
float labelSince = 0, labelTriangles = 0;
int labelFrames = 0;

struct Meter {
  float since = 0, second = 0, worst = 99;
  int frames = 0, secondFrames = 0, seconds = 0, good = 0, goodFrames = 0, dropped = 0, most = 0;
  float triangles = 0;
} meter;
g3::Stats last;
float now = 0;

void printMeter() {
  const float t = now - meter.since;
  if (meter.frames > 1 && t > 0) {
    std::printf("meter: view %d, %.1f fps, slowest second %.1f, %.1f%% of %d seconds and %.1f%% of the frames at 20 fps or more, %.1f ktri/s, most triangles %d, dropped %d\n",
                mode, (double)(meter.frames / t), (double)meter.worst, (double)(100.0f * meter.good / (meter.seconds ? meter.seconds : 1)), meter.seconds,
                (double)(100.0f * meter.goodFrames / meter.frames), (double)(meter.triangles / t / 1000), meter.most, meter.dropped);
  }
  meter = Meter(), meter.since = meter.second = now;
}

void measure(float dt) {
  meter.frames++, meter.secondFrames++;
  if (dt <= 0.0505f) meter.goodFrames++;
  meter.triangles += last.triCount;
  meter.dropped += last.triDropped + last.spanDropped;
  meter.most = std::max(meter.most, last.triCount);
  if (now - meter.second >= 1) {
    const float fps = meter.secondFrames / (now - meter.second);
    meter.seconds++, meter.good += fps >= 19.95f;
    meter.worst = std::min(meter.worst, fps);
    meter.second = now, meter.secondFrames = 0;
  }
  labelFrames++, labelTriangles += last.triCount;
  std::memcpy(labels[building], labels[showing], sizeof(labels[0]));
  if (now - labelSince >= 0.5f) {
    std::snprintf(labels[building][0], sizeof(labels[0][0]), "%.1f fps", (double)(labelFrames / (now - labelSince)));
    std::snprintf(labels[building][1], sizeof(labels[0][1]), "%.1fk tris/s", (double)(labelTriangles / (now - labelSince) / 1000));
    labelSince = now, labelFrames = 0, labelTriangles = 0;
  }
}

void command(const char *line) {
  int a = 0, b = 0;
  float t = -1;
  if (std::sscanf(line, "view %d", &a) == 1) {
    mode = ((a % 3) + 3) % 3, cut = true;
  } else if ((a = -1, std::sscanf(line, "show %d %d %f", &a, &b, &t)) >= 1) {
    showWho = a, showMotion = b, showAt = t, cut = true;
  } else if (std::sscanf(line, "turn %f", &t) == 1) {
    showTurn = t;
  } else if (!std::strncmp(line, "stats", 5)) {
    std::printf("stats: %d triangles (dropped %d), %u of %u bytes, %d of %d spans (dropped %d), near %.1f m\n", last.triCount, last.triDropped,
                (unsigned)last.triBytes, (unsigned)last.triBytesTotal, last.spanPeak, last.spanCapacity, last.spanDropped, (double)nearDistance);
  } else if (!std::strncmp(line, "meter", 5)) {
    printMeter();
  } else if (std::sscanf(line, "without %d", &a) == 1) {
    without = a;
  } else if (std::sscanf(line, "volume %f", &t) == 1) {
    sfx::setVolume(t / 100);
  }
}

// One character alone (over an enemy's memory, or the knight himself)
void showOne(float time) {
  static int who = -1;
  Fighter &f = showWho == KNIGHT ? world.knight : world.enemies[0];
  if (who != showWho) {
    who = showWho;
    if (who != KNIGHT) f.init(who, f.memory, f.memoryBytes);
  }
  f.pos = {0, 0, 0}, f.yaw = 0, f.fade = 0;
  f.motion = showMotion, f.loop = true;
  f.at = showAt >= 0 ? showAt : std::fmod(time, f.lengthOf(showMotion));
  f.pose(), f.rig.update();
  const float a = showTurn * PI / 180;
  view.set({std::sin(a) * 3.6f, 1.7f, std::cos(a) * 3.6f}, {0, 0.95f, 0}, 0, 0.75f, (float)W / H);
}

void build(float time) {
  g3::Graphics3D &g = renderers[building];
  g.beginScene();
  g.setPerspectiveProjection(2 * std::atan(view.tanY), (float)W / H, view.zNear, 40);
  g.lookAt(view.eye, view.eye + view.forward, view.up);
  if (showWho >= 0) {
    chapel::put(g, view);
    g.enableEnvironmentLight({0.8f, 0.8f, 0.85f, 1}), g.enableParallelLight(SUN, {0.5f, 0.45f, 0.4f, 1});
    (showWho == KNIGHT ? world.knight : world.enemies[0]).put(g, true, 0b1111);
  } else {
    // First what must not be missing when the memory runs out
    if (!(without & 1)) world.put(g, view, mode, nearDistance);
    if (!(without & 2)) chapel::put(g, view);
    if (!(without & 4)) world.putShadows(g, view);
    if (!(without & 8)) fx::put(g, view, world, mode == 1);
    if (!(without & 16)) chapel::putLight(g, view, time);
  }
  g.endScene();
  g.beginRender();
}

void label(g2::Graphics2D &g, const char *s, bool right, int y) {
  const bool large = H > 300;
  const int margin = large ? 26 : 3;  // (the CoreP4X's glass has round corners)
  if (!s[0] || y >= (large ? 34 : 18)) return;
  g.resetTransform();
  g.translate((float)(right ? W - margin : margin), (float)((large ? 8 : 2) - y));
  g.setFont(large ? &fonts::Label20 : &fonts::Label11);
  g.setTextAlign(right ? g2::TextAlign::RIGHT : g2::TextAlign::LEFT);
  g.setTextColor(g2::makeColor(235, 230, 215));
  g.setTextShadow(g2::makeColor(0, 0, 0), 1, 1);
  g.drawString(0, 0, s);
  g.clearTextEffects();
  g.resetTransform();
}

}  // namespace

void setup(int width, int height) {
  W = width, H = height;
  for (int i = 0; i < (TWO_SCENES ? 2 : 1); i++) {
    void *arena = platform::alloc(ARENA_BYTES, platform::Memory::FAST);
    if (!arena) {
      std::printf("vigil: no memory for the renderer\n");
      return;
    }
    g3::Config c = g3::defaultConfig((int16_t)W, (int16_t)H, arena, ARENA_BYTES);
    c.renderContexts = DRAW_CORES, c.spanCapacity = SPANS;
    renderers[i].init(c);
    renderers[i].setClearColor({0.02f, 0.02f, 0.025f, 1});
  }
  if (!world.init()) {
    std::printf("vigil: no memory for the characters\n");
    return;
  }
  ready = true;
  hooks.command = command;
  hooks.present = [] {
    showing = building;
    if (TWO_SCENES) building ^= 1;
  };
}

void update(const Frame &f) {
  if (!ready) return;
  now = f.time;
  const bool tapped = f.pointer.down && !wasDown;
  wasDown = f.pointer.down;
  if (tapped) mode = (mode + 1) % 3, cut = true;
  if (f.dt > 0) last = renderers[showing].getStats();
  measure(f.dt);
  if (showWho >= 0) {
    showOne(f.time);
  } else {
    const float dt = std::min(f.dt, 0.1f);
    if (!(without & 32)) world.update(dt), world.pose(view);
    const Fighter &k = world.knight;
    fx::trail(world.swordBase(), world.swordTip(), k.state == Fighter::ACT && world.attack && k.at > world.attack->goFrom && k.at < world.attack->to + 0.06f);
    camera::update(view, world, mode, dt, (float)W / H, cut);
    sfx::listen(mode == 2 ? lerp(view.eye, k.pos, 0.6f) : view.eye);
    cut = false;
    // The finer models as far as the memory goes
    const float used = last.triBytesTotal ? (float)last.triBytes / last.triBytesTotal : 0;
    const float farthest = VIGIL_QUALITY == 2 ? 6.5f : (VIGIL_QUALITY == 1 ? 3.6f : 2.2f);
    if (last.triDropped > 0) nearDistance *= 0.8f;
    else if (used > 0.88f) nearDistance *= 0.95f;
    else if (used < 0.75f) nearDistance += 0.05f;
    nearDistance = clampf(nearDistance, 1.0f, farthest);
  }
  build(world.time);
}

void draw(g2::Graphics2D &g, int y, int rows, int core) {
  if (!ready) {
    g.clear(g2::Colors::BLACK);
    return;
  }
  const g2::Surface target = g.target();
  renderers[showing].render(core, 0, (int16_t)y, (int16_t)W, (int16_t)rows, target);
  label(g, labels[showing][0], false, y);
  label(g, labels[showing][1], true, y);
}

}  // namespace app
