# ShapoGFX の demo3d を RP2350 (Raspberry Pi Pico 2) で動かし、HSTX から DVI-D で出力する。
# 手順は README.md
#
# 要るもの: arm-none-eabi-gcc、cmake、ninja、Pico SDK 2.3 以降 (環境変数 PICO_SDK_PATH、
# 既定は ~/pico/pico-sdk)、環境変数 SHAPOGFX_PATH、sgfx-examples (既定はこのリポジトリの隣。
# 環境変数 SGFX_EXAMPLES_PATH で変えられる)
cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED ENV{SHAPOGFX_PATH})
    message(FATAL_ERROR
        "SHAPOGFX_PATH is not set: clone https://github.com/shapoco/shapo-gfx and point SHAPOGFX_PATH at it")
endif()
if(DEFINED ENV{SGFX_EXAMPLES_PATH})
    set(EXAMPLES $ENV{SGFX_EXAMPLES_PATH})
else()
    get_filename_component(EXAMPLES ${CMAKE_CURRENT_LIST_DIR}/../../sgfx-examples ABSOLUTE)
endif()
set(APP ${EXAMPLES}/demo/demo3d/app)
if(NOT EXISTS ${APP}/demo3d.hpp)
    message(FATAL_ERROR "demo3d not found in ${EXAMPLES}: set SGFX_EXAMPLES_PATH to a clone of sgfx-examples")
endif()

if(DEFINED ENV{PICO_SDK_PATH})
    set(PICO_SDK_PATH $ENV{PICO_SDK_PATH})
else()
    set(PICO_SDK_PATH $ENV{HOME}/pico/pico-sdk)
endif()
set(PICO_BOARD pico2 CACHE STRING "Board")
set(PICO_PLATFORM rp2350-arm-s CACHE STRING "Pico platform")
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
# .uf2 を作る picotool は、VS Code 拡張が入れたものがあれば使う (無ければ SDK に任せる)
if(NOT picotool_DIR AND NOT DEFINED ENV{picotool_DIR})
    file(GLOB PICOTOOLS LIST_DIRECTORIES true $ENV{HOME}/.pico-sdk/picotool/*/picotool)
    if(PICOTOOLS)
        list(SORT PICOTOOLS)
        list(GET PICOTOOLS -1 PICOTOOL)
        set(picotool_DIR ${PICOTOOL} CACHE PATH "picotool package")
    endif()
endif()
include(${PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(demo3d_hdmi_rp2 C CXX ASM)
set(CMAKE_CXX_STANDARD 17)
pico_sdk_init()

# 描画先は RGB565_SWAPPED だけ。RGB565 も有効にすると RAM に置く描画コードが 35 KB 増え、
# アリーナが入らなくなる。HSTX に渡すときのバイトの入れ替えは DMA がする (dvi_out.cpp)
set(SHAPOGFX_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(SHAPOGFX3D_SHADER 1 CACHE STRING "" FORCE)
set(SHAPOGFX_FORMAT_RGB565 0 CACHE STRING "" FORCE)
add_subdirectory($ENV{SHAPOGFX_PATH} shapo-gfx)
# RP2 の補間器を使う経路を有効にする
target_link_libraries(shapogfx PRIVATE hardware_interp_headers)

add_executable(demo3d main.cpp dvi_out.cpp clocks.cpp
    ${APP}/demo3d.cpp ${APP}/plant_by_the_window.cpp ${APP}/snowy_mountain.cpp
    ${APP}/nightmare_city.cpp ${APP}/arowana_tank.cpp)
target_include_directories(demo3d PRIVATE ${CMAKE_CURRENT_LIST_DIR} ${APP})
set_source_files_properties(main.cpp dvi_out.cpp clocks.cpp PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")
target_link_libraries(demo3d PRIVATE shapoco::gfx
    pico_stdlib pico_multicore hardware_clocks hardware_dma hardware_interp hardware_pll hardware_vreg)
target_compile_definitions(demo3d PRIVATE
    PICO_CORE1_STACK_SIZE=0  # core1 のスタックは main.cpp にあるので、SCRATCH_X は core0 のスタックに
    PICO_MALLOC_PANIC=0)     # アリーナが確保できなければ main.cpp が知らせる
# ログは SEGGER RTT (デバッグプローブ経由。monitor.sh)
pico_enable_stdio_uart(demo3d 0)
pico_enable_stdio_usb(demo3d 0)
pico_enable_stdio_rtt(demo3d 1)
pico_add_extra_outputs(demo3d)

# 3D レンダラとシーンのコードは RAM から実行する (16 KB の XIP キャッシュ越しでは互いを
# 追い出し合う)。SDK のリンカスクリプトの Flash 用 .text の規則から外すと、.data の
# *(.text*) が拾って RAM に入る。モデル (メッシュとテクスチャ) は Flash に残す
set(IN_RAM "*libshapogfx.a:gfx3d.cpp.o *libshapogfx.a:scene.cpp.o")
foreach(scene plant_by_the_window snowy_mountain nightmare_city arowana_tank)
    string(APPEND IN_RAM " *app/${scene}.cpp.o")
endforeach()
set(EXCLUDES default_text_excludes.incl)
set(EXCLUDES_SRC ${PICO_SDK_PATH}/src/rp2_common/pico_standard_link/script_include/${EXCLUDES})
set(EXCLUDES_RULE "*(EXCLUDE_FILE(*libgcc.a:")
if(NOT EXISTS ${EXCLUDES_SRC})
    message(FATAL_ERROR "Pico SDK 2.3 or later is needed (${EXCLUDES_SRC} not found)")
endif()
file(READ ${EXCLUDES_SRC} TEXT)
string(FIND "${TEXT}" "${EXCLUDES_RULE}" FOUND)
if(FOUND EQUAL -1)
    message(FATAL_ERROR "${EXCLUDES_SRC} has no ${EXCLUDES_RULE} rule")
endif()
string(REPLACE "${EXCLUDES_RULE}" "*(EXCLUDE_FILE(${IN_RAM} *libgcc.a:" TEXT "${TEXT}")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/code_in_ram/${EXCLUDES} "${TEXT}")
pico_add_linker_script_override_path(demo3d ${CMAKE_CURRENT_BINARY_DIR}/code_in_ram FILES ${EXCLUDES})
