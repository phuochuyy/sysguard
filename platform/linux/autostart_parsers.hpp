#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sysguard/autostart.hpp"

namespace sysguard::detail {

// First non-empty ExecStart= of the [Service] section of a systemd unit, with
// the special prefixes (-, @, +, !, :) removed. Follows '\' line continuations.
std::optional<std::string> parse_unit_exec_start(std::string_view unit_text);

struct CronJob {
    std::string schedule;  // "@reboot" or the five time fields joined by spaces.
    std::string user;      // Empty for per-user crontabs.
    std::string command;

    bool operator==(const CronJob&) const = default;
};

// One crontab line. System crontabs (/etc/crontab, /etc/cron.d) have a user
// field after the schedule; per-user crontabs do not. Comments, blank lines and
// environment assignments give nullopt.
std::optional<CronJob> parse_cron_line(std::string_view line, bool has_user_field);

struct DesktopEntry {
    std::string name;
    std::string exec;

    bool operator==(const DesktopEntry&) const = default;
};

// The [Desktop Entry] group of a .desktop file. Gives nullopt for entries that
// are hidden or disabled, or that have no Exec=.
std::optional<DesktopEntry> parse_desktop_entry(std::string_view text);

// Units enabled in each of unit_dirs (links inside *.wants/ and *.requires/).
std::vector<AutostartEntry> systemd_entries(const std::vector<std::filesystem::path>& unit_dirs,
                                            const std::string& user);

// Jobs in one crontab file.
std::vector<AutostartEntry> crontab_entries(const std::filesystem::path& file, bool has_user_field,
                                            const std::string& user);

// Scripts in a run-parts directory such as /etc/cron.daily.
std::vector<AutostartEntry> cron_script_entries(const std::filesystem::path& dir,
                                                const std::string& schedule);

// XDG autostart entries. Directories come in order of precedence: a file name
// seen in an earlier directory hides the same name in later ones.
std::vector<AutostartEntry> xdg_entries(const std::vector<std::filesystem::path>& dirs);

}  // namespace sysguard::detail
