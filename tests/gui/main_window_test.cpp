#include "main_window.hpp"

#include <gtest/gtest.h>

#include <QSignalSpy>

#include "fake_daemon.hpp"

using sysguard::gui::DaemonClient;
using sysguard::gui::MainWindow;

namespace {

constexpr int kTimeoutMs = 5000;

// Connects a window to a fake daemon and waits for the initial data.
class MainWindowTest : public testing::Test {
   protected:
    MainWindowTest()
        : daemon_(dir_.path() / "d.sock"),
          client_(QString::fromStdString((dir_.path() / "d.sock").string()), 50),
          window_(client_) {}

    void SetUp() override {
        QSignalSpy integrity(&client_, &DaemonClient::integrity_received);
        client_.start();
        ASSERT_TRUE(integrity.wait(kTimeoutMs));
    }

    // Lets queued events reach the window.
    void wait_for_status_events(int count) {
        QSignalSpy statuses(&client_, &DaemonClient::file_status_changed);
        while (statuses.count() < count) {
            ASSERT_TRUE(statuses.wait(kTimeoutMs));
        }
    }

    TempDir dir_;
    FakeDaemon daemon_;
    DaemonClient client_;
    MainWindow window_;
};

QString cell(const QStandardItemModel& model, int row, int column) {
    return model.index(row, column).data().toString();
}

}  // namespace

TEST_F(MainWindowTest, ShowsProcessesAndAutostart) {
    auto& processes = window_.processes_model();
    ASSERT_EQ(processes.rowCount(), 2);
    EXPECT_EQ(cell(processes, 1, 0), "42");
    EXPECT_EQ(cell(processes, 1, 2), "bash");
    // PIDs are stored as numbers so that the column sorts numerically.
    EXPECT_EQ(processes.index(1, 0).data().typeId(), QMetaType::LongLong);

    auto& autostart = window_.autostart_model();
    ASSERT_EQ(autostart.rowCount(), 1);
    EXPECT_EQ(cell(autostart, 0, 0), "cron");
    EXPECT_EQ(cell(autostart, 0, 3), "/opt/start");
}

TEST_F(MainWindowTest, ShowsIntegrityStatus) {
    auto& integrity = window_.integrity_model();
    ASSERT_EQ(integrity.rowCount(), 1);
    EXPECT_EQ(cell(integrity, 0, 0), "/watched/a");
    EXPECT_EQ(cell(integrity, 0, 1), "Modified");
    EXPECT_TRUE(window_.integrity_summary().contains("/watched"));
    EXPECT_TRUE(window_.integrity_summary().contains("3 files"));
}

TEST_F(MainWindowTest, AppliesLiveFileEvents) {
    daemon_.broadcast({{"event", "file_status"}, {"path", "/watched/new"}, {"change", "added"}});
    daemon_.broadcast({{"event", "file_status"}, {"path", "/watched/a"}, {"change", "removed"}});
    wait_for_status_events(2);

    auto& integrity = window_.integrity_model();
    ASSERT_EQ(integrity.rowCount(), 2);
    EXPECT_EQ(cell(integrity, 0, 1), "Removed");
    EXPECT_EQ(cell(integrity, 1, 0), "/watched/new");
    EXPECT_EQ(cell(integrity, 1, 1), "Added");

    // Back to the baseline: the row goes away.
    daemon_.broadcast({{"event", "file_status"}, {"path", "/watched/a"}, {"change", nullptr}});
    wait_for_status_events(1);
    ASSERT_EQ(integrity.rowCount(), 1);
    EXPECT_EQ(cell(integrity, 0, 0), "/watched/new");
}
