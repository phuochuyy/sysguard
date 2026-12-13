#include "sysguard/file_integrity.hpp"

#include <future>
#include <optional>
#include <system_error>
#include <utility>

#include "sysguard/hash.hpp"
#include "sysguard/thread_pool.hpp"

namespace sysguard {

std::vector<FileChange> diff(const Snapshot& before, const Snapshot& after) {
    std::vector<FileChange> changes;
    for (const auto& [path, hash] : before) {
        const auto it = after.find(path);
        if (it == after.end()) {
            changes.push_back({path, ChangeKind::Removed});
        } else if (it->second != hash) {
            changes.push_back({path, ChangeKind::Modified});
        }
    }
    for (const auto& [path, hash] : after) {
        if (!before.contains(path)) {
            changes.push_back({path, ChangeKind::Added});
        }
    }
    return changes;
}

ScanResult scan_directory(const std::filesystem::path& root, std::size_t threads) {
    namespace fs = std::filesystem;

    std::vector<std::pair<fs::path, std::future<std::optional<std::string>>>> pending;
    {
        ThreadPool pool(threads);
        std::error_code ec;
        fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied,
                                            ec);
        for (; !ec && it != fs::recursive_directory_iterator{}; it.increment(ec)) {
            std::error_code status_ec;
            if (!it->is_regular_file(status_ec) || it->is_symlink(status_ec)) {
                continue;
            }
            auto path = it->path();
            auto future = pool.submit([path] { return sha256_file(path); });
            pending.emplace_back(std::move(path), std::move(future));
        }
    }  // The pool finishes all queued work before it is destroyed.

    ScanResult result;
    for (auto& [path, future] : pending) {
        if (auto hash = future.get()) {
            result.snapshot.emplace(std::move(path), std::move(*hash));
        } else {
            result.unreadable.push_back(std::move(path));
        }
    }
    return result;
}

}  // namespace sysguard
