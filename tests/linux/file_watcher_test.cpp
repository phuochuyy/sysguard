#include "sysguard/file_watcher.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <vector>

#include "../temp_dir.hpp"

using sysguard::ChangeKind;
using sysguard::FileEvent;
using sysguard::FileWatcher;

namespace {

using namespace std::chrono_literals;

// Collects events from the watcher thread and lets the test wait for one.
class EventLog {
   public:
    sysguard::FileWatcherCallbacks callbacks() {
        return {.on_change =
                    [this](const FileEvent& event) {
                        {
                            const std::scoped_lock lock(mutex_);
                            events_.push_back(event);
                        }
                        cv_.notify_all();
                    },
                .on_overflow = {}};
    }

    bool wait_for(const FileEvent& expected, std::chrono::milliseconds timeout = 5s) {
        std::unique_lock lock(mutex_);
        return cv_.wait_for(lock, timeout, [&] {
            return std::find(events_.begin(), events_.end(), expected) != events_.end();
        });
    }

    std::vector<FileEvent> events() {
        const std::scoped_lock lock(mutex_);
        return events_;
    }

   private:
    std::mutex mutex_;
    std::condition_variable cv_;
    std::vector<FileEvent> events_;
};

}  // namespace

TEST(FileWatcher, IsSupportedOnLinux) { EXPECT_TRUE(FileWatcher::supported()); }

TEST(FileWatcher, ReportsCreatedFile) {
    const TempDir dir;
    EventLog log;
    FileWatcher watcher;
    watcher.start(dir.path(), log.callbacks());

    const auto file = dir.write("new.txt", "hello");

    EXPECT_TRUE(log.wait_for({file, ChangeKind::Added}));
    EXPECT_TRUE(log.wait_for({file, ChangeKind::Modified}));
}

TEST(FileWatcher, ReportsModifiedFile) {
    const TempDir dir;
    const auto file = dir.write("existing.txt", "v1");
    EventLog log;
    FileWatcher watcher;
    watcher.start(dir.path(), log.callbacks());

    (void)dir.write("existing.txt", "v2");

    EXPECT_TRUE(log.wait_for({file, ChangeKind::Modified}));
}

TEST(FileWatcher, ReportsRemovedFile) {
    const TempDir dir;
    const auto file = dir.write("doomed.txt", "x");
    EventLog log;
    FileWatcher watcher;
    watcher.start(dir.path(), log.callbacks());

    std::filesystem::remove(file);

    EXPECT_TRUE(log.wait_for({file, ChangeKind::Removed}));
}

TEST(FileWatcher, WatchesExistingSubdirectories) {
    const TempDir dir;
    std::filesystem::create_directories(dir.path() / "a" / "b");
    EventLog log;
    FileWatcher watcher;
    watcher.start(dir.path(), log.callbacks());

    const auto file = dir.write("a/b/deep.txt", "x");

    EXPECT_TRUE(log.wait_for({file, ChangeKind::Modified}));
}

TEST(FileWatcher, WatchesNewSubdirectories) {
    const TempDir dir;
    EventLog log;
    FileWatcher watcher;
    watcher.start(dir.path(), log.callbacks());

    // Written immediately, possibly before the watch on "fresh" exists.
    const auto first = dir.write("fresh/first.txt", "1");
    ASSERT_TRUE(log.wait_for({first, ChangeKind::Added}));
    // Written after the watch is known to exist.
    const auto second = dir.write("fresh/second.txt", "2");

    EXPECT_TRUE(log.wait_for({second, ChangeKind::Modified}));
}

TEST(FileWatcher, ReportsFilesMovedIntoTree) {
    const TempDir outside;
    const TempDir dir;
    const auto source = outside.write("moved.txt", "x");
    EventLog log;
    FileWatcher watcher;
    watcher.start(dir.path(), log.callbacks());

    const auto target = dir.path() / "moved.txt";
    std::error_code ec;
    std::filesystem::rename(source, target, ec);
    if (ec) {
        GTEST_SKIP() << "temp directories are on different filesystems";
    }

    EXPECT_TRUE(log.wait_for({target, ChangeKind::Added}));
}

TEST(FileWatcher, StopsPromptlyAndIsIdempotent) {
    const TempDir dir;
    EventLog log;
    FileWatcher watcher;
    watcher.start(dir.path(), log.callbacks());

    const auto begin = std::chrono::steady_clock::now();
    watcher.stop();
    watcher.stop();
    EXPECT_LT(std::chrono::steady_clock::now() - begin, 1s);

    (void)dir.write("after-stop.txt", "x");
    std::this_thread::sleep_for(100ms);
    EXPECT_TRUE(log.events().empty());
}

TEST(FileWatcher, CanRestartAfterStop) {
    const TempDir dir;
    EventLog log;
    FileWatcher watcher;
    watcher.start(dir.path(), log.callbacks());
    watcher.stop();
    watcher.start(dir.path(), log.callbacks());

    const auto file = dir.write("again.txt", "x");

    EXPECT_TRUE(log.wait_for({file, ChangeKind::Added}));
}

TEST(FileWatcher, RejectsDoubleStart) {
    const TempDir dir;
    FileWatcher watcher;
    watcher.start(dir.path(), {});
    EXPECT_THROW(watcher.start(dir.path(), {}), std::logic_error);
}

TEST(FileWatcher, RejectsMissingRoot) {
    const TempDir dir;
    FileWatcher watcher;
    EXPECT_THROW(watcher.start(dir.path() / "missing", {}), std::system_error);
}

TEST(FileWatcher, FollowsRenamedDirectory) {
    const TempDir dir;
    const auto old_file = dir.write("old/file.txt", "x");
    EventLog log;
    FileWatcher watcher;
    watcher.start(dir.path(), log.callbacks());

    std::filesystem::rename(dir.path() / "old", dir.path() / "new");
    const auto new_file = dir.path() / "new" / "file.txt";

    EXPECT_TRUE(log.wait_for({dir.path() / "old", ChangeKind::Removed}));
    EXPECT_TRUE(log.wait_for({new_file, ChangeKind::Added}));

    (void)dir.write("new/file.txt", "y");
    EXPECT_TRUE(log.wait_for({new_file, ChangeKind::Modified}));
    EXPECT_FALSE(log.wait_for({old_file, ChangeKind::Modified}, std::chrono::milliseconds(100)));
}
