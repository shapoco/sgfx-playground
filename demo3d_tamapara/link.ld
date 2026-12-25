/* demo3d on the Tamagotchi Paradise: PRAM に載る 64 KB のイメージ (ランチャが 0 番地に
 * コピーする) と、キャッシュ付きの Flash の窓 (0x10000000 から 1 MB) で動く部分。データと
 * スタックは SRAM。
 *
 * 窓のベースは起動時にこのプログラムの Flash 上の位置に移す (main.cpp、plat_c.c の
 * tb_window_ours())。だから .xip は Flash のどこに置いても 0x10000000 から見え、リンクは
 * 置き場所に依らない。窓の最後の 128 KB はキャッシュを流すための読み出しに使うので置かない。
 *
 * GPL-3.0-or-later (このディレクトリ。hw/NOTICE.md) */
ENTRY(Reset_Handler)
MEMORY {
  PRAM  (rwx) : ORIGIN = 0x00000000, LENGTH = 0x10000
  XIP   (rx)  : ORIGIN = 0x10000000, LENGTH = 0xE0000
  /* 表示中のシーンの、よく読む定数 (sram_scene*.ld)。4 シーン分を同じ番地にリンクし、
   * シーンを切り替えるときに Flash の窓から写す (show.cpp) */
  SCENE (rw)  : ORIGIN = 0x18000000, LENGTH = 0x3200
  SRAM  (rw)  : ORIGIN = 0x18003200, LENGTH = 0x1BE00   /* 上端の 4 KB はスタック (config.hpp) */
}
SECTIONS {
  .pram : {
    KEEP(*(.vectors))          /* 80 語 */
    KEEP(*(.pmxcfg))           /* 0x140: ランチャが見るブロック */
    KEEP(*(.tbcfg))            /* 0x1D8: mkrom.js が読み書きするブロック */
    *(.pram_text*) *(.pram_rodata*) *(.initcode*) *(.initdata*)
    *hw.c.o*(.text* .rodata*) *flash.c.o*(.text* .rodata*) *plat_c.c.o*(.text* .rodata*)
    INCLUDE pram_hot.ld
    *libgcc.a:*(.text* .rodata*)
    *libc_nano.a:*memcpy*(.text*) *libc_nano.a:*memset*(.text*) *libc_nano.a:*memmove*(.text*)
    . = ALIGN(4);
  } > PRAM
  .data : { __data_start = .; *(.data*) . = ALIGN(4); __data_end = .; } > SRAM AT > PRAM
  __data_load = LOADADDR(.data);
  __pram_end = LOADADDR(.data) + SIZEOF(.data);
  .xip_head : { KEEP(*(.xip_head)) } > XIP   /* 窓の先頭: 窓を移せたかを起動時に確かめる印 */
  .scene0 ORIGIN(SCENE) : { INCLUDE sram_scene0.ld . = ALIGN(8); } > SCENE AT > XIP
  .scene1 ORIGIN(SCENE) : { INCLUDE sram_scene1.ld . = ALIGN(8); } > SCENE AT > XIP
  .scene2 ORIGIN(SCENE) : { INCLUDE sram_scene2.ld . = ALIGN(8); } > SCENE AT > XIP
  .scene3 ORIGIN(SCENE) : { INCLUDE sram_scene3.ld . = ALIGN(8); } > SCENE AT > XIP
  __scene0_load = LOADADDR(.scene0); __scene0_size = SIZEOF(.scene0);
  __scene1_load = LOADADDR(.scene1); __scene1_size = SIZEOF(.scene1);
  __scene2_load = LOADADDR(.scene2); __scene2_size = SIZEOF(.scene2);
  __scene3_load = LOADADDR(.scene3); __scene3_size = SIZEOF(.scene3);
  __scene_start = ORIGIN(SCENE);
  .xip : {
    *(.text*) *(.rodata*)
    . = ALIGN(4);
    __init_array_start = .;
    KEEP(*(.init_array*))
    __init_array_end = .;
    . = ALIGN(4);
  } > XIP
  __xip_size = LOADADDR(.xip) + SIZEOF(.xip) - ORIGIN(XIP);
  .bss (NOLOAD) : { __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(8); __bss_end = .; } > SRAM
  /DISCARD/ : { *(.init) *(.fini) *(.fini_array*) *(.eh_frame*) *(.ARM.exidx*) *(.ARM.extab*) *(.comment) *(.ARM.attributes) }
}
