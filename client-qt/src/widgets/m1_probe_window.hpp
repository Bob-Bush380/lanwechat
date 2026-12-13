#pragma once

#include <QMainWindow>

class QLabel;
class QLineEdit;
class QPushButton;
class QTextEdit;

namespace lanwechat::ipc {
class IpcClient;
}

class M1ProbeWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit M1ProbeWindow(lanwechat::ipc::IpcClient* ipc, QWidget* parent = nullptr);

private:
    void appendLog(const QString& line);

    lanwechat::ipc::IpcClient* ipc_;
    QLabel* statusLabel_;
    QLabel* heartbeatLabel_;
    QLineEdit* echoEdit_;
    QPushButton* pingBtn_;
    QTextEdit* logView_;
};
