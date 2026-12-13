#!/usr/bin/env bash
# Build and install the Flatpak from this checkout.
#
#   packaging/flatpak/build.sh
#
# Requires flatpak and flatpak-builder, and the flathub remote. The runtime and
# SDK are downloaded on first run.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
MANIFEST="$ROOT/packaging/flatpak/io.github.ddebruijne.PhalanxTray.yml"
WORK="${FLATPAK_BUILD_DIR:-$HOME/.cache/phalanxtray-flatpak}"

command -v flatpak >/dev/null 2>&1 || { echo "flatpak not found" >&2; exit 1; }
command -v flatpak-builder >/dev/null 2>&1 || { echo "flatpak-builder not found" >&2; exit 1; }

mkdir -p "$WORK"

flatpak-builder --user --install --force-clean \
  --state-dir="$WORK/state" \
  --repo="$WORK/repo" \
  "$WORK/build" \
  "$MANIFEST"

echo "Installed. Run with: flatpak run io.github.ddebruijne.PhalanxTray"
