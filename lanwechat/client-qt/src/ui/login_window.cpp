#include "login_window.hpp"
#include "ui_common.hpp"

#include <QDialog>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRegularExpression>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

namespace lanwechat::ui {

using ipc::AppRequest;
using ipc::AppResponse;

class BrandPanel : public QWidget {
public:
    explicit BrandPanel(QWidget* parent = nullptr) : QWidget(parent) { setFixedWidth(382); }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        QLinearGradient g(0, 0, width(), height());
        g.setColorAt(0, QColor("#08C765"));
        g.setColorAt(0.55, QColor("#06A854"));
        g.setColorAt(1, QColor("#047A3E"));
        QPainterPath bg;
        bg.addRoundedRect(rect(), 14, 14);
        p.fillPath(bg, g);

        p.save();
        p.setClipPath(bg);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 14));
        p.drawEllipse(QPointF(width() * 0.86, height() * 0.14), 150, 150);
        p.drawEllipse(QPointF(width() * 0.10, height() * 0.92), 190, 190);
        p.setBrush(QColor(255, 255, 255, 10));
        p.drawEllipse(QPointF(width() * 0.30, height() * 0.24), 90, 90);

        // decorative encrypted bubbles
        auto bubble = [&](const QRectF& r, const QColor& c, bool tailRight) {
            QPainterPath path;
            path.addRoundedRect(r, 14, 14);
            QPainterPath tail;
            if (tailRight) {
                tail.moveTo(r.right() - 12, r.bottom() - 1);
                tail.lineTo(r.right() + 12, r.bottom() + 10);
                tail.lineTo(r.right() - 26, r.bottom() - 1);
            } else {
                tail.moveTo(r.left() + 12, r.bottom() - 1);
                tail.lineTo(r.left() - 12, r.bottom() + 10);
                tail.lineTo(r.left() + 26, r.bottom() - 1);
            }
            path.addPath(tail);
            p.fillPath(path, c);
        };
        p.setBrush(Qt::NoBrush);
        bubble(QRectF(52, height() * 0.34, 210, 60), QColor(255, 255, 255, 235), false);
        bubble(QRectF(120, height() * 0.34 + 84, 214, 72), QColor(255, 255, 255, 40), true);
        p.setPen(QPen(QColor(255, 255, 255, 160), 2));
        p.drawLine(QPointF(72, height() * 0.34 + 22), QPointF(214, height() * 0.34 + 22));
        p.drawLine(QPointF(72, height() * 0.34 + 38), QPointF(176, height() * 0.34 + 38));
        p.setPen(QPen(QColor(255, 255, 255, 90), 2));
        p.drawLine(QPointF(142, height() * 0.34 + 112), QPointF(286, height() * 0.34 + 112));
        p.drawLine(QPointF(142, height() * 0.34 + 130), QPointF(250, height() * 0.34 + 130));

        // lock badge
        const QPointF c(width() / 2.0, height() * 0.21);
        p.setBrush(QColor(255, 255, 255, 235));
        p.setPen(Qt::NoPen);
        p.drawEllipse(c, 27, 27);
        p.setPen(QPen(QColor("#06A854"), 3, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(c.x() - 8, c.y() - 9, 16, 16), 0, 180 * 16);
        p.setBrush(QColor("#06A854"));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(c.x() - 10, c.y() - 1, 20, 15), 3, 3);

        p.setPen(Qt::white);
        QFont f = font();
        f.setPixelSize(27);
        f.setWeight(QFont::Bold);
        f.setLetterSpacing(QFont::AbsoluteSpacing, 2.5);
        p.setFont(f);
        p.drawText(QRect(0, height() - 168, width(), 40), Qt::AlignCenter,
                   QStringLiteral("LAN WECHAT"));
        f.setPixelSize(13);
        f.setWeight(QFont::Normal);
        f.setLetterSpacing(QFont::AbsoluteSpacing, 1.2);
        p.setFont(f);
        p.setPen(QColor(255, 255, 255, 210));
        p.drawText(QRect(0, height() - 128, width(), 24), Qt::AlignCenter,
                   QStringLiteral("局域网 · 端到端加密"));
        f.setPixelSize(11);
        p.setFont(f);
        p.setPen(QColor(255, 255, 255, 140));
        p.drawText(QRect(0, height() - 40, width(), 20), Qt::AlignCenter,
                   QStringLiteral("Double Ratchet · Sender Keys · X3DH"));
        p.restore();
    }
};

