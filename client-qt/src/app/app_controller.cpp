#include "app_controller.hpp"

#include "app_util.hpp"
#include "icon_renderer.hpp"
#include "ocr_engine.hpp"
#include "providers.hpp"

#include <QMetaObject>
#include <QRegion>
#include <QThread>

#include <QClipboard>
#include <algorithm>
#include <QAction>
#include <QMenu>
#include <QCoreApplication>
#include <QCursor>
#include <QPainter>
#include <QPainterPath>
#include <cmath>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHostAddress>
#include <QImageReader>
#include <QKeyEvent>
#include <QMimeData>
#include <QScreen>
#include <QStandardPaths>
#include <QUrl>
#include <QWindow>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSet>
#include <cstdio>

#ifdef LANWECHAT_HAS_PRINTSUPPORT
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPrinter>
#include <QPrinterInfo>
#endif

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace ipc = lanwechat::ipc;

namespace lw {

using ipc::AppRequest;
using ipc::AppResponse;
using ipc::Attachment;
using ipc::Contact;
using ipc::Conversation;
using ipc::Group;
using ipc::Message;

static QString qs(const std::string& v) { return QString::fromStdString(v); }
static std::string ss(const QString& v) { return v.toStdString(); }

static bool isImageSuffix(const QString& path) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    return QStringList{"png", "jpg", "jpeg", "gif", "webp", "bmp"}.contains(suffix);
}

static QString sanitizeFileName(const QString& name) {
    QString n = name;
    for (auto& ch : n) {
        if (ch.unicode() < 32 || QStringLiteral("/\\:*?\"<>|").contains(ch)) ch = '_';
    }
    return n.isEmpty() ? QStringLiteral("file") : n;
}

AppController::AppController(ipc::IpcClient* ipc, ThemeBridge* theme, QObject* parent)
    : QObject(parent), ipc_(ipc), theme_(theme) {
    conversations_ = new ConversationModel(this);
    messages_ = new MessageModel(this);
    contacts_ = new ContactModel(this);
    files_ = new AttachmentModel(this);
    chatFiles_ = new AttachmentModel(this);

    connect(ipc_, &ipc::IpcClient::authenticated, this, &AppController::onAuthenticated);
    connect(ipc_, &ipc::IpcClient::eventReceived, this, &AppController::onCoreEvent);
    connect(ipc_, &ipc::IpcClient::errorReceived, this, &AppController::onIpcError);
    connect(ipc_, &ipc::IpcClient::disconnected, this, &AppController::onDisconnected);
    connect(theme_, &ThemeBridge::themeChanged, this, &AppController::onThemeChanged);

    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        tray_ = new QSystemTrayIcon(appLogoIcon(), this);
        tray_->setToolTip(QStringLiteral("邻犀"));
        trayBlinkTimer_ = new QTimer(this);
        trayBlinkTimer_->setInterval(550);
        connect(trayBlinkTimer_, &QTimer::timeout, this, [this]() {
            if (!tray_) return;
            trayBlinkOn_ = !trayBlinkOn_;
            tray_->setIcon(trayBlinkOn_ ? unreadTrayIcon() : appLogoIcon());
        });
        auto* trayMenu = new QMenu();
        connect(qApp, &QCoreApplication::aboutToQuit, trayMenu, &QObject::deleteLater);
        QAction* showAction = trayMenu->addAction(QStringLiteral("显示主窗口"));
        trayMenu->addSeparator();
        QAction* quitAction = trayMenu->addAction(QStringLiteral("退出"));
        tray_->setContextMenu(trayMenu);
        connect(showAction, &QAction::triggered, this, [this]() {
            emit activateWindowRequested();
            stopTaskbarFlash();
        });
        connect(quitAction, &QAction::triggered, this, [this]() { quitApp(); });
        connect(tray_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
            if (r == QSystemTrayIcon::Trigger || r == QSystemTrayIcon::DoubleClick) {
                emit activateWindowRequested();
                if (!lastNotifyConvId_.isEmpty() && conversations_->totalUnread() > 0)
                    emit openConversationRequested(lastNotifyConvId_, QString());
            }
        });
        connect(tray_, &QSystemTrayIcon::messageClicked, this, [this]() {
            emit activateWindowRequested();
            if (!lastNotifyConvId_.isEmpty())
                emit openConversationRequested(lastNotifyConvId_, QString());
        });
        tray_->show();
    }
    lastAvatarRevision_ = avatarRevision();
}

void AppController::start() {
    ipc_->startAndConnect();
}

void AppController::setWindowActive(bool active) {
    if (windowActive_ == active) return;
    windowActive_ = active;
    emit windowActiveChanged();
    if (active) {
        stopTaskbarFlash();
        if (loggedIn_ && !currentConvId_.isEmpty()) {
            const Conversation* c = conversations_->find(currentConvId_);
            if (c && c->unread_count > 0) markConversationRead(currentConvId_);
        }
    }
}

// ---------------- platform / window ----------------

void AppController::attachWindow(QObject* window) {
    auto* w = qobject_cast<QQuickWindow*>(window);
    if (!w) return;
    window_ = w;
    w->setIcon(appLogoIcon());
    setWindowActive(w->isActive());
    connect(w, &QWindow::activeChanged, this,
            [this]() { setWindowActive(window_ && window_->isActive()); });
    connect(w, &QWindow::widthChanged, this, [this]() { updateWindowMask(); });
    connect(w, &QWindow::heightChanged, this, [this]() { updateWindowMask(); });
    connect(w, &QWindow::visibilityChanged, this, [this]() { updateWindowMask(); });
    if (qApp) {
        qApp->removeEventFilter(this);
        qApp->installEventFilter(this);
    }
    connect(w, &QQuickWindow::activeFocusItemChanged, this, [this, w]() {
        QQuickItem* fi = w->activeFocusItem();
        if (keyFilterItem_ && keyFilterItem_ != fi) keyFilterItem_->removeEventFilter(this);
        if (fi) {
            fi->installEventFilter(this);
            keyFilterItem_ = fi;
        } else {
            keyFilterItem_.clear();
        }
    });
    updateWindowMask();
}

bool AppController::eventFilter(QObject* watched, QEvent* event) {
    const bool isChatInput = watched && watched->objectName() == QLatin1String("chatInput");
    const bool isWindowKey = qobject_cast<QWindow*>(watched) != nullptr && event->type() == QEvent::KeyPress;
    if (loggedIn_ && enterSends_ && !currentConvId_.isEmpty()) {
        auto focusIsChat = [this]() {
            QQuickItem* fi = window_ ? window_->activeFocusItem() : nullptr;
            return fi && fi->objectName() == QLatin1String("chatInput");
        };
        if (event->type() == QEvent::KeyPress && (isChatInput || isWindowKey)) {
            auto* ke = static_cast<QKeyEvent*>(event);
            if ((ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) &&
                !(ke->modifiers() & Qt::ShiftModifier) &&
                !(ke->modifiers() & Qt::ControlModifier) &&
                !(ke->modifiers() & Qt::AltModifier) &&
                (isChatInput || focusIsChat())) {
                QObject* focusObj = isChatInput ? watched : (window_ ? window_->activeFocusItem() : nullptr);
                if (focusObj && !focusObj->property("preeditText").toString().isEmpty()) {
                    return QObject::eventFilter(watched, event);
                }
                emit sendFromComposerRequested();
                return true;
            }
        } else if (isChatInput && event->type() == QEvent::InputMethod) {
            // Some IME paths commit a line break through QInputMethodEvent.
            auto* ime = static_cast<QInputMethodEvent*>(event);
            const QString commit = ime->commitString();
            if ((commit.contains(QLatin1Char('\n')) || commit.contains(QLatin1Char('\r'))) &&
                !(QGuiApplication::keyboardModifiers() & Qt::ShiftModifier)) {
                emit sendFromComposerRequested();
                return true;
            }
        }
    }
    return QObject::eventFilter(watched, event);
}

void AppController::updateWindowMask() {
    if (!window_) return;
#ifdef Q_OS_WIN
    const bool maximized = window_->visibility() == QWindow::Maximized ||
                           window_->visibility() == QWindow::FullScreen;
    if (!maximized && theme_->roundedWindow()) {
        const int r = theme_->windowRadius();
        const int w = window_->width();
        const int h = window_->height();
        QRegion region;
        // Build a rounded-rectangle mask from horizontal spans.
        for (int y = 0; y < h; ++y) {
            int inset = 0;
            if (y < r) {
                const double dy = r - y - 0.5;
                inset = int(r - std::sqrt(std::max(0.0, double(r) * r - dy * dy)));
            } else if (y >= h - r) {
                const double dy = y - (h - r) + 0.5;
                inset = int(r - std::sqrt(std::max(0.0, double(r) * r - dy * dy)));
            }
            region += QRect(inset, y, w - inset * 2, 1);
        }
        window_->setMask(region);
    } else {
        window_->setMask(QRegion());
    }
#else
    // Linux: square corners, no window shape/transparency needed.
    window_->setMask(QRegion());
#endif
}

void AppController::setAlwaysOnTop(bool on) {
    alwaysOnTop_ = on;
    if (window_) {
        Qt::WindowFlags flags = window_->flags();
        if (on) flags |= Qt::WindowStaysOnTopHint;
        else flags &= ~Qt::WindowStaysOnTopHint;
        window_->setFlags(flags);
        window_->show();
        window_->raise();
    }
    emit alwaysOnTopChanged();
}

void AppController::toggleMaximize() {
    if (!window_) return;
    if (window_->visibility() == QWindow::Maximized) window_->showNormal();
    else window_->showMaximized();
}

void AppController::minimizeWindow() {
    if (window_) window_->showMinimized();
}

void AppController::quitApp() {
    if (quitting_) return;
    quitting_ = true;
    emit quittingChanged();
    if (tray_) tray_->hide();
    if (ipc_) ipc_->requestShutdown(QStringLiteral("ui_quit"));
    QTimer::singleShot(120, qApp, &QCoreApplication::quit);
}

QString AppController::fileUrl(const QString& path) const {
    if (path.isEmpty()) return {};
    if (path.startsWith(QStringLiteral("file:"), Qt::CaseInsensitive) ||
        path.startsWith(QStringLiteral("qrc:")))
        return path;
    return QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()).toString();
}

QString AppController::defaultSaveUrl(const QString& fileName) const {
    QString clean = QFileInfo(fileName.trimmed()).fileName();
    if (clean.isEmpty()) clean = QStringLiteral("file");
    QString base = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (base.isEmpty()) base = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (base.isEmpty()) base = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    if (base.isEmpty()) base = QDir::homePath();
    return QUrl::fromLocalFile(QDir(base).filePath(clean)).toString();
}

QString AppController::localPath(const QString& urlOrPath) const {
    if (urlOrPath.trimmed().isEmpty()) return {};
    if (urlOrPath.startsWith(QStringLiteral("file:"), Qt::CaseInsensitive))
        return QUrl(urlOrPath).toLocalFile();
    return urlOrPath;
}

QString AppController::avatarRevision() const {
    const int n = theme_->revision() + AvatarStore::instance().generation();
    return QString(theme_->dark() ? QLatin1Char('d') : QLatin1Char('l')) + QString::number(n);
}

void AppController::updateAvatarRevision() {
    const QString rev = avatarRevision();
    if (rev == lastAvatarRevision_) return;
    lastAvatarRevision_ = rev;
    emit avatarRevisionChanged();
}

QString AppController::avatarUrl(const QString& key, bool group) const {
    const QString kind = key.startsWith(QStringLiteral("preset:")) ? QStringLiteral("spec")
                                                                    : (group ? QStringLiteral("group")
                                                                             : QStringLiteral("user"));
    return QStringLiteral("image://avatar/%1/%2/%3").arg(avatarRevision(), kind, key);
}

QString AppController::iconUrl(const QString& name, const QString& colorHex) const {
    QString c = colorHex;
    if (c.startsWith(QLatin1Char('#'))) c = c.mid(1);
    return QStringLiteral("image://icon/%1/%2").arg(name, c);
}

bool AppController::trayAvailable() const { return tray_ != nullptr; }

// ---------------- login ----------------

void AppController::setScreen(const QString& screen) {
    if (screen_ == screen) return;
    screen_ = screen;
    emit screenChanged();
}

void AppController::setLoginError(const QString& error) {
    loginError_ = error;
    emit loginStateChanged();
}

void AppController::onAuthenticated(const QString&) {
    coreReady_ = true;
    emit coreReadyChanged();
    if (loggedIn_ && screen_ == QStringLiteral("main")) {
        loadAll();
        return;
    }
    splashStatus_ = QStringLiteral("正在读取账号…");
    emit splashStatusChanged();
    AppRequest req;
    req.kind = AppRequest::Kind::GetAppState;
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) {
            loginError_ = QStringLiteral("读取账号失败：") + qs(r.error);
            setScreen(QStringLiteral("login"));
            emit loginStateChanged();
            return;
        }
        const auto* st = std::get_if<ipc::AppState>(&r.result);
        if (!st) {
            setScreen(QStringLiteral("login"));
            return;
        }
        prepareLoginFromState(*st);
    });
}

void AppController::prepareLoginFromState(const ipc::AppState& st) {
    accountExists_ = st.account_exists;
    passwordSet_ = st.password_set;
    myId_ = qs(st.user_id);
    myNick_ = qs(st.nickname);
    myAvatar_ = qs(st.avatar);
    serverAddr_ = qs(st.server_addr);
    serverFp_ = qs(st.server_fingerprint);
    enterSends_ = st.enter_sends;
    if (!st.theme.empty()) theme_->setTheme(qs(st.theme));
    if (!myId_.isEmpty()) {
        AvatarStore::instance().setUser(myId_, myAvatar_, myNick_.isEmpty() ? myId_ : myNick_);
        updateAvatarRevision();
    }
    selectedAddr_ = serverAddr_;
    selectedFp_ = serverFp_;
    selectedName_.clear();
    if (!selectedAddr_.isEmpty()) {
        discoveryStatus_ =
            QStringLiteral("使用已保存的服务器：%1，正在搜索局域网…").arg(selectedAddr_);
    } else {
        discoveryStatus_ = QStringLiteral("正在搜索局域网服务器…");
    }
    loggedIn_ = false;
    emit loggedInChanged();
    emit profileChanged();
    setScreen(QStringLiteral("login"));
    emit loginStateChanged();
    QTimer::singleShot(120, this, &AppController::discoverServers);
}

void AppController::discoverServers() {
    if (discovering_) return;
    discovering_ = true;
    discoveryStatus_ = QStringLiteral("正在搜索局域网服务器…");
    emit loginStateChanged();
    const uint64_t seq = ++discoverSeq_;
    AppRequest req;
    req.kind = AppRequest::Kind::DiscoverServers;
    req.number1 = 1600;
    ipc_->request(req, [this, seq](const AppResponse& r) {
        if (seq != discoverSeq_) return;
        discovering_ = false;
        discoveredServers_.clear();
        if (!r.ok) {
            discoveryStatus_ = QStringLiteral("搜索失败：") + qs(r.error);
            emit loginStateChanged();
            if (selectedAddr_.isEmpty()) emit serverDialogRequested();
            return;
        }
        const auto* list = std::get_if<ipc::ServerList>(&r.result);
        bool picked = false;
        if (list) {
            for (const auto& s : list->servers) {
                QString host = qs(s.host).trimmed();
                if (host.startsWith('[') && host.endsWith(']')) host = host.mid(1, host.size() - 2);
                if (host.isEmpty() || host.contains(':')) continue;
                // Only IPv4 is supported by the endpoint parser.
                const QStringList octets = host.split('.');
                if (octets.size() != 4) continue;
                bool okOct = true;
                for (const auto& o : octets) {
                    bool ok = false;
                    const int v = o.toInt(&ok);
                    if (!ok || v < 0 || v > 255) okOct = false;
                }
                if (!okOct) continue;
                const QString addr = QStringLiteral("%1:%2").arg(host).arg(s.port);
                const QString fp = qs(s.fp_full.empty() ? s.fp_prefix : s.fp_full);
                discoveredServers_.append(QVariantMap{
                    {QStringLiteral("name"), qs(s.name.empty() ? s.host : s.name)},
                    {QStringLiteral("addr"), addr},
                    {QStringLiteral("fp"), fp}});
                if (!picked) {
                    picked = true;
                    selectedName_ = qs(s.name.empty() ? s.host : s.name);
                    selectedAddr_ = addr;
                    selectedFp_ = fp;
                }
            }
        }
        if (!discoveredServers_.isEmpty() && picked) {
            discoveryStatus_ =
                QStringLiteral("已发现服务器：%1 · %2").arg(selectedName_, selectedAddr_);
        } else if (!selectedAddr_.isEmpty()) {
            discoveryStatus_ =
                QStringLiteral("未发现局域网广播，继续使用已保存服务器：%1").arg(selectedAddr_);
        } else {
            discoveryStatus_ = (list && !list->servers.empty())
                                   ? QStringLiteral("未找到 IPv4 局域网服务器")
                                   : QStringLiteral("未找到局域网服务器");
        }
        emit loginStateChanged();
        if (selectedAddr_.isEmpty()) emit serverDialogRequested();
    });
}

