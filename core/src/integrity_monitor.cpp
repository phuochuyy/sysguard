#include "sysguard/integrity_monitor.hpp"

#include <algorithm>
#include <utility>

#include "sysguard/hash.hpp"

namespace sysguard {

namespace {

// Whether path is ancestor itself or lies below it.
bool is_within(const std::filesystem::path& path, const std::filesystem::path& ancestor) {
    return std::ranges::mismatch(ancestor, path).in1 == ancestor.end();
}

}  // namespace

IntegrityMonitor::IntegrityMonitor(std::vector<std::filesystem::path> roots, std::size_t threads)
    : roots_(std::move(roots)), threads_(threads) {}

Snapshot IntegrityMonitor::scan_all() const {
    Snapshot snapshot;
    for (const auto& root : roots_) {
        snapshot.merge(scan_directory(root, threads_).snapshot);
    }
    return snapshot;
}

void IntegrityMonitor::take_baseline() {
    auto snapshot = scan_all();
    const std::scoped_lock lock(mutex_);
    baseline_ = snapshot;
    current_ = std::move(snapshot);
}

void IntegrityMonitor::rescan() {
    auto snapshot = scan_all();
    const std::scoped_lock lock(mutex_);
    current_ = std::move(snapshot);
}

std::optional<ChangeKind> IntegrityMonitor::status_of(const std::filesystem::path& path) const {
    const auto before = baseline_.find(path);
    const auto now = current_.find(path);
    const bool was = before != baseline_.end();
    const bool is = now != current_.end();
    if (was && !is) {
        return ChangeKind::Removed;
    }
    if (!was && is) {
        return ChangeKind::Added;
    }
    if (was && is && before->second != now->second) {
        return ChangeKind::Modified;
    }
    return std::nullopt;
}

std::vector<PathStatus> IntegrityMonitor::apply(const FileEvent& event) {
    if (event.kind != ChangeKind::Removed) {
        auto hash = sha256_file(event.path);  // Hash outside the lock.
        const std::scoped_lock lock(mutex_);
        if (hash) {
            current_.insert_or_assign(event.path, std::move(*hash));
        } else {
            current_.erase(event.path);  // Gone again, or unreadable.
        }
        return {{.path = event.path, .change = status_of(event.path)}};
    }

    const std::scoped_lock lock(mutex_);
    std::vector<std::filesystem::path> removed;
    // Paths below a directory sort right after it, so they form one range.
    for (auto it = current_.lower_bound(event.path);
         it != current_.end() && is_within(it->first, event.path);) {
        removed.push_back(it->first);
        it = current_.erase(it);
    }
    std::vector<PathStatus> statuses;
    statuses.reserve(removed.size());
    for (auto& path : removed) {
        auto status = status_of(path);
        statuses.push_back({.path = std::move(path), .change = status});
    }
    return statuses;
}

std::vector<FileChange> IntegrityMonitor::changes() const {
    const std::scoped_lock lock(mutex_);
    return diff(baseline_, current_);
}

std::size_t IntegrityMonitor::baseline_size() const {
    const std::scoped_lock lock(mutex_);
    return baseline_.size();
}

}  // namespace sysguard
