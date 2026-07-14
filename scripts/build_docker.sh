#!/usr/bin/env bash
# Cross-compiles Theme Switcher for one platform using the matching NextUI
# toolchain Docker image. Usage: build_docker.sh <tg5040|my355|tg5050>
set -euo pipefail

PLATFORM="${1:?usage: build_docker.sh <tg5040|my355|tg5050>}"

case "$PLATFORM" in
  tg5040) IMAGE="ghcr.io/loveretro/tg5040-toolchain" ;;
  my355)  IMAGE="ghcr.io/loveretro/my355-toolchain" ;;
  tg5050) IMAGE="ghcr.io/loveretro/tg5050-toolchain" ;;
  *)
    echo "error: unknown platform '$PLATFORM' (expected tg5040, my355, or tg5050)" >&2
    exit 1
    ;;
esac

PROJECT_DIR="$(cd "$(dirname "$0")/.." && pwd)"

if [ ! -d "$PROJECT_DIR/ports/$PLATFORM" ]; then
  echo "error: ports/$PLATFORM does not exist" >&2
  exit 1
fi

docker run --rm -v "$PROJECT_DIR":/workspace "$IMAGE" \
  make -C /workspace/ports/"$PLATFORM"
