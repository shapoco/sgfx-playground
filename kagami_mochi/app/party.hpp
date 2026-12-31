#ifndef KAGAMI_PARTY_HPP
#define KAGAMI_PARTY_HPP

// What appears when the work is finished: turning rays of red and white, Mt.
// Fuji, golden paper and the greeting. It opens as a circle around the work
// and closes as one.

#include "look.hpp"

namespace kagami {

// What a frame shows of it
struct PartyFrame {
  // The edges of the rays in the rows above ([0]) and below the middle: how
  // far to the right per row away from it, from the left to the right
  struct Fan {
    static constexpr int MOST = 17;
    int n;
    bool red;  // left of the first one
    float slope[MOST], wide[MOST];
  } fans[2];
  bool on;              // any of it is seen
  float cx, cy;         // of the circle, in pixels
  float r;              // inside it the party ...
  bool inside;          // ... or, when it ends, the room
  float fuji;           // pixels below its place
  struct Letter {
    float scale, y;     // 1, 0: at rest; scale 0: not there yet
  } letters[4];
  float glint;          // a stripe of light over the letters, in pixels
};

class Party {
 public:
  static constexpr int PAPERS = 150;
  void init();
  void start(float cx, float cy);  // pixels
  void stop(float cx, float cy);
  void clear() { state_ = OFF; }
  bool showing() const { return state_ != OFF; }
  // `down`: the way things fall
  void update(float dt, const vec3f &down);
  void frame(PartyFrame &f) const;
  // How bright the parts are before it, 1 .. more
  float gain() const { return state_ == ON ? 1 + 0.32f * lim(t_ * 4, 0, 1) : 1; }
  // The papers as triangles: 4 vertices and 6 indices each; returns how many
  int papers(g3::Vertex *v) const;
  const uint16_t *indices() const { return index_; }
  const g3::Material &material() const { return material_; }

 private:
  enum State { OFF, ON, ENDING } state_ = OFF;
  float t_ = 0, cx_ = 240, cy_ = 240, turn_ = 0;
  struct Paper {
    vec3f at, axis;
    float wait, angle, spin, sway, phase, size, fall;
  } papers_[PAPERS];
  uint16_t index_[PAPERS * 6];
  Random random_;
  g3::Shader shader_;
  g3::Material material_;
  void drop(Paper &p, const vec3f &down, bool first);
};

// Pixels [0, 480) of a row, with the room where the party is not
void paintParty(uint16_t *out, int y, const PartyFrame &f, const Shadows &s);
// The letters over a row
void paintLetters(uint16_t *out, int y, const PartyFrame &f);

}  // namespace kagami

#endif
