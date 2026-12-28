# Included by ../CMakeLists.txt before project(): selects the board and
# imports the Pico SDK. Board glue (after example/rp2common/pico_project.cmake
# of ShapoGFX 1.26.0).
#
# The SDK is taken from $PICO_SDK_PATH, or ~/pico/pico-sdk when it is not set.
# picotool (which makes the .uf2) from $picotool_DIR, or else the newest one
# the VS Code extension installed under ~/.pico-sdk/picotool/ (otherwise the
# SDK looks for an installed one, and downloads and builds it if there is
# none).

if(NOT PICO_SDK_PATH)
    if(DEFINED ENV{PICO_SDK_PATH})
        set(PICO_SDK_PATH $ENV{PICO_SDK_PATH})
    else()
        set(PICO_SDK_PATH $ENV{HOME}/pico/pico-sdk)
    endif()
endif()
set(PICO_SDK_PATH ${PICO_SDK_PATH} CACHE PATH "Path to the Pico SDK")

# The board header is boards/waveshare_rp2350_touch_lcd_2.h of this directory
# (the SDK has none for this board)
set(PICO_BOARD waveshare_rp2350_touch_lcd_2)
list(APPEND PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/boards)
# The Cortex-M33 cores (the FPU builds of ShapoGFX)
set(PICO_PLATFORM rp2350-arm-s CACHE STRING "Pico platform")

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

if(NOT picotool_DIR AND NOT DEFINED ENV{picotool_DIR})
    file(GLOB BOARD_PICOTOOLS LIST_DIRECTORIES true
        $ENV{HOME}/.pico-sdk/picotool/*/picotool)
    if(BOARD_PICOTOOLS)
        list(SORT BOARD_PICOTOOLS)
        list(GET BOARD_PICOTOOLS -1 BOARD_PICOTOOL)
        set(picotool_DIR ${BOARD_PICOTOOL} CACHE PATH "picotool package")
    endif()
endif()

include(${PICO_SDK_PATH}/external/pico_sdk_import.cmake)
