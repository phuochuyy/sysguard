#pragma once
#include <cstddef>
#include <filesystem>
#include <mutex>
#include <optional>
#include <vector>

#include "sysguard/file_integrity.hpp"
#include "sysguard/file_watcher.hpp"

namespace sysguard {

// How a path currently differs from the baseline; nullopt means it matches.
struct PathStatus {
    std::filesystem::path path;
    std::optional<ChangeKind> change;

    bool operator==(const PathStatus&) const = default;
};

// Keeps a baseline snapshot of some directory trees and the current state,
// updated from file events. Thread-safe.
class IntegrityMonitor {
   public:
    IntegrityMonitor(std::vector<std::filesystem::path> roots, std::size_t threads);

    // Scans every root; the result becomes both the baseline and the current state.
    void take_baseline();

    // Rehashes what the event touched and returns the new status of each
    // affected path. A removed directory affects every file below it; removing
    // something that was not tracked affects nothing.
    std::vector<PathStatus> apply(const FileEvent& event);

    // Rescans every root into the current state (after events were lost).
    void rescan();

    // Every difference between the baseline and the current state.
    [[nodiscard]] std::vector<FileChange> changes() const;

    [[nodiscard]] std::size_t baseline_size() const;
    [[nodiscard]] const std::vector<std::filesystem::path>& roots() const { return roots_; }

   private:
    [[nodiscard]] Snapshot scan_all() const;
    [[nodiscard]] std::optional<ChangeKind> status_of(const std::filesystem::path& path) const;

    const std::vector<std::filesystem::path> roots_;
    const std::size_t threads_;

    mutable std::mutex mutex_;
    Snapshot baseline_;
    Snapshot current_;
};

}  // namespace sysguard
