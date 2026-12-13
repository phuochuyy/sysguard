#include <charconv>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

#include "proc_stat.hpp"
#include "sysguard/process.hpp"

namespace sysguard {
namespace detail {

namespace {

std::optional<std::uint32_t> parse_uint(std::string_view text) {
    std::uint32_t value{};
    const auto* const end = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(text.data(), end, value);
    if (ec != std::errc{} || ptr != end) {
        return std::nullopt;
    }
    return value;
}

}  // namespace

std::optional<ProcessInfo> parse_proc_stat(std::string_view line) {
    const auto open = line.find('(');
    const auto close = line.rfind(')');
    if (open == std::string_view::npos || close == std::string_view::npos || close < open ||
        open == 0 || line[open - 1] != ' ') {
        return std::nullopt;
    }

    const auto pid = parse_uint(line.substr(0, open - 1));
    if (!pid) {
        return std::nullopt;
    }

    // After the name: " <state> <ppid> ..."
    const auto rest = line.substr(close + 1);
    if (rest.size() < 4 || rest[0] != ' ' || rest[1] == ' ' || rest[2] != ' ') {
        return std::nullopt;
    }
    auto ppid_text = rest.substr(3);
    ppid_text = ppid_text.substr(0, ppid_text.find(' '));
    const auto ppid = parse_uint(ppid_text);
    if (!ppid) {
        return std::nullopt;
    }

    return ProcessInfo{.pid = *pid,
                       .parent_pid = *ppid,
                       .name = std::string(line.substr(open + 1, close - open - 1))};
}

}  // namespace detail

namespace {

bool is_pid_name(const std::string& name) {
    return !name.empty() && name.find_first_not_of("0123456789") == std::string::npos;
}

}  // namespace

std::vector<ProcessInfo> list_processes() {
    std::vector<ProcessInfo> processes;
    std::error_code ec;
    std::filesystem::directory_iterator it("/proc", ec);
    for (; !ec && it != std::filesystem::directory_iterator{}; it.increment(ec)) {
        const auto name = it->path().filename().string();
        if (!is_pid_name(name)) {
            continue;
        }
        // The process may exit between listing and reading; skip it if so.
        std::ifstream file(it->path() / "stat");
        std::string line;
        if (!file || !std::getline(file, line)) {
            continue;
        }
        if (auto info = detail::parse_proc_stat(line)) {
            processes.push_back(std::move(*info));
        }
    }
    return processes;
}

}  // namespace sysguard
