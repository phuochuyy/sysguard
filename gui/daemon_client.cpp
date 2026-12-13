#include "daemon_client.hpp"

#include <QJsonDocument>
#include <utility>

namespace sysguard::gui {

namespace {

constexpr qsizetype kMaxLineLength = 16 * qsizetype{1024} * 1024;

}  // namespace

DaemonClient::DaemonClient(QString socket_path, int reconnect_ms, QObject* parent)
    : QObject(parent), socket_path_(std::move(socket_path)) {
    reconnect_timer_.setSingleShot(true);
    reconnect_timer_.setInterval(reconnect_ms);
    connect(&reconnect_timer_, &QTimer::timeout, this, &DaemonClient::connect_now);

    connect(&socket_, &QLocalSocket::connected, this, [this] {
        buffer_.clear();
        pending_.clear();
        emit connected_changed(true);
        send(QStringLiteral("subscribe"));
        request_processes();
        request_autostart();
        request_integrity();
    });
    connect(&socket_, &QLocalSocket::disconnected, this, [this] {
        emit connected_changed(false);
        schedule_reconnect();
    });
    // A failed connect attempt reports an error but never "disconnected"; the
    // socket may not be unconnected yet when the error arrives.
    connect(&socket_, &QLocalSocket::errorOccurred, this, &DaemonClient::schedule_reconnect);
    connect(&socket_, &QLocalSocket::readyRead, this, &DaemonClient::read_lines);
}

DaemonClient::~DaemonClient() {
    // Closing the socket emits signals; their handlers must not run on a half-destroyed client.
    socket_.disconnect(this);
    reconnect_timer_.stop();
    socket_.abort();
}

void DaemonClient::start() { connect_now(); }

bool DaemonClient::is_connected() const { return socket_.state() == QLocalSocket::ConnectedState; }

void DaemonClient::connect_now() {
    if (socket_.state() == QLocalSocket::ConnectedState) {
        return;
    }
    socket_.abort();                        // Drop whatever is left of a failed attempt.
    socket_.connectToServer(socket_path_);  // A full path is used as is.
}

void DaemonClient::schedule_reconnect() {
    if (!reconnect_timer_.isActive()) {
        reconnect_timer_.start();
    }
}

void DaemonClient::request_processes() { send(QStringLiteral("processes")); }
void DaemonClient::request_autostart() { send(QStringLiteral("autostart")); }
void DaemonClient::request_integrity() { send(QStringLiteral("integrity")); }

void DaemonClient::send(const QString& command) {
    if (!is_connected()) {
        return;
    }
    const qint64 id = next_id_++;
    pending_.insert(id, command);
    const QJsonObject request{{QStringLiteral("id"), id}, {QStringLiteral("cmd"), command}};
    socket_.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
}

void DaemonClient::read_lines() {
    buffer_ += socket_.readAll();
    qsizetype start = 0;
    for (qsizetype newline = buffer_.indexOf('\n'); newline >= 0;
         newline = buffer_.indexOf('\n', start)) {
        const auto document = QJsonDocument::fromJson(buffer_.mid(start, newline - start));
        start = newline + 1;
        if (document.isObject()) {
            handle_message(document.object());
        }
    }
    buffer_.remove(0, start);
    if (buffer_.size() > kMaxLineLength) {
        socket_.abort();  // Not talking to a sysguardd; try again later.
    }
}

void DaemonClient::handle_message(const QJsonObject& message) {
    if (const auto event = message.value(QStringLiteral("event")).toString(); !event.isEmpty()) {
        if (event == QStringLiteral("file_status")) {
            emit file_status_changed(message.value(QStringLiteral("path")).toString(),
                                     message.value(QStringLiteral("change")).toString());
        } else if (event == QStringLiteral("rescan")) {
            emit rescanned();
        }
        return;
    }

    const auto id = message.value(QStringLiteral("id")).toInteger(-1);
    const QString command = pending_.take(id);
    if (command.isEmpty()) {
        return;  // Reply to a request sent before a reconnect.
    }
    if (!message.value(QStringLiteral("ok")).toBool()) {
        emit error_received(command, message.value(QStringLiteral("error")).toString());
        return;
    }
    const auto result = message.value(QStringLiteral("result"));
    if (command == QStringLiteral("processes")) {
        emit processes_received(result.toArray());
    } else if (command == QStringLiteral("autostart")) {
        emit autostart_received(result.toArray());
    } else if (command == QStringLiteral("integrity")) {
        emit integrity_received(result.toObject());
    }
}

}  // namespace sysguard::gui
