#!/usr/bin/env bash
# Install PhalanxTray on Linux as a Flatpak. Safe to re-run: it always rebuilds
# and reinstalls from this checkout, so the result is the same every time.
#
#   packaging/linux/install.sh                 # install + enable start on login
#   packaging/linux/install.sh --no-autostart  # install without the login entry
#   packaging/linux/install.sh --no-udev       # skip the serial-access udev rule
#   packaging/linux/install.sh --uninstall     # remove app, login entry and rule
#
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
APP_ID="io.github.ddebruijne.PhalanxTray"
AUTOSTART=1
UDEV=1
UNINSTALL=0

# Lets the logged-in user open the clock's USB serial adapter without root. The
# uaccess tag makes systemd-logind grant the seat user an ACL, which also
# survives into the Flatpak sandbox (a plain group is not enough there: the
# device's group does not map into the sandbox's user namespace).
SERIAL_RULE=/etc/udev/rules.d/70-phalanxtray-serial.rules
read -r -d '' SERIAL_RULE_CONTENT <<'EOF' || true
# Installed by PhalanxTray (packaging/linux/install.sh) so the logged-in user
# can open USB serial adapters without root. Removed by --uninstall.
SUBSYSTEM=="tty", KERNEL=="ttyUSB[0-9]*", TAG+="uaccess"
SUBSYSTEM=="tty", KERNEL=="ttyACM[0-9]*", TAG+="uaccess"
EOF

usage() {
	cat <<EOF
Usage: $(basename "$0") [options]

Installs PhalanxTray as a Flatpak from this checkout.

  --no-autostart   Do not create the start-on-login entry
  --no-udev        Do not install the serial-access udev rule
  --uninstall      Uninstall the Flatpak, the login entry and the udev rule
  -h, --help       Show this help
EOF
}

for arg in "$@"; do
	case "$arg" in
		--no-autostart) AUTOSTART=0 ;;
		--no-udev) UDEV=0 ;;
		--uninstall) UNINSTALL=1 ;;
		-h|--help) usage; exit 0 ;;
		*) echo "unknown option: $arg" >&2; usage >&2; exit 2 ;;
	esac
done

die() { echo "error: $*" >&2; exit 1; }

autostart_file() {
	echo "${XDG_CONFIG_HOME:-$HOME/.config}/autostart/$APP_ID.desktop"
}

# Run a command as root, via sudo when not already root.
as_root() {
	if [ "$(id -u)" = 0 ]; then
		"$@"
	elif command -v sudo >/dev/null 2>&1; then
		sudo "$@"
	else
		return 1
	fi
}

serial_device() {
	ls /dev/ttyUSB* /dev/ttyACM* 2>/dev/null | head -n1 || true
}

install_serial_rule() {
	if [ -f "$SERIAL_RULE" ] && diff -q <(printf '%s\n' "$SERIAL_RULE_CONTENT") "$SERIAL_RULE" >/dev/null 2>&1; then
		echo "Serial-access rule already installed ($SERIAL_RULE)."
		return
	fi

	echo "Installing a udev rule so the clock's USB serial port needs no root..."
	if ! printf '%s\n' "$SERIAL_RULE_CONTENT" | as_root tee "$SERIAL_RULE" >/dev/null; then
		echo "warning: could not write $SERIAL_RULE (root required)." >&2
		echo "         Add your user to the group that owns the serial device instead, e.g." >&2
		echo "         sudo usermod -aG $(stat -c %G "$(serial_device)" 2>/dev/null || echo uucp) \"\$USER\", then log back in." >&2
		return
	fi

	as_root udevadm control --reload-rules || true
	as_root udevadm trigger --subsystem-match=tty --sysname-match='ttyUSB*' --sysname-match='ttyACM*' || true

	dev="$(serial_device)"
	if [ -n "$dev" ] && [ -r "$dev" ] && [ -w "$dev" ]; then
		echo "Serial access ready ($dev)."
	elif [ -n "$dev" ]; then
		echo "warning: $dev is still not accessible; try replugging the device." >&2
	else
		echo "Serial-access rule installed; it applies once the clock is plugged in."
	fi
}

remove_serial_rule() {
	[ -f "$SERIAL_RULE" ] || return 0
	if as_root rm -f "$SERIAL_RULE"; then
		as_root udevadm control --reload-rules || true
		echo "Removed $SERIAL_RULE."
	else
		echo "warning: could not remove $SERIAL_RULE (root required)." >&2
	fi
}

command -v flatpak >/dev/null 2>&1 || die "flatpak is required. Install it first, e.g.
  Arch:   sudo pacman -S flatpak
  Debian: sudo apt install flatpak"

# A user remote is required because the build installs into the user installation.
flatpak remote-add --user --if-not-exists flathub https://flathub.org/repo/flathub.flatpakrepo

if [ "$UNINSTALL" = 1 ]; then
	flatpak uninstall --user -y "$APP_ID" || true
	rm -f "$(autostart_file)"
	if [ "$UDEV" = 1 ]; then
		remove_serial_rule
	fi
	echo "Removed $APP_ID and its login entry."
	exit 0
fi

command -v flatpak-builder >/dev/null 2>&1 || die "flatpak-builder is required. Install it first, e.g.
  Arch:   sudo pacman -S flatpak-builder
  Debian: sudo apt install flatpak-builder"

echo "Building and installing $APP_ID..."
"$ROOT/packaging/flatpak/build.sh"

if [ "$UDEV" = 1 ]; then
	install_serial_rule
fi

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