void AppController::setServerManual(const QString& addr) {
    QString text = addr.trimmed();
    for (const auto& prefix : {QStringLiteral("wss://"), QStringLiteral("https://"),
                               QStringLiteral("http://")}) {
        if (text.startsWith(prefix, Qt::CaseInsensitive)) {
            text = text.mid(prefix.size());
            break;
        }
    }
    while (text.endsWith('/')) text.chop(1);
    if (text.isEmpty() || text.contains('[') || text.contains(']') || text.count(':') != 1) {
        setLoginError(QStringLiteral("仅支持 IPv4 地址，格式例如 192.168.1.10:8443"));
        return;
    }
    const QStringList parts = text.split(':');
    bool okPort = false;
    const int port = parts.at(1).toInt(&okPort);
    QHostAddress ipv4;
    if (!ipv4.setAddress(parts.at(0).trimmed()) || ipv4.protocol() != QAbstractSocket::IPv4Protocol) {
        setLoginError(QStringLiteral("仅支持有效的 IPv4 地址，例如 192.168.1.10:8443"));
        return;
    }
    if (!okPort || port <= 0 || port > 65535) {
        setLoginError(QStringLiteral("服务器端口不正确（1-65535），例如 192.168.1.10:8443"));
        return;
    }
    selectedAddr_ = ipv4.toString() + QLatin1Char(':') + QString::number(port);
    selectedFp_.clear();
    selectedName_.clear();
    discoveryStatus_ = QStringLiteral("已选择手动服务器：%1").arg(selectedAddr_);
    loginError_.clear();
    emit loginStateChanged();
}

void AppController::clearLoginError() {
    if (loginError_.isEmpty()) return;
    loginError_.clear();
    emit loginStateChanged();
}

void AppController::submitLogin(const QString& userId, const QString& password) {
    if (loginBusy_) return;
    const QString uid = userId.trimmed();
    loginError_.clear();
    QRegularExpression re(QStringLiteral("^[A-Za-z0-9_.-]{2,32}$"));
    if (!re.match(uid).hasMatch()) {
        setLoginError(QStringLiteral("用户 ID 需为 2-32 位字母、数字、下划线、点或短横线"));
        return;
    }
    if (password.size() < 6) {
        setLoginError(QStringLiteral("请输入本机登录密码（至少 6 位）"));
        return;
    }
    if (selectedAddr_.isEmpty()) {
        setLoginError(QStringLiteral("尚未找到服务器，请稍候或手动输入服务器地址"));
        discoverServers();
        return;
    }
    loginBusy_ = true;
    emit loginStateChanged();
    AppRequest setReq;
    setReq.kind = AppRequest::Kind::SetServer;
    setReq.text1 = ss(selectedAddr_);
    setReq.text2 = ss(selectedFp_);
    ipc_->request(setReq, [this, uid, password](const AppResponse& r) {
        if (!r.ok) {
            loginBusy_ = false;
            loginError_ = QStringLiteral("连接失败：") + qs(r.error);
            emit loginStateChanged();
            return;
        }
        AppRequest login;
        login.kind = AppRequest::Kind::Login;
        login.text1 = ss(uid);
        login.text2 = ss(password);
        ipc_->request(login, [this, uid](const AppResponse& rr) {
            loginBusy_ = false;
            if (!rr.ok) {
                loginError_ = QStringLiteral("登录失败：") + qs(rr.error);
                emit loginStateChanged();
                return;
            }
            QString actual = uid;
            if (const auto* acc = std::get_if<ipc::Account>(&rr.result)) actual = qs(acc->user_id);
            enterMain(actual);
        });
    });
}

void AppController::submitRegister(const QString& userId, const QString& nickname,
                                   const QString& password, const QString& confirm) {
    if (loginBusy_) return;
    const QString uid = userId.trimmed();
    const QString nick = nickname.trimmed();
    loginError_.clear();
    QRegularExpression re(QStringLiteral("^[A-Za-z0-9_.-]{2,32}$"));
    if (!re.match(uid).hasMatch()) {
        setLoginError(QStringLiteral("用户 ID 需为 2-32 位字母、数字、下划线、点或短横线"));
        return;
    }
    if (password.size() < 6) {
        setLoginError(QStringLiteral("密码至少 6 位"));
        return;
    }
    if (nick.isEmpty()) {
        setLoginError(QStringLiteral("请填写昵称"));
        return;
    }
    if (password != confirm) {
        setLoginError(QStringLiteral("两次输入的密码不一致"));
        return;
    }
    if (selectedAddr_.isEmpty()) {
        setLoginError(QStringLiteral("尚未找到服务器，请稍候或手动输入服务器地址"));
        discoverServers();
        return;
    }
    loginBusy_ = true;
    emit loginStateChanged();
    AppRequest setReq;
    setReq.kind = AppRequest::Kind::SetServer;
    setReq.text1 = ss(selectedAddr_);
    setReq.text2 = ss(selectedFp_);
    ipc_->request(setReq, [this, uid, nick, password](const AppResponse& r) {
        if (!r.ok) {
            loginBusy_ = false;
            loginError_ = QStringLiteral("连接失败：") + qs(r.error);
            emit loginStateChanged();
            return;
        }
        AppRequest reg;
        reg.kind = AppRequest::Kind::RegisterAccount;
        reg.text1 = ss(uid);
        reg.text2 = ss(nick);
        reg.text3 = ss(selectedAddr_);
        reg.text4 = ss(selectedFp_);
        reg.text5 = ss(password);
        ipc_->request(reg, [this, uid](const AppResponse& rr) {
            loginBusy_ = false;
            if (!rr.ok) {
                loginError_ = QStringLiteral("创建失败：") + qs(rr.error);
                emit loginStateChanged();
                return;
            }
            QString actual = uid;
            if (const auto* acc = std::get_if<ipc::Account>(&rr.result)) {
                actual = qs(acc->user_id);
                myNick_ = qs(acc->nickname);
                myAvatar_ = qs(acc->avatar);
            }
            enterMain(actual);
        });
    });
}

void AppController::enterMain(const QString& uid) {
    myId_ = uid;
    loginBusy_ = false;
    loginError_.clear();
    loggedIn_ = true;
    emit loggedInChanged();
    emit loginStateChanged();

    AppRequest req;
    req.kind = AppRequest::Kind::GetAppState;
    ipc_->request(req, [this](const AppResponse& r) {
        if (r.ok) {
            if (const auto* st = std::get_if<ipc::AppState>(&r.result)) {
                myNick_ = qs(st->nickname);
                myAvatar_ = qs(st->avatar);
                serverAddr_ = qs(st->server_addr);
                serverFp_ = qs(st->server_fingerprint);
                enterSends_ = st->enter_sends;
                if (!st->theme.empty()) theme_->setTheme(qs(st->theme));
                if (!myId_.isEmpty()) {
                    AvatarStore::instance().setUser(myId_, myAvatar_,
                                                    myNick_.isEmpty() ? myId_ : myNick_);
                }
            }
        }
        selectedAddr_ = serverAddr_;
        settingsServer_ = serverAddr_;
        emit profileChanged();
        updateAvatarRevision();
        setScreen(QStringLiteral("main"));
        if (tray_) tray_->show();
        stopTaskbarFlash();
        loadAll();
        updateTrayState();
        QTimer::singleShot(180, this, [this]() { emit focusComposerRequested(); });
    });
}

void AppController::logout() {
    AppRequest req;
    req.kind = AppRequest::Kind::Logout;
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) {
            emit toast(QStringLiteral("退出失败：") + qs(r.error), 1);
            return;
        }
        handleLoggedOut();
    });
}

void AppController::handleLoggedOut() {
    pendingOpenImages_.clear();
    loggedIn_ = false;
    emit loggedInChanged();
    stopTaskbarFlash();
    lastNotifyConvId_.clear();
    currentConvId_.clear();
    currentConvTitle_.clear();
    currentConvSubtitle_.clear();
    currentIsGroup_ = false;
    messages_->clear();
    emit currentConversationChanged();
    emit conversationSwitched(QString());
    selectedAddr_ = serverAddr_;
    selectedFp_ = serverFp_;
    discoveryStatus_ = selectedAddr_.isEmpty()
                           ? QStringLiteral("正在搜索局域网服务器…")
                           : QStringLiteral("使用已保存的服务器：%1，正在搜索局域网…").arg(selectedAddr_);
    loginError_.clear();
    loginBusy_ = false;
    discovering_ = false;
    emit loginStateChanged();
    setScreen(QStringLiteral("login"));
    emit loginShown();
    QTimer::singleShot(120, this, &AppController::discoverServers);
}

void AppController::loadAll() {
    loadConversations();
    loadContacts();
    loadContactGroups();
    loadFiles();
    loadSettings();
    updateConnection(QStringLiteral("Connected"), QString());
}

void AppController::loadConversations() {
    AppRequest req;
    req.kind = AppRequest::Kind::ListConversations;
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) return;
        const auto* list = std::get_if<ipc::ConversationList>(&r.result);
        if (!list) return;
        allConversations_.clear();
        for (const auto& c : list->conversations) {
            allConversations_.push_back(c);
            if (c.conv_type == "group") {
                QStringList members;
                for (const auto& m : c.member_ids) members << qs(m);
                AvatarStore::instance().setGroup(qs(c.conv_id), convTitle(c), members);
            }
        }
        applySessionFilter();
        updateAvatarRevision();
        updateTrayState();
    });
}

void AppController::loadContacts() {
    AppRequest req;
    req.kind = AppRequest::Kind::ListContacts;
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) return;
        const auto* list = std::get_if<ipc::ContactList>(&r.result);
        if (!list) return;
        contactList_.clear();
        onlineMap_.clear();
        for (const auto& c : list->contacts) {
            contactList_.push_back(c);
            const QString uid = qs(c.user_id);
            const QString name = displayNameForContact(qs(c.nickname), qs(c.remark), uid);
            AvatarStore::instance().setUser(uid, qs(c.avatar), name);
            onlineMap_.insert(uid, c.online);
        }
        rebuildContacts();
        updateAvatarRevision();
        if (!selectedContactId_.isEmpty()) selectContact(selectedContactId_);
        applySessionFilter();
        emit contactGroupsChanged();
    });
}

void AppController::loadContactGroups() {
    AppRequest req;
    req.kind = AppRequest::Kind::ListContactGroups;
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) return;
        const auto* list = std::get_if<ipc::ContactGroupList>(&r.result);
        if (!list) return;
        contactGroups_.clear();
        for (const auto& g : list->groups) contactGroups_.push_back(g);
        rebuildContacts();
        emit contactGroupsChanged();
        if (!selectedContactId_.isEmpty()) selectContact(selectedContactId_);
    });
}

void AppController::loadFiles() {
    AppRequest req;
    req.kind = AppRequest::Kind::ListAttachments;
    req.text1.clear();
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) return;
        const auto* list = std::get_if<ipc::AttachmentList>(&r.result);
        if (!list) return;
        allFiles_.clear();
        for (const auto& a : list->attachments) allFiles_.push_back(a);
        rebuildFiles();
    });
}

void AppController::loadSettings() {
    AppRequest req;
    req.kind = AppRequest::Kind::GetSettings;
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) return;
        const auto* st = std::get_if<ipc::Settings>(&r.result);
        if (!st) return;
        enterSends_ = st->enter_sends;
        closeToTray_ = st->close_to_tray;
        notifications_ = st->notifications;
        dataDir_ = qs(st->data_dir);
        if (dataDir_.isEmpty()) dataDir_ = ipc::IpcClient::defaultDataDir();
        settingsServer_ = qs(st->server_addr);
        if (settingsServer_.isEmpty()) settingsServer_ = serverAddr_;
        if (!st->theme.empty()) theme_->setTheme(qs(st->theme));
        emit settingsChanged();
        updateAvatarRevision();
    });
}

void AppController::persistSettings() {
    if (!loggedIn_) return;
    AppRequest req;
    req.kind = AppRequest::Kind::SetSettings;
    req.text1 = ss(theme_->themeSpec());
    req.flag1 = enterSends_;
    req.flag2 = closeToTray_;
    req.flag3 = notifications_;
    ipc_->request(req, [](const AppResponse&) {});
}

void AppController::applyTheme(const QString& name) {
    theme_->setTheme(name);
    persistSettings();
}

void AppController::toggleTheme() {
    theme_->toggle();
    persistSettings();
}

void AppController::applyAccentColor(const QString& id) {
    theme_->setAccent(id);
    persistSettings();
    emit settingsChanged();
}

void AppController::setEnterSends(bool value) {
    if (enterSends_ == value) return;
    enterSends_ = value;
    emit settingsChanged();
    persistSettings();
}

void AppController::setCloseToTray(bool value) {
    if (closeToTray_ == value) return;
    closeToTray_ = value;
    emit settingsChanged();
    persistSettings();
}

void AppController::setNotifications(bool value) {
    if (notifications_ == value) return;
    notifications_ = value;
    emit settingsChanged();
    persistSettings();
}

void AppController::openDataDir() {
    const QString target = dataDir_.isEmpty() ? ipc::IpcClient::defaultDataDir() : dataDir_;
    QDir().mkpath(target);
    QDesktopServices::openUrl(QUrl::fromLocalFile(target));
}

void AppController::applyRestoredIdentity(const QString& uid, const QString& nick,
                                          const QString& avatar) {
    myId_ = uid;
    myNick_ = nick;
    myAvatar_ = avatar;
    accountExists_ = true;
    passwordSet_ = false;
    loginBusy_ = false;
    loginError_.clear();
    loggedIn_ = false;
    emit loggedInChanged();
    if (!myId_.isEmpty()) {
        AvatarStore::instance().setUser(myId_, myAvatar_, myNick_.isEmpty() ? myId_ : myNick_);
        updateAvatarRevision();
    }
    emit profileChanged();
    stopTaskbarFlash();
    currentConvId_.clear();
    currentConvTitle_.clear();
    currentConvSubtitle_.clear();
    currentIsGroup_ = false;
    messages_->clear();
    emit currentConversationChanged();
    emit conversationSwitched(QString());
    selectedAddr_ = serverAddr_.isEmpty() ? selectedAddr_ : serverAddr_;
    selectedFp_ = serverFp_.isEmpty() ? selectedFp_ : serverFp_;
    if (selectedAddr_.isEmpty()) {
        discoveryStatus_ = QStringLiteral("正在搜索局域网服务器…");
    } else {
        discoveryStatus_ = QStringLiteral("使用已保存的服务器：%1").arg(selectedAddr_);
    }
    emit loginStateChanged();
    setScreen(QStringLiteral("login"));
    emit loginShown();
    QTimer::singleShot(120, this, &AppController::discoverServers);
}

void AppController::exportBackup(const QString& passphrase, const QString& url) {
    const QString path = localPath(url);
    if (path.isEmpty()) return;
    if (passphrase.size() < 8) {
        emit toast(QStringLiteral("口令至少 8 位"), 1);
        return;
    }
    AppRequest req;
    req.kind = AppRequest::Kind::ExportBackup;
    req.text1 = ss(passphrase);
    req.text2 = ss(path);
    req.flag1 = false;
    ipc_->request(req, [this, path](const AppResponse& r) {
        emit toast(r.ok ? QStringLiteral("身份密钥备份已导出：") + path
                        : QStringLiteral("导出失败：") + qs(r.error),
                   r.ok ? 0 : 1);
    });
}

void AppController::exportMigrationBackup(const QString& passphrase, const QString& url) {
    const QString path = localPath(url);
    if (path.isEmpty()) return;
    if (passphrase.size() < 8) {
        emit toast(QStringLiteral("备份密码至少 8 位"), 1);
        return;
    }
    AppRequest req;
    req.kind = AppRequest::Kind::ExportBackup;
    req.text1 = ss(passphrase);
    req.text2 = ss(path);
    req.flag1 = true;
    ipc_->request(req, [this, path](const AppResponse& r) {
        emit toast(r.ok ? QStringLiteral("完整迁移备份已导出：") + path
                        : QStringLiteral("导出失败：") + qs(r.error),
                   r.ok ? 0 : 1);
    });
}

void AppController::uploadMigrationBackup(const QString& passphrase, bool overwrite) {
    if (passphrase.size() < 8) {
        emit toast(QStringLiteral("备份密码至少 8 位"), 1);
        return;
    }
    AppRequest req;
    req.kind = AppRequest::Kind::UploadMigrationBackup;
    req.text1 = ss(passphrase);
    req.flag1 = overwrite;
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) emit toast(QStringLiteral("上传失败：") + qs(r.error), 1);
    });
}

void AppController::restoreMigrationBackupFromServer(const QString& userId,
                                                     const QString& passphrase) {
    const QString uid = userId.trimmed();
    if (uid.isEmpty()) {
        setLoginError(QStringLiteral("请输入要恢复的账号 ID"));
        return;
    }
    if (passphrase.size() < 8) {
        setLoginError(QStringLiteral("备份密码至少 8 位"));
        return;
    }
    if (selectedAddr_.isEmpty()) {
        setLoginError(QStringLiteral("尚未找到服务器，请稍候或手动输入服务器地址"));
        discoverServers();
        return;
    }
    if (loginBusy_) return;
    loginBusy_ = true;
    loginError_.clear();
    emit loginStateChanged();
    AppRequest req;
    req.kind = AppRequest::Kind::RestoreMigrationBackupFromServer;
    req.text1 = ss(uid);
    req.text2 = ss(passphrase);
    req.text3 = ss(selectedAddr_);
    req.text4 = ss(selectedFp_);
    ipc_->request(req, [this, uid](const AppResponse& r) {
        loginBusy_ = false;
        if (!r.ok) {
            loginError_ = QStringLiteral("恢复失败：") + qs(r.error);
            emit loginStateChanged();
            return;
        }
        QString actual = uid, nick, avatar;
        if (const auto* acc = std::get_if<ipc::Account>(&r.result)) {
            actual = qs(acc->user_id);
            nick = qs(acc->nickname);
            avatar = qs(acc->avatar);
        }
        serverAddr_ = selectedAddr_;
        serverFp_ = selectedFp_;
        applyRestoredIdentity(actual, nick, avatar);
        emit toast(QStringLiteral("迁移备份已恢复，请输入至少 6 位本机登录密码并登录"), 0);
    });
}

