#include "main_window.hpp"

#include <QBrush>
#include <QColor>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QList>
#include <QPushButton>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableView>
#include <QVBoxLayout>

namespace sysguard::gui {

namespace {

constexpr int kProcessRefreshMs = 5000;
constexpr int kProcessNameColumn = 2;
constexpr int kIntegrityPathColumn = 0;
constexpr int kAutostartCommandColumn = 3;

QStandardItem* text_item(const QString& text) {
    auto* item = new QStandardItem(text);
    item->setEditable(false);
    item->setToolTip(text);
    return item;
}

// Stores the number itself so that the column sorts numerically.
QStandardItem* number_item(qint64 value) {
    auto* item = new QStandardItem;
    item->setData(value, Qt::DisplayRole);
    item->setEditable(false);
    return item;
}

QString change_label(const QString& change) {
    if (change == QStringLiteral("added")) {
        return MainWindow::tr("Added");
    }
    if (change == QStringLiteral("removed")) {
        return MainWindow::tr("Removed");
    }
    if (change == QStringLiteral("modified")) {
        return MainWindow::tr("Modified");
    }
    return change;
}

QColor change_color(const QString& change) {
    if (change == QStringLiteral("added")) {
        return {0x1b, 0x7f, 0x3b};
    }
    if (change == QStringLiteral("removed")) {
        return {0xb0, 0x26, 0x26};
    }
    return {0xa3, 0x5a, 0x00};
}

// A sortable read-only table: stretch_column takes the spare width, the other
// columns fit their contents, and long text is elided in the middle (paths).
QTableView* make_table(QAbstractItemModel& model, int stretch_column) {
    auto* view = new QTableView;
    view->setModel(&model);
    view->setSortingEnabled(true);
    view->sortByColumn(0, Qt::AscendingOrder);
    view->setSelectionBehavior(QAbstractItemView::SelectRows);
    view->setAlternatingRowColors(true);
    view->setWordWrap(false);
    view->setTextElideMode(Qt::ElideMiddle);
    view->verticalHeader()->hide();
    auto* header = view->horizontalHeader();
    header->setSectionResizeMode(QHeaderView::ResizeToContents);
    header->setSectionResizeMode(stretch_column, QHeaderView::Stretch);
    return view;
}

// A filter box above a table; filter matches any column.
QWidget* filtered_table(QSortFilterProxyModel& filter, int stretch_column,
                        const QString& placeholder, QWidget* extra) {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* bar = new QHBoxLayout;
    auto* search = new QLineEdit;
    search->setPlaceholderText(placeholder);
    search->setClearButtonEnabled(true);
    QObject::connect(search, &QLineEdit::textChanged, &filter,
                     &QSortFilterProxyModel::setFilterFixedString);
    bar->addWidget(search);
    if (extra != nullptr) {
        bar->addWidget(extra);
    }
    layout->addLayout(bar);
    layout->addWidget(make_table(filter, stretch_column));
    return page;
}

}  // namespace

MainWindow::MainWindow(DaemonClient& client, QWidget* parent)
    : QMainWindow(parent), client_(client) {
    setWindowTitle(tr("SysGuard"));
    resize(960, 600);

    processes_.setHorizontalHeaderLabels({tr("PID"), tr("Parent PID"), tr("Name")});
    integrity_.setHorizontalHeaderLabels({tr("Path"), tr("Change")});
    autostart_.setHorizontalHeaderLabels(
        {tr("Source"), tr("Name"), tr("User"), tr("Command"), tr("Defined in")});
    for (auto* filter : {&processes_filter_, &autostart_filter_}) {
        filter->setFilterCaseSensitivity(Qt::CaseInsensitive);
        filter->setFilterKeyColumn(-1);
    }
    processes_filter_.setSourceModel(&processes_);
    autostart_filter_.setSourceModel(&autostart_);

    auto* tabs = new QTabWidget;
    tabs->addTab(make_processes_tab(), tr("Processes"));
    tabs->addTab(make_integrity_tab(), tr("File integrity"));
    tabs->addTab(make_autostart_tab(), tr("Autostart"));
    setCentralWidget(tabs);

    connection_label_ = new QLabel;
    statusBar()->addWidget(connection_label_);
    show_connection(client_.is_connected());

    process_refresh_.setInterval(kProcessRefreshMs);
    connect(&process_refresh_, &QTimer::timeout, &client_, &DaemonClient::request_processes);

    connect(&client_, &DaemonClient::connected_changed, this, &MainWindow::show_connection);
    connect(&client_, &DaemonClient::processes_received, this, &MainWindow::show_processes);
    connect(&client_, &DaemonClient::integrity_received, this, &MainWindow::show_integrity);
    connect(&client_, &DaemonClient::file_status_changed, this, &MainWindow::show_file_status);
    connect(&client_, &DaemonClient::autostart_received, this, &MainWindow::show_autostart);
    connect(&client_, &DaemonClient::rescanned, &client_, &DaemonClient::request_integrity);
    connect(&client_, &DaemonClient::error_received, this,
            [this](const QString& command, const QString& message) {
                statusBar()->showMessage(tr("%1 failed: %2").arg(command, message), 5000);
            });
}

QWidget* MainWindow::make_processes_tab() {
    auto* refresh = new QPushButton(tr("Refresh"));
    connect(refresh, &QPushButton::clicked, &client_, &DaemonClient::request_processes);
    return filtered_table(processes_filter_, kProcessNameColumn, tr("Filter processes"), refresh);
}

QWidget* MainWindow::make_integrity_tab() {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* bar = new QHBoxLayout;
    integrity_summary_ = new QLabel;
    integrity_summary_->setWordWrap(true);
    auto* refresh = new QPushButton(tr("Refresh"));
    connect(refresh, &QPushButton::clicked, &client_, &DaemonClient::request_integrity);
    bar->addWidget(integrity_summary_, 1);
    bar->addWidget(refresh);
    layout->addLayout(bar);
    layout->addWidget(make_table(integrity_, kIntegrityPathColumn));
    update_integrity_summary();
    return page;
}

QWidget* MainWindow::make_autostart_tab() {
    auto* refresh = new QPushButton(tr("Refresh"));
    connect(refresh, &QPushButton::clicked, &client_, &DaemonClient::request_autostart);
    return filtered_table(autostart_filter_, kAutostartCommandColumn,
                          tr("Filter autostart entries"), refresh);
}

void MainWindow::show_connection(bool connected) {
    if (connected) {
        connection_label_->setText(tr("Connected to %1").arg(client_.socket_path()));
        process_refresh_.start();
    } else {
        connection_label_->setText(
            tr("Daemon not running at %1, retrying...").arg(client_.socket_path()));
        process_refresh_.stop();
    }
}

void MainWindow::show_processes(const QJsonArray& processes) {
    processes_.setRowCount(0);
    for (const auto& value : processes) {
        const auto process = value.toObject();
        processes_.appendRow({number_item(process.value(QStringLiteral("pid")).toInteger()),
                              number_item(process.value(QStringLiteral("parent_pid")).toInteger()),
                              text_item(process.value(QStringLiteral("name")).toString())});
    }
}

void MainWindow::show_integrity(const QJsonObject& status) {
    watched_roots_.clear();
    for (const auto& root : status.value(QStringLiteral("roots")).toArray()) {
        watched_roots_.push_back(root.toString());
    }
    baseline_files_ = status.value(QStringLiteral("baseline_files")).toInteger();

    integrity_.setRowCount(0);
    for (const auto& value : status.value(QStringLiteral("changes")).toArray()) {
        const auto change = value.toObject();
        show_file_status(change.value(QStringLiteral("path")).toString(),
                         change.value(QStringLiteral("kind")).toString());
    }
    update_integrity_summary();
}

void MainWindow::show_file_status(const QString& path, const QString& change) {
    const auto existing = integrity_.findItems(path, Qt::MatchExactly, 0);
    if (change.isEmpty()) {
        for (const auto* item : existing) {
            integrity_.removeRow(item->row());
        }
        update_integrity_summary();
        return;
    }

    auto* label = text_item(change_label(change));
    label->setForeground(QBrush(change_color(change)));
    if (existing.isEmpty()) {
        integrity_.appendRow({text_item(path), label});
    } else {
        integrity_.setItem(existing.front()->row(), 1, label);
    }
    update_integrity_summary();
}

void MainWindow::show_autostart(const QJsonArray& entries) {
    autostart_.setRowCount(0);
    for (const auto& value : entries) {
        const auto entry = value.toObject();
        autostart_.appendRow({text_item(entry.value(QStringLiteral("source")).toString()),
                              text_item(entry.value(QStringLiteral("name")).toString()),
                              text_item(entry.value(QStringLiteral("user")).toString()),
                              text_item(entry.value(QStringLiteral("command")).toString()),
                              text_item(entry.value(QStringLiteral("origin")).toString())});
    }
}

void MainWindow::update_integrity_summary() {
    if (watched_roots_.isEmpty()) {
        integrity_summary_->setText(
            tr("No directories are watched. Start sysguardd with --watch DIR."));
        return;
    }
    const auto changes = integrity_.rowCount();
    integrity_summary_->setText(
        tr("Watching %1 (%2 files in baseline). %3")
            .arg(watched_roots_.join(QStringLiteral(", ")))
            .arg(baseline_files_)
            .arg(changes == 0 ? tr("No changes.") : tr("%n change(s).", nullptr, changes)));
}

}  // namespace sysguard::gui
