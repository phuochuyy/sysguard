#include "daemon_client.hpp"

#include <gtest/gtest.h>

#include <QSignalSpy>

#include "fake_daemon.hpp"

using sysguard::gui::DaemonClient;

namespace {

constexpr int kTimeoutMs = 5000;

QString to_qstring(const std::filesystem::path& path) {
    return QString::fromStdString(path.string());
}

}  // namespace

TEST(DaemonClient, FetchesEverythingOnConnect) {
    const TempDir dir;
    const FakeDaemon daemon(dir.path() / "d.sock");
    DaemonClient client(to_qstring(dir.path() / "d.sock"), 50);
    QSignalSpy connected(&client, &DaemonClient::connected_changed);
    QSignalSpy processes(&client, &DaemonClient::processes_received);
    QSignalSpy autostart(&client, &DaemonClient::autostart_received);
    QSignalSpy integrity(&client, &DaemonClient::integrity_received);

    client.start();

    ASSERT_TRUE(integrity.wait(kTimeoutMs));
    ASSERT_GE(connected.count(), 1);
    EXPECT_TRUE(connected.front().front().toBool());
    EXPECT_TRUE(client.is_connected());
    ASSERT_EQ(processes.count(), 1);
    EXPECT_EQ(processes.front().front().toJsonArray().size(), 2);
    ASSERT_EQ(autostart.count(), 1);
    EXPECT_EQ(autostart.front().front().toJsonArray().size(), 1);
    EXPECT_EQ(integrity.front().front().toJsonObject().value("baseline_files").toInt(), 3);
}

TEST(DaemonClient, ReceivesEvents) {
    const TempDir dir;
    FakeDaemon daemon(dir.path() / "d.sock");
    DaemonClient client(to_qstring(dir.path() / "d.sock"), 50);
    QSignalSpy integrity(&client, &DaemonClient::integrity_received);
    QSignalSpy statuses(&client, &DaemonClient::file_status_changed);
    QSignalSpy rescans(&client, &DaemonClient::rescanned);
    client.start();
    // Subscribed by now: "subscribe" is sent before the integrity request.
    ASSERT_TRUE(integrity.wait(kTimeoutMs));

    daemon.broadcast({{"event", "file_status"}, {"path", "/watched/a"}, {"change", "added"}});
    daemon.broadcast({{"event", "file_status"}, {"path", "/watched/b"}, {"change", nullptr}});
    daemon.broadcast({{"event", "rescan"}});

    ASSERT_TRUE(rescans.wait(kTimeoutMs));
    ASSERT_EQ(statuses.count(), 2);
    EXPECT_EQ(statuses.at(0).at(0).toString(), "/watched/a");
    EXPECT_EQ(statuses.at(0).at(1).toString(), "added");
    EXPECT_EQ(statuses.at(1).at(1).toString(), "");
}

TEST(DaemonClient, ReportsErrors) {
    const TempDir dir;
    const FakeDaemon daemon(dir.path() / "d.sock", /*fail_autostart=*/true);
    DaemonClient client(to_qstring(dir.path() / "d.sock"), 50);
    QSignalSpy errors(&client, &DaemonClient::error_received);
    QSignalSpy autostart(&client, &DaemonClient::autostart_received);
    client.start();

    ASSERT_TRUE(errors.wait(kTimeoutMs));
    EXPECT_EQ(errors.front().at(0).toString(), "autostart");
    EXPECT_EQ(errors.front().at(1).toString(), "permission denied");
    EXPECT_EQ(autostart.count(), 0);
}

TEST(DaemonClient, ConnectsWhenDaemonStartsLater) {
    const TempDir dir;
    DaemonClient client(to_qstring(dir.path() / "d.sock"), 50);
    QSignalSpy connected(&client, &DaemonClient::connected_changed);
    client.start();
    EXPECT_FALSE(connected.wait(300));
    EXPECT_FALSE(client.is_connected());

    const FakeDaemon daemon(dir.path() / "d.sock");

    ASSERT_TRUE(connected.wait(kTimeoutMs));
    EXPECT_TRUE(connected.back().front().toBool());
}

TEST(DaemonClient, ReconnectsAfterDaemonRestart) {
    const TempDir dir;
    FakeDaemon daemon(dir.path() / "d.sock");
    DaemonClient client(to_qstring(dir.path() / "d.sock"), 50);
    QSignalSpy connected(&client, &DaemonClient::connected_changed);
    QSignalSpy processes(&client, &DaemonClient::processes_received);
    client.start();
    ASSERT_TRUE(processes.wait(kTimeoutMs));

    daemon.stop();
    ASSERT_TRUE(connected.wait(kTimeoutMs));
    EXPECT_FALSE(connected.back().front().toBool());

    daemon.start();
    ASSERT_TRUE(processes.wait(kTimeoutMs));  // Refetched after reconnecting.
    EXPECT_TRUE(client.is_connected());
}