void AppController::importBackup(const QString& url, const QString& passphrase) {
    const QString path = localPath(url);
    if (path.isEmpty()) return;
    AppRequest req;
    req.kind = AppRequest::Kind::ImportBackup;
    req.text1 = ss(path);
    req.text2 = ss(passphrase);
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) {
            if (screen_ == QStringLiteral("login"))
                setLoginError(QStringLiteral("恢复失败：") + qs(r.error));
            else
                emit toast(QStringLiteral("恢复失败：") + qs(r.error), 1);
            return;
        }
        QString actual, nick, avatar;
        if (const auto* acc = std::get_if<ipc::Account>(&r.result)) {
            actual = qs(acc->user_id);
            nick = qs(acc->nickname);
            avatar = qs(acc->avatar);
        }
        AppRequest stateReq;
        stateReq.kind = AppRequest::Kind::GetAppState;
        ipc_->request(stateReq, [this, actual, nick, avatar](const AppResponse& sr) {
            bool stillLoggedIn = false;
            if (sr.ok) {
                if (const auto* st = std::get_if<ipc::AppState>(&sr.result)) {
                    stillLoggedIn = st->logged_in;
                    if (!st->server_addr.empty()) {
                        serverAddr_ = qs(st->server_addr);
                        selectedAddr_ = serverAddr_;
                    }
                    if (!st->server_fingerprint.empty()) {
                        serverFp_ = qs(st->server_fingerprint);
                        selectedFp_ = serverFp_;
                    }
                }
            }
            if (stillLoggedIn) {
                myId_ = actual.isEmpty() ? myId_ : actual;
                myNick_ = nick.isEmpty() ? myNick_ : nick;
                myAvatar_ = avatar.isEmpty() ? myAvatar_ : avatar;
                accountExists_ = true;
                loggedIn_ = true;
                emit loggedInChanged();
                emit profileChanged();
                updateAvatarRevision();
                loadAll();
                emit toast(QStringLiteral("备份已导入，正在重新加载"), 0);
            } else {
                applyRestoredIdentity(actual, nick, avatar);
                emit toast(QStringLiteral("备份已恢复，请输入至少 6 位本机登录密码并登录"), 0);
            }
        });
    });
}

// ---------------- helpers / models ----------------

QString AppController::convTitle(const Conversation& c) const {
    if (!c.title.empty()) return qs(c.title);
    if (c.conv_type == "direct" && !c.peer_id.empty()) {
        const QString peer = qs(c.peer_id);
        for (const auto& ct : contactList_) {
            if (qs(ct.user_id) == peer) {
                const QString n = displayNameForContact(qs(ct.nickname), qs(ct.remark), peer);
                if (!n.isEmpty()) return n;
            }
        }
        return peer;
    }
    if (!c.peer_id.empty()) return qs(c.peer_id);
    return qs(c.conv_id);
}

QVariantList AppController::presetAvatarList() const {
    QVariantList out;
    int idx = 1;
    for (const auto& p : presetAvatars()) {
        out.append(QVariantMap{{QStringLiteral("id"), p.id},
                               {QStringLiteral("label"), p.label},
                               {QStringLiteral("url"), QStringLiteral("qrc:/avatars/avatar_%1.png")
                                                           .arg(idx, 2, 10, QLatin1Char('0'))}});
        ++idx;
    }
    return out;
}

QString AppController::contactGroupFor(const QString& userId) const {
    if (userId.isEmpty()) return {};
    for (const auto& g : contactGroups_) {
        for (const auto& m : g.member_ids)
            if (qs(m) == userId) return qs(g.group_id);
    }
    return {};
}

QString AppController::contactGroupNameFor(const QString& userId) const {
    if (userId.isEmpty()) return {};
    for (const auto& g : contactGroups_) {
        for (const auto& m : g.member_ids)
            if (qs(m) == userId) return qs(g.name);
    }
    return {};
}

QVariantMap AppController::profileInfo() const {
    return QVariantMap{{QStringLiteral("userId"), myId_},
                       {QStringLiteral("nickname"), myNick_},
                       {QStringLiteral("avatar"), myAvatar_},
                       {QStringLiteral("groupId"), contactGroupFor(myId_)},
                       {QStringLiteral("groupName"), contactGroupNameFor(myId_)}};
}

QVariantList AppController::contactGroupsList() const {
    QVariantList out;
    for (const auto& g : contactGroups_) {
        int count = 0;
        for (const auto& m : g.member_ids)
            if (!myId_.isEmpty() && qs(m) == myId_) ++count;
        out.append(QVariantMap{{QStringLiteral("id"), qs(g.group_id)},
                               {QStringLiteral("name"), qs(g.name)},
                               {QStringLiteral("hasMe"), count > 0}});
    }
    return out;
}

QVariantList AppController::profileGroups() const {
    QVariantList out;
    out.append(QVariantMap{{QStringLiteral("id"), QString()},
                           {QStringLiteral("name"), QStringLiteral("未分组")}});
    QStringList seen;
    for (const auto& g : contactGroups_) {
        const QString gid = qs(g.group_id);
        if (gid.isEmpty() || seen.contains(gid)) continue;
        seen << gid;
        out.append(QVariantMap{{QStringLiteral("id"), gid}, {QStringLiteral("name"), qs(g.name)}});
    }
    return out;
}

void AppController::applySessionFilter() {
    QVector<Conversation> filtered;
    const QString q = sessionSearch_.trimmed();
    for (const auto& c : allConversations_) {
        if (!q.isEmpty() && !convTitle(c).contains(q, Qt::CaseInsensitive) &&
            !qs(c.last_msg_preview).contains(q, Qt::CaseInsensitive) &&
            !qs(c.peer_id).contains(q, Qt::CaseInsensitive))
            continue;
        filtered.push_back(c);
    }
    conversations_->setConversations(filtered);
    const int total = conversations_->totalUnread();
    if (total != totalUnread_) {
        totalUnread_ = total;
        emit unreadChanged();
    }
    updateTrayState();
}

void AppController::setSessionSearch(const QString& text) {
    sessionSearch_ = text;
    applySessionFilter();
}

void AppController::rebuildContacts() {
    QVector<Contact> entries = contactList_;
    if (!myId_.isEmpty()) {
        bool hasSelf = false;
        for (const auto& c : entries)
            if (qs(c.user_id) == myId_) {
                hasSelf = true;
                break;
            }
        if (!hasSelf) {
            Contact me;
            me.user_id = ss(myId_);
            me.nickname = ss(myNick_);
            me.avatar = ss(myAvatar_);
            me.online = true;
            entries.push_front(me);
        } else {
            for (auto& c : entries) {
                if (qs(c.user_id) == myId_) {
                    if (c.nickname.empty() && !myNick_.isEmpty()) c.nickname = ss(myNick_);
                    if (c.avatar.empty() && !myAvatar_.isEmpty()) c.avatar = ss(myAvatar_);
                    c.online = true;
                }
            }
        }
    }
    auto displayName = [](const Contact& c) {
        return displayNameForContact(qs(c.nickname), qs(c.remark), qs(c.user_id));
    };
    const QString q = contactSearch_.trimmed();
    auto matches = [&](const Contact& c) {
        if (q.isEmpty()) return true;
        const QString hay = displayName(c) + QLatin1Char(' ') + qs(c.user_id);
        return hay.contains(q, Qt::CaseInsensitive);
    };
    auto sortMembers = [&](QVector<Contact>& list) {
        std::sort(list.begin(), list.end(), [&](const Contact& a, const Contact& b) {
            const bool aSelf = qs(a.user_id) == myId_;
            const bool bSelf = qs(b.user_id) == myId_;
            if (aSelf != bSelf) return aSelf;
            return displayName(a).localeAwareCompare(displayName(b)) < 0;
        });
    };
    QSet<QString> assigned;
    QVector<ContactModel::Row> rows;
    auto appendSection = [&](const QString& name, QVector<Contact>& members) {
        sortMembers(members);
        QVector<ContactModel::Row> visible;
        for (const auto& c : members) {
            if (!matches(c)) continue;
            ContactModel::Row row;
            row.contact = c;
            row.isSelf = qs(c.user_id) == myId_;
            row.shownName = displayName(c) + (row.isSelf ? QStringLiteral(" (我)") : QString());
            row.groupName = name == QStringLiteral("未分组") ? QString() : name;
            visible.push_back(row);
        }
        if (visible.isEmpty()) return;
        if (!contactGroups_.isEmpty() || name != QStringLiteral("未分组")) {
            ContactModel::Row header;
            header.header = true;
            header.headerTitle = QStringLiteral("%1 · %2").arg(name).arg(visible.size());
            rows.push_back(header);
        }
        rows += visible;
    };
    for (const auto& g : contactGroups_) {
        QVector<Contact> members;
        for (const auto& c : entries) {
            const QString uid = qs(c.user_id);
            if (assigned.contains(uid)) continue;
            for (const auto& m : g.member_ids) {
                if (qs(m) == uid) {
                    members.push_back(c);
                    assigned.insert(uid);
                    break;
                }
            }
        }
        if (!members.isEmpty()) appendSection(qs(g.name), members);
    }
    QVector<Contact> ungrouped;
    for (const auto& c : entries)
        if (!assigned.contains(qs(c.user_id))) ungrouped.push_back(c);
    appendSection(QStringLiteral("未分组"), ungrouped);
    contacts_->setRows(rows);
}

void AppController::setContactSearch(const QString& text) {
    contactSearch_ = text;
    rebuildContacts();
}

void AppController::selectContact(const QString& userId) {
    if (userId.isEmpty()) return;
    selectedContactId_ = userId;
    QVariantMap info;
    const bool isSelf = qs(ss(myId_)) == userId;
    if (isSelf) {
        const QString display = myNick_.isEmpty() ? myId_ : myNick_;
        info = QVariantMap{{QStringLiteral("userId"), myId_},
                           {QStringLiteral("title"), display + QStringLiteral("（我）")},
                           {QStringLiteral("subtitle"), QStringLiteral("ID：") + myId_},
                           {QStringLiteral("online"), true},
                           {QStringLiteral("isSelf"), true},
                           {QStringLiteral("verified"), true},
                           {QStringLiteral("avatarKey"), myId_},
                           {QStringLiteral("groupName"), contactGroupNameFor(myId_)}};
    } else {
        for (const auto& c : contactList_) {
            if (qs(c.user_id) != userId) continue;
            const QString name = displayNameForContact(qs(c.nickname), qs(c.remark), userId);
            info = QVariantMap{{QStringLiteral("userId"), userId},
                               {QStringLiteral("title"), name},
                               {QStringLiteral("subtitle"), QStringLiteral("ID：") + userId},
                               {QStringLiteral("online"), c.online},
                               {QStringLiteral("isSelf"), false},
                               {QStringLiteral("verified"), c.verified},
                               {QStringLiteral("avatarKey"), userId},
                               {QStringLiteral("groupName"), contactGroupNameFor(userId)},
                               {QStringLiteral("blocked"), c.blocked},
                               {QStringLiteral("keyChanged"), c.key_changed}};
            break;
        }
    }
    if (info.isEmpty()) {
        info = QVariantMap{{QStringLiteral("userId"), userId},
                           {QStringLiteral("title"), userId},
                           {QStringLiteral("subtitle"), QStringLiteral("ID：") + userId},
                           {QStringLiteral("online"), false},
                           {QStringLiteral("isSelf"), false},
                           {QStringLiteral("avatarKey"), userId}};
    }
    selectedContact_ = info;
    emit selectedContactChanged();
}

void AppController::createContactGroup(const QString& nameRaw) {
    const QString name = nameRaw.trimmed();
    if (myId_.isEmpty()) return;
    if (name.isEmpty()) return;
    if (name.size() > 40) {
        emit toast(QStringLiteral("分组名称不超过 40 字"), 1);
        return;
    }
    const std::string myStdId = ss(myId_);
    bool exists = false;
    for (auto& g : contactGroups_) {
        auto& ids = g.member_ids;
        ids.erase(std::remove(ids.begin(), ids.end(), myStdId), ids.end());
        if (qs(g.group_id) == name || qs(g.name) == name) {
            ids.push_back(myStdId);
            exists = true;
        }
    }
    if (!exists) {
        ipc::ContactGroup group;
        group.group_id = name.toStdString();
        group.name = name.toStdString();
        group.member_ids.push_back(myStdId);
        contactGroups_.push_back(group);
    }
    rebuildContacts();
    emit contactGroupsChanged();
    emit profileChanged();
    persistContactGroups(name);
}

void AppController::assignMyGroup(const QString& groupIdRaw) {
    const QString groupId = groupIdRaw.trimmed();
    if (myId_.isEmpty()) return;
    const std::string id = ss(myId_);
    for (auto& g : contactGroups_) {
        auto& ids = g.member_ids;
        ids.erase(std::remove(ids.begin(), ids.end(), id), ids.end());
    }
    if (!groupId.isEmpty()) {
        bool placed = false;
        for (auto& g : contactGroups_) {
            if (qs(g.group_id) == groupId || qs(g.name) == groupId) {
                g.member_ids.push_back(id);
                placed = true;
                break;
            }
        }
        if (!placed) {
            ipc::ContactGroup group;
            group.group_id = groupId.toStdString();
            group.name = groupId.toStdString();
            group.member_ids.push_back(id);
            contactGroups_.push_back(group);
        }
    }
    rebuildContacts();
    emit contactGroupsChanged();
    emit profileChanged();
    persistContactGroups(groupId);
}

void AppController::persistContactGroups(const QString& preferredGroup,
                                         std::function<void(bool)> onDone) {
    AppRequest req;
    req.kind = AppRequest::Kind::SaveContactGroups;
    const QString myGroupName = contactGroupNameFor(myId_);
    if (!myGroupName.isEmpty()) {
        ipc::ContactGroup g;
        g.group_id = ss(myGroupName);
        g.name = ss(myGroupName);
        g.member_ids.push_back(ss(myId_));
        req.groups.push_back(g);
    }
    ipc_->request(req, [this, preferredGroup, onDone = std::move(onDone)](const AppResponse& r) {
        if (!r.ok) {
            emit toast(QStringLiteral("分组同步失败：") + qs(r.error), 1);
            if (onDone) onDone(false);
            return;
        }
        if (const auto* list = std::get_if<ipc::ContactGroupList>(&r.result)) {
            contactGroups_.clear();
            for (const auto& g : list->groups) contactGroups_.push_back(g);
        }
        rebuildContacts();
        emit contactGroupsChanged();
        emit profileChanged();
        if (!selectedContactId_.isEmpty()) selectContact(selectedContactId_);
        if (onDone) onDone(true);
    });
}

// ---------------- conversations / chat ----------------

void AppController::markConversationRead(const QString& convId) {
    if (convId.isEmpty()) return;
    bool found = false;
    for (auto& c : allConversations_) {
        if (qs(c.conv_id) == convId) {
            c.unread_count = 0;
            c.at_me_count = 0;
            found = true;
        }
    }
    if (found) applySessionFilter();
    if (!loggedIn_) return;
    AppRequest req;
    req.kind = AppRequest::Kind::MarkRead;
    req.text1 = ss(convId);
    ipc_->request(req, [](const AppResponse&) {});
}

void AppController::selectConversation(const QString& convId, const QString& msgUuid) {
    if (convId.isEmpty()) return;
    Conversation conv;
    bool found = false;
    for (const auto& c : allConversations_) {
        if (qs(c.conv_id) == convId) {
            conv = c;
            found = true;
            break;
        }
    }
    if (!found) {
        if (convId.startsWith(QStringLiteral("direct:"))) {
            conv.conv_id = ss(convId);
            conv.conv_type = "direct";
            conv.peer_id = ss(convId.mid(7));
            conv.title = ss(convId.mid(7));
            allConversations_.push_back(conv);
            applySessionFilter();
        } else if (convId.startsWith(QStringLiteral("group:"))) {
            conv.conv_id = ss(convId);
            conv.conv_type = "group";
            const QString gid = convId.mid(6);
            if (groups_.contains(gid)) {
                const auto& g = groups_[gid];
                conv.title = g.name;
                for (const auto& m : g.members) conv.member_ids.push_back(m.user_id);
            } else {
                conv.title = ss(gid);
            }
        } else {
            return;
        }
    }
    if (!msgUuid.isEmpty() && currentConvId_ == convId && messages_->hasMessage(msgUuid)) {
        messages_->setHighlight(msgUuid);
        emit scrollToMessageRequested(msgUuid);
        markConversationRead(convId);
        return;
    }

    const bool switched = (currentConvId_ != convId);
    currentConvId_ = convId;
    currentConvTitle_ = convTitle(conv);
    currentIsGroup_ = conv.conv_type == "group";
    currentConvSubtitle_ = currentIsGroup_
                               ? QStringLiteral("群聊 · %1 人").arg(conv.member_ids.size())
                               : QStringLiteral("端到端加密");
    pendingScrollUuid_ = msgUuid;
    if (currentIsGroup_) {
        QStringList members;
        for (const auto& m : conv.member_ids) members << qs(m);
        AvatarStore::instance().setGroup(convId, currentConvTitle_, members);
        emit avatarRevisionChanged();
    }
    loadingOlder_ = false;
    messages_->clear();
    messages_->setGroup(currentIsGroup_);
    emit currentConversationChanged();
    if (switched) {
        emit conversationSwitched(convId);
        const QString draft = qs(conv.draft);
        if (!draft.isEmpty()) emit restoreComposerTextRequested(convId, draft);
    }

    AppRequest req;
    req.kind = AppRequest::Kind::ListMessages;
    req.text1 = ss(convId);
    req.number1 = 0;
    req.number2 = 50;
    ipc_->request(req, [this, convId](const AppResponse& r) {
        if (currentConvId_ != convId) return;
        if (!r.ok) {
            emit toast(QStringLiteral("加载聊天记录失败：") + qs(r.error), 1);
            return;
        }
        const auto* list = std::get_if<ipc::MessageList>(&r.result);
        if (!list) return;
        QVector<Message> msgs;
        for (const auto& m : list->messages) msgs.push_back(m);
        messages_->setMessages(msgs, list->has_more);
        hasMoreMessages_ = list->has_more;
        if (!pendingScrollUuid_.isEmpty()) {
            const QString target = pendingScrollUuid_;
            if (messages_->hasMessage(target)) {
                pendingScrollUuid_.clear();
                messages_->setHighlight(target);
                emit scrollToMessageRequested(target);
            } else if (list->has_more && messages_->firstLocalId() > 0) {
                fetchOlderAndLocate(convId, target, messages_->firstLocalId(), 12);
            } else {
                pendingScrollUuid_.clear();
                emit toast(QStringLiteral("未找到该聊天记录"), 1);
            }
        } else {
            emit scrollToBottomRequested();
        }
    });
    markConversationRead(convId);
    if (currentIsGroup_) resolveCurrentGroupMeta();
}

