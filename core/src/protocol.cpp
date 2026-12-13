#include "sysguard/protocol.hpp"

#include <stdexcept>

namespace sysguard {

using nlohmann::json;

std::string_view to_string(ChangeKind kind) {
    switch (kind) {
        case ChangeKind::Added:
            return "added";
        case ChangeKind::Removed:
            return "removed";
        case ChangeKind::Modified:
            return "modified";
    }
    return "unknown";
}

std::optional<ChangeKind> change_kind_from_string(std::string_view text) {
    for (const auto kind : {ChangeKind::Added, ChangeKind::Removed, ChangeKind::Modified}) {
        if (to_string(kind) == text) {
            return kind;
        }
    }
    return std::nullopt;
}

std::optional<AutostartSource> autostart_source_from_string(std::string_view text) {
    for (const auto source :
         {AutostartSource::SystemdUnit, AutostartSource::Cron, AutostartSource::XdgAutostart}) {
        if (to_string(source) == text) {
            return source;
        }
    }
    return std::nullopt;
}

std::string encode_line(const json& message) {
    auto line = message.dump(-1, ' ', false, json::error_handler_t::replace);
    line.push_back('\n');
    return line;
}

namespace {

ChangeKind parse_change_kind(const json& j) {
    const auto kind = change_kind_from_string(j.get<std::string>());
    if (!kind) {
        throw std::invalid_argument("unknown change kind: " + j.get<std::string>());
    }
    return *kind;
}

}  // namespace

void to_json(json& j, const ProcessInfo& value) {
    j = json{{"pid", value.pid}, {"parent_pid", value.parent_pid}, {"name", value.name}};
}

void from_json(const json& j, ProcessInfo& value) {
    j.at("pid").get_to(value.pid);
    j.at("parent_pid").get_to(value.parent_pid);
    j.at("name").get_to(value.name);
}

void to_json(json& j, const FileChange& value) {
    j = json{{"path", value.path.string()}, {"kind", to_string(value.kind)}};
}

void from_json(const json& j, FileChange& value) {
    value.path = j.at("path").get<std::string>();
    value.kind = parse_change_kind(j.at("kind"));
}

void to_json(json& j, const PathStatus& value) {
    j = json{{"path", value.path.string()}, {"change", nullptr}};
    if (value.change) {
        j["change"] = to_string(*value.change);
    }
}

void from_json(const json& j, PathStatus& value) {
    value.path = j.at("path").get<std::string>();
    const auto& change = j.at("change");
    value.change = change.is_null() ? std::nullopt : std::optional(parse_change_kind(change));
}

void to_json(json& j, const AutostartEntry& value) {
    j = json{{"source", to_string(value.source)},
             {"name", value.name},
             {"command", value.command},
             {"user", value.user},
             {"origin", value.origin.string()}};
}

void from_json(const json& j, AutostartEntry& value) {
    const auto source = autostart_source_from_string(j.at("source").get<std::string>());
    if (!source) {
        throw std::invalid_argument("unknown autostart source");
    }
    value.source = *source;
    j.at("name").get_to(value.name);
    j.at("command").get_to(value.command);
    j.at("user").get_to(value.user);
    value.origin = j.at("origin").get<std::string>();
}

}  // namespace sysguard
