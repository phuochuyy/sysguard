#pragma once
#include <cstddef>
#include <filesystem>
#include <map>
#include <string>
#include <thread>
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

struct ScanResult {
    Snapshot snapshot;
    // Files that were found but could not be read (permissions, removed mid-scan, ...).
    std::vector<std::filesystem::path> unreadable;
};

// Hashes every regular file under root, recursively, using a pool of worker
// threads. Symlinks are not followed and directories that cannot be opened are
// skipped. Paths in the result are root joined with the relative path.
ScanResult scan_directory(const std::filesystem::path& root,
                          std::size_t threads = std::thread::hardware_concurrency());

}  // namespace sysguard
