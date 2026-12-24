# Midnight Carousel as a web page: `make` builds site/ (needs Emscripten),
# `make serve` shows it at http://localhost:8000/, `make check` runs it in
# Node.js. See web.mk.
WEB_SCREEN := 480x480
WEB_NAME := midnight-carousel
WEB_CONFIG_DIR := ../host
WEB_FLAGS := -DSHAPOGFX3D_SHADER=1 -DSHAPOGFX3D_SKIN=1 -DSHAPOGFX3D_DEPTH_OUTPUT=1 -DSHAPOGFX3D_DEPTH_MAP=1 \
             -DSHAPOGFX3D_GOURAUD_STEP=4
include web.mk
