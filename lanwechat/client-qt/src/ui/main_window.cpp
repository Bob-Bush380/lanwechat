#include "main_window.hpp"
#include "login_window.hpp"
#include "overlays.hpp"
#include "ui_common.hpp"

#include <algorithm>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QCursor>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFormLayout>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QImageReader>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPushButton>
#include <QResizeEvent>
#include <QRegion>
#include <QScrollArea>
#include <QScreen>
#include <QSet>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>
#include <QStyleFactory>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWindow>
#include <algorithm>

#ifdef Q_OS_WIN
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#endif

namespace lanwechat::ui {

using ipc::AppRequest;
using ipc::AppResponse;
using ipc::Attachment;
using ipc::Contact;
using ipc::Conversation;
using ipc::Group;
using ipc::Message;

static QString s(const std::string& v) { return QString::fromStdString(v); }

// ---------------- NavBar ----------------

class NavBar : public QWidget {
public:
    explicit NavBar(QWidget* parent = nullptr) : QWidget(parent) {
        setObjectName(QStringLiteral("NavBar"));
        setFixedWidth(60);
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(8, 12, 8, 10);
        lay->setSpacing(6);

        avatar_ = new AvatarWidget(this);
        avatar_->setSize(38);
        avatar_->setClickable(true);
        auto* avWrap = new QHBoxLayout();
        avWrap->setContentsMargins(0, 0, 0, 8);
        avWrap->addWidget(avatar_, 0, Qt::AlignHCenter);
        lay->addLayout(avWrap);
        QObject::connect(avatar_, &AvatarWidget::clicked, this, [this]() {
            if (onAvatar) onAvatar();
        });

        addButton(lay, Icon::Chat, QStringLiteral("聊天"), 0);
        addButton(lay, Icon::Contacts, QStringLiteral("通讯录"), 1);
        addButton(lay, Icon::Folder, QStringLiteral("文件"), 2);
        lay->addStretch(1);
        addButton(lay, Icon::Settings, QStringLiteral("设置"), 3);

        dot_ = new QLabel(QStringLiteral("●"), this);
        dot_->setAlignment(Qt::AlignCenter);
        dot_->setFixedHeight(18);
        dot_->setStyleSheet(QStringLiteral("color:#7A7A7A; font-size:11px;"));
        dot_->setToolTip(QStringLiteral("未连接"));
        lay->addWidget(dot_, 0, Qt::AlignHCenter);
    }

    void setPage(int index) {
        for (int i = 0; i < items_.size(); ++i) items_[i].btn->setChecked(i == index);
    }

    void setUnread(int count) { items_[0].badge->setCount(count); }

    void setConnected(bool ok) {
        dot_->setStyleSheet(ok ? QStringLiteral("color:#07C160; font-size:11px;")
                               : QStringLiteral("color:#7A7A7A; font-size:11px;"));
        dot_->setToolTip(ok ? QStringLiteral("已连接") : QStringLiteral("未连接"));
    }

    void setIdentity(const QString& id, const QString& name) {
        avatar_->setIdentity(id.isEmpty() ? QStringLiteral("me") : id, name);
    }

    void refreshIcons() {
        for (auto& it : items_) updateIcon(it);
        setConnected(connected_);
    }

    std::function<void(int)> onPage;
    std::function<void()> onAvatar;

private:
    struct Item {
        QToolButton* btn;
        Icon icon;
        UnreadBadge* badge;
    };

    void addButton(QVBoxLayout* lay, Icon icon, const QString& tip, int index) {
        auto* btn = new QToolButton(this);
        btn->setObjectName(QStringLiteral("NavButton"));
        btn->setCheckable(true);
        btn->setAutoExclusive(true);
        btn->setFixedSize(44, 44);
        btn->setIconSize(QSize(24, 24));
        btn->setToolTip(tip);
        btn->setAccessibleName(tip);
        btn->setCursor(Qt::PointingHandCursor);
        auto* badge = new UnreadBadge(btn);
        badge->move(24, 3);
        badge->raise();
        lay->addWidget(btn, 0, Qt::AlignHCenter);
        items_.push_back({btn, icon, badge});
        QObject::connect(btn, &QToolButton::clicked, this, [this, index]() {
            setPage(index);
            if (onPage) onPage(index);
        });
        QObject::connect(btn, &QToolButton::toggled, this, [this, btn]() {
            for (auto& it : items_)
                if (it.btn == btn) updateIcon(it);
        });
        updateIcon(items_.back());
    }

    void updateIcon(Item& it) {
        const auto& t = ThemeManager::instance().theme();
        const QColor c = it.btn->isChecked() ? QColor("#FFFFFF") : QColor("#A9A9A9");
        it.btn->setIcon(makeIcon(it.icon, c, 24));
        if (it.btn->isChecked()) it.btn->setStyleSheet(QString());
    }

    QVector<Item> items_;
    AvatarWidget* avatar_ = nullptr;
    QLabel* dot_ = nullptr;
    bool connected_ = false;
};

// ---------------- SearchOverlay ----------------

class SearchOverlay : public QWidget {
public:
    SearchOverlay(ipc::IpcClient* ipc, QWidget* parent) : QWidget(parent), ipc_(ipc) {
        setAttribute(Qt::WA_StyledBackground, false);
        hide();
        panel_ = new QFrame(this);
        panel_->setObjectName(QStringLiteral("SearchPanel"));
        auto* lay = new QVBoxLayout(panel_);
        lay->setContentsMargins(18, 16, 18, 14);
        lay->setSpacing(10);
        auto* title = new QLabel(QStringLiteral("搜索"), panel_);
        title->setStyleSheet(QStringLiteral("font-size:18px; font-weight:600;"));
        lay->addWidget(title);
        edit_ = new QLineEdit(panel_);
        edit_->setObjectName(QStringLiteral("SearchBox"));
        edit_->setPlaceholderText(QStringLiteral("搜索联系人、群聊、聊天记录"));
        edit_->setMinimumHeight(38);
        lay->addWidget(edit_);
        list_ = new QListWidget(panel_);
        list_->setStyleSheet(QStringLiteral(
            "QListWidget { background: transparent; border: none; }"
            "QListWidget::item { padding: 6px 8px; border-radius: 6px; }"
            "QListWidget::item:selected { background: rgba(7,193,96,0.14); }"));
        lay->addWidget(list_, 1);
        auto* hint = new QLabel(QStringLiteral("Esc 关闭 · 回车打开第一条"), panel_);
        hint->setObjectName(QStringLiteral("Hint"));
        lay->addWidget(hint);

        debounce_ = new QTimer(this);
        debounce_->setSingleShot(true);
        debounce_->setInterval(260);
        connect(edit_, &QLineEdit::textChanged, this, [this]() { debounce_->start(); });
        connect(debounce_, &QTimer::timeout, this, [this]() { doSearch(); });
        connect(list_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
            if (!item || !onOpen) return;
            const QString kind = item->data(Qt::UserRole).toString();
            if (kind.isEmpty()) return;
            onOpen(kind, item->data(Qt::UserRole + 1).toString(),
                   item->data(Qt::UserRole + 2).toString());
            hide();
        });
        connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
                [this]() { applyStyle(); });
    }

    void open() {
        if (!parentWidget()) return;
        setGeometry(parentWidget()->rect());
        applyStyle();
        show();
        raise();
        edit_->clear();
        list_->clear();
        edit_->setFocus();
    }

    std::function<void(const QString&, const QString&, const QString&)> onOpen;

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), QColor(0, 0, 0, 110));
    }
    void resizeEvent(QResizeEvent* e) override {
        QWidget::resizeEvent(e);
        const int w = qMin(680, width() - 80);
        const int h = qMin(540, height() - 120);
        panel_->setGeometry((width() - w) / 2, 60, w, h);
    }
    void mousePressEvent(QMouseEvent* e) override {
        if (!panel_->geometry().contains(e->pos())) hide();
    }
    void keyPressEvent(QKeyEvent* e) override {
        if (e->key() == Qt::Key_Escape) hide();
        if (e->key() == Qt::Key_Return && list_->currentItem() && onOpen) {
            auto* item = list_->currentItem();
            if (!item->data(Qt::UserRole).toString().isEmpty())
                onOpen(item->data(Qt::UserRole).toString(),
                       item->data(Qt::UserRole + 1).toString(),
                       item->data(Qt::UserRole + 2).toString());
        }
        QWidget::keyPressEvent(e);
    }

private:
    void applyStyle() {
        const auto& t = ThemeManager::instance().theme();
        panel_->setStyleSheet(QStringLiteral(
                                  "QFrame#SearchPanel { background:%1; border:1px solid %2; "
                                  "border-radius:12px; }")
                                  .arg(t.cardBg.name(), t.border.name()));
        list_->setStyleSheet(QStringLiteral(
                                 "QListWidget { background: transparent; border: none; }"
                                 "QListWidget::item { padding: 6px 8px; border-radius: 6px; }"
                                 "QListWidget::item:selected { background:%1; }")
                                 .arg(t.accentSoft.name()));
    }

    void doSearch() {
        const QString q = edit_->text().trimmed();
        list_->clear();
        if (q.isEmpty()) return;
        AppRequest req;
        req.kind = AppRequest::Kind::Search;
        req.text1 = q.toStdString();
        QPointer<SearchOverlay> self(this);
        ipc_->request(req, [self](const AppResponse& r) {
            if (!self) return;
            self->populate(r);
        });
    }

    void addHeader(const QString& text) {
        auto* item = new QListWidgetItem(text, list_);
        item->setFlags(Qt::NoItemFlags);
        QFont f = item->font();
        f.setPixelSize(11);
        f.setWeight(QFont::DemiBold);
        item->setFont(f);
        item->setForeground(ThemeManager::instance().theme().muted);
        item->setSizeHint(QSize(0, 26));
    }

    void populate(const AppResponse& r) {
        list_->clear();
        if (!r.ok) {
            addHeader(QStringLiteral("搜索失败：") + s(r.error));
            return;
        }
        const auto* res = std::get_if<ipc::SearchResult>(&r.result);
        if (!res) return;
        int count = 0;
        if (!res->contacts.empty()) {
            addHeader(QStringLiteral("联系人"));
            for (const auto& c : res->contacts) {
                QString name = s(c.remark.empty() ? c.nickname : c.remark);
                if (name.isEmpty()) name = s(c.user_id);
                auto* item = new QListWidgetItem(QStringLiteral("👤  %1  ·  %2").arg(name, s(c.user_id)),
                                                list_);
                item->setData(Qt::UserRole, QStringLiteral("contact"));
                item->setData(Qt::UserRole + 1, s(c.user_id));
                item->setSizeHint(QSize(0, 42));
                ++count;
            }
        }
        if (!res->groups.empty()) {
            addHeader(QStringLiteral("群聊"));
            for (const auto& g : res->groups) {
                auto* item = new QListWidgetItem(
                    QStringLiteral("👥  %1").arg(s(g.title.empty() ? g.conv_id : g.title)), list_);
                item->setData(Qt::UserRole, QStringLiteral("group"));
                item->setData(Qt::UserRole + 1, s(g.conv_id));
                item->setSizeHint(QSize(0, 42));
                ++count;
            }
        }
        if (!res->messages.empty()) {
            addHeader(QStringLiteral("聊天记录"));
            for (const auto& m : res->messages) {
                QString text = s(m.text);
                if (text.isEmpty() && m.has_attachment)
                    text = m.attachment.is_image ? QStringLiteral("[图片]") : QStringLiteral("[文件]");
                if (text.size() > 60) text = text.left(60) + QStringLiteral("…");
                auto* item = new QListWidgetItem(
                    QStringLiteral("💬  %1：%2").arg(s(m.sender_name), text), list_);
                item->setData(Qt::UserRole, QStringLiteral("message"));
                item->setData(Qt::UserRole + 1, s(m.conv_id));
                item->setData(Qt::UserRole + 2, s(m.msg_uuid));
                item->setSizeHint(QSize(0, 42));
                ++count;
            }
        }
        if (count == 0) addHeader(QStringLiteral("未找到相关结果"));
    }

    ipc::IpcClient* ipc_;
    QFrame* panel_ = nullptr;
    QLineEdit* edit_ = nullptr;
    QListWidget* list_ = nullptr;
    QTimer* debounce_ = nullptr;
};

// ---------------- helpers ----------------

static QString conversationTitle(const Conversation& c) {
    if (!c.title.empty()) return s(c.title);
    if (!c.peer_id.empty()) return s(c.peer_id);
    return s(c.conv_id);
}

static QWidget* makeCard(QWidget* parent, const QString& title, QVBoxLayout** body) {
    auto* card = new QWidget(parent);
    card->setObjectName(QStringLiteral("SettingsCard"));
    auto* v = new QVBoxLayout(card);
    v->setContentsMargins(20, 16, 20, 16);
    v->setSpacing(10);
    auto* t = new QLabel(title, card);
    t->setObjectName(QStringLiteral("SectionTitle"));
    v->addWidget(t);
    if (body) *body = v;
    return card;
}

static QStringList pickContacts(QWidget* parent, const QVector<Contact>& contacts,
                                const QStringList& exclude, const QString& title) {
    QDialog d(parent);
    d.setWindowTitle(title);
    d.resize(360, 480);
    auto* v = new QVBoxLayout(&d);
    auto* t = new QLabel(title, &d);
    t->setObjectName(QStringLiteral("PageTitle"));
    v->addWidget(t);
    auto* search = new QLineEdit(&d);
    search->setObjectName(QStringLiteral("SearchBox"));
    search->setPlaceholderText(QStringLiteral("搜索联系人"));
    v->addWidget(search);
    auto* list = new QListWidget(&d);
    list->setStyleSheet(QStringLiteral(
        "QListWidget { background: transparent; border: none; }"
        "QListWidget::item { padding: 6px 2px; }"));
    for (const auto& c : contacts) {
        const QString id = s(c.user_id);
        if (exclude.contains(id)) continue;
        QString name = s(c.remark.empty() ? c.nickname : c.remark);
        if (name.isEmpty()) name = id;
        auto* item = new QListWidgetItem(name + QStringLiteral("  (") + id + QStringLiteral(")"),
                                         list);
        item->setData(Qt::UserRole, id);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Unchecked);
    }
    v->addWidget(list, 1);
    QObject::connect(search, &QLineEdit::textChanged, &d, [list](const QString& q) {
        for (int i = 0; i < list->count(); ++i)
            list->item(i)->setHidden(!q.isEmpty() &&
                                     !list->item(i)->text().contains(q, Qt::CaseInsensitive));
    });
    auto* row = new QHBoxLayout();
    row->addStretch(1);
    auto* cancel = new QPushButton(QStringLiteral("取消"), &d);
    cancel->setObjectName(QStringLiteral("Ghost"));
    QObject::connect(cancel, &QPushButton::clicked, &d, &QDialog::reject);
    row->addWidget(cancel);
    auto* ok = new QPushButton(QStringLiteral("确定"), &d);
    ok->setObjectName(QStringLiteral("Primary"));
    QObject::connect(ok, &QPushButton::clicked, &d, &QDialog::accept);
    row->addWidget(ok);
    v->addLayout(row);
    if (d.exec() != QDialog::Accepted) return {};
    QStringList ids;
    for (int i = 0; i < list->count(); ++i)
        if (list->item(i)->checkState() == Qt::Checked)
            ids << list->item(i)->data(Qt::UserRole).toString();
    return ids;
}

