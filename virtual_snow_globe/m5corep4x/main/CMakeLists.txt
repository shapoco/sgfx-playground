# main.cpp connects the application (../../app/, every .cpp file there) to
# the board. A new source file is picked up by `idf.py reconfigure`,
# which build.sh always runs.
idf_component_register(
    SRC_DIRS "." "../../app"
    INCLUDE_DIRS ".." "../../app"
    PRIV_REQUIRES board shapo-gfx
    LDFRAGMENTS "linker.lf"
)
