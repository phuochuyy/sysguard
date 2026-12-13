#include "sysguard/file_integrity.hpp"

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

}  // namespace sysguard