// ---------------- MainWindow ----------------

MainWindow::MainWindow(ipc::IpcClient* ipc, QWidget* parent) : QMainWindow(parent), ipc_(ipc) {
    setObjectName(QStringLiteral("Root"));
    setWindowTitle(QStringLiteral("LAN WECHAT"));
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setMinimumSize(980, 620);
    resize(1180, 780);
    setAttribute(Qt::WA_TranslucentBackground, false);
#ifdef Q_OS_WIN
    // Frameless window: ask DWM for the native rounded outline (Win11).
    const DWORD cornerPreference = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(reinterpret_cast<HWND>(winId()), 33, &cornerPreference,
                          sizeof(cornerPreference));
#endif

    sessionModel_ = new SessionListModel(this);
    contactModel_ = new ContactListModel(this);
    attachmentModel_ = new AttachmentListModel(this);

    buildUi();
    applyTheme(ThemeManager::instance().themeName());

    connect(ipc_, &ipc::IpcClient::authenticated, this, [this](const QString&) {
        if (!bootstrapStarted_) bootstrap();
    });
    connect(ipc_, &ipc::IpcClient::eventReceived, this, &MainWindow::handleEvent);
    connect(ipc_, &ipc::IpcClient::errorReceived, this, [this](quint32, const QString& msg) {
        if (msg.contains(QStringLiteral("IPC")) || msg.contains(QStringLiteral("核心")))
            Toast::showMessage(this, msg, 1);
    });
    connect(ipc_, &ipc::IpcClient::disconnected, this, [this]() {
        updateConnectionState(QStringLiteral("Disconnected"), {});
    });
    connect(ipc_, &ipc::IpcClient::coreReady, this, [this](const QString&, const QString&) {
        updateConnectionState(QStringLiteral("Connected"), {});
    });
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
            [this]() { applyTheme(ThemeManager::instance().themeName()); });

    buildTray();

    if (ipc_->isAuthenticated()) QTimer::singleShot(0, this, &MainWindow::bootstrap);
}

MainWindow::~MainWindow() = default;

void MainWindow::start() {
    if (ipc_->isAuthenticated()) bootstrap();
}

QWidget* MainWindow::buildTitleBar() {
    auto* bar = new QWidget(this);
    bar->setObjectName(QStringLiteral("TitleBar"));
    bar->setFixedHeight(38);
    bar->installEventFilter(this);
    auto* lay = new QHBoxLayout(bar);
    lay->setContentsMargins(14, 0, 0, 0);
    lay->setSpacing(8);

    auto* logo = new QLabel(bar);
    QPixmap pm(20, 20);
    pm.fill(Qt::transparent);
    {
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setBrush(QColor("#07C160"));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(0, 0, 20, 20), 5, 5);
        p.drawPixmap(3, 3, iconPixmap(Icon::Chat, Qt::white, 14));
    }
    logo->setPixmap(pm);
    logo->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    lay->addWidget(logo);

    titleLabel_ = new QLabel(QStringLiteral("LAN WECHAT"), bar);
    titleLabel_->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    titleLabel_->setStyleSheet(QStringLiteral("font-size:12px; font-weight:600; letter-spacing:1px;"));
    lay->addWidget(titleLabel_);
    lay->addStretch(1);

    auto makeBtn = [&](Icon icon, const QString& tip) {
        auto* b = new QToolButton(bar);
        b->setObjectName(QStringLiteral("TitleButton"));
        b->setFixedSize(46, 38);
        b->setIcon(makeIcon(icon, ThemeManager::instance().theme().subText, 15));
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        return b;
    };
    auto* minBtn = makeBtn(Icon::Minus, QStringLiteral("最小化"));
    connect(minBtn, &QToolButton::clicked, this, &QWidget::showMinimized);
    lay->addWidget(minBtn);
    maxBtn_ = makeBtn(Icon::Maximize, QStringLiteral("最大化"));
    connect(maxBtn_, &QToolButton::clicked, this,
            [this]() { isMaximized() ? showNormal() : showMaximized(); });
    lay->addWidget(maxBtn_);
    auto* closeBtn = makeBtn(Icon::Close, QStringLiteral("关闭"));
    closeBtn->setObjectName(QStringLiteral("CloseButton"));
    connect(closeBtn, &QToolButton::clicked, this, &QWidget::close);
    lay->addWidget(closeBtn);
    return bar;
}

void MainWindow::buildUi() {
    auto* root = new QWidget(this);
    root->setObjectName(QStringLiteral("Root"));
    auto* v = new QVBoxLayout(root);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    v->addWidget(buildTitleBar());

    auto* body = new QHBoxLayout();
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);
    nav_ = new NavBar(root);
    body->addWidget(nav_);

    pages_ = new QStackedWidget(root);
    pages_->addWidget(buildChatsPage());
    pages_->addWidget(buildContactsPage());
    pages_->addWidget(buildFilesPage());
    pages_->addWidget(buildSettingsPage());
    body->addWidget(pages_, 1);
    v->addLayout(body, 1);
    setCentralWidget(root);

    nav_->onPage = [this](int index) {
        pages_->setCurrentIndex(index);
        if (index == 1) {
            loadContacts();
            loadContactGroups();
        }
        if (index == 2) loadFiles();
    };
    nav_->onAvatar = [this]() { showProfileMenu(); };
    nav_->setPage(0);
}

QWidget* MainWindow::buildChatsPage() {
    auto* page = new QWidget(this);
    auto* h = new QHBoxLayout(page);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(0);

    auto* panel = new QWidget(page);
    panel->setObjectName(QStringLiteral("SessionPanel"));
    panel->setFixedWidth(292);
    auto* pv = new QVBoxLayout(panel);
    pv->setContentsMargins(0, 0, 0, 0);
    pv->setSpacing(0);

    auto* header = new QWidget(panel);
    header->setFixedHeight(64);
    auto* hh = new QHBoxLayout(header);
    hh->setContentsMargins(16, 0, 12, 0);
    chatsTitle_ = new QLabel(QStringLiteral("聊天"), header);
    chatsTitle_->setStyleSheet(QStringLiteral("font-size:20px; font-weight:600;"));
    hh->addWidget(chatsTitle_);
    hh->addStretch(1);
    auto* plus = new QToolButton(header);
    plus->setFixedSize(28, 28);
    plus->setIcon(makeIcon(Icon::Plus, ThemeManager::instance().theme().subText, 18));
    plus->setToolTip(QStringLiteral("新建"));
    plus->setAccessibleName(QStringLiteral("新建"));
    hh->addWidget(plus);
    pv->addWidget(header);

    auto* searchWrap = new QWidget(panel);
    searchWrap->setFixedHeight(44);
    auto* sw = new QHBoxLayout(searchWrap);
    sw->setContentsMargins(12, 0, 12, 8);
    sessionSearch_ = new QLineEdit(searchWrap);
    sessionSearch_->setObjectName(QStringLiteral("SearchBox"));
    sessionSearch_->setPlaceholderText(QStringLiteral("搜索"));
    sessionSearch_->addAction(makeIcon(Icon::Search, ThemeManager::instance().theme().muted, 15),
                              QLineEdit::LeadingPosition);
    sw->addWidget(sessionSearch_);
    pv->addWidget(searchWrap);

    connectionLabel_ = new QLabel(QStringLiteral("正在连接服务器…"), panel);
    connectionLabel_->setObjectName(QStringLiteral("Hint"));
    connectionLabel_->setContentsMargins(16, 0, 12, 6);
    pv->addWidget(connectionLabel_);

    sessionList_ = new QListView(panel);
    sessionList_->setObjectName(QStringLiteral("SessionList"));
    sessionList_->setModel(sessionModel_);
    sessionList_->setItemDelegate(new SessionItemDelegate(sessionList_));
    sessionList_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    sessionList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sessionList_->setMouseTracking(true);
    sessionList_->setContextMenuPolicy(Qt::CustomContextMenu);
    sessionList_->setSelectionMode(QAbstractItemView::SingleSelection);
    pv->addWidget(sessionList_, 1);
    h->addWidget(panel);

    chat_ = new ChatPanel(page);
    h->addWidget(chat_, 1);

    auto* plusMenu = new QMenu(plus);
    plus->setMenu(plusMenu);
    plus->setPopupMode(QToolButton::InstantPopup);
    auto* actGroup = plusMenu->addAction(QStringLiteral("发起群聊"));
    auto* actAdd = plusMenu->addAction(QStringLiteral("添加联系人"));
    auto* actSearch = plusMenu->addAction(QStringLiteral("搜索"));
    connect(actGroup, &QAction::triggered, this, &MainWindow::showGroupCreate);
    connect(actAdd, &QAction::triggered, this, &MainWindow::showAddContact);
    connect(actSearch, &QAction::triggered, this, &MainWindow::showSearch);

    connect(sessionSearch_, &QLineEdit::textChanged, this,
            [this](const QString&) { applySessionFilter(); });
    connect(sessionList_, &QListView::clicked, this, &MainWindow::selectSessionRow);
    connect(sessionList_, &QListView::doubleClicked, this, &MainWindow::selectSessionRow);
    connect(sessionList_, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        const QModelIndex idx = sessionList_->indexAt(pos);
        if (!idx.isValid()) return;
        const Conversation& c = sessionModel_->at(idx.row());
        const QString convId = s(c.conv_id);
        QMenu menu(this);
        auto* read = menu.addAction(QStringLiteral("标为已读"));
        auto* pin = menu.addAction(c.pinned ? QStringLiteral("取消置顶") : QStringLiteral("置顶会话"));
        auto* mute = menu.addAction(c.muted ? QStringLiteral("开启消息提醒")
                                            : QStringLiteral("消息免打扰"));
        menu.addSeparator();
        auto* del = menu.addAction(QStringLiteral("删除会话"));
        QAction* chosen = menu.exec(sessionList_->mapToGlobal(pos));
        if (!chosen) return;
        if (chosen == read) {
            markConversationRead(convId);
        } else if (chosen == pin || chosen == mute) {
            AppRequest req;
            req.kind = AppRequest::Kind::SetConversationFlags;
            req.text1 = convId.toStdString();
            req.flag1 = (chosen == pin) ? !c.pinned : c.pinned;
            req.flag2 = (chosen == mute) ? !c.muted : c.muted;
            ipc_->request(req, [this](const AppResponse& r) {
                if (!r.ok) Toast::showMessage(this, s(r.error), 1);
            });
        } else if (chosen == del) {
            AppRequest req;
            req.kind = AppRequest::Kind::DeleteConversation;
            req.text1 = convId.toStdString();
            ipc_->request(req, [this, convId](const AppResponse& r) {
                if (!r.ok) {
                    Toast::showMessage(this, s(r.error), 1);
                    return;
                }
                removeConversation(convId);
                if (currentConvId_ == convId) {
                    chat_->clearConversation();
                    currentConvId_.clear();
                }
            });
        }
    });

    connect(chat_, &ChatPanel::sendText, this, &MainWindow::sendText);
    connect(chat_, &ChatPanel::sendFiles, this, &MainWindow::sendFiles);
    connect(chat_, &ChatPanel::sendImage, this, &MainWindow::sendImage);
    connect(chat_, &ChatPanel::pickImage, this, &MainWindow::pickImage);
    connect(chat_, &ChatPanel::loadMore, this, [this](const QString& convId, qint64 beforeId) {
        AppRequest req;
        req.kind = AppRequest::Kind::ListMessages;
        req.text1 = convId.toStdString();
        req.number1 = static_cast<quint64>(qMax<qint64>(0, beforeId));
        req.number2 = 50;
        ipc_->request(req, [this, convId](const AppResponse& r) {
            if (!r.ok || currentConvId_ != convId) return;
            if (const auto* list = std::get_if<ipc::MessageList>(&r.result)) {
                QVector<ipc::Message> older;
                for (const auto& m : list->messages) older.push_back(m);
                chat_->prependMessages(older, list->has_more);
            }
        });
    });
    connect(chat_, &ChatPanel::markRead, this, &MainWindow::markConversationRead);
    connect(chat_, &ChatPanel::messageAction, this, &MainWindow::handleMessageAction);
    connect(chat_, &ChatPanel::messageContextMenu, this, &MainWindow::showMessageMenu);
    connect(chat_, &ChatPanel::searchRequested, this, &MainWindow::showSearch);
    connect(chat_, &ChatPanel::infoRequested, this, [this](const QString& convId, bool group) {
        if (group) {
            showGroupInfo(convId);
        } else {
            const auto it = convCache_.find(convId);
            if (it != convCache_.end()) showSafety(s(it->peer_id));
        }
    });
    connect(chat_, &ChatPanel::screenshotRequested, this, &MainWindow::startScreenshot);
    connect(chat_, &ChatPanel::historyRequested, this, [this]() {
        pages_->setCurrentIndex(2);
        nav_->setPage(2);
        loadFiles();
    });

    auto* searchShortcut = new QShortcut(QKeySequence::Find, this);
    connect(searchShortcut, &QShortcut::activated, this, &MainWindow::showSearch);
    auto* shotShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+A")), this);
    connect(shotShortcut, &QShortcut::activated, this, &MainWindow::startScreenshot);

    return page;
}

