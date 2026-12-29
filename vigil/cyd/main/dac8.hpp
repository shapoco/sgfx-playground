#ifndef DAC8_HPP
#define DAC8_HPP

// 16-bit samples for a DAC of 8 bits that runs UP times as fast. What the 8
// bits leave out is made up for by the next two samples: the noise moves up
// to where neither ear nor loudspeaker reaches.

#include <cstdint>

struct Dac8 {
  static constexpr int UP = 8;  // 88.2 kHz: slower hisses more, faster takes frames
  static constexpr int QUIET = 4;    // as loud as silence is
  static constexpr int WAIT = 220;   // samples of it (20 ms) until the output stands still
  int last = 0, e1 = 0, e2 = 0, quiet = 0;
  uint32_t random = 1;

  // UP bytes for the next sample
  void put(int v, uint8_t *out) {
    const int from = last, by = v - last;
    last = v;
    quiet = v >= -QUIET && v <= QUIET ? quiet + (quiet <= WAIT) : 0;
    if (quiet > WAIT) {
      // Silence is silent, without the noise of the dither
      e1 = e2 = 0;
      for (int k = 0; k < UP; k++) out[k] = 128;
      return;
    }
    for (int k = 0; k < UP; k++) {
      const int want = from + by * (k + 1) / UP + 32768 + 2 * e1 - e2;
      // Dither, as much as one step of the DAC: without it the errors of a
      // steady input repeat, which is heard as a tone (6 kHz in the pauses)
      random = random * 1664525u + 1013904223u;
      int q = (want + (int)(random >> 24)) >> 8;
      q = q < 0 ? 0 : (q > 255 ? 255 : q);
      const int error = want - (q << 8);
      e2 = e1, e1 = error < -512 ? -512 : (error > 512 ? 512 : error);
      out[k] = (uint8_t)q;
    }
  }
};

#endif