LoginWindow::LoginWindow(ipc::IpcClient* ipc, QWidget* parent) : QWidget(parent), ipc_(ipc) {
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setFixedSize(940, 660);
    buildUi();
}

void LoginWindow::buildUi() {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(10, 10, 10, 10);
    auto* card = new QWidget(this);
    card->setObjectName(QStringLiteral("LoginCard"));
    card->setAttribute(Qt::WA_StyledBackground, true);
    auto* shadow = new QGraphicsDropShadowEffect(card);
    shadow->setBlurRadius(36);
    shadow->setOffset(0, 10);
    shadow->setColor(QColor(0, 0, 0, 70));
    card->setGraphicsEffect(shadow);
    auto* cardLay = new QHBoxLayout(card);
    cardLay->setContentsMargins(0, 0, 0, 0);
    cardLay->setSpacing(0);
    cardLay->addWidget(new BrandPanel(card));
    cardLay->addWidget(buildFormPanel(), 1);
    outer->addWidget(card);
}

QWidget* LoginWindow::buildFormPanel() {
    auto* panel = new QWidget(this);
    auto* root = new QVBoxLayout(panel);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* top = new QHBoxLayout();
    top->setContentsMargins(20, 12, 12, 0);
    top->addStretch(1);
    auto* themeBtn = new QToolButton(panel);
    themeBtn->setIcon(makeIcon(Icon::Eye, ThemeManager::instance().theme().subText, 17));
    themeBtn->setFixedSize(30, 30);
    themeBtn->setToolTip(QStringLiteral("切换主题"));
    connect(themeBtn, &QToolButton::clicked, this, [] { ThemeManager::instance().toggle(); });
    top->addWidget(themeBtn);
    auto* minBtn = new QToolButton(panel);
    minBtn->setIcon(makeIcon(Icon::Minus, ThemeManager::instance().theme().subText, 16));
    minBtn->setFixedSize(30, 30);
    connect(minBtn, &QToolButton::clicked, this, &QWidget::showMinimized);
    top->addWidget(minBtn);
    auto* closeBtn = new QToolButton(panel);
    closeBtn->setIcon(makeIcon(Icon::Close, ThemeManager::instance().theme().subText, 16));
    closeBtn->setFixedSize(30, 30);
    connect(closeBtn, &QToolButton::clicked, this, &QWidget::close);
    top->addWidget(closeBtn);
    root->addLayout(top);

    auto* center = new QWidget(panel);
    auto* form = new QVBoxLayout(center);
    form->setContentsMargins(68, 10, 68, 24);
    form->setSpacing(0);

    titleLabel_ = new QLabel(QStringLiteral("登录"), center);
    titleLabel_->setStyleSheet(QStringLiteral("font-size:28px; font-weight:600;"));
    form->addWidget(titleLabel_);
    subLabel_ = new QLabel(QStringLiteral("使用本机账号连接局域网服务器"), center);
    subLabel_->setObjectName(QStringLiteral("Sub"));
    form->addSpacing(8);
    form->addWidget(subLabel_);
    form->addSpacing(28);

    discoveryLabel_ = new QLabel(QStringLiteral("正在搜索局域网服务器…"), center);
    discoveryLabel_->setObjectName(QStringLiteral("Hint"));
    discoveryLabel_->setWordWrap(true);
    form->addWidget(discoveryLabel_);
    form->addSpacing(20);

    auto* accountLabel = new QLabel(QStringLiteral("账号"), center);
    accountLabel->setObjectName(QStringLiteral("SectionTitle"));
    form->addWidget(accountLabel);
    form->addSpacing(10);
    idEdit_ = new QLineEdit(center);
    idEdit_->setObjectName(QStringLiteral("FormInput"));
    idEdit_->setMinimumHeight(38);
    idEdit_->setPlaceholderText(QStringLiteral("用户 ID，2-32 位字母/数字/._-"));
    form->addWidget(idEdit_);
    form->addSpacing(14);

    passwordLabel_ = new QLabel(QStringLiteral("密码"), center);
    passwordLabel_->setObjectName(QStringLiteral("SectionTitle"));
    form->addWidget(passwordLabel_);
    form->addSpacing(8);
    passwordEdit_ = new QLineEdit(center);
    passwordEdit_->setObjectName(QStringLiteral("FormInput"));
    passwordEdit_->setMinimumHeight(38);
    passwordEdit_->setEchoMode(QLineEdit::Password);
    passwordEdit_->setPlaceholderText(QStringLiteral("输入本机登录密码"));
    form->addWidget(passwordEdit_);
    form->addSpacing(14);

    confirmLabel_ = new QLabel(QStringLiteral("确认密码"), center);
    confirmLabel_->setObjectName(QStringLiteral("SectionTitle"));
    form->addWidget(confirmLabel_);
    form->addSpacing(8);
    confirmEdit_ = new QLineEdit(center);
    confirmEdit_->setObjectName(QStringLiteral("FormInput"));
    confirmEdit_->setMinimumHeight(38);
    confirmEdit_->setEchoMode(QLineEdit::Password);
    confirmEdit_->setPlaceholderText(QStringLiteral("再次输入密码"));
    form->addWidget(confirmEdit_);
    form->addSpacing(14);

    nickLabel_ = new QLabel(QStringLiteral("昵称"), center);
    nickLabel_->setObjectName(QStringLiteral("SectionTitle"));
    form->addWidget(nickLabel_);
    form->addSpacing(8);
    nickEdit_ = new QLineEdit(center);
    nickEdit_->setObjectName(QStringLiteral("FormInput"));
    nickEdit_->setMinimumHeight(38);
    nickEdit_->setPlaceholderText(QStringLiteral("显示给联系人的昵称"));
    form->addWidget(nickEdit_);
    form->addSpacing(20);

    errorLabel_ = new QLabel(center);
    errorLabel_->setStyleSheet(QStringLiteral("color:#FA5151; font-size:12px;"));
    errorLabel_->setWordWrap(true);
    errorLabel_->hide();
    form->addWidget(errorLabel_);
    form->addSpacing(6);

    primaryBtn_ = new QPushButton(QStringLiteral("登录"), center);
    primaryBtn_->setObjectName(QStringLiteral("Primary"));
    primaryBtn_->setMinimumHeight(42);
    form->addWidget(primaryBtn_);
    form->addSpacing(10);
    switchBtn_ = new QPushButton(QStringLiteral("创建新账号"), center);
    switchBtn_->setObjectName(QStringLiteral("Link"));
    form->addWidget(switchBtn_, 0, Qt::AlignHCenter);
    form->addStretch(1);

    auto* footer = new QLabel(QStringLiteral("私钥仅保存在本机 · 服务器无法读取消息内容"), center);
    footer->setObjectName(QStringLiteral("Hint"));
    footer->setAlignment(Qt::AlignCenter);
    form->addWidget(footer);

    root->addWidget(center, 1);

    connect(primaryBtn_, &QPushButton::clicked, this, &LoginWindow::submit);
    connect(switchBtn_, &QPushButton::clicked, this, [this]() {
        registerMode_ = !registerMode_;
        updateMode();
    });
    connect(idEdit_, &QLineEdit::returnPressed, this, &LoginWindow::submit);
    connect(passwordEdit_, &QLineEdit::returnPressed, this, &LoginWindow::submit);
    connect(confirmEdit_, &QLineEdit::returnPressed, this, &LoginWindow::submit);
    connect(nickEdit_, &QLineEdit::returnPressed, this, &LoginWindow::submit);
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this]() {
        update();
        auto refresh = [](QToolButton* b, Icon icon) {
            b->setIcon(makeIcon(icon, ThemeManager::instance().theme().subText, 16));
        };
        Q_UNUSED(refresh);
    });
    updateMode();
    return panel;
}

