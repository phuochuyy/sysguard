#include "sysguard/autostart.hpp"

#include <pwd.h>
#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <system_error>

#include "autostart_parsers.hpp"

namespace sysguard {

namespace fs = std::filesystem;

namespace {

constexpr std::string_view kWhitespace = " \t\r";

std::string_view trim(std::string_view text) {
    const auto begin = text.find_first_not_of(kWhitespace);
    if (begin == std::string_view::npos) {
        return {};
    }
    const auto end = text.find_last_not_of(kWhitespace);
    return text.substr(begin, end - begin + 1);
}

// Splits text into lines without copying. The last line may lack a newline.
std::vector<std::string_view> split_lines(std::string_view text) {
    std::vector<std::string_view> lines;
    while (!text.empty()) {
        const auto newline = text.find('\n');
        lines.push_back(text.substr(0, newline));
        if (newline == std::string_view::npos) {
            break;
        }
        text.remove_prefix(newline + 1);
    }
    return lines;
}

// Removes and returns the next whitespace-separated token from text.
std::string_view next_token(std::string_view& text) {
    const auto begin = text.find_first_not_of(kWhitespace);
    if (begin == std::string_view::npos) {
        text = {};
        return {};
    }
    text.remove_prefix(begin);
    const auto end = std::min(text.find_first_of(kWhitespace), text.size());
    const auto token = text.substr(0, end);
    text.remove_prefix(end);
    return token;
}

// "Key=Value" -> {Key, Value}, both trimmed. Returns false without '='.
bool split_key_value(std::string_view line, std::string_view& key, std::string_view& value) {
    const auto equals = line.find('=');
    if (equals == std::string_view::npos) {
        return false;
    }
    key = trim(line.substr(0, equals));
    value = trim(line.substr(equals + 1));
    return true;
}

// The group name if line is "[Name]".
std::optional<std::string_view> group_header(std::string_view line) {
    if (line.size() >= 2 && line.front() == '[' && line.back() == ']') {
        return line.substr(1, line.size() - 2);
    }
    return std::nullopt;
}

std::optional<std::string> read_file(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return std::nullopt;
    }
    std::ostringstream content;
    content << file.rdbuf();
    if (file.bad()) {
        return std::nullopt;
    }
    return std::move(content).str();
}

// Names that cron and run-parts accept: letters, digits, '_' and '-' only.
bool is_run_parts_name(const std::string& name) {
    return !name.empty() && std::ranges::all_of(name, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
               c == '_' || c == '-';
    });
}

// Regular files directly inside dir, sorted by name. Unreadable dirs give nothing.
std::vector<fs::path> files_in(const fs::path& dir) {
    std::vector<fs::path> files;
    std::error_code ec;
    fs::directory_iterator it(dir, ec);
    for (; !ec && it != fs::directory_iterator{}; it.increment(ec)) {
        std::error_code status_ec;
        if (it->is_regular_file(status_ec)) {  // Follows symlinks, as cron does.
            files.push_back(it->path());
        }
    }
    std::ranges::sort(files);
    return files;
}

}  // namespace

