#pragma once

#include "ipc/ipc_client.hpp"

#include <QWidget>
#include <functional>
#include <vector>

class QLabel;
class QLineEdit;
class QPushButton;

namespace lanwechat::ui {

class LoginWindow : public QWidget {
    Q_OBJECT
public:
    explicit LoginWindow(ipc::IpcClient* ipc, QWidget* parent = nullptr);

    void prepare(const ipc::AppState& state);
    void setBusy(bool busy, const QString& text = {});
    void showError(const QString& error);

signals:
    void loggedIn(const QString& userId);

protected:
    void mousePressEvent(QMouseEvent* e) override;
    void paintEvent(QPaintEvent*) override;
    void showEvent(QShowEvent* e) override;

private:
    void buildUi();
    void discoverServers(std::function<void()> onFound = {}, bool quiet = false);
    void showServerDialog();
    void updateMode();
    void submit();
    QWidget* buildBrandPanel();
    QWidget* buildFormPanel();

    ipc::IpcClient* ipc_;
    QLineEdit* idEdit_;
    QLineEdit* nickEdit_;
    QLineEdit* passwordEdit_;
    QLineEdit* confirmEdit_;
    QLabel* nickLabel_;
    QLabel* passwordLabel_;
    QLabel* confirmLabel_;
    QLabel* discoveryLabel_;
    QLabel* titleLabel_;
    QLabel* subLabel_;
    QLabel* errorLabel_;
    QPushButton* primaryBtn_;
    QPushButton* switchBtn_;
    QString selectedAddr_;
    QString selectedFp_;
    QString selectedName_;
    bool registerMode_ = false;
    bool busy_ = false;
    bool searching_ = false;
    bool serverDialogOpen_ = false;
    bool discovered_ = false;
    std::vector<std::function<void()>> discoveryWaiters_;
};

} // namespace lanwechat::ui