void AppController::resolveCurrentGroupMeta() {
    if (!currentIsGroup_) return;
    const QString convId = currentConvId_;
    const QString gid = convId.mid(6);
    AppRequest g;
    g.kind = AppRequest::Kind::GroupDetail;
    g.text1 = ss(gid);
    ipc_->request(g, [this, convId, gid](const AppResponse& r) {
        if (!r.ok) return;
        const auto* grp = std::get_if<ipc::Group>(&r.result);
        if (!grp) return;
        const Group copy = *grp;
        groups_.insert(gid, copy);
        Conversation c;
        c.conv_id = ss(convId);
        c.conv_type = "group";
        c.title = copy.name;
        for (const auto& m : copy.members) c.member_ids.push_back(m.user_id);
        bool exists = false;
        for (auto& existing : allConversations_) {
            if (qs(existing.conv_id) == convId) {
                existing.title = c.title;
                existing.member_ids = c.member_ids;
                exists = true;
            }
        }
        if (!exists) {
            c.last_msg_at_ms = 0;
            allConversations_.push_back(c);
        }
        QStringList members;
        for (const auto& m : c.member_ids) members << qs(m);
        AvatarStore::instance().setGroup(convId, qs(c.title), members);
        applySessionFilter();
        updateAvatarRevision();
        if (currentConvId_ == convId) {
            currentConvTitle_ = qs(c.title);
            currentConvSubtitle_ = QStringLiteral("群聊 · %1 人").arg(c.member_ids.size());
            emit currentConversationChanged();
        }
        if (!groupInfo_.isEmpty() && groupInfo_.value(QStringLiteral("convId")).toString() == convId)
            setGroupInfoFrom(copy);
    });
}

void AppController::fetchOlderAndLocate(const QString& convId, const QString& msgUuid,
                                        qint64 beforeId, int remaining) {
    if (convId.isEmpty() || msgUuid.isEmpty() || currentConvId_ != convId ||
        pendingScrollUuid_ != msgUuid)
        return;
    if (remaining <= 0 || beforeId <= 0) {
        pendingScrollUuid_.clear();
        emit toast(QStringLiteral("该消息较早，请向上滚动加载"), 1);
        return;
    }
    AppRequest req;
    req.kind = AppRequest::Kind::ListMessages;
    req.text1 = ss(convId);
    req.number1 = static_cast<uint64_t>(qMax<qint64>(0, beforeId));
    req.number2 = 50;
    ipc_->request(req, [this, convId, msgUuid, remaining](const AppResponse& r) {
        if (currentConvId_ != convId || pendingScrollUuid_ != msgUuid) return;
        if (!r.ok) {
            pendingScrollUuid_.clear();
            return;
        }
        const auto* list = std::get_if<ipc::MessageList>(&r.result);
        if (!list) {
            pendingScrollUuid_.clear();
            return;
        }
        QVector<Message> older;
        for (const auto& m : list->messages) older.push_back(m);
        messages_->prependMessages(older, list->has_more);
        hasMoreMessages_ = list->has_more;
        if (messages_->hasMessage(msgUuid)) {
            pendingScrollUuid_.clear();
            messages_->setHighlight(msgUuid);
            emit scrollToMessageRequested(msgUuid);
            return;
        }
        if (list->has_more && !older.isEmpty() && messages_->firstLocalId() > 0) {
            fetchOlderAndLocate(convId, msgUuid, messages_->firstLocalId(), remaining - 1);
        } else {
            pendingScrollUuid_.clear();
            emit toast(QStringLiteral("未找到该聊天记录"), 1);
        }
    });
}

void AppController::openDirectChat(const QString& peerId, const QString& title) {
    if (peerId.isEmpty()) return;
    const QString convId = QStringLiteral("direct:") + peerId;
    bool exists = false;
    for (const auto& c : allConversations_) {
        if (qs(c.conv_id) == convId) {
            exists = true;
            break;
        }
    }
    if (!exists) {
        Conversation c;
        c.conv_id = ss(convId);
        c.conv_type = "direct";
        c.peer_id = ss(peerId);
        c.title = ss(title.isEmpty() ? peerId : title);
        allConversations_.push_back(c);
        applySessionFilter();
    }
    selectConversation(convId);
}

void AppController::markCurrentRead() {
    if (!currentConvId_.isEmpty()) markConversationRead(currentConvId_);
}

void AppController::markReadConversation(const QString& convId) { markConversationRead(convId); }

void AppController::loadMoreMessages() {
    if (currentConvId_.isEmpty() || !hasMoreMessages_ || loadingOlder_) return;
    const qint64 before = messages_->firstLocalId();
    if (before <= 0) return;
    loadingOlder_ = true;
    AppRequest req;
    req.kind = AppRequest::Kind::ListMessages;
    req.text1 = ss(currentConvId_);
    req.number1 = static_cast<uint64_t>(before);
    req.number2 = 50;
    ipc_->request(req, [this, convId = currentConvId_](const AppResponse& r) {
        loadingOlder_ = false;
        if (!r.ok || currentConvId_ != convId) return;
        const auto* list = std::get_if<ipc::MessageList>(&r.result);
        if (!list) return;
        QVector<Message> older;
        for (const auto& m : list->messages) older.push_back(m);
        messages_->prependMessages(older, list->has_more);
        hasMoreMessages_ = list->has_more;
    });
}

void AppController::upsertConversation(const Conversation& conv) {
    const QString id = qs(conv.conv_id);
    bool found = false;
    for (auto& c : allConversations_) {
        if (qs(c.conv_id) == id) {
            c = conv;
            found = true;
            break;
        }
    }
    if (!found) allConversations_.push_back(conv);
    if (conv.conv_type == "group") {
        QStringList members;
        for (const auto& m : conv.member_ids) members << qs(m);
        AvatarStore::instance().setGroup(id, convTitle(conv), members);
    }
    applySessionFilter();
    updateAvatarRevision();
    if (currentConvId_ == id) {
        currentConvTitle_ = convTitle(conv);
        currentConvSubtitle_ =
            conv.conv_type == "group" ? QStringLiteral("群聊 · %1 人").arg(conv.member_ids.size())
                                      : QStringLiteral("端到端加密");
        emit currentConversationChanged();
    }
}

void AppController::removeConversationLocal(const QString& convId) {
    for (int i = 0; i < allConversations_.size(); ++i) {
        if (qs(allConversations_[i].conv_id) == convId) {
            allConversations_.removeAt(i);
            break;
        }
    }
    applySessionFilter();
    if (currentConvId_ == convId) {
        currentConvId_.clear();
        currentConvTitle_.clear();
        currentConvSubtitle_.clear();
        currentIsGroup_ = false;
        messages_->clear();
        emit currentConversationChanged();
        emit conversationSwitched(QString());
    }
}

void AppController::sendText(const QString& text, const QString& replyUuid) {
    if (currentConvId_.isEmpty() || text.isEmpty()) return;
    AppRequest req;
    req.kind = AppRequest::Kind::SendText;
    req.text1 = ss(currentConvId_);
    req.text2 = ss(text);
    req.text3 = ss(replyUuid);
    if (currentIsGroup_) {
        const QString gid = currentConvId_.mid(6);
        if (groups_.contains(gid)) {
            for (const auto& m : groups_[gid].members) {
                const QString name = qs(m.nickname.empty() ? m.user_id : m.nickname);
                if (!name.isEmpty() && text.contains(QStringLiteral("@") + name))
                    req.items.push_back(m.user_id);
            }
        }
        req.flag1 = text.contains(QStringLiteral("@所有人"));
    }
    const QString convId = currentConvId_;
    for (auto& c : allConversations_) {
        if (qs(c.conv_id) == convId) {
            c.draft.clear();
            break;
        }
    }
    applySessionFilter();
    ipc_->request(req, [this, convId, text](const AppResponse& r) {
        if (!r.ok) {
            emit toast(QStringLiteral("发送失败：") + qs(r.error), 1);
            emit restoreComposerTextRequested(convId, text);
            return;
        }
        bool changed = false;
        for (auto& c : allConversations_) {
            if (qs(c.conv_id) == convId && !c.draft.empty()) {
                c.draft.clear();
                changed = true;
                break;
            }
        }
        if (changed) applySessionFilter();
    });
}

void AppController::saveDraft(const QString& text) {
    if (currentConvId_.isEmpty() || !loggedIn_) return;
    const QString convId = currentConvId_;
    const QString normalized = text.trimmed().isEmpty() ? QString() : text;
    bool updated = false;
    for (auto& c : allConversations_) {
        if (qs(c.conv_id) == convId) {
            const std::string nextDraft = ss(normalized);
            if (c.draft != nextDraft) {
                c.draft = nextDraft;
                updated = true;
            }
            break;
        }
    }
    if (updated) applySessionFilter();
    AppRequest req;
    req.kind = AppRequest::Kind::SaveDraft;
    req.text1 = ss(convId);
    req.text2 = ss(normalized);
    ipc_->request(req, [](const AppResponse&) {});
}

bool AppController::clipboardHasImage() const {
    if (!QGuiApplication::clipboard()) return false;
    const QMimeData* mime = QGuiApplication::clipboard()->mimeData();
    return mime && mime->hasImage() && !mime->hasUrls();
}

QVariantList AppController::clipboardFiles() const {
    QVariantList files;
    if (!QGuiApplication::clipboard()) return files;
    const QMimeData* mime = QGuiApplication::clipboard()->mimeData();
    if (!mime || !mime->hasUrls()) return files;
    const QList<QUrl> urls = mime->urls();
    for (const QUrl& url : urls) {
        if (!url.isLocalFile()) continue;
        const QString path = url.toLocalFile();
        if (!path.isEmpty() && QFileInfo::exists(path)) files.append(path);
    }
    return files;
}

bool AppController::sendImageFromClipboard() {
    if (currentConvId_.isEmpty()) {
        emit toast(QStringLiteral("请先选择一个会话"), 1);
        return false;
    }
    const QImage img = QGuiApplication::clipboard()->image();
    if (img.isNull()) return false;
    const QString path =
        QDir::tempPath() + QStringLiteral("/lanwechat_clip_%1.png")
                               .arg(QDateTime::currentMSecsSinceEpoch());
    if (!img.save(path, "PNG")) {
        emit toast(QStringLiteral("无法保存剪贴板图片"), 1);
        return true;
    }
    sendAttachmentPath(currentConvId_, path);
    return true;
}

void AppController::sendFilesFromUrls(const QVariantList& urls) {
    if (currentConvId_.isEmpty()) {
        emit toast(QStringLiteral("请先选择一个会话"), 1);
        return;
    }
    QVariantList paths;
    for (const auto& u : urls) {
        QString p = u.toString();
        if (p.startsWith(QStringLiteral("file:"), Qt::CaseInsensitive)) p = QUrl(p).toLocalFile();
        if (!p.isEmpty()) paths.append(p);
    }
    sendLocalPaths(paths);
}

void AppController::sendLocalPaths(const QVariantList& paths) {
    if (currentConvId_.isEmpty()) {
        emit toast(QStringLiteral("请先选择一个会话"), 1);
        return;
    }
    for (const auto& v : paths) {
        const QString p = localPath(v.toString());
        if (p.isEmpty()) continue;
        sendAttachmentPath(currentConvId_, p);
    }
}

void AppController::sendAttachmentPath(const QString& convId, const QString& path) {
    if (convId.isEmpty()) return;
    const QFileInfo fi(path);
    if (!fi.exists()) {
        emit toast(QStringLiteral("文件不存在：") + path, 1);
        return;
    }
    const bool isImage = isImageSuffix(path);
    int w = 0, h = 0;
    if (isImage) {
        QImageReader reader(path);
        const QSize sz = reader.size();
        w = sz.width();
        h = sz.height();
    }
    AppRequest req;
    req.kind = AppRequest::Kind::SendAttachment;
    req.text1 = ss(convId);
    req.text2 = ss(path);
    req.text3 = isImage ? "image" : "file";
    req.number1 = static_cast<uint64_t>(qMax(0, w));
    req.number2 = static_cast<uint64_t>(qMax(0, h));
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) emit toast(QStringLiteral("发送失败：") + qs(r.error), 1);
    });
}

QString AppController::saveDataUrlToTemp(const QString& dataUrl, const QString& fileName) {
    const int comma = dataUrl.indexOf(QLatin1Char(','));
    if (comma <= 0) return {};
    const QString header = dataUrl.left(comma);
    const QByteArray payload = QByteArray::fromBase64(dataUrl.mid(comma + 1).toLatin1());
    if (payload.isEmpty()) return {};
    QString ext = QStringLiteral("png");
    if (header.contains(QStringLiteral("jpeg"))) ext = QStringLiteral("jpg");
    const QString base = sanitizeFileName(fileName.isEmpty()
                                              ? QStringLiteral("image_%1.png")
                                                    .arg(QDateTime::currentMSecsSinceEpoch())
                                              : fileName);
    QString path = QDir::tempPath() + QStringLiteral("/lanwechat_") +
                   QString::number(QDateTime::currentMSecsSinceEpoch()) + QStringLiteral("_") + base;
    if (!path.endsWith(QLatin1Char('.')) && QFileInfo(path).suffix().isEmpty())
        path += QLatin1Char('.') + ext;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return {};
    f.write(payload);
    f.close();
    return path;
}

void AppController::setConversationFlags(const QString& convId, bool pinned, bool muted) {
    AppRequest req;
    req.kind = AppRequest::Kind::SetConversationFlags;
    req.text1 = ss(convId);
    req.flag1 = pinned;
    req.flag2 = muted;
    ipc_->request(req, [this, convId, pinned, muted](const AppResponse& r) {
        if (!r.ok) {
            emit toast(qs(r.error), 1);
            return;
        }
        for (auto& c : allConversations_) {
            if (qs(c.conv_id) == convId) {
                c.pinned = pinned;
                c.muted = muted;
                upsertConversation(c);
                break;
            }
        }
    });
}

void AppController::deleteConversation(const QString& convId) {
    AppRequest req;
    req.kind = AppRequest::Kind::DeleteConversation;
    req.text1 = ss(convId);
    ipc_->request(req, [this, convId](const AppResponse& r) {
        if (!r.ok) {
            emit toast(qs(r.error), 1);
            return;
        }
        removeConversationLocal(convId);
    });
}

QVariantMap AppController::conversationInfo(const QString& convId) const {
    QVariantMap map;
    for (const auto& c : allConversations_) {
        if (qs(c.conv_id) != convId) continue;
        map = QVariantMap{{QStringLiteral("convId"), convId},
                          {QStringLiteral("title"), convTitle(c)},
                          {QStringLiteral("peerId"), qs(c.peer_id)},
                          {QStringLiteral("isGroup"), c.conv_type == "group"},
                          {QStringLiteral("pinned"), c.pinned},
                          {QStringLiteral("muted"), c.muted},
                          {QStringLiteral("unread"), int(c.unread_count)}};
        break;
    }
    return map;
}

// ---------------- message actions / attachments ----------------

void AppController::attachmentAction(const QString& attachmentId, const QString& action) {
    if (attachmentId.isEmpty() || action.isEmpty()) return;
    AppRequest req;
    req.kind = AppRequest::Kind::AttachmentAction;
    req.text1 = ss(attachmentId);
    req.text2 = ss(action);
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) emit toast(QStringLiteral("操作失败：") + qs(r.error), 1);
    });
}

void AppController::deleteMessage(const QString& uuid) {
    if (currentConvId_.isEmpty() || uuid.isEmpty()) return;
    AppRequest req;
    req.kind = AppRequest::Kind::DeleteMessages;
    req.text1 = ss(currentConvId_);
    req.items.push_back(ss(uuid));
    ipc_->request(req, [this, uuid](const AppResponse& r) {
        if (!r.ok) {
            emit toast(qs(r.error), 1);
            return;
        }
        messages_->removeMessage(uuid);
    });
}

std::optional<Attachment> AppController::findAttachment(const QString& attachmentId) const {
    if (attachmentId.isEmpty()) return std::nullopt;
    for (const auto& m : messages_->messages()) {
        if (m.has_attachment && qs(m.attachment.attachment_id) == attachmentId)
            return m.attachment;
    }
    for (const auto& a : allFiles_)
        if (qs(a.attachment_id) == attachmentId) return a;
    for (const auto& a : chatFilesAll_)
        if (qs(a.attachment_id) == attachmentId) return a;
    for (const auto& a : matchedSearchFiles_)
        if (qs(a.attachment_id) == attachmentId) return a;
    return std::nullopt;
}

