#pragma once
// The frozen lake: a span shader over the mirrored scene drawn before it
#include "shapoco/gfx3d/shader.hpp"

namespace ice {
namespace g3 = shapoco::gfx3d;
constexpr int MIPS = 5;
struct Uniforms {
  g3::vec3f eye, fwd, right, up;
  float focal, cx, cy;
  g3::vec3f moon;       // light on the snow from the sky, 0..1
  g3::vec3f lamp;       // from the carousel, at its foot
  const uint16_t *const *maps;  // 512 x 512 and MIPS - 1 halvings, in tiles of 8 x 8 (a cache line): snow << 8 | slope
  const g3::DepthMap *shadow;  // its screenToMap for x in pairs of pixels
  uint32_t frame;  // changes with the picture
};
void span(const g3::SpanShaderContext &ctx, g3::SpanArgs &a);
// The panorama: its texels as they are (RGB565_SWAPPED)
void sky(const g3::SpanShaderContext &ctx, g3::SpanArgs &a);
}  // namespace ice
