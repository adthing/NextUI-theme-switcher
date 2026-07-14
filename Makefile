# Theme Switcher — root Makefile

PLATFORMS = tg5040 my355 tg5050

.PHONY: all native run-native $(PLATFORMS) package clean test help \
        $(addprefix package-,$(PLATFORMS)) $(addprefix clean-,$(PLATFORMS))

all: $(PLATFORMS)

# Native desktop build for fast UI iteration (menu -> save -> keyboard ->
# confirm -> restore -> list -> delete -> about), driven with mouse/keyboard.
# Requires libsdl2-dev, libsdl2-ttf-dev, libsdl2-image-dev on the host.
native:
	@mkdir -p build/native
	cc -std=gnu11 -O0 -g -Wall -Wextra -DPLATFORM_LINUX \
	  -Isrc -Ithird_party/apostrophe/include -Ithird_party/pakkit/include \
	  $$(pkg-config --cflags sdl2 SDL2_ttf SDL2_image) \
	  -o build/native/theme-switcher \
	  src/main.c src/theme_settings.c src/theme_assets.c src/theme_store.c \
	  $$(pkg-config --libs sdl2 SDL2_ttf SDL2_image) -lpthread -lm -ldl

run-native: native
	./build/native/theme-switcher

# Cross-compiles for one device platform via the matching NextUI toolchain
# Docker image (see scripts/build_docker.sh). Requires Docker.
$(PLATFORMS):
	@bash scripts/build_docker.sh $@

# Builds (if needed) and packages every platform into dist/*.pak.zip.
package: $(addprefix package-,$(PLATFORMS))

package-%: %
	@bash scripts/package_pak.sh $*

clean: $(addprefix clean-,$(PLATFORMS))
	rm -rf build dist

clean-%:
	rm -f ports/$*/pak/bin/theme-switcher

# Runs the pure-logic unit/integration tests (theme_settings, theme_assets,
# theme_store) natively -- no SDL/Apostrophe dependency, no hardware needed.
test:
	@mkdir -p build/test
	cc -std=c11 -Wall -Wextra -Isrc -o build/test/test_merge tests/test_merge.c src/theme_settings.c
	cc -std=c11 -Wall -Wextra -Isrc -o build/test/test_assets tests/test_assets.c src/theme_assets.c
	cc -std=c11 -Wall -Wextra -Isrc -o build/test/test_store tests/test_store.c src/theme_store.c src/theme_settings.c src/theme_assets.c
	./build/test/test_merge
	./build/test/test_assets
	./build/test/test_store

help:
	@echo "Targets:"
	@echo "  make test                    - run native unit/integration tests (no SDL needed)"
	@echo "  make native                  - build a desktop SDL binary for local UI testing"
	@echo "  make run-native              - build and run the desktop binary"
	@echo "  make tg5040 / my355 / tg5050 - cross-compile one platform via Docker toolchain"
	@echo "  make package                 - build + package all platforms into dist/*.pak.zip"
	@echo "  make clean                   - remove build artifacts"
