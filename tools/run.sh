#!/usr/bin/env bash
# Run the built PhalanxTray binary (builds it first if it is missing).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"
BIN="$BUILD_DIR/bin/PhalanxTray"

if [ ! -x "$BIN" ]; then
  "$ROOT/tools/build.sh"
fi

exec "$BIN" "$@"
