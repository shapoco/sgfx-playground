// Kagami Mochi: the board is a box with the parts of the New Year's
// decoration in it. Tilt and shake it until they stand on each other as they
// should. See ../README.md.

#include "app.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "look.hpp"
#include "party.hpp"
#include "sfx.hpp"
#include "sim.hpp"
#include "shapoco/gfx2d/fonts.hpp"

namespace app {
namespace {

using namespace kagami;

uint32_t us() {
  using namespace std::chrono;
  return (uint32_t)duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

Sim sim;
Look look;
Party party;
vec3f down = {0, -1, 0};  // for the papers, slowly
struct Scene {
  g3::Graphics3D g;
  Shadows shadows;
  Dressed parts[KINDS];
  PartyFrame party;
  g3::Vertex papers[Party::PAPERS * 4];
  char label[64];
} *scenes[2];  // one is built while the other is drawn
int back = 0, shown = 1;

int screenW, screenH;
bool details = false, wasDown = false, frozen = false;
float left = 0;  // of the time the parts still have to move
// Commands: a motion instead of the sensor's
bool held = false;
Motion by = {{0, 1, 0}, {0, 0, 0}};
float shakeG = 0, shakeHz = 3, shakePhase = 0;

struct Meter {
  uint32_t frames, sim, steps, cast, dress, put, build, draw[2], room[2];
} meter;
float reportAt = 5, labelFrom = 0;
int labelFrames = 0;
char fps[16] = "";

void move(const Frame &f) {
  const float dt = lim(f.dt, 0, 0.1f);
  left += dt;
  // Every reading of the sensor counts for its share of the time
  static Motion last = {{0, 1, 0}, {0, 0, 0}};
  const int steps = (int)(left / Sim::STEP);
  left -= (float)steps * Sim::STEP;
  for (int i = 0; i < steps; i++) {
    if (f.imuCount > 0) {
      const Imu &r = f.imu[i * f.imuCount / steps];
      constexpr float RAD = 3.14159265f / 180;
      last.accel = {r.accel[0], r.accel[1], r.accel[2]};
      last.gyro = {r.gyro[0] * RAD, r.gyro[1] * RAD, r.gyro[2] * RAD};
    }
    Motion n = held ? by : last;
    if (shakeG > 0) {
      shakePhase += Sim::STEP * shakeHz * 6.2831853f;
      const float turn = std::floor(shakePhase / 25) * 2.4f;
      n.accel = n.accel + vec3f{std::cos(turn), std::sin(turn), 0.3f} * (shakeG * std::sin(shakePhase));
    }
    if (!frozen) sim.step(n), meter.steps++;
    down = down + (n.accel * -1.0f - down) * (Sim::STEP / 0.35f);
  }
}

// What the motion had to tell
void tell() {
  for (int i = 0; i < sim.eventCount; i++) {
    const Event &e = sim.events[i];
    const float k = EYE / (EYE - e.at.z) * 24.0f, x = 240 + e.at.x * k, y = 240 - e.at.y * k;
    switch (e.type) {
      case Event::HIT_WALL: sfx::hit(e.part, e.strength, true); break;
      case Event::HIT_PART: sfx::hit(e.part, e.strength, false); break;
      case Event::SNAP: sfx::play(sfx::SNAP, 0.8f, 1 + 0.06f * (float)(e.part - 1)); break;
      case Event::BREAK: sfx::play(sfx::BREAK, 0.7f); break;
      case Event::COMPLETE: party.start(x, y), sfx::play(sfx::FANFARE, 1.0f); break;
      case Event::RUIN: party.stop(x, y), sfx::play(sfx::RUIN, 0.9f); break;
    }
  }
  sim.eventCount = 0;
}

void buildScene() {
  Scene &s = *scenes[back];
  uint32_t t = us();
  auto lap = [&t](uint32_t &sum) {
    const uint32_t now = us();
    sum += now - t, t = now;
  };
  Pose poses[KINDS];
  for (int k = 0; k < KINDS; k++) poses[k] = sim.pose(k);
  look.cast(s.shadows, poses);
  lap(meter.cast);
  for (int k = 0; k < KINDS; k++) look.dress(k, poses, party.gain(), s.parts[k]);
  lap(meter.dress);
  g3::Graphics3D &g = s.g;
  g.beginScene();
  g.loadIdentity();
  g.translate(0, 0, -EYE);
  for (int k = 0; k < KINDS; k++) {
    const g3::VertexBuffer vb = {(uint16_t)look.vertices(k), s.parts[k].v};
    const g3::Primitive p = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)s.parts[k].indices, &vb, s.parts[k].index, &look.material(k)};
    g.putPrimitive(p);
  }
  party.frame(s.party);
  if (party.showing()) {
    const int n = party.papers(s.papers);
    const g3::VertexBuffer vb = {(uint16_t)(n * 4), s.papers};
    const g3::Primitive p = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)(n * 6), &vb, party.indices(), &party.material()};
    if (n > 0) g.putPrimitive(p);
  }
  lap(meter.put);
  g.endScene();
  g.beginRender();
  lap(meter.build);
}

