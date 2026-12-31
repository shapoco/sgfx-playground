#include "assets.hpp"

// MODEL_DIR comes from the build (host/CMakeLists.txt, main/CMakeLists.txt)
#define ASSET(name, file)                                                                                     \
  __asm__(".section .rodata.asset_" #name ",\"a\"\n.balign 16\n.global asset_" #name "\nasset_" #name ":\n" \
          ".incbin \"" MODEL_DIR "/" file "\"\n.balign 4\n.previous\n")

ASSET(room, "room.bin");
ASSET(probe, "probe.bin");
ASSET(sanpo_mesh, "sanpo.mesh");
ASSET(sanpo_tex, "sanpo.tex");
ASSET(cake1_mesh, "cake1.mesh");
ASSET(cake2_mesh, "cake2.mesh");
ASSET(cake_tex, "cake.tex");
ASSET(daidai_mesh, "daidai.mesh");
ASSET(daidai_tex, "daidai.tex");
ASSET(fuji, "fuji.bin");
ASSET(text, "text.bin");
ASSET(sounds, "sounds.bin");
