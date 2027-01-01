# Slit-Scan Waltz for the Cheap Yellow Display (ESP32-2432S028R: ESP32,
# 4 MB flash, no PSRAM, 320x240 SPI panel in landscape, resistive touch).
# ESP-IDF 6.1. See README.md.
#
#   ../preview.sh       # the picture as a PNG file, on the PC
#   ./build.sh          # or: source $IDF_PATH/export.sh; idf.py build
#   ./run.sh [PORT]     # build and flash
#   ./monitor.sh [PORT] # serial log
#
# The first start asks to calibrate screen and touch; keep a finger on the
# screen during a reset to do it again.
#
# ShapoGFX is an ESP-IDF component itself (named shapo-gfx): the clone that
# SHAPOGFX_PATH points at is added to the component directories.
# components/board/linker.lf names its archive (libshapo-gfx.a).

cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED ENV{SHAPOGFX_PATH})
    message(FATAL_ERROR
        "SHAPOGFX_PATH is not set: clone https://github.com/shapoco/shapo-gfx and point SHAPOGFX_PATH at it")
endif()
set(EXTRA_COMPONENT_DIRS $ENV{SHAPOGFX_PATH})

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(slit_scan_waltz)
