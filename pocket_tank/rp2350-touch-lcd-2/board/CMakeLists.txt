# Board glue for the Waveshare RP2350-Touch-LCD-2: clocks, the panel
# (ST7789T3 on SPI, written by DMA), the touch controller (CST816D), the
# post-mortem diagnostics and the frame loop. After example/rp2common/ of
# ShapoGFX 1.26.0. Added by ../CMakeLists.txt after pico_sdk_init() and after
# ShapoGFX (the target shapogfx):
#
#   add_subdirectory(board)
#   target_link_libraries(app PRIVATE board)
#   board_setup(app)
#
# Options (./build.sh -D...; do not pass them in CMAKE_CXX_FLAGS, which
# replaces the SDK's CPU flags):
#   -DBOARD_LCD_FLIP=ON        turn the screen by 180 degrees
#   -DBOARD_STDIO_UART=ON      log to UART0 (GP0/GP1) instead of USB
#   -DBOARD_CODE_IN_RAM=OFF    the 3D renderer's code in flash (saves RAM)
#
# A project may name more object files to keep in RAM before it calls
# board_setup(), as patterns of a linker script's EXCLUDE_FILE:
#   set(BOARD_CODE_IN_RAM_FILES *app/shaders.cpp.o)   their code, when
#                              BOARD_CODE_IN_RAM is on (code that runs for
#                              every pixel, next to the renderer's)
#   set(BOARD_RODATA_IN_RAM_FILES *app/textures.cpp.o)  their constant data
#                              (textures read for every pixel)
#   -DBOARD_SYS_KHZ=...        system clock (default 250000)
#   -DBOARD_FLASH_CLKDIV=...   flash clock = clk_sys / n (default 3)
#   -DBOARD_LCD_BAUD=...       SPI clock of the panel (default 62500000)

option(BOARD_LCD_FLIP "Turn the screen by 180 degrees" OFF)
option(BOARD_STDIO_UART "Log to UART0 instead of USB" OFF)
# The code of the 3D renderer in RAM: through the 16 KB XIP cache it and the
# application's code would push each other out
option(BOARD_CODE_IN_RAM "Run the 3D renderer's code from RAM" ON)
# Empty: the defaults of clocks.hpp / board.cpp
set(BOARD_CLOCK_OPTIONS
    BOARD_SYS_KHZ BOARD_VREG BOARD_FLASH_CLKDIV
    BOARD_FLASH_RXDELAY BOARD_PERI_DIV BOARD_LCD_BAUD)
set(BOARD_SYS_KHZ "" CACHE STRING "System clock in kHz")
set(BOARD_VREG "" CACHE STRING "Core voltage (a VREG_VOLTAGE_* name)")
set(BOARD_FLASH_CLKDIV "" CACHE STRING "Flash clock divider")
set(BOARD_FLASH_RXDELAY "" CACHE STRING "Flash sampling delay")
set(BOARD_PERI_DIV "" CACHE STRING "clk_peri = clk_sys / n (1..3)")
set(BOARD_LCD_BAUD "" CACHE STRING "SPI clock of the panel in Hz")

# hardware_interp_headers brings PICO_RP2350 and hardware/interp.h, which turn
# the RP2 interpolator paths of the library on (the program links
# hardware_interp itself)
target_link_libraries(shapogfx PRIVATE hardware_interp_headers)

