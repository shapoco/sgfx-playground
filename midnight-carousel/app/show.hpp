#pragma once
// Midnight Carousel: the scene, its 92 seconds and its cameras
#include "app.hpp"
#include "ice.hpp"
#include "shapoco/gfx3d/rig.hpp"
#include "shapoco/gfx3d/shader.hpp"

namespace show {
namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;
using g3::vec3f;

constexpr float LENGTH = 93.0f;  // seconds, then it starts over
constexpr int HORSES = 8;

class Show {
 public:
  bool init(int width, int height);
  void update(float time, float dt);
  void present() { shown_ = built_; }
  void draw(g2::Graphics2D &g, int y, int rows, int core);

  void drag(float dx, float dy);
  void tap(int x, int y);
  void seek(float t) { seekTo_ = t; }
  void hold(bool on) { hold_ = on; }
  void feature(const char *name, bool on);
  void printStats();
  void setFps(float fps) { fps_ = fps; }

 private:
  struct Camera {
    float r, az, y;         // the eye around the axis of the carousel
    float tr, taz, ty;      // what it looks at, likewise
    float fov;              // degrees, up and down (the screen is square)
    float focus;            // of the depth of field; 0: none
    int lodNear;            // horses drawn in full detail
  };
  // What a frame needs while it is drawn: two of each, one drawn while the
  // other is built
  struct Scene {
    g3::Graphics3D g3d;
    bool rendering = false;
    g3::DepthMap map, pairMap;
    ice::Uniforms ice;
    g3::Shader iceShader;
    g3::Material iceMat;
    g3::DepthOfField dof;
    bool blurred = false, edgesKept = false;  // edgesKept: the picture before was much the same
    int number = 0;
    float t = 0, fade = 0, logo = 0, caption = 0;
    int captionIndex = 0;
    int triangles = 0;
    int fps = 0;
  };
  struct Horse {
    vec3f pos;
    float yaw, pitch, scale;
    float alive, phase;
    bool aloft;
  };
  struct Spark { vec3f p, v; float life, span; uint8_t hue; };
  struct Shell { float at; vec3f from, to; int kind; uint32_t color; float power; };

  Camera direct(float t) const;
  void place(float t, float dt);
  void build(Scene &s, float t, float dt);
  void putSky(g3::Graphics3D &g, const vec3f &eye, float az, float halfFov, float t, bool mirrored);
  void putHorse(g3::Graphics3D &g, int i, int lod, bool lit);
  void paintAurora(int chunk, float t);
  void keepAurora(float az, float half, float t);
  void lightHorse(g3::Graphics3D &g, int i, const vec3f &flash);
  void putGlows(g3::Graphics3D &g, const vec3f &right, const vec3f &up, const vec3f &eye, float t, bool mirrored);
  void putFireworks(g3::Graphics3D &g, const vec3f &right, const vec3f &up, bool mirrored);
  void putSnow(g3::Graphics3D &g, const vec3f &eye, const vec3f &fwd, float t);
  void putSparks(g3::Graphics3D &g, bool mirrored);
  void launch(const vec3f &from, const vec3f &to, float power, int kind = -1, uint32_t color = 0);
  void drawBlurred(Scene &s, g2::Graphics2D &g, int y, int rows, int core);
  bool writeCaptions();
  bool writeLogo();
  void drawLogo(const g2::Surface &target, int y, int rows, float strength) const;
  void drawOverlay(const Scene &s, g2::Graphics2D &g, int y, int rows);
  float rnd() { seed_ = seed_ * 1664525u + 1013904223u; return (float)(seed_ >> 8) / 16777216.0f; }

  int w_ = 0, h_ = 0;
  Scene scene_[2];
  int shown_ = 0, built_ = 0;
  uint32_t seed_ = 12345;

  g2::Texture coat_[3][4], panorama_[2], nightSky_, envmap_, carouselTex_[4], aurora_, glow_, haze_;  // (with halvings)
  static constexpr int CAPTION_ROWS = 100, LOGO_Y = 40, LOGO_ROWS = 112;
  const uint16_t *logo_ = nullptr;
  uint8_t *logoThrough_ = nullptr;
  g2::Texture caption_[8];
  const uint16_t *iceMaps_[ice::MIPS] = {};
  g3::Shader skyShader_;
  g2::Texture heroCoat_[2], coatHalf_[3][4];
  g3::Material heroMat_[2], coatMat_[3][4], coatHalfMat_[3][4], skyMat_, carouselMat_, farSkyMat_, goldMat_, poleMat_, glowMat_, snowMat_, hazeMat_, sparkMat_, plain_;
  uint16_t *horseTurned_ = nullptr;  // turned over, for the mirror
  g3::rig::Instance rig_[HORSES];
  Horse horse_[HORSES] = {};
  g3::Vertex *verts_ = nullptr;  // built and put, primitive by primitive
  uint16_t *quadIndices_ = nullptr, *runIndices_ = nullptr;
  vec3f *flakes_ = nullptr;
  static constexpr int SPARKS = 260, FLAKES = 380, SHELLS = 14, VERTS = 1600;
  Spark sparks_[SPARKS] = {};
  int nextSpark_ = 0;
  float sparkDebt_ = 0;
  Shell shells_[SHELLS] = {};
  int nextShell_ = 0;
  int nextFire_ = 0;

  static constexpr int CHUNK_W = 32, CHUNKS = 128;   // columns of the panorama
  float painted_[CHUNKS] = {};
  int nextChunk_ = 0;
  float lamp_ = 0, turn_ = 0;    // the lights, the angle of the carousel
  vec3f flash_ = {0, 0, 0};
  float clock_ = 0, start_ = 0;
  float seekTo_ = -1;
  bool hold_ = false;
  int pictures_ = 0, lastShot_ = -1;
  bool lastBlurred_ = false;
  float dragAz_ = 0, dragEl_ = 0, idle_ = 100;
  float fps_ = 0;
  bool shadow_ = true, dofOn_ = true, mirror_ = true, snowOn_ = true, iceOn_ = true, sky_ = true, horses_ = true, body_ = true, glow_On_ = true, text_ = true, aurora_On_ = true;
  vec3f eye_ = {0, 0, 0}, fwd_ = {0, 0, 1}, right_ = {1, 0, 0}, up_ = {0, 1, 0};
  float focal_ = 1;

  enum Stage { PLACE, SKY, MIRROR, ICE, CAROUSEL, HORSE, EFFECTS, SNOW, SORT, STAGES };
  uint32_t stageUs_[STAGES] = {}, drawUs_[2] = {}, dofUs_[2][3] = {}, mark_ = 0;
  int timed_ = 0;
  void lap(Stage s);

  // Rows of each strip before the blur, which the strips beside it read in the
  // next picture: [picture & 1], 3 rows per strip
  static constexpr int EDGE_ROWS = 3;
  uint16_t *edges_[2] = {};
  int edgesOf_[2] = {-1, -1};  // the picture they are from
  // The carousel in eighths, to leave out what is not in view
  struct Sectors { uint16_t *indices; uint16_t start[9]; };
  Sectors sectors_ = {}, midSectors_ = {}, farSectors_ = {}, farUpright_ = {};
  bool split(const g3::Primitive &p, bool turned, Sectors &out);
  void putSectors(g3::Graphics3D &g, const g3::Primitive &p, const Sectors &s, const g3::Material *m, bool mirrored);
  bool inView(vec3f p, float radius, bool mirrored) const;
  float tanHalf_ = 1;
  uint16_t *depth_[2] = {}, *margins_[2] = {};
  void *dofWork_[2] = {};
};
}  // namespace show
