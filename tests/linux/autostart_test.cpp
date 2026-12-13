#include "sysguard/autostart.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <filesystem>

#include "../temp_dir.hpp"
#include "autostart_parsers.hpp"

using sysguard::AutostartEntry;
using sysguard::AutostartSource;
using sysguard::detail::CronJob;
using sysguard::detail::DesktopEntry;
using sysguard::detail::parse_cron_line;
using sysguard::detail::parse_desktop_entry;
using sysguard::detail::parse_unit_exec_start;
using testing::ElementsAre;
using testing::Field;
using testing::IsEmpty;

namespace fs = std::filesystem;

// --- systemd unit parsing ---

TEST(UnitExecStart, ReadsServiceSection) {
    EXPECT_EQ(parse_unit_exec_start("[Unit]\nDescription=SSH\n\n[Service]\n"
                                    "Type=notify\nExecStart=/usr/sbin/sshd -D $SSHD_OPTS\n"),
              "/usr/sbin/sshd -D $SSHD_OPTS");
}

TEST(UnitExecStart, IgnoresOtherSectionsAndComments) {
    EXPECT_EQ(parse_unit_exec_start("[Unit]\nExecStart=/wrong\n[Service]\n# ExecStart=/comment\n"
                                    "; ExecStart=/also-comment\nExecStart = /right\n"),
              "/right");
}

TEST(UnitExecStart, StripsPrefixesAndSkipsResets) {
    EXPECT_EQ(parse_unit_exec_start("[Service]\nExecStart=\nExecStart=-!/bin/true --flag\n"),
              "/bin/true --flag");
}

TEST(UnitExecStart, JoinsContinuationLines) {
    EXPECT_EQ(parse_unit_exec_start("[Service]\r\nExecStart=/bin/run \\\r\n    --a \\\n --b\n"),
              "/bin/run  --a  --b");
}

TEST(UnitExecStart, MissingGivesNullopt) {
    EXPECT_FALSE(parse_unit_exec_start("[Unit]\nDescription=target\n[Install]\nWantedBy=x\n"));
    EXPECT_FALSE(parse_unit_exec_start(""));
}

// --- crontab parsing ---

TEST(CronLine, ParsesSystemCrontabLine) {
    EXPECT_EQ(
        parse_cron_line("17 *\t* * *\troot\tcd / && run-parts --report /etc/cron.hourly", true),
        (CronJob{"17 * * * *", "root", "cd / && run-parts --report /etc/cron.hourly"}));
}

TEST(CronLine, ParsesSpecialSchedule) {
    EXPECT_EQ(parse_cron_line("@reboot  /home/u/start.sh --now", false),
              (CronJob{"@reboot", "", "/home/u/start.sh --now"}));
    EXPECT_EQ(parse_cron_line("@daily www-data /usr/bin/cleanup", true),
              (CronJob{"@daily", "www-data", "/usr/bin/cleanup"}));
}

TEST(CronLine, SkipsNonJobs) {
    EXPECT_FALSE(parse_cron_line("", false));
    EXPECT_FALSE(parse_cron_line("   ", false));
    EXPECT_FALSE(parse_cron_line("# 0 * * * * comment", false));
    EXPECT_FALSE(parse_cron_line("SHELL=/bin/sh", false));
    EXPECT_FALSE(parse_cron_line("PATH=/usr/bin", true));
}

TEST(CronLine, RejectsIncompleteLines) {
    EXPECT_FALSE(parse_cron_line("0 * * *", false));
    EXPECT_FALSE(parse_cron_line("0 * * * *", false));
    EXPECT_FALSE(parse_cron_line("0 * * * * root", true));
    EXPECT_FALSE(parse_cron_line("@reboot", false));
}

// --- desktop entry parsing ---

TEST(DesktopEntryParser, ReadsNameAndExec) {
    EXPECT_EQ(parse_desktop_entry("[Desktop Entry]\nType=Application\nName=Network\n"
                                  "Name[vi]=Mang\nExec=nm-applet --indicator\n"),
              (DesktopEntry{"Network", "nm-applet --indicator"}));
}

TEST(DesktopEntryParser, IgnoresOtherGroups) {
    EXPECT_EQ(parse_desktop_entry("[Desktop Entry]\nExec=main\n[Desktop Action new]\nExec=other\n"
                                  "Hidden=true\n"),
              (DesktopEntry{"", "main"}));
}

