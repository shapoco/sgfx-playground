#ifndef KAGAMI_SFX_HPP
#define KAGAMI_SFX_HPP

// The sounds. play() is called by the application, mix() by the task of the
// loudspeaker (main/audio.cpp).

#include <cstdint>

namespace kagami::sfx {

// In the order of LIST in assets/make_sounds.py
enum Sound : uint8_t { WOOD1, WOOD2, WOOD3, CAKE_1, CAKE_2, PEEL, SNAP, BREAK, RUIN, FANFARE, COUNT };
constexpr int RATE = 24000;

void play(Sound s, float volume, float pitch = 1);
// A part meets a wall or another part at so many cm/s
void hit(int part, float speed, bool wall);
void setVolume(float v);
void mix(int16_t *out, int n);

}  // namespace kagami::sfx

#endif
