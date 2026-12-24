#pragma once
// Depth of field like gfx3d::depthOfField() at size 2, with its parameters and its picture, but
// for RGB565_SWAPPED alone and faster: the colors stay spread over 32 bits between the passes,
// and the four pixels of a blurred one share its product wherever they lie at the same depth.
#include "shapoco/gfx3d/gfx3d.hpp"

namespace blur {
namespace g3 = shapoco::gfx3d;
size_t workBytes(int w, int h);
// rows, depth: as in depthOfField(); w and h even
void run(const g3::DepthOfField &dof, uint16_t *const *rows, int w, int h, const uint16_t *depth, void *work);
}  // namespace blur
