// STORM: down its throat. The passage again, in flesh, cut on the beat with
// the face in the sheet and with words. The cuts come no faster than two per
// second and between pictures of similar brightness: no strobe.

#include "scenes.hpp"

namespace vessel {
namespace {

struct State {
  Passage pipe;
  Skin skin;
};
State *s;
enum Cut : uint8_t { THROAT, FACE, SCREAM, IRON, WORD };
struct Shot {
  float at;
  Cut cut;
  const char *word;
};
constexpr Shot SHOTS[] = {
    {0, THROAT, nullptr},    {3, FACE, nullptr},      {4, IRON, nullptr},      {5, WORD, "NO BODY"},
    {6, THROAT, nullptr},    {8, SCREAM, nullptr},    {9, WORD, "NO NAME"},    {10, IRON, nullptr},
    {11, THROAT, nullptr},   {12, FACE, nullptr},     {12.5f, IRON, nullptr},  {13, SCREAM, nullptr},
    {13.5f, THROAT, nullptr}, {14, WORD, "LET"},      {14.5f, FACE, nullptr},  {15, WORD, "ME"},
    {15.5f, IRON, nullptr},  {16, WORD, "IN"},        {16.5f, SCREAM, nullptr}, {18.5f, WORD, "YOU"}};
constexpr int SHOT_COUNT = sizeof(SHOTS) / sizeof(SHOTS[0]);
Cut cut = THROAT;

constexpr Stop THROAT_STOPS[] = {{0, 0.02f, 0.00f, 0.00f}, {0.22f, 0.16f, 0.01f, 0.02f}, {0.50f, 0.55f, 0.08f, 0.05f},
                                 {0.78f, 0.95f, 0.42f, 0.28f}, {1, 1.0f, 0.95f, 0.84f}};
constexpr Stop SKIN_STOPS[] = {{0, 0.02f, 0.01f, 0.01f}, {0.22f, 0.13f, 0.08f, 0.08f}, {0.50f, 0.40f, 0.31f, 0.28f},
                               {0.80f, 0.75f, 0.66f, 0.60f}, {1, 1.0f, 0.97f, 0.92f}};

}  // namespace

void stormEnter(Ctx &c) {
  s = c.pool.take<State>(1);
  s->pipe.init(c);
  // The skin takes the machine's relief: cables under it
  s->skin.init(c, false, s->pipe.map);
  s->skin.palette->set(SKIN_STOPS, 5);
  ironPrepare(c, 14);
  c.start3d();
}

void stormUpdate(Ctx &c, float t) {
  int i = SHOT_COUNT - 1;
  while (i > 0 && t < SHOTS[i].at) i--;
  const Shot &shot = SHOTS[i];
  const float in = t - shot.at;  // since the cut
  cut = shot.cut;
  const float hit = falloff(in * 9);
  if (cut == WORD) {
    const bool last = i == SHOT_COUNT - 1;
    c.text(shot.word, 0.5f, 0.38f, last ? 4 : (i < 10 && c.w <= c.h ? 2 : 3), last ? RED : BONE, g2::TextAlign::CENTER);
    c.post.tear = maxf(0.8f * hit, last ? 0.0f : 0.15f), c.post.split = (int)((1 + 5 * hit) * c.unit);
    c.post.fade = last ? smooth(1.0f, 1.5f, in) : 0;
    return;
  }
  if (cut != IRON) c.begin3d();
  if (cut == IRON) {
    ironPut(c, 12.0f + in + (i & 3) * 1.1f);
  } else if (cut == THROAT) {
    Flight f = {};
    f.time = t * 2.2f;
    f.at = 60 + t * 3.2f + 0.15f * t * t;
    f.roll = t * 0.05f + 0.25f * sinT(t * 0.1f);
    f.shake = 0.05f + 0.10f * beat(t, 0.5f);
    f.head = 0.55f + 0.20f * beat(t, 1.0f);
    f.pulse = fract(t) * 9;
    f.pulseLight = 0.8f;
    f.squeeze = 1;
    s->pipe.palette->set(THROAT_STOPS, 5);
    putPassage(c, s->pipe, f);
  } else {
    Skin &k = s->skin;
    k.time = t;
    k.swell = 0.03f;
    k.weight[0] = cut == FACE ? 1.1f : 0;
    k.weight[1] = cut == SCREAM ? 1.15f + 0.06f * sinT(t * 5) : 0;
    k.lx = (i & 1 ? 0.60f : -0.60f) * (1 - 0.3f * in), k.ly = 0.45f, k.lz = 0.95f;
    k.shade(1.5f + 0.3f * hit);
    const float zoom = 1.75f - (i == SHOT_COUNT - 2 ? 0.42f : 0.30f) * in - 0.05f * (i % 3), side = (i % 3 - 1) * 0.35f;
    putSkin(c, k, {side, -0.10f, zoom}, {side * 0.2f, -0.06f, 0.2f}, side * 0.12f);
  }
  if (cut != IRON) c.end3d();
  c.post.fade = 1 - smooth(0, 0.8f, t);
  c.post.tear = 0.55f * hit, c.post.split = (int)((1 + 4 * hit) * c.unit);
}

void stormDraw(Ctx &c, const g2::Surface &strip, int y, int rows, int core) {
  if (cut == WORD || !c.rendering) blackDraw(c, strip, y, rows, core);
  else c.g3d.render(core, 0, (int16_t)y, (int16_t)c.w, (int16_t)rows, strip);
}

}  // namespace vessel
