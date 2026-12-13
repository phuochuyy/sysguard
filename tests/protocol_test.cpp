#include "sysguard/protocol.hpp"

#include <gtest/gtest.h>

#include <stdexcept>
#include <string>

using nlohmann::json;
using sysguard::AutostartEntry;
using sysguard::AutostartSource;
using sysguard::ChangeKind;
using sysguard::FileChange;
using sysguard::PathStatus;
using sysguard::ProcessInfo;

namespace {

template <class T>
T round_trip(const T& value) {
    return json::parse(json(value).dump()).get<T>();
}

}  // namespace

TEST(Protocol, ProcessInfoRoundTrips) {
    const ProcessInfo info{.pid = 42, .parent_pid = 1, .name = "bash"};
    EXPECT_EQ(json(info), json::parse(R"({"pid":42,"parent_pid":1,"name":"bash"})"));
    const auto back = round_trip(info);
    EXPECT_EQ(back.pid, 42u);
    EXPECT_EQ(back.parent_pid, 1u);
    EXPECT_EQ(back.name, "bash");
}

TEST(Protocol, FileChangeRoundTrips) {
    const FileChange change{.path = "/etc/passwd", .kind = ChangeKind::Modified};
    EXPECT_EQ(json(change), json::parse(R"({"path":"/etc/passwd","kind":"modified"})"));
    EXPECT_EQ(round_trip(change), change);
}

TEST(Protocol, PathStatusUsesNullForUnchanged) {
    const PathStatus clean{.path = "/a", .change = std::nullopt};
    const PathStatus added{.path = "/b", .change = ChangeKind::Added};
    EXPECT_TRUE(json(clean).at("change").is_null());
    EXPECT_EQ(json(added).at("change"), "added");
    EXPECT_EQ(round_trip(clean), clean);
    EXPECT_EQ(round_trip(added), added);
}

TEST(Protocol, AutostartEntryRoundTrips) {
    const AutostartEntry entry{.source = AutostartSource::Cron,
                               .name = "@reboot",
                               .command = "/opt/run",
                               .user = "root",
                               .origin = "/etc/crontab"};
    EXPECT_EQ(json(entry).at("source"), "cron");
    EXPECT_EQ(round_trip(entry), entry);
}

TEST(Protocol, RejectsUnknownEnums) {
    EXPECT_THROW((void)json::parse(R"({"path":"/a","kind":"exploded"})").get<FileChange>(),
                 std::invalid_argument);
    EXPECT_THROW((void)json::parse(R"({"source":"rc.local","name":"","command":"","user":"",
                                       "origin":""})")
                     .get<AutostartEntry>(),
                 std::invalid_argument);
}

TEST(Protocol, RejectsMissingFields) {
    EXPECT_THROW((void)json::parse(R"({"pid":1})").get<ProcessInfo>(), json::exception);
}

TEST(Protocol, EncodeLineEndsWithNewlineAndSurvivesInvalidUtf8) {
    EXPECT_EQ(sysguard::encode_line({{"a", 1}}), "{\"a\":1}\n");
    const std::string bad_name = "file-\xff\xfe";
    const auto line = sysguard::encode_line({{"path", bad_name}});
    EXPECT_EQ(line.back(), '\n');
    const auto parsed = json::parse(line);
    EXPECT_TRUE(parsed.at("path").get<std::string>().starts_with("file-"));
}
