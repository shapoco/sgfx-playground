// Shared declarations between the 3D scene (scene.cpp) and the UI (app.cpp).
#ifndef SCENE_HPP
#define SCENE_HPP

#include "app.hpp"
#include "shapoco/gfx3d/gfx3d.hpp"

namespace app {
namespace scene {

// Derived sky/light state for one frame.
struct Env {
  float hour = 11.0f;
  bool clockSet = false;
  float sunElev = 0.6f;   // sin of elevation, -1..1
  float sunAzim = 0.0f;   // -1 east .. 1 west
  float day = 1.0f;       // 0 night .. 1 day
  float dusk = 0.0f;
  int code = 0;           // effective WMO code
  float cloud = 0.15f, rain = 0.0f, snow = 0.0f, fog = 0.0f, thunder = 0.0f;
  float windMs = 2.0f;
  float flash = 0.0f;     // lightning 0..1
  float ambient = 1.0f;
};

Env makeEnv(float hour, bool clockSet, const Weather &w, int codeOverride,
            float flash);

// One presented frame's scene plus the data draw() needs. Two of these
// alternate so update() can build the next frame while draw() runs.
struct FrameScene {
  shapoco::gfx3d::Graphics3D g3d;
  Env env;
  Weather weather;
  NetStatus net;
  float time = 0.0f;
  int bladeCount = 0;
  bool built = false;
};

void init(int width, int height);
void build(FrameScene &fs, float time, float dt);
void render(FrameScene &fs, shapoco::gfx2d::Graphics2D &g, int y, int rows,
            int core, int screenW);
void setBladeBudget(int blades);   // adaptive quality (0 = auto)
int bladeBudget();
void logStats(FrameScene &fs, float fps);

}  // namespace scene
}  // namespace app

#endif
