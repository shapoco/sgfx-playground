#include <algorithm>
#include <cstring>

#include "scenes.hpp"

namespace vessel {

const Scene SCENES[] = {
    {"signal", 16, signalEnter, signalUpdate, blackDraw},
    {"passage", 16, passageEnter, passageUpdate, nullptr},
    {"iron", 17, ironEnter, ironUpdate, nullptr},
    {"mercury", 17, mercuryEnter, mercuryUpdate, nullptr},
    {"nerve", 18, nerveEnter, nerveUpdate, nerveDraw},
    {"skin", 25, skinEnter, skinUpdate, nullptr},
    {"storm", 20, stormEnter, stormUpdate, stormDraw},
    {"dust", 17, dustEnter, dustUpdate, blackDraw},
    {"eye", 13, eyeEnter, eyeUpdate, nullptr},
    {"end", 9, endEnter, endUpdate, blackDraw},
};
const int SCENE_COUNT = sizeof(SCENES) / sizeof(SCENES[0]);

void fillStrip(const g2::Surface &s, uint16_t swapped) {
  for (int i = 0; i < s.height; i++) std::fill_n((uint16_t *)s.linePtr(i), s.width, swapped);
}
void blackDraw(Ctx &, const g2::Surface &s, int, int, int) { fillStrip(s, 0); }

}  // namespace vessel
