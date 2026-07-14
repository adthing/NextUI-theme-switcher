# Theme Switcher — cross-compile Makefile for tg5040 (TrimUI Brick / Brick
# Hammer / Smart Pro). Run inside the tg5040 toolchain Docker image, e.g. via
# `../../scripts/build_docker.sh tg5040` (or `make tg5040` at the repo root).

CROSS   = aarch64-nextui-linux-gnu-
CC      = $(CROSS)gcc
SYSROOT = /opt/aarch64-nextui-linux-gnu/aarch64-nextui-linux-gnu/libc

CFLAGS  = -O2 -Wall -Wextra \
          -DPLATFORM_TG5040 -mcpu=cortex-a53 -mtune=cortex-a53 \
          -I../../src \
          -I../../third_party/apostrophe/include \
          -I../../third_party/pakkit/include \
          --sysroot=$(SYSROOT)

LDFLAGS = --sysroot=$(SYSROOT) \
          -lSDL2 -lSDL2_ttf -lSDL2_image -lpthread -lm

SRC = ../../src/main.c \
      ../../src/theme_settings.c \
      ../../src/theme_assets.c \
      ../../src/theme_store.c

OUT = pak/bin/theme-switcher

.PHONY: all clean

all: $(OUT)

$(OUT): $(SRC)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -o $@ $(SRC) $(LDFLAGS)

clean:
	rm -f $(OUT)
