#pragma once
// The generated data (gen/), included by assets.cpp alone
#include "shapoco/gfx2d/compressed.hpp"
#include "shapoco/gfx2d/vg.hpp"
#include "shapoco/gfx3d/rig.hpp"

namespace assets {
namespace g2 = shapoco::gfx2d;
namespace g3 = shapoco::gfx3d;

enum { COATS = 4, LODS = 3 };  // LOD 0: near, 1: middle, 2: far
extern const g3::Scene &horseScene;
extern const g3::Skin *const horseSkin[LODS];
extern const g3::Primitive *const horsePrim[LODS];
extern const g3::Primitive *const heroPrim;            // for the close-up, in the first coat alone
extern const g2::CompressedTexture *const heroCoat;
extern const g3::rig::Animation &gallop, &jumper;
extern const int NODE_HEAD_, NODE_NECK_, NODE_TAIL_;
extern const g3::Primitive *const carouselPrim, *const carouselMidPrim, *const carouselFarPrim;
extern const g2::CompressedTexture *const coat[LODS][COATS];
extern const g2::CompressedTexture *const panorama, *const envmap, *const carouselTex, *const aurora;
extern const uint16_t *const iceMap;  // 512 x 512: snow << 8 | slope
extern const g2::vg::Picture &logo;
extern const g2::Font fontSmall, fontLarge;
}  // namespace assets
