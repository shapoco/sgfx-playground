# main.cpp connects the application (../../app/, every .cpp file there) to the
# board. Add ESP-IDF components the application's services need (esp_wifi,
# esp_http_client, ...) to PRIV_REQUIRES. A new source file is picked up by
# `idf.py reconfigure`, which build.sh and run.sh always run; plain
# `idf.py build` would silently leave it out.
idf_component_register(
    SRC_DIRS "." "../../app"
    INCLUDE_DIRS ".." "../../app"
    PRIV_REQUIRES board shapo-gfx m5unified
)
# The arithmetic of the motion and of the light: clamps and comparisons become
# single instructions, and nothing looks at NaN
target_compile_options(${COMPONENT_LIB} PRIVATE -O3 -ffast-math)
# The files of app/model/ go into the program as they are (app/assets.cpp)
get_filename_component(MODEL_DIR "${CMAKE_CURRENT_LIST_DIR}/../../app/model" ABSOLUTE)
file(GLOB MODEL_FILES CONFIGURE_DEPENDS ${MODEL_DIR}/*)
target_compile_definitions(${COMPONENT_LIB} PRIVATE MODEL_DIR="${MODEL_DIR}")
set_source_files_properties(../../app/assets.cpp PROPERTIES OBJECT_DEPENDS "${MODEL_FILES}")
