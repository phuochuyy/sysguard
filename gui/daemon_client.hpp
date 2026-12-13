#pragma once
#include <QByteArray>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>
#include <QString>
#include <QTimer>

namespace sysguard::gui {

// Connection to sysguardd. Reconnects on its own while the daemon is down and
// turns protocol messages into signals.
class DaemonClient : public QObject {
    Q_OBJECT

   public:
    explicit DaemonClient(QString socket_path, int reconnect_ms = 2000, QObject* parent = nullptr);
    ~DaemonClient() override;

    DaemonClient(const DaemonClient&) = delete;
    DaemonClient& operator=(const DaemonClient&) = delete;
    DaemonClient(DaemonClient&&) = delete;
    DaemonClient& operator=(DaemonClient&&) = delete;

    // Starts connecting. Safe to call once; reconnection is automatic after that.
    void start();

    [[nodiscard]] bool is_connected() const;
    [[nodiscard]] const QString& socket_path() const { return socket_path_; }

   public slots:
    void request_processes();
    void request_autostart();
    void request_integrity();

   signals:
    void connected_changed(bool connected);
    void processes_received(const QJsonArray& processes);
    void autostart_received(const QJsonArray& entries);
    void integrity_received(const QJsonObject& status);
    // change is "added", "removed" or "modified"; empty when the file matches the baseline again.
    void file_status_changed(const QString& path, const QString& change);
    // The daemon lost track of events and rescanned; integrity should be requested again.
    void rescanned();
    void error_received(const QString& command, const QString& message);

   private:
    void connect_now();
    void schedule_reconnect();
    void send(const QString& command);
    void read_lines();
    void handle_message(const QJsonObject& message);

    QString socket_path_;
    QLocalSocket socket_;
    QTimer reconnect_timer_;
    QByteArray buffer_;
    qint64 next_id_ = 1;
    QHash<qint64, QString> pending_;  // Request id -> command.
};

}  // namespace sysguard::gui