void LoginWindow::prepare(const ipc::AppState& state) {
    passwordEdit_->clear();
    confirmEdit_->clear();
    if (state.account_exists) {
        registerMode_ = false;
        idEdit_->setText(QString::fromStdString(state.user_id));
        nickEdit_->setText(QString::fromStdString(state.nickname));
        selectedAddr_ = QString::fromStdString(state.server_addr);
        selectedFp_ = QString::fromStdString(state.server_fingerprint);
        if (!selectedAddr_.isEmpty()) {
            discoveryLabel_->setText(
                QStringLiteral("使用已保存的服务器：%1，正在搜索局域网…").arg(selectedAddr_));
        }
        if (!state.password_set) {
            passwordEdit_->setPlaceholderText(QStringLiteral("首次登录将设置本机密码"));
        }
        updateMode();
        primaryBtn_->setText(QStringLiteral("登录"));
    } else {
        registerMode_ = true;
        updateMode();
    }
}

void LoginWindow::discoverServers(std::function<void()> onFound, bool quiet) {
    if (searching_) {
        if (onFound) discoveryWaiters_.push_back(std::move(onFound));
        return;
    }
    searching_ = true;
    discoveryLabel_->setText(QStringLiteral("正在搜索局域网服务器…"));
    AppRequest req;
    req.kind = AppRequest::Kind::DiscoverServers;
    req.number1 = 1600;
    ipc_->request(req, [this, onFound = std::move(onFound), quiet](const AppResponse& r) {
        searching_ = false;
        auto waiters = std::move(discoveryWaiters_);
        discoveryWaiters_.clear();
        auto runWaiters = [&waiters]() {
            for (auto& fn : waiters)
                if (fn) fn();
        };
        if (!r.ok) {
            discoveryLabel_->setText(QStringLiteral("搜索失败：") + QString::fromStdString(r.error));
            if (selectedAddr_.isEmpty() && !quiet) showServerDialog();
            runWaiters();
            return;
        }
        const auto* list = std::get_if<ipc::ServerList>(&r.result);
        if (!list || list->servers.empty()) {
            if (!selectedAddr_.isEmpty()) {
                discoveryLabel_->setText(
                    QStringLiteral("未发现局域网广播，继续使用已保存服务器：%1").arg(selectedAddr_));
            } else {
                discoveryLabel_->setText(QStringLiteral("未找到局域网服务器"));
                if (!quiet) showServerDialog();
            }
            runWaiters();
            return;
        }
        const auto& s = list->servers.front();
        selectedName_ = QString::fromStdString(s.name.empty() ? s.host : s.name);
        selectedAddr_ = QStringLiteral("%1:%2")
                            .arg(QString::fromStdString(s.host))
                            .arg(s.port);
        selectedFp_ = QString::fromStdString(s.fp_full.empty() ? s.fp_prefix : s.fp_full);
        discovered_ = true;
        discoveryLabel_->setText(QStringLiteral("已发现服务器：%1 · %2")
                                    .arg(selectedName_, selectedAddr_));
        if (onFound) onFound();
        runWaiters();
    });
}

