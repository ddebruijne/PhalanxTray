# PhalanxTray
Cross-Platform tray application for interfacing with Phalanx-based VFD and Nixie devices.

Features:
- Works on Windows, Mac and Linux with feature parity
- Saves settings to binary data format. Model selection and basic settings
- Content modes: user can switch between apps that can display data on the serial device
- System monitor content modes (CPU, RAM, GPU) with a progress-bar display on the Ameise
- Shows desktop notifications on the clock (Linux), then returns to the time
- Start on login (toggle in the Settings menu)
- Survives an unplug: drops a dead port and reconnects when the clock comes back

See it in action here:

[![](https://res.cloudinary.com/marcomontalbano/image/upload/v1647561020/video_to_markdown/images/video--a7d67cbef50c048a257de8aa0d997dca-c05b58ac6eb4c4700831b2b3070cd403.jpg)](https://i.imgur.com/aV1rzAj.mp4 "")

## Building
Dependencies are git submodules, so initialize them first:

```
git submodule update --init --recursive
```

Then build out-of-source (see `AGENTS.md` for details):

```
tools/build.sh          # configure + build -> build/bin/PhalanxTray
tools/run.sh            # build if needed, then run
```

The build needs CMake, a C++17 compiler (clang++ or g++), and optionally Ninja.
On Linux the tray icon needs GTK3 and libappindicator3.

## Installing on Linux (Flatpak)

```
packaging/linux/install.sh              # build, install, enable start on login
packaging/linux/install.sh --no-autostart
packaging/linux/install.sh --no-udev
packaging/linux/install.sh --uninstall
```

Requires flatpak and flatpak-builder. The manifest and permissions are in
`packaging/flatpak/`; `packaging/flatpak/build.sh` builds and installs without
touching the login entry.

The installer also writes
`/etc/udev/rules.d/70-phalanxtray-serial.rules`, which tags USB serial adapters
with `uaccess` so your user can open the clock's port without root. That works
inside the Flatpak sandbox too, where plain group membership does not (the
device's group does not map into the sandbox). Use `--no-udev` to skip it, for
example if you already added your user to `uucp` (Arch) or `dialout` (Debian).

## Content Modes
- Time: Self-contained, default content mode displaying the current time
- FinalFantasyXIV: Simple forwarder, [danskidb/Dalamud-Klonk](https://github.com/danskidb/Dalamud-Klonk) is the sender plugin. The sender picks a sub-mode per packet: `Time` for the clock, or `Wildcard|<text>` for content it manages. Text arrives raw and is folded to ASCII and fitted to the attached model, the same way notification text is.
- CPU / RAM / GPU: System monitors, sampled once a second and shown through the same bar display (a progress bar on the Ameise, a right-aligned number on the 7-segment boards). CPU is total usage across all cores, RAM is memory in use, GPU is the busy percentage of the selected card. GPU needs Linux with the amdgpu driver; when more than one card is present, pick it under **Settings → GPU**, which lists each card by name.

## Serial connection

The app keeps the chosen port open across a drop. If the clock is unplugged (or
resets) while the app is running, a failed write or a periodic liveness check
marks the link as lost: the app closes the stale handle, shows `Waiting for
<port>` in the tray, and retries every couple of seconds. Plugging the clock back
in restores the display without touching the menu. The tray status always
reflects the current state (`Connected to <port>`, `Waiting for <port>`,
`Disconnected`).

A replug powers the clock up, and its firmware spends a few seconds booting
before it can take commands, so the app resends `[MODE]serial` until the clock
answers, rather than sending it once into a booting device.

## Desktop notifications

On Linux the clock shows a desktop notification once, then returns to the time.
It watches the session bus for both `org.freedesktop.Notifications.Notify`
(libnotify apps) and `org.gtk.Notifications.AddNotification` (GNotification apps,
plus sandboxed apps whose notification arrives through the portal), so it needs
libdbus at build time (detected automatically). Text longer than the display
scrolls once: the Ameise firmware scrolls it itself, and the app steps the
display for the models that truncate.

The display is ASCII only, so notification text is folded before it is shown:
Japanese kana become romaji (`あぶく` -> `abuku`), fullwidth forms and accented
Latin are reduced to their base characters, and anything the display cannot show
(kanji, other scripts, emoji) is dropped. A reverse-DNS app id from GNotification
(`com.plexamp.Plexamp`) is shortened to its last part (`Plexamp`).

Both settings live under **Settings** in the tray menu:

- **Show notifications** turns the feature on and off.
- **Notification content** picks between summary and body, summary only, or app
  name and summary.

It only applies while the Time content mode is showing; other content modes are
left alone.

## UDP Packets
Packets are formatted like `COMMAND|ContentModeId|parameter|parameter`

- The max length for a packet is 65536 characters.
- Uses port 11001
- If firewall the allows, can technically receive from across the network, but UDP does not guarantee whether the packet arrives, or the order. It's meant to run on localhost, where these things are not really a concern (but still allows for cross-platform)

### HELLO
Starts a new ContentMode:
```
HELLO|ContentModeId
```

### KEEPALIVE
Has to be called every 10 seconds by the content mode to make sure the content mode stays alive.
```
KEEPALIVE|ContentModeId
```

### SENDDATA
Sends new content to the attached serial device. The first parameter is the sub-mode, the rest is content:
```
SENDDATA|ContentModeId|SubMode|Content
```

The FinalFantasyXIV content mode understands two sub-modes:

- `Time` shows the clock, drawn by the app from its own time settings and per-model layout. No content follows.
- `Wildcard|<text>` displays `<text>`, which the sender chooses (player HP, a target name, a cast timer). The text is raw: the app folds it to the ASCII the display can render and fits it to the attached model's width, so a content mode does not need to know the tube count. Numeric content is right-aligned; names are left as they are.

```
SENDDATA|FinalFantasyXIV|Time
SENDDATA|FinalFantasyXIV|Wildcard|12345
```

### GOODBYE
Sends new text to be displayed on the attached serial device 
```
GOODBYE|ContentModeId
```

### CAPS (reply)
Sent back to the sender in reply to `HELLO` and `KEEPALIVE`, so a content mode can adapt its content to the attached display. `Text` is `1` when the display can render letters.
```
CAPS|ContentModeId|Tubes|Text
```

## Libraries used
Cmake is used to modularly include all dependencies.
- [wjwwood/serial](https://github.com/wjwwood/serial) for communicating with serial device
- [chriskohlhoff/asio](https://github.com/chriskohlhoff/asio), wrapped for cmake by [OlivierLDff](https://github.com/OlivierLDff/asio.cmake) - to receive UDP packets from external apps on localhost
- [fmtlib/fmt](https://github.com/fmtlib/fmt) - formatting strings for the serial device, and logs.
- [emilk/loguru](https://github.com/emilk/loguru) - logging
- [danskidb/Tray](https://github.com/danskidb/Tray) - tray icon for configuration and lifetime management.
- [dbus](https://gitlab.freedesktop.org/dbus/dbus) - watches the session bus for desktop notifications (Linux only).

## Idea list
- if creating content mode with Keepalive packet, don't bring it to the foreground
- Figure out a way to handle dots.
- Improve time display mode by scrolling across the width of the display if not using full width.
- Add more content modes!
- Handle invalid packets

### Mac
- Create DMG
- Intel support - universal

### Linux
- Save paths https://stackoverflow.com/questions/1510104/where-to-store-application-data-non-user-specific-on-linux
- Flatpak?

## Bookmarks
- http://www.cpp-home.com/tutorials/225_1.htm
- https://gist.github.com/minorsecond/cd23af812afffb656c8d7d413ed9792a 
- https://github.com/DFHack/clsocket
- https://stackoverflow.com/questions/29604580/boostasio-write-lock
- https://github.com/cpm-cmake/CPM.cmake