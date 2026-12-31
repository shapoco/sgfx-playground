#ifndef KAGAMI_ASSETS_HPP
#define KAGAMI_ASSETS_HPP

// The files of app/model/, linked into the program as they are (made by the
// scripts in assets/, see make_models.sh)

#include <cstdint>

#define KAGAMI_ASSET(name) extern "C" const uint8_t asset_##name[]
KAGAMI_ASSET(room);
KAGAMI_ASSET(probe);
KAGAMI_ASSET(sanpo_mesh);
KAGAMI_ASSET(sanpo_tex);
KAGAMI_ASSET(cake1_mesh);
KAGAMI_ASSET(cake2_mesh);
KAGAMI_ASSET(cake_tex);
KAGAMI_ASSET(daidai_mesh);
KAGAMI_ASSET(daidai_tex);
KAGAMI_ASSET(fuji);
KAGAMI_ASSET(text);
KAGAMI_ASSET(sounds);
#undef KAGAMI_ASSET

#endif
