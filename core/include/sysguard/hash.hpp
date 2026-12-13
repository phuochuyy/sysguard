#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace sysguard {

// SHA-256 of a byte string, as 64 lowercase hex characters.
std::string sha256(std::string_view data);

// SHA-256 of a file's contents, read in chunks. Returns nullopt if the file
// cannot be opened or read.
std::optional<std::string> sha256_file(const std::filesystem::path& path);

}  // namespace sysguard
