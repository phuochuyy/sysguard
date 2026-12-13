# SysGuard

A cross-platform system monitor: processes, file integrity, and autostart entries.

## Architecture

| Directory | Contents |
|---|---|
| `core/` | OS-independent logic (snapshots, diffing, shared types) |
| `platform/` | OS-specific implementations for Linux, Windows, and macOS |
| `daemon/` | Background service (`sysguardd`) |
| `gui/` | Qt desktop client |
| `tests/` | GoogleTest suite |

`core` and the sources from the matching `platform/` directory are built into the
`sysguard_core` library, which the daemon, the GUI, and the tests link against.

## Requirements

- A C++20 compiler (GCC 11+, Clang 14+, or MSVC 19.30+)
- CMake 3.21+ and Ninja
- OpenSSL (libcrypto, for SHA-256)
- GoogleTest (for tests)
- Qt 6 (optional, for the GUI)

On Debian/Ubuntu:

```bash
sudo apt install build-essential cmake ninja-build libssl-dev libgtest-dev libgmock-dev
```

## Build

```bash
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Available presets:

| Preset | Purpose |
|---|---|
| `debug` | Debug build with `compile_commands.json` |
| `release` | Optimized build |
| `asan` | AddressSanitizer + UndefinedBehaviorSanitizer (GCC/Clang only) |
| `tsan` | ThreadSanitizer (GCC/Clang only) |

To build the GUI, install `qt6-base-dev` and add `-DSYSGUARD_BUILD_GUI=ON` when configuring.
Add `-DSYSGUARD_WARNINGS_AS_ERRORS=ON` to treat compiler warnings as errors (CI does this).

## Roadmap

- [x] List processes on Linux (`/proc`)
- [x] SHA-256 hashing and directory scanning with a thread pool
- [x] File watching with `inotify`
- [ ] Autostart entries (systemd, cron, XDG)
- [ ] IPC between the daemon and the GUI
- [ ] Qt GUI
- [ ] Windows and macOS support
