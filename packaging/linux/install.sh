#!/usr/bin/env bash
# Install PhalanxTray on Linux as a Flatpak. Safe to re-run: it always rebuilds
# and reinstalls from this checkout, so the result is the same every time.
#
#   packaging/linux/install.sh                 # install + enable start on login
#   packaging/linux/install.sh --no-autostart  # install without the login entry
#   packaging/linux/install.sh --uninstall     # remove the app and the login entry
#
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
APP_ID="io.github.ddebruijne.PhalanxTray"
AUTOSTART=1
UNINSTALL=0

usage() {
	cat <<EOF
Usage: $(basename "$0") [options]

Installs PhalanxTray as a Flatpak from this checkout.

  --no-autostart   Do not create the start-on-login entry
  --uninstall      Uninstall the Flatpak and remove the login entry
  -h, --help       Show this help
EOF
}

for arg in "$@"; do
	case "$arg" in
		--no-autostart) AUTOSTART=0 ;;
		--uninstall) UNINSTALL=1 ;;
		-h|--help) usage; exit 0 ;;
		*) echo "unknown option: $arg" >&2; usage >&2; exit 2 ;;
	esac
done

die() { echo "error: $*" >&2; exit 1; }

autostart_file() {
	echo "${XDG_CONFIG_HOME:-$HOME/.config}/autostart/$APP_ID.desktop"
}

command -v flatpak >/dev/null 2>&1 || die "flatpak is required. Install it first, e.g.
  Arch:   sudo pacman -S flatpak
  Debian: sudo apt install flatpak"

# A user remote is required because the build installs into the user installation.
flatpak remote-add --user --if-not-exists flathub https://flathub.org/repo/flathub.flatpakrepo

if [ "$UNINSTALL" = 1 ]; then
	flatpak uninstall --user -y "$APP_ID" || true
	rm -f "$(autostart_file)"
	echo "Removed $APP_ID and its login entry."
	exit 0
fi

command -v flatpak-builder >/dev/null 2>&1 || die "flatpak-builder is required. Install it first, e.g.
  Arch:   sudo pacman -S flatpak-builder
  Debian: sudo apt install flatpak-builder"

echo "Building and installing $APP_ID..."
"$ROOT/packaging/flatpak/build.sh"

if [ "$AUTOSTART" = 1 ]; then
	file="$(autostart_file)"
	mkdir -p "$(dirname "$file")"
	cat > "$file" <<EOF
[Desktop Entry]
Type=Application
Name=PhalanxTray
Comment=Drive Phalanx VFD and Nixie clock hardware over serial
Exec=flatpak run $APP_ID
Icon=$APP_ID
Terminal=false
X-GNOME-Autostart-enabled=true
EOF
	echo "Enabled start on login ($file)."
fi

echo "Done. Run with: flatpak run $APP_ID"
