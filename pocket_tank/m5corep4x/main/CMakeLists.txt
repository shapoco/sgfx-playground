# main.cpp connects the application (../../app/, every .cpp file there) to the
# board. Add ESP-IDF components the application's services need (esp_wifi,
# esp_http_client, ...) to PRIV_REQUIRES. A new source file is picked up by
# `idf.py reconfigure`, which build.sh and run.sh always run; plain
# `idf.py build` would silently leave it out.
idf_component_register(
    SRC_DIRS "." "../../app"
    INCLUDE_DIRS ".." "../../app"
    PRIV_REQUIRES board shapo-gfx
)
# The arithmetic of the water and of the light: clamps and comparisons become
# single instructions, and nothing looks at NaN (Sim::step() looks at the bits)
target_compile_options(${COMPONENT_LIB} PRIVATE -O3 -ffast-math)
