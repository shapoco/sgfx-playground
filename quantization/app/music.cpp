#include "music.hpp"

#include <atomic>
#include <cmath>

namespace music {
namespace {

// Blocks of 256 bytes: the 4 samples before it (16 bits, little endian, the
// latest first), 4 weights that predict a sample from the last four (16 bits,
// 4096: 1), the index of the step, 0, then 476 samples of 4 bits (the steps of
// IMA ADPCM), the low half of a byte first. ../bgm/encode.py says why
constexpr int BLOCK_BYTES = 256, BLOCK = 476, HEAD = 18;

const int16_t STEP[89] = {7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,   28,
                          31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,  118,
                          130,   143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,  494,
                          544,   598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878, 2066,
                          2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845, 8630,
                          9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
const int8_t MOVE[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

const uint8_t *data = nullptr;
int total = 0;  // samples

// Written by the application, read by the audio task
std::atomic<int32_t> target{-RATE};
std::atomic<uint32_t> targetCut{0};
std::atomic<int32_t> gain{256};
// The other way round
std::atomic<int32_t> lag{0};
std::atomic<int> jumped{0};

// The audio task's
uint32_t cutSeen = 0xFFFFFFFF;
int pos = -RATE;       // the next sample; before 0 and from `total` on: silence
int level = 0, index = 0;
int32_t past[4], weight[4];
int astray = 0;        // samples for which it has been out of step
int rest = 0;          // of what was playing before a jump: fades out
int attack = 0;        // samples since the jump

constexpr int FADE = 256;

int next() {
  const int at = pos++;
  if (at < 0 || at >= total) return 0;
  const uint8_t *b = data + at / BLOCK * BLOCK_BYTES;
  const int i = at % BLOCK;
  if (!i) {
    for (int k = 0; k < 4; k++) past[k] = (int16_t)(b[k * 2] | b[k * 2 + 1] << 8), weight[k] = (int16_t)(b[8 + k * 2] | b[9 + k * 2] << 8);
    index = b[16];
  }
  const int c = b[HEAD + (i >> 1)] >> (i & 1) * 4 & 15, st = STEP[index];
  int v = st >> 3;
  if (c & 4) v += st;
  if (c & 2) v += st >> 1;
  if (c & 1) v += st >> 2;
  int64_t sum = 0;
  for (int k = 0; k < 4; k++) sum += (int64_t)past[k] * weight[k];
  level = (int)(sum >> 12) + (c & 8 ? -v : v);
  level = level < -32768 ? -32768 : (level > 32767 ? 32767 : level);
  past[3] = past[2], past[2] = past[1], past[1] = past[0], past[0] = level;
  index += MOVE[c & 7];
  index = index < 0 ? 0 : (index > 88 ? 88 : index);
  return level;
}

void jump(int to) {
  // (decoding can begin at a block only)
  rest = pos > 0 && pos <= total ? level : 0;
  attack = 0;
  pos = to;
  if (to > 0 && to < total) {
    pos = to / BLOCK * BLOCK;
    while (pos < to) next();
  }
  jumped++;
}

}  // namespace

void open(const uint8_t *d, size_t bytes) {
  data = d;
  total = (int)(bytes / BLOCK_BYTES) * BLOCK;
}

void follow(float seconds, uint32_t cut) {
  target = (int32_t)((seconds < -1 ? -1 : (seconds > 1000 ? 1000 : seconds)) * RATE);
  targetCut = cut;
}

void setVolume(float volume) { gain = (int32_t)((volume < 0 ? 0 : (volume > 1 ? 1 : volume)) * 256); }

void read(int16_t *out, int n, float latency) {
  const int want = target + (int)(latency * RATE);
  const uint32_t cut = targetCut;
  const int behind = want - pos;
  lag = behind;
  // The clock of the samples and that of the demo are the same crystal's. A
  // late frame makes the demo look late for a moment: only what lasts counts
  astray = std::abs(behind) > RATE / 10 ? astray + n : 0;
  const bool silent = (want < 0 && pos < 0) || (want >= total && pos >= total);
  if (cut != cutSeen || (astray > RATE && !silent)) {
    cutSeen = cut;
    astray = 0;
    jump(want);
  }
  const int g = gain;
  for (int i = 0; i < n; i++) {
    int v = next();
    if (attack < FADE) {
      v = (v * attack + rest * (FADE - attack)) / FADE;
      attack++;
    }
    out[i] = (int16_t)(v * g >> 8);
  }
}

void status(float &behind, int &jumps) { behind = (float)lag / RATE, jumps = jumped; }

}  // namespace music
