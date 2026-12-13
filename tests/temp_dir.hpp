#pragma once
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

// Creates a unique empty directory for one test and removes it afterwards.
class TempDir {
   public:
    TempDir() {
        static std::atomic<int> counter{0};
        const auto base = std::filesystem::temp_directory_path();
        const auto stamp =
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        path_ = base / ("sysguard-test-" + stamp + "-" + std::to_string(counter++));
        std::filesystem::create_directories(path_);
    }

    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    TempDir(TempDir&&) = delete;
    TempDir& operator=(TempDir&&) = delete;

    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }

    [[nodiscard]] const std::filesystem::path& path() const { return path_; }

    // Writes content to a file relative to the directory, creating parents.
    [[nodiscard]] std::filesystem::path write(const std::filesystem::path& relative,
                                              std::string_view content) const {
        const auto full = path_ / relative;
        std::filesystem::create_directories(full.parent_path());
        std::ofstream(full, std::ios::binary | std::ios::trunc)
            .write(content.data(), static_cast<std::streamsize>(content.size()));
        return full;
    }

   private:
    std::filesystem::path path_;
};