QString AppController::attachmentFileName(const QString& attachmentId) const {
    const auto a = findAttachment(attachmentId);
    return a ? qs(a->file_name) : QString();
}

void AppController::openAttachmentById(const QString& attachmentId) {
    const auto a = findAttachment(attachmentId);
    if (!a) return;
    openAttachment(*a, false, currentConvId_);
}

void AppController::tryOpenPendingImage(const QString& attachmentId) {
    if (attachmentId.isEmpty() || !pendingOpenImages_.contains(attachmentId)) return;
    const auto a = findAttachment(attachmentId);
    if (!a) return;
    const QString state = qs(a->transfer_state).toLower();
    if (state == QStringLiteral("failed")) {
        pendingOpenImages_.remove(attachmentId);
        emit toast(attachmentErrorMessage(qs(a->error)), 1);
        return;
    }
    const QString full = qs(a->local_path);
    const QString thumb = qs(a->thumb_path);
    const bool available = (!full.isEmpty() && QFileInfo::exists(full)) ||
                           (!thumb.isEmpty() && QFileInfo::exists(thumb));
    if (!available) return;
    pendingOpenImages_.remove(attachmentId);
    openAttachment(*a, false, currentConvId_);
}

void AppController::openAttachment(const Attachment& att, bool saveAs, const QString& knownConvId) {
    Q_UNUSED(saveAs);
    const QString attachmentId = qs(att.attachment_id);
    const QString fullPath = qs(att.local_path);
    const QString thumbPath = qs(att.thumb_path);
    const bool fullExists = !fullPath.isEmpty() && QFileInfo::exists(fullPath);
    const bool thumbExists = !thumbPath.isEmpty() && QFileInfo::exists(thumbPath);
    const bool thumbOnly = att.is_image && !fullExists && thumbExists;
    const QString path = fullExists ? fullPath : (thumbExists ? thumbPath : fullPath);
    const QString st = qs(att.transfer_state).toLower();
    const bool active = st == QStringLiteral("preparing") || st == QStringLiteral("active") ||
                        st == QStringLiteral("pending");
    const bool paused = st == QStringLiteral("paused");
    const bool failed = st == QStringLiteral("failed");
    const bool completed = st.isEmpty() || st == QStringLiteral("completed") ||
                           st == QStringLiteral("done");

    if (!path.isEmpty() && QFileInfo::exists(path)) {
        if (thumbOnly) {
            // Show the thumbnail immediately and fetch the full image in the background.
            attachmentAction(attachmentId, QStringLiteral("resume"));
        }
        if (att.is_image) {
            QVariantList items;
            int current = -1;
            const QString targetAid = attachmentId;
            const QString targetUuid = qs(att.msg_uuid);
            const QString resolvedConv = !knownConvId.isEmpty() ? knownConvId : currentConvId_;
            for (const auto& m : messages_->messages()) {
                if (!m.has_attachment || !m.attachment.is_image) continue;
                QString p = qs(m.attachment.local_path);
                if (p.isEmpty() || !QFileInfo::exists(p)) p = qs(m.attachment.thumb_path);
                if (p.isEmpty() || !QFileInfo::exists(p)) continue;
                const QString cid = qs(m.conv_id).isEmpty() ? resolvedConv : qs(m.conv_id);
                QVariantMap item{{QStringLiteral("path"), p},
                                 {QStringLiteral("url"), fileUrl(p)},
                                 {QStringLiteral("title"), qs(m.attachment.file_name)},
                                 {QStringLiteral("convId"), cid},
                                 {QStringLiteral("msgUuid"), qs(m.msg_uuid)},
                                 {QStringLiteral("attachmentId"), qs(m.attachment.attachment_id)}};
                if (item[QStringLiteral("attachmentId")].toString() == targetAid ||
                    (!targetUuid.isEmpty() && qs(m.msg_uuid) == targetUuid)) {
                    current = items.size();
                }
                items.append(item);
            }
            if (current < 0) {
                items.clear();
                items.append(QVariantMap{
                    {QStringLiteral("path"), path},
                    {QStringLiteral("url"), fileUrl(path)},
                    {QStringLiteral("title"), qs(att.file_name)},
                    {QStringLiteral("convId"), resolvedConv},
                    {QStringLiteral("msgUuid"), targetUuid},
                    {QStringLiteral("attachmentId"), targetAid}});
                current = 0;
            }
            emit openImageViewerRequested(items, current, qs(att.file_name));
        } else {
            QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        }
        return;
    }

    const QString errCode = attachmentErrorCode(qs(att.error));
    if (failed && (errCode == QLatin1String("FILE_EXPIRED") ||
                   errCode == QLatin1String("FILE_NOT_FOUND") ||
                   errCode == QLatin1String("FILE_QUOTA_EXCEEDED"))) {
        emit toast(attachmentErrorMessage(qs(att.error)), 1);
        return;
    }

    if (att.is_image) {
        // The local copy is missing (for example a sent image whose temporary
        // source was cleaned up). Ask the core to fetch/re-sync it and open the
        // viewer automatically once the transfer completes.
        QString action;
        if (active) {
            action.clear();
        } else if (paused) {
            action = QStringLiteral("resume");
        } else if (failed) {
            if (att.is_mine && qs(att.blob_id).isEmpty()) {
                emit toast(QStringLiteral("原图片文件已不存在，无法预览"), 1);
                return;
            }
            action = (att.is_mine && !qs(att.blob_id).isEmpty()) ? QStringLiteral("resume")
                                                                 : QStringLiteral("retry");
        } else if (completed) {
            if (qs(att.blob_id).isEmpty()) {
                emit toast(QStringLiteral("图片文件不存在，无法预览"), 1);
                return;
            }
            action = QStringLiteral("resume");
        } else {
            action = QStringLiteral("resume");
        }
        pendingOpenImages_.insert(attachmentId);
        if (!action.isEmpty()) attachmentAction(attachmentId, action);
        emit toast(QStringLiteral("正在加载图片…"), 0);
        QTimer::singleShot(350, this, [this, attachmentId]() { tryOpenPendingImage(attachmentId); });
        return;
    }

    if (!thumbOnly) {
        if (active) {
            attachmentAction(attachmentId, QStringLiteral("pause"));
            return;
        }
        if (paused || failed) {
            attachmentAction(attachmentId,
                             failed ? QStringLiteral("retry") : QStringLiteral("resume"));
            emit toast(QStringLiteral("正在继续传输…"), 0);
            return;
        }
    }
    attachmentAction(attachmentId, QStringLiteral("resume"));
    emit toast(QStringLiteral("正在下载文件…"), 0);
}

void AppController::saveAttachmentToUrl(const QString& attachmentId, const QString& url) {
    const QString target = localPath(url);
    if (attachmentId.isEmpty() || target.isEmpty()) return;
    AppRequest req;
    req.kind = AppRequest::Kind::SaveAttachment;
    req.text1 = ss(attachmentId);
    req.text2 = ss(target);
    ipc_->request(req, [this, target](const AppResponse& r) {
        emit toast(r.ok ? QStringLiteral("已保存到 ") + target
                        : QStringLiteral("保存失败：") + qs(r.error),
                   r.ok ? 0 : 1);
    });
}

void AppController::copyText(const QString& text) {
    if (QGuiApplication::clipboard()) QGuiApplication::clipboard()->setText(text);
}

bool AppController::copyImageFile(const QString& path) {
    QImage img(path);
    if (img.isNull()) return false;
    if (auto* cb = QGuiApplication::clipboard()) {
        cb->setImage(img);
        return true;
    }
    return false;
}

void AppController::openWithSystem(const QString& path) {
    const QString p = localPath(path);
    if (p.isEmpty() || !QFileInfo::exists(p)) {
        emit toast(QStringLiteral("文件不存在或已被移动"), 1);
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(p));
}

void AppController::openInFolder(const QString& path) {
    const QString p = localPath(path);
    if (p.isEmpty()) return;
    const QString folder = QFileInfo(p).absolutePath();
    if (QFileInfo::exists(folder)) QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
}

void AppController::prepareForwardTargets() {
    forwardTargets_.clear();
    QStringList seen;
    for (const auto& c : allConversations_) {
        const QString id = qs(c.conv_id);
        if (seen.contains(id)) continue;
        seen << id;
        forwardTargets_.append(QVariantMap{
            {QStringLiteral("convId"), id},
            {QStringLiteral("title"), convTitle(c)},
            {QStringLiteral("isGroup"), c.conv_type == "group"},
            {QStringLiteral("avatarKey"), c.conv_type == "group" ? id : qs(c.peer_id)}});
    }
    for (const auto& ct : contactList_) {
        const QString uid = qs(ct.user_id);
        if (uid == myId_) continue;
        const QString id = QStringLiteral("direct:") + uid;
        if (seen.contains(id)) continue;
        seen << id;
        forwardTargets_.append(QVariantMap{
            {QStringLiteral("convId"), id},
            {QStringLiteral("title"), displayNameForContact(qs(ct.nickname), qs(ct.remark), uid)},
            {QStringLiteral("isGroup"), false},
            {QStringLiteral("avatarKey"), uid}});
    }
    emit forwardTargetsChanged();
}

void AppController::forwardImage(const QString& path, const QString& targetConvId) {
    if (path.isEmpty() || targetConvId.isEmpty()) return;
    sendAttachmentPath(targetConvId, localPath(path));
    QString name = targetConvId;
    for (const auto& c : allConversations_)
        if (qs(c.conv_id) == targetConvId) name = convTitle(c);
    if (name == targetConvId && targetConvId.startsWith(QStringLiteral("direct:"))) {
        const QString peer = targetConvId.mid(7);
        for (const auto& c : contactList_)
            if (qs(c.user_id) == peer)
                name = displayNameForContact(qs(c.nickname), qs(c.remark), peer);
    }
    emit toast(QStringLiteral("已转发到 ") + name, 0);
}

// ---------------- events / transfer ----------------

void AppController::onCoreEvent(const ipc::CoreEvent& event) {
    if (const auto* e = std::get_if<ipc::ConnectionStateEvent>(&event.kind)) {
        updateConnection(qs(e->state), qs(e->detail));
    } else if (const auto* e = std::get_if<ipc::IncomingMessageEvent>(&event.kind)) {
        if (!e->conversation.conv_id.empty()) upsertConversation(e->conversation);
        handleMessage(e->message);
    } else if (const auto* e = std::get_if<ipc::ConversationChangedEvent>(&event.kind)) {
        upsertConversation(e->conversation);
    } else if (const auto* e = std::get_if<ipc::MessageUpdatedEvent>(&event.kind)) {
        handleMessageUpdated(e->message);
    } else if (const auto* e = std::get_if<ipc::ContactChangedEvent>(&event.kind)) {
        handleContactChanged(e->contact);
    } else if (const auto* e = std::get_if<ipc::GroupChangedEvent>(&event.kind)) {
        handleGroupChanged(e->group);
    } else if (const auto* e = std::get_if<ipc::ContactGroupsChangedEvent>(&event.kind)) {
        contactGroups_.clear();
        for (const auto& g : e->groups.groups) contactGroups_.push_back(g);
        rebuildContacts();
        emit contactGroupsChanged();
        if (!selectedContactId_.isEmpty()) selectContact(selectedContactId_);
    } else if (const auto* e = std::get_if<ipc::TransferProgressEvent>(&event.kind)) {
        handleTransferEvent(*e);
    } else if (const auto* e = std::get_if<ipc::ToastEvent>(&event.kind)) {
        emit toast(qs(e->text), e->level);
    } else if (std::holds_alternative<ipc::LoggedOutEvent>(event.kind)) {
        handleLoggedOut();
    }
}

void AppController::handleMessage(const Message& msg) {
    const QString convId = qs(msg.conv_id);
    const bool viewing = loggedIn_ && screen_ == QStringLiteral("main") && convId == currentConvId_ &&
                         windowActive_;
    if (convId == currentConvId_) {
        messages_->appendMessage(msg);
        if (viewing) markConversationRead(convId);
    }
    if (!msg.sender_id.empty() && !msg.sender_name.empty())
        AvatarStore::instance().setName(qs(msg.sender_id), qs(msg.sender_name));
    QString preview = qs(msg.text);
    if (msg.has_attachment) preview = msg.attachment.is_image ? QStringLiteral("[图片]")
                                                             : QStringLiteral("[文件]");
    if (preview.isEmpty()) preview = qs(msg.msg_type);
    bool convFound = false;
    bool muted = false;
    QString title;
    for (auto& c : allConversations_) {
        if (qs(c.conv_id) != convId) continue;
        c.last_msg_preview = msg.text.empty() ? preview.toStdString() : msg.text;
        if (msg.has_attachment) c.last_msg_preview = preview.toStdString();
        c.last_msg_at_ms = msg.created_at_ms;
        muted = c.muted;
        title = c.conv_type == "group" ? convTitle(c) : qs(msg.sender_name);
        if (title.isEmpty()) title = convTitle(c);
        convFound = true;
        break;
    }
    if (convFound) {
        for (const auto& c : allConversations_) {
            if (qs(c.conv_id) == convId) {
                applySessionFilter();
                break;
            }
        }
    }
    if (viewing) emit scrollToBottomRequested();
    if (!msg.is_mine && !viewing && !muted) {
        lastNotifyConvId_ = convId;
        startTaskbarFlash();
        if (notifications_) {
            QString body = preview.left(80);
            if (title.isEmpty()) title = convId;
            if (convId.startsWith(QStringLiteral("group:")) && !msg.sender_name.empty())
                body = qs(msg.sender_name) + QStringLiteral(": ") + body;
            notify(title, body);
        }
    }
    updateAvatarRevision();
}

void AppController::handleMessageUpdated(const Message& msg) {
    const QString convId = qs(msg.conv_id);
    if (convId == currentConvId_) {
        if (!messages_->updateMessage(msg)) {
            messages_->appendMessage(msg);
            if (windowActive_ && loggedIn_) emit scrollToBottomRequested();
        }
    }
    if (msg.send_status == "failed") emit toast(QStringLiteral("消息发送失败"), 1);
    if (msg.has_attachment) {
        for (auto& a : allFiles_)
            if (qs(a.attachment_id) == qs(msg.attachment.attachment_id)) a = msg.attachment;
        for (auto& a : chatFilesAll_)
            if (qs(a.attachment_id) == qs(msg.attachment.attachment_id)) a = msg.attachment;
        rebuildFiles();
        rebuildChatFiles();
        if (msg.has_attachment)
            tryOpenPendingImage(qs(msg.attachment.attachment_id));
    }
}

void AppController::handleTransferEvent(const ipc::TransferProgressEvent& e) {
    const QString aid = qs(e.attachment_id);
    const QString state = qs(e.state);
    const QString msgUuid = qs(e.msg_uuid);
    messages_->updateTransfer(aid, msgUuid, e.transferred, e.total, state, qs(e.error));
    auto patch = [&](QVector<Attachment>& list) {
        for (auto& a : list) {
            if (qs(a.attachment_id) != aid) continue;
            a.transferred_bytes = e.transferred;
            if (e.total > 0) a.total_bytes = e.total;
            a.transfer_state = e.state;
            a.error = e.error;
        }
    };
    patch(allFiles_);
    patch(chatFilesAll_);
    patch(matchedSearchFiles_);
    rebuildFiles();
    rebuildChatFiles();
    if (state == QStringLiteral("Completed") || state == QStringLiteral("Failed")) {
        loadFiles();
        if (!chatFilesConvId_.isEmpty()) loadChatFiles(chatFilesConvId_, chatFilesCurrentOnly_);
        if (state == QStringLiteral("Completed")) {
            emit toast(QStringLiteral("文件传输完成"), 0);
            if (pendingOpenImages_.contains(aid))
                QTimer::singleShot(180, this, [this, aid]() { tryOpenPendingImage(aid); });
        } else {
            // Show the specific relay reason (expired / not found / quota)
            // instead of a generic network error.
            const QString errMsg = attachmentErrorMessage(qs(e.error));
            pendingOpenImages_.remove(aid);
            emit toast(errMsg, 1);
        }
    }
}

void AppController::handleContactChanged(const Contact& contact) {
    const QString uid = qs(contact.user_id);
    const QString name = displayNameForContact(qs(contact.nickname), qs(contact.remark), uid);
    AvatarStore::instance().setUser(uid, qs(contact.avatar), name);
    onlineMap_.insert(uid, contact.online);
    bool found = false;
    for (auto& c : contactList_) {
        if (qs(c.user_id) == uid) {
            c = contact;
            found = true;
            break;
        }
    }
    if (!found) contactList_.push_back(contact);
    rebuildContacts();
    updateAvatarRevision();
    if (selectedContactId_ == uid) selectContact(uid);
    applySessionFilter();
    messages_->refreshAll();
    if (uid == myId_) {
        if (!contact.nickname.empty()) myNick_ = qs(contact.nickname);
        if (!contact.avatar.empty()) myAvatar_ = qs(contact.avatar);
        emit profileChanged();
    }
}

void AppController::handleGroupChanged(const Group& group) {
    const QString gid = qs(group.group_id);
    groups_.insert(gid, group);
    const QString convId = QStringLiteral("group:") + gid;
    QStringList memberIds;
    for (const auto& m : group.members) memberIds << qs(m.user_id);
    AvatarStore::instance().setGroup(convId, qs(group.name), memberIds);
    updateAvatarRevision();

    Conversation conv;
    bool found = false;
    for (const auto& c : allConversations_) {
        if (qs(c.conv_id) == convId) {
            conv = c;
            found = true;
            break;
        }
    }
    if (!found) {
        conv.conv_id = ss(convId);
        conv.conv_type = "group";
    }
    conv.title = group.name;
    conv.member_ids.clear();
    for (const auto& m : group.members) conv.member_ids.push_back(m.user_id);
    upsertConversation(conv);
    if (!groupInfo_.isEmpty() && groupInfo_.value(QStringLiteral("convId")).toString() == convId)
        setGroupInfoFrom(group);
}

