#!/usr/bin/env bash
# Configure (first run) and build PhalanxTray out-of-source into build/.
#
#   tools/build.sh                 # configure + build (default build/)
#   BUILD_TYPE=Release tools/build.sh
#   BUILD_DIR=build-asan tools/build.sh
#   CLEAN=1 tools/build.sh         # wipe the build dir first
#
# Dependencies are git submodules; this initializes them if they are missing.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"
BUILD_TYPE="${BUILD_TYPE:-Debug}"

# Make sure the submodules (fmt, loguru, asio, serial, tray) are checked out.
if [ ! -f "$ROOT/lib/fmt/CMakeLists.txt" ]; then
  echo "[phalanxtray] Initializing submodules..."
  git -C "$ROOT" submodule update --init --recursive
fi

if [ "${CLEAN:-0}" = "1" ] && [ -d "$BUILD_DIR" ]; then
  echo "[phalanxtray] Removing $BUILD_DIR"
  rm -rf "$BUILD_DIR"
fi

generator_args=()
if command -v ninja >/dev/null 2>&1; then
  generator_args+=(-G Ninja)
fi

echo "[phalanxtray] Configuring ($BUILD_TYPE)"
cmake -S "$ROOT" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE="$BUILD_TYPE" "${generator_args[@]}"

echo "[phalanxtray] Building"
cmake --build "$BUILD_DIR" -j "$(nproc 2>/dev/null || echo 4)"

echo "[phalanxtray] Built $BUILD_DIR/bin/PhalanxTray"