QWidget* MainWindow::buildContactsPage() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("ContactsPage"));
    auto* h = new QHBoxLayout(page);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(0);

    auto* left = new QWidget(page);
    left->setObjectName(QStringLiteral("SessionPanel"));
    left->setFixedWidth(300);
    auto* lv = new QVBoxLayout(left);
    lv->setContentsMargins(0, 0, 0, 0);
    lv->setSpacing(0);
    auto* header = new QWidget(left);
    header->setFixedHeight(64);
    auto* hh = new QHBoxLayout(header);
    hh->setContentsMargins(16, 0, 12, 0);
    auto* t = new QLabel(QStringLiteral("通讯录"), header);
    t->setStyleSheet(QStringLiteral("font-size:20px; font-weight:600;"));
    hh->addWidget(t);
    hh->addStretch(1);
    auto* add = new QToolButton(header);
    add->setFixedSize(28, 28);
    add->setIcon(makeIcon(Icon::Plus, ThemeManager::instance().theme().subText, 18));
    add->setToolTip(QStringLiteral("添加联系人"));
    add->setAccessibleName(QStringLiteral("添加联系人"));
    hh->addWidget(add);
    groupBtn_ = new QToolButton(header);
    groupBtn_->setFixedSize(28, 28);
    groupBtn_->setIcon(makeIcon(Icon::Folder, ThemeManager::instance().theme().subText, 17));
    groupBtn_->setToolTip(QStringLiteral("管理分组"));
    groupBtn_->setAccessibleName(QStringLiteral("管理分组"));
    hh->addWidget(groupBtn_);
    lv->addWidget(header);
    auto* sw = new QWidget(left);
    sw->setFixedHeight(44);
    auto* sl = new QHBoxLayout(sw);
    sl->setContentsMargins(12, 0, 12, 8);
    contactSearch_ = new QLineEdit(sw);
    contactSearch_->setObjectName(QStringLiteral("SearchBox"));
    contactSearch_->setPlaceholderText(QStringLiteral("搜索联系人"));
    contactSearch_->addAction(makeIcon(Icon::Search, ThemeManager::instance().theme().muted, 15),
                              QLineEdit::LeadingPosition);
    sl->addWidget(contactSearch_);
    lv->addWidget(sw);
    contactList_ = new QListWidget(left);
    contactList_->setStyleSheet(QStringLiteral(
        "QListWidget { background: transparent; border: none; outline: none; }"
        "QListWidget::item { border: none; }"
        "QListWidget::item:selected { background: rgba(127,127,127,0.12); border-radius:6px; }"));
    lv->addWidget(contactList_, 1);
    h->addWidget(left);

    contactDetail_ = new QWidget(page);
    auto* dv = new QVBoxLayout(contactDetail_);
    dv->setContentsMargins(40, 40, 40, 40);
    dv->addStretch(1);
    auto* avRow = new QHBoxLayout();
    contactAvatar_ = new AvatarWidget(contactDetail_);
    contactAvatar_->setSize(84);
    avRow->addStretch(1);
    avRow->addWidget(contactAvatar_);
    avRow->addStretch(1);
    dv->addLayout(avRow);
    contactName_ = new QLabel(QStringLiteral("选择一个联系人"), contactDetail_);
    contactName_->setAlignment(Qt::AlignCenter);
    contactName_->setStyleSheet(QStringLiteral("font-size:22px; font-weight:600;"));
    dv->addWidget(contactName_);
    contactId_ = new QLabel(QString(), contactDetail_);
    contactId_->setObjectName(QStringLiteral("Sub"));
    contactId_->setAlignment(Qt::AlignCenter);
    dv->addWidget(contactId_);
    contactStatus_ = new QLabel(QString(), contactDetail_);
    contactStatus_->setObjectName(QStringLiteral("Hint"));
    contactStatus_->setAlignment(Qt::AlignCenter);
    dv->addWidget(contactStatus_);
    contactGroupsLabel_ = new QLabel(QString(), contactDetail_);
    contactGroupsLabel_->setObjectName(QStringLiteral("Sub"));
    contactGroupsLabel_->setAlignment(Qt::AlignCenter);
    dv->addWidget(contactGroupsLabel_);
    dv->addSpacing(16);
    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch(1);
    contactChatBtn_ = new QPushButton(QStringLiteral("发送消息"), contactDetail_);
    contactChatBtn_->setObjectName(QStringLiteral("Primary"));
    contactChatBtn_->setEnabled(false);
    btnRow->addWidget(contactChatBtn_);
    contactSafetyBtn_ = new QPushButton(QStringLiteral("安全码"), contactDetail_);
    contactSafetyBtn_->setObjectName(QStringLiteral("Ghost"));
    contactSafetyBtn_->setEnabled(false);
    btnRow->addWidget(contactSafetyBtn_);
    btnRow->addStretch(1);
    dv->addLayout(btnRow);
    dv->addStretch(2);
    h->addWidget(contactDetail_, 1);

    connect(add, &QToolButton::clicked, this, &MainWindow::showAddContact);
    connect(groupBtn_, &QToolButton::clicked, this, [this]() { createContactGroup(); });
    contactList_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(contactList_, &QListWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) {
                auto* item = contactList_->itemAt(pos);
                if (!item) return;
                const QString id = item->data(Qt::UserRole).toString();
                if (id.isEmpty()) return;
                showContactGroupMenu(contactList_->viewport()->mapToGlobal(pos), id);
            });
    connect(contactSearch_, &QLineEdit::textChanged, this, [this](const QString& q) {
        for (int i = 0; i < contactList_->count(); ++i) {
            auto* item = contactList_->item(i);
            item->setHidden(!q.isEmpty() &&
                            !item->data(Qt::UserRole + 1).toString().contains(q, Qt::CaseInsensitive));
        }
    });
    connect(contactList_, &QListWidget::currentItemChanged, this,
            [this](QListWidgetItem* cur, QListWidgetItem*) {
                if (!cur) return;
                selectedContact_ = cur->data(Qt::UserRole).toString();
                if (selectedContact_.isEmpty()) return;
                for (const auto& c : contacts_) {
                    if (s(c.user_id) != selectedContact_) continue;
                    QString name = s(c.remark.empty() ? c.nickname : c.remark);
                    if (name.isEmpty()) name = s(c.user_id);
                    contactAvatar_->setIdentity(s(c.user_id), name);
                    contactName_->setText(name);
                    contactId_->setText(QStringLiteral("ID：") + s(c.user_id));
                    contactStatus_->setText(
                        c.online ? QStringLiteral("<span style='color:#07C160'>●</span> 在线")
                                 : QStringLiteral("<span style='color:#8E8E93'>○</span> 离线"));
                    QStringList groups;
                    for (const auto& g : contactGroups_) {
                        for (const auto& member : g.member_ids) {
                            if (QString::fromStdString(member) == selectedContact_) {
                                groups << QString::fromStdString(g.name);
                                break;
                            }
                        }
                    }
                    contactGroupsLabel_->setText(
                        groups.isEmpty() ? QStringLiteral("未分组")
                                         : QStringLiteral("分组：") + groups.join(QStringLiteral(" · ")));
                    contactChatBtn_->setEnabled(true);
                    contactSafetyBtn_->setEnabled(true);
                    break;
                }
            });
    connect(contactChatBtn_, &QPushButton::clicked, this, [this]() {
        if (selectedContact_.isEmpty()) return;
        QString name = selectedContact_;
        for (const auto& c : contacts_)
            if (s(c.user_id) == selectedContact_)
                name = s(c.remark.empty() ? c.nickname : c.remark);
        openDirectChat(selectedContact_, name);
    });
    connect(contactSafetyBtn_, &QPushButton::clicked, this,
            [this]() { showSafety(selectedContact_); });
    return page;
}

QWidget* MainWindow::buildFilesPage() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("FilesPage"));
    auto* v = new QVBoxLayout(page);
    v->setContentsMargins(32, 24, 32, 20);
    v->setSpacing(8);
    auto* head = new QHBoxLayout();
    auto* t = new QLabel(QStringLiteral("文件"), page);
    t->setObjectName(QStringLiteral("PageTitle"));
    head->addWidget(t);
    head->addStretch(1);
    auto* refresh = new QPushButton(QStringLiteral("刷新"), page);
    refresh->setObjectName(QStringLiteral("Ghost"));
    head->addWidget(refresh);
    v->addLayout(head);
    auto* sub = new QLabel(QStringLiteral("本机收发的全部图片与文件"), page);
    sub->setObjectName(QStringLiteral("Hint"));
    v->addWidget(sub);
    v->addSpacing(8);
    filesList_ = new QListWidget(page);
    filesList_->setStyleSheet(QStringLiteral(
        "QListWidget { background: transparent; border: none; outline: none; }"
        "QListWidget::item { background: %1; border: 1px solid %2; border-radius: 8px; "
        "margin: 3px 0; }"
        "QListWidget::item:hover { border-color: #07C160; }")
                                  .arg(ThemeManager::instance().theme().cardBg.name(),
                                       ThemeManager::instance().theme().border.name()));
    v->addWidget(filesList_, 1);
    connect(refresh, &QPushButton::clicked, this, &MainWindow::loadFiles);
    connect(filesList_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        if (!item) return;
        const int idx = item->data(Qt::UserRole).toInt();
        if (idx < 0 || idx >= attachmentModel_->rowCount()) return;
        openAttachment(attachmentModel_->at(idx), false);
    });
    return page;
}

QWidget* MainWindow::buildSettingsPage() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("SettingsPage"));
    auto* outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; }"));
    auto* content = new QWidget(scroll);
    auto* v = new QVBoxLayout(content);
    v->setContentsMargins(40, 26, 40, 30);
    v->setSpacing(14);

    auto* title = new QLabel(QStringLiteral("设置"), content);
    title->setObjectName(QStringLiteral("PageTitle"));
    v->addWidget(title);
    auto* sub = new QLabel(QStringLiteral("外观、聊天、服务器与数据管理"), content);
    sub->setObjectName(QStringLiteral("Hint"));
    v->addWidget(sub);
    v->addSpacing(6);

    QVBoxLayout* body = nullptr;
    auto* appearance = makeCard(content, QStringLiteral("外观"), &body);
    auto* themeRow = new QHBoxLayout();
    auto* themeLabel = new QLabel(QStringLiteral("主题"), appearance);
    themeRow->addWidget(themeLabel);
    themeRow->addStretch(1);
    themeCombo_ = new QComboBox(appearance);
    themeCombo_->addItem(QStringLiteral("浅色"), QStringLiteral("light"));
    themeCombo_->addItem(QStringLiteral("深色"), QStringLiteral("dark"));
    themeCombo_->setFixedWidth(120);
    themeRow->addWidget(themeCombo_);
    body->addLayout(themeRow);
    v->addWidget(appearance);

    auto* chatCard = makeCard(content, QStringLiteral("聊天"), &body);
    enterSendsBox_ = new QCheckBox(QStringLiteral("按 Enter 发送消息（Shift+Enter 换行）"), chatCard);
    closeTrayBox_ = new QCheckBox(QStringLiteral("关闭窗口时最小化到托盘"), chatCard);
    notifyBox_ = new QCheckBox(QStringLiteral("收到新消息时显示系统通知"), chatCard);
    body->addWidget(enterSendsBox_);
    body->addWidget(closeTrayBox_);
    body->addWidget(notifyBox_);
    v->addWidget(chatCard);

    auto* serverCard = makeCard(content, QStringLiteral("服务器"), &body);
    serverInfoLabel_ = new QLabel(QStringLiteral("未连接"), serverCard);
    serverInfoLabel_->setWordWrap(true);
    serverInfoLabel_->setObjectName(QStringLiteral("Sub"));
    body->addWidget(serverInfoLabel_);
    auto* serverRow = new QHBoxLayout();
    auto* changeServer = new QPushButton(QStringLiteral("切换服务器"), serverCard);
    changeServer->setObjectName(QStringLiteral("Ghost"));
    serverRow->addWidget(changeServer);
    serverRow->addStretch(1);
    body->addLayout(serverRow);
    connect(changeServer, &QPushButton::clicked, this, [this]() {
        Toast::showMessage(this, QStringLiteral("请退出登录后，在登录页选择新服务器"));
    });
    v->addWidget(serverCard);

    auto* dataCard = makeCard(content, QStringLiteral("数据与安全"), &body);
    auto* dataRow = new QHBoxLayout();
    auto* exportBtn = new QPushButton(QStringLiteral("导出加密备份"), dataCard);
    exportBtn->setObjectName(QStringLiteral("Ghost"));
    auto* importBtn = new QPushButton(QStringLiteral("导入备份"), dataCard);
    importBtn->setObjectName(QStringLiteral("Ghost"));
    dataRow->addWidget(exportBtn);
    dataRow->addWidget(importBtn);
    dataRow->addStretch(1);
    body->addLayout(dataRow);
    auto* note = new QLabel(
        QStringLiteral("备份包含账号身份密钥，并使用口令二次加密；消息与附件仍保存在本机。"), dataCard);
    note->setObjectName(QStringLiteral("Hint"));
    note->setWordWrap(true);
    body->addWidget(note);
    v->addWidget(dataCard);

    auto* accountCard = makeCard(content, QStringLiteral("账号"), &body);
    auto* logout = new QPushButton(QStringLiteral("退出登录"), accountCard);
    logout->setObjectName(QStringLiteral("Danger"));
    body->addWidget(logout, 0, Qt::AlignLeft);
    v->addWidget(accountCard);

    versionLabel_ = new QLabel(
        QStringLiteral("LAN WECHAT 0.1.0 · IPC 协议 v2 · Milestone 6"), content);
    versionLabel_->setObjectName(QStringLiteral("Hint"));
    v->addWidget(versionLabel_);
    v->addStretch(1);

    scroll->setWidget(content);
    outer->addWidget(scroll);

    connect(themeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        applyTheme(themeCombo_->currentData().toString());
        persistSettings();
    });
    connect(enterSendsBox_, &QCheckBox::toggled, this, [this](bool v) {
        enterSends_ = v;
        chat_->setEnterSends(v);
        persistSettings();
    });
    connect(closeTrayBox_, &QCheckBox::toggled, this, [this](bool v) {
        closeToTray_ = v;
        persistSettings();
    });
    connect(notifyBox_, &QCheckBox::toggled, this, [this](bool v) {
        notifications_ = v;
        persistSettings();
    });
    connect(exportBtn, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getSaveFileName(
            this, QStringLiteral("导出加密备份"),
            QDir::homePath() + QStringLiteral("/lanwechat-backup.lanwx"),
            QStringLiteral("LAN WECHAT 备份 (*.lanwx)"));
        if (path.isEmpty()) return;
        bool ok = false;
        const QString pass = QInputDialog::getText(this, QStringLiteral("设置备份口令"),
                                                   QStringLiteral("口令（至少 8 位）"),
                                                   QLineEdit::Password, {}, &ok);
        if (!ok || pass.size() < 8) {
            if (ok) Toast::showMessage(this, QStringLiteral("口令至少 8 位"), 1);
            return;
        }
        AppRequest req;
        req.kind = AppRequest::Kind::ExportBackup;
        req.text1 = pass.toStdString();
        req.text2 = path.toStdString();
        ipc_->request(req, [this, path](const AppResponse& r) {
            Toast::showMessage(this, r.ok ? QStringLiteral("备份已导出：") + path
                                          : QStringLiteral("导出失败：") + s(r.error),
                               r.ok ? 0 : 1);
        });
    });
    connect(importBtn, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(
            this, QStringLiteral("导入备份"), QDir::homePath(),
            QStringLiteral("LAN WECHAT 备份 (*.lanwx)"));
        if (path.isEmpty()) return;
        bool ok = false;
        const QString pass = QInputDialog::getText(this, QStringLiteral("输入备份口令"),
                                                   QStringLiteral("口令"), QLineEdit::Password, {},
                                                   &ok);
        if (!ok) return;
        AppRequest req;
        req.kind = AppRequest::Kind::ImportBackup;
        req.text1 = path.toStdString();
        req.text2 = pass.toStdString();
        ipc_->request(req, [this](const AppResponse& r) {
            Toast::showMessage(this, r.ok ? QStringLiteral("备份已导入，正在重新加载")
                                          : QStringLiteral("导入失败：") + s(r.error),
                               r.ok ? 0 : 1);
            if (r.ok) loadAll();
        });
    });
    connect(logout, &QPushButton::clicked, this, [this]() {
        AppRequest req;
        req.kind = AppRequest::Kind::Logout;
        ipc_->request(req, [this](const AppResponse& r) {
            if (!r.ok) {
                Toast::showMessage(this, s(r.error), 1);
                return;
            }
            loggedIn_ = false;
            hide();
            showLogin();
        });
    });

    return page;
}