void AppController::updateConnection(const QString& state, const QString& detail) {
    const QString s = state.trimmed().toLower();
    const QString d = detail.trimmed();
    connState_ = state;
    if (s == QStringLiteral("online") || s == QStringLiteral("connected")) {
        connOk_ = true;
        connBannerText_.clear();
        connLabelText_.clear();
    } else if (s == QStringLiteral("connecting") || s == QStringLiteral("connecting…")) {
        connOk_ = false;
        connBannerText_ = QStringLiteral("● 正在连接中继服务器…");
        if (!d.isEmpty() && !d.contains(QStringLiteral("连接")))
            connBannerText_ += QStringLiteral("  ") + d;
        connLabelText_ = QStringLiteral("● 正在连接…");
    } else if (s == QStringLiteral("error") || s == QStringLiteral("auth_failed")) {
        connOk_ = false;
        connBannerText_ = QStringLiteral("● 连接失败");
        if (!d.isEmpty()) connBannerText_ += QStringLiteral("：") + d;
        connLabelText_ = QStringLiteral("● 连接失败");
    } else {
        connOk_ = false;
        connBannerText_ = QStringLiteral("● 已与中继服务器断开连接，正在自动重连…");
        connLabelText_ = QStringLiteral("● 已断线，正在重连…");
    }
    emit connectionChanged();
}

void AppController::onIpcError(quint32 code, const QString& message) {
    if (screen_ == QStringLiteral("splash") || !coreReady_) {
        if (code <= 6) {
            splashStatus_ = QStringLiteral("无法连接核心：") + message;
            emit splashStatusChanged();
        }
    }
    if (code > 6 || (screen_ == QStringLiteral("main") && coreReady_))
        emit toast(message, 1);
}

void AppController::onDisconnected() {
    coreReady_ = false;
    emit coreReadyChanged();
    if (!quitting_ && screen_ == QStringLiteral("splash")) {
        splashStatus_ = QStringLiteral("与核心服务连接已断开，正在重连…");
        emit splashStatusChanged();
    }
    if (loggedIn_) updateConnection(QStringLiteral("Disconnected"), QString());
}

void AppController::onThemeChanged() {
    updateAvatarRevision();
    messages_->refreshAll();
    conversations_->refreshAll();
    if (!selectedContactId_.isEmpty()) selectContact(selectedContactId_);
    emit profileChanged();
}

void AppController::notify(const QString& title, const QString& body) {
    if (!notifications_ || !tray_) return;
    tray_->showMessage(title, body, unreadTrayIcon(), 5000);
}

void AppController::startTaskbarFlash() {
    const bool foreground = windowActive_ && window_;
    if (!foreground) {
        taskbarFlashing_ = true;
#ifdef Q_OS_WIN
        if (window_) {
            FLASHWINFO fi{};
            fi.cbSize = sizeof(fi);
            fi.hwnd = reinterpret_cast<HWND>(window_->winId());
            fi.dwFlags = FLASHW_ALL | FLASHW_TIMERNOFG;
            fi.uCount = 0;
            fi.dwTimeout = 0;
            ::FlashWindowEx(&fi);
        }
#else
        if (window_) QGuiApplication::alert(window_, 0);
#endif
    }
    if (tray_ && trayBlinkTimer_ && !trayBlinkTimer_->isActive()) {
        trayBlinkOn_ = true;
        tray_->setIcon(unreadTrayIcon());
        tray_->setToolTip(QStringLiteral("邻犀 · 有新消息"));
        trayBlinkTimer_->start();
    }
}

void AppController::stopTaskbarFlash() {
    if (taskbarFlashing_) {
#ifdef Q_OS_WIN
        if (window_) {
            FLASHWINFO fi{};
            fi.cbSize = sizeof(fi);
            fi.hwnd = reinterpret_cast<HWND>(window_->winId());
            fi.dwFlags = FLASHW_STOP;
            ::FlashWindowEx(&fi);
        }
#endif
        taskbarFlashing_ = false;
    }
    if (trayBlinkTimer_ && trayBlinkTimer_->isActive()) trayBlinkTimer_->stop();
    updateTrayState();
}

void AppController::updateTrayState() {
    if (!tray_) return;
    const int total = conversations_ ? conversations_->totalUnread() : 0;
    tray_->setIcon(total > 0 ? unreadTrayIcon() : appLogoIcon());
    tray_->setToolTip(total > 0 ? QStringLiteral("邻犀 · %1 条未读消息").arg(total)
                                : QStringLiteral("邻犀"));
}

// ---------------- search / files ----------------

void AppController::searchChanged(const QString& queryRaw) {
    const QString q = queryRaw.trimmed();
    const uint64_t seq = ++searchSeq_;
    searchResults_.clear();
    matchedSearchFiles_.clear();
    searchCoreOk_ = false;
    searchFilesOk_ = false;
    searchCoreResult_ = ipc::SearchResult{};
    emit searchResultsChanged();
    if (q.isEmpty()) return;

    AppRequest req;
    req.kind = AppRequest::Kind::Search;
    req.text1 = ss(q);
    ipc_->request(req, [this, seq](const AppResponse& r) {
        if (seq != searchSeq_) return;
        searchCoreOk_ = true;
        if (r.ok) {
            if (const auto* res = std::get_if<ipc::SearchResult>(&r.result))
                searchCoreResult_ = *res;
        }
        rebuildSearchResults();
    });

    AppRequest freq;
    freq.kind = AppRequest::Kind::ListAttachments;
    freq.text1.clear();
    ipc_->request(freq, [this, seq, q](const AppResponse& r) {
        if (seq != searchSeq_) return;
        searchFilesOk_ = true;
        matchedSearchFiles_.clear();
        if (r.ok) {
            if (const auto* list = std::get_if<ipc::AttachmentList>(&r.result)) {
                for (const auto& a : list->attachments)
                    if (qs(a.file_name).contains(q, Qt::CaseInsensitive))
                        matchedSearchFiles_.push_back(a);
            }
        }
        rebuildSearchResults();
    });
}

void AppController::rebuildSearchResults() {
    QVariantList out;
    auto addHeader = [&](const QString& text, const QString& category) {
        out.append(QVariantMap{{QStringLiteral("kind"), QStringLiteral("header")},
                               {QStringLiteral("category"), category},
                               {QStringLiteral("title"), text}});
    };
    if (searchCoreOk_) {
        if (!searchCoreResult_.contacts.empty()) {
            addHeader(QStringLiteral("联系人 · %1").arg(searchCoreResult_.contacts.size()),
                      QStringLiteral("contacts"));
            for (const auto& c : searchCoreResult_.contacts) {
                out.append(QVariantMap{
                    {QStringLiteral("kind"), QStringLiteral("contact")},
                    {QStringLiteral("category"), QStringLiteral("contacts")},
                    {QStringLiteral("id"), qs(c.user_id)},
                    {QStringLiteral("title"),
                     displayNameForContact(qs(c.nickname), qs(c.remark), qs(c.user_id))},
                    {QStringLiteral("subtitle"), QStringLiteral("ID：") + qs(c.user_id)},
                    {QStringLiteral("avatarKey"), qs(c.user_id)},
                    {QStringLiteral("isGroup"), false}});
            }
        }
        if (!searchCoreResult_.groups.empty()) {
            addHeader(QStringLiteral("群聊 · %1").arg(searchCoreResult_.groups.size()),
                      QStringLiteral("groups"));
            for (const auto& g : searchCoreResult_.groups) {
                out.append(QVariantMap{
                    {QStringLiteral("kind"), QStringLiteral("group")},
                    {QStringLiteral("category"), QStringLiteral("groups")},
                    {QStringLiteral("id"), qs(g.conv_id)},
                    {QStringLiteral("uuid"), QString()},
                    {QStringLiteral("title"), qs(g.title)},
                    {QStringLiteral("subtitle"), qs(g.last_msg_preview)},
                    {QStringLiteral("avatarKey"), qs(g.conv_id)},
                    {QStringLiteral("isGroup"), true}});
            }
        }
        if (!searchCoreResult_.messages.empty()) {
            addHeader(QStringLiteral("消息 · %1").arg(searchCoreResult_.messages.size()),
                      QStringLiteral("messages"));
            for (const auto& m : searchCoreResult_.messages) {
                const QString convId = qs(m.conv_id);
                QString convName = convId;
                for (const auto& c : allConversations_)
                    if (qs(c.conv_id) == convId) convName = convTitle(c);
                const bool isGroup = convId.startsWith(QStringLiteral("group:"));
                out.append(QVariantMap{
                    {QStringLiteral("kind"), QStringLiteral("message")},
                    {QStringLiteral("category"), QStringLiteral("messages")},
                    {QStringLiteral("id"), convId},
                    {QStringLiteral("uuid"), qs(m.msg_uuid)},
                    {QStringLiteral("title"), convName},
                    {QStringLiteral("subtitle"), qs(m.text)},
                    {QStringLiteral("avatarKey"), isGroup ? convId : qs(m.sender_id)},
                    {QStringLiteral("isGroup"), isGroup}});
            }
        }
    }
    if (searchFilesOk_ && !matchedSearchFiles_.isEmpty()) {
        addHeader(QStringLiteral("文件 · %1").arg(matchedSearchFiles_.size()),
                  QStringLiteral("files"));
        for (int i = 0; i < matchedSearchFiles_.size(); ++i) {
            const auto& a = matchedSearchFiles_.at(i);
            out.append(QVariantMap{
                {QStringLiteral("kind"), QStringLiteral("file")},
                {QStringLiteral("category"), QStringLiteral("files")},
                {QStringLiteral("fileIndex"), i},
                {QStringLiteral("title"), qs(a.file_name)},
                {QStringLiteral("subtitle"), a.is_image ? QStringLiteral("图片")
                                                       : formatFileSize(a.file_size)},
                {QStringLiteral("isGroup"), false}});
        }
    }
    searchResults_ = out;
    emit searchResultsChanged();
}

void AppController::openSearchResult(const QVariantMap& item) {
    const QString kind = item.value(QStringLiteral("kind")).toString();
    if (kind == QStringLiteral("contact")) {
        openDirectChat(item.value(QStringLiteral("id")).toString(),
                       item.value(QStringLiteral("title")).toString());
    } else if (kind == QStringLiteral("group") || kind == QStringLiteral("message")) {
        selectConversation(item.value(QStringLiteral("id")).toString(),
                           item.value(QStringLiteral("uuid")).toString());
    } else if (kind == QStringLiteral("file")) {
        const int idx = item.value(QStringLiteral("fileIndex")).toInt();
        if (idx >= 0 && idx < matchedSearchFiles_.size())
            openAttachment(matchedSearchFiles_.at(idx), false, currentConvId_);
    }
}

void AppController::rebuildFiles() {
    QVector<Attachment> filtered;
    const QString q = filesFilterQuery_.trimmed();
    for (const auto& a : allFiles_) {
        if (filesFilterKind_ == QStringLiteral("files") && a.is_image) continue;
        if (filesFilterKind_ == QStringLiteral("images") && !a.is_image) continue;
        if (!q.isEmpty() && !qs(a.file_name).contains(q, Qt::CaseInsensitive)) continue;
        filtered.push_back(a);
    }
    files_->setAttachments(filtered);
}

void AppController::setFilesFilter(const QString& kind, const QString& query) {
    filesFilterKind_ = kind.isEmpty() ? QStringLiteral("all") : kind;
    filesFilterQuery_ = query;
    rebuildFiles();
}

void AppController::reloadFiles() { loadFiles(); }

void AppController::loadChatFiles(const QString& convId, bool currentOnly) {
    chatFilesConvId_ = currentOnly ? convId : QString();
    chatFilesCurrentOnly_ = currentOnly && !convId.isEmpty();
    chatFilesTitle_ = QStringLiteral("聊天文件");
    if (!chatFilesConvId_.isEmpty()) {
        for (const auto& c : allConversations_) {
            if (qs(c.conv_id) == chatFilesConvId_) {
                chatFilesTitle_ = QStringLiteral("聊天文件 · %1").arg(convTitle(c));
                break;
            }
        }
    }
    chatFilesAll_.clear();
    chatFiles_->clear();
    emit chatFilesChanged();
    AppRequest req;
    req.kind = AppRequest::Kind::ListAttachments;
    req.text1 = chatFilesCurrentOnly_ ? ss(chatFilesConvId_) : std::string();
    const QString scopeConv = chatFilesConvId_;
    const bool scopeCurrent = chatFilesCurrentOnly_;
    ipc_->request(req, [this, scopeConv, scopeCurrent](const AppResponse& r) {
        if (chatFilesConvId_ != scopeConv || chatFilesCurrentOnly_ != scopeCurrent) return;
        if (!r.ok) return;
        const auto* list = std::get_if<ipc::AttachmentList>(&r.result);
        if (!list) return;
        chatFilesAll_.clear();
        for (const auto& a : list->attachments) chatFilesAll_.push_back(a);
        rebuildChatFiles();
        emit chatFilesChanged();
    });
}

void AppController::rebuildChatFiles() {
    QVector<Attachment> filtered;
    const QString q = chatFilesFilterQuery_.trimmed();
    for (const auto& a : chatFilesAll_) {
        if (chatFilesFilterKind_ == QStringLiteral("files") && a.is_image) continue;
        if (chatFilesFilterKind_ == QStringLiteral("images") && !a.is_image) continue;
        if (!q.isEmpty() && !qs(a.file_name).contains(q, Qt::CaseInsensitive)) continue;
        filtered.push_back(a);
    }
    chatFiles_->setAttachments(filtered);
}

void AppController::setChatFilesFilter(const QString& kind, const QString& query) {
    chatFilesFilterKind_ = kind.isEmpty() ? QStringLiteral("all") : kind;
    chatFilesFilterQuery_ = query;
    rebuildChatFiles();
}

void AppController::locateMessageInChat(const QString& convId, const QString& msgUuid) {
    if (convId.isEmpty() || msgUuid.isEmpty()) return;
    selectConversation(convId, msgUuid);
}

// ---------------- contacts / groups ----------------

void AppController::directorySearch(const QString& query) {
    AppRequest req;
    req.kind = AppRequest::Kind::ListDirectory;
    req.text1 = ss(query.trimmed());
    ipc_->request(req, [this](const AppResponse& r) {
        directoryResults_.clear();
        if (!r.ok) {
            emit directoryResultsChanged();
            return;
        }
        const auto* list = std::get_if<ipc::ContactList>(&r.result);
        if (list) {
            QSet<QString> known;
            for (const auto& c : contactList_) known.insert(qs(c.user_id));
            for (const auto& c : list->contacts) {
                const QString uid = qs(c.user_id);
                if (uid == myId_) continue;
                directoryResults_.append(QVariantMap{
                    {QStringLiteral("userId"), uid},
                    {QStringLiteral("nickname"), qs(c.nickname)},
                    {QStringLiteral("exists"), known.contains(uid)}});
            }
        }
        emit directoryResultsChanged();
    });
}

void AppController::addContact(const QString& userId, const QString& nickname) {
    if (userId.trimmed().isEmpty()) return;
    AppRequest req;
    req.kind = AppRequest::Kind::AddContact;
    req.text1 = ss(userId.trimmed());
    req.text2 = ss(nickname.trimmed());
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) {
            emit toast(QStringLiteral("添加失败：") + qs(r.error), 1);
            return;
        }
        if (const auto* c = std::get_if<ipc::Contact>(&r.result)) handleContactChanged(*c);
        emit toast(QStringLiteral("联系人已添加"), 0);
    });
}

void AppController::setGroupInfoFrom(const Group& g) {
    const QString gid = qs(g.group_id);
    QVariantList members;
    QString myRole;
    for (const auto& m : g.members) {
        const QString role = qs(m.role);
        QString roleLabel = QStringLiteral("成员");
        if (role == QStringLiteral("owner")) roleLabel = QStringLiteral("群主");
        else if (role == QStringLiteral("admin")) roleLabel = QStringLiteral("管理员");
        const QString uid = qs(m.user_id);
        if (uid == myId_) myRole = role;
        members.append(QVariantMap{
            {QStringLiteral("userId"), uid},
            {QStringLiteral("name"), qs(m.nickname.empty() ? m.user_id : m.nickname)},
            {QStringLiteral("role"), role},
            {QStringLiteral("roleLabel"), roleLabel},
            {QStringLiteral("avatarKey"), uid},
            {QStringLiteral("isSelf"), uid == myId_}});
    }
    const bool isOwner = qs(g.owner_id) == myId_;
    const bool canManage = isOwner || myRole == QStringLiteral("admin");
    groupInfo_ = QVariantMap{{QStringLiteral("convId"), QStringLiteral("group:") + gid},
                             {QStringLiteral("groupId"), gid},
                             {QStringLiteral("name"), qs(g.name)},
                             {QStringLiteral("announcement"), qs(g.announcement)},
                             {QStringLiteral("myAlias"), qs(g.my_alias)},
                             {QStringLiteral("ownerId"), qs(g.owner_id)},
                             {QStringLiteral("isOwner"), isOwner},
                             {QStringLiteral("canManage"), canManage},
                             {QStringLiteral("memberCount"), members.size()},
                             {QStringLiteral("members"), members}};
    emit groupInfoChanged();
}

