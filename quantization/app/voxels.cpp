#include "voxels.hpp"

namespace demo {

void putLeaving(Stage &s, float since, int count, float x0, float y0, float z, float size, int cols, int rows, float way) {
  for (int i = 0; i < count; i++) {
    const uint32_t h = g2::hash32((uint32_t)i * 977 + 13);
    const float life = 7.0f + (h & 7) * 0.6f, at0 = since - (float)(h >> 3 & 255) / 255 * life;
    if (at0 < 0) continue;
    const float n0 = (float)g3::floorInt(at0 / life), u = at0 / life - n0;
    const uint32_t o = g2::hash32(h + (uint32_t)n0 * 101);
    const float big = size * ((o >> 20 & 7) == 0 ? 2.0f : ((o >> 20 & 3) == 1 ? 0.5f : 1.0f));
    const vec3f p = {x0 + size * (0.5f + (float)(o % cols)), y0 + size * (0.5f + (float)((o >> 8) % rows)), z + (u * u * 0.8f + u * 0.2f) * way};
    const float half = big * 0.5f * FILL * smooth(0, 0.08f, u) * (1 - smooth(0.85f, 1, u));
    if (half > 0.02f) s.cube(p, half, o, 0.4f * (1 - smooth(0, 0.2f, u)), 1, 63, 0.8f * (1 - u));
  }
}

}  // namespace demo
