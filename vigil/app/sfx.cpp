// The sounds: IMA ADPCM at 16 kHz, a few at a time, and the wind. play() is called by the fight,
// mix() by the task of the loudspeaker; a ring of orders is all they share.

#include <atomic>

#include "actors.hpp"
#include "model/sounds.hpp"

namespace vigil::sfx {

namespace {

struct Order {
  uint8_t sound;
  uint16_t volume;  // out of 256
  uint16_t step;    // 4096: as recorded
};
constexpr unsigned RING = 16;
Order orders[RING];
std::atomic<unsigned> written{0}, read{0};
std::atomic<int> loudness{256};
vec3f ears = {0, 0, 0};

constexpr int16_t STEPS[89] = {7,    8,    9,    10,   11,   12,   13,   14,   16,   17,   19,   21,    23,    25,    28,    31,    34,   37,
                               41,   45,   50,   55,   60,   66,   73,   80,   88,   97,   107,  118,   130,   143,   157,   173,   190,  209,
                               230,  253,  279,  307,  337,  371,  408,  449,  494,  544,  598,  658,   724,   796,   876,   963,   1060, 1166,
                               1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660,  4026,  4428,  4871,  5358,  5894, 6484,
                               7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};

struct Voice {
  const uint8_t *data = nullptr;
  uint32_t length = 0, at = 0;  // samples
  int predicted = 0, index = 0, last = 0;
  uint32_t phase = 0, step = 4096;
  int volume = 0;
  bool loop = false;

  void begin(int sound, int v, uint32_t s, bool l) {
    data = (const uint8_t *)sound_data::sounds[sound].data, length = sound_data::sounds[sound].samples;
    at = 0, predicted = index = last = 0, phase = 0, step = s, volume = v, loop = l;
  }
  bool next() {
    if (at >= length) {
      if (!loop) return data = nullptr, false;
      at = 0, predicted = index = 0;
    }
    const int c = data[at >> 1] >> ((at & 1) * 4) & 15;
    at++;
    const int s = STEPS[index];
    int d = s >> 3;
    if (c & 4) d += s;
    if (c & 2) d += s >> 1;
    if (c & 1) d += s >> 2;
    last = predicted;
    predicted += c & 8 ? -d : d;
    predicted = predicted > 32767 ? 32767 : (predicted < -32768 ? -32768 : predicted);
    index += (c & 7) < 4 ? -1 : ((c & 7) - 3) * 2;
    index = index < 0 ? 0 : (index > 88 ? 88 : index);
    return true;
  }
};
constexpr int VOICES = 7;
Voice voices[VOICES + 1];  // the last: the wind

}  // namespace

static_assert(sound_data::COUNT == COUNT + 1, "make_sounds.py and enum Sound differ");

void listen(const vec3f &p) { ears = p; }
void setVolume(float v) { loudness.store((int)(clampf(v, 0, 2) * 256)); }

void play(Sound s, const vec3f &at, float volume, float pitch) {
  const float d = length(at - ears);
  const int v = (int)(256 * volume / (1 + d * d * 0.030f));
  if (v < 6) return;
  const unsigned w = written.load(std::memory_order_relaxed);
  if (w - read.load(std::memory_order_acquire) >= RING) return;
  orders[w % RING] = {(uint8_t)s, (uint16_t)(v > 500 ? 500 : v), (uint16_t)(pitch * 4096)};
  written.store(w + 1, std::memory_order_release);
}

void mix(int16_t *out, int n) {
  for (unsigned r = read.load(std::memory_order_relaxed); r != written.load(std::memory_order_acquire); r++) {
    const Order o = orders[r % RING];
    read.store(r + 1, std::memory_order_release);
    // A free voice, or the one that is nearest to its end
    Voice *best = voices;
    for (int i = 0; i < VOICES; i++) {
      Voice &v = voices[i];
      if (!v.data) {
        best = &v;
        break;
      }
      if (v.length - v.at < best->length - best->at) best = &v;
    }
    best->begin(o.sound, o.volume, o.step, false);
  }
  Voice &wind = voices[VOICES];
  if (!wind.data) wind.begin(COUNT, 150, 4096, true);
  constexpr int BLOCK = 128;
  int32_t sum[BLOCK];
  while (n > 0) {
    const int m = n < BLOCK ? n : BLOCK;
    for (int i = 0; i < m; i++) sum[i] = 0;
    for (auto &v : voices) {
      if (!v.data) continue;
      for (int i = 0; i < m; i++) {
        v.phase += v.step;
        bool on = true;
        while (v.phase >= 4096 && on) v.phase -= 4096, on = v.next();
        if (!on) break;
        sum[i] += (v.last + ((v.predicted - v.last) * (int)v.phase >> 12)) * v.volume >> 8;
      }
    }
    const int l = loudness.load(std::memory_order_relaxed);
    for (int i = 0; i < m; i++) {
      // Soft at the top: many blows at once must not crackle
      int x = (int)((int64_t)sum[i] * l >> 8);
      const int a = x < 0 ? -x : x;
      if (a > 20000) {
        const int over = a - 20000;
        const int y = 20000 + (int)((int64_t)over * 12000 / (over + 12000));
        x = x < 0 ? -y : y;
      }
      out[i] = (int16_t)x;
    }
    out += m, n -= m;
  }
}

}  // namespace vigil::sfx
