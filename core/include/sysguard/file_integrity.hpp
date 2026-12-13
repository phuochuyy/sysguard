#pragma once
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace sysguard {

// File path -> content hash.
using Snapshot = std::map<std::filesystem::path, std::string>;

enum class ChangeKind { Added, Removed, Modified };

struct FileChange {
    std::filesystem::path path;
    ChangeKind kind;

    bool operator==(const FileChange&) const = default;
};

std::vector<FileChange> diff(const Snapshot& before, const Snapshot& after);

}  // namespace sysguard
