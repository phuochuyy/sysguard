# Building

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

To build the GUI (Unix only), install `qt6-base-dev` and add `-DSYSGUARD_BUILD_GUI=ON` when
configuring. GUI tests run on the offscreen platform and are skipped in the `tsan` preset,
because Qt itself is not built with ThreadSanitizer.
Add `-DSYSGUARD_WARNINGS_AS_ERRORS=ON` to treat compiler warnings as errors (CI does this).
