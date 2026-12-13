#include "widgets/m1_probe_window.hpp"
#include "ipc/ipc_client.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QWidget>

M1ProbeWindow::M1ProbeWindow(lanwechat::ipc::IpcClient* ipc, QWidget* parent)
    : QMainWindow(parent), ipc_(ipc) {
    setWindowTitle(QStringLiteral("LanWeChat - Milestone 1 IPC Probe"));
    resize(640, 420);

    auto* central = new QWidget(this);
    auto* root = new QVBoxLayout(central);

    statusLabel_ = new QLabel(QStringLiteral("Status: Connecting to Rust Core..."), central);
    heartbeatLabel_ = new QLabel(QStringLiteral("Heartbeat: waiting..."), central);
    root->addWidget(statusLabel_);
    root->addWidget(heartbeatLabel_);

    auto* row = new QHBoxLayout();
    echoEdit_ = new QLineEdit(QStringLiteral("hello-from-qt6"), central);
    pingBtn_ = new QPushButton(QStringLiteral("Send Ping"), central);
    pingBtn_->setEnabled(false);
    row->addWidget(echoEdit_);
    row->addWidget(pingBtn_);
    root->addLayout(row);

    logView_ = new QTextEdit(central);
    logView_->setReadOnly(true);
    root->addWidget(logView_, 1);

    setCentralWidget(central);

    connect(pingBtn_, &QPushButton::clicked, this, [this]() {
        const QString text = echoEdit_->text().trimmed();
        appendLog(QStringLiteral(">> Sending Ping: %1").arg(text));
        ipc_->sendPing(text);
    });

    connect(ipc_, &lanwechat::ipc::IpcClient::logMessage, this, &M1ProbeWindow::appendLog);
    connect(ipc_, &lanwechat::ipc::IpcClient::authenticated, this, [this](const QString& ver) {
        statusLabel_->setText(QStringLiteral("Status: Authenticated (core v%1)").arg(ver));
        pingBtn_->setEnabled(true);
        appendLog(QStringLiteral("<< AuthHandshake accepted, core version: %1").arg(ver));
    });
    connect(ipc_, &lanwechat::ipc::IpcClient::coreReady, this,
            [this](const QString& dataDir, const QString& endpoint) {
                appendLog(QStringLiteral("<< CoreReadyEvent: dataDir=%1, endpoint=%2")
                              .arg(dataDir, endpoint));
            });
    connect(ipc_, &lanwechat::ipc::IpcClient::pongReceived, this,
            [this](quint64 reqId, qint64 clientTs, qint64 coreTs, const QString& echo) {
                appendLog(QStringLiteral("<< Pong (req=%1): echo='%2', rtt=%3ms")
                              .arg(reqId)
                              .arg(echo)
                              .arg(coreTs - clientTs));
            });
    connect(ipc_, &lanwechat::ipc::IpcClient::heartbeatReceived, this,
            [this](qint64 coreTs, quint64 uptime) {
                heartbeatLabel_->setText(
                    QStringLiteral("Heartbeat: uptime=%1s (ts=%2)").arg(uptime).arg(coreTs));
            });
    connect(ipc_, &lanwechat::ipc::IpcClient::errorReceived, this,
            [this](quint32 code, const QString& msg) {
                appendLog(QStringLiteral("!! Error (%1): %2").arg(code).arg(msg));
            });
}

void M1ProbeWindow::appendLog(const QString& line) {
    logView_->append(line);
}
