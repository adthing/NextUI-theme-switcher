#!/usr/bin/env bash
# Packages the already-built binary for one platform into a NextUI pak
# folder and zips it for distribution. Usage: package_pak.sh <tg5040|my355|tg5050>
set -euo pipefail

PLATFORM="${1:?usage: package_pak.sh <tg5040|my355|tg5050>}"
PROJECT_DIR="$(cd "$(dirname "$0")/.." && pwd)"

BIN="$PROJECT_DIR/ports/$PLATFORM/pak/bin/theme-switcher"
if [ ! -x "$BIN" ]; then
  echo "error: $BIN not found -- run 'make $PLATFORM' first" >&2
  exit 1
fi

PAK_FOLDER_NAME="Theme Switcher.pak"
STAGE_DIR="$PROJECT_DIR/dist/stage-$PLATFORM/$PAK_FOLDER_NAME"

rm -rf "$STAGE_DIR"
mkdir -p "$STAGE_DIR/bin"

cp "$BIN" "$STAGE_DIR/bin/theme-switcher"
chmod +x "$STAGE_DIR/bin/theme-switcher"

cp "$PROJECT_DIR/pak-common/launch.sh" "$STAGE_DIR/launch.sh"
chmod +x "$STAGE_DIR/launch.sh"

jq --arg platform "$PLATFORM" \
   --arg release_filename "ThemeSwitcher.$PLATFORM.pak.zip" \
   '.platforms = [$platform] | .release_filename = $release_filename' \
   "$PROJECT_DIR/pak.json" > "$STAGE_DIR/pak.json"

mkdir -p "$PROJECT_DIR/dist"
ZIP_PATH="$PROJECT_DIR/dist/ThemeSwitcher.$PLATFORM.pak.zip"
rm -f "$ZIP_PATH"

(cd "$PROJECT_DIR/dist/stage-$PLATFORM" && zip -r -q "$ZIP_PATH" "$PAK_FOLDER_NAME")

echo "Packaged: $ZIP_PATH"