# An INTERFACE library, as the SDK's are: its sources and the SDK's are
# compiled once, by the program
set(BOARD_SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/board.cpp
    ${CMAKE_CURRENT_LIST_DIR}/clocks.cpp
    ${CMAKE_CURRENT_LIST_DIR}/diag.cpp
    ${CMAKE_CURRENT_LIST_DIR}/imu_qmi8658.cpp
    ${CMAKE_CURRENT_LIST_DIR}/panel_st7789.cpp
    ${CMAKE_CURRENT_LIST_DIR}/touch_cst816.cpp
)
set(BOARD_SOURCES ${BOARD_SOURCES} PARENT_SCOPE)
add_library(board INTERFACE)
target_sources(board INTERFACE ${BOARD_SOURCES})
target_include_directories(board INTERFACE ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(board INTERFACE
    shapoco::gfx
    pico_stdlib
    pico_multicore
    hardware_clocks
    hardware_dma
    hardware_i2c
    hardware_interp
    hardware_pwm
    hardware_spi
    hardware_vreg
    hardware_watchdog
)
target_compile_definitions(board INTERFACE
    BOARD_LCD_FLIP=$<BOOL:${BOARD_LCD_FLIP}>
    # core1 runs on a stack of its own (board.cpp), which leaves SCRATCH_X
    # to core0's stack
    PICO_CORE1_STACK_SIZE=0
    # malloc() returns null when the heap is full instead of stopping the
    # program (board::alloc() reports it)
    PICO_MALLOC_PANIC=0
)
foreach(opt IN LISTS BOARD_CLOCK_OPTIONS)
    if(NOT "${${opt}}" STREQUAL "")
        target_compile_definitions(board INTERFACE ${opt}=${${opt}})
    endif()
endforeach()

# The settings of the executable
function(board_setup target)
    # Warnings for the project's own sources (not the SDK's, which the target
    # compiles as well)
    get_target_property(OWN_SOURCES ${target} SOURCES)
    set_property(SOURCE ${OWN_SOURCES} ${BOARD_SOURCES}
        TARGET_DIRECTORY ${target}
        APPEND PROPERTY COMPILE_OPTIONS -Wall -Wextra)
    if(BOARD_STDIO_UART)
        pico_enable_stdio_usb(${target} 0)
        pico_enable_stdio_uart(${target} 1)
    else()
        pico_enable_stdio_usb(${target} 1)
        pico_enable_stdio_uart(${target} 0)
    endif()
    pico_add_extra_outputs(${target})
    if(BOARD_CODE_IN_RAM)
        board_code_in_ram(${target} *libshapogfx.a:gfx3d.cpp.o *libshapogfx.a:scene.cpp.o
            ${BOARD_CODE_IN_RAM_FILES})
    endif()
    if(BOARD_RODATA_IN_RAM_FILES)
        board_rodata_in_ram(${target} ${BOARD_RODATA_IN_RAM_FILES})
    endif()
endfunction()

# Run the code of some object files from RAM: the patterns are those of a
# linker script's EXCLUDE_FILE, e.g. *libshapogfx.a:gfx3d.cpp.o. The flash
# .text rule leaves them out, so the catch-all *(.text*) of .data (copied to
# RAM at startup) takes them. Their read-only data stays in flash. The rule
# is in the SDK's default_text_excludes.incl (Pico SDK 2.3 or later), which
# is overridden for the target.
function(board_code_in_ram target)
    string(JOIN " " PATTERNS ${ARGN})
    set(RULE_START "*(EXCLUDE_FILE(*libgcc.a:")
    set(DIR ${CMAKE_CURRENT_BINARY_DIR}/${target}_code_in_ram)
    set(SRC ${PICO_SDK_PATH}/src/rp2_common/pico_standard_link/script_include/default_text_excludes.incl)
    if(NOT EXISTS ${SRC})
        message(FATAL_ERROR "board_code_in_ram needs Pico SDK 2.3 or later (or -DBOARD_CODE_IN_RAM=OFF)")
    endif()
    file(READ ${SRC} TEXT)
    string(FIND "${TEXT}" "${RULE_START}" FOUND)
    if(FOUND EQUAL -1)
        message(FATAL_ERROR "board_code_in_ram: ${SRC} has no ${RULE_START} rule")
    endif()
    string(REPLACE "${RULE_START}" "*(EXCLUDE_FILE(${PATTERNS} *libgcc.a:" TEXT "${TEXT}")
    file(WRITE ${DIR}/default_text_excludes.incl "${TEXT}")
    pico_add_linker_script_override_path(${target} ${DIR} FILES default_text_excludes.incl)
endfunction()

# The same for the read-only data of some object files: it is left out of
# the flash .rodata rule (the SDK's default_rodata_excludes.incl), so the
# catch-all *(.rodata*) of .data takes it. For tables and textures that are
# read for every pixel: through the 16 KB XIP cache they push each other
# out.
function(board_rodata_in_ram target)
    string(JOIN " " PATTERNS ${ARGN})
    set(RULE_START "*(EXCLUDE_FILE(*libgcc.a:")
    set(DIR ${CMAKE_CURRENT_BINARY_DIR}/${target}_rodata_in_ram)
    set(SRC ${PICO_SDK_PATH}/src/rp2_common/pico_standard_link/script_include/default_rodata_excludes.incl)
    if(NOT EXISTS ${SRC})
        message(FATAL_ERROR "board_rodata_in_ram needs Pico SDK 2.3 or later")
    endif()
    file(READ ${SRC} TEXT)
    string(FIND "${TEXT}" "${RULE_START}" FOUND)
    if(FOUND EQUAL -1)
        message(FATAL_ERROR "board_rodata_in_ram: ${SRC} has no ${RULE_START} rule")
    endif()
    string(REPLACE "${RULE_START}" "*(EXCLUDE_FILE(${PATTERNS} *libgcc.a:" TEXT "${TEXT}")
    file(WRITE ${DIR}/default_rodata_excludes.incl "${TEXT}")
    pico_add_linker_script_override_path(${target} ${DIR} FILES default_rodata_excludes.incl)
endfunction()
