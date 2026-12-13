#pragma once
#include <filesystem>
#include <functional>
#include <memory>

#include "sysguard/file_integrity.hpp"

namespace sysguard {

struct FileEvent {
    std::filesystem::path path;
    ChangeKind kind;

    bool operator==(const FileEvent&) const = default;
};

struct FileWatcherCallbacks {
    // Called for each change. A new file usually produces Added followed by Modified
    // once it has been written and closed.
    std::function<void(const FileEvent&)> on_change;
    // Called when the OS dropped events (e.g. the kernel queue overflowed). The
    // caller should rescan the tree and diff against its last snapshot.
    std::function<void()> on_overflow;
};

// Watches a directory tree for changes on a background thread. Callbacks run on
// that thread and must not throw. Implemented once per OS under platform/.
class FileWatcher {
   public:
    FileWatcher();
    ~FileWatcher();  // Calls stop().

    FileWatcher(const FileWatcher&) = delete;
    FileWatcher& operator=(const FileWatcher&) = delete;
    FileWatcher(FileWatcher&&) = delete;
    FileWatcher& operator=(FileWatcher&&) = delete;

    // Whether this platform has a working implementation.
    static bool supported();

    // Starts watching root recursively. Throws std::system_error if the watch
    // cannot be set up, or std::logic_error if already started.
    void start(const std::filesystem::path& root, FileWatcherCallbacks callbacks);

    // Stops watching and waits for the background thread. Safe to call twice.
    void stop();

   private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace sysguard
