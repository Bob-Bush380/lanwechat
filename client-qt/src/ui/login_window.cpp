#include "login_window.hpp"
#include "ui_common.hpp"

#include <QDialog>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QHostAddress>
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
    explicit BrandPanel(QWidget* parent = nullptr) : QWidget(parent) {
        setObjectName(QStringLiteral("BrandPanel"));
        setAttribute(Qt::WA_StyledBackground, true);
        setFixedWidth(400);
        connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
                [this]() { update(); });
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::TextAntialiasing, true);
        const auto& theme = ThemeManager::instance().theme();
        const QColor ink = theme.text;
        const QColor muted = theme.muted;
        const QColor line = theme.border;

        const int left = 52;
        p.drawPixmap(left, 62, appLogoPixmap(54, 2.0));

        QFont over;
        over.setFamilies({QStringLiteral("Inter"), QStringLiteral("Microsoft YaHei UI")});
        over.setPixelSize(11);
        over.setWeight(QFont::DemiBold);
        over.setLetterSpacing(QFont::AbsoluteSpacing, 1.4);
        p.setFont(over);
        p.setPen(muted);
        p.drawText(QPoint(left, 154), QStringLiteral("LAN WECHAT"));

        QFont title;
        title.setFamilies({QStringLiteral("Inter"), QStringLiteral("Microsoft YaHei UI")});
        title.setPixelSize(44);
        title.setWeight(QFont::DemiBold);
        title.setLetterSpacing(QFont::AbsoluteSpacing, -0.9);
        p.setFont(title);
        p.setPen(ink);
        p.drawText(QRect(left, 168, width() - left - 40, 58), Qt::AlignLeft | Qt::AlignVCenter,
                   QStringLiteral("邻犀"));

        QFont tag;
        tag.setFamilies({QStringLiteral("Inter"), QStringLiteral("Microsoft YaHei UI")});
        tag.setPixelSize(23);
        tag.setWeight(QFont::Normal);
        tag.setLetterSpacing(QFont::AbsoluteSpacing, -0.2);
        p.setFont(tag);
        p.setPen(ink);
        p.drawText(QRect(left, 234, width() - left - 36, 66),
                   Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop,
                   QStringLiteral("局域网里的私密对话。"));

        QFont body;
        body.setFamilies({QStringLiteral("Inter"), QStringLiteral("Microsoft YaHei UI")});
        body.setPixelSize(14);
        body.setWeight(QFont::Normal);
        p.setFont(body);
        p.setPen(muted);
        p.drawText(QRect(left, 308, width() - left - 48, 66),
                   Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop,
                   QStringLiteral("消息与文件端到端加密，只在本机与可信设备之间流动。同一局域网内自动发现中继服务器，不依赖公网账号。"));

        struct Row {
            const char* title;
            const char* caption;
        };
        const Row rows[] = {
            {"端到端加密", "X3DH · Double Ratchet · Sender Keys"},
            {"局域网直连", "自动发现中继，离线密文补发"},
            {"本地数据存储", "按账号隔离，敏感字段加密落盘"},
        };
        int y = 404;
        for (const auto& row : rows) {
            QFont rf;
            rf.setFamilies({QStringLiteral("Inter"), QStringLiteral("Microsoft YaHei UI")});
            rf.setPixelSize(15);
            rf.setWeight(QFont::DemiBold);
            p.setFont(rf);
            p.setPen(ink);
            p.drawText(QRect(left, y, width() - left - 36, 22), Qt::AlignLeft | Qt::AlignVCenter,
                       QString::fromUtf8(row.title));
            QFont cf;
            cf.setFamilies({QStringLiteral("Inter"), QStringLiteral("Microsoft YaHei UI")});
            cf.setPixelSize(12);
            p.setFont(cf);
            p.setPen(muted);
            p.drawText(QRect(left, y + 22, width() - left - 36, 18),
                       Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8(row.caption));
            p.setPen(QPen(line, 1));
            p.drawLine(left, y + 48, width() - 52, y + 48);
            y += 62;
        }

        QFont fine;
        fine.setFamilies({QStringLiteral("Inter"), QStringLiteral("Microsoft YaHei UI")});
        fine.setPixelSize(11);
        p.setFont(fine);
        p.setPen(muted);
        p.drawText(QRect(left, height() - 44, width() - 80, 18), Qt::AlignLeft | Qt::AlignVCenter,
                   QStringLiteral("LAN WECHAT 0.1.0 · 本地优先"));

        // Explicit hairline split between the brand and form panels; both
        // themes need a visible boundary because their surface tokens differ.
        p.setPen(QPen(line, 1));
        p.drawLine(width() - 1, 1, width() - 1, height() - 1);
    }
};

