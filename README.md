# SysGuard

Trình giám sát hệ thống đa nền tảng: process, toàn vẹn file, mục tự khởi động.

## Cấu trúc

| Thư mục | Nội dung |
|---|---|
| `core/` | Logic chung, không phụ thuộc hệ điều hành |
| `platform/` | Cài đặt riêng cho Linux, Windows, macOS |
| `daemon/` | Service chạy nền |
| `gui/` | Giao diện Qt |
| `tests/` | GoogleTest |

## Build

```bash
sudo apt install build-essential cmake libgtest-dev
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Đổi `debug` thành `asan` hoặc `tsan` để chạy sanitizer.

GUI: cài `qt6-base-dev`, rồi thêm `-DSYSGUARD_BUILD_GUI=ON` khi configure.

## Việc cần làm

- [ ] Liệt kê process trên Linux (`/proc`)
- [ ] SHA-256 và quét thư mục bằng thread pool
- [ ] Theo dõi file bằng `inotify`
- [ ] Mục tự khởi động (systemd, cron)
- [ ] IPC giữa daemon và GUI
- [ ] GUI Qt
- [ ] Windows, macOS
