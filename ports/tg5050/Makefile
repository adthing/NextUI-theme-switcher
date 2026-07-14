# Theme Switcher — cross-compile Makefile for tg5050 (Smart Pro S). Run
# inside the tg5050 toolchain Docker image, e.g. via
# `../../scripts/build_docker.sh tg5050` (or `make tg5050` at the repo root).

CROSS   = aarch64-nextui-linux-gnu-
CC      = $(CROSS)gcc
SYSROOT = /opt/aarch64-nextui-linux-gnu/aarch64-nextui-linux-gnu/libc

CFLAGS  = -O2 -Wall -Wextra \
          -DPLATFORM_TG5050 -mcpu=cortex-a55 -mtune=cortex-a55 \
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
