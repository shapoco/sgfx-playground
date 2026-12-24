# Preview on the PC: builds app/ against ShapoGFX and writes frames as
# PNG files, drawn in strips the way the board draws them. See
# ../preview.sh.
cmake_minimum_required(VERSION 3.16)
project(preview CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

if(NOT DEFINED ENV{SHAPOGFX_PATH})
  message(FATAL_ERROR
      "SHAPOGFX_PATH is not set: clone https://github.com/shapoco/shapo-gfx and point SHAPOGFX_PATH at it")
endif()

# The screen of the board (M5Stack CoreP4X)
set(SCREEN_W 480)
set(SCREEN_H 480)

# The same options as ../m5corep4x/sdkconfig.defaults gives the board build
set(SHAPOGFX_FORMAT_GRAY1 0 CACHE STRING "" FORCE)
set(SHAPOGFX_FORMAT_RGB444 0 CACHE STRING "" FORCE)
set(SHAPOGFX3D_SHADER 0 CACHE STRING "" FORCE)
set(SHAPOGFX3D_COMPACT_RECORDS 0 CACHE STRING "" FORCE)
set(SHAPOGFX3D_DEPTH_BITS 16 CACHE STRING "" FORCE)
set(SHAPOGFX3D_GOURAUD_STEP 4 CACHE STRING "" FORCE)
set(SHAPOGFX3D_VCACHE_SIZE 1024 CACHE STRING "" FORCE)
set(SHAPOGFX3D_CORRECT_PERSPECTIVE 1 CACHE STRING "" FORCE)
set(SHAPOGFX3D_LINES 0 CACHE STRING "" FORCE)
set(SHAPOGFX3D_POINTS 0 CACHE STRING "" FORCE)
set(SHAPOGFX3D_STACK_DEPTH 8 CACHE STRING "" FORCE)
set(SHAPOGFX3D_LAYER_MAX 2 CACHE STRING "" FORCE)
set(SHAPOGFX_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SHAPOGFX_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory($ENV{SHAPOGFX_PATH} shapo-gfx)

file(GLOB APP_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/../app/*.cpp)
add_executable(preview main.cpp ${APP_SOURCES})
# config.hpp of this directory, then the application
target_include_directories(preview PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../app)
target_compile_definitions(preview PRIVATE SCREEN_W=${SCREEN_W} SCREEN_H=${SCREEN_H})
target_compile_options(preview PRIVATE -Wall -Wextra)
target_link_libraries(preview PRIVATE shapoco::gfx)

# Smaller PNG files when zlib is installed (the preview works without it)
find_package(ZLIB QUIET)
if(ZLIB_FOUND)
  target_link_libraries(preview PRIVATE ZLIB::ZLIB)
  target_compile_definitions(preview PRIVATE PREVIEW_ZLIB)
endif()
