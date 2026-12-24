# main.cpp connects the application (../../app/, every .cpp file there) to the
# board component. config.hpp is the one of this project (..). A new source
# file is picked up by `idf.py reconfigure`, which build.sh and run.sh always
# run; plain `idf.py build` would silently leave it out.
file(GLOB APP_SRCS "${CMAKE_CURRENT_LIST_DIR}/../../app/*.cpp")

idf_component_register(
    SRCS "main.cpp" ${APP_SRCS}
    INCLUDE_DIRS ".." "../../app"
    PRIV_REQUIRES board shapo-gfx
)
# The arithmetic of the shaders looks at no NaN, infinity or errno
target_compile_options(${COMPONENT_LIB} PRIVATE -ffast-math -O3)