void report() {
  const g3::Stats st = scenes[shown]->g.getStats();
  const double n = 1000.0 * (double)std::max<uint32_t>(meter.frames, 1);
  std::printf("kagami: %s fps, ms: sim %.2f (%.1f steps) shadows %.2f light %.2f put %.2f end %.2f | draw %.1f %.1f, of it background %.1f %.1f\n", fps, meter.sim / n, meter.steps * 1000 / n,
              meter.cast / n, meter.dress / n, meter.put / n, meter.build / n, meter.draw[0] / n, meter.draw[1] / n, meter.room[0] / n, meter.room[1] / n);
  char c[8];
  sim.chain(c);
  std::printf("kagami: triangles %d dropped %d spans %d/%d dropped %d arena %u/%u; chain %s joints %d load %.0f shaken %.1f\n", st.triCount, st.triDropped, st.spanPeak,
              st.spanCapacity, st.spanDropped, (unsigned)st.arenaUsed, (unsigned)st.arenaSize, c, sim.joints(), (double)sim.worstLoad, (double)sim.shaken());
  sim.worstLoad = 0;
  meter = {};
}

// The feel, until the next start; without a name all of it is listed
void set(const char *line) {
  Tuning &t = sim.tune;
  const struct {
    const char *name;
    float *value;
  } all[] = {{"gravity", &t.gravity}, {"shake", &t.shake}, {"pull", &t.pull}, {"reach", &t.reach}, {"hold", &t.hold},
             {"firm", &t.firm}, {"calm", &t.calm}, {"wild", &t.wild}, {"rest", &t.rest}, {"grace", &t.grace}};
  char name[16] = "";
  float v = 0;
  const int n = std::sscanf(line, "%*s %15s %f", name, &v);
  for (const auto &a : all) {
    // (nothing below 0; the magnets divide by their reach)
    if (n == 2 && !std::strcmp(a.name, name)) *a.value = std::max(v, 0.01f);
    std::printf("%s %.4g%s", a.name, (double)*a.value, &a == &all[9] ? "\n" : ", ");
  }
}

void onCommand(const char *line) {
  char c[16] = "";
  float x = 0, y = 0, z = 0;
  const int n = std::sscanf(line, "%15s %f %f %f", c, &x, &y, &z) - 1;
  if (!std::strcmp(c, "tilt") && n >= 1) {
    // Roll in the plane of the screen, pitch back
    held = true;
    const float r = x * 0.0174533f, p = y * 0.0174533f;
    by.accel = {std::sin(r) * std::cos(p), std::cos(r) * std::cos(p), std::sin(p)};
  } else if (!std::strcmp(c, "tilt")) held = false;
  else if (!std::strcmp(c, "shake")) shakeG = n > 0 ? x : 0, shakeHz = n > 1 ? y : 3;
  else if (!std::strcmp(c, "reset")) party.clear(), sim.reset(n > 0 ? (uint32_t)x : us());
  else if (!std::strcmp(c, "make")) sim.assemble((int)x, {{0, -7.2f, -6.5f}, Quat::turn({0, 1, 0}, n > 1 ? y : 0.45f)});
  else if (!std::strcmp(c, "freeze")) frozen = n > 0 ? x != 0 : !frozen;
  else if (!std::strcmp(c, "volume")) sfx::setVolume(x * 0.01f);
  else if (!std::strcmp(c, "sound")) sfx::play((sfx::Sound)(int)x, 1);
  else if (!std::strcmp(c, "set")) set(line);
  else if (!std::strcmp(c, "stats")) report();
  else std::printf("commands: tilt ROLL [PITCH] | tilt | shake G [HZ] | reset [SEED] | make ORDER [TURN] | freeze [0|1] | volume 0-100 | sound N | set [NAME VALUE] | stats\n");
}