namespace detail {

std::optional<std::string> parse_unit_exec_start(std::string_view unit_text) {
    std::string_view group;
    std::string logical;
    for (const auto raw : split_lines(unit_text)) {
        const auto line = trim(raw);
        if (line.ends_with('\\')) {
            logical.append(line.substr(0, line.size() - 1));
            logical.push_back(' ');
            continue;
        }
        logical.append(line);
        const std::string_view full = trim(logical);

        if (full.empty() || full.front() == '#' || full.front() == ';') {
            // Comment or blank line.
        } else if (const auto header = group_header(full)) {
            group = *header == "Service" ? "Service" : "";
        } else if (std::string_view key, value;
                   group == "Service" && split_key_value(full, key, value) && key == "ExecStart") {
            const auto prefix_end = value.find_first_not_of("-@+!:");
            if (prefix_end != std::string_view::npos) {
                return std::string(trim(value.substr(prefix_end)));
            }
        }
        logical.clear();
    }
    return std::nullopt;
}

std::optional<CronJob> parse_cron_line(std::string_view line, bool has_user_field) {
    std::string_view rest = trim(line);
    if (rest.empty()) {
        return std::nullopt;
    }
    const char first = rest.front();
    const bool special = first == '@';
    const bool timed = (first >= '0' && first <= '9') || first == '*';
    if (!special && !timed) {
        return std::nullopt;  // Comment, environment assignment, or garbage.
    }

    CronJob job;
    if (special) {
        job.schedule = next_token(rest);
    } else {
        for (int field = 0; field < 5; ++field) {
            const auto token = next_token(rest);
            if (token.empty()) {
                return std::nullopt;
            }
            if (!job.schedule.empty()) {
                job.schedule.push_back(' ');
            }
            job.schedule.append(token);
        }
    }
    if (has_user_field) {
        job.user = next_token(rest);
    }
    job.command = trim(rest);
    if (job.command.empty() || (has_user_field && job.user.empty())) {
        return std::nullopt;
    }
    return job;
}

std::optional<DesktopEntry> parse_desktop_entry(std::string_view text) {
    DesktopEntry entry;
    bool in_main_group = false;
    for (const auto raw : split_lines(text)) {
        const auto line = trim(raw);
        if (line.empty() || line.front() == '#') {
            continue;
        }
        if (const auto header = group_header(line)) {
            in_main_group = *header == "Desktop Entry";
            continue;
        }
        std::string_view key;
        std::string_view value;
        if (!in_main_group || !split_key_value(line, key, value)) {
            continue;
        }
        if (key == "Name") {
            entry.name = value;
        } else if (key == "Exec") {
            entry.exec = value;
        } else if ((key == "Hidden" && value == "true") ||
                   (key == "X-GNOME-Autostart-enabled" && value == "false")) {
            return std::nullopt;
        }
    }
    if (entry.exec.empty()) {
        return std::nullopt;
    }
    return entry;
}

std::vector<AutostartEntry> systemd_entries(const std::vector<fs::path>& unit_dirs,
                                            const std::string& user) {
    std::map<std::string, AutostartEntry> by_name;  // A unit may be wanted by several targets.
    for (const auto& unit_dir : unit_dirs) {
        std::error_code ec;
        fs::directory_iterator dir_it(unit_dir, ec);
        for (; !ec && dir_it != fs::directory_iterator{}; dir_it.increment(ec)) {
            const auto dir_name = dir_it->path().filename().string();
            std::error_code status_ec;
            if (!dir_it->is_directory(status_ec) ||
                !(dir_name.ends_with(".wants") || dir_name.ends_with(".requires"))) {
                continue;
            }
            std::error_code link_ec;
            fs::directory_iterator link_it(dir_it->path(), link_ec);
            for (; !link_ec && link_it != fs::directory_iterator{}; link_it.increment(link_ec)) {
                auto name = link_it->path().filename().string();
                if (by_name.contains(name)) {
                    continue;
                }
                std::error_code resolve_ec;
                const auto unit_file = fs::canonical(link_it->path(), resolve_ec);
                if (resolve_ec) {
                    continue;  // Dangling link: nothing would start.
                }
                const auto text = read_file(unit_file);
                AutostartEntry entry{
                    .source = AutostartSource::SystemdUnit,
                    .name = name,
                    .command = text ? parse_unit_exec_start(*text).value_or("") : "",
                    .user = user,
                    .origin = unit_file,
                };
                by_name.emplace(std::move(name), std::move(entry));
            }
        }
    }
    std::vector<AutostartEntry> entries;
    entries.reserve(by_name.size());
    for (auto& [name, entry] : by_name) {
        entries.push_back(std::move(entry));
    }
    return entries;
}

std::vector<AutostartEntry> crontab_entries(const fs::path& file, bool has_user_field,
                                            const std::string& user) {
    std::vector<AutostartEntry> entries;
    const auto text = read_file(file);
    if (!text) {
        return entries;
    }
    for (const auto line : split_lines(*text)) {
        if (auto job = parse_cron_line(line, has_user_field)) {
            entries.push_back({
                .source = AutostartSource::Cron,
                .name = std::move(job->schedule),
                .command = std::move(job->command),
                .user = job->user.empty() ? user : job->user,
                .origin = file,
            });
        }
    }
    return entries;
}

std::vector<AutostartEntry> cron_script_entries(const fs::path& dir, const std::string& schedule) {
    std::vector<AutostartEntry> entries;
    for (const auto& script : files_in(dir)) {
        if (is_run_parts_name(script.filename().string())) {
            entries.push_back({
                .source = AutostartSource::Cron,
                .name = schedule,
                .command = script.string(),
                .user = "root",
                .origin = script,
            });
        }
    }
    return entries;
}

std::vector<AutostartEntry> xdg_entries(const std::vector<fs::path>& dirs) {
    std::vector<AutostartEntry> entries;
    std::set<fs::path> seen;
    for (const auto& dir : dirs) {
        for (const auto& file : files_in(dir)) {
            if (file.extension() != ".desktop" || !seen.insert(file.filename()).second) {
                continue;
            }
            const auto text = read_file(file);
            const auto desktop = text ? parse_desktop_entry(*text) : std::nullopt;
            if (!desktop) {
                continue;
            }
            entries.push_back({
                .source = AutostartSource::XdgAutostart,
                .name = desktop->name.empty() ? file.stem().string() : desktop->name,
                .command = desktop->exec,
                .user = {},
                .origin = file,
            });
        }
    }
    return entries;
}

}  // namespace detail

