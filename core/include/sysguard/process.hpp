#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace sysguard {

struct ProcessInfo {
    std::uint32_t pid{};
    std::uint32_t parent_pid{};
    std::string name;
};

// Implemented once per OS under platform/.
std::vector<ProcessInfo> list_processes();

}  // namespace sysguard