void MainWindow::buildTray() {
    if (!QSystemTrayIcon::isSystemTrayAvailable()) return;
    QPixmap pm(64, 64);
    pm.fill(Qt::transparent);
    {
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        QLinearGradient g(0, 0, 64, 64);
        g.setColorAt(0, QColor("#0ADB6D"));
        g.setColorAt(1, QColor("#05A24F"));
        p.setBrush(g);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(0, 0, 64, 64), 16, 16);
        p.drawPixmap(16, 16, iconPixmap(Icon::Chat, Qt::white, 32));
    }
    tray_ = new QSystemTrayIcon(QIcon(pm), this);
    tray_->setToolTip(QStringLiteral("LAN WECHAT"));
    auto* menu = new QMenu(this);
    showAction_ = menu->addAction(QStringLiteral("显示主窗口"));
    menu->addSeparator();
    quitAction_ = menu->addAction(QStringLiteral("退出"));
    tray_->setContextMenu(menu);
    connect(showAction_, &QAction::triggered, this, [this]() {
        showNormal();
        raise();
        activateWindow();
    });
    connect(quitAction_, &QAction::triggered, this, [this]() {
        quitting_ = true;
        ipc_->requestShutdown(QStringLiteral("tray_quit"));
        QTimer::singleShot(120, qApp, &QCoreApplication::quit);
    });
    connect(tray_, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
                    showNormal();
                    raise();
                    activateWindow();
                }
            });
}

// ---------------- bootstrap / load ----------------

void MainWindow::bootstrap() {
    if (bootstrapStarted_) return;
    bootstrapStarted_ = true;
    AppRequest req;
    req.kind = AppRequest::Kind::GetAppState;
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) {
            Toast::showMessage(this, QStringLiteral("读取账号失败：") + s(r.error), 1);
            showLogin();
            return;
        }
        const auto* st = std::get_if<ipc::AppState>(&r.result);
        if (!st) return;
        myId_ = s(st->user_id);
        myNick_ = s(st->nickname);
        serverAddr_ = s(st->server_addr);
        serverFp_ = s(st->server_fingerprint);
        enterSends_ = st->enter_sends;
        passwordSet_ = st->password_set;
        themeName_ = st->theme.empty() ? QStringLiteral("light") : s(st->theme);
        applyTheme(themeName_);
        if (!st->account_exists) {
            showLogin();
            return;
        }
        // Login is now gated by the local password. Do not auto-enter the main
        // window; show the login form with the account prefilled.
        showLogin();
    });
}

void MainWindow::loadAll() {
    loadConversations();
    loadContacts();
    loadContactGroups();
    loadFiles();
    loadSettings();
    updateConnectionState(QStringLiteral("Connected"), {});
    serverInfoLabel_->setText(QStringLiteral("%1\n指纹：%2")
                                  .arg(serverAddr_.isEmpty() ? QStringLiteral("未设置") : serverAddr_,
                                       serverFp_.isEmpty() ? QStringLiteral("首次连接时记录")
                                                           : serverFp_));
}

void MainWindow::loadConversations() {
    AppRequest req;
    req.kind = AppRequest::Kind::ListConversations;
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) return;
        const auto* list = std::get_if<ipc::ConversationList>(&r.result);
        if (!list) return;
        allConversations_.clear();
        convCache_.clear();
        for (const auto& c : list->conversations) {
            allConversations_.push_back(c);
            convCache_.insert(s(c.conv_id), c);
        }
        applySessionFilter();
    });
}

void MainWindow::loadContacts() {
    AppRequest req;
    req.kind = AppRequest::Kind::ListContacts;
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) return;
        const auto* list = std::get_if<ipc::ContactList>(&r.result);
        if (!list) return;
        contacts_.clear();
        for (const auto& c : list->contacts) contacts_.push_back(c);
        contactModel_->setContacts(contacts_);
        rebuildContacts();
    });
}

void MainWindow::loadFiles() {
    AppRequest req;
    req.kind = AppRequest::Kind::ListAttachments;
    req.text1 = "";
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) return;
        const auto* list = std::get_if<ipc::AttachmentList>(&r.result);
        if (!list) return;
        QVector<Attachment> atts;
        for (const auto& a : list->attachments) atts.push_back(a);
        attachmentModel_->setAttachments(atts);
        rebuildFiles();
    });
}

void MainWindow::loadSettings() {
    AppRequest req;
    req.kind = AppRequest::Kind::GetSettings;
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) return;
        const auto* st = std::get_if<ipc::Settings>(&r.result);
        if (!st) return;
        enterSends_ = st->enter_sends;
        closeToTray_ = st->close_to_tray;
        notifications_ = st->notifications;
        QSignalBlocker b1(themeCombo_);
        QSignalBlocker b2(enterSendsBox_);
        QSignalBlocker b3(closeTrayBox_);
        QSignalBlocker b4(notifyBox_);
        themeCombo_->setCurrentIndex(st->theme == QStringLiteral("dark") ? 1 : 0);
        enterSendsBox_->setChecked(enterSends_);
        closeTrayBox_->setChecked(closeToTray_);
        notifyBox_->setChecked(notifications_);
        applyTheme(s(st->theme));
        chat_->setEnterSends(enterSends_);
        serverInfoLabel_->setText(QStringLiteral("%1\n指纹：%2")
                                      .arg(serverAddr_.isEmpty() ? QStringLiteral("未设置") : serverAddr_,
                                           serverFp_.isEmpty() ? QStringLiteral("首次连接时记录")
                                                               : serverFp_));
    });
}

void MainWindow::applySessionFilter() {
    const QString q = sessionSearch_ ? sessionSearch_->text().trimmed() : QString();
    QVector<Conversation> filtered;
    for (const auto& c : allConversations_) {
        if (q.isEmpty() || conversationTitle(c).contains(q, Qt::CaseInsensitive) ||
            s(c.last_msg_preview).contains(q, Qt::CaseInsensitive) ||
            s(c.peer_id).contains(q, Qt::CaseInsensitive)) {
            filtered.push_back(c);
        }
    }
    sessionModel_->setConversations(filtered);
    updateNavBadge();
    const int row = sessionModel_->indexOf(currentConvId_);
    if (row >= 0) {
        sessionList_->setCurrentIndex(sessionModel_->index(row));
    }
}

void MainWindow::rebuildContacts() {
    if (!contactList_) return;
    const QString keep = selectedContact_;
    QSignalBlocker block(contactList_);
    contactList_->clear();

    auto displayName = [](const Contact& c) {
        QString name = s(c.remark.empty() ? c.nickname : c.remark);
        if (name.isEmpty()) name = s(c.user_id);
        return name;
    };
    auto addHeader = [this](const QString& text) {
        auto* item = new QListWidgetItem(text, contactList_);
        item->setFlags(Qt::ItemIsEnabled);
        item->setSizeHint(QSize(0, 30));
        item->setData(Qt::UserRole, QString());
        item->setData(Qt::UserRole + 2, QStringLiteral("header"));
        QFont f = item->font();
        f.setPixelSize(11);
        f.setWeight(QFont::DemiBold);
        item->setFont(f);
        item->setForeground(ThemeManager::instance().theme().muted);
    };
    auto addContact = [&](const Contact& c) {
        const QString name = displayName(c);
        auto* item = new QListWidgetItem(contactList_);
        item->setData(Qt::UserRole, s(c.user_id));
        item->setData(Qt::UserRole + 1, name + QStringLiteral(" ") + s(c.user_id));
        item->setSizeHint(QSize(0, 58));
        auto* row = new QWidget(contactList_);
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(12, 6, 12, 6);
        h->setSpacing(10);
        auto* av = new AvatarWidget(row);
        av->setSize(38);
        av->setIdentity(s(c.user_id), name);
        h->addWidget(av);
        auto* col = new QVBoxLayout();
        col->setSpacing(1);
        auto* n = new QLabel(name, row);
        n->setStyleSheet(QStringLiteral("font-size:13px; font-weight:600;"));
        auto* id = new QLabel(QStringLiteral("ID：") + s(c.user_id), row);
        id->setObjectName(QStringLiteral("Sub"));
        col->addWidget(n);
        col->addWidget(id);
        h->addLayout(col, 1);
        if (c.verified) {
            auto* shield = new QLabel(row);
            shield->setPixmap(iconPixmap(Icon::Shield, ThemeManager::instance().theme().accent, 14));
            shield->setToolTip(QStringLiteral("安全码已验证"));
            h->addWidget(shield);
        }
        contactList_->setItemWidget(item, row);
    };

    QSet<QString> assigned;
    for (const auto& g : contactGroups_) {
        const QString gid = s(g.group_id);
        QVector<Contact> members;
        for (const auto& c : contacts_) {
            if (assigned.contains(s(c.user_id))) continue;
            for (const auto& m : g.member_ids) {
                if (s(m) == s(c.user_id)) {
                    members.push_back(c);
                    assigned.insert(s(c.user_id));
                    break;
                }
            }
        }
        std::sort(members.begin(), members.end(), [&](const Contact& a, const Contact& b) {
            return displayName(a).localeAwareCompare(displayName(b)) < 0;
        });
        addHeader(QStringLiteral("%1 · %2").arg(s(g.name)).arg(members.size()));
        for (const auto& c : members) addContact(c);
    }
    QVector<Contact> ungrouped;
    for (const auto& c : contacts_) {
        if (!assigned.contains(s(c.user_id))) ungrouped.push_back(c);
    }
    std::sort(ungrouped.begin(), ungrouped.end(), [&](const Contact& a, const Contact& b) {
        return displayName(a).localeAwareCompare(displayName(b)) < 0;
    });
    if (!contactGroups_.isEmpty()) addHeader(QStringLiteral("未分组 · %1").arg(ungrouped.size()));
    for (const auto& c : ungrouped) addContact(c);

    const QString q = contactSearch_ ? contactSearch_->text().trimmed() : QString();
    for (int i = 0; i < contactList_->count(); ++i) {
        auto* item = contactList_->item(i);
        const bool header = !item->data(Qt::UserRole + 2).toString().isEmpty();
        if (header) {
            bool anyVisible = false;
            for (int j = i + 1; j < contactList_->count(); ++j) {
                auto* next = contactList_->item(j);
                if (!next->data(Qt::UserRole + 2).toString().isEmpty()) break;
                if (!next->isHidden()) anyVisible = true;
            }
            item->setHidden(q.isEmpty() ? false : !anyVisible);
            if (q.isEmpty()) item->setHidden(false);
            continue;
        }
        item->setHidden(!q.isEmpty() &&
                        !item->data(Qt::UserRole + 1).toString().contains(q, Qt::CaseInsensitive));
    }
    // Re-run header visibility after contact visibility is known.
    if (!q.isEmpty()) {
        for (int i = contactList_->count() - 1; i >= 0; --i) {
            auto* item = contactList_->item(i);
            if (item->data(Qt::UserRole + 2).toString().isEmpty()) continue;
            bool anyVisible = false;
            for (int j = i + 1; j < contactList_->count(); ++j) {
                auto* next = contactList_->item(j);
                if (!next->data(Qt::UserRole + 2).toString().isEmpty()) break;
                if (!next->isHidden()) anyVisible = true;
            }
            item->setHidden(!anyVisible);
        }
    }
    for (int i = 0; i < contactList_->count(); ++i) {
        auto* item = contactList_->item(i);
        if (item->data(Qt::UserRole).toString() == keep) {
            contactList_->setCurrentItem(item);
            break;
        }
    }
}

void MainWindow::loadContactGroups() {
    AppRequest req;
    req.kind = AppRequest::Kind::ListContactGroups;
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) return;
        const auto* list = std::get_if<ipc::ContactGroupList>(&r.result);
        if (!list) return;
        contactGroups_.clear();
        for (const auto& g : list->groups) contactGroups_.push_back(g);
        rebuildContacts();
    });
}

void MainWindow::persistContactGroups() {
    AppRequest req;
    req.kind = AppRequest::Kind::SaveContactGroups;
    for (const auto& g : contactGroups_) req.groups.push_back(g);
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) {
            Toast::showMessage(this, QStringLiteral("分组同步失败：") + s(r.error), 1);
            return;
        }
        const auto* list = std::get_if<ipc::ContactGroupList>(&r.result);
        if (list) {
            contactGroups_.clear();
            for (const auto& g : list->groups) contactGroups_.push_back(g);
        }
        rebuildContacts();
    });
}

void MainWindow::createContactGroup(const QStringList& members) {
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("新建分组"),
                                               QStringLiteral("分组名称"),
                                               QLineEdit::Normal, QString(), &ok)
                             .trimmed();
    if (!ok || name.isEmpty()) return;
    for (const auto& g : contactGroups_) {
        if (s(g.name) == name) {
            Toast::showMessage(this, QStringLiteral("分组已存在"), 1);
            return;
        }
    }
    ipc::ContactGroup group;
    group.group_id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
    group.name = name.toStdString();
    for (const auto& member : members) group.member_ids.push_back(member.toStdString());
    contactGroups_.push_back(group);
    for (const auto& member : members) {
        for (auto& g : contactGroups_) {
            if (s(g.group_id) == s(group.group_id)) continue;
            auto& ids = g.member_ids;
            ids.erase(std::remove(ids.begin(), ids.end(), member.toStdString()), ids.end());
        }
    }
    persistContactGroups();
}

void MainWindow::assignContactToGroup(const QString& contactId, const QString& groupId) {
    const std::string id = contactId.toStdString();
    for (auto& g : contactGroups_) {
        auto& ids = g.member_ids;
        ids.erase(std::remove(ids.begin(), ids.end(), id), ids.end());
    }
    if (!groupId.isEmpty()) {
        for (auto& g : contactGroups_) {
            if (s(g.group_id) == groupId) {
                g.member_ids.push_back(id);
                break;
            }
        }
    }
    persistContactGroups();
}

