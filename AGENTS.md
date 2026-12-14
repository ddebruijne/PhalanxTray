# AGENTS.md

PhalanxTray is a cross-platform (Windows, macOS, Linux) tray application that
drives Phalanx VFD/Nixie clock hardware over a serial port. It receives display
data over UDP from local "content mode" apps and forwards it to the device.

The firmware it talks to lives in a separate repo (`../phalanx`, ESP8266).
Changes here do not require firmware changes unless the serial/UDP protocol
changes.

## Build and run

Dependencies are git submodules, so initialize them first (the build script does
this automatically):

```sh
git submodule update --init --recursive
tools/build.sh                 # configure + build -> build/bin/PhalanxTray
tools/run.sh                   # build if needed, then run
```

Options, all via environment variables:

```sh
BUILD_TYPE=Release tools/build.sh
BUILD_DIR=build-asan tools/build.sh
CLEAN=1 tools/build.sh         # wipe the build dir first
```

Manual equivalent:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
```

Build out-of-source into `build/`. Never configure CMake in the repo root or in
a submodule: that overwrites tracked files (an in-source configure in
`lib/serial` clobbers its tracked `Makefile`).

The build needs CMake, a C++17 compiler (clang++ or g++), and optionally Ninja.
On Linux the runtime needs GTK3 and libappindicator3 for the tray icon.

## Layout

- `source/main.cpp`: entry point, tray menu construction, serial connect /
  disconnect, the UDP receive loop, and the update thread.
- `source/ContentMode/`: content modes. `ContentModeBase` is the interface;
  `ContentModeTime` is the built-in clock, `ContentModeFFXIV` forwards text from
  a sender plugin, `ContentModePercent` shows a sampled percentage in the
  firmware's bar mode. The system monitors (CPU/RAM/GPU) are one
  `ContentModePercent` each, differing only in the sampler. A mode can declare
  the firmware device mode it needs via `ContentModeBase::firmwareMode` (default
  `serial`), which the app sends as `[MODE]<mode>`.
- `source/NotificationWatcher.cpp`: Linux-only session-bus monitor that feeds
  desktop notifications to the clock. It watches two interfaces:
  `org.freedesktop.Notifications.Notify` (libnotify) and
  `org.gtk.Notifications.AddNotification` (GNotification). The second is also how
  a sandboxed app's notification reaches GNOME Shell: the app calls
  `org.freedesktop.portal.Notification`, the portal backend then calls
  `org.gtk.Notifications`. Watching only `org.freedesktop.Notifications` misses
  those (e.g. Plexamp). It compiles to a no-op elsewhere, or when libdbus is not
  found at build time.
- `source/Transliterate.cpp`: reduces text to the ASCII the display can render.
  Japanese kana become romaji, fullwidth forms and accented Latin are folded, and
  anything else (kanji, other scripts) is dropped. It is applied to notification
  text before it is composed into scroll frames. A reverse-DNS app id from
  GNotification is shortened to its last component.
- `source/DisplayText.cpp`: `PrepareDisplayText` (ASCII fold + whitespace
  flatten), `FitToDisplay` (truncate to the model's width, unless the model
  scrolls), and `RightAlignNumeric` (pad numeric content with leading spaces up
  to the model's width). Shared by the content modes so every text source is
  treated the same way. `ContentModeFFXIV` runs incoming `SENDDATA` through
  these, right-aligning HP and cast timers but leaving names alone.
- `source/SerialLink.cpp`: `WriteSerial` (a write that never throws; a failure
  flags the link as lost), `ProbeSerial` (a cheap `available()` liveness check),
  `ReadSerialAvailable` (a non-throwing read), and `ConsumeSerialLost` /
  `FlagSerialLost`. All serial I/O goes through here, so a device that
  disappears mid-run cannot take the app down.
- `include/`: public headers, including `defines.h` (enums, protocol maps,
  helpers) and `savedata.h` (persisted settings).
- `source/Platform/`: per-OS save/log paths (`linux.cpp`, `windows.cpp`,
  `darwin.mm`). Also the system-monitor samplers: `GetCpuUsagePercent`
  (`/proc/stat`, `GetSystemTimes`, `host_statistics`), `GetRamUsagePercent`
  (`/proc/meminfo`, `GlobalMemoryStatusEx`, `host_statistics64`), and
  `GetGpuCount`/`GetGpuUsagePercent` (Linux/amdgpu `gpu_busy_percent` sysfs; 0
  elsewhere). CPU keeps the previous sample and returns the delta, so it reports
  load since the last call.
- `lib/`: submodules: `fmt`, `loguru`, `asio` (asio.cmake wrapper), `serial`,
  `tray`. `serial` and `tray` are danskidb forks, not upstream.
- `data/`: icons used by the tray and the macOS bundle.
- `modules/`: `MacOSXBundleInfo.plist.in`, used for the macOS app bundle.

## Runtime model

- The tray menu is rebuilt whenever state changes (`buildComPortMenu`,
  `buildModelMenu`, `buildSettingsMenu`, `buildContentModeMenu`), then
  `trayMaker.Update()` redraws it.
- Serial is opened at 115200 baud. On connect the app sends `[MODE]<mode>` for
  the active content mode's `firmwareMode` (`serial` for the text modes, `bar`
  for the percentage display), on disconnect `[MODE]normal`, matching the
  firmware's serial commands. A replug powers the clock up and its `setup()`
  blocks while connecting to WiFi, so the first `[MODE]` can be dropped; the
  update thread reads the port and resends it every 750ms until the firmware
  answers `[OK]` (capped at ~45s). Switching content modes resends the new mode
  the same way.
  The main loop keeps the link alive (`serviceSerial`): a failed write or the
  periodic `ProbeSerial` marks the link lost, the stale handle is dropped, and
  the chosen port is reopened every couple of seconds, so an unplug/replug
  recovers without touching the menu. The tray status shows `Connected to
  <port>`, `Waiting for <port>`, or `Disconnected`.
- UDP listens on port 11001. Packets are `COMMAND|ContentModeId|param|param`:
  `HELLO`, `KEEPALIVE`, `SENDDATA`, `GOODBYE`. A content mode must send
  `KEEPALIVE` every 10 seconds or it is torn down. `HELLO` and `KEEPALIVE` get a
  `CAPS|ContentModeId|Tubes|Text` reply so a sender can adapt its content to the
  attached model. `SENDDATA`'s first parameter is a sub-mode: `ContentModeFFXIV`
  accepts `Time` (draw the clock itself) or `Wildcard|<text>` (display text the
  sender manages).
- `onTick()` runs on a worker thread at the current content mode's
  `updateFrequency` and writes changed display text to the serial port.
- `ContentModeTime` overlays a pending desktop notification, scrolled across the
  tubes once, then resumes the clock. `NotificationWatcher` collects the
  notifications; `SaveData::notificationSettings` controls whether and what it
  shows. The Ameise firmware scrolls long text itself (the app sends the whole
  string); the other models truncate, so the app steps a window across the text
  one character at a time. The firmware's fade transition is turned off
  (`[TRANS]none`) while a notification is on screen and restored (`[TRANS]fade`)
  afterwards, otherwise the app-driven scroll fades on every step and reads as
  paging.

## Threading

Three threads run: the main thread (tray event loop), the update thread
(`onTick`), and the notification watcher thread (Linux only).

- The tray is only ever touched on the main thread. The update thread raises
  `g_trayDirty`; the main loop rebuilds the content-mode menu and calls
  `trayMaker.Update()`. Never call GTK/tray functions from `onTick`.
- `contentModes` and `currentContentMode` are shared, so they are guarded by
  `g_stateMutex`. Do not call `buildContentModeMenu()` (which also locks) while
  holding that mutex.
- A menu switch is handed to the update thread through `g_pendingSwitch`
  (an `atomic` exchange, so a request is never lost).
- `attemptConnect`/`attemptDisconnect`/`serviceSerial` run on the main thread and
  join the worker (`stopUpdateThread`) before closing the port. The update
  thread only ever calls `WriteSerial`/`ProbeSerial`, which never throw; a
  failure is reported to the main thread through the lost flag rather than an
  exception crossing the thread boundary.
- The watcher thread fills a mutex-guarded single-slot inbox; the update thread
  drains it with `NotificationWatcher::TryConsume()`. Keep that handoff
  thread-safe and never touch the tray from the watcher.

## Gotchas

- fmt 9 and newer moved `fmt::format` from `fmt/core.h` to `fmt/format.h`.
  Include `fmt/format.h` when you need `fmt::format`.
- `LOG_F` treats its argument as a format string. Pass literal format strings
  (`LOG_F(ERROR, "%s", e.what())`), never a raw variable, or clang's
  `-Wformat-security` fires.
- The Linux save/log path is derived from `$XDG_CONFIG_HOME` or `$HOME/.config`
  and the directory is created on demand. `std::fstream` does not expand `~`.
- Submodule bumps: `serial` and `tray` track danskidb forks; check their remotes
  rather than bumping to wjwwood/serial or upstream Tray.
- `asio.cmake` fetches `chriskohlhoff/asio`; the version is set by `ASIO_TAG` in
  `lib/asio/CMakeLists.txt` (overridable in the CMake cache).
- Desktop notifications need libdbus (`dbus-1`), found with pkg-config. When it
  is missing the app still builds; `NotificationWatcher::Start()` returns false
  and the feature stays off.
- `SaveData` is versioned by `SaveDataVersion`. Bumping it needs a matching
  migration branch in `CreateAndLoadSave`, otherwise users lose their settings;
  version 1 files are migrated so the serial port and model survive, and version
  2 files are migrated so everything except `gpuIndex` survives.

## Packaging (Linux)

`packaging/flatpak/` builds a Flatpak under the app id
`io.github.ddebruijne.PhalanxTray`. `packaging/linux/install.sh` is the
per-platform installer (build, install, and enable start on login; `--uninstall`
removes both). `packaging/flatpak/build.sh` just builds and installs; see
`packaging/flatpak/README.md`.

- `data/io.github.ddebruijne.PhalanxTray.desktop` and `.metainfo.xml` are the
  desktop entry and AppStream metadata. `data/icon-256.png` is the square app
  icon (the tray uses `data/icon.png`).
- CMake installs the binary, icon, desktop file and metainfo under the install
  prefix. `Platform::GetTrayIcon()` returns an absolute icon path natively, or
  the app-id icon name under Flatpak (the host cannot read sandbox paths).
- The manifest bundles the Ayatana appindicator stack from
  `flathub/shared-modules`, vendored under `packaging/flatpak/shared-modules/`,
  because the GNOME runtime has GTK3 but no tray library. The tray library
  accepts either the `ayatana-appindicator3-0.1` or `appindicator3-0.1`
  pkg-config name.
- The build sandbox is offline, so the manifest sets `ASIO_USE_CPM=OFF` and
  `FETCHCONTENT_SOURCE_DIR_ASIO` to a bundled asio source.
- The Flatpak grants `--socket=session-bus` so the notification watcher can
  monitor the session bus; the filtered proxy refuses `BecomeMonitor`.
- `packaging/linux/install.sh` writes
  `/etc/udev/rules.d/70-phalanxtray-serial.rules`, tagging `ttyUSB*`/`ttyACM*`
  with `uaccess`. The serial device is owned by `root:uucp` (Arch) or
  `root:dialout` (Debian) with mode 660, so a plain user cannot open it; the
  `uaccess` ACL grants the seat user access, and unlike group membership it
  still applies inside the Flatpak sandbox (the device's group does not map into
  the sandbox's user namespace). `--no-udev` skips it and `--uninstall` removes
  it.
- "Start on login" (`Platform::IsAutostartEnabled`/`SetAutostart`) writes
  `$HOME/.config/autostart/<app-id>.desktop` on Linux (a Run key on Windows, a
  LaunchAgent on macOS). It uses `$HOME/.config` rather than `$XDG_CONFIG_HOME`
  so it also works under Flatpak, where the host autostart directory is exposed
  via `--filesystem=xdg-config/autostart:create` and the Exec line becomes
  `flatpak run <app-id>`.

## Pinned dependency versions

- fmt 12.2.1
- loguru v2.2.0
- asio.cmake v1.4.0
- serial (danskidb fork) 1.2.1-43-g5d4ed0d
- tray (danskidb fork) 71204d1