void LoginWindow::showServerDialog() {
    if (serverDialogOpen_) return;
    serverDialogOpen_ = true;
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("查找服务器"));
    dialog.setModal(true);
    dialog.setFixedWidth(430);
    dialog.setStyleSheet(QStringLiteral(R"(
        QDialog { background:#FFFFFF; }
        QLabel { color:#1D1D1F; }
        QLineEdit { background:#F5F5F7; border:1px solid transparent;
            border-radius:9px; padding:8px 12px; min-height:26px; }
        QLineEdit:focus { background:#FFFFFF; border-color:#07C160; }
        QPushButton { background:#F5F5F7; border:1px solid #E5E5EA; border-radius:9px;
            padding:7px 16px; color:#1D1D1F; }
        QPushButton:hover { background:#EBEBF0; }
        QPushButton#Primary { background:#07C160; color:#FFFFFF; border-color:#07C160;
            font-weight:600; }
    )"));
    auto* v = new QVBoxLayout(&dialog);
    v->setContentsMargins(26, 22, 26, 22);
    v->setSpacing(10);
    auto* title = new QLabel(QStringLiteral("没有找到局域网服务器"), &dialog);
    title->setStyleSheet(QStringLiteral("font-size:19px; font-weight:600;"));
    v->addWidget(title);
    auto* hint = new QLabel(QStringLiteral("请确认服务器已启动并与本机在同一局域网。也可以直接输入服务器地址。"), &dialog);
    hint->setObjectName(QStringLiteral("Hint"));
    hint->setWordWrap(true);
    v->addWidget(hint);
    auto* addr = new QLineEdit(&dialog);
    addr->setPlaceholderText(QStringLiteral("例如 192.168.1.10:8443"));
    v->addWidget(addr);
    auto* status = new QLabel(QStringLiteral("正在等待搜索…"), &dialog);
    status->setObjectName(QStringLiteral("Hint"));
    v->addWidget(status);
    auto* row = new QHBoxLayout();
    auto* search = new QPushButton(QStringLiteral("重新搜索"), &dialog);
    auto* use = new QPushButton(QStringLiteral("使用此地址"), &dialog);
    use->setObjectName(QStringLiteral("Primary"));
    auto* cancel = new QPushButton(QStringLiteral("取消"), &dialog);
    row->addWidget(search);
    row->addStretch(1);
    row->addWidget(cancel);
    row->addWidget(use);
    v->addLayout(row);
    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(search, &QPushButton::clicked, &dialog, [this, &dialog, status]() {
        status->setText(QStringLiteral("正在搜索…"));
        dialog.reject();
        discoverServers({}, false);
    });
    connect(use, &QPushButton::clicked, &dialog, [this, &dialog, addr]() {
        const QString text = addr->text().trimmed();
        if (text.isEmpty()) {
            addr->setFocus();
            return;
        }
        selectedAddr_ = text;
        selectedFp_.clear();
        selectedName_ = QStringLiteral("手动服务器");
        dialog.accept();
    });
    dialog.exec();
    serverDialogOpen_ = false;
}

void LoginWindow::updateMode() {
    titleLabel_->setText(registerMode_ ? QStringLiteral("创建账号") : QStringLiteral("登录"));
    subLabel_->setText(registerMode_ ? QStringLiteral("账号与密钥将保存在本机")
                                     : QStringLiteral("使用本机账号登录，服务器自动发现"));
    nickLabel_->setVisible(registerMode_);
    nickEdit_->setVisible(registerMode_);
    confirmLabel_->setVisible(registerMode_);
    confirmEdit_->setVisible(registerMode_);
    passwordLabel_->setText(registerMode_ ? QStringLiteral("设置密码") : QStringLiteral("密码"));
    if (registerMode_) passwordEdit_->setPlaceholderText(QStringLiteral("至少 6 位"));
    primaryBtn_->setText(registerMode_ ? QStringLiteral("创建并登录") : QStringLiteral("登录"));
    switchBtn_->setText(registerMode_ ? QStringLiteral("已有账号？返回登录")
                                      : QStringLiteral("没有账号？创建一个"));
    errorLabel_->hide();
    adjustSize();
}

void LoginWindow::setBusy(bool busy, const QString& text) {
    busy_ = busy;
    primaryBtn_->setEnabled(!busy);
    switchBtn_->setEnabled(!busy);
    idEdit_->setEnabled(!busy);
    nickEdit_->setEnabled(!busy);
    passwordEdit_->setEnabled(!busy);
    confirmEdit_->setEnabled(!busy);
    if (busy) {
        primaryBtn_->setText(text.isEmpty() ? QStringLiteral("请稍候…") : text);
    } else {
        primaryBtn_->setText(registerMode_ ? QStringLiteral("创建并登录") : QStringLiteral("登录"));
    }
}

void LoginWindow::showError(const QString& error) {
    errorLabel_->setText(error);
    errorLabel_->show();
}

void LoginWindow::submit() {
    if (busy_) return;
    errorLabel_->hide();
    const QString uid = idEdit_->text().trimmed();
    const QString nick = nickEdit_->text().trimmed();
    const QString password = passwordEdit_->text();
    if (!QRegularExpression(QStringLiteral("^[A-Za-z0-9_.-]{2,32}$")).match(uid).hasMatch()) {
        showError(QStringLiteral("用户 ID 需为 2-32 位字母、数字、下划线、点或短横线"));
        return;
    }
    if (password.size() < 6) {
        showError(registerMode_ ? QStringLiteral("密码至少 6 位")
                                : QStringLiteral("请输入本机登录密码（至少 6 位）"));
        return;
    }
    if (registerMode_ && nick.isEmpty()) {
        showError(QStringLiteral("请填写昵称"));
        return;
    }
    if (registerMode_ && confirmEdit_->text() != password) {
        showError(QStringLiteral("两次输入的密码不一致"));
        return;
    }

    auto proceed = [this, uid, nick, password]() {
        if (selectedAddr_.isEmpty()) {
            showError(QStringLiteral("尚未找到服务器，请先在服务器对话框中搜索或输入地址"));
            return;
        }
        const QString addr = selectedAddr_;
        const QString fp = selectedFp_;
        setBusy(true, QStringLiteral("连接服务器…"));
        AppRequest setReq;
        setReq.kind = AppRequest::Kind::SetServer;
        setReq.text1 = addr.toStdString();
        setReq.text2 = fp.toStdString();
        ipc_->request(setReq, [this, uid, nick, password, addr](const AppResponse& r) {
            if (!r.ok) {
                setBusy(false);
                showError(QStringLiteral("连接失败：") + QString::fromStdString(r.error));
                return;
            }
            if (registerMode_) {
                setBusy(true, QStringLiteral("创建账号…"));
                AppRequest reg;
                reg.kind = AppRequest::Kind::RegisterAccount;
                reg.text1 = uid.toStdString();
                reg.text2 = nick.toStdString();
                reg.text3 = addr.toStdString();
                reg.text4 = selectedFp_.toStdString();
                reg.text5 = password.toStdString();
                ipc_->request(reg, [this, uid](const AppResponse& rr) {
                    setBusy(false);
                    if (!rr.ok) {
                        showError(QStringLiteral("创建失败：") + QString::fromStdString(rr.error));
                        return;
                    }
                    emit loggedIn(uid);
                    close();
                });
            } else {
                setBusy(true, QStringLiteral("登录中…"));
                AppRequest login;
                login.kind = AppRequest::Kind::Login;
                login.text1 = uid.toStdString();
                login.text2 = password.toStdString();
                ipc_->request(login, [this, uid](const AppResponse& rr) {
                    setBusy(false);
                    if (!rr.ok) {
                        showError(QStringLiteral("登录失败：") + QString::fromStdString(rr.error));
                        return;
                    }
                    emit loggedIn(uid);
                    close();
                });
            }
        });
    };

    if (selectedAddr_.isEmpty()) {
        setBusy(true, QStringLiteral("搜索局域网服务器…"));
        discoverServers([this, proceed]() {
            setBusy(false);
            if (!selectedAddr_.isEmpty()) proceed();
        });
        return;
    }
    proceed();
}

void LoginWindow::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    // Always refresh LAN discovery, even when a server address was saved.
    // The saved address stays as a fallback if nothing is advertised.
    if (!discovered_) {
        QTimer::singleShot(120, this, [this]() {
            if (!discovered_) discoverServers();
        });
    }
}

void LoginWindow::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton && windowHandle()) {
        windowHandle()->startSystemMove();
    }
    QWidget::mousePressEvent(e);
}

void LoginWindow::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const auto& t = ThemeManager::instance().theme();
    QPainterPath path;
    path.addRoundedRect(rect().adjusted(10, 10, -10, -10), 16, 16);
    p.fillPath(path, t.panelBg);
}

} // namespace lanwechat::ui
