#include "sysguard/file_watcher.hpp"

#include <poll.h>
#include <sys/eventfd.h>
#include <sys/inotify.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdint>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <utility>

namespace sysguard {

namespace {

namespace fs = std::filesystem;

constexpr std::uint32_t kWatchMask = IN_CREATE | IN_DELETE | IN_CLOSE_WRITE | IN_MOVED_FROM |
                                     IN_MOVED_TO | IN_DELETE_SELF | IN_MOVE_SELF | IN_DONT_FOLLOW |
                                     IN_EXCL_UNLINK;

std::system_error last_error(const char* what) { return {errno, std::generic_category(), what}; }

class FileDescriptor {
   public:
    explicit FileDescriptor(int fd = -1) : fd_(fd) {}
    FileDescriptor(const FileDescriptor&) = delete;
    FileDescriptor& operator=(const FileDescriptor&) = delete;
    FileDescriptor(FileDescriptor&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
    FileDescriptor& operator=(FileDescriptor&& other) noexcept {
        if (this != &other) {
            reset(std::exchange(other.fd_, -1));
        }
        return *this;
    }
    ~FileDescriptor() { reset(); }

    [[nodiscard]] int get() const { return fd_; }
    void reset(int fd = -1) {
        if (fd_ >= 0) {
            ::close(fd_);
        }
        fd_ = fd;
    }

   private:
    int fd_;
};

bool is_plain_directory(const fs::path& path) {
    std::error_code ec;
    return fs::is_directory(fs::symlink_status(path, ec));
}

bool is_plain_file(const fs::path& path) {
    std::error_code ec;
    return fs::is_regular_file(fs::symlink_status(path, ec));
}

}  // namespace

struct FileWatcher::Impl {
    FileDescriptor inotify;
    FileDescriptor wakeup;
    FileWatcherCallbacks callbacks;
    fs::path root;
    std::unordered_map<int, fs::path> watches;  // Only touched by the watcher thread after start.
    std::jthread thread;

    void emit(fs::path path, ChangeKind kind) const {
        if (callbacks.on_change) {
            callbacks.on_change(FileEvent{.path = std::move(path), .kind = kind});
        }
    }

    // Watches dir and every directory below it. With report_files, also emits
    // Added for files already inside: they may have been created before the
    // watch existed.
    void watch_tree(const fs::path& dir, bool report_files) {
        add_watch(dir);
        std::error_code ec;
        fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec);
        for (; !ec && it != fs::recursive_directory_iterator{}; it.increment(ec)) {
            std::error_code status_ec;
            if (it->is_symlink(status_ec)) {
                continue;
            }
            if (it->is_directory(status_ec)) {
                add_watch(it->path());
            } else if (report_files && it->is_regular_file(status_ec)) {
                emit(it->path(), ChangeKind::Added);
            }
        }
    }

    void add_watch(const fs::path& dir) {
        const int wd = inotify_add_watch(inotify.get(), dir.c_str(), kWatchMask | IN_ONLYDIR);
        if (wd >= 0) {
            watches[wd] = dir;
        }
        // Directories that vanish or cannot be read are skipped, like in scan_directory.
    }

    // Forgets watches on dir and everything below it (the directory moved away).
    void unwatch_tree(const fs::path& dir) {
        for (auto it = watches.begin(); it != watches.end();) {
            const auto& watched = it->second;
            if (std::ranges::mismatch(dir, watched).in1 == dir.end()) {
                inotify_rm_watch(inotify.get(), it->first);
                it = watches.erase(it);
            } else {
                ++it;
            }
        }
    }

    void handle(const inotify_event& event) {
        if ((event.mask & IN_Q_OVERFLOW) != 0) {
            // Directories may have been created without us seeing them.
            watch_tree(root, false);
            if (callbacks.on_overflow) {
                callbacks.on_overflow();
            }
            return;
        }
        if ((event.mask & IN_IGNORED) != 0) {
            watches.erase(event.wd);
            return;
        }
        const auto found = watches.find(event.wd);
        if (found == watches.end() || event.len == 0) {
            return;  // Events about the watched directory itself carry no name.
        }
        const fs::path path = found->second / event.name;
        const bool is_dir = (event.mask & IN_ISDIR) != 0;

        if ((event.mask & (IN_CREATE | IN_MOVED_TO)) != 0) {
            if (is_dir) {
                if (is_plain_directory(path)) {
                    watch_tree(path, true);
                }
            } else if (is_plain_file(path)) {
                emit(path, ChangeKind::Added);
            }
        } else if ((event.mask & (IN_DELETE | IN_MOVED_FROM)) != 0) {
            if (is_dir) {
                unwatch_tree(path);
            }
            emit(path, ChangeKind::Removed);
        } else if ((event.mask & IN_CLOSE_WRITE) != 0) {
            emit(path, ChangeKind::Modified);
        }
    }

    void run(const std::stop_token& stop) {
        alignas(inotify_event) std::array<char, 64 * std::size_t{1024}> buffer{};
        std::array<pollfd, 2> fds{{{.fd = inotify.get(), .events = POLLIN, .revents = 0},
                                   {.fd = wakeup.get(), .events = POLLIN, .revents = 0}}};

        while (!stop.stop_requested()) {
            if (::poll(fds.data(), fds.size(), -1) < 0) {
                if (errno == EINTR) {
                    continue;
                }
                return;
            }
            if ((fds[1].revents & POLLIN) != 0) {
                return;
            }
            if ((fds[0].revents & POLLIN) == 0) {
                continue;
            }
            while (true) {
                const auto count = ::read(inotify.get(), buffer.data(), buffer.size());
                if (count <= 0) {
                    break;  // EAGAIN: drained.
                }
                // The kernel pads each name so that every event stays aligned.
                for (std::size_t offset = 0; offset < static_cast<std::size_t>(count);) {
                    const auto* event =
                        reinterpret_cast<const inotify_event*>(buffer.data() + offset);
                    handle(*event);
                    offset += sizeof(inotify_event) + event->len;
                }
            }
        }
    }
};

FileWatcher::FileWatcher() = default;

FileWatcher::~FileWatcher() { stop(); }

bool FileWatcher::supported() { return true; }

void FileWatcher::start(const fs::path& root, FileWatcherCallbacks callbacks) {
    if (impl_) {
        throw std::logic_error("FileWatcher already started");
    }
    if (!is_plain_directory(root)) {
        throw std::system_error(std::make_error_code(std::errc::not_a_directory), root.string());
    }

    auto impl = std::make_unique<Impl>();
    impl->inotify.reset(inotify_init1(IN_NONBLOCK | IN_CLOEXEC));
    if (impl->inotify.get() < 0) {
        throw last_error("inotify_init1");
    }
    impl->wakeup.reset(eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC));
    if (impl->wakeup.get() < 0) {
        throw last_error("eventfd");
    }
    impl->callbacks = std::move(callbacks);
    impl->root = root;
    impl->watch_tree(root, false);
    if (impl->watches.empty()) {
        throw last_error("inotify_add_watch");
    }

    impl->thread =
        std::jthread([raw = impl.get()](const std::stop_token& stop) { raw->run(stop); });
    impl_ = std::move(impl);
}

void FileWatcher::stop() {
    if (!impl_) {
        return;
    }
    impl_->thread.request_stop();
    const std::uint64_t one = 1;
    // A failed write only happens if the counter would overflow; the thread is awake then.
    (void)::write(impl_->wakeup.get(), &one, sizeof(one));
    impl_->thread.join();
    impl_.reset();
}

}  // namespace sysguard