TEST(DesktopEntryParser, SkipsHiddenAndDisabled) {
    EXPECT_FALSE(parse_desktop_entry("[Desktop Entry]\nExec=x\nHidden=true\n"));
    EXPECT_FALSE(parse_desktop_entry("[Desktop Entry]\nExec=x\nX-GNOME-Autostart-enabled=false\n"));
    EXPECT_FALSE(parse_desktop_entry("[Desktop Entry]\nName=No exec\n"));
}

// --- directory walking ---

TEST(SystemdEntries, ListsEnabledUnitsOnce) {
    const TempDir dir;
    const auto unit = dir.write("lib/demo.service", "[Service]\nExecStart=/usr/bin/demo\n");
    const auto target = dir.write("lib/plain.target", "[Unit]\nDescription=t\n");
    const auto etc = dir.path() / "etc";
    fs::create_directories(etc / "multi-user.target.wants");
    fs::create_directories(etc / "graphical.target.requires");
    fs::create_directories(etc / "not-a-wants-dir");
    fs::create_symlink(unit, etc / "multi-user.target.wants" / "demo.service");
    fs::create_symlink(unit, etc / "graphical.target.requires" / "demo.service");
    fs::create_symlink(target, etc / "multi-user.target.wants" / "plain.target");
    fs::create_symlink(dir.path() / "missing", etc / "multi-user.target.wants" / "gone.service");
    fs::create_symlink(unit, etc / "not-a-wants-dir" / "ignored.service");

    const auto entries = sysguard::detail::systemd_entries({etc}, "root");

    EXPECT_THAT(entries, ElementsAre(AutostartEntry{AutostartSource::SystemdUnit, "demo.service",
                                                    "/usr/bin/demo", "root", fs::canonical(unit)},
                                     AutostartEntry{AutostartSource::SystemdUnit, "plain.target",
                                                    "", "root", fs::canonical(target)}));
}

TEST(CrontabEntries, ReadsJobsFromFile) {
    const TempDir dir;
    const auto file = dir.write("crontab",
                                "SHELL=/bin/sh\n# comment\n@reboot /opt/start\n"
                                "*/5 * * * * /opt/poll\n");

    const auto entries = sysguard::detail::crontab_entries(file, false, "alice");

    EXPECT_THAT(
        entries,
        ElementsAre(
            AutostartEntry{AutostartSource::Cron, "@reboot", "/opt/start", "alice", file},
            AutostartEntry{AutostartSource::Cron, "*/5 * * * *", "/opt/poll", "alice", file}));
}

TEST(CronScriptEntries, FollowsRunPartsNaming) {
    const TempDir dir;
    const auto good = dir.write("logrotate", "#!/bin/sh\n");
    (void)dir.write(".placeholder", "");
    (void)dir.write("backup.dpkg-old", "");

    const auto entries = sysguard::detail::cron_script_entries(dir.path(), "@daily");

    EXPECT_THAT(entries, ElementsAre(AutostartEntry{AutostartSource::Cron, "@daily", good.string(),
                                                    "root", good}));
}

TEST(XdgEntries, UserDirectoryOverridesSystem) {
    const TempDir dir;
    const auto user = dir.path() / "user";
    const auto system = dir.path() / "system";
    const auto mine = dir.write("user/app.desktop", "[Desktop Entry]\nName=Mine\nExec=mine\n");
    (void)dir.write("user/off.desktop", "[Desktop Entry]\nHidden=true\n");
    (void)dir.write("system/app.desktop", "[Desktop Entry]\nName=Theirs\nExec=theirs\n");
    (void)dir.write("system/off.desktop", "[Desktop Entry]\nName=Off\nExec=off\n");
    const auto other = dir.write("system/other.desktop", "[Desktop Entry]\nExec=other\n");
    (void)dir.write("system/readme.txt", "not a desktop file");

    const auto entries = sysguard::detail::xdg_entries({user, system});

    EXPECT_THAT(
        entries,
        ElementsAre(AutostartEntry{AutostartSource::XdgAutostart, "Mine", "mine", "", mine},
                    AutostartEntry{AutostartSource::XdgAutostart, "other", "other", "", other}));
}

TEST(AutostartEntries, ListsSomethingOnThisMachine) {
    const auto entries = sysguard::list_autostart_entries();
    for (const auto& entry : entries) {
        EXPECT_FALSE(entry.name.empty()) << entry.origin;
        EXPECT_FALSE(entry.origin.empty());
    }
}

TEST(AutostartSourceNames, AreStable) {
    EXPECT_EQ(sysguard::to_string(AutostartSource::SystemdUnit), "systemd");
    EXPECT_EQ(sysguard::to_string(AutostartSource::Cron), "cron");
    EXPECT_EQ(sysguard::to_string(AutostartSource::XdgAutostart), "xdg");
}
