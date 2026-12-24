#include "assets.hpp"

#include "model/aurora.hpp"
#include "model/carousel.hpp"
#include "model/carousel_far.hpp"
#include "model/carousel_mid.hpp"
#include "model/carousel_tex.hpp"
#include "model/coat_far0.hpp"
#include "model/coat_far1.hpp"
#include "model/coat_far2.hpp"
#include "model/coat_far3.hpp"
#include "model/coat_hero.hpp"
#include "model/coat_mid0.hpp"
#include "model/coat_mid1.hpp"
#include "model/coat_mid2.hpp"
#include "model/coat_mid3.hpp"
#include "model/coat_near0.hpp"
#include "model/coat_near1.hpp"
#include "model/coat_near2.hpp"
#include "model/coat_near3.hpp"
#include "model/envmap.hpp"
#include "model/fonts.hpp"
#include "model/horse.hpp"
#include "model/horse_far.hpp"
#include "model/horse_hero.hpp"
#include "model/horse_mid.hpp"
#include "model/ice.hpp"
#include "model/logo.hpp"
#include "model/panorama.hpp"

namespace assets {
const g3::Scene &horseScene = horse_model::scene;
const g3::Skin *const horseSkin[LODS] = {&horse_model::skin0, &horse_mid_model::skin0, &horse_far_model::skin0};
const g3::Primitive *const horsePrim[LODS] = {horse_model::mesh0Prims, horse_mid_model::mesh0Prims,
                                              horse_far_model::mesh0Prims};
const g3::Primitive *const heroPrim = horse_hero_model::mesh0Prims;
const g3::rig::Animation &gallop = horse_model::anim_gallop, &jumper = horse_model::anim_jumper;
const int NODE_HEAD_ = horse_model::NODE_HEAD, NODE_NECK_ = horse_model::NODE_NECK1, NODE_TAIL_ = horse_model::NODE_TAIL1;
const g3::Primitive *const carouselPrim = carousel_model::mesh0Prims, *const carouselMidPrim = carousel_mid_model::mesh0Prims, *const carouselFarPrim = carousel_far_model::mesh0Prims;
const g2::CompressedTexture *const coat[LODS][COATS] = {
    {&gen::coat_near0, &gen::coat_near1, &gen::coat_near2, &gen::coat_near3},
    {&gen::coat_mid0, &gen::coat_mid1, &gen::coat_mid2, &gen::coat_mid3},
    {&gen::coat_far0, &gen::coat_far1, &gen::coat_far2, &gen::coat_far3}};
const g2::CompressedTexture *const panorama = &gen::panorama, *const envmap = &gen::envmap,
                                   *const carouselTex = &gen::carousel_tex, *const aurora = &gen::aurora;
const g2::CompressedTexture *const heroCoat = &gen::coat_hero;
const uint16_t *const iceMap = gen::iceMap;
const g2::vg::Picture &logo = gen_logo::picture;
const g2::Font fontSmall = &fonts::Cinzel18, fontLarge = &fonts::Cinzel30;
}  // namespace assets