template <class T>
T *make(platform::Memory kind) {
  void *m = platform::alloc(sizeof(T), kind);
  if (!m) std::printf("kagami: no memory (%u bytes)\n", (unsigned)sizeof(T)), std::abort();
  return new (m) T();
}

}  // namespace

void setup(int width, int height) {
  screenW = width, screenH = height;
  hooks.command = onCommand;
  hooks.present = [] { std::swap(back, shown); };
  look.init();
  party.init();
  sim.reset(1);
  for (Scene *&s : scenes) {
    s = make<Scene>(platform::Memory::LARGE);
    void *arena = platform::alloc(tuning::ARENA_BYTES, platform::Memory::LARGE);
    if (!arena) std::abort();
    g3::Config cfg = g3::defaultConfig((int16_t)width, (int16_t)height, arena, tuning::ARENA_BYTES);
    cfg.renderContexts = DRAW_CORES;
    cfg.spanCapacity = tuning::SPANS;
    s->g.init(cfg);
    s->g.disableClear();  // the room is there already
    s->g.setPerspectiveProjection(2 * std::atan(HALF / EYE), 1.0f, EYE - 12, EYE + DEPTH + 6);
  }
}

void update(const Frame &f) {
  if (f.pointer.down && !wasDown) details = !details;
  wasDown = f.pointer.down;
  uint32_t t = us();
  move(f);
  tell();
  party.update(lim(f.dt, 0, 0.1f), unit(down));
  meter.sim += us() - t;
  buildScene();
  meter.frames++, labelFrames++;
  if (f.time - labelFrom >= 0.5f) {
    std::snprintf(fps, sizeof fps, "%.1f", (double)((float)labelFrames / (f.time - labelFrom)));
    labelFrom = f.time, labelFrames = 0;
  }
  std::snprintf(scenes[back]->label, sizeof scenes[back]->label, details ? "%s fps" : "", fps);
  if (f.time >= reportAt) reportAt = f.time + 5, report();
}

void draw(g2::Graphics2D &g, int y, int rows, int core) {
  const uint32_t t = us();
  Scene &s = *scenes[shown];
  const g2::Surface &target = g.target();
  auto row = [&](int i) { return (uint16_t *)((uint8_t *)target.pixels + target.stride * (uint32_t)i); };
  for (int i = 0; i < rows; i++) {
    if (s.party.on) paintParty(row(i), y + i, s.party, s.shadows);
    else paintRoom(row(i), y + i, 0, screenW, s.shadows);
  }
  meter.room[core & 1] += us() - t;
  s.g.render(core, 0, (int16_t)y, (int16_t)screenW, (int16_t)rows, target, 0, 0);
  if (s.party.on)
    for (int i = 0; i < rows; i++) paintLetters(row(i), y + i, s.party);
  if (y < 24 && s.label[0]) {
    g.setFont(&g2::ShapoSansMono_s08c07);
    g.setTextColor(g2::makeColor(255, 255, 255));
    g.setTextOutline(g2::makeColor(0, 0, 0));
    g.pushState();
    g.scale(2);
    g.drawString(3, 3, s.label);
    g.popState();
    g.clearTextEffects();
  }
  meter.draw[core & 1] += us() - t;
}

}  // namespace app