LoginWindow::LoginWindow(ipc::IpcClient* ipc, QWidget* parent) : QWidget(parent), ipc_(ipc) {
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setFixedSize(960, 668);
    setWindowIcon(appLogoIcon());
    buildUi();
}

void LoginWindow::buildUi() {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(12, 12, 12, 12);
    auto* card = new QWidget(this);
    card->setObjectName(QStringLiteral("LoginCard"));
    card->setAttribute(Qt::WA_StyledBackground, true);
    auto* cardLay = new QHBoxLayout(card);
    cardLay->setContentsMargins(0, 0, 0, 0);
    cardLay->setSpacing(0);
    cardLay->addWidget(new BrandPanel(card));
    cardLay->addWidget(buildFormPanel(), 1);
    outer->addWidget(card);
}

QWidget* LoginWindow::buildFormPanel() {
    auto* panel = new QWidget(this);
    panel->setObjectName(QStringLiteral("FormPanel"));
    panel->setAttribute(Qt::WA_StyledBackground, true);
    auto* root = new QVBoxLayout(panel);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* top = new QHBoxLayout();
    top->setContentsMargins(0, 6, 8, 0);
    top->addStretch(1);
    auto* themeBtn = new QToolButton(panel);
    themeBtn->setObjectName(QStringLiteral("ThemeToggleBtn"));
    themeBtn->setFixedSize(36, 36);
    themeBtn->setIconSize(QSize(18, 18));
    themeBtn->setCursor(Qt::PointingHandCursor);
    connect(themeBtn, &QToolButton::clicked, this, [] { ThemeManager::instance().toggle(); });
    top->addWidget(themeBtn);
    auto* minBtn = new QToolButton(panel);
    minBtn->setFixedSize(36, 36);
    minBtn->setIconSize(QSize(16, 16));
    minBtn->setCursor(Qt::PointingHandCursor);
    minBtn->setToolTip(QStringLiteral("最小化"));
    connect(minBtn, &QToolButton::clicked, this, &QWidget::showMinimized);
    top->addWidget(minBtn);
    auto* closeBtn = new QToolButton(panel);
    closeBtn->setFixedSize(36, 36);
    closeBtn->setIconSize(QSize(16, 16));
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setToolTip(QStringLiteral("关闭"));
    connect(closeBtn, &QToolButton::clicked, this, &QWidget::close);
    top->addWidget(closeBtn);
    root->addLayout(top);

    auto refreshChrome = [this, themeBtn, minBtn, closeBtn]() {
        const auto& t = ThemeManager::instance().theme();
        // Light mode shows the moon (switch to dark); dark mode shows the sun.
        themeBtn->setIcon(makeIcon(t.dark ? Icon::Sun : Icon::Moon,
                                  t.dark ? QColor("#2997FF") : t.accent, 18));
        themeBtn->setToolTip(t.dark ? QStringLiteral("切换到浅色模式")
                                    : QStringLiteral("切换到深色模式"));
        minBtn->setIcon(makeIcon(Icon::Minus, t.subText, 16));
        closeBtn->setIcon(makeIcon(Icon::Close, t.subText, 16));
    };
    refreshChrome();

    auto* center = new QWidget(panel);
    center->setObjectName(QStringLiteral("LoginCenter"));
    auto* form = new QVBoxLayout(center);
    form->setContentsMargins(64, 6, 64, 26);
    form->setSpacing(0);

    titleLabel_ = new QLabel(QStringLiteral("登录"), center);
    titleLabel_->setObjectName(QStringLiteral("LoginTitle"));
    titleLabel_->setStyleSheet(
        QStringLiteral("font-size:34px; font-weight:600; letter-spacing:-0.4px;"));
    form->addWidget(titleLabel_);
    subLabel_ = new QLabel(QStringLiteral("使用本机账号连接局域网服务器"), center);
    subLabel_->setObjectName(QStringLiteral("Sub"));
    form->addSpacing(6);
    form->addWidget(subLabel_);
    form->addSpacing(20);

    discoveryLabel_ = new QLabel(QStringLiteral("正在搜索局域网服务器…"), center);
    discoveryLabel_->setObjectName(QStringLiteral("Hint"));
    discoveryLabel_->setWordWrap(true);
    form->addWidget(discoveryLabel_);
    form->addSpacing(18);

    auto makeFieldLabel = [&](const QString& text) {
        auto* l = new QLabel(text, center);
        l->setObjectName(QStringLiteral("FieldLabel"));
        l->setStyleSheet(QStringLiteral("font-size:12px; font-weight:600;"));
        return l;
    };

    form->addWidget(makeFieldLabel(QStringLiteral("账号")));
    form->addSpacing(6);
    idEdit_ = new QLineEdit(center);
    idEdit_->setObjectName(QStringLiteral("FormInput"));
    idEdit_->setMinimumHeight(44);
    idEdit_->setPlaceholderText(QStringLiteral("用户 ID，2-32 位字母/数字/._-"));
    form->addWidget(idEdit_);
    form->addSpacing(12);

    passwordLabel_ = makeFieldLabel(QStringLiteral("密码"));
    form->addWidget(passwordLabel_);
    form->addSpacing(6);
    passwordEdit_ = new QLineEdit(center);
    passwordEdit_->setObjectName(QStringLiteral("FormInput"));
    passwordEdit_->setMinimumHeight(44);
    passwordEdit_->setEchoMode(QLineEdit::Password);
    passwordEdit_->setPlaceholderText(QStringLiteral("输入本机登录密码"));
    form->addWidget(passwordEdit_);
    form->addSpacing(12);

    confirmLabel_ = makeFieldLabel(QStringLiteral("确认密码"));
    form->addWidget(confirmLabel_);
    form->addSpacing(6);
    confirmEdit_ = new QLineEdit(center);
    confirmEdit_->setObjectName(QStringLiteral("FormInput"));
    confirmEdit_->setMinimumHeight(44);
    confirmEdit_->setEchoMode(QLineEdit::Password);
    confirmEdit_->setPlaceholderText(QStringLiteral("再次输入密码"));
    form->addWidget(confirmEdit_);
    form->addSpacing(12);

    nickLabel_ = makeFieldLabel(QStringLiteral("昵称"));
    form->addWidget(nickLabel_);
    form->addSpacing(6);
    nickEdit_ = new QLineEdit(center);
    nickEdit_->setObjectName(QStringLiteral("FormInput"));
    nickEdit_->setMinimumHeight(44);
    nickEdit_->setPlaceholderText(QStringLiteral("显示给联系人的昵称"));
    form->addWidget(nickEdit_);
    form->addSpacing(16);

    errorLabel_ = new QLabel(center);
    errorLabel_->setStyleSheet(QStringLiteral("color:#D70015; font-size:12px;"));
    errorLabel_->setWordWrap(true);
    errorLabel_->hide();
    form->addWidget(errorLabel_);
    form->addSpacing(8);

    primaryBtn_ = new QPushButton(QStringLiteral("登录"), center);
    primaryBtn_->setObjectName(QStringLiteral("Primary"));
    primaryBtn_->setMinimumHeight(46);
    primaryBtn_->setCursor(Qt::PointingHandCursor);
    form->addWidget(primaryBtn_);
    form->addSpacing(12);
    switchBtn_ = new QPushButton(QStringLiteral("创建新账号"), center);
    switchBtn_->setObjectName(QStringLiteral("Link"));
    switchBtn_->setCursor(Qt::PointingHandCursor);
    form->addWidget(switchBtn_, 0, Qt::AlignHCenter);
    form->addStretch(1);

    auto* footer = new QLabel(QStringLiteral("消息记录仅保存在本地设备"), center);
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
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this, refreshChrome]() {
        refreshChrome();
        update();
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
        const ipc::ServerInfo* picked = nullptr;
        QString pickedHost;
        for (const auto& s : list->servers) {
            QString host = QString::fromStdString(s.host).trimmed();
            if (host.startsWith('[') && host.endsWith(']')) host = host.mid(1, host.size() - 2);
            if (host.isEmpty() || host.contains(':')) continue;
            QHostAddress ha(host);
            if (ha.protocol() == QAbstractSocket::IPv6Protocol) continue;
            picked = &s;
            pickedHost = host;
            break;
        }
        if (!picked) {
            if (!selectedAddr_.isEmpty()) {
                discoveryLabel_->setText(
                    QStringLiteral("未发现 IPv4 局域网广播，继续使用已保存服务器：%1").arg(selectedAddr_));
            } else {
                discoveryLabel_->setText(QStringLiteral("未找到 IPv4 局域网服务器"));
                if (!quiet) showServerDialog();
            }
            runWaiters();
            return;
        }
        selectedName_ = QString::fromStdString(picked->name.empty() ? picked->host : picked->name);
        selectedAddr_ = QStringLiteral("%1:%2").arg(pickedHost).arg(picked->port);
        selectedFp_ =
            QString::fromStdString(picked->fp_full.empty() ? picked->fp_prefix : picked->fp_full);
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
        QLabel { color:#1D1D1F; font-size:14px; }
        QLabel#Hint { color:#7A7A7A; font-size:12px; }
        QLineEdit { background:#FFFFFF; border:1px solid #D2D2D7;
            border-radius:22px; padding:9px 16px; min-height:24px; color:#1D1D1F; font-size:14px; }
        QLineEdit:focus { border-color:#0066CC; }
        QPushButton { background:#FAFAFC; border:1px solid #E0E0E0; border-radius:18px;
            padding:8px 18px; color:#333333; font-size:13px; font-weight:600; }
        QPushButton:hover { background:#EBEBED; }
        QPushButton#Primary { background:#0066CC; color:#FFFFFF; border-color:#0066CC; }
        QPushButton#Primary:hover { background:#0071E3; }
    )"));
    auto* v = new QVBoxLayout(&dialog);
    v->setContentsMargins(26, 22, 26, 22);
    v->setSpacing(10);
    auto* title = new QLabel(QStringLiteral("没有找到局域网服务器"), &dialog);
    title->setStyleSheet(QStringLiteral("font-size:21px; font-weight:600; letter-spacing:0.2px;"));
    v->addWidget(title);
    auto* hint = new QLabel(
        QStringLiteral("请确认服务器已启动并与本机在同一局域网。仅支持 IPv4 地址（例如 192.168.1.10:8443）。"),
        &dialog);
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
    connect(use, &QPushButton::clicked, &dialog, [this, &dialog, addr, status]() {
        QString text = addr->text().trimmed();
        for (const auto& prefix : {QStringLiteral("wss://"), QStringLiteral("https://"), QStringLiteral("http://")}) {
            if (text.startsWith(prefix, Qt::CaseInsensitive)) {
                text = text.mid(prefix.size());
                break;
            }
        }
        while (text.endsWith('/')) text.chop(1);
        if (text.isEmpty()) {
            addr->setFocus();
            return;
        }
        if (text.contains('[') || text.contains(']') || text.count(':') > 1) {
            status->setStyleSheet(QStringLiteral("color:#D70015;"));
            status->setText(QStringLiteral("仅支持 IPv4 地址（不支持 IPv6），格式例如 192.168.1.10:8443"));
            addr->setFocus();
            return;
        }
        const int colon = text.lastIndexOf(':');
        if (colon <= 0 || colon == text.size() - 1) {
            status->setStyleSheet(QStringLiteral("color:#D70015;"));
            status->setText(QStringLiteral("请输入完整的 IPv4:端口，例如 192.168.1.10:8443"));
            addr->setFocus();
            return;
        }
        const QString host = text.left(colon).trimmed();
        bool portOk = false;
        const int port = text.mid(colon + 1).toInt(&portOk);
        if (!portOk || port <= 0 || port > 65535) {
            status->setStyleSheet(QStringLiteral("color:#D70015;"));
            status->setText(QStringLiteral("端口号无效（1–65535）"));
            addr->setFocus();
            return;
        }
        QHostAddress ha(host);
        if (ha.protocol() == QAbstractSocket::IPv6Protocol) {
            status->setStyleSheet(QStringLiteral("color:#D70015;"));
            status->setText(QStringLiteral("仅支持 IPv4 地址，不支持 IPv6"));
            addr->setFocus();
            return;
        }
        selectedAddr_ = QStringLiteral("%1:%2").arg(host).arg(port);
        selectedFp_.clear();
        selectedName_ = QStringLiteral("手动服务器");
        dialog.accept();
    });
    dialog.exec();
    serverDialogOpen_ = false;
}

void LoginWindow::updateMode() {
    titleLabel_->setText(registerMode_ ? QStringLiteral("创建账号") : QStringLiteral("登录"));
    subLabel_->setText(registerMode_ ? QStringLiteral("账号资料将保存在本机")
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
