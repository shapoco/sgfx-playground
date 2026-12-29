# Board glue for the Cheap Yellow Display (ESP32-2432S028R): the panel on
# SPI (a ring of strips sent by DMA), the XPT2046 touch controller with its
# calibration kept in NVS, and the frame loop. linker.lf puts ShapoGFX's 3D
# renderer in IRAM.
idf_component_register(
    SRCS "board.cpp" "console.c" "device.cpp" "panel_spi.cpp" "touch_xpt2046.cpp" "touch_calib.cpp"
    INCLUDE_DIRS "."
    REQUIRES shapo-gfx
    PRIV_REQUIRES esp_driver_spi esp_driver_gpio esp_timer nvs_flash hal soc
    LDFRAGMENTS "linker.lf"
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)

# idf.py -DBOARD_LCD_HZ=80000000 build: the SPI clock of the panel (40 MHz
# unless given)
if(DEFINED BOARD_LCD_HZ)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE BOARD_LCD_HZ=${BOARD_LCD_HZ})
endif()
