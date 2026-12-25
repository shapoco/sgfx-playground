# Tamagotchi Paradise (Sonix SNC73410、Cortex-M3) 向けのベアメタルのツールチェーン。
# SDK は使わない。arm-none-eabi-gcc 13 で確認
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR cortex-m3)
set(CMAKE_C_COMPILER arm-none-eabi-gcc)
set(CMAKE_CXX_COMPILER arm-none-eabi-g++)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)

# 関数ごとのセクションにして、リンカスクリプト (link.ld、pram_hot.ld) が関数単位で PRAM に置けるようにする
set(TB_ARCH_FLAGS "-mcpu=cortex-m3 -mthumb -ffunction-sections -fdata-sections -fno-common")
set(CMAKE_C_FLAGS_INIT "${TB_ARCH_FLAGS}")
set(CMAKE_CXX_FLAGS_INIT
    "${TB_ARCH_FLAGS} -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-use-cxa-atexit")
# -O3 は -O2 より命令数が約 4% 少ない。hw/ と plat_c.c は -Os (CMakeLists.txt)
set(CMAKE_C_FLAGS_RELEASE "-O3 -DNDEBUG" CACHE STRING "")
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG" CACHE STRING "")
