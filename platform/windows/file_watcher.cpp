#include "sysguard/file_watcher.hpp"

#include <system_error>

namespace sysguard {

// TODO: ReadDirectoryChangesW
struct FileWatcher::Impl {};

FileWatcher::FileWatcher() = default;

FileWatcher::~FileWatcher() { stop(); }

bool FileWatcher::supported() { return false; }

void FileWatcher::start(const std::filesystem::path& /*root*/, FileWatcherCallbacks /*callbacks*/) {
    throw std::system_error(std::make_error_code(std::errc::function_not_supported),
                            "file watching is not implemented on this platform");
}

void FileWatcher::stop() {}

}  // namespace sysguard
