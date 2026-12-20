# Usage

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

## GUI

```bash
sysguard_gui            # connects to the daemon's default socket
sysguard_gui --socket PATH
```

The window has three tabs: **Processes** (refreshed every 5 seconds), **File integrity**
(updated live as files change), and **Autostart**. Tables can be sorted by any column, and
the process and autostart lists can be filtered. While the daemon is not running, the
status bar says so and the GUI keeps trying to reconnect.

## Protocol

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