namespace {

// A non-empty environment variable.
std::optional<std::string_view> env(const char* name) {
    const char* value = std::getenv(name);
    if (value == nullptr || *value == '\0') {
        return std::nullopt;
    }
    return value;
}

struct CurrentUser {
    std::string name;
    fs::path home;
};

CurrentUser current_user() {
    CurrentUser user;
    if (const passwd* pw = getpwuid(getuid())) {
        user.name = pw->pw_name;
        user.home = pw->pw_dir;
    }
    if (const auto home = env("HOME")) {
        user.home = *home;
    }
    return user;
}

fs::path config_home(const CurrentUser& user) {
    if (const auto dir = env("XDG_CONFIG_HOME")) {
        return *dir;
    }
    return user.home / ".config";
}

std::vector<fs::path> config_dirs() {
    std::vector<fs::path> dirs;
    std::string_view list = env("XDG_CONFIG_DIRS").value_or("/etc/xdg");
    while (!list.empty()) {
        const auto colon = list.find(':');
        if (const auto dir = list.substr(0, colon); !dir.empty()) {
            dirs.emplace_back(dir);
        }
        if (colon == std::string_view::npos) {
            break;
        }
        list.remove_prefix(colon + 1);
    }
    return dirs;
}

void append(std::vector<AutostartEntry>& to, std::vector<AutostartEntry> from) {
    to.insert(to.end(), std::make_move_iterator(from.begin()), std::make_move_iterator(from.end()));
}

}  // namespace

std::vector<AutostartEntry> list_autostart_entries() {
    const auto user = current_user();
    const auto config = config_home(user);
    std::vector<AutostartEntry> entries;

    // systemd: system units, user units enabled for everyone, then this user's units.
    append(entries, detail::systemd_entries({"/etc/systemd/system"}, "root"));
    append(entries, detail::systemd_entries({"/etc/systemd/user"}, ""));
    append(entries, detail::systemd_entries({config / "systemd" / "user"}, user.name));

    // cron
    append(entries, detail::crontab_entries("/etc/crontab", true, ""));
    for (const auto& file : files_in("/etc/cron.d")) {
        if (is_run_parts_name(file.filename().string())) {
            append(entries, detail::crontab_entries(file, true, ""));
        }
    }
    for (const auto& file : files_in("/var/spool/cron/crontabs")) {  // Usually root-only.
        append(entries, detail::crontab_entries(file, false, file.filename().string()));
    }
    for (const char* period : {"hourly", "daily", "weekly", "monthly"}) {
        append(entries,
               detail::cron_script_entries(fs::path("/etc") / ("cron." + std::string(period)),
                                           std::string("@") + period));
    }

    // XDG autostart: the user's directory takes precedence over system ones.
    std::vector<fs::path> xdg_dirs{config / "autostart"};
    for (const auto& dir : config_dirs()) {
        xdg_dirs.push_back(dir / "autostart");
    }
    append(entries, detail::xdg_entries(xdg_dirs));

    return entries;
}

}  // namespace sysguard
