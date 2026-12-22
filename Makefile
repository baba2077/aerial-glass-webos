CC_MAC     := cc
SDK_ROOT   ?= $(HOME)/.local/webos-sdk
CC_WEBOS   := $(SDK_ROOT)/bin/arm-webos-linux-gnueabi-gcc
STRIP_WEB  := $(SDK_ROOT)/bin/arm-webos-linux-gnueabi-strip

SRCS       := src/main.c src/state.c src/shaders.c src/renderer.c src/luna.c
BUILD_DIR  := build
PKG_DIR    := build/pkg
OUT_DIR    := build/out

SDL_CFLAGS := $(shell sdl2-config --cflags)
SDL_LIBS   := $(shell sdl2-config --libs)

.PHONY: all mac webos ipk clean

all: mac webos ipk

mac:
	@mkdir -p $(BUILD_DIR)
	$(CC_MAC) -std=c99 -O2 -Wall -Wextra -Wno-unused-parameter $(SDL_CFLAGS) $(SRCS) -o $(BUILD_DIR)/aerialglass-mac $(SDL_LIBS) -framework OpenGL -lm -lpthread
	@echo "Built $(BUILD_DIR)/aerialglass-mac"

webos:
	@mkdir -p $(BUILD_DIR)
	$(CC_WEBOS) --sysroot=$(SDK_ROOT)/arm-webos-linux-gnueabi/sysroot \
		-std=c99 -O3 -march=armv7-a -mfpu=neon -mfloat-abi=softfp \
		-Wall -Wextra -Wno-unused-parameter -D_GNU_SOURCE \
		-I$(SDK_ROOT)/arm-webos-linux-gnueabi/sysroot/usr/include/SDL2 \
		$(SRCS) -o $(BUILD_DIR)/aerialglass \
		-lSDL2 -lGLESv2 -ldl -lm -lpthread -lrt
	$(STRIP_WEB) $(BUILD_DIR)/aerialglass
	@ls -lh $(BUILD_DIR)/aerialglass

ipk: webos
	@rm -rf $(PKG_DIR) $(OUT_DIR)
	@mkdir -p $(PKG_DIR)/assets $(OUT_DIR)
	@cp appinfo.json icon.png largeIcon.png $(BUILD_DIR)/aerialglass $(PKG_DIR)/
	@chmod 755 $(PKG_DIR)/aerialglass
	@cp assets/* $(PKG_DIR)/assets/
	ares-package --no-minify $(PKG_DIR) -o $(OUT_DIR)
	@ls -lh $(OUT_DIR)/*.ipk

clean:
	rm -rf $(BUILD_DIR)