void AppController::requestGroupInfo(const QString& convId) {
    if (convId.isEmpty()) return;
    const QString gid = convId.startsWith(QStringLiteral("group:")) ? convId.mid(6) : convId;
    if (groups_.contains(gid)) {
        setGroupInfoFrom(groups_.value(gid));
        return;
    }
    AppRequest req;
    req.kind = AppRequest::Kind::GroupDetail;
    req.text1 = ss(gid);
    ipc_->request(req, [this, gid](const AppResponse& r) {
        if (!r.ok) {
            emit toast(QStringLiteral("加载群信息失败：") + qs(r.error), 1);
            return;
        }
        const auto* g = std::get_if<ipc::Group>(&r.result);
        if (!g) return;
        groups_.insert(gid, *g);
        setGroupInfoFrom(*g);
    });
}

void AppController::requestChatInfo(const QString& convId) {
    if (convId.isEmpty()) return;
    for (const auto& c : allConversations_) {
        if (qs(c.conv_id) != convId) continue;
        chatInfo_ = QVariantMap{{QStringLiteral("convId"), convId},
                                {QStringLiteral("title"), convTitle(c)},
                                {QStringLiteral("peerId"), qs(c.peer_id)},
                                {QStringLiteral("isGroup"), c.conv_type == "group"},
                                {QStringLiteral("pinned"), c.pinned},
                                {QStringLiteral("muted"), c.muted}};
        emit chatInfoChanged();
        return;
    }
    const bool isGroup = convId.startsWith(QStringLiteral("group:"));
    const QString peer = convId.startsWith(QStringLiteral("direct:")) ? convId.mid(7) : QString();
    QString title = peer.isEmpty() ? convId : peer;
    for (const auto& ct : contactList_) {
        if (qs(ct.user_id) == peer) {
            title = displayNameForContact(qs(ct.nickname), qs(ct.remark), peer);
            break;
        }
    }
    chatInfo_ = QVariantMap{{QStringLiteral("convId"), convId},
                            {QStringLiteral("title"), title},
                            {QStringLiteral("peerId"), peer},
                            {QStringLiteral("isGroup"), isGroup},
                            {QStringLiteral("pinned"), false},
                            {QStringLiteral("muted"), false}};
    emit chatInfoChanged();
}

QVariantList AppController::groupMemberCandidates(const QString& convId) const {
    const QString gid = convId.startsWith(QStringLiteral("group:")) ? convId.mid(6) : convId;
    QSet<QString> exclude;
    exclude.insert(myId_);
    if (groups_.contains(gid)) {
        for (const auto& m : groups_[gid].members) exclude.insert(qs(m.user_id));
    }
    QVariantList out;
    for (const auto& ct : contactList_) {
        const QString uid = qs(ct.user_id);
        if (exclude.contains(uid)) continue;
        out.append(QVariantMap{
            {QStringLiteral("userId"), uid},
            {QStringLiteral("title"), displayNameForContact(qs(ct.nickname), qs(ct.remark), uid)},
            {QStringLiteral("avatarKey"), uid}});
    }
    return out;
}

void AppController::createGroup(const QString& nameRaw, const QVariantList& memberIds) {
    const QString name = nameRaw.trimmed().isEmpty() ? QStringLiteral("群聊") : nameRaw.trimmed();
    AppRequest req;
    req.kind = AppRequest::Kind::CreateGroup;
    req.text1 = ss(name);
    for (const auto& v : memberIds) {
        const QString id = v.toString();
        if (!id.isEmpty()) req.items.push_back(ss(id));
    }
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) {
            emit toast(QStringLiteral("创建失败：") + qs(r.error), 1);
            return;
        }
        const auto* g = std::get_if<ipc::Group>(&r.result);
        if (!g) return;
        handleGroupChanged(*g);
        const QString convId = QStringLiteral("group:") + qs(g->group_id);
        Conversation c;
        c.conv_id = ss(convId);
        c.conv_type = "group";
        c.title = g->name;
        for (const auto& m : g->members) c.member_ids.push_back(m.user_id);
        upsertConversation(c);
        selectConversation(convId);
    });
}

void AppController::updateGroupAnnouncement(const QString& convId, const QString& text) {
    const QString gid = convId.startsWith(QStringLiteral("group:")) ? convId.mid(6) : convId;
    QString name;
    if (groups_.contains(gid)) name = qs(groups_[gid].name);
    else if (groupInfo_.value(QStringLiteral("convId")).toString() == convId)
        name = groupInfo_.value(QStringLiteral("name")).toString();
    AppRequest req;
    req.kind = AppRequest::Kind::UpdateGroup;
    req.text1 = ss(gid);
    req.text2 = ss(name);
    req.text3 = ss(text);
    ipc_->request(req, [this, gid](const AppResponse& r) {
        if (!r.ok) {
            emit toast(qs(r.error), 1);
            return;
        }
        emit toast(QStringLiteral("公告已更新"), 0);
        if (const auto* g = std::get_if<ipc::Group>(&r.result)) {
            groups_.insert(gid, *g);
            setGroupInfoFrom(*g);
            handleGroupChanged(*g);
        }
    });
}

void AppController::updateGroupAlias(const QString& convId, const QString& alias) {
    const QString gid = convId.startsWith(QStringLiteral("group:")) ? convId.mid(6) : convId;
    AppRequest req;
    req.kind = AppRequest::Kind::UpdateGroup;
    req.text1 = ss(gid);
    req.text4 = ss(alias);
    ipc_->request(req, [this, gid](const AppResponse& r) {
        if (!r.ok) {
            emit toast(qs(r.error), 1);
            return;
        }
        emit toast(QStringLiteral("昵称已更新"), 0);
        if (const auto* g = std::get_if<ipc::Group>(&r.result)) {
            groups_.insert(gid, *g);
            setGroupInfoFrom(*g);
            handleGroupChanged(*g);
        }
    });
}

void AppController::groupAddMembers(const QString& convId, const QVariantList& memberIds) {
    const QString gid = convId.startsWith(QStringLiteral("group:")) ? convId.mid(6) : convId;
    AppRequest req;
    req.kind = AppRequest::Kind::GroupMemberOp;
    req.text1 = ss(gid);
    req.text2 = "add";
    for (const auto& v : memberIds) {
        const QString id = v.toString();
        if (!id.isEmpty()) req.items.push_back(ss(id));
    }
    ipc_->request(req, [this, gid](const AppResponse& r) {
        if (!r.ok) {
            emit toast(QStringLiteral("添加失败：") + qs(r.error), 1);
            return;
        }
        emit toast(QStringLiteral("已添加成员"), 0);
        if (const auto* g = std::get_if<ipc::Group>(&r.result)) {
            groups_.insert(gid, *g);
            setGroupInfoFrom(*g);
            handleGroupChanged(*g);
        }
    });
}

void AppController::groupRemoveMember(const QString& convId, const QString& userId) {
    const QString gid = convId.startsWith(QStringLiteral("group:")) ? convId.mid(6) : convId;
    AppRequest req;
    req.kind = AppRequest::Kind::GroupMemberOp;
    req.text1 = ss(gid);
    req.text2 = "remove";
    req.items.push_back(ss(userId));
    ipc_->request(req, [this, gid](const AppResponse& r) {
        if (!r.ok) {
            emit toast(QStringLiteral("移出失败：") + qs(r.error), 1);
            return;
        }
        emit toast(QStringLiteral("已移出成员"), 0);
        if (const auto* g = std::get_if<ipc::Group>(&r.result)) {
            groups_.insert(gid, *g);
            setGroupInfoFrom(*g);
            handleGroupChanged(*g);
        }
    });
}

void AppController::groupLeave(const QString& convId) {
    const QString gid = convId.startsWith(QStringLiteral("group:")) ? convId.mid(6) : convId;
    AppRequest req;
    req.kind = AppRequest::Kind::GroupMemberOp;
    req.text1 = ss(gid);
    req.text2 = "leave";
    ipc_->request(req, [this, convId](const AppResponse& r) {
        if (!r.ok) {
            emit toast(qs(r.error), 1);
            return;
        }
        removeConversationLocal(convId);
        groupInfo_.clear();
        emit groupInfoChanged();
    });
}

void AppController::groupDissolve(const QString& convId) {
    const QString gid = convId.startsWith(QStringLiteral("group:")) ? convId.mid(6) : convId;
    AppRequest req;
    req.kind = AppRequest::Kind::GroupMemberOp;
    req.text1 = ss(gid);
    req.text2 = "dissolve";
    ipc_->request(req, [this, convId](const AppResponse& r) {
        if (!r.ok) {
            emit toast(qs(r.error), 1);
            return;
        }
        removeConversationLocal(convId);
        groupInfo_.clear();
        emit groupInfoChanged();
    });
}

// ---------------- profile / settings actions ----------------

QString AppController::pickAvatarFromUrl(const QString& url) {
    const QString path = localPath(url);
    QImage img(path);
    if (img.isNull()) {
        emit toast(QStringLiteral("无法读取所选图片"), 1);
        return {};
    }
    const QString encoded = encodeAvatarImage(img);
    if (encoded.isEmpty()) {
        emit toast(QStringLiteral("图片处理后仍过大，请换一张图片"), 1);
        return {};
    }
    return encoded;
}

void AppController::setDraftAvatar(const QString& nickname, const QString& spec) {
    AvatarStore::instance().setUser(QStringLiteral("__draft__"), spec,
                                    nickname.trimmed().isEmpty() ? myId_ : nickname.trimmed());
    updateAvatarRevision();
}

void AppController::saveProfile(const QString& nickname, const QString& avatarSpec,
                                const QString& groupId) {
    if (!loggedIn_) return;
    const QString nextNick = nickname.trimmed();
    if (nextNick.isEmpty()) {
        emit toast(QStringLiteral("昵称不能为空"), 1);
        return;
    }
    const QString targetGroup = groupId.trimmed();
    const QString prevGroup = contactGroupFor(myId_);

    auto commitProfile = [this, nextNick, avatarSpec]() {
        AppRequest req;
        req.kind = AppRequest::Kind::UpdateProfile;
        req.text1 = ss(nextNick);
        req.text2 = ss(avatarSpec);
        ipc_->request(req, [this, nextNick, avatarSpec](const AppResponse& r) {
            if (!r.ok) {
                emit toast(QStringLiteral("保存个人资料失败：") + qs(r.error), 1);
                return;
            }
            if (const auto* acc = std::get_if<ipc::Account>(&r.result)) {
                myNick_ = qs(acc->nickname);
                myAvatar_ = qs(acc->avatar);
            } else {
                myNick_ = nextNick;
                myAvatar_ = avatarSpec;
            }
            AvatarStore::instance().setUser(myId_, myAvatar_, myNick_);
            updateAvatarRevision();
            emit profileChanged();
            rebuildContacts();
            conversations_->refreshAll();
            messages_->refreshAll();
            emit toast(QStringLiteral("个人资料已更新"), 0);
        });
    };

    if (targetGroup != prevGroup) {
        const std::string myStdId = ss(myId_);
        for (auto& g : contactGroups_) {
            auto& ids = g.member_ids;
            ids.erase(std::remove(ids.begin(), ids.end(), myStdId), ids.end());
        }
        if (!targetGroup.isEmpty()) {
            bool placed = false;
            for (auto& g : contactGroups_) {
                if (qs(g.group_id) == targetGroup || qs(g.name) == targetGroup) {
                    g.member_ids.push_back(myStdId);
                    placed = true;
                    break;
                }
            }
            if (!placed) {
                ipc::ContactGroup g;
                g.group_id = ss(targetGroup);
                g.name = ss(targetGroup);
                g.member_ids.push_back(myStdId);
                contactGroups_.push_back(g);
            }
        }
        rebuildContacts();
        emit contactGroupsChanged();
        emit profileChanged();
        persistContactGroups(targetGroup, [this, commitProfile](bool ok) {
            if (!ok) return;
            commitProfile();
        });
    } else {
        commitProfile();
    }
}

// ---------------- viewer / print / screenshot ----------------

#ifdef LANWECHAT_HAS_PRINTSUPPORT
static void drawPrintPageImage(QPainter& p, const QRectF& pageRect, const QImage& srcImg,
                               bool autoFill, bool autoRotate) {
    if (srcImg.isNull() || pageRect.width() <= 0 || pageRect.height() <= 0) return;
    QImage img = srcImg;
    const bool pageWide = pageRect.width() > pageRect.height();
    const bool imgWide = img.width() > img.height();
    if (autoRotate && (pageWide != imgWide)) {
        QTransform tr;
        tr.rotate(90);
        img = img.transformed(tr, Qt::SmoothTransformation);
    }
    const qreal margin = autoFill ? 0.0 : qMin(pageRect.width(), pageRect.height()) * 0.045;
    const QRectF targetArea = pageRect.adjusted(margin, margin, -margin, -margin);
    if (targetArea.width() <= 0 || targetArea.height() <= 0) return;
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setClipRect(targetArea);
    QSizeF drawSize(img.size());
    drawSize.scale(targetArea.size(), autoFill ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio);
    const QRectF dest(targetArea.center().x() - drawSize.width() / 2.0,
                      targetArea.center().y() - drawSize.height() / 2.0,
                      drawSize.width(), drawSize.height());
    p.drawImage(dest, img);
    p.restore();
}

static QPageSize printPageSizeFromKey(const QString& key) {
    if (key == QStringLiteral("A3")) return QPageSize(QPageSize::A3);
    if (key == QStringLiteral("A5")) return QPageSize(QPageSize::A5);
    if (key == QStringLiteral("B5")) return QPageSize(QPageSize::JisB5);
    if (key == QStringLiteral("Letter")) return QPageSize(QPageSize::Letter);
    return QPageSize(QPageSize::A4);
}
#endif

QVariantList AppController::printers() const {
    QVariantList out;
#ifdef LANWECHAT_HAS_PRINTSUPPORT
    const auto list = QPrinterInfo::availablePrinters();
    for (const auto& pi : list) {
        out.append(QVariantMap{{QStringLiteral("id"), pi.printerName()},
                               {QStringLiteral("name"), pi.printerName()},
                               {QStringLiteral("isDefault"), pi.isDefault()}});
    }
#else
    Q_UNUSED(out);
#endif
    return out;
}

QString AppController::defaultPrinterName() const {
#ifdef LANWECHAT_HAS_PRINTSUPPORT
    return QPrinterInfo::defaultPrinterName();
#else
    return {};
#endif
}

bool AppController::printImage(const QString& path, const QString& printerName, int copies,
                               const QString& paperSize, bool landscape, bool autoFill,
                               bool autoRotate) {
#ifdef LANWECHAT_HAS_PRINTSUPPORT
    const QImage img(localPath(path));
    if (img.isNull()) {
        emit toast(QStringLiteral("无法读取图片"), 1);
        return false;
    }
    QPrinterInfo info;
    if (!printerName.isEmpty() && printerName != QStringLiteral("__SYSTEM_PRINT__"))
        info = QPrinterInfo::printerInfo(printerName);
    if (info.isNull()) info = QPrinterInfo::defaultPrinter();
    if (info.isNull()) {
        emit toast(QStringLiteral("未找到可用打印机"), 1);
        return false;
    }
    QPrinter printer(info, QPrinter::HighResolution);
    printer.setDocName(QFileInfo(path).completeBaseName().isEmpty()
                           ? QStringLiteral("邻犀图片")
                           : QFileInfo(path).completeBaseName());
    printer.setCopyCount(qMax(1, copies));
    printer.setPageSize(printPageSizeFromKey(paperSize));
    printer.setPageOrientation(landscape ? QPageLayout::Landscape : QPageLayout::Portrait);
    printer.setFullPage(autoFill);
    QPainter painter;
    if (!painter.begin(&printer)) {
        emit toast(QStringLiteral("无法连接所选打印机"), 1);
        return false;
    }
    drawPrintPageImage(painter, QRectF(painter.viewport()), img, autoFill, autoRotate);
    painter.end();
    emit toast(QStringLiteral("已发送到打印机"), 0);
    return true;
#else
    Q_UNUSED(path);
    Q_UNUSED(printerName);
    Q_UNUSED(copies);
    Q_UNUSED(paperSize);
    Q_UNUSED(landscape);
    Q_UNUSED(autoFill);
    Q_UNUSED(autoRotate);
    emit toast(QStringLiteral("当前构建未启用打印支持"), 1);
    return false;
#endif
}

bool AppController::exportImagePdf(const QString& path, const QString& targetUrl,
                                   const QString& paperSize, bool landscape, bool autoFill,
                                   bool autoRotate) {
#ifdef LANWECHAT_HAS_PRINTSUPPORT
    const QImage img(localPath(path));
    if (img.isNull()) {
        emit toast(QStringLiteral("无法读取图片"), 1);
        return false;
    }
    const QString target = localPath(targetUrl);
    if (target.isEmpty()) {
        emit toast(QStringLiteral("请选择 PDF 保存位置"), 1);
        return false;
    }
    QPdfWriter writer(target);
    writer.setTitle(QStringLiteral("邻犀打印"));
    writer.setPageSize(printPageSizeFromKey(paperSize));
    writer.setPageOrientation(landscape ? QPageLayout::Landscape : QPageLayout::Portrait);
    if (autoFill) writer.setPageMargins(QMarginsF(0, 0, 0, 0));
    QPainter painter(&writer);
    if (!painter.isActive()) {
        emit toast(QStringLiteral("无法创建 PDF 文件"), 1);
        return false;
    }
    drawPrintPageImage(painter, QRectF(painter.viewport()), img, autoFill, autoRotate);
    painter.end();
    emit toast(QStringLiteral("已导出 PDF 文件"), 0);
    return true;
#else
    Q_UNUSED(path);
    Q_UNUSED(targetUrl);
    Q_UNUSED(paperSize);
    Q_UNUSED(landscape);
    Q_UNUSED(autoFill);
    Q_UNUSED(autoRotate);
    emit toast(QStringLiteral("当前构建未启用 PDF 导出"), 1);
    return false;
#endif
}

