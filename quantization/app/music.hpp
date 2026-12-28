#ifndef MUSIC_HPP
#define MUSIC_HPP

// The music (../bgm/bgm.adpcm, in the board's flash), decoded while it plays.
// The application says where the demo is, a board's audio task (main/) takes
// the samples. A board without sound uses none of this.

#include <cstddef>
#include <cstdint>

namespace music {

constexpr int RATE = 11025;  // samples per second, one channel

// The board, before its audio task starts
void open(const uint8_t *data, size_t bytes);

// Every frame: where in the music the demo is, in seconds (silent before 0
// and after the end). `cut` changes whenever it has jumped there
void follow(float seconds, uint32_t cut);

void setVolume(float volume);  // 0..1

// The next n samples; they are heard `latency` seconds from now
void read(int16_t *out, int n, float latency);

// How far what is heard is behind the demo, in seconds, and the jumps so far
void status(float &behind, int &jumps);

}  // namespace music

#endif
