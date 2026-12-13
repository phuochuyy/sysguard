#pragma once
#include <optional>
#include <string_view>

#include "sysguard/process.hpp"

namespace sysguard::detail {

// Parses one line of /proc/<pid>/stat: "pid (comm) state ppid ...".
// comm may contain spaces and ')', so it spans up to the last ')'.
std::optional<ProcessInfo> parse_proc_stat(std::string_view line);

}  // namespace sysguard::detail
