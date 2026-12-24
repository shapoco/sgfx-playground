# Midnight Carousel for the M5Stack CoreP4X (ESP32-P4, 480x480 MIPI-DSI, touch).
# ESP-IDF 5.5.
#
#   ./build.sh          # or: source $IDF_PATH/export.sh; idf.py build
#   ./run.sh [PORT]     # build and flash
#   ./monitor.sh [PORT] # serial log (the frame rate and the timings)
#
# The application is ../app/ (shared with the preview on the PC and the web
# build). This directory has config.hpp (the application's choices for this
# board), sdkconfig.defaults and the board glue: main/ and components/board/
# come from starter/m5corep4x of https://github.com/shapoco/sgfx-examples.
#
# ShapoGFX is an ESP-IDF component itself (named shapo-gfx): the clone that
# SHAPOGFX_PATH points at is added to the component directories.

cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED ENV{SHAPOGFX_PATH})
    message(FATAL_ERROR
        "SHAPOGFX_PATH is not set: clone https://github.com/shapoco/shapo-gfx and point SHAPOGFX_PATH at it")
endif()
set(EXTRA_COMPONENT_DIRS $ENV{SHAPOGFX_PATH})

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(midnight-carousel)

# The frame time is spent in the renderer
idf_component_get_property(shapogfx_lib shapo-gfx COMPONENT_LIB)
target_compile_options(${shapogfx_lib} PRIVATE -O3)
