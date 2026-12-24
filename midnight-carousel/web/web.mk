# The application as a web page (WebAssembly; needs Emscripten). Included by
# a project's web/Makefile, which sets:
#
#   WEB_SCREEN     = 320x240            the default screen
#   WEB_FLAGS  = ...                more compiler flags (optional): library options
#                                   (-DSHAPOGFX3D_SHADER=1), the WEB_ macros of main.cpp
#   WEB_CONFIG_DIR = ../app             where config.hpp is (optional)
#   WEB_APP_DIR    = ../app             the application's sources (optional)
#   WEB_OUT_DIR    = site               where the page goes (optional)
#   WEB_NAME       = app                the .wasm is $(WEB_NAME).wasm (optional)
#   WEB_PAGE       = no                 only the .wasm: the page is made elsewhere (optional)
#
#   make          builds $(WEB_OUT_DIR)/$(WEB_NAME).wasm and copies index.html and viewer.js
#   make serve    serves the page at http://localhost:8000/
#   make check    runs a few frames in Node.js (no browser)

EMCC ?= emcc
ifndef SHAPOGFX_PATH
$(error set SHAPOGFX_PATH to a clone of https://github.com/shapoco/shapo-gfx)
endif

WEB_DIR := $(dir $(lastword $(MAKEFILE_LIST)))
WEB_APP_DIR ?= ../app
WEB_CONFIG_DIR ?= $(WEB_APP_DIR)
WEB_OUT_DIR ?= site
WEB_NAME ?= app
WEB_SCREEN ?= 320x240
SCREEN_W := $(firstword $(subst x, ,$(WEB_SCREEN)))
SCREEN_H := $(lastword $(subst x, ,$(WEB_SCREEN)))

SRCS := $(WEB_DIR)main.cpp $(wildcard $(WEB_APP_DIR)/*.cpp) \
        $(wildcard $(SHAPOGFX_PATH)/src/gfx2d/*.cpp) $(wildcard $(SHAPOGFX_PATH)/src/gfx2d/font/*.cpp) \
        $(wildcard $(SHAPOGFX_PATH)/src/gfx3d/*.cpp)
DEPS := $(SRCS) $(wildcard $(WEB_APP_DIR)/*.hpp $(WEB_APP_DIR)/*/*.hpp $(WEB_CONFIG_DIR)/*.hpp) \
        $(wildcard $(SHAPOGFX_PATH)/include/shapoco/gfx2d/*.hpp $(SHAPOGFX_PATH)/include/shapoco/gfx3d/*.hpp) \
        $(MAKEFILE_LIST)

CXXFLAGS := -O2 -std=c++17 -Wall -Wextra -DSCREEN_W=$(SCREEN_W) -DSCREEN_H=$(SCREEN_H) $(WEB_FLAGS) \
            -I $(WEB_CONFIG_DIR) -I $(WEB_APP_DIR) -I $(SHAPOGFX_PATH)/include

EXPORTS := _app_init,_app_frame,_app_get_fb,_app_get_width,_app_get_height,_app_set_screen,_app_set_clock,_app_command_buffer,_app_command,_app_pointer_down,_app_pointer_move,_app_pointer_up,_app_pointer_hover,_app_pointer_leave,_app_buttons

.PHONY: all clean serve page check
all: $(WEB_OUT_DIR)/$(WEB_NAME).wasm page

$(WEB_OUT_DIR)/$(WEB_NAME).wasm: $(DEPS)
	mkdir -p $(WEB_OUT_DIR)
	$(EMCC) $(CXXFLAGS) $(SRCS) --no-entry -sSTANDALONE_WASM=1 -sALLOW_MEMORY_GROWTH=1 \
		-sEXPORTED_FUNCTIONS=$(EXPORTS) -o $@

# The page around it, unless the project has one of its own in $(WEB_OUT_DIR)
page:
	@if [ "$(WEB_PAGE)" != no ] && [ ! -e $(WEB_OUT_DIR)/index.html ]; then \
	  sed -e 's/@NAME@/$(WEB_NAME)/g' $(WEB_DIR)index.html > $(WEB_OUT_DIR)/index.html; \
	  cp $(WEB_DIR)viewer.js $(WEB_OUT_DIR)/; \
	fi

# Runs a few frames in Node.js and tells whether anything was drawn
check: $(WEB_OUT_DIR)/$(WEB_NAME).wasm
	node $(WEB_DIR)check.js $< $(CHECK_ARGS) && true

clean:
	rm -f $(WEB_OUT_DIR)/$(WEB_NAME).wasm

serve: all
	python3 -m http.server -d $(WEB_OUT_DIR) 8000