void MainWindow::showContactGroupMenu(const QPoint& globalPos, const QString& contactId) {
    QMenu menu(this);
    menu.setStyleSheet(QStringLiteral(R"(
        QMenu { background:#FFFFFF; border:1px solid #E5E5EA; border-radius:12px;
            padding:6px; }
        QMenu::item { padding:7px 22px 7px 12px; border-radius:7px; }
        QMenu::item:selected { background:#E9F8F0; color:#07A84F; }
        QMenu::separator { height:1px; background:#F0F0F2; margin:5px 8px; }
    )"));
    auto* add = menu.addAction(QStringLiteral("新建分组…"));
    menu.addSeparator();
    QString current;
    for (const auto& g : contactGroups_) {
        bool member = false;
        for (const auto& id : g.member_ids) {
            if (s(id) == contactId) {
                member = true;
                current = s(g.group_id);
                break;
            }
        }
        auto* action = menu.addAction(QString::fromStdString(g.name));
        action->setCheckable(true);
        action->setChecked(member);
        const QString gid = s(g.group_id);
        connect(action, &QAction::triggered, this, [this, contactId, gid]() {
            assignContactToGroup(contactId, gid);
        });
    }
    if (!contactGroups_.isEmpty()) {
        menu.addSeparator();
        auto* remove = menu.addAction(QStringLiteral("移出分组"));
        remove->setEnabled(!current.isEmpty());
        connect(remove, &QAction::triggered, this,
                [this, contactId]() { assignContactToGroup(contactId, QString()); });
    }
    connect(add, &QAction::triggered, this,
            [this, contactId]() { createContactGroup({contactId}); });
    menu.exec(globalPos);
}

void MainWindow::rebuildFiles() {
    if (!filesList_) return;
    filesList_->clear();
    for (int i = 0; i < attachmentModel_->rowCount(); ++i) {
        const auto& a = attachmentModel_->at(i);
        auto* item = new QListWidgetItem(filesList_);
        item->setData(Qt::UserRole, i);
        item->setSizeHint(QSize(0, 62));
        auto* row = new QWidget(filesList_);
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(14, 8, 14, 8);
        h->setSpacing(12);
        auto* icon = new QLabel(row);
        icon->setFixedSize(38, 38);
        icon->setAlignment(Qt::AlignCenter);
        icon->setStyleSheet(QStringLiteral("background:%1; border-radius:6px;")
                                .arg(ThemeManager::instance().theme().accentSoft.name()));
        icon->setPixmap(iconPixmap(a.is_image ? Icon::Image : Icon::File,
                                   ThemeManager::instance().theme().accent, 22));
        h->addWidget(icon);
        auto* col = new QVBoxLayout();
        col->setSpacing(2);
        auto* name = new QLabel(s(a.file_name), row);
        name->setStyleSheet(QStringLiteral("font-size:13px; font-weight:600;"));
        const QString state = s(a.transfer_state);
        auto* meta = new QLabel(QStringLiteral("%1 · %2").arg(formatFileSize(a.file_size),
                                                              state.isEmpty() ? QStringLiteral("已完成")
                                                                              : state),
                                row);
        meta->setObjectName(QStringLiteral("Sub"));
        col->addWidget(name);
        col->addWidget(meta);
        h->addLayout(col, 1);
        filesList_->setItemWidget(item, row);
    }
}

void MainWindow::updateNavBadge() {
    if (nav_) nav_->setUnread(sessionModel_->totalUnread());
}

void MainWindow::updateConnectionState(const QString& state, const QString& detail) {
    const QString s = state.trimmed().toLower();
    const QString d = detail.trimmed();
    const bool ok = s == QStringLiteral("online") || s == QStringLiteral("connected");
    const bool connecting = s == QStringLiteral("connecting") || s == QStringLiteral("connecting…");
    const bool failed = s == QStringLiteral("error") || s == QStringLiteral("auth_failed");
    if (nav_) nav_->setConnected(ok);
    if (!connectionLabel_) return;
    QString text;
    if (ok) {
        text = QStringLiteral("● 已连接");
        connectionLabel_->setStyleSheet(QStringLiteral("color:#07C160; font-size:11px;"));
        if (!d.isEmpty() && d != QStringLiteral("已连接")) text += QStringLiteral("  ") + d;
    } else if (connecting) {
        text = QStringLiteral("● 正在连接…");
        connectionLabel_->setStyleSheet(QStringLiteral("color:#E6A23C; font-size:11px;"));
        if (!d.isEmpty() && !d.contains(QStringLiteral("连接")))
            text += QStringLiteral("  ") + d;
    } else if (failed) {
        text = QStringLiteral("● 连接失败");
        connectionLabel_->setStyleSheet(QStringLiteral("color:#FA5151; font-size:11px;"));
        if (!d.isEmpty()) text += QStringLiteral("：") + d;
    } else {
        text = QStringLiteral("● 已断线，正在重连…");
        connectionLabel_->setStyleSheet(QStringLiteral("color:#FA5151; font-size:11px;"));
    }
    connectionLabel_->setText(text);
}

// ---------------- conversations ----------------

void MainWindow::selectSessionRow(const QModelIndex& index) {
    if (!index.isValid()) return;
    selectConversation(index.data(SessionListModel::ConvIdRole).toString());
}

void MainWindow::selectConversation(const QString& convId) {
    if (convId.isEmpty()) return;
    Conversation conv;
    const auto it = convCache_.find(convId);
    if (it != convCache_.end()) {
        conv = *it;
    } else if (convId.startsWith(QStringLiteral("direct:"))) {
        conv.conv_id = convId.toStdString();
        conv.conv_type = "direct";
        conv.peer_id = convId.mid(7).toStdString();
        conv.title = conv.peer_id;
    } else if (convId.startsWith(QStringLiteral("group:"))) {
        conv.conv_id = convId.toStdString();
        conv.conv_type = "group";
        const QString gid = convId.mid(6);
        if (groups_.contains(gid)) {
            const auto& g = groups_[gid];
            conv.title = g.name;
            for (const auto& m : g.members) conv.member_ids.push_back(m.user_id);
        } else {
            conv.title = gid.toStdString();
        }
    } else {
        return;
    }
    currentConvId_ = convId;
    pendingScrollUuid_.clear();
    const bool group = conv.conv_type == "group";
    chat_->setConversation(conv, group);
    pages_->setCurrentIndex(0);
    nav_->setPage(0);

    AppRequest req;
    req.kind = AppRequest::Kind::ListMessages;
    req.text1 = convId.toStdString();
    req.number1 = 0;
    req.number2 = 50;
    ipc_->request(req, [this, convId](const AppResponse& r) {
        if (!r.ok || currentConvId_ != convId) return;
        const auto* list = std::get_if<ipc::MessageList>(&r.result);
        if (!list) return;
        QVector<Message> msgs;
        for (const auto& m : list->messages) msgs.push_back(m);
        chat_->setMessages(msgs, list->has_more);
        if (!pendingScrollUuid_.isEmpty()) {
            if (chat_->hasMessage(pendingScrollUuid_))
                chat_->scrollToMessage(pendingScrollUuid_);
            else
                Toast::showMessage(this, QStringLiteral("该消息较早，请向上滚动加载"), 1);
            pendingScrollUuid_.clear();
        }
    });

    if (group) {
        const QString gid = convId.mid(6);
        AppRequest g;
        g.kind = AppRequest::Kind::GroupDetail;
        g.text1 = gid.toStdString();
        ipc_->request(g, [this, convId, gid](const AppResponse& r) {
            if (!r.ok) return;
            const auto* grp = std::get_if<ipc::Group>(&r.result);
            if (!grp) return;
            groups_.insert(gid, *grp);
            Conversation c;
            c.conv_id = convId.toStdString();
            c.conv_type = "group";
            c.title = grp->name;
            for (const auto& m : grp->members) c.member_ids.push_back(m.user_id);
            convCache_.insert(convId, c);
            for (auto& existing : allConversations_)
                if (s(existing.conv_id) == convId) {
                    existing.title = c.title;
                    existing.member_ids = c.member_ids;
                }
            if (currentConvId_ == convId) chat_->updateConversationMeta(c, true);
        });
    }
    markConversationRead(convId);
}

void MainWindow::openConversation(const QString& convId, const QString& msgUuid) {
    pendingScrollUuid_ = msgUuid;
    selectConversation(convId);
}

void MainWindow::openDirectChat(const QString& peerId, const QString& title) {
    if (peerId.isEmpty()) return;
    const QString convId = QStringLiteral("direct:") + peerId;
    if (!convCache_.contains(convId)) {
        Conversation c;
        c.conv_id = convId.toStdString();
        c.conv_type = "direct";
        c.peer_id = peerId.toStdString();
        c.title = title.toStdString();
        convCache_.insert(convId, c);
        bool exists = false;
        for (const auto& x : allConversations_)
            if (s(x.conv_id) == convId) exists = true;
        if (!exists) allConversations_.push_back(c);
        applySessionFilter();
    }
    pages_->setCurrentIndex(0);
    nav_->setPage(0);
    selectConversation(convId);
}

void MainWindow::upsertConversation(const Conversation& conv) {
    const QString id = s(conv.conv_id);
    bool found = false;
    for (auto& c : allConversations_) {
        if (s(c.conv_id) == id) {
            c = conv;
            found = true;
            break;
        }
    }
    if (!found) allConversations_.push_back(conv);
    convCache_.insert(id, conv);
    applySessionFilter();
    if (currentConvId_ == id) {
        chat_->updateConversationMeta(conv, conv.conv_type == "group");
    }
}

void MainWindow::removeConversation(const QString& convId) {
    for (int i = 0; i < allConversations_.size(); ++i) {
        if (s(allConversations_[i].conv_id) == convId) {
            allConversations_.removeAt(i);
            break;
        }
    }
    convCache_.remove(convId);
    applySessionFilter();
}

void MainWindow::markConversationRead(const QString& convId) {
    for (auto& c : allConversations_) {
        if (s(c.conv_id) == convId) {
            c.unread_count = 0;
            c.at_me_count = 0;
            break;
        }
    }
    auto it = convCache_.find(convId);
    if (it != convCache_.end()) {
        it->unread_count = 0;
        it->at_me_count = 0;
    }
    applySessionFilter();
    if (!loggedIn_) return;
    AppRequest req;
    req.kind = AppRequest::Kind::MarkRead;
    req.text1 = convId.toStdString();
    ipc_->request(req, [](const AppResponse&) {});
}

// ---------------- events ----------------

void MainWindow::handleEvent(const ipc::CoreEvent& event) {
    if (const auto* e = std::get_if<ipc::ConnectionStateEvent>(&event.kind)) {
        updateConnectionState(s(e->state), s(e->detail));
    } else if (const auto* e = std::get_if<ipc::IncomingMessageEvent>(&event.kind)) {
        if (e->conversation.conv_id.size()) upsertConversation(e->conversation);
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
    } else if (const auto* e = std::get_if<ipc::TransferProgressEvent>(&event.kind)) {
        handleTransfer(*e);
    } else if (const auto* e = std::get_if<ipc::IdentityKeyChangedEvent>(&event.kind)) {
        QMessageBox::warning(this, QStringLiteral("身份密钥变化"),
                             QStringLiteral("%1 的身份密钥已变化，可能是对方重装了应用。\n"
                                            "请在「安全码」中重新核对。")
                                 .arg(s(e->display_name.empty() ? e->peer_id : e->display_name)));
    } else if (const auto* e = std::get_if<ipc::ToastEvent>(&event.kind)) {
        Toast::showMessage(this, s(e->text), e->level);
    } else if (const auto* e = std::get_if<ipc::LoggedOutEvent>(&event.kind)) {
        loggedIn_ = false;
        hide();
        showLogin();
    }
}

void MainWindow::handleMessage(const Message& msg) {
    const QString convId = s(msg.conv_id);
    if (convId == currentConvId_) {
        chat_->appendMessage(msg);
        if (isActiveWindow()) markConversationRead(convId);
    }
    QString preview = s(msg.text);
    if (msg.has_attachment)
        preview = msg.attachment.is_image ? QStringLiteral("[图片]") : QStringLiteral("[文件]");
    auto it = convCache_.find(convId);
    if (preview.isEmpty()) preview = s(msg.msg_type);
    if (it != convCache_.end()) {
        it->last_msg_preview = preview.toStdString();
        it->last_msg_at_ms = msg.created_at_ms;
        upsertConversation(*it);
    }
    if (convId != currentConvId_ || !isActiveWindow()) {
        bool muted = it != convCache_.end() && it->muted;
        if (!muted && notifications_ && tray_) {
            QString title = s(msg.sender_name);
            if (title.isEmpty()) title = convId;
            notify(title, preview.left(80));
        }
        QApplication::alert(this, 2500);
    }
}

void MainWindow::handleMessageUpdated(const Message& msg) {
    const QString convId = s(msg.conv_id);
    if (convId == currentConvId_) chat_->updateMessage(msg);
    if (msg.send_status == "Failed") Toast::showMessage(this, QStringLiteral("消息发送失败"), 1);
    if (msg.is_revoked) {
        auto it = convCache_.find(convId);
        if (it != convCache_.end()) {
            it->last_msg_preview =
                (msg.is_mine ? QStringLiteral("你撤回了一条消息")
                             : QStringLiteral("对方撤回了一条消息"))
                    .toStdString();
            upsertConversation(*it);
        }
    }
    if (msg.has_attachment) {
        attachmentModel_->upsert(msg.attachment);
        if (pages_->currentIndex() == 2) rebuildFiles();
    }
}

void MainWindow::handleTransfer(const ipc::TransferProgressEvent& e) {
    chat_->updateTransfer(s(e.attachment_id), s(e.msg_uuid), e.transferred, e.total, s(e.state),
                          s(e.error));
    const QString state = s(e.state);
    if (state == QStringLiteral("Completed") || state == QStringLiteral("Failed")) {
        loadFiles();
        if (state == QStringLiteral("Completed"))
            Toast::showMessage(this, QStringLiteral("文件传输完成"));
        else
            Toast::showMessage(this, QStringLiteral("文件传输失败：") + s(e.error), 1);
    }
}

void MainWindow::handleContactChanged(const Contact& contact) {
    bool found = false;
    for (auto& c : contacts_) {
        if (c.user_id == contact.user_id) {
            c = contact;
            found = true;
            break;
        }
    }
    if (!found) contacts_.push_back(contact);
    contactModel_->upsert(contact);
    rebuildContacts();
    if (s(contact.user_id) == selectedContact_) {
        QString name = s(contact.remark.empty() ? contact.nickname : contact.remark);
        contactAvatar_->setIdentity(s(contact.user_id), name);
        contactName_->setText(name);
        contactStatus_->setText(
            contact.online ? QStringLiteral("<span style='color:#07C160'>●</span> 在线")
                           : QStringLiteral("<span style='color:#8E8E93'>○</span> 离线"));
    }
}

void MainWindow::handleGroupChanged(const Group& group) {
    const QString gid = s(group.group_id);
    groups_.insert(gid, group);
    const QString convId = QStringLiteral("group:") + gid;
    auto it = convCache_.find(convId);
    if (it == convCache_.end()) {
        Conversation c;
        c.conv_id = convId.toStdString();
        c.conv_type = "group";
        c.title = group.name;
        for (const auto& m : group.members) c.member_ids.push_back(m.user_id);
        upsertConversation(c);
    } else {
        it->title = group.name;
        it->member_ids.clear();
        for (const auto& m : group.members) it->member_ids.push_back(m.user_id);
        upsertConversation(*it);
    }
}

void MainWindow::notify(const QString& title, const QString& body) {
    if (!tray_) return;
    tray_->showMessage(title, body, QSystemTrayIcon::Information, 3500);
}

// ---------------- sending ----------------

void MainWindow::sendText(const QString& convId, const QString& text, const QString& replyUuid) {
    if (convId.isEmpty() || text.isEmpty()) return;
    AppRequest req;
    req.kind = AppRequest::Kind::SendText;
    req.text1 = convId.toStdString();
    req.text2 = text.toStdString();
    req.text3 = replyUuid.toStdString();
    if (convId.startsWith(QStringLiteral("group:"))) {
        const QString gid = convId.mid(6);
        if (groups_.contains(gid)) {
            for (const auto& m : groups_[gid].members) {
                QString name = s(m.nickname.empty() ? m.user_id : m.nickname);
                if (!name.isEmpty() && text.contains(QStringLiteral("@") + name))
                    req.items.push_back(m.user_id);
            }
        }
        req.flag1 = text.contains(QStringLiteral("@所有人"));
    }
    ipc_->request(req, [this, convId, text](const AppResponse& r) {
        if (!r.ok) {
            Toast::showMessage(this, QStringLiteral("发送失败：") + s(r.error), 1);
            if (currentConvId_ == convId && chat_->currentText().isEmpty()) chat_->restoreText(text);
        }
    });
}

void MainWindow::sendFiles(const QString& convId, const QStringList& paths) {
    if (convId.isEmpty()) return;
    QStringList files = paths;
    if (files.isEmpty()) {
        QFileDialog dialog(this, QStringLiteral("发送文件"));
        dialog.setOption(QFileDialog::DontUseNativeDialog, true);
        dialog.setFileMode(QFileDialog::ExistingFiles);
        dialog.setViewMode(QFileDialog::Detail);
        dialog.setNameFilter(QStringLiteral("所有文件 (*)"));
        dialog.setLabelText(QFileDialog::LookIn, QStringLiteral("位置"));
        dialog.setLabelText(QFileDialog::FileName, QStringLiteral("文件名"));
        dialog.setLabelText(QFileDialog::FileType, QStringLiteral("文件类型"));
        dialog.setLabelText(QFileDialog::Accept, QStringLiteral("发送"));
        dialog.setLabelText(QFileDialog::Reject, QStringLiteral("取消"));
        dialog.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
        dialog.setStyleSheet(QStringLiteral(R"(
            QFileDialog { background:#FFFFFF; }
            QFileDialog QLabel { color:#1D1D1F; font-size:13px; }
            QFileDialog QLineEdit { background:#F5F5F7; border:1px solid transparent;
                border-radius:8px; padding:6px 10px; selection-background-color:#07C160; }
            QFileDialog QLineEdit:focus { background:#FFFFFF; border:1px solid #07C160; }
            QFileDialog QTreeView { background:#FFFFFF; border:1px solid #E8E8ED;
                border-radius:10px; outline:none; selection-background-color:#E9F8F0;
                selection-color:#1D1D1F; }
            QFileDialog QTreeView::item { height:30px; padding-left:6px; }
            QFileDialog QHeaderView::section { background:#F5F5F7; color:#6E6E73;
                border:none; border-bottom:1px solid #E8E8ED; padding:6px 8px; font-weight:600; }
            QFileDialog QToolButton { border:none; border-radius:6px; padding:4px; }
            QFileDialog QToolButton:hover { background:#F0F0F2; }
            QFileDialog QComboBox { background:#F5F5F7; border:1px solid transparent;
                border-radius:8px; padding:5px 10px; min-height:24px; }
            QFileDialog QComboBox:focus { border-color:#07C160; }
            QFileDialog QPushButton { background:#F5F5F7; border:1px solid #E5E5EA;
                border-radius:8px; padding:7px 18px; color:#1D1D1F; min-width:64px; }
            QFileDialog QPushButton:hover { background:#EBEBF0; }
            QFileDialog QPushButton:default { background:#07C160; color:#FFFFFF;
                border:1px solid #07C160; font-weight:600; }
            QFileDialog QPushButton:default:hover { background:#06AE56; }
            QFileDialog QListView { border:none; background:transparent; }
            QFileDialog QSplitter::handle { background:#E8E8ED; width:1px; }
        )"));
        for (auto* button : dialog.findChildren<QPushButton*>()) {
            if (button->text() == QStringLiteral("发送")) button->setDefault(true);
        }
        dialog.resize(820, 560);
        if (dialog.exec() != QDialog::Accepted) return;
        files = dialog.selectedFiles();
    }
    for (const auto& p : files) sendAttachment(convId, p);
}

void MainWindow::pickImage(const QString& convId) {
    if (convId.isEmpty()) return;
    QFileDialog dialog(this, QStringLiteral("发送图片"));
    dialog.setOption(QFileDialog::DontUseNativeDialog, true);
    dialog.setFileMode(QFileDialog::ExistingFiles);
    dialog.setViewMode(QFileDialog::Detail);
    dialog.setNameFilter(QStringLiteral("图片 (*.png *.jpg *.jpeg *.gif *.webp *.bmp)"));
    dialog.setLabelText(QFileDialog::LookIn, QStringLiteral("位置"));
    dialog.setLabelText(QFileDialog::FileName, QStringLiteral("文件名"));
    dialog.setLabelText(QFileDialog::FileType, QStringLiteral("图片类型"));
    dialog.setLabelText(QFileDialog::Accept, QStringLiteral("发送"));
    dialog.setLabelText(QFileDialog::Reject, QStringLiteral("取消"));
    dialog.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    dialog.setStyleSheet(QStringLiteral(R"(
        QFileDialog { background:#FFFFFF; }
        QFileDialog QLabel { color:#1D1D1F; font-size:13px; }
        QFileDialog QLineEdit { background:#F5F5F7; border:1px solid transparent;
            border-radius:8px; padding:6px 10px; selection-background-color:#07C160; }
        QFileDialog QLineEdit:focus { background:#FFFFFF; border:1px solid #07C160; }
        QFileDialog QTreeView { background:#FFFFFF; border:1px solid #E8E8ED;
            border-radius:10px; outline:none; selection-background-color:#E9F8F0;
            selection-color:#1D1D1F; }
        QFileDialog QTreeView::item { height:30px; padding-left:6px; }
        QFileDialog QHeaderView::section { background:#F5F5F7; color:#6E6E73;
            border:none; border-bottom:1px solid #E8E8ED; padding:6px 8px; font-weight:600; }
        QFileDialog QToolButton { border:none; border-radius:6px; padding:4px; }
        QFileDialog QToolButton:hover { background:#F0F0F2; }
        QFileDialog QComboBox { background:#F5F5F7; border:1px solid transparent;
            border-radius:8px; padding:5px 10px; min-height:24px; }
        QFileDialog QComboBox:focus { border-color:#07C160; }
        QFileDialog QPushButton { background:#F5F5F7; border:1px solid #E5E5EA;
            border-radius:8px; padding:7px 18px; color:#1D1D1F; min-width:64px; }
        QFileDialog QPushButton:hover { background:#EBEBF0; }
        QFileDialog QPushButton:default { background:#07C160; color:#FFFFFF;
            border:1px solid #07C160; font-weight:600; }
        QFileDialog QPushButton:default:hover { background:#06AE56; }
        QFileDialog QListView { border:none; background:transparent; }
        QFileDialog QSplitter::handle { background:#E8E8ED; width:1px; }
    )"));
    for (auto* button : dialog.findChildren<QPushButton*>()) {
        if (button->text() == QStringLiteral("发送")) button->setDefault(true);
    }
    dialog.resize(820, 560);
    if (dialog.exec() != QDialog::Accepted) return;
    const QStringList files = dialog.selectedFiles();
    for (const auto& p : files) {
        const QString suffix = QFileInfo(p).suffix().toLower();
        if (!QStringList{"png", "jpg", "jpeg", "gif", "webp", "bmp"}.contains(suffix)) continue;
        sendAttachment(convId, p);
    }
}

void MainWindow::sendImage(const QString& convId, const QImage& image) {
    if (convId.isEmpty() || image.isNull()) return;
    const QString dir = ipc::IpcClient::defaultDataDir() + QStringLiteral("/cache");
    QDir().mkpath(dir);
    const QString path =
        dir + QStringLiteral("/paste-%1.png").arg(QDateTime::currentMSecsSinceEpoch());
    if (!image.save(path, "PNG")) {
        Toast::showMessage(this, QStringLiteral("保存图片失败"), 1);
        return;
    }
    sendAttachment(convId, path);
}

void MainWindow::sendAttachment(const QString& convId, const QString& path) {
    const QFileInfo fi(path);
    if (!fi.exists()) {
        Toast::showMessage(this, QStringLiteral("文件不存在：") + path, 1);
        return;
    }
    const QString suffix = fi.suffix().toLower();
    const bool isImage = QStringList{"png", "jpg", "jpeg", "gif", "webp", "bmp"}.contains(suffix);
    int w = 0, h = 0;
    if (isImage) {
        QImageReader reader(path);
        const QSize sz = reader.size();
        w = sz.width();
        h = sz.height();
    }
    AppRequest req;
    req.kind = AppRequest::Kind::SendAttachment;
    req.text1 = convId.toStdString();
    req.text2 = path.toStdString();
    req.text3 = isImage ? "image" : "file";
    req.number1 = static_cast<quint64>(w);
    req.number2 = static_cast<quint64>(h);
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) Toast::showMessage(this, QStringLiteral("发送失败：") + s(r.error), 1);
    });
}

void MainWindow::handleMessageAction(const Message& msg, MsgAction action) {
    switch (action) {
        case MsgAction::Image:
            if (msg.has_attachment) openAttachment(msg.attachment, false);
            break;
        case MsgAction::File:
            if (msg.has_attachment) openAttachment(msg.attachment, false);
            break;
        case MsgAction::Retry:
            if (msg.has_attachment) {
                AppRequest req;
                req.kind = AppRequest::Kind::AttachmentAction;
                req.text1 = msg.attachment.attachment_id;
                req.text2 = "retry";
                ipc_->request(req, [this](const AppResponse& r) {
                    if (!r.ok) Toast::showMessage(this, s(r.error), 1);
                });
            } else if (!msg.text.empty()) {
                chat_->setReeditText(s(msg.text));
            }
            break;
        case MsgAction::Reedit:
            if (!msg.text.empty()) chat_->setReeditText(s(msg.text));
            break;
        case MsgAction::Avatar:
            if (!msg.sender_id.empty())
                openDirectChat(s(msg.sender_id), s(msg.sender_name.empty() ? msg.sender_id
                                                                          : msg.sender_name));
            break;
        default:
            break;
    }
}

void MainWindow::showMessageMenu(const QPoint& globalPos, const Message& msg) {
    QMenu menu(this);
    auto* copy = msg.text.empty() ? nullptr : menu.addAction(QStringLiteral("复制"));
    auto* reply = menu.addAction(QStringLiteral("回复"));
    QAction* open = nullptr;
    QAction* save = nullptr;
    QAction* reveal = nullptr;
    QAction* pause = nullptr;
    QAction* resume = nullptr;
    QAction* cancel = nullptr;
    if (msg.has_attachment) {
        open = menu.addAction(msg.attachment.is_image ? QStringLiteral("查看图片")
                                                       : QStringLiteral("打开文件"));
        save = menu.addAction(QStringLiteral("另存为…"));
        const QString local = s(msg.attachment.local_path);
        if (!local.isEmpty() && QFileInfo::exists(local))
            reveal = menu.addAction(QStringLiteral("打开所在文件夹"));
        const QString st = s(msg.attachment.transfer_state).toLower();
        if (st == QStringLiteral("active") || st == QStringLiteral("pending")) {
            menu.addSeparator();
            pause = menu.addAction(QStringLiteral("暂停传输"));
            cancel = menu.addAction(QStringLiteral("取消传输"));
        } else if (st == QStringLiteral("paused")) {
            menu.addSeparator();
            resume = menu.addAction(QStringLiteral("继续传输"));
            cancel = menu.addAction(QStringLiteral("取消传输"));
        } else if (st == QStringLiteral("failed")) {
            menu.addSeparator();
            resume = menu.addAction(QStringLiteral("重试传输"));
        }
    }
    menu.addSeparator();
    QAction* revoke = nullptr;
    if (msg.is_mine && !msg.is_revoked &&
        QDateTime::currentMSecsSinceEpoch() - msg.created_at_ms < 120000)
        revoke = menu.addAction(QStringLiteral("撤回"));
    auto* del = menu.addAction(QStringLiteral("删除"));
    QAction* chosen = menu.exec(globalPos);
    if (!chosen) return;
    if (chosen == copy) {
        QApplication::clipboard()->setText(s(msg.text));
    } else if (chosen == reply) {
        chat_->setReplyTarget(msg);
    } else if (open && chosen == open) {
        openAttachment(msg.attachment, false);
    } else if (save && chosen == save) {
        openAttachment(msg.attachment, true);
    } else if (reveal && chosen == reveal) {
        QDesktopServices::openUrl(
            QUrl::fromLocalFile(QFileInfo(s(msg.attachment.local_path)).absolutePath()));
    } else if ((pause && chosen == pause) || (resume && chosen == resume) ||
               (cancel && chosen == cancel)) {
        AppRequest req;
        req.kind = AppRequest::Kind::AttachmentAction;
        req.text1 = msg.attachment.attachment_id;
        QString action;
        if (pause && chosen == pause) {
            action = QStringLiteral("pause");
        } else if (resume && chosen == resume) {
            action = s(msg.attachment.transfer_state).toLower() == QStringLiteral("failed")
                         ? QStringLiteral("retry")
                         : QStringLiteral("resume");
        } else {
            action = QStringLiteral("cancel");
        }
        req.text2 = action.toStdString();
        ipc_->request(req, [this](const AppResponse& r) {
            if (!r.ok) Toast::showMessage(this, QStringLiteral("操作失败：") + s(r.error), 1);
        });
    } else if (revoke && chosen == revoke) {
        AppRequest req;
        req.kind = AppRequest::Kind::Revoke;
        req.text1 = msg.msg_uuid;
        ipc_->request(req, [this](const AppResponse& r) {
            if (!r.ok) Toast::showMessage(this, QStringLiteral("撤回失败：") + s(r.error), 1);
        });
    } else if (chosen == del) {
        AppRequest req;
        req.kind = AppRequest::Kind::DeleteMessages;
        req.text1 = msg.conv_id;
        req.items.push_back(msg.msg_uuid);
        ipc_->request(req, [this, uuid = s(msg.msg_uuid)](const AppResponse& r) {
            if (!r.ok) {
                Toast::showMessage(this, s(r.error), 1);
                return;
            }
            chat_->removeMessage(uuid);
        });
    }
}

void MainWindow::openAttachment(const Attachment& att, bool saveAs) {
    const QString fullPath = s(att.local_path);
    const QString thumbPath = s(att.thumb_path);
    const bool fullExists = !fullPath.isEmpty() && QFileInfo::exists(fullPath);
    const bool thumbExists = !thumbPath.isEmpty() && QFileInfo::exists(thumbPath);
    const bool thumbOnly = att.is_image && !fullExists && thumbExists;
    QString path = fullExists ? fullPath : (thumbExists ? thumbPath : fullPath);
    if (saveAs) {
        const QString target = QFileDialog::getSaveFileName(
            this, QStringLiteral("保存文件"), QDir::homePath() + QStringLiteral("/") + s(att.file_name));
        if (target.isEmpty()) return;
        AppRequest req;
        req.kind = AppRequest::Kind::SaveAttachment;
        req.text1 = att.attachment_id;
        req.text2 = target.toStdString();
        ipc_->request(req, [this, target](const AppResponse& r) {
            Toast::showMessage(this, r.ok ? QStringLiteral("已保存到 ") + target
                                          : QStringLiteral("保存失败：") + s(r.error),
                               r.ok ? 0 : 1);
        });
        return;
    }
    if (thumbOnly) {
        // Show the decrypted thumbnail immediately and fetch the full image in
        // the background; reopening the image will use the full-resolution file.
        AppRequest req;
        req.kind = AppRequest::Kind::AttachmentAction;
        req.text1 = att.attachment_id;
        req.text2 = "resume";
        ipc_->request(req, [](const AppResponse&) {});
    }
    if (!path.isEmpty() && QFileInfo::exists(path)) {
        if (att.is_image) {
            QStringList viewers;
            int current = -1;
            for (const auto& m : chat_->allMessages()) {
                if (!m.has_attachment || !m.attachment.is_image) continue;
                QString p = s(m.attachment.local_path);
                if (p.isEmpty()) p = s(m.attachment.thumb_path);
                if (p.isEmpty() || !QFileInfo::exists(p)) continue;
                viewers << p;
                if (s(m.attachment.attachment_id) == s(att.attachment_id))
                    current = viewers.size() - 1;
            }
            if (viewers.isEmpty()) viewers << path;
            if (current < 0) current = 0;
            ImageViewer::open(viewers, current, s(att.file_name), this);
        } else {
            QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        }
        return;
    }
    AppRequest req;
    req.kind = AppRequest::Kind::AttachmentAction;
    req.text1 = att.attachment_id;
    req.text2 = "resume";
    ipc_->request(req, [this](const AppResponse& r) {
        Toast::showMessage(this, r.ok ? QStringLiteral("正在下载文件…")
                                      : QStringLiteral("无法下载：") + s(r.error),
                           r.ok ? 0 : 1);
    });
}

// ---------------- dialogs ----------------

void MainWindow::showSearch() {
    if (!search_) {
        search_ = new SearchOverlay(ipc_, this);
        search_->onOpen = [this](const QString& kind, const QString& id, const QString& uuid) {
            if (kind == QStringLiteral("contact")) {
                openDirectChat(id, id);
            } else if (kind == QStringLiteral("group")) {
                openConversation(id);
            } else if (kind == QStringLiteral("message")) {
                openConversation(id, uuid);
            }
        };
    }
    search_->open();
}

void MainWindow::startScreenshot() {
    if (currentConvId_.isEmpty()) {
        Toast::showMessage(this, QStringLiteral("请先选择一个会话"), 1);
        return;
    }
    const QString convId = currentConvId_;
    ScreenCapture::begin([this, convId](const QPixmap& pm) {
        if (pm.isNull()) return;
        const QString dir = ipc::IpcClient::defaultDataDir() + QStringLiteral("/cache");
        QDir().mkpath(dir);
        const QString path =
            dir + QStringLiteral("/shot-%1.png").arg(QDateTime::currentMSecsSinceEpoch());
        if (pm.save(path, "PNG")) sendAttachment(convId, path);
    });
}

void MainWindow::showGroupCreate() {
    if (contacts_.isEmpty()) {
        Toast::showMessage(this, QStringLiteral("通讯录为空，请先添加联系人"), 1);
        return;
    }
    GroupCreateDialog dlg(contacts_, this);
    if (dlg.exec() != QDialog::Accepted) return;
    const QString name = dlg.groupName().isEmpty() ? QStringLiteral("群聊") : dlg.groupName();
    AppRequest req;
    req.kind = AppRequest::Kind::CreateGroup;
    req.text1 = name.toStdString();
    for (const auto& id : dlg.selectedMembers()) req.items.push_back(id.toStdString());
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) {
            Toast::showMessage(this, QStringLiteral("创建失败：") + s(r.error), 1);
            return;
        }
        const auto* g = std::get_if<ipc::Group>(&r.result);
        if (!g) return;
        groups_.insert(s(g->group_id), *g);
        Conversation c;
        c.conv_id = "group:" + g->group_id;
        c.conv_type = "group";
        c.title = g->name;
        for (const auto& m : g->members) c.member_ids.push_back(m.user_id);
        upsertConversation(c);
        openConversation(s(c.conv_id));
    });
}

void MainWindow::showGroupInfo(const QString& convId) {
    const QString gid = convId.mid(6);
    if (!groups_.contains(gid)) {
        AppRequest req;
        req.kind = AppRequest::Kind::GroupDetail;
        req.text1 = gid.toStdString();
        ipc_->request(req, [this, convId](const AppResponse& r) {
            if (r.ok) {
                if (const auto* g = std::get_if<ipc::Group>(&r.result)) {
                    groups_.insert(s(g->group_id), *g);
                    showGroupInfo(convId);
                }
            }
        });
        return;
    }
    const Group g = groups_[gid];
    QDialog d(this);
    d.setWindowTitle(QStringLiteral("群聊信息"));
    d.resize(430, 620);
    auto* v = new QVBoxLayout(&d);
    v->setContentsMargins(22, 18, 22, 16);
    auto* title = new QLabel(s(g.name), &d);
    title->setObjectName(QStringLiteral("PageTitle"));
    v->addWidget(title);
    auto* sub = new QLabel(QStringLiteral("%1 人 · 群 ID %2").arg(g.members.size()).arg(gid.left(8)), &d);
    sub->setObjectName(QStringLiteral("Sub"));
    sub->setToolTip(gid);
    v->addWidget(sub);
    v->addSpacing(8);

    auto* annTitle = new QLabel(QStringLiteral("群公告"), &d);
    annTitle->setObjectName(QStringLiteral("SectionTitle"));
    v->addWidget(annTitle);
    auto* ann = new QLabel(s(g.announcement).isEmpty() ? QStringLiteral("暂无公告")
                                                       : s(g.announcement), &d);
    ann->setWordWrap(true);
    ann->setObjectName(QStringLiteral("Sub"));
    v->addWidget(ann);

    auto* memberTitle = new QLabel(QStringLiteral("成员"), &d);
    memberTitle->setObjectName(QStringLiteral("SectionTitle"));
    v->addWidget(memberTitle);
    auto* members = new QListWidget(&d);
    members->setFocusPolicy(Qt::NoFocus);
    members->setStyleSheet(QStringLiteral(
        "QListWidget { background: transparent; border: none; }"
        "QListWidget::item { padding: 6px 2px; }"));
    for (const auto& m : g.members) {
        QString name = s(m.nickname.empty() ? m.user_id : m.nickname);
        const QString roleKey = s(m.role);
        QString role = QStringLiteral("成员");
        if (roleKey == QStringLiteral("owner")) role = QStringLiteral("群主");
        else if (roleKey == QStringLiteral("admin")) role = QStringLiteral("管理员");
        auto* item = new QListWidgetItem(
            QStringLiteral("%1  %2  (%3)").arg(name, role, s(m.user_id)), members);
        item->setData(Qt::UserRole, s(m.user_id));
        item->setIcon(QIcon(renderAvatar(s(m.user_id), name, 32)));
    }
    members->clearSelection();
    members->setCurrentRow(-1);
    v->addWidget(members, 1);

    auto* row1 = new QHBoxLayout();
    auto* add = new QPushButton(QStringLiteral("添加成员"), &d);
    add->setObjectName(QStringLiteral("Ghost"));
    auto* editAnn = new QPushButton(QStringLiteral("修改公告"), &d);
    editAnn->setObjectName(QStringLiteral("Ghost"));
    auto* editAlias = new QPushButton(QStringLiteral("我的群昵称"), &d);
    editAlias->setObjectName(QStringLiteral("Ghost"));
    row1->addWidget(add);
    row1->addWidget(editAnn);
    row1->addWidget(editAlias);
    row1->addStretch(1);
    v->addLayout(row1);

    auto* row2 = new QHBoxLayout();
    auto* remove = new QPushButton(QStringLiteral("移出成员"), &d);
    remove->setObjectName(QStringLiteral("Danger"));
    bool owner = s(g.owner_id) == myId_;
    QString myRole;
    for (const auto& m : g.members) {
        if (s(m.user_id) == myId_) myRole = s(m.role);
    }
    const bool canManage = owner || myRole == QStringLiteral("admin");
    remove->setVisible(canManage);
    remove->setEnabled(false);
    row2->addWidget(remove);
    row2->addStretch(1);
    auto* leave = new QPushButton(QStringLiteral("退出群聊"), &d);
    leave->setObjectName(QStringLiteral("Danger"));
    row2->addWidget(leave);
    auto* dissolve = new QPushButton(QStringLiteral("解散群聊"), &d);
    dissolve->setObjectName(QStringLiteral("Danger"));
    dissolve->setVisible(owner);
    row2->addWidget(dissolve);
    v->addLayout(row2);

    QObject::connect(members, &QListWidget::itemSelectionChanged, &d, [members, remove, this]() {
        auto* item = members->currentItem();
        remove->setEnabled(item && item->data(Qt::UserRole).toString() != myId_);
    });
    connect(remove, &QPushButton::clicked, &d, [this, &d, gid, members]() {
        auto* item = members->currentItem();
        if (!item) return;
        const QString memberId = item->data(Qt::UserRole).toString();
        if (memberId.isEmpty() || memberId == myId_) return;
        AppRequest req;
        req.kind = AppRequest::Kind::GroupMemberOp;
        req.text1 = gid.toStdString();
        req.text2 = "remove";
        req.items.push_back(memberId.toStdString());
        ipc_->request(req, [this, &d, item](const AppResponse& r) {
            Toast::showMessage(&d, r.ok ? QStringLiteral("已移出成员")
                                        : QStringLiteral("移出失败：") + s(r.error),
                               r.ok ? 0 : 1);
            if (r.ok) d.accept();
        });
    });

    connect(add, &QPushButton::clicked, &d, [this, &d, g, gid]() {
        QStringList exclude;
        exclude << myId_;
        for (const auto& m : g.members) exclude << s(m.user_id);
        const QStringList ids = pickContacts(&d, contacts_, exclude, QStringLiteral("添加成员"));
        if (ids.isEmpty()) return;
        AppRequest req;
        req.kind = AppRequest::Kind::GroupMemberOp;
        req.text1 = gid.toStdString();
        req.text2 = "add";
        for (const auto& id : ids) req.items.push_back(id.toStdString());
        ipc_->request(req, [this, &d](const AppResponse& r) {
            Toast::showMessage(&d, r.ok ? QStringLiteral("已添加成员")
                                        : QStringLiteral("添加失败：") + s(r.error),
                               r.ok ? 0 : 1);
            if (r.ok) d.accept();
        });
    });
    connect(editAnn, &QPushButton::clicked, &d, [this, &d, gid, g]() {
        bool ok = false;
        const QString text = QInputDialog::getMultiLineText(
            &d, QStringLiteral("修改群公告"), QStringLiteral("公告内容"), s(g.announcement), &ok);
        if (!ok) return;
        AppRequest req;
        req.kind = AppRequest::Kind::UpdateGroup;
        req.text1 = gid.toStdString();
        req.text2 = g.name;
        req.text3 = text.toStdString();
        ipc_->request(req, [this, &d](const AppResponse& r) {
            Toast::showMessage(&d, r.ok ? QStringLiteral("公告已更新") : s(r.error), r.ok ? 0 : 1);
            if (r.ok) d.accept();
        });
    });
    connect(editAlias, &QPushButton::clicked, &d, [this, &d, gid, g]() {
        bool ok = false;
        const QString text = QInputDialog::getText(&d, QStringLiteral("我的群昵称"),
                                                   QStringLiteral("昵称"), QLineEdit::Normal,
                                                   s(g.my_alias), &ok);
        if (!ok) return;
        AppRequest req;
        req.kind = AppRequest::Kind::UpdateGroup;
        req.text1 = gid.toStdString();
        req.text4 = text.toStdString();
        ipc_->request(req, [this, &d](const AppResponse& r) {
            Toast::showMessage(&d, r.ok ? QStringLiteral("昵称已更新") : s(r.error), r.ok ? 0 : 1);
            if (r.ok) d.accept();
        });
    });
    connect(leave, &QPushButton::clicked, &d, [this, &d, gid, convId]() {
        if (QMessageBox::question(&d, QStringLiteral("退出群聊"),
                                  QStringLiteral("确定退出该群聊？")) != QMessageBox::Yes)
            return;
        AppRequest req;
        req.kind = AppRequest::Kind::GroupMemberOp;
        req.text1 = gid.toStdString();
        req.text2 = "leave";
        ipc_->request(req, [this, &d, convId](const AppResponse& r) {
            if (!r.ok) {
                Toast::showMessage(&d, s(r.error), 1);
                return;
            }
            removeConversation(convId);
            if (currentConvId_ == convId) {
                chat_->clearConversation();
                currentConvId_.clear();
            }
            d.accept();
        });
    });
    connect(dissolve, &QPushButton::clicked, &d, [this, &d, gid, convId]() {
        if (QMessageBox::question(&d, QStringLiteral("解散群聊"),
                                  QStringLiteral("解散后所有成员将被移出，且无法恢复。确定解散？")) !=
            QMessageBox::Yes)
            return;
        AppRequest req;
        req.kind = AppRequest::Kind::GroupMemberOp;
        req.text1 = gid.toStdString();
        req.text2 = "dissolve";
        ipc_->request(req, [this, &d, convId](const AppResponse& r) {
            if (!r.ok) {
                Toast::showMessage(&d, s(r.error), 1);
                return;
            }
            removeConversation(convId);
            if (currentConvId_ == convId) {
                chat_->clearConversation();
                currentConvId_.clear();
            }
            d.accept();
        });
    });
    d.exec();
}

void MainWindow::showSafety(const QString& peerId) {
    if (peerId.isEmpty()) return;
    AppRequest req;
    req.kind = AppRequest::Kind::SafetyNumber;
    req.text1 = peerId.toStdString();
    ipc_->request(req, [this, peerId](const AppResponse& r) {
        if (!r.ok) {
            Toast::showMessage(this, QStringLiteral("获取安全码失败：") + s(r.error), 1);
            return;
        }
        const auto* info = std::get_if<ipc::SafetyInfo>(&r.result);
        if (!info) return;
        auto* dlg = new SafetyDialog(*info, this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        connect(dlg, &SafetyDialog::verifiedChanged, this, [this, peerId](bool verified) {
            AppRequest set;
            set.kind = AppRequest::Kind::SetVerified;
            set.text1 = peerId.toStdString();
            set.flag1 = verified;
            ipc_->request(set, [this, verified](const AppResponse& rr) {
                if (rr.ok) Toast::showMessage(this, verified ? QStringLiteral("已标记为已验证")
                                                             : QStringLiteral("已取消验证"));
            });
        });
        dlg->show();
        dlg->raise();
    });
}

void MainWindow::showAddContact() {
    QDialog d(this);
    d.setWindowTitle(QStringLiteral("添加联系人"));
    d.resize(440, 460);
    auto* v = new QVBoxLayout(&d);
    v->setContentsMargins(24, 22, 24, 20);
    v->setSpacing(10);
    auto* t = new QLabel(QStringLiteral("添加联系人"), &d);
    t->setObjectName(QStringLiteral("PageTitle"));
    v->addWidget(t);
    auto* sub = new QLabel(QStringLiteral("搜索同一局域网内的用户，或直接输入对方 ID。"), &d);
    sub->setObjectName(QStringLiteral("Hint"));
    v->addWidget(sub);

    auto* searchRow = new QHBoxLayout();
    auto* search = new QLineEdit(&d);
    search->setObjectName(QStringLiteral("FormInput"));
    search->setPlaceholderText(QStringLiteral("搜索用户 ID 或昵称"));
    search->setClearButtonEnabled(true);
    auto* searchBtn = new QPushButton(QStringLiteral("搜索"), &d);
    searchBtn->setObjectName(QStringLiteral("Ghost"));
    searchBtn->setFixedWidth(72);
    searchRow->addWidget(search, 1);
    searchRow->addWidget(searchBtn);
    v->addLayout(searchRow);

    auto* list = new QListWidget(&d);
    list->setObjectName(QStringLiteral("ContactSearchList"));
    list->setMinimumHeight(150);
    list->setMaximumHeight(190);
    list->setStyleSheet(QStringLiteral(
        "QListWidget { background: palette(base); border: 1px solid palette(mid); "
        "border-radius: 8px; padding: 4px; }"
        "QListWidget::item { padding: 8px 10px; border-radius: 6px; }"
        "QListWidget::item:selected { background: rgba(7,193,96,0.14); color: palette(text); }"));
    v->addWidget(list);

    auto* id = new QLineEdit(&d);
    id->setObjectName(QStringLiteral("FormInput"));
    id->setPlaceholderText(QStringLiteral("用户 ID"));
    auto* nick = new QLineEdit(&d);
    nick->setObjectName(QStringLiteral("FormInput"));
    nick->setPlaceholderText(QStringLiteral("备注昵称（可选）"));
    v->addWidget(id);
    v->addWidget(nick);
    connect(list, &QListWidget::itemClicked, &d,
            [id, nick](QListWidgetItem* item) {
                const QString uid = item->data(Qt::UserRole).toString();
                if (uid.isEmpty()) return;
                id->setText(uid);
                nick->setText(item->data(Qt::UserRole + 1).toString());
            });

    auto* hint = new QLabel(QStringLiteral("双方需连接同一个局域网服务器。"), &d);
    hint->setObjectName(QStringLiteral("Hint"));
    v->addWidget(hint);

    auto runSearch = [this, search, list, id, nick]() {
        const QString q = search->text().trimmed();
        AppRequest req;
        req.kind = AppRequest::Kind::ListDirectory;
        req.text1 = q.toStdString();
        QPointer<QListWidget> plist(list);
        QPointer<QLineEdit> pid(id);
        QPointer<QLineEdit> pnick(nick);
        ipc_->request(req, [this, plist, pid, pnick](const AppResponse& r) {
            if (!plist || !pid || !pnick) return;
            plist->clear();
            if (!r.ok) {
                plist->addItem(QStringLiteral("搜索失败：") + s(r.error));
                return;
            }
            const auto* contacts = std::get_if<ipc::ContactList>(&r.result);
            if (!contacts) return;
            QSet<QString> known;
            for (const auto& c : contacts_) known.insert(s(c.user_id));
            for (const auto& c : contacts->contacts) {
                const QString uid = s(c.user_id);
                if (uid == myId_) continue;
                const bool exists = known.contains(uid);
                auto* item = new QListWidgetItem(
                    QStringLiteral("%1    @%2%3")
                        .arg(s(c.nickname), uid,
                             exists ? QStringLiteral("  · 已是联系人") : QString()),
                    plist);
                if (exists) {
                    item->setFlags(item->flags() & ~Qt::ItemIsEnabled);
                } else {
                    item->setData(Qt::UserRole, uid);
                    item->setData(Qt::UserRole + 1, s(c.nickname));
                }
            }
            if (plist->count() == 0)
                plist->addItem(QStringLiteral("没有找到匹配的用户"));
        });
    };
    connect(searchBtn, &QPushButton::clicked, &d, runSearch);
    connect(search, &QLineEdit::returnPressed, &d, runSearch);
    search->setFocus();
    QTimer::singleShot(150, &d, runSearch);

    auto* row = new QHBoxLayout();
    row->addStretch(1);
    auto* cancel = new QPushButton(QStringLiteral("取消"), &d);
    cancel->setObjectName(QStringLiteral("Ghost"));
    connect(cancel, &QPushButton::clicked, &d, &QDialog::reject);
    row->addWidget(cancel);
    auto* ok = new QPushButton(QStringLiteral("添加"), &d);
    ok->setObjectName(QStringLiteral("Primary"));
    connect(ok, &QPushButton::clicked, &d, [&d, id]() {
        if (id->text().trimmed().isEmpty()) return;
        d.accept();
    });
    row->addWidget(ok);
    v->addLayout(row);
    if (d.exec() != QDialog::Accepted) return;
    AppRequest req;
    req.kind = AppRequest::Kind::AddContact;
    req.text1 = id->text().trimmed().toStdString();
    req.text2 = nick->text().trimmed().toStdString();
    ipc_->request(req, [this](const AppResponse& r) {
        if (!r.ok) {
            Toast::showMessage(this, QStringLiteral("添加失败：") + s(r.error), 1);
            return;
        }
        if (const auto* c = std::get_if<ipc::Contact>(&r.result)) handleContactChanged(*c);
        Toast::showMessage(this, QStringLiteral("联系人已添加"));
    });
}

void MainWindow::showProfileMenu() {
    QMenu menu(this);
    auto* who = menu.addAction(QStringLiteral("%1  (%2)").arg(myNick_, myId_));
    who->setEnabled(false);
    menu.addSeparator();
    auto* theme = menu.addAction(QStringLiteral("切换浅色/深色主题"));
    menu.addSeparator();
    auto* logout = menu.addAction(QStringLiteral("退出登录"));
    auto* quit = menu.addAction(QStringLiteral("退出程序"));
    QAction* chosen = menu.exec(QCursor::pos());
    if (!chosen) return;
    if (chosen == theme) {
        applyTheme(ThemeManager::instance().themeName() == QStringLiteral("light")
                       ? QStringLiteral("dark")
                       : QStringLiteral("light"));
        persistSettings();
    } else if (chosen == logout) {
        AppRequest req;
        req.kind = AppRequest::Kind::Logout;
        ipc_->request(req, [this](const AppResponse& r) {
            if (!r.ok) {
                Toast::showMessage(this, s(r.error), 1);
                return;
            }
            loggedIn_ = false;
            hide();
            showLogin();
        });
    } else if (chosen == quit) {
        quitting_ = true;
        ipc_->requestShutdown(QStringLiteral("ui_quit"));
        QTimer::singleShot(120, qApp, &QCoreApplication::quit);
    }
}

// ---------------- theme / login ----------------

void MainWindow::applyTheme(const QString& name) {
    if (ThemeManager::instance().themeName() != name) ThemeManager::instance().setTheme(name);
    themeName_ = name;
    qApp->setStyleSheet(appStyleSheet(ThemeManager::instance().theme()));
    const auto& t = ThemeManager::instance().theme();
    if (auto* bar = findChild<QWidget*>(QStringLiteral("TitleBar")))
        bar->setStyleSheet(QStringLiteral("QWidget#TitleBar { background:%1; border:none; "
                                          "border-top-left-radius:14px; border-top-right-radius:14px; }")
                               .arg(t.panelBg.name()));
    if (nav_) nav_->refreshIcons();
    if (themeCombo_) {
        QSignalBlocker b(themeCombo_);
        themeCombo_->setCurrentIndex(name == QStringLiteral("dark") ? 1 : 0);
    }
    if (filesList_)
        filesList_->setStyleSheet(QStringLiteral(
                                      "QListWidget { background: transparent; border: none; outline: none; }"
                                      "QListWidget::item { background: %1; border: 1px solid %2; "
                                      "border-radius: 8px; margin: 3px 0; }"
                                      "QListWidget::item:hover { border-color: #07C160; }")
                                      .arg(t.cardBg.name(), t.border.name()));
    if (contactList_)
        rebuildContacts();
    if (loggedIn_ && filesList_) rebuildFiles();
}

void MainWindow::persistSettings() {
    if (!loggedIn_) return;
    AppRequest req;
    req.kind = AppRequest::Kind::SetSettings;
    req.text1 = themeName_.toStdString();
    req.flag1 = enterSends_;
    req.flag2 = closeToTray_;
    req.flag3 = notifications_;
    ipc_->request(req, [](const AppResponse&) {});
}

void MainWindow::showLogin() {
    if (login_) {
        login_->show();
        login_->raise();
        login_->activateWindow();
        return;
    }
    if (tray_) tray_->hide();
    login_ = new LoginWindow(ipc_, nullptr);
    login_->setAttribute(Qt::WA_DeleteOnClose);
    connect(login_, &QObject::destroyed, this, [this]() { login_ = nullptr; });
    ipc::AppState st;
    st.account_exists = !myId_.isEmpty();
    st.user_id = myId_.toStdString();
    st.nickname = myNick_.toStdString();
    st.server_addr = serverAddr_.toStdString();
    st.server_fingerprint = serverFp_.toStdString();
    st.password_set = passwordSet_;
    login_->prepare(st);
    connect(login_, &LoginWindow::loggedIn, this, [this](const QString& uid) {
        myId_ = uid;
        AppRequest req;
        req.kind = AppRequest::Kind::GetAppState;
        ipc_->request(req, [this](const AppResponse& r) {
            if (r.ok) {
                if (const auto* st = std::get_if<ipc::AppState>(&r.result)) {
                    myNick_ = s(st->nickname);
                    serverAddr_ = s(st->server_addr);
                    serverFp_ = s(st->server_fingerprint);
                    applyTheme(s(st->theme));
                }
            }
            loggedIn_ = true;
            bootstrapStarted_ = true;
            show();
            raise();
            activateWindow();
            nav_->setIdentity(myId_, myNick_);
            if (tray_) tray_->show();
            loadAll();
        });
    });
    if (auto* screen = QGuiApplication::primaryScreen()) {
        const QRect g = screen->availableGeometry();
        login_->move(g.center() - QPoint(login_->width() / 2, login_->height() / 2));
    }
    login_->show();
    login_->raise();
    login_->activateWindow();
}

// ---------------- window chrome ----------------

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (watched && watched->objectName() == QStringLiteral("TitleBar")) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton && windowHandle()) {
                windowHandle()->startSystemMove();
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonDblClick) {
            isMaximized() ? showNormal() : showMaximized();
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

bool MainWindow::nativeEvent(const QByteArray& eventType, void* message, qintptr* result) {
#ifdef Q_OS_WIN
    if (eventType == "windows_generic_MSG") {
        auto* msg = static_cast<MSG*>(message);
        if (msg->message == WM_NCHITTEST && !isMaximized()) {
            const int border = 7;
            const QPoint local = mapFromGlobal(QPoint(GET_X_LPARAM(msg->lParam),
                                                      GET_Y_LPARAM(msg->lParam)));
            const QRect r = rect();
            const bool left = local.x() < border;
            const bool right = local.x() > r.width() - border;
            const bool top = local.y() < border;
            const bool bottom = local.y() > r.height() - border;
            if (top && left) *result = HTTOPLEFT;
            else if (top && right) *result = HTTOPRIGHT;
            else if (bottom && left) *result = HTBOTTOMLEFT;
            else if (bottom && right) *result = HTBOTTOMRIGHT;
            else if (left) *result = HTLEFT;
            else if (right) *result = HTRIGHT;
            else if (top) *result = HTTOP;
            else if (bottom) *result = HTBOTTOM;
            else return QMainWindow::nativeEvent(eventType, message, result);
            return true;
        }
    }
#endif
    return QMainWindow::nativeEvent(eventType, message, result);
}

void MainWindow::resizeEvent(QResizeEvent* e) {
    QMainWindow::resizeEvent(e);
    if (search_) search_->setGeometry(rect());
    if (isMaximized() || isFullScreen()) {
        clearMask();
    } else {
        QPainterPath rounded;
        rounded.addRoundedRect(QRectF(rect()), 14, 14);
        setMask(QRegion(rounded.toFillPolygon().toPolygon()));
    }
}

void MainWindow::changeEvent(QEvent* e) {
    QMainWindow::changeEvent(e);
    if (e->type() == QEvent::WindowStateChange && maxBtn_) {
        maxBtn_->setIcon(makeIcon(isMaximized() ? Icon::Restore : Icon::Maximize,
                                  ThemeManager::instance().theme().subText, 15));
    }
}

void MainWindow::closeEvent(QCloseEvent* e) {
    if (!quitting_ && closeToTray_ && tray_ && tray_->isVisible()) {
        hide();
        e->ignore();
        return;
    }
    quitting_ = true;
    if (ipc_) ipc_->requestShutdown(QStringLiteral("ui_close"));
    QTimer::singleShot(150, qApp, &QCoreApplication::quit);
    QMainWindow::closeEvent(e);
}

} // namespace lanwechat::ui