QString AppController::startScreenshot() {
    if (currentConvId_.isEmpty()) {
        emit toast(QStringLiteral("请先选择一个会话"), 1);
        return {};
    }
    if (screenshotActive_) return {};
    screenshotActive_ = true;
    QPointer<QQuickWindow> guard = window_;
    if (guard) guard->hide();
    QTimer::singleShot(220, this, [this]() {
        QScreen* screen = QGuiApplication::primaryScreen();
        if (!screen) {
            screenshotActive_ = false;
            emit toast(QStringLiteral("无法获取屏幕"), 1);
            if (window_) {
                window_->show();
                window_->raise();
            }
            return;
        }
        const QRect g = screen->geometry();
        QPixmap pm = screen->grabWindow(0, 0, 0, g.width(), g.height());
        if (pm.isNull()) {
            screenshotActive_ = false;
            emit toast(QStringLiteral("截屏失败"), 1);
            if (window_) {
                window_->show();
                window_->raise();
            }
            return;
        }
        const QString path =
            QDir::tempPath() + QStringLiteral("/lanwechat_shot_%1.png")
                                   .arg(QDateTime::currentMSecsSinceEpoch());
        if (!pm.save(path, "PNG")) {
            screenshotActive_ = false;
            emit toast(QStringLiteral("截屏保存失败"), 1);
            if (window_) {
                window_->show();
                window_->raise();
            }
            return;
        }
        emit screenshotReady(path, g.x(), g.y(), g.width(), g.height());
    });
    return {};
}

void AppController::endScreenshot() {
    screenshotActive_ = false;
    if (window_) {
        window_->show();
        window_->raise();
        window_->requestActivate();
    }
}


bool AppController::copyFileTo(const QString& sourcePath, const QString& targetUrl) {
    const QString src = localPath(sourcePath);
    const QString dst = localPath(targetUrl);
    if (src.isEmpty() || dst.isEmpty() || src == dst) return false;
    QFile::remove(dst);
    return QFile::copy(src, dst);
}

QString AppController::prepareScreenshotMosaic(const QString& sourcePath, int logicalW,
                                               int logicalH, int blockSize) {
    const QString src = localPath(sourcePath);
    QImage img(src);
    if (img.isNull()) return {};
    const int targetW = logicalW > 0 ? logicalW : img.width();
    const int targetH = logicalH > 0 ? logicalH : img.height();
    const int blk = qMax(4, blockSize);
    const int smallW = qMax(1, targetW / blk);
    const int smallH = qMax(1, targetH / blk);
    const QImage tiny =
        img.scaled(smallW, smallH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const QImage mosaic =
        tiny.scaled(targetW, targetH, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    const QString outPath = QDir::tempPath() + QStringLiteral("/lanwechat_shot_mosaic_%1.png")
                                                   .arg(QDateTime::currentMSecsSinceEpoch());
    if (!mosaic.save(outPath, "PNG")) return {};
    return outPath;
}

QString AppController::renderScreenshot(const QString& sourcePath, int sx, int sy, int sw, int sh,
                                        double logicalW, double logicalH, const QVariantList& marks) {
    QImage img(localPath(sourcePath));
    if (img.isNull() || sw <= 0 || sh <= 0) return {};
    const double scaleX = logicalW > 0 ? img.width() / logicalW : 1.0;
    const double scaleY = logicalH > 0 ? img.height() / logicalH : 1.0;
    sx = qBound(0, int(qRound(sx * scaleX)), img.width() - 1);
    sy = qBound(0, int(qRound(sy * scaleY)), img.height() - 1);
    sw = qBound(1, int(qRound(sw * scaleX)), img.width() - sx);
    sh = qBound(1, int(qRound(sh * scaleY)), img.height() - sy);
    QImage out = img.copy(sx, sy, sw, sh).convertToFormat(QImage::Format_ARGB32);
    QImage mosaicCrop;
    auto ensureMosaicCrop = [&]() {
        if (!mosaicCrop.isNull()) return;
        const int baseW = logicalW > 0 ? qRound(logicalW) : img.width();
        const int baseH = logicalH > 0 ? qRound(logicalH) : img.height();
        const int smallW = qMax(1, baseW / 12);
        const int smallH = qMax(1, baseH / 12);
        const QImage tiny =
            img.scaled(smallW, smallH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        const QImage fullMosaic =
            tiny.scaled(img.size(), Qt::IgnoreAspectRatio, Qt::FastTransformation);
        mosaicCrop = fullMosaic.copy(sx, sy, sw, sh).convertToFormat(QImage::Format_ARGB32);
    };
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    auto tx = [&](double x) { return x * scaleX - sx; };
    auto ty = [&](double y) { return y * scaleY - sy; };
    QPen pen(QColor("#FF453A"), 3.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    for (const auto& mv : marks) {
        const QVariantMap m = mv.toMap();
        const QString tool = m.value(QStringLiteral("tool")).toString();
        if (tool == QStringLiteral("pen")) {
            p.setPen(pen);
            const QVariantList pts = m.value(QStringLiteral("points")).toList();
            QPainterPath path;
            bool started = false;
            for (int i = 0; i < pts.size(); ++i) {
                double px = 0.0;
                double py = 0.0;
                const QVariant& pv = pts.at(i);
                if (pv.typeId() == QMetaType::QVariantMap) {
                    const QVariantMap pm = pv.toMap();
                    if (!pm.contains(QStringLiteral("x")) || !pm.contains(QStringLiteral("y"))) continue;
                    px = pm.value(QStringLiteral("x")).toDouble();
                    py = pm.value(QStringLiteral("y")).toDouble();
                } else {
                    const QVariantList pt = pv.toList();
                    if (pt.size() < 2) continue;
                    px = pt.at(0).toDouble();
                    py = pt.at(1).toDouble();
                }
                const QPointF q(tx(px), ty(py));
                if (!started) {
                    path.moveTo(q);
                    started = true;
                } else {
                    path.lineTo(q);
                }
            }
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
        } else if (tool == QStringLiteral("rect")) {
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            const double x1 = tx(m.value(QStringLiteral("x1")).toDouble());
            const double y1 = ty(m.value(QStringLiteral("y1")).toDouble());
            const double x2 = tx(m.value(QStringLiteral("x2")).toDouble());
            const double y2 = ty(m.value(QStringLiteral("y2")).toDouble());
            p.drawRect(QRectF(QPointF(x1, y1), QPointF(x2, y2)).normalized());
        } else if (tool == QStringLiteral("arrow")) {
            p.setPen(pen);
            p.setBrush(QColor("#FF453A"));
            const QPointF a(tx(m.value(QStringLiteral("x1")).toDouble()),
                            ty(m.value(QStringLiteral("y1")).toDouble()));
            const QPointF b(tx(m.value(QStringLiteral("x2")).toDouble()),
                            ty(m.value(QStringLiteral("y2")).toDouble()));
            p.drawLine(a, b);
            const QLineF line(a, b);
            const double ang = std::atan2(line.dy(), line.dx());
            const double len = 14.0 * qMax(scaleX, scaleY);
            QPolygonF head;
            head << b
                 << b - QPointF(std::cos(ang - 0.5) * len, std::sin(ang - 0.5) * len)
                 << b - QPointF(std::cos(ang + 0.5) * len, std::sin(ang + 0.5) * len);
            p.drawPolygon(head);
        } else if (tool == QStringLiteral("mosaic")) {
            const double x1 = tx(m.value(QStringLiteral("x1")).toDouble());
            const double y1 = ty(m.value(QStringLiteral("y1")).toDouble());
            const double x2 = tx(m.value(QStringLiteral("x2")).toDouble());
            const double y2 = ty(m.value(QStringLiteral("y2")).toDouble());
            const QRect r = QRectF(QPointF(x1, y1), QPointF(x2, y2)).normalized().toAlignedRect();
            const QRect clipped = r.intersected(out.rect());
            if (clipped.width() >= 1 && clipped.height() >= 1) {
                ensureMosaicCrop();
                p.drawImage(clipped, mosaicCrop, clipped);
            }
        }
    }
    p.end();
    const QString path =
        QDir::tempPath() + QStringLiteral("/lanwechat_shot_crop_%1.png")
                               .arg(QDateTime::currentMSecsSinceEpoch());
    if (!out.save(path, "PNG")) return {};
    return path;
}

int AppController::messageRow(const QString& uuid) const { return messages_->indexOfUuid(uuid); }

void AppController::clearMessageHighlight() { messages_->setHighlight(QString()); }

void AppController::sendToast(const QString& text, int level) { emit toast(text, level); }

namespace {

QString ocrCacheKey(const QString& path) {
    const QFileInfo fi(path);
    return QStringLiteral("%1|%2|%3")
        .arg(fi.canonicalFilePath().isEmpty() ? fi.absoluteFilePath() : fi.canonicalFilePath())
        .arg(fi.size())
        .arg(fi.lastModified().toMSecsSinceEpoch());
}

QVariantMap ocrResultToMap(const ocr::OcrResult& res) {
    QVariantList blocks;
    blocks.reserve(res.blocks.size());
    for (const auto& b : res.blocks) {
        QVariantMap bm;
        bm.insert(QStringLiteral("text"), b.text);
        bm.insert(QStringLiteral("x"), b.x);
        bm.insert(QStringLiteral("y"), b.y);
        bm.insert(QStringLiteral("w"), b.w);
        bm.insert(QStringLiteral("h"), b.h);
        bm.insert(QStringLiteral("line"), b.lineIndex);
        blocks.append(bm);
    }
    QVariantMap m;
    m.insert(QStringLiteral("ok"), res.ok);
    m.insert(QStringLiteral("text"), res.text);
    m.insert(QStringLiteral("engine"), res.engine);
    m.insert(QStringLiteral("error"), res.error);
    m.insert(QStringLiteral("blocks"), blocks);
    return m;
}

} // namespace

void AppController::recognizeImageText(const QString& pathOrUrl) {
    const QString path = localPath(pathOrUrl).trimmed();
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        emit toast(QStringLiteral("图片文件不存在或尚未下载完成"), 1);
        return;
    }
    const QString key = ocrCacheKey(path);
    if (ocrCache_.contains(key)) {
        const QVariantMap cached = ocrCache_.value(key);
        ++ocrSeq_;
        ocrImagePath_ = path;
        ocrBusy_ = false;
        ocrEngine_ = cached.value(QStringLiteral("engine")).toString();
        if (cached.value(QStringLiteral("ok")).toBool()) {
            ocrText_ = cached.value(QStringLiteral("text")).toString();
            ocrError_.clear();
        } else {
            ocrText_.clear();
            ocrError_ = cached.value(QStringLiteral("error")).toString();
        }
        emit ocrStateChanged();
        emit ocrDialogRequested();
        return;
    }

    const quint64 seq = ++ocrSeq_;
    ocrImagePath_ = path;
    ocrText_.clear();
    ocrEngine_.clear();
    ocrError_.clear();
    ocrBusy_ = true;
    emit ocrStateChanged();
    emit ocrDialogRequested();

    QPointer<AppController> self(this);
    QThread* worker = QThread::create([self, path, key, seq]() {
        const ocr::OcrResult res = ocr::recognizeFile(path);
        const QVariantMap mapped = ocrResultToMap(res);
        if (!self) return;
        QMetaObject::invokeMethod(
            self,
            [self, path, key, seq, mapped]() {
                if (!self) return;
                if (mapped.value(QStringLiteral("ok")).toBool()) {
                    if (!self->ocrCache_.contains(key)) {
                        self->ocrCacheOrder_.append(key);
                        while (self->ocrCacheOrder_.size() > 64) {
                            const QString oldest = self->ocrCacheOrder_.takeFirst();
                            self->ocrCache_.remove(oldest);
                        }
                    }
                    self->ocrCache_.insert(key, mapped);
                }
                if (seq == self->ocrSeq_) {
                    self->ocrBusy_ = false;
                    self->ocrEngine_ = mapped.value(QStringLiteral("engine")).toString();
                    if (mapped.value(QStringLiteral("ok")).toBool()) {
                        self->ocrText_ = mapped.value(QStringLiteral("text")).toString();
                        self->ocrError_.clear();
                    } else {
                        self->ocrText_.clear();
                        self->ocrError_ = mapped.value(QStringLiteral("error")).toString();
                    }
                    emit self->ocrStateChanged();
                }
                if (self->viewerOcrBusy_ && self->viewerOcrPath_ == path) {
                    self->viewerOcrBusy_ = false;
                    self->viewerOcrEngine_ = mapped.value(QStringLiteral("engine")).toString();
                    if (mapped.value(QStringLiteral("ok")).toBool()) {
                        self->viewerOcrText_ = mapped.value(QStringLiteral("text")).toString();
                        self->viewerOcrBlocks_ = mapped.value(QStringLiteral("blocks")).toList();
                        self->viewerOcrError_.clear();
                    } else {
                        self->viewerOcrText_.clear();
                        self->viewerOcrBlocks_.clear();
                        self->viewerOcrError_ = mapped.value(QStringLiteral("error")).toString();
                    }
                    emit self->viewerOcrChanged();
                }
            },
            Qt::QueuedConnection);
    });
    QObject::connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
}

void AppController::startViewerOcr(const QString& pathOrUrl) {
    const QString path = localPath(pathOrUrl).trimmed();
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        clearViewerOcr();
        return;
    }
    const QString key = ocrCacheKey(path);
    if (ocrCache_.contains(key)) {
        const QVariantMap cached = ocrCache_.value(key);
        ++viewerOcrSeq_;
        viewerOcrPath_ = path;
        viewerOcrBusy_ = false;
        viewerOcrEngine_ = cached.value(QStringLiteral("engine")).toString();
        viewerOcrText_ = cached.value(QStringLiteral("text")).toString();
        viewerOcrBlocks_ = cached.value(QStringLiteral("blocks")).toList();
        viewerOcrError_ = cached.value(QStringLiteral("error")).toString();
        emit viewerOcrChanged();
        return;
    }
    if (viewerOcrBusy_ && viewerOcrPath_ == path) return;

    const quint64 seq = ++viewerOcrSeq_;
    viewerOcrPath_ = path;
    viewerOcrBusy_ = true;
    viewerOcrBlocks_.clear();
    viewerOcrText_.clear();
    viewerOcrEngine_.clear();
    viewerOcrError_.clear();
    emit viewerOcrChanged();

    QPointer<AppController> self(this);
    QThread* worker = QThread::create([self, path, key, seq]() {
        const ocr::OcrResult res = ocr::recognizeFile(path);
        const QVariantMap mapped = ocrResultToMap(res);
        if (!self) return;
        QMetaObject::invokeMethod(
            self,
            [self, path, key, seq, mapped]() {
                if (!self) return;
                if (mapped.value(QStringLiteral("ok")).toBool()) {
                    if (!self->ocrCache_.contains(key)) {
                        self->ocrCacheOrder_.append(key);
                        while (self->ocrCacheOrder_.size() > 64) {
                            const QString oldest = self->ocrCacheOrder_.takeFirst();
                            self->ocrCache_.remove(oldest);
                        }
                    }
                    self->ocrCache_.insert(key, mapped);
                }
                if (seq != self->viewerOcrSeq_) return;
                self->viewerOcrBusy_ = false;
                self->viewerOcrEngine_ = mapped.value(QStringLiteral("engine")).toString();
                if (mapped.value(QStringLiteral("ok")).toBool()) {
                    self->viewerOcrText_ = mapped.value(QStringLiteral("text")).toString();
                    self->viewerOcrBlocks_ = mapped.value(QStringLiteral("blocks")).toList();
                    self->viewerOcrError_.clear();
                } else {
                    self->viewerOcrText_.clear();
                    self->viewerOcrBlocks_.clear();
                    self->viewerOcrError_ = mapped.value(QStringLiteral("error")).toString();
                }
                emit self->viewerOcrChanged();
            },
            Qt::QueuedConnection);
    });
    QObject::connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
}

void AppController::clearViewerOcr() {
    ++viewerOcrSeq_;
    viewerOcrBusy_ = false;
    viewerOcrBlocks_.clear();
    viewerOcrText_.clear();
    viewerOcrEngine_.clear();
    viewerOcrPath_.clear();
    viewerOcrError_.clear();
    emit viewerOcrChanged();
}

void AppController::showViewerOcrDialog() {
    if (viewerOcrPath_.isEmpty()) return;
    if (viewerOcrBusy_) {
        ocrImagePath_ = viewerOcrPath_;
        ocrBusy_ = true;
        ocrText_.clear();
        ocrEngine_.clear();
        ocrError_.clear();
        emit ocrStateChanged();
        emit ocrDialogRequested();
        return;
    }
    recognizeImageText(viewerOcrPath_);
}

void AppController::recognizeAttachmentText(const QString& attachmentId) {
    if (attachmentId.isEmpty()) {
        emit toast(QStringLiteral("无法定位图片附件"), 1);
        return;
    }
    const auto att = findAttachment(attachmentId);
    if (!att.has_value()) {
        emit toast(QStringLiteral("未找到该图片附件"), 1);
        return;
    }
    const QString path = qs(att->local_path);
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        emit toast(QStringLiteral("图片尚未下载到本地，请先打开或下载"), 1);
        return;
    }
    recognizeImageText(path);
}

void AppController::clearOcrResult() {
    ++ocrSeq_;
    ocrBusy_ = false;
    ocrText_.clear();
    ocrEngine_.clear();
    ocrError_.clear();
    emit ocrStateChanged();
}

void AppController::insertTextIntoComposer(const QString& text) {
    if (text.isEmpty()) return;
    emit insertComposerTextRequested(text);
}

} // namespace lw
