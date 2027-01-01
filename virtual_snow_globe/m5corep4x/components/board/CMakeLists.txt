# Board glue for the M5Stack CoreP4X: M5Unified bring-up, touch, the frame
# loop and the panel output (PPA into the MIPI-DSI framebuffer).
idf_component_register(
    SRCS "board.cpp" "panel_ppa.cpp"
    INCLUDE_DIRS "."
    REQUIRES shapo-gfx
    PRIV_REQUIRES hal m5unified m5gfx esp_timer esp_driver_ppa esp_mm esp_driver_usb_serial_jtag
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)
