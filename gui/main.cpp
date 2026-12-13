#include <QApplication>
#include <QCommandLineParser>

#include "daemon_client.hpp"
#include "ipc_server.hpp"
#include "main_window.hpp"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("SysGuard"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Desktop client for sysguardd."));
    parser.addHelpOption();
    const QCommandLineOption socket_option(
        {QStringLiteral("s"), QStringLiteral("socket")},
        QStringLiteral("Socket of the daemon (default: the daemon's default)."),
        QStringLiteral("path"),
        QString::fromStdString(sysguard::IpcServer::default_socket_path().string()));
    parser.addOption(socket_option);
    parser.process(app);

    sysguard::gui::DaemonClient client(parser.value(socket_option));
    sysguard::gui::MainWindow window(client);
    window.show();
    client.start();
    return QApplication::exec();
}
