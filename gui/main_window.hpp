#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QMainWindow>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QTimer>

#include "daemon_client.hpp"

namespace sysguard::gui {

// Tabs for processes, file integrity, and autostart entries, fed by a DaemonClient.
class MainWindow : public QMainWindow {
    Q_OBJECT

   public:
    explicit MainWindow(DaemonClient& client, QWidget* parent = nullptr);

    // Exposed for tests.
    [[nodiscard]] QStandardItemModel& processes_model() { return processes_; }
    [[nodiscard]] QStandardItemModel& integrity_model() { return integrity_; }
    [[nodiscard]] QStandardItemModel& autostart_model() { return autostart_; }
    [[nodiscard]] QString integrity_summary() const { return integrity_summary_->text(); }

   private:
    QWidget* make_processes_tab();
    QWidget* make_integrity_tab();
    QWidget* make_autostart_tab();

    void show_connection(bool connected);
    void show_processes(const QJsonArray& processes);
    void show_integrity(const QJsonObject& status);
    void show_file_status(const QString& path, const QString& change);
    void show_autostart(const QJsonArray& entries);
    void update_integrity_summary();

    DaemonClient& client_;
    QStandardItemModel processes_;
    QStandardItemModel integrity_;
    QStandardItemModel autostart_;
    QSortFilterProxyModel processes_filter_;
    QSortFilterProxyModel autostart_filter_;
    QLabel* integrity_summary_ = nullptr;
    QLabel* connection_label_ = nullptr;
    QTimer process_refresh_;
    QStringList watched_roots_;
    qint64 baseline_files_ = 0;
};

}  // namespace sysguard::gui
