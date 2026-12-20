# SysGuard

A cross-platform system monitor: a daemon that watches processes, file integrity and autostart entries, with a Qt desktop client.

## Features

- Process list (Linux `/proc`)
- File integrity monitoring: a SHA-256 baseline hashed on a thread pool, then live changes with `inotify`
- Autostart entries from systemd, cron and XDG
- A daemon (`sysguardd`) with a JSON protocol over a Unix socket, runnable as a systemd user service
- A Qt GUI with live updates, sorting and filtering

Windows and macOS support is planned.

## Tech stack

C++20, CMake presets with Ninja, OpenSSL, nlohmann/json, Qt 6, GoogleTest.

## Getting started

Prerequisites on Debian/Ubuntu:

```bash
sudo apt install build-essential cmake ninja-build libssl-dev nlohmann-json3-dev libgtest-dev libgmock-dev
```

Build and run the daemon:

```bash
cmake --preset debug
cmake --build --preset debug
./build/debug/sysguardd --watch ~/.ssh --watch ~/.config/autostart
```

To build the GUI, install `qt6-base-dev` and add `-DSYSGUARD_BUILD_GUI=ON` when configuring.

## Running tests

```bash
ctest --preset debug
```

The `asan` and `tsan` presets run the tests under sanitizers.

## Project structure

```
core/       OS-independent logic: snapshots, diffing, shared types
platform/   Linux, Windows and macOS implementations
daemon/     background service (sysguardd)
gui/        Qt desktop client
tests/      GoogleTest suite
packaging/  systemd unit
```

## Documentation

- [docs/building.md](docs/building.md): requirements, presets and build options
- [docs/usage.md](docs/usage.md): daemon options, systemd service, GUI and the socket protocol
