#pragma once
// JSON encoding of the types exchanged between sysguardd and its clients.
//
// The wire format is one JSON object per line over a Unix domain socket.
//   Request:  {"id": 1, "cmd": "processes" | "integrity" | "autostart" | "subscribe"}
//   Reply:    {"id": 1, "ok": true, "result": ...}  or  {"id": 1, "ok": false, "error": "..."}
//   Event:    {"event": "file_status", "path": "...", "change": "modified" | null}
//             {"event": "rescan"}
// Events are only sent to clients that sent "subscribe".
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>

#include "sysguard/autostart.hpp"
#include "sysguard/file_integrity.hpp"
#include "sysguard/integrity_monitor.hpp"
#include "sysguard/process.hpp"

namespace sysguard {

// "added", "removed", "modified".
std::string_view to_string(ChangeKind kind);
std::optional<ChangeKind> change_kind_from_string(std::string_view text);
std::optional<AutostartSource> autostart_source_from_string(std::string_view text);

// Serializes a message for the wire: compact JSON plus '\n'. Invalid UTF-8 in
// strings (possible in file names) is replaced rather than throwing.
std::string encode_line(const nlohmann::json& message);

// from_json functions throw nlohmann::json::exception or std::invalid_argument
// on malformed input.
void to_json(nlohmann::json& j, const ProcessInfo& value);
void from_json(const nlohmann::json& j, ProcessInfo& value);
void to_json(nlohmann::json& j, const FileChange& value);
void from_json(const nlohmann::json& j, FileChange& value);
void to_json(nlohmann::json& j, const PathStatus& value);
void from_json(const nlohmann::json& j, PathStatus& value);
void to_json(nlohmann::json& j, const AutostartEntry& value);
void from_json(const nlohmann::json& j, AutostartEntry& value);

}  // namespace sysguard
