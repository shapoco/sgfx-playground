#ifndef VESSEL_SCENES_HPP
#define VESSEL_SCENES_HPP

#include "core.hpp"

// One file per scene (or a few of a kind). Something without a body tries
// on one medium after another; the same face comes through each of them.

namespace vessel {

constexpr g2::Color BONE = g2::makeColor(232, 226, 214), RED = g2::makeColor(255, 44, 28),
                    DIM = g2::makeColor(130, 134, 138), INK = INK_COLOR;

// The whole strip in one color
void fillStrip(const g2::Surface &s, uint16_t swapped);

// --- passage.cpp: the flight through the machine, and through the throat
struct Passage {
  uint16_t *map;
  Palette *palette;
  Relief relief;
  g3::Shader shader;
  g3::Material material;
  bool init(Ctx &c);
};
struct Flight {
  float at;           // the way so far, in units (the pipe has radius 1)
  float roll, shake;
  float head;         // strength of the light at the camera
  float pulse;        // where the running light is ahead of the camera
  float pulseLight;
  float squeeze;      // 0: a machine's pipe, 1: a throat that moves
  float time;
  float white;        // the end of it
  float hall;         // how much wider it gets here and there
};
void putPassage(Ctx &c, Passage &p, const Flight &f);

// --- iron.cpp, and skin.cpp: a sheet something presses against from behind
void ironPut(Ctx &c, float t);  // its scene, for the storm; after ironPrepare()
void ironPrepare(Ctx &c, int n);

struct Skin {
  static constexpr int KX = 64, KY = 64;  // of a key: the right half of the shape
  uint16_t *key[3];                       // face, scream, hands
  uint8_t *light;
  uint16_t *detail;
  Palette *palette;
  LightMap map;
  g3::Shader shader;
  g3::Material material;
  float weight[3];
  float time, swell;
  float lx, ly, lz;  // where the light stands
  float handShift;
  bool init(Ctx &c, bool hands, uint16_t *sharedDetail = nullptr);
  void shade(float gain);
  float height(int x, int y) const;  // of texel x (0..127), y (0..63)
};
void putSkin(Ctx &c, Skin &s, vec3f eye, vec3f target, float roll);
void makeSkinDetail(uint16_t *map);

#define VESSEL_SCENE(NAME)   \
  void NAME##Enter(Ctx &c);  \
  void NAME##Update(Ctx &c, float t)
VESSEL_SCENE(signal);
VESSEL_SCENE(passage);
VESSEL_SCENE(iron);
VESSEL_SCENE(mercury);
VESSEL_SCENE(nerve);
VESSEL_SCENE(skin);
VESSEL_SCENE(storm);
VESSEL_SCENE(dust);
VESSEL_SCENE(eye);
VESSEL_SCENE(end);
void nerveDraw(Ctx &c, const g2::Surface &s, int y, int rows, int core);
void blackDraw(Ctx &c, const g2::Surface &s, int y, int rows, int core);
void stormDraw(Ctx &c, const g2::Surface &s, int y, int rows, int core);

}  // namespace vessel

#endif
