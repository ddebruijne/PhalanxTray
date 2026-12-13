# Flatpak packaging

`io.github.ddebruijne.PhalanxTray.yml` builds and installs the app as a Flatpak.

## Prerequisites

```sh
flatpak remote-add --if-not-exists flathub https://flathub.org/repo/flathub.flatpakrepo
```

`flatpak-builder` must be installed (for example `pacman -S flatpak-builder` on
Arch, `apt install flatpak-builder` on Debian/Ubuntu).

## Build and install

```sh
packaging/flatpak/build.sh
flatpak run io.github.ddebruijne.PhalanxTray
```

For a normal install, prefer the platform installer `packaging/linux/install.sh`,
which also sets up start on login and can uninstall.

The build area defaults to `~/.cache/phalanxtray-flatpak` (override with
`FLATPAK_BUILD_DIR`). The first build downloads the `org.gnome.Sdk//50` runtime,
which is large.

## Permissions

The manifest grants:

- `--device=all` for the serial port (`/dev/ttyUSB*`, `/dev/ttyACM*`).
  `--device=all` only makes the node visible; opening it still needs the host
  permissions. `packaging/linux/install.sh` installs a `uaccess` udev rule for
  that, since the device's group does not map into the sandbox.
- `--share=network` so content modes can send UDP packets to `127.0.0.1:11001`.
- `--talk-name=org.kde.StatusNotifierWatcher` for the tray icon.
- `--socket=session-bus` so the app can watch desktop notifications. The filtered
  session bus refuses `BecomeMonitor`, so the app needs the unfiltered bus. This
  is broader than the other permissions; drop it if you do not want the app to
  see the whole session bus (notifications then only work in the native build).
- `--filesystem=xdg-config/autostart:create` so the "Start on login" toggle can
  write the autostart entry into the host's `~/.config/autostart`.

Settings and logs live under
`~/.var/app/io.github.ddebruijne.PhalanxTray/config/PhalanxTray/`.

## Runtime

The GNOME runtime ships GTK3 but no tray library, so the manifest bundles the
Ayatana appindicator stack (`libdbusmenu`, `ayatana-ido`,
`libayatana-indicator`, `libayatana-appindicator`) from `flathub/shared-modules`,
vendored under `shared-modules/`.

The build sandbox has no network, so `asio.cmake` is told not to fetch asio with
CPM; the manifest provides the asio source and points
`FETCHCONTENT_SOURCE_DIR_ASIO` at it.

## Submitting to Flathub

Flathub requires sources fetched by git rather than a local directory. Replace
the app module's `type: dir` source with:

```yaml
sources:
  - type: git
    url: https://github.com/ddebruijne/PhalanxTray.git
    commit: <full commit sha>
    submodules: true
```

and keep the `asio-source` git source as is.
