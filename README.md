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
- nlohmann/json 3.10+
- GoogleTest (for tests)
- Qt 6 (optional, for the GUI)

On Debian/Ubuntu:

```bash
sudo apt install build-essential cmake ninja-build libssl-dev nlohmann-json3-dev libgtest-dev libgmock-dev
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

## Usage

```bash
sysguardd --watch ~/.ssh --watch ~/.config/autostart
```

| Option | Meaning |
|---|---|
| `-w, --watch DIR` | Watch `DIR` recursively for file changes (repeatable; missing directories are skipped) |
| `-s, --socket PATH` | Socket path (default: `$XDG_RUNTIME_DIR/sysguard.sock`) |
| `-j, --threads N` | Hashing threads (default: number of CPUs) |

On start the daemon hashes every file under the watched directories as a baseline,
then reports how files differ from it as they change. It stops cleanly on `SIGINT`
or `SIGTERM`.

To run it as a systemd user service:

```bash
cmake --install build/release
systemctl --user daemon-reload
systemctl --user enable --now sysguardd
```

Edit the `--watch` options with `systemctl --user edit --full sysguardd`.

### Protocol

Clients talk to the daemon over a Unix domain socket (mode `0600`), one JSON object
per line.

| Request `cmd` | Result |
|---|---|
| `processes` | `[{"pid", "parent_pid", "name"}, ...]` |
| `autostart` | `[{"source", "name", "command", "user", "origin"}, ...]` with `source` one of `systemd`, `cron`, `xdg` |
| `integrity` | `{"roots", "baseline_files", "changes": [{"path", "kind"}, ...]}` |
| `subscribe` | `true`; the connection then also receives events |

Replies echo the request's optional `id`: `{"id": 1, "ok": true, "result": ...}` or
`{"id": 1, "ok": false, "error": "..."}`.

Events sent to subscribed clients:

- `{"event": "file_status", "path": "...", "change": "added" | "removed" | "modified" | null}`
  where `null` means the file matches the baseline again.
- `{"event": "rescan"}` after the kernel dropped events; query `integrity` again.

Try it with `socat`:

```bash
echo '{"id": 1, "cmd": "integrity"}' | socat - UNIX-CONNECT:$XDG_RUNTIME_DIR/sysguard.sock
```

## Roadmap

- [x] List processes on Linux (`/proc`)
- [x] SHA-256 hashing and directory scanning with a thread pool
- [x] File watching with `inotify`
- [x] Autostart entries (systemd, cron, XDG)
- [x] IPC between the daemon and the GUI
- [ ] Qt GUI
- [ ] Windows and macOS support
