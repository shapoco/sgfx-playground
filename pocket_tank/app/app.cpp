// Pocket Tank: the board is a small tank of its own size, half full of clear
// water that moves as it would. See ../README.md.

#include "app.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "duck.hpp"
#include "optics.hpp"
#include "pointer_events.hpp"
#include "pose.hpp"
#include "sim.hpp"
#include "water.hpp"
#include "shapoco/gfx2d/fonts.hpp"

namespace app {
namespace {

using namespace tank;

uint32_t us() {
  using namespace std::chrono;
  return (uint32_t)duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

using Fluid = Sim<tuning::CELLS_X, tuning::CELLS_Y, tuning::CELLS_Z>;
using Mesh = Water<Fluid, tuning::MAX_VERTICES, tuning::MAX_TRIANGLES>;
constexpr Size SIZE = {tuning::WIDTH_MM / 2, tuning::HEIGHT_MM / 2, tuning::DEPTH_MM, tuning::TILES_X, tuning::TILES_Y, tuning::TILES_Z};
constexpr float CELL_M = tuning::WIDTH_MM / tuning::CELLS_X * 0.001f;

// The lamp, fixed to the tank: above, a little to the left, before the glass
const vec3f TO_LAMP = unit({-0.42f, 0.62f, 0.90f});
constexpr float NEAR = 80, FAR = 125, CAMERA = 100;  // of the renderer, in its own units

Fluid *fluid;
Mesh *mesh;
Duck *duck;
bool withDuck = true;
LightMap baked;
struct Scene {
  g3::Graphics3D g;
  Uniforms u;
  g3::Shader shaders[SHADERS];
  g3::Material materials[SHADERS];
  void *arena;
} *scenes[2];  // one is built while the other is drawn (or there is one only)
constexpr bool TWO = tuning::SCENES == 2;
int back = 0, shown = TWO ? 1 : 0;
LightMap lights[TWO ? 2 : 1];  // of the walls; made for every other frame
uint32_t frames = 0;

int screenW, screenH;
Pose pose;
PointerEvents pointerEvents;
float pressedAt = -1;
bool details = false;
float swing = 0;  // `swing` command
char label[2][64];

// Times of the parts of update(), and of draw() per core
struct Meter {
  uint32_t frames, fluid, mesh, light, build, steps, draw[2];
} meter;
float reportAt = 5, labelFrom = 0;
int labelFrames = 0;
char fps[16] = "";

Frame now;  // the one to move the water by

// With one scene this runs while the frame is drawn already (a scene that is
// built reads neither the water nor the mesh)
void moveWater() {
  const uint32_t start = us();
  const Frame &f = now;
  const float dt = lim(f.dt, 0, 0.1f);
  if (dt <= 0) return;
  vec3f a = pose.accel();  // what the sensor feels: the opposite of what pulls the water
  const float strong = std::sqrt(dot(a, a));
  if (strong > 3) a = a * (3 / strong);
  const float k = -9.81f / CELL_M;
  const float g[3] = {a.x * k, a.y * k, a.z * k};
  const int steps = (int)lim(std::ceil(dt * tuning::STEPS_PER_SECOND - 0.1f), 1, tuning::MAX_STEPS);
  // (water that cannot keep up falls behind rather than burst)
  const float h = std::min(dt / (float)steps, 1.0f / tuning::SLOWEST_STEP);
  for (int i = 0; i < steps; i++) fluid->step(h, g, tuning::PRESSURE_ROUNDS);
  meter.steps += (uint32_t)steps;
  const float mm = -9810.0f;
  if (withDuck) duck->step(*fluid, SIZE, {a.x * mm, a.y * mm, a.z * mm}, h * (float)steps);
  duck->place();
  meter.fluid += us() - start;
}

void setProjection(g3::Graphics3D &g) {
  g.setPerspectiveProjection(2 * std::atan(SIZE.y / CAMERA), SIZE.x / SIZE.y, NEAR, FAR);
}

void put(Scene &s, Seen what, const g3::Vertex *v, int vertices, const uint16_t *index, int indices) {
  // (indices are counted in 16 bits)
  for (int from = 0; from < indices; from += 60000) {
    const g3::VertexBuffer vb = {(uint16_t)vertices, v};
    const g3::Primitive p = {g3::PrimitiveType::TRIANGLES, 0, (uint16_t)std::min(indices - from, 60000), &vb, index + from, &s.materials[what]};
    s.g.putPrimitive(p);
  }
}

void buildScene() {
  Scene &s = *scenes[back];
  Uniforms &u = s.u;
  uint32_t t = us();
  auto lap = [&t](uint32_t &sum) {
    const uint32_t now = us();
    sum += now - t, t = now;
  };
  u.eye = pose.eye(tuning::EYE_MM);
  mesh->build(*fluid, SIZE);
  lap(meter.mesh);
  u.light = &baked;
  // (with two scenes the frame being drawn reads the other one. The arena of
  // this scene is free until beginScene(), but for its head)
  LightMap &light = lights[TWO ? (frames >> 1) & 1 : 0];
  if (!(frames & 1)) mesh->lightWalls(baked, light, u, TO_LAMP, *duck, withDuck, (char *)s.arena + tuning::ARENA_BYTES - Mesh::LIGHT_BYTES);
  frames++;
  lap(meter.light);

  // The projection through the glass, as a shear of the model under the
  // plain perspective of a camera at the distance CAMERA (the derivation is
  // in virtual_snow_globe, buildScene())
  g3::Graphics3D &g = s.g;
  g.beginScene();
  g.loadIdentity();
  g3::mat4f shear = g3::mat4f::identity();
  shear.m[8] = -u.eye.x / u.eye.z, shear.m[9] = -u.eye.y / u.eye.z, shear.m[10] = CAMERA / u.eye.z;
  g.translate(0, 0, -CAMERA);
  g.transform(shear);
  u.viewOrigin = CAMERA, u.viewScale = u.eye.z / CAMERA;
  u.depthK = 2 * FAR * NEAR / (FAR - NEAR), u.depthC = (FAR + NEAR) / (FAR - NEAR);

  if (withDuck)
    for (int part = 0; part < Duck::PARTS; part++) {
      duck->look(*fluid, u, TO_LAMP, unit(pose.accel()), (Duck::Part)part);
      const Duck::Copy &c = duck->copy;
      put(s, PLAIN, c.v, c.vertices, c.index, c.indices);
    }
  // Nearest first; behind all the walls, whose shader follows the line of
  // sight itself: one large rectangle will do
  // (put() has transformed the vertices when it returns: one buffer serves all)
  auto surface = [&](Seen what, bool below) {
    u.light = &baked;
    mesh->look(*fluid, u, TO_LAMP, below);
    u.light = &light;
    const auto &side = mesh->side;
    put(s, what, side.exact, mesh->vertices, side.index, side.exacts);
    put(s, QUICK, side.quick, mesh->vertices, side.index + tuning::MAX_TRIANGLES * 3 - side.quicks, side.quicks);
  };
  surface(UNDERSIDE, true);
  put(s, THROUGH_GLASS, mesh->pane, mesh->paneVertices, mesh->paneIndex, mesh->paneIndices);
  surface(SURFACE, false);
  static g3::Vertex wall[4];
  const float z = -SIZE.z - 0.5f, k = (u.eye.z - z) / u.eye.z;
  static constexpr float CX[4] = {-1, 1, 1, -1}, CY[4] = {-1, -1, 1, 1};
  static constexpr uint16_t ORDER[6] = {0, 1, 2, 0, 2, 3};
  for (int i = 0; i < 4; i++) {
    wall[i] = {};
    wall[i].position = {u.eye.x + (CX[i] * SIZE.x * 1.02f - u.eye.x) * k, u.eye.y + (CY[i] * SIZE.y * 1.02f - u.eye.y) * k, z};
    wall[i].normal = {0, 0, 1}, wall[i].color = g2::Colors::WHITE;
  }
  put(s, AIR, wall, 4, ORDER, 6);
  g.endScene();
  g.beginRender();
  lap(meter.build);
}

void report() {
  const g3::Stats st = scenes[shown]->g.getStats();
  const float n = 1000.0f * (float)std::max<uint32_t>(meter.frames, 1);
  std::printf("tank: %s fps, ms: water %.1f (%.1f steps) mesh %.1f light %.1f build %.1f | draw %.1f %.1f\n", fps, (double)((float)meter.fluid / n),
              (double)((float)meter.steps * 1000 / n), (double)((float)meter.mesh / n), (double)((float)meter.light / n),
              (double)((float)meter.build / n), (double)((float)meter.draw[0] / n), (double)((float)meter.draw[1] / n));
  std::printf("tank: vertices %d triangles %d drawn %d dropped %d spans %d/%d dropped %d arena %u/%u%s volume %.3f resets %u\n", mesh->vertices, mesh->triangles,
              st.triCount, st.triDropped, st.spanPeak, st.spanCapacity, st.spanDropped, (unsigned)st.arenaUsed, (unsigned)st.arenaSize, mesh->full ? " MESH FULL" : "",
              (double)(fluid->volumeNow / fluid->target), (unsigned)fluid->resets);
  // (at rest both should be next to nothing)
  std::printf("tank: water moves at up to %.1f mm/s, the duck at %.1f\n", (double)(fluid->fastest() * CELL_M * 1000), (double)std::sqrt(dot(duck->speed, duck->speed)));
  const vec3f a = pose.accel(), e = pose.eye(tuning::EYE_MM);
  std::printf("tank: accel %.2f %.2f %.2f eye %.0f %.0f %.0f\n", (double)a.x, (double)a.y, (double)a.z, (double)e.x, (double)e.y, (double)e.z);
  meter = {};
}

void onCommand(const char *line) {
  char c[16] = "";
  float x = 0, y = 0, z = 0;
  const int n = std::sscanf(line, "%15s %f %f %f", c, &x, &y, &z) - 1;
  if (!std::strcmp(c, "pose") && n >= 2) pose.hold(x, y, n > 2 ? z : 0);
  else if (!std::strcmp(c, "pose")) pose.release();
  else if (!std::strcmp(c, "face")) pose.face();
  else if (!std::strcmp(c, "swing")) swing = n > 0 ? x : 0;
  else if (!std::strcmp(c, "stats")) report();
  else if (!std::strcmp(c, "calm")) fluid->reset(tuning::FILL), duck->reset(SIZE);
  else if (!std::strcmp(c, "duck")) withDuck = n > 0 ? x != 0 : !withDuck;
  else std::printf("commands: pose PITCH ROLL [YAW] | pose | face | swing DEGREES | calm | duck [0|1] | stats\n");
}

void noMemory(size_t bytes) {
  std::printf("tank: no memory (%u bytes)\n", (unsigned)bytes);
  std::abort();
}

template <class T>
T *make(platform::Memory kind) {
  void *m = platform::alloc(sizeof(T), kind);
  if (!m) noMemory(sizeof(T));
  std::memset(m, 0, sizeof(T));
  return new (m) T;
}

}  // namespace

void setup(int width, int height) {
  screenW = width, screenH = height;
  hooks.command = onCommand;
  if (TWO) hooks.present = [] { std::swap(back, shown); };
  else hooks.meanwhile = moveWater;
  initShaders();
  bakeLight(baked, SIZE, TO_LAMP);
  // What is read most first, as long as there is fast memory
  fluid = make<Fluid>(platform::Memory::FAST);
  fluid->reset(tuning::FILL);
  for (int i = 0; i < tuning::SCENES; i++) {
    scenes[i] = make<Scene>(platform::Memory::FAST);
    Scene &s = *scenes[i];
    void *arena = platform::alloc(tuning::ARENA_BYTES, tuning::ARENA_FAST ? platform::Memory::FAST : platform::Memory::LARGE);
    if (!arena) noMemory(tuning::ARENA_BYTES);
    s.arena = arena;
    g3::Config cfg = g3::defaultConfig((int16_t)width, (int16_t)height, arena, tuning::ARENA_BYTES);
    cfg.renderContexts = DRAW_CORES;
    cfg.spanCapacity = tuning::SPANS;
    s.g.init(cfg);
    s.g.disableClear();  // every pixel is drawn
    setProjection(s.g);
    setSize(s.u, SIZE);
    s.u.mmPerPixel = tuning::WIDTH_MM / (float)width;
    s.u.left = -SIZE.x, s.u.top = SIZE.y;
    s.u.eye = {0, 0, tuning::EYE_MM};
    for (int m = 0; m < SHADERS; m++) {
      s.shaders[m] = shaderFor((Seen)m, &s.u);
      s.materials[m] = {{1, 1, 1, 1}, {1, 1, 1, 1}, nullptr, g3::BlendMode::NONE, 0, 0, 0, g3::MaterialFlags::VERTEX_COLOR, &s.shaders[m]};
    }
  }
  mesh = make<Mesh>(platform::Memory::LARGE);
  duck = make<Duck>(platform::Memory::LARGE);
  duck->make(), duck->reset(SIZE);
  std::printf("tank: fluid %u, scene %u, mesh %u bytes\n", (unsigned)sizeof(Fluid), (unsigned)sizeof(Scene), (unsigned)sizeof(Mesh));
}

void update(const Frame &f) {
  const auto e = pointerEvents.next(f.pointer);
  if (e == PointerEvents::DOWN) pressedAt = f.time;
  if (e == PointerEvents::UP && pressedAt >= 0) {
    if (f.time - pressedAt < 0.5f) pose.face();
    else details = !details;
    pressedAt = -1;
  }
  if (swing != 0) pose.hold(90, swing * std::sin(f.time * 6.0f), 0);
  pose.update(f);
  now = f;
  if (TWO) moveWater();
  buildScene();
  meter.frames++;
  labelFrames++;
  if (f.time - labelFrom >= 0.5f) {
    std::snprintf(fps, sizeof fps, "%.1f", (double)((float)labelFrames / (f.time - labelFrom)));
    labelFrom = f.time, labelFrames = 0;
  }
  std::snprintf(label[back], sizeof label[0], details ? "%s fps  %d triangles  %.0f ms water" : "%s fps", fps, mesh->triangles,
                (double)((float)meter.fluid / (1000.0f * (float)meter.frames)));
  if (f.time >= reportAt) reportAt = f.time + 5, report();
}

void draw(g2::Graphics2D &g, int y, int rows, int core) {
  const uint32_t t = us();
  scenes[shown]->g.render(core, 0, (int16_t)y, (int16_t)screenW, (int16_t)rows, g.target(), 0, 0);
  if (y < 24) {
    g.setFont(&g2::ShapoSansMono_s08c07);
    g.setTextColor(g2::makeColor(255, 255, 255));
    g.setTextOutline(g2::makeColor(0, 0, 0));
    const float scale = screenW > 400 ? 2 : 1;
    g.pushState();
    g.scale(scale);
    g.drawString(3, 3, label[shown]);
    g.popState();
    g.clearTextEffects();
  }
  meter.draw[core & 1] += us() - t;
}

}  // namespace app
