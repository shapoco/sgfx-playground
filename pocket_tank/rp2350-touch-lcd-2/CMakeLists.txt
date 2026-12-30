# Pocket Tank for the Waveshare RP2350-Touch-LCD-2 (RP2350, 320x240
# ST7789 on SPI, touch). Pico SDK 2.3 or later. See README.md.
#
#   ../preview.sh       # the picture as a PNG file, on the PC
#   ./build.sh          # build/pocket-tank.uf2 (and pocket-tank.elf)
#   ./run.sh            # build and flash (picotool)
#   ./monitor.sh [PORT] # log over USB
#
# ShapoGFX is the clone that SHAPOGFX_PATH points at, added as a
# subdirectory.

cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED ENV{SHAPOGFX_PATH})
    message(FATAL_ERROR
        "SHAPOGFX_PATH is not set: clone https://github.com/shapoco/shapo-gfx and point SHAPOGFX_PATH at it")
endif()

# The board and the Pico SDK ($PICO_SDK_PATH, default ~/pico/pico-sdk)
include(${CMAKE_CURRENT_LIST_DIR}/board/pico_import.cmake)

project(pocket-tank C CXX ASM)
set(CMAKE_CXX_STANDARD 17)
pico_sdk_init()

# The options of ShapoGFX: keep them in step with host/CMakeLists.txt, which
# gives the preview the same ones. As cache variables before
# add_subdirectory(), not as -D in CMAKE_CXX_FLAGS (that replaces the SDK's
# CPU flags).
set(SHAPOGFX_FORMAT_GRAY1 0 CACHE STRING "" FORCE)
set(SHAPOGFX_FORMAT_RGB444 0 CACHE STRING "" FORCE)
# Textured Gouraud spans update their color every 4 pixels: the library's
# default on the RP2040 / RP2350, written out so that the preview can match
set(SHAPOGFX3D_GOURAUD_STEP 4 CACHE STRING "" FORCE)
# The custom shaders of gfx3d (off by default)
set(SHAPOGFX3D_SHADER 1 CACHE STRING "" FORCE)
# The triangles are small and seen from afar: their coordinates need no
# correction for the perspective. Records as they are read, not packed.
set(SHAPOGFX3D_CORRECT_PERSPECTIVE 0 CACHE STRING "" FORCE)
set(SHAPOGFX3D_COMPACT_RECORDS 0 CACHE STRING "" FORCE)
set(SHAPOGFX3D_DEPTH_BITS 16 CACHE STRING "" FORCE)
set(SHAPOGFX3D_LINES 0 CACHE STRING "" FORCE)
set(SHAPOGFX3D_POINTS 0 CACHE STRING "" FORCE)
set(SHAPOGFX3D_VCACHE_SIZE 256 CACHE STRING "" FORCE)
add_subdirectory($ENV{SHAPOGFX_PATH} shapo-gfx)

add_subdirectory(board)

# main/main.cpp connects the application (../app/, every .cpp file there) to the
# board. A new source file is picked up when cmake configures again, which
# build.sh and run.sh always do. Add the SDK libraries the application's
# services need (hardware_adc, hardware_uart, ...) to target_link_libraries.
file(GLOB APP_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/../app/*.cpp)
add_executable(pocket-tank main/main.cpp ${APP_SOURCES})
target_include_directories(pocket-tank PRIVATE ${CMAKE_CURRENT_LIST_DIR} ${CMAKE_CURRENT_LIST_DIR}/../app)
target_link_libraries(pocket-tank PRIVATE board)
# The water and the shaders run from RAM, as the renderer does
set(BOARD_CODE_IN_RAM_FILES *app/app.cpp.o *app/optics.cpp.o)
board_setup(pocket-tank)
# (nothing looks at NaN: Sim::step() looks at the bits)
target_compile_options(pocket-tank PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-O2 -ffast-math>)
