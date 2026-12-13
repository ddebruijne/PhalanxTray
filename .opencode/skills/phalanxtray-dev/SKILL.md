---
name: PhalanxTray
description: Build, run, and work on the PhalanxTray desktop tray app (C++/CMake) that drives Phalanx VFD/Nixie clock hardware over serial and receives UDP content-mode data. Use for compiling or running this repo, updating its git-submodule dependencies (fmt, loguru, asio, serial, tray), changing the tray menu, content modes, saved settings, or per-OS platform code.
---

# PhalanxTray

Cross-platform tray app (Windows, macOS, Linux) for Phalanx VFD/Nixie clocks.
See `AGENTS.md` for the full architecture. This skill covers the common tasks.

## Build and run

Dependencies are git submodules; initialize them once:

```sh
git submodule update --init --recursive
```

Then:

```sh
tools/build.sh                 # -> build/bin/PhalanxTray
tools/run.sh                   # build if needed, then run
CLEAN=1 BUILD_TYPE=Release tools/build.sh
```

Always build out-of-source into `build/`. Configuring CMake in the repo root or
inside a submodule overwrites tracked files (it clobbers `lib/serial/Makefile`).

The app is a long-running tray process. In a headless or short-lived check, run
it under `timeout` and confirm it reaches the tray loop without crashing; there
is no exit path other than the tray "Exit" item or a signal.

## Updating libraries

The dependencies are submodules pinned to stable tags:

```sh
git -C lib/fmt fetch --tags && git -C lib/fmt checkout <tag>
git -C lib/loguru fetch --tags && git -C lib/loguru checkout <tag>
git -C lib/asio fetch --tags && git -C lib/asio checkout <tag>
```

`lib/serial` and `lib/tray` are danskidb forks; check their own remotes, not
upstream. After any bump, rebuild and fix compile breaks. Known break: fmt 9+
moved `fmt::format` to `fmt/format.h`.

## Source map

- `source/main.cpp`: tray menu, serial connect/disconnect, UDP loop, update
  thread.
- `source/ContentMode/`: `ContentModeBase` plus `ContentModeTime` and
  `ContentModeFFXIV`.
- `include/defines.h`: enums, the UDP command/content-mode maps, helpers.
- `source/Platform/`: per-OS save/log paths.

## Conventions

- Tray menu changes: edit the relevant `build*Menu()` function and call
  `trayMaker.Update()`.
- Logging uses loguru's `LOG_F`. Pass a literal format string
  (`LOG_F(ERROR, "%s", e.what())`); a raw variable trips `-Wformat-security`.
- Serial commands sent to the firmware: `[MODE]serial` on connect, `[MODE]normal`
  on disconnect.
