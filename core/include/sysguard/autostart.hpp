#pragma once
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace sysguard {

enum class AutostartSource {
    SystemdUnit,   // A unit enabled under a *.wants/ or *.requires/ directory.
    Cron,          // A crontab line or a script in /etc/cron.{hourly,daily,...}.
    XdgAutostart,  // A .desktop file started with the desktop session.
};

std::string_view to_string(AutostartSource source);

struct AutostartEntry {
    AutostartSource source{};
    // Unit name, cron schedule, or desktop entry name.
    std::string name;
    // Command line that is run. May be empty (e.g. a systemd target or timer).
    std::string command;
    // User the entry runs as, if the source says so.
    std::string user;
    // File the entry was read from.
    std::filesystem::path origin;

    bool operator==(const AutostartEntry&) const = default;
};

// Everything set up to start automatically on this machine that the current
// user can read. Implemented once per OS under platform/.
std::vector<AutostartEntry> list_autostart_entries();

}  // namespace sysguard
