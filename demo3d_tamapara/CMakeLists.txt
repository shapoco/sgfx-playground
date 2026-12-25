# ShapoGFX の demo3d を Tamagotchi Paradise で動かす。純正ファームウェアのゲストとして動く。
# このディレクトリは GPL-3.0-or-later (LICENSE、hw/NOTICE.md)。手順は README.md
#
# 要るもの: arm-none-eabi-gcc (13 で確認)、cmake、ninja、環境変数 SHAPOGFX_PATH、
# sgfx-examples (既定はこのリポジトリの隣。環境変数 SGFX_EXAMPLES_PATH で変えられる)
cmake_minimum_required(VERSION 3.13)
if(NOT CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE ${CMAKE_CURRENT_LIST_DIR}/toolchain.cmake)
endif()
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
project(demo3d_tamapara C CXX)
set(CMAKE_CXX_STANDARD 17)

if(NOT DEFINED ENV{SHAPOGFX_PATH})
    message(FATAL_ERROR "SHAPOGFX_PATH is not set")
endif()
if(DEFINED ENV{SGFX_EXAMPLES_PATH})
    set(EXAMPLES $ENV{SGFX_EXAMPLES_PATH})
else()
    get_filename_component(EXAMPLES ${CMAKE_CURRENT_LIST_DIR}/../../sgfx-examples ABSOLUTE)
endif()
set(APP ${EXAMPLES}/demo/demo3d/app)
if(NOT EXISTS ${APP}/scene.hpp)
    message(FATAL_ERROR "demo3d not found in ${EXAMPLES}: set SGFX_EXAMPLES_PATH to a clone of sgfx-examples")
endif()

# FPU が無いので固定小数点、アリーナを節約する小さいレコード (PicoSystem 版と同じ)。
# 使わない画素形式とアンチエイリアスは外す
set(SHAPOGFX_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SHAPOGFX_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(SHAPOGFX3D_FIXED_POINT 1 CACHE STRING "" FORCE)
set(SHAPOGFX3D_COMPACT_RECORDS 2 CACHE STRING "" FORCE)
set(SHAPOGFX3D_SHADER 1 CACHE STRING "" FORCE)
set(SHAPOGFX2D_ANTIALIAS 0 CACHE STRING "" FORCE)
set(SHAPOGFX_FORMAT_RGB565 0 CACHE STRING "" FORCE)
set(SHAPOGFX_FORMAT_RGB444 0 CACHE STRING "" FORCE)
set(SHAPOGFX_FORMAT_GRAY1 0 CACHE STRING "" FORCE)
add_subdirectory($ENV{SHAPOGFX_PATH} shapo-gfx)

add_executable(demo3d main.cpp show.cpp plat_c.c hw/hw.c hw/flash.c
    ${APP}/plant_by_the_window.cpp ${APP}/snowy_mountain.cpp ${APP}/nightmare_city.cpp ${APP}/arowana_tank.cpp)
set_target_properties(demo3d PROPERTIES SUFFIX .elf)
target_include_directories(demo3d PRIVATE ${CMAKE_CURRENT_LIST_DIR} ${CMAKE_CURRENT_LIST_DIR}/hw ${APP})
target_compile_options(demo3d PRIVATE -Wall -Wextra)
# hw/ は TexBreakout のたまパラ版と同じスイッチでビルドする (パネルの SPI 48 MHz、DMA 転送)。
# 丸ごと PRAM に載り、速さは要らないので -Os (-O2 より 4.5 KB 小さく、その分を描画のコードに使う)
set_source_files_properties(hw/hw.c hw/flash.c plat_c.c PROPERTIES
    COMPILE_DEFINITIONS "FAST_LCD;LCD_FASTCLK;LCD_DMA;TONE_FIX;BL_SLEEP"
    COMPILE_OPTIONS "-Os;-std=gnu11;-Wno-unused-const-variable;-Wno-unused-function;-Wno-override-init")
target_link_libraries(demo3d PRIVATE shapoco::gfx)
# (--no-check-sections: シーンごとのデータは SRAM の同じ番地に重ねてリンクする。link.ld)
target_link_options(demo3d PRIVATE -nostartfiles --specs=nano.specs --specs=nosys.specs
    -Wl,--gc-sections -Wl,--no-check-sections -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/demo3d.map
    -L${CMAKE_CURRENT_LIST_DIR} -T${CMAKE_CURRENT_LIST_DIR}/link.ld)
set_property(TARGET demo3d APPEND PROPERTY LINK_DEPENDS
    ${CMAKE_CURRENT_LIST_DIR}/link.ld ${CMAKE_CURRENT_LIST_DIR}/pram_hot.ld
    ${CMAKE_CURRENT_LIST_DIR}/sram_scene0.ld ${CMAKE_CURRENT_LIST_DIR}/sram_scene1.ld
    ${CMAKE_CURRENT_LIST_DIR}/sram_scene2.ld ${CMAKE_CURRENT_LIST_DIR}/sram_scene3.ld)
add_custom_command(TARGET demo3d POST_BUILD
    COMMAND arm-none-eabi-objcopy -O binary -j .pram -j .data $<TARGET_FILE:demo3d> ${CMAKE_CURRENT_BINARY_DIR}/pram.bin
    COMMAND arm-none-eabi-objcopy -O binary -j .xip_head -j .scene0 -j .scene1 -j .scene2 -j .scene3 -j .xip $<TARGET_FILE:demo3d> ${CMAKE_CURRENT_BINARY_DIR}/xip.bin
    COMMAND arm-none-eabi-size -A $<TARGET_FILE:demo3d>
    VERBATIM)
