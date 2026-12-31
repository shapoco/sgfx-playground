# Kagami Mochi for the M5Stack CoreP4X (ESP32-P4, 480x480 MIPI-DSI,
# touch). ESP-IDF 6.1. See README.md.
#
#   ../preview.sh       # the picture as a PNG file, on the PC
#   ./build.sh          # or: source $IDF_PATH/export.sh; idf.py build
#   ./run.sh [PORT]     # build and flash
#   ./monitor.sh [PORT] # serial log
#   ./build_release.sh  # one file to hand out, in build_release/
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
project(kagami-mochi)
