#include "main_window.hpp"
#include "login_window.hpp"
#include "overlays.hpp"
#include "ui_common.hpp"

#include <algorithm>
#include <QAbstractButton>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QButtonGroup>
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
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QListView>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QRegion>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>
#include <QWindow>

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
        setProperty("dragWindow", true);
        setFixedWidth(76);
        auto* lay = new QVBoxLayout(this);
        lay->setContentsMargins(10, 16, 10, 12);
        lay->setSpacing(10);

        avatar_ = new AvatarWidget(this);
        avatar_->setSize(40);
        avatar_->setClickable(true);
        auto* avWrap = new QHBoxLayout();
        avWrap->setContentsMargins(0, 0, 0, 8);
        avWrap->addWidget(avatar_, 0, Qt::AlignHCenter);
        lay->addLayout(avWrap);
        QObject::connect(avatar_, &AvatarWidget::clicked, this, [this]() {
            if (onAvatar) onAvatar();
        });

        addButton(lay, Icon::Chat, Icon::ChatFilled, QStringLiteral("聊天"), 0);
        addButton(lay, Icon::Contacts, Icon::ContactsFilled, QStringLiteral("通讯录"), 1);
        addButton(lay, Icon::Folder, Icon::FolderFilled, QStringLiteral("聊天文件"), 2);
        lay->addStretch(1);
        addButton(lay, Icon::Settings, Icon::SettingsFilled, QStringLiteral("设置"), 3);

        dot_ = new QLabel(QStringLiteral("●"), this);
        dot_->setAlignment(Qt::AlignCenter);
        dot_->setFixedHeight(14);
        dot_->setStyleSheet(QStringLiteral("color:#7a7a7a; font-size:9px;"));
        dot_->setToolTip(QStringLiteral("未连接"));
        lay->addWidget(dot_, 0, Qt::AlignHCenter);
    }

    void setPage(int index) {
        for (int i = 0; i < items_.size(); ++i) items_[i].btn->setChecked(i == index);
    }

    void setUnread(int count) { items_[0].badge->setCount(count); }

    void setConnected(bool ok) {
        connected_ = ok;
        dot_->setStyleSheet(ok ? QStringLiteral("color:#0066cc; font-size:9px;")
                               : QStringLiteral("color:#7a7a7a; font-size:9px;"));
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
        Icon activeIcon;
        UnreadBadge* badge;
    };

    void addButton(QVBoxLayout* lay, Icon icon, Icon activeIcon, const QString& tip, int index) {
        auto* btn = new QToolButton(this);
        btn->setObjectName(QStringLiteral("NavButton"));
        btn->setCheckable(true);
        btn->setAutoExclusive(true);
        btn->setFixedSize(44, 44);
        btn->setIconSize(QSize(22, 22));
        btn->setToolTip(tip);
        btn->setAccessibleName(tip);
        btn->setCursor(Qt::PointingHandCursor);
        auto* badge = new UnreadBadge(btn);
        badge->move(26, 4);
        badge->raise();
        lay->addWidget(btn, 0, Qt::AlignHCenter);
        items_.push_back({btn, icon, activeIcon, badge});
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
        const bool active = it.btn->isChecked();
        const QColor c = active ? t.accent : t.muted;
        it.btn->setIcon(makeIcon(active ? it.activeIcon : it.icon, c, 22));
    }

    QVector<Item> items_;
    AvatarWidget* avatar_ = nullptr;
    QLabel* dot_ = nullptr;
    bool connected_ = false;
};

class SearchOverlay : public QWidget {
public:
    SearchOverlay(ipc::IpcClient* ipc, QWidget* parent) : QWidget(parent), ipc_(ipc) {
        setAttribute(Qt::WA_StyledBackground, false);
        hide();
        panel_ = new QFrame(this);
        panel_->setObjectName(QStringLiteral("SearchPanel"));
        auto* lay = new QVBoxLayout(panel_);
        lay->setContentsMargins(22, 20, 22, 16);
        lay->setSpacing(10);

        auto* topRow = new QHBoxLayout();
        auto* title = new QLabel(QStringLiteral("搜索"), panel_);
        title->setStyleSheet(QStringLiteral("font-size:21px; font-weight:600; letter-spacing:0.2px;"));
        topRow->addWidget(title);
        topRow->addStretch(1);
        auto* closeBtn = new QToolButton(panel_);
        closeBtn->setIcon(makeIcon(Icon::Close, ThemeManager::instance().theme().subText, 13));
        closeBtn->setFixedSize(32, 32);
        connect(closeBtn, &QToolButton::clicked, this, &QWidget::hide);
        topRow->addWidget(closeBtn);
        lay->addLayout(topRow);

        edit_ = new QLineEdit(panel_);
        edit_->setObjectName(QStringLiteral("SearchBox"));
        edit_->setPlaceholderText(QStringLiteral("搜索联系人、群聊、聊天记录、文件"));
        edit_->setClearButtonEnabled(true);
        edit_->setMinimumHeight(44);
        edit_->addAction(makeIcon(Icon::Search, ThemeManager::instance().theme().muted, 15),
                         QLineEdit::LeadingPosition);
        lay->addWidget(edit_);

        auto* tabsRow = new QHBoxLayout();
        tabsRow->setSpacing(6);
        auto makeTab = [this](const QString& label, const QString& key) {
            auto* b = new QPushButton(label, panel_);
            b->setObjectName(QStringLiteral("FilterTab"));
            b->setCheckable(true);
            b->setCursor(Qt::PointingHandCursor);
            connect(b, &QPushButton::clicked, this, [this, key]() {
                category_ = key;
                for (auto it = tabs_.begin(); it != tabs_.end(); ++it)
                    it.value()->setChecked(it.key() == category_);
                rebuildView();
            });
            tabs_.insert(key, b);
            return b;
        };
        tabsRow->addWidget(makeTab(QStringLiteral("全部"), QStringLiteral("all")));
        tabsRow->addWidget(makeTab(QStringLiteral("联系人"), QStringLiteral("contacts")));
        tabsRow->addWidget(makeTab(QStringLiteral("群聊"), QStringLiteral("groups")));
        tabsRow->addWidget(makeTab(QStringLiteral("聊天记录"), QStringLiteral("messages")));
        tabsRow->addWidget(makeTab(QStringLiteral("文件"), QStringLiteral("files")));
        tabsRow->addStretch(1);
        tabs_[QStringLiteral("all")]->setChecked(true);
        lay->addLayout(tabsRow);

        list_ = new QListWidget(panel_);
        list_->setStyleSheet(QStringLiteral(
            "QListWidget { background: transparent; border: none; }"
            "QListWidget::item { padding: 7px 10px; border-radius: 8px; }"
            "QListWidget::item:selected { background: rgba(7,193,96,0.14); }"));
        lay->addWidget(list_, 1);
        auto* hint = new QLabel(QStringLiteral("Esc 关闭 · 点击打开对应聊天或文件"), panel_);
        hint->setObjectName(QStringLiteral("Hint"));
        lay->addWidget(hint);

        debounce_ = new QTimer(this);
        debounce_->setSingleShot(true);
        debounce_->setInterval(240);
        connect(edit_, &QLineEdit::textChanged, this, [this]() { debounce_->start(); });
        connect(debounce_, &QTimer::timeout, this, [this]() { doSearch(); });
        connect(list_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
            if (!item) return;
            const QString kind = item->data(Qt::UserRole).toString();
            if (kind.isEmpty()) return;
            if (kind == QStringLiteral("file")) {
                const int idx = item->data(Qt::UserRole + 1).toInt();
                if (idx >= 0 && idx < matchedFiles_.size() && onOpenFile)
                    onOpenFile(matchedFiles_.at(idx));
                hide();
                return;
            }
            if (onOpen) {
                onOpen(kind, item->data(Qt::UserRole + 1).toString(),
                       item->data(Qt::UserRole + 2).toString());
                hide();
            }
        });
        connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this,
                [this]() { applyStyle(); });
    }

    void open() {
        if (!parentWidget()) return;
        setGeometry(parentWidget()->rect());
        category_ = QStringLiteral("all");
        for (auto it = tabs_.begin(); it != tabs_.end(); ++it)
            it.value()->setChecked(it.key() == category_);
        applyStyle();
        show();
        raise();
        edit_->clear();
        list_->clear();
        matchedFiles_.clear();
        hasResult_ = false;
        edit_->setFocus();
    }

    std::function<void(const QString&, const QString&, const QString&)> onOpen;
    std::function<void(const ipc::Attachment&)> onOpenFile;

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), QColor(0, 0, 0, 110));
    }
    void resizeEvent(QResizeEvent* e) override {
        QWidget::resizeEvent(e);
        const int w = qMin(720, width() - 120);
        const int h = qMin(600, height() - 140);
        panel_->setGeometry((width() - w) / 2, 72, w, h);
    }
    void mousePressEvent(QMouseEvent* e) override {
        if (!panel_->geometry().contains(e->pos())) hide();
    }
    void keyPressEvent(QKeyEvent* e) override {
        if (e->key() == Qt::Key_Escape) hide();
        if (e->key() == Qt::Key_Return && list_->currentItem()) {
            auto* item = list_->currentItem();
            const QString kind = item->data(Qt::UserRole).toString();
            if (kind == QStringLiteral("file")) {
                const int idx = item->data(Qt::UserRole + 1).toInt();
                if (idx >= 0 && idx < matchedFiles_.size() && onOpenFile)
                    onOpenFile(matchedFiles_.at(idx));
                hide();
            } else if (!kind.isEmpty() && onOpen) {
                onOpen(kind, item->data(Qt::UserRole + 1).toString(),
                       item->data(Qt::UserRole + 2).toString());
                hide();
            }
        }
        QWidget::keyPressEvent(e);
    }

private:
    void applyStyle() {
        const auto& t = ThemeManager::instance().theme();
        panel_->setStyleSheet(QStringLiteral(
                                  "QFrame#SearchPanel { background:%1; border:1px solid %2; "
                                  "border-radius:18px; }")
                                  .arg(t.cardBg.name(), t.border.name()));
        list_->setStyleSheet(QStringLiteral(
                                 "QListWidget { background: transparent; border: none; }"
                                 "QListWidget::item { padding: 7px 10px; border-radius: 8px; }"
                                 "QListWidget::item:selected { background:%1; }")
                                 .arg(t.accentSoft.name()));
    }

    void doSearch() {
        const QString q = edit_->text().trimmed();
        list_->clear();
        matchedFiles_.clear();
        hasResult_ = false;
        if (q.isEmpty()) return;

        const quint64 seq = ++searchSeq_;
        AppRequest req;
        req.kind = AppRequest::Kind::Search;
        req.text1 = q.toStdString();
        QPointer<SearchOverlay> self(this);
        ipc_->request(req, [self, seq](const AppResponse& r) {
            if (!self || self->searchSeq_ != seq) return;
            if (r.ok) {
                if (const auto* res = std::get_if<ipc::SearchResult>(&r.result)) {
                    self->lastResult_ = *res;
                    self->hasResult_ = true;
                }
            }
            self->rebuildView();
        });

        AppRequest freq;
        freq.kind = AppRequest::Kind::ListAttachments;
        freq.text1 = "";
        ipc_->request(freq, [self, seq, q](const AppResponse& r) {
            if (!self || self->searchSeq_ != seq || !r.ok) return;
            const auto* list = std::get_if<ipc::AttachmentList>(&r.result);
            if (!list) return;
            self->matchedFiles_.clear();
            for (const auto& a : list->attachments) {
                if (s(a.file_name).contains(q, Qt::CaseInsensitive))
                    self->matchedFiles_.push_back(a);
            }
            self->rebuildView();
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

    void rebuildView() {
        list_->clear();
        if (edit_->text().trimmed().isEmpty()) return;
        int count = 0;
        const bool showAll = category_ == QStringLiteral("all");

        if (hasResult_ && (showAll || category_ == QStringLiteral("contacts")) &&
            !lastResult_.contacts.empty()) {
            addHeader(QStringLiteral("联系人"));
            for (const auto& c : lastResult_.contacts) {
                QString name = s(c.remark.empty() ? c.nickname : c.remark);
                if (name.isEmpty()) name = s(c.user_id);
                auto* item = new QListWidgetItem(QStringLiteral("👤  %1  ·  %2").arg(name, s(c.user_id)),
                                                 list_);
                item->setData(Qt::UserRole, QStringLiteral("contact"));
                item->setData(Qt::UserRole + 1, s(c.user_id));
                item->setSizeHint(QSize(0, 40));
                ++count;
            }
        }
        if (hasResult_ && (showAll || category_ == QStringLiteral("groups")) &&
            !lastResult_.groups.empty()) {
            addHeader(QStringLiteral("群聊"));
            for (const auto& g : lastResult_.groups) {
                auto* item = new QListWidgetItem(
                    QStringLiteral("👥  %1").arg(s(g.title.empty() ? g.conv_id : g.title)), list_);
                item->setData(Qt::UserRole, QStringLiteral("group"));
                item->setData(Qt::UserRole + 1, s(g.conv_id));
                item->setSizeHint(QSize(0, 40));
                ++count;
            }
        }
        if (hasResult_ && (showAll || category_ == QStringLiteral("messages")) &&
            !lastResult_.messages.empty()) {
            addHeader(QStringLiteral("聊天记录"));
            for (const auto& m : lastResult_.messages) {
                QString text = s(m.text);
                if (text.isEmpty() && m.has_attachment)
                    text = m.attachment.is_image ? QStringLiteral("[图片]") : QStringLiteral("[文件]");
                if (text.size() > 60) text = text.left(60) + QStringLiteral("…");
                auto* item = new QListWidgetItem(
                    QStringLiteral("💬  %1：%2").arg(s(m.sender_name), text), list_);
                item->setData(Qt::UserRole, QStringLiteral("message"));
                item->setData(Qt::UserRole + 1, s(m.conv_id));
                item->setData(Qt::UserRole + 2, s(m.msg_uuid));
                item->setSizeHint(QSize(0, 40));
                ++count;
            }
        }
        if ((showAll || category_ == QStringLiteral("files")) && !matchedFiles_.isEmpty()) {
            addHeader(QStringLiteral("文件"));
            for (int i = 0; i < matchedFiles_.size(); ++i) {
                const auto& a = matchedFiles_.at(i);
                const QString tag = a.is_image ? QStringLiteral("🖼") : QStringLiteral("📄");
                auto* item = new QListWidgetItem(
                    QStringLiteral("%1  %2  ·  %3")
                        .arg(tag, s(a.file_name), formatFileSize(a.file_size)),
                    list_);
                item->setData(Qt::UserRole, QStringLiteral("file"));
                item->setData(Qt::UserRole + 1, i);
                item->setSizeHint(QSize(0, 40));
                ++count;
            }
        }
        if (count == 0) {
            addHeader(QStringLiteral("未找到相关结果"));
        } else {
            for (int i = 0; i < list_->count(); ++i) {
                if (list_->item(i)->flags() & Qt::ItemIsSelectable) {
                    list_->setCurrentRow(i);
                    break;
                }
            }
        }
    }

    ipc::IpcClient* ipc_;
    QFrame* panel_ = nullptr;
    QLineEdit* edit_ = nullptr;
    QListWidget* list_ = nullptr;
    QTimer* debounce_ = nullptr;
    QHash<QString, QPushButton*> tabs_;
    QString category_ = QStringLiteral("all");
    ipc::SearchResult lastResult_;
    bool hasResult_ = false;
    QVector<ipc::Attachment> matchedFiles_;
    quint64 searchSeq_ = 0;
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
    v->setContentsMargins(24, 20, 24, 22);
    v->setSpacing(12);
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
    setWindowTitle(QStringLiteral("邻犀"));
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
    setWindowIcon(appLogoIcon());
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

QWidget* MainWindow::buildWindowControls(QWidget* parent) {
    auto* bar = new QWidget(parent);
    bar->setObjectName(QStringLiteral("WindowControls"));
    bar->setFixedSize(184, 44);
    auto* lay = new QHBoxLayout(bar);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    auto makeBtn = [&](Icon icon, const QString& tip, const char* objName) {
        auto* b = new QToolButton(bar);
        b->setObjectName(QString::fromLatin1(objName));
        b->setFixedSize(46, 44);
        b->setIcon(makeIcon(icon, QColor("#CCCCCC"), 14));
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        b->setCursor(Qt::PointingHandCursor);
        return b;
    };

    pinBtn_ = makeBtn(Icon::Pin, QStringLiteral("置顶窗口"), "WinCtrlBtn");
    pinBtn_->setCheckable(true);
    pinBtn_->setProperty("ctrlIcon", static_cast<int>(Icon::Pin));
    connect(pinBtn_, &QToolButton::clicked, this, [this](bool checked) {
        alwaysOnTop_ = checked;
        pinBtn_->setIcon(makeIcon(checked ? Icon::PinFilled : Icon::Pin,
                                  checked ? QColor("#2997FF") : QColor("#CCCCCC"), 14));
        pinBtn_->setToolTip(checked ? QStringLiteral("取消置顶") : QStringLiteral("置顶窗口"));
        setWindowFlag(Qt::WindowStaysOnTopHint, checked);
        show();
        raise();
        activateWindow();
#ifdef Q_OS_WIN
        const DWORD cornerPreference = 2; // DWMWCP_ROUND
        DwmSetWindowAttribute(reinterpret_cast<HWND>(winId()), 33, &cornerPreference,
                              sizeof(cornerPreference));
#endif
    });
    lay->addWidget(pinBtn_);

    auto* minBtn = makeBtn(Icon::Minus, QStringLiteral("最小化"), "WinCtrlBtn");
    minBtn->setProperty("ctrlIcon", static_cast<int>(Icon::Minus));
    connect(minBtn, &QToolButton::clicked, this, &QWidget::showMinimized);
    lay->addWidget(minBtn);

    maxBtn_ = makeBtn(Icon::Maximize, QStringLiteral("最大化"), "WinCtrlBtn");
    maxBtn_->setProperty("ctrlIcon", static_cast<int>(Icon::Maximize));
    connect(maxBtn_, &QToolButton::clicked, this,
            [this]() { isMaximized() ? showNormal() : showMaximized(); });
    lay->addWidget(maxBtn_);

    auto* closeBtn = makeBtn(Icon::Close, QStringLiteral("关闭"), "WinCloseBtn");
    closeBtn->setProperty("ctrlIcon", static_cast<int>(Icon::Close));
    connect(closeBtn, &QToolButton::clicked, this, &QWidget::close);
    lay->addWidget(closeBtn);
    return bar;
}

void MainWindow::buildUi() {
    auto* root = new QWidget(this);
    root->setObjectName(QStringLiteral("Root"));
    auto* rootLay = new QVBoxLayout(root);
    rootLay->setContentsMargins(0, 0, 0, 0);
    rootLay->setSpacing(0);

    // Apple global-nav grammar: slim pure-black 44px top bar with brand and controls.
    auto* topBar = new QWidget(root);
    topBar->setObjectName(QStringLiteral("TopBar"));
    topBar->setFixedHeight(44);
    topBar->setProperty("dragWindow", true);
    topBar->installEventFilter(this);
    auto* topLay = new QHBoxLayout(topBar);
    topLay->setContentsMargins(18, 0, 0, 0);
    topLay->setSpacing(10);
    auto* logoLbl = new QLabel(topBar);
    logoLbl->setPixmap(appLogoPixmap(22, 2.0));
    topLay->addWidget(logoLbl);
    auto* brandLbl = new QLabel(QStringLiteral("邻犀"), topBar);
    topLay->addWidget(brandLbl);
    auto* metaLbl = new QLabel(QStringLiteral("局域网 · 端到端加密"), topBar);
    metaLbl->setObjectName(QStringLiteral("Hint"));
    topLay->addWidget(metaLbl);
    topLay->addStretch(1);
    winControls_ = buildWindowControls(topBar);
    topLay->addWidget(winControls_);
    rootLay->addWidget(topBar);

    auto* bodyWidget = new QWidget(root);
    auto* body = new QHBoxLayout(bodyWidget);
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);

    nav_ = new NavBar(bodyWidget);
    nav_->installEventFilter(this);
    body->addWidget(nav_);

    auto* content = new QWidget(bodyWidget);
    auto* contentLay = new QVBoxLayout(content);
    contentLay->setContentsMargins(0, 0, 0, 0);
    contentLay->setSpacing(0);

    connBanner_ = new QFrame(content);
    connBanner_->setObjectName(QStringLiteral("ConnectionBanner"));
    connBanner_->setProperty("dragWindow", true);
    connBanner_->installEventFilter(this);
    auto* bannerLay = new QHBoxLayout(connBanner_);
    bannerLay->setContentsMargins(144, 5, 144, 5);
    bannerLay->setSpacing(0);
    connBannerLabel_ = new QLabel(connBanner_);
    connBannerLabel_->setAlignment(Qt::AlignCenter);
    bannerLay->addWidget(connBannerLabel_, 1);
    connBanner_->hide();
    contentLay->addWidget(connBanner_);

    pages_ = new QStackedWidget(content);
    pages_->addWidget(buildChatsPage());
    pages_->addWidget(buildContactsPage());
    pages_->addWidget(buildFilesPage());
    pages_->addWidget(buildSettingsPage());
    contentLay->addWidget(pages_, 1);
    body->addWidget(content, 1);
    rootLay->addWidget(bodyWidget, 1);
    setCentralWidget(root);

    nav_->onPage = [this](int index) {
        pages_->setCurrentIndex(index);
        if (index == 1) {
            loadContacts();
            loadContactGroups();
        }
        if (index == 2) loadFiles();
        if (index == 3) {
            refreshProfileCard();
            loadContactGroups();
            loadSettings();
        }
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
    panel->setFixedWidth(280);
    auto* pv = new QVBoxLayout(panel);
    pv->setContentsMargins(0, 0, 0, 0);
    pv->setSpacing(0);

    auto* header = new QWidget(panel);
    header->setFixedHeight(106);
    header->setProperty("dragWindow", true);
    header->installEventFilter(this);
    auto* hv = new QVBoxLayout(header);
    hv->setContentsMargins(16, 24, 14, 10);
    hv->setSpacing(10);
    auto* pageTitle = new QLabel(QStringLiteral("聊天"), header);
    pageTitle->setObjectName(QStringLiteral("SidebarTitle"));
    hv->addWidget(pageTitle);
    auto* hh = new QHBoxLayout();
    hh->setContentsMargins(0, 0, 0, 0);
    hh->setSpacing(8);
    sessionSearch_ = new QLineEdit(header);
    sessionSearch_->setObjectName(QStringLiteral("SearchBox"));
    sessionSearch_->setPlaceholderText(QStringLiteral("搜索会话与消息"));
    sessionSearch_->setFixedHeight(34);
    sessionSearch_->addAction(makeIcon(Icon::Search, ThemeManager::instance().theme().muted, 14),
                              QLineEdit::LeadingPosition);
    hh->addWidget(sessionSearch_, 1);
    auto* plus = new QToolButton(header);
    plus->setObjectName(QStringLiteral("SessionPlus"));
    plus->setProperty("plusIcon", static_cast<int>(Icon::Plus));
    plus->setFixedSize(34, 34);
    plus->setIcon(makeIcon(Icon::Plus, ThemeManager::instance().theme().text, 15));
    plus->setIconSize(QSize(15, 15));
    plus->setToolTip(QStringLiteral("发起群聊 / 添加联系人"));
    plus->setAccessibleName(QStringLiteral("新建"));
    plus->setCursor(Qt::PointingHandCursor);
    hh->addWidget(plus);
    hv->addLayout(hh);
    pv->addWidget(header);

    connectionLabel_ = new QLabel(QStringLiteral("正在连接服务器…"), panel);
    connectionLabel_->setObjectName(QStringLiteral("Hint"));
    connectionLabel_->setContentsMargins(14, 2, 12, 6);
    connectionLabel_->hide();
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
    chat_->titleBar()->setProperty("dragWindow", true);
    chat_->titleBar()->installEventFilter(this);
    chat_->emptyPage()->setProperty("dragWindow", true);
    chat_->emptyPage()->installEventFilter(this);
    h->addWidget(chat_, 1);

    auto* plusMenu = new QMenu(plus);
    preparePopupMenu(plusMenu);
    auto* actGroup = plusMenu->addAction(QStringLiteral("发起群聊"));
    auto* actAdd = plusMenu->addAction(QStringLiteral("添加联系人"));
    auto* actSearch = plusMenu->addAction(QStringLiteral("搜索"));
    connect(plus, &QToolButton::clicked, this, [plus, plusMenu]() {
        plusMenu->exec(plus->mapToGlobal(QPoint(0, plus->height() + 4)));
    });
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
        preparePopupMenu(&menu);
        auto* read = menu.addAction(QStringLiteral("标为已读"));
        auto* pin = menu.addAction(c.pinned ? QStringLiteral("取消置顶") : QStringLiteral("置顶会话"));
        auto* mute = menu.addAction(c.muted ? QStringLiteral("开启消息提醒")
                                            : QStringLiteral("消息免打扰"));
        auto* info = menu.addAction(QStringLiteral("聊天信息"));
        menu.addSeparator();
        auto* del = addDangerMenuAction(&menu, QStringLiteral("删除会话"));
        QAction* chosen = menu.exec(sessionList_->mapToGlobal(pos));
        if (!chosen) return;
        if (chosen == read) {
            markConversationRead(convId);
        } else if (chosen == info) {
            if (c.conv_type == "group")
                showGroupInfo(convId);
            else
                showChatInfo(convId);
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
    connect(chat_, &ChatPanel::pickFiles, this, &MainWindow::pickFiles);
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
        if (convId.isEmpty()) return;
        if (group) showGroupInfo(convId);
        else showChatInfo(convId);
    });
    connect(chat_, &ChatPanel::screenshotRequested, this, &MainWindow::startScreenshot);
    connect(chat_, &ChatPanel::historyRequested, this,
            [this]() { showChatFiles(currentConvId_); });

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
    left->setFixedWidth(280);
    auto* lv = new QVBoxLayout(left);
    lv->setContentsMargins(0, 0, 0, 0);
    lv->setSpacing(0);
    auto* header = new QWidget(left);
    header->setFixedHeight(106);
    header->setProperty("dragWindow", true);
    header->installEventFilter(this);
    auto* hv = new QVBoxLayout(header);
    hv->setContentsMargins(16, 24, 14, 10);
    hv->setSpacing(10);
    auto* titleLbl = new QLabel(QStringLiteral("通讯录"), header);
    titleLbl->setObjectName(QStringLiteral("SidebarTitle"));
    hv->addWidget(titleLbl);
    auto* hh = new QHBoxLayout();
    hh->setContentsMargins(0, 0, 0, 0);
    hh->setSpacing(8);
    contactSearch_ = new QLineEdit(header);
    contactSearch_->setObjectName(QStringLiteral("SearchBox"));
    contactSearch_->setPlaceholderText(QStringLiteral("搜索联系人"));
    contactSearch_->setFixedHeight(34);
    contactSearch_->addAction(makeIcon(Icon::Search, ThemeManager::instance().theme().muted, 14),
                              QLineEdit::LeadingPosition);
    hh->addWidget(contactSearch_, 1);
    auto* add = new QToolButton(header);
    add->setObjectName(QStringLiteral("SessionPlus"));
    add->setProperty("plusIcon", static_cast<int>(Icon::Plus));
    add->setFixedSize(34, 34);
    add->setIcon(makeIcon(Icon::Plus, ThemeManager::instance().theme().text, 15));
    add->setIconSize(QSize(15, 15));
    add->setToolTip(QStringLiteral("添加联系人"));
    add->setAccessibleName(QStringLiteral("添加联系人"));
    add->setCursor(Qt::PointingHandCursor);
    hh->addWidget(add);
    groupBtn_ = new QToolButton(header);
    groupBtn_->setObjectName(QStringLiteral("SessionPlus"));
    groupBtn_->setProperty("plusIcon", static_cast<int>(Icon::Folder));
    groupBtn_->setFixedSize(34, 34);
    groupBtn_->setIcon(makeIcon(Icon::Folder, ThemeManager::instance().theme().text, 15));
    groupBtn_->setIconSize(QSize(15, 15));
    groupBtn_->setToolTip(QStringLiteral("管理分组"));
    groupBtn_->setAccessibleName(QStringLiteral("管理分组"));
    groupBtn_->setCursor(Qt::PointingHandCursor);
    hh->addWidget(groupBtn_);
    hv->addLayout(hh);
    lv->addWidget(header);
    contactList_ = new QListWidget(left);
    contactList_->setObjectName(QStringLiteral("ContactList"));
    lv->addWidget(contactList_, 1);
    h->addWidget(left);

    contactDetail_ = new QWidget(page);
    contactDetail_->setObjectName(QStringLiteral("ContactDetail"));
    contactDetail_->setProperty("dragWindow", true);
    contactDetail_->installEventFilter(this);
    auto* dv = new QVBoxLayout(contactDetail_);
    dv->setContentsMargins(48, 48, 48, 48);
    dv->addStretch(1);
    auto* avRow = new QHBoxLayout();
    contactAvatar_ = new AvatarWidget(contactDetail_);
    contactAvatar_->setSize(104);
    avRow->addStretch(1);
    avRow->addWidget(contactAvatar_);
    avRow->addStretch(1);
    dv->addLayout(avRow);
    dv->addSpacing(12);
    contactName_ = new QLabel(QStringLiteral("选择一个联系人"), contactDetail_);
    contactName_->setAlignment(Qt::AlignCenter);
    contactName_->setStyleSheet(QStringLiteral("font-size:34px; font-weight:600; letter-spacing:-0.4px;"));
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
    contactChatBtn_->setMinimumHeight(44);
    contactChatBtn_->setCursor(Qt::PointingHandCursor);
    contactChatBtn_->setEnabled(false);
    btnRow->addWidget(contactChatBtn_);
    btnRow->addStretch(1);
    dv->addLayout(btnRow);
    dv->addStretch(2);
    h->addWidget(contactDetail_, 1);

    connect(add, &QToolButton::clicked, this, &MainWindow::showAddContact);
    connect(groupBtn_, &QToolButton::clicked, this, &MainWindow::showManageGroupsMenu);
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
    connect(contactList_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        if (!item) return;
        const QString uid = item->data(Qt::UserRole).toString();
        if (uid.isEmpty()) return;
        if (uid == myId_) {
            nav_->setPage(3);
            pages_->setCurrentIndex(3);
            refreshProfileCard();
            return;
        }
        QString name = uid;
        for (const auto& c : contacts_) {
            if (s(c.user_id) == uid) {
                name = s(c.remark.empty() ? c.nickname : c.remark);
                if (name.isEmpty()) name = uid;
                break;
            }
        }
        openDirectChat(uid, name);
    });
    connect(contactList_, &QListWidget::currentItemChanged, this,
            [this](QListWidgetItem* cur, QListWidgetItem*) {
                if (!cur) return;
                selectedContact_ = cur->data(Qt::UserRole).toString();
                if (selectedContact_.isEmpty()) return;
                if (selectedContact_ == myId_) {
                    const QString display = myNick_.isEmpty() ? myId_ : myNick_;
                    contactAvatar_->setIdentity(myId_, display);
                    contactName_->setText(display + QStringLiteral("（我）"));
                    contactId_->setText(QStringLiteral("ID：") + myId_);
                    contactStatus_->setText(
                        QStringLiteral("<span style='color:#0066CC'>●</span> 当前账号"));
                    const QString groupName = contactGroupNameFor(myId_);
                    contactGroupsLabel_->setText(
                        groupName.isEmpty() ? QStringLiteral("未分组")
                                            : QStringLiteral("分组：") + groupName);
                    contactChatBtn_->setText(QStringLiteral("编辑个人资料 / 分组"));
                    contactChatBtn_->setEnabled(true);
                    return;
                }
                for (const auto& c : contacts_) {
                    if (s(c.user_id) != selectedContact_) continue;
                    QString name = s(c.remark.empty() ? c.nickname : c.remark);
                    if (name.isEmpty()) name = s(c.user_id);
                    contactAvatar_->setIdentity(s(c.user_id), name);
                    contactName_->setText(name);
                    contactId_->setText(QStringLiteral("ID：") + s(c.user_id));
                    contactStatus_->setText(
                        c.online ? QStringLiteral("<span style='color:#0066CC'>●</span> 在线")
                                 : QStringLiteral("<span style='color:#7A7A7A'>○</span> 离线"));
                    const QString groupName = contactGroupNameFor(selectedContact_);
                    contactGroupsLabel_->setText(
                        groupName.isEmpty() ? QStringLiteral("未分组")
                                            : QStringLiteral("分组：") + groupName);
                    contactChatBtn_->setText(QStringLiteral("发送消息"));
                    contactChatBtn_->setEnabled(true);
                    break;
                }
            });
    connect(contactChatBtn_, &QPushButton::clicked, this, [this]() {
        if (selectedContact_.isEmpty()) return;
        if (selectedContact_ == myId_) {
            nav_->setPage(3);
            pages_->setCurrentIndex(3);
            refreshProfileCard();
            return;
        }
        QString name = selectedContact_;
        for (const auto& c : contacts_)
            if (s(c.user_id) == selectedContact_)
                name = s(c.remark.empty() ? c.nickname : c.remark);
        openDirectChat(selectedContact_, name);
    });
    return page;
}

QWidget* MainWindow::buildFilesPage() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("FilesPage"));
    page->setProperty("dragWindow", true);
    page->installEventFilter(this);
    auto* v = new QVBoxLayout(page);
    v->setContentsMargins(40, 28, 40, 28);
    v->setSpacing(12);

    auto* head = new QHBoxLayout();
    auto* t = new QLabel(QStringLiteral("聊天文件"), page);
    t->setObjectName(QStringLiteral("PageTitle"));
    head->addWidget(t);
    head->addStretch(1);
    v->addLayout(head);

    auto* sub = new QLabel(QStringLiteral("查找并管理本机收发的图片与文件"), page);
    sub->setObjectName(QStringLiteral("Hint"));
    v->addWidget(sub);

    filesView_ = new ChatFilesWidget(page);
    filesView_->setScopeToggleVisible(false);
    filesView_->setLocateVisible(false);
    v->addWidget(filesView_, 1);

    connect(filesView_, &ChatFilesWidget::refreshRequested, this, &MainWindow::loadFiles);
    connect(filesView_, &ChatFilesWidget::openRequested, this,
            [this](const Attachment& att) { openAttachment(att, false); });
    connect(filesView_, &ChatFilesWidget::saveRequested, this,
            [this](const Attachment& att) { openAttachment(att, true); });
    return page;
}

QWidget* MainWindow::buildSettingsPage() {
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("SettingsPage"));
    auto* outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto* scroll = new QScrollArea(page);
    scroll->setObjectName(QStringLiteral("SettingsScroll"));
    scroll->setWidgetResizable(true);
    scroll->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->viewport()->setObjectName(QStringLiteral("SettingsViewport"));
    scroll->viewport()->setAutoFillBackground(false);
    auto* content = new QWidget(scroll);
    content->setObjectName(QStringLiteral("SettingsScrollContent"));
    content->setAutoFillBackground(false);
    content->setMaximumWidth(920);
    auto* v = new QVBoxLayout(content);
    v->setContentsMargins(40, 18, 40, 40);
    v->setSpacing(20);

    auto* headerBox = new QWidget(content);
    headerBox->setProperty("dragWindow", true);
    headerBox->installEventFilter(this);
    auto* headerLay = new QVBoxLayout(headerBox);
    headerLay->setContentsMargins(0, 0, 0, 8);
    headerLay->setSpacing(6);
    auto* title = new QLabel(QStringLiteral("设置"), headerBox);
    title->setObjectName(QStringLiteral("PageTitle"));
    headerLay->addWidget(title);
    auto* sub = new QLabel(QStringLiteral("个人资料、外观、聊天、服务器与数据管理"), headerBox);
    sub->setObjectName(QStringLiteral("Hint"));
    headerLay->addWidget(sub);
    v->addWidget(headerBox);

    QVBoxLayout* body = nullptr;
    auto* profileCard = makeCard(content, QStringLiteral("个人资料"), &body);
    auto* topProf = new QHBoxLayout();
    topProf->setSpacing(16);
    profileAvatarPreview_ = new AvatarWidget(profileCard);
    profileAvatarPreview_->setSize(64);
    topProf->addWidget(profileAvatarPreview_);

    auto* profMeta = new QVBoxLayout();
    profMeta->setSpacing(4);
    profileIdLabel_ = new QLabel(QStringLiteral("账号：-"), profileCard);
    profileIdLabel_->setObjectName(QStringLiteral("Sub"));
    profMeta->addWidget(profileIdLabel_);
    auto* nickRow = new QHBoxLayout();
    nickRow->setSpacing(8);
    auto* nickLbl = new QLabel(QStringLiteral("昵称"), profileCard);
    nickLbl->setFixedWidth(48);
    profileNickEdit_ = new QLineEdit(profileCard);
    profileNickEdit_->setObjectName(QStringLiteral("FormInput"));
    profileNickEdit_->setPlaceholderText(QStringLiteral("输入显示昵称"));
    profileNickEdit_->setMinimumHeight(44);
    nickRow->addWidget(nickLbl);
    nickRow->addWidget(profileNickEdit_, 1);
    profMeta->addLayout(nickRow);

    auto* grpRow = new QHBoxLayout();
    grpRow->setSpacing(8);
    auto* grpLbl = new QLabel(QStringLiteral("分组"), profileCard);
    grpLbl->setFixedWidth(48);
    profileGroupCombo_ = new StyledComboBox(profileCard);
    profileGroupCombo_->setFixedHeight(44);
    profileGroupCombo_->setMaxVisibleItems(8);
    auto* newGrpBtn = new QPushButton(QStringLiteral("新建分组"), profileCard);
    newGrpBtn->setObjectName(QStringLiteral("Ghost"));
    newGrpBtn->setMinimumHeight(40);
    newGrpBtn->setCursor(Qt::PointingHandCursor);
    grpRow->addWidget(grpLbl);
    grpRow->addWidget(profileGroupCombo_, 1);
    grpRow->addWidget(newGrpBtn);
    profMeta->addLayout(grpRow);
    topProf->addLayout(profMeta, 1);
    body->addLayout(topProf);

    auto* avatarHead = new QHBoxLayout();
    auto* avatarLbl = new QLabel(QStringLiteral("选择头像"), profileCard);
    avatarLbl->setObjectName(QStringLiteral("Sub"));
    avatarHead->addWidget(avatarLbl);
    avatarHead->addStretch(1);
    auto* uploadAvatarBtn = new QPushButton(QStringLiteral("上传图片…"), profileCard);
    uploadAvatarBtn->setObjectName(QStringLiteral("Ghost"));
    auto* resetAvatarBtn = new QPushButton(QStringLiteral("恢复默认"), profileCard);
    resetAvatarBtn->setObjectName(QStringLiteral("Ghost"));
    avatarHead->addWidget(uploadAvatarBtn);
    avatarHead->addWidget(resetAvatarBtn);
    body->addLayout(avatarHead);

    profileAvatarGroup_ = new QButtonGroup(profileCard);
    profileAvatarGroup_->setExclusive(true);
    profilePresetBtns_.clear();
    auto* grid = new QGridLayout();
    grid->setSpacing(8);
    const auto& presets = presetAvatars();
    for (int i = 0; i < presets.size(); ++i) {
        const auto& preset = presets.at(i);
        auto* btn = new QToolButton(profileCard);
        btn->setObjectName(QStringLiteral("AvatarPresetBtn"));
        btn->setAutoRaise(false);
        btn->setToolButtonStyle(Qt::ToolButtonIconOnly);
        btn->setCheckable(true);
        btn->setFixedSize(52, 52);
        btn->setIconSize(QSize(44, 44));
        btn->setCursor(Qt::PointingHandCursor);
        btn->setToolTip(preset.label);
        btn->setProperty("avatarId", preset.id);
        btn->setIcon(QIcon(avatarPixmapForSpec(preset.id, 72)));
        profileAvatarGroup_->addButton(btn, i);
        profilePresetBtns_.push_back(btn);
        grid->addWidget(btn, i / 8, i % 8);
        connect(btn, &QToolButton::clicked, this, [this, spec = preset.id]() {
            draftAvatarSpec_ = spec;
            if (profileAvatarPreview_) {
                profileAvatarPreview_->setAvatarSpec(draftAvatarSpec_);
            }
        });
    }
    auto* gridWrap = new QHBoxLayout();
    gridWrap->addLayout(grid);
    gridWrap->addStretch(1);
    body->addLayout(gridWrap);

    auto* profActRow = new QHBoxLayout();
    profActRow->addStretch(1);
    profileSaveBtn_ = new QPushButton(QStringLiteral("保存个人资料"), profileCard);
    profileSaveBtn_->setObjectName(QStringLiteral("Primary"));
    profActRow->addWidget(profileSaveBtn_);
    body->addLayout(profActRow);
    v->addWidget(profileCard);

    connect(profileNickEdit_, &QLineEdit::textChanged, this, [this](const QString& txt) {
        if (!profileAvatarPreview_) return;
        const QString display = txt.trimmed().isEmpty() ? myId_ : txt.trimmed();
        profileAvatarPreview_->setIdentity(myId_, display);
        profileAvatarPreview_->setAvatarSpec(draftAvatarSpec_);
    });
    connect(newGrpBtn, &QPushButton::clicked, this, [this]() {
        if (myId_.isEmpty()) return;
        createContactGroup({myId_});
    });
    connect(uploadAvatarBtn, &QPushButton::clicked, this, &MainWindow::pickProfileAvatar);
    connect(resetAvatarBtn, &QPushButton::clicked, this, [this]() {
        draftAvatarSpec_.clear();
        if (profileAvatarGroup_) {
            const bool prevExcl = profileAvatarGroup_->exclusive();
            profileAvatarGroup_->setExclusive(false);
            for (auto* b : profilePresetBtns_) b->setChecked(false);
            profileAvatarGroup_->setExclusive(prevExcl);
        }
        if (profileAvatarPreview_) profileAvatarPreview_->setAvatarSpec(QString());
    });
    connect(profileSaveBtn_, &QPushButton::clicked, this, &MainWindow::saveProfile);

    auto* appearance = makeCard(content, QStringLiteral("外观"), &body);
    auto* themeRow = new QHBoxLayout();
    auto* themeLabel = new QLabel(QStringLiteral("外观模式"), appearance);
    themeRow->addWidget(themeLabel);
    themeRow->addStretch(1);
    auto* themeTrack = new QFrame(appearance);
    themeTrack->setObjectName(QStringLiteral("ThemeTrack"));
    auto* trackLay = new QHBoxLayout(themeTrack);
    trackLay->setContentsMargins(3, 3, 3, 3);
    trackLay->setSpacing(3);
    themeLightBtn_ = new QPushButton(QStringLiteral("浅色"), themeTrack);
    themeLightBtn_->setObjectName(QStringLiteral("ThemeSegBtn"));
    themeLightBtn_->setCheckable(true);
    themeLightBtn_->setCursor(Qt::PointingHandCursor);
    themeLightBtn_->setFixedHeight(30);
    themeLightBtn_->setMinimumWidth(76);
    themeDarkBtn_ = new QPushButton(QStringLiteral("深色"), themeTrack);
    themeDarkBtn_->setObjectName(QStringLiteral("ThemeSegBtn"));
    themeDarkBtn_->setCheckable(true);
    themeDarkBtn_->setCursor(Qt::PointingHandCursor);
    themeDarkBtn_->setFixedHeight(30);
    themeDarkBtn_->setMinimumWidth(76);
    auto* themeGroup = new QButtonGroup(themeTrack);
    themeGroup->setExclusive(true);
    themeGroup->addButton(themeLightBtn_, 0);
    themeGroup->addButton(themeDarkBtn_, 1);
    trackLay->addWidget(themeLightBtn_);
    trackLay->addWidget(themeDarkBtn_);
    themeRow->addWidget(themeTrack);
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

    auto* dataCard = makeCard(content, QStringLiteral("数据管理"), &body);
    dataDirLabel_ = new QLabel(QStringLiteral("当前账号存储目录：加载中…"), dataCard);
    dataDirLabel_->setObjectName(QStringLiteral("Sub"));
    dataDirLabel_->setWordWrap(true);
    dataDirLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    body->addWidget(dataDirLabel_);

    auto* dataRow = new QHBoxLayout();
    openDataDirBtn_ = new QPushButton(QStringLiteral("打开数据目录"), dataCard);
    openDataDirBtn_->setObjectName(QStringLiteral("Ghost"));
    auto* exportBtn = new QPushButton(QStringLiteral("导出聊天备份"), dataCard);
    exportBtn->setObjectName(QStringLiteral("Ghost"));
    auto* importBtn = new QPushButton(QStringLiteral("导入备份"), dataCard);
    importBtn->setObjectName(QStringLiteral("Ghost"));
    dataRow->addWidget(openDataDirBtn_);
    dataRow->addWidget(exportBtn);
    dataRow->addWidget(importBtn);
    dataRow->addStretch(1);
    body->addLayout(dataRow);
    auto* note = new QLabel(
        QStringLiteral("聊天数据库（chat_data）与收发文件（chat_files）按账号分目录保存在文档/lanchat下；可导出加密备份文件。"),
        dataCard);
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
        QStringLiteral("邻犀 0.1.0 · IPC 协议 v2"), content);
    versionLabel_->setObjectName(QStringLiteral("Hint"));
    v->addWidget(versionLabel_);
    v->addStretch(1);

    scroll->setWidget(content);
    outer->addWidget(scroll, 1);

    connect(openDataDirBtn_, &QPushButton::clicked, this, [this]() {
        const QString target = dataDir_.isEmpty() ? ipc::IpcClient::defaultDataDir() : dataDir_;
        QDir().mkpath(target);
        QDesktopServices::openUrl(QUrl::fromLocalFile(target));
    });
    connect(themeLightBtn_, &QPushButton::clicked, this, [this]() {
        applyTheme(QStringLiteral("light"));
        persistSettings();
    });
    connect(themeDarkBtn_, &QPushButton::clicked, this, [this]() {
        applyTheme(QStringLiteral("dark"));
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
            this, QStringLiteral("导出聊天备份"),
            QDir::homePath() + QStringLiteral("/linxi-backup.lanwx"),
            QStringLiteral("邻犀备份 (*.lanwx)"));
        if (path.isEmpty()) return;
        bool ok = false;
        const QString pass = promptText(this, QStringLiteral("设置备份口令"),
                                        QStringLiteral("口令（至少 8 位）"), QString(), &ok, true);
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
            QStringLiteral("邻犀备份 (*.lanwx)"));
        if (path.isEmpty()) return;
        bool ok = false;
        const QString pass = promptText(this, QStringLiteral("输入备份口令"),
                                        QStringLiteral("口令"), QString(), &ok, true);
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

static QIcon unreadTrayIcon() {
    QPixmap pm = appLogoPixmap(32, 1.0);
    if (pm.isNull()) return appLogoIcon();
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const int r = qMax(4, pm.width() / 5);
    const QRectF badge(pm.width() - 2 * r - 1, pm.height() - 2 * r - 1, 2 * r, 2 * r);
    p.setPen(QPen(Qt::white, 1.5));
    p.setBrush(QColor("#D70015"));
    p.drawEllipse(badge);
    p.end();
    return QIcon(pm);
}

void MainWindow::buildTray() {
    if (!QSystemTrayIcon::isSystemTrayAvailable()) return;
    tray_ = new QSystemTrayIcon(appLogoIcon(), this);
    tray_->setToolTip(QStringLiteral("邻犀"));
    trayBlinkTimer_ = new QTimer(this);
    trayBlinkTimer_->setInterval(550);
    connect(trayBlinkTimer_, &QTimer::timeout, this, [this]() {
        if (!tray_) return;
        trayBlinkOn_ = !trayBlinkOn_;
        tray_->setIcon(trayBlinkOn_ ? unreadTrayIcon() : appLogoIcon());
    });
    auto* menu = new QMenu(this);
    showAction_ = menu->addAction(QStringLiteral("显示主窗口"));
    menu->addSeparator();
    quitAction_ = menu->addAction(QStringLiteral("退出"));
    tray_->setContextMenu(menu);
    connect(showAction_, &QAction::triggered, this, [this]() {
        showNormal();
        raise();
        activateWindow();
        stopTaskbarFlash();
    });
    connect(quitAction_, &QAction::triggered, this, [this]() {
        quitting_ = true;
        ipc_->requestShutdown(QStringLiteral("tray_quit"));
        QTimer::singleShot(120, qApp, &QCoreApplication::quit);
    });
    connect(tray_, &QSystemTrayIcon::messageClicked, this, [this]() {
        showNormal();
        raise();
        activateWindow();
        if (!lastNotifyConvId_.isEmpty()) openConversation(lastNotifyConvId_);
        stopTaskbarFlash();
    });
    connect(tray_, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
                    showNormal();
                    raise();
                    activateWindow();
                    if (!lastNotifyConvId_.isEmpty() && sessionModel_ &&
                        sessionModel_->totalUnread() > 0) {
                        openConversation(lastNotifyConvId_);
                    }
                    stopTaskbarFlash();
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
        myAvatar_ = s(st->avatar);
        if (!myId_.isEmpty()) setAvatarForId(myId_, myAvatar_);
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
    serverInfoLabel_->setText(serverAddr_.isEmpty() ? QStringLiteral("未设置") : serverAddr_);
    refreshProfileCard();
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
        if (!myId_.isEmpty()) setUserOnlineStatus(myId_, true);
        for (const auto& c : list->contacts) {
            contacts_.push_back(c);
            setAvatarForId(s(c.user_id), s(c.avatar));
            setUserOnlineStatus(s(c.user_id), c.online);
        }
        contactModel_->setContacts(contacts_);
        rebuildContacts();
        refreshProfileGroupOptions();
        if (sessionList_) sessionList_->viewport()->update();
        if (chat_) {
            for (auto* lv : chat_->findChildren<QListView*>()) lv->viewport()->update();
        }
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
        dataDir_ = s(st->data_dir);
        if (dataDir_.isEmpty()) dataDir_ = ipc::IpcClient::defaultDataDir();
        QSignalBlocker b1a(themeLightBtn_);
        QSignalBlocker b1b(themeDarkBtn_);
        QSignalBlocker b2(enterSendsBox_);
        QSignalBlocker b3(closeTrayBox_);
        QSignalBlocker b4(notifyBox_);
        const bool isDark = s(st->theme) == QStringLiteral("dark");
        if (themeLightBtn_) themeLightBtn_->setChecked(!isDark);
        if (themeDarkBtn_) themeDarkBtn_->setChecked(isDark);
        enterSendsBox_->setChecked(enterSends_);
        closeTrayBox_->setChecked(closeToTray_);
        notifyBox_->setChecked(notifications_);
        applyTheme(s(st->theme));
        chat_->setEnterSends(enterSends_);
        serverInfoLabel_->setText(serverAddr_.isEmpty() ? QStringLiteral("未设置") : serverAddr_);
        if (dataDirLabel_) {
            dataDirLabel_->setText(QStringLiteral("当前账号存储目录：") + dataDir_);
        }
        refreshProfileGroupOptions();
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

    QVector<Contact> entries = contacts_;
    if (!myId_.isEmpty()) {
        bool hasSelf = false;
        for (const auto& c : entries) {
            if (s(c.user_id) == myId_) {
                hasSelf = true;
                break;
            }
        }
        if (!hasSelf) {
            Contact me;
            me.user_id = myId_.toStdString();
            me.nickname = myNick_.toStdString();
            me.avatar = myAvatar_.toStdString();
            me.online = true;
            entries.push_front(me);
        }
    }

    auto displayName = [](const Contact& c) {
        QString name = s(c.remark.empty() ? c.nickname : c.remark);
        if (name.isEmpty()) name = s(c.user_id);
        return name;
    };
    auto addHeader = [this](const QString& text) {
        auto* item = new QListWidgetItem(QStringLiteral("  ") + text, contactList_);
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
        const QString uid = s(c.user_id);
        const bool isSelf = !myId_.isEmpty() && uid == myId_;
        const QString baseName = displayName(c);
        const QString shownName = isSelf ? baseName + QStringLiteral(" (我)") : baseName;
        auto* item = new QListWidgetItem(contactList_);
        item->setData(Qt::UserRole, uid);
        item->setData(Qt::UserRole + 1, shownName + QStringLiteral(" ") + uid);
        item->setSizeHint(QSize(0, 64));
        auto* row = new QWidget(contactList_);
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(16, 9, 14, 9);
        h->setSpacing(12);
        auto* av = new AvatarWidget(row);
        av->setSize(40);
        av->setIdentity(uid, baseName);
        h->addWidget(av);
        auto* col = new QVBoxLayout();
        col->setSpacing(2);
        auto* n = new QLabel(shownName, row);
        n->setStyleSheet(QStringLiteral("font-size:14px; font-weight:600;"));
        auto* id = new QLabel(QStringLiteral("ID：") + uid, row);
        id->setObjectName(QStringLiteral("Sub"));
        col->addWidget(n);
        col->addWidget(id);
        h->addLayout(col, 1);

        contactList_->setItemWidget(item, row);
    };

    QSet<QString> assigned;
    for (const auto& g : contactGroups_) {
        QVector<Contact> members;
        for (const auto& c : entries) {
            const QString uid = s(c.user_id);
            if (assigned.contains(uid)) continue;
            for (const auto& m : g.member_ids) {
                if (s(m) == uid) {
                    members.push_back(c);
                    assigned.insert(uid);
                    break;
                }
            }
        }
        std::sort(members.begin(), members.end(), [&](const Contact& a, const Contact& b) {
            const bool aSelf = s(a.user_id) == myId_;
            const bool bSelf = s(b.user_id) == myId_;
            if (aSelf != bSelf) return aSelf;
            return displayName(a).localeAwareCompare(displayName(b)) < 0;
        });
        addHeader(QStringLiteral("%1 · %2").arg(s(g.name)).arg(members.size()));
        for (const auto& c : members) addContact(c);
    }
    QVector<Contact> ungrouped;
    for (const auto& c : entries) {
        if (!assigned.contains(s(c.user_id))) ungrouped.push_back(c);
    }
    std::sort(ungrouped.begin(), ungrouped.end(), [&](const Contact& a, const Contact& b) {
        const bool aSelf = s(a.user_id) == myId_;
        const bool bSelf = s(b.user_id) == myId_;
        if (aSelf != bSelf) return aSelf;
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
    if (!keep.isEmpty() && contactGroupsLabel_) {
        const QString groupName = contactGroupNameFor(keep);
        contactGroupsLabel_->setText(
            groupName.isEmpty() ? QStringLiteral("未分组")
                                : QStringLiteral("分组：") + groupName);
        if (keep == myId_ && contactAvatar_ && contactName_) {
            const QString display = myNick_.isEmpty() ? myId_ : myNick_;
            contactAvatar_->setIdentity(myId_, display);
            contactName_->setText(display + QStringLiteral("（我）"));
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
        refreshProfileGroupOptions();
    });
}

void MainWindow::persistContactGroups(const QString& preferredGroup,
                                      std::function<void(bool)> onDone) {
    AppRequest req;
    req.kind = AppRequest::Kind::SaveContactGroups;
    // Only "my group" is sent; the core ignores edits to other users' groups.
    const QString myGroupName = contactGroupNameFor(myId_);
    if (!myGroupName.isEmpty()) {
        ipc::ContactGroup g;
        g.group_id = myGroupName.toStdString();
        g.name = myGroupName.toStdString();
        g.member_ids.push_back(myId_.toStdString());
        req.groups.push_back(g);
    }
    ipc_->request(req, [this, preferredGroup, cb = std::move(onDone)](const AppResponse& r) {
        if (!r.ok) {
            Toast::showMessage(this, QStringLiteral("分组同步失败：") + s(r.error), 1);
            if (cb) cb(false);
            return;
        }
        const auto* list = std::get_if<ipc::ContactGroupList>(&r.result);
        if (list) {
            contactGroups_.clear();
            for (const auto& g : list->groups) contactGroups_.push_back(g);
        }
        rebuildContacts();
        refreshProfileGroupOptions(preferredGroup.isEmpty() ? contactGroupFor(myId_)
                                                            : preferredGroup);
        if (cb) cb(true);
    });
}

QString MainWindow::contactGroupFor(const QString& userId) const {
    if (userId.isEmpty()) return {};
    for (const auto& g : contactGroups_) {
        for (const auto& m : g.member_ids) {
            if (s(m) == userId) return s(g.group_id);
        }
    }
    return {};
}

QString MainWindow::contactGroupNameFor(const QString& userId) const {
    if (userId.isEmpty()) return {};
    for (const auto& g : contactGroups_) {
        for (const auto& m : g.member_ids) {
            if (s(m) == userId) return s(g.name);
        }
    }
    return {};
}

void MainWindow::createContactGroup(const QStringList& members) {
    Q_UNUSED(members);
    if (myId_.isEmpty()) return;
    bool ok = false;
    const QString name = promptText(this, QStringLiteral("新建分组"),
                                    QStringLiteral("分组名称"), QString(), &ok)
                             .trimmed();
    if (!ok || name.isEmpty()) return;
    if (name.size() > 40) {
        Toast::showMessage(this, QStringLiteral("分组名称不超过 40 字"), 1);
        return;
    }
    // A user can only set their own group; never move other contacts.
    const std::string myStdId = myId_.toStdString();
    bool exists = false;
    for (auto& g : contactGroups_) {
        auto& ids = g.member_ids;
        ids.erase(std::remove(ids.begin(), ids.end(), myStdId), ids.end());
        if (s(g.group_id) == name || s(g.name) == name) {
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
    refreshProfileGroupOptions(name);
    persistContactGroups(name);
}

void MainWindow::assignContactToGroup(const QString& contactId, const QString& groupId) {
    if (contactId != myId_) {
        Toast::showMessage(this, QStringLiteral("不能修改好友的分组"), 1);
        return;
    }
    const std::string id = contactId.toStdString();
    const QString targetName = groupId.trimmed();
    for (auto& g : contactGroups_) {
        auto& ids = g.member_ids;
        ids.erase(std::remove(ids.begin(), ids.end(), id), ids.end());
    }
    if (!targetName.isEmpty()) {
        bool placed = false;
        for (auto& g : contactGroups_) {
            if (s(g.group_id) == targetName || s(g.name) == targetName) {
                g.member_ids.push_back(id);
                placed = true;
                break;
            }
        }
        if (!placed) {
            ipc::ContactGroup group;
            group.group_id = targetName.toStdString();
            group.name = targetName.toStdString();
            group.member_ids.push_back(id);
            contactGroups_.push_back(group);
        }
    }
    persistContactGroups(targetName);
}

void MainWindow::showManageGroupsMenu() {
    QMenu menu(this);
    preparePopupMenu(&menu);

    auto* createAct = menu.addAction(QStringLiteral("新建分组…"));
    connect(createAct, &QAction::triggered, this, [this]() { createContactGroup({myId_}); });

    if (!myId_.isEmpty()) {
        auto* myMenu = menu.addMenu(QStringLiteral("设置我的分组"));
        preparePopupMenu(myMenu);
        const QString myGroup = contactGroupFor(myId_);
        auto* ungroupedAct = myMenu->addAction(QStringLiteral("未分组（移出分组）"));
        ungroupedAct->setCheckable(true);
        ungroupedAct->setChecked(myGroup.isEmpty());
        connect(ungroupedAct, &QAction::triggered, this, [this]() {
            assignContactToGroup(myId_, QString());
        });
        if (!contactGroups_.isEmpty()) myMenu->addSeparator();
        for (const auto& g : contactGroups_) {
            const QString gid = s(g.group_id);
            auto* act = myMenu->addAction(s(g.name));
            act->setCheckable(true);
            act->setChecked(gid == myGroup);
            connect(act, &QAction::triggered, this, [this, gid]() {
                assignContactToGroup(myId_, gid);
            });
        }
    }

    const QPoint pos = groupBtn_
                           ? groupBtn_->mapToGlobal(QPoint(0, groupBtn_->height() + 4))
                           : QCursor::pos();
    menu.exec(pos);
}

void MainWindow::showContactGroupMenu(const QPoint& globalPos, const QString& contactId) {
    QMenu menu(this);
    preparePopupMenu(&menu);
    const bool isSelf = !myId_.isEmpty() && contactId == myId_;

    if (isSelf) {
        auto* editAct = menu.addAction(QStringLiteral("编辑个人资料 / 头像"));
        connect(editAct, &QAction::triggered, this, [this]() {
            nav_->setPage(3);
            pages_->setCurrentIndex(3);
            refreshProfileCard();
        });
    } else {
        QString displayName = contactId;
        for (const auto& c : contacts_) {
            if (s(c.user_id) == contactId) {
                const QString n = s(c.remark.empty() ? c.nickname : c.remark);
                if (!n.isEmpty()) displayName = n;
                break;
            }
        }

        auto* chatAct = menu.addAction(QStringLiteral("发送消息"));
        connect(chatAct, &QAction::triggered, this,
                [this, contactId, displayName]() { openDirectChat(contactId, displayName); });

        const QString directConvId = QStringLiteral("direct:") + contactId;
        if (convCache_.contains(directConvId)) {
            const Conversation conv = convCache_.value(directConvId);
            auto* pinAct = menu.addAction(conv.pinned ? QStringLiteral("取消置顶")
                                                      : QStringLiteral("置顶会话"));
            auto* muteAct = menu.addAction(conv.muted ? QStringLiteral("开启消息提醒")
                                                      : QStringLiteral("消息免打扰"));
            connect(pinAct, &QAction::triggered, this, [this, directConvId, conv]() {
                AppRequest req;
                req.kind = AppRequest::Kind::SetConversationFlags;
                req.text1 = directConvId.toStdString();
                req.flag1 = !conv.pinned;
                req.flag2 = conv.muted;
                ipc_->request(req, [this](const AppResponse& r) {
                    if (!r.ok) Toast::showMessage(this, s(r.error), 1);
                });
            });
            connect(muteAct, &QAction::triggered, this, [this, directConvId, conv]() {
                AppRequest req;
                req.kind = AppRequest::Kind::SetConversationFlags;
                req.text1 = directConvId.toStdString();
                req.flag1 = conv.pinned;
                req.flag2 = !conv.muted;
                ipc_->request(req, [this](const AppResponse& r) {
                    if (!r.ok) Toast::showMessage(this, s(r.error), 1);
                });
            });
        }
    }
    menu.exec(globalPos);
}

void MainWindow::rebuildFiles() {
    if (!filesView_) return;
    QVector<Attachment> atts;
    atts.reserve(attachmentModel_->rowCount());
    for (int i = 0; i < attachmentModel_->rowCount(); ++i) atts.push_back(attachmentModel_->at(i));
    filesView_->setAttachments(atts);
}

void MainWindow::updateNavBadge() {
    const int total = sessionModel_ ? sessionModel_->totalUnread() : 0;
    if (nav_) nav_->setUnread(total);
    if (total == 0) {
        stopTaskbarFlash();
    } else if (tray_ && !(trayBlinkTimer_ && trayBlinkTimer_->isActive())) {
        tray_->setIcon(unreadTrayIcon());
        tray_->setToolTip(QStringLiteral("邻犀 · %1 条未读消息").arg(total));
    }
}

static void traceBannerPalette(bool danger, QString& bg, QString& border, QString& fg) {
    const bool dark = ThemeManager::instance().theme().dark;
    if (danger) {
        bg = dark ? QStringLiteral("#2A2A2C") : QStringLiteral("#FDECEC");
        border = dark ? QStringLiteral("#3A3A3C") : QStringLiteral("#F0C4C4");
        fg = dark ? QStringLiteral("#FF6961") : QStringLiteral("#D70015");
    } else {
        bg = dark ? QStringLiteral("#252527") : QStringLiteral("#F5F5F7");
        border = dark ? QStringLiteral("#3A3A3C") : QStringLiteral("#E0E0E0");
        fg = dark ? QStringLiteral("#2997FF") : QStringLiteral("#0066CC");
    }
}

void MainWindow::updateConnectionState(const QString& state, const QString& detail) {
    const QString s = state.trimmed().toLower();
    const QString d = detail.trimmed();
    connBannerState_ = state;
    connBannerDetail_ = detail;
    const bool ok = s == QStringLiteral("online") || s == QStringLiteral("connected");
    const bool connecting = s == QStringLiteral("connecting") || s == QStringLiteral("connecting…");
    const bool failed = s == QStringLiteral("error") || s == QStringLiteral("auth_failed");
    if (nav_) nav_->setConnected(ok);
    QString text;
    QString bannerBg;
    QString bannerBorder;
    QString bannerFg;
    if (ok) {
        if (connectionLabel_) connectionLabel_->hide();
        if (connBanner_) connBanner_->hide();
        return;
    } else if (connecting) {
        text = QStringLiteral("● 正在连接中继服务器…");
        if (!d.isEmpty() && !d.contains(QStringLiteral("连接"))) text += QStringLiteral("  ") + d;
        if (connectionLabel_) {
            connectionLabel_->setStyleSheet(QStringLiteral("color:#0066CC; font-size:11px;"));
            connectionLabel_->setText(QStringLiteral("● 正在连接…"));
            connectionLabel_->show();
        }
        traceBannerPalette(false, bannerBg, bannerBorder, bannerFg);
    } else if (failed) {
        text = QStringLiteral("● 连接失败");
        if (!d.isEmpty()) text += QStringLiteral("：") + d;
        if (connectionLabel_) {
            connectionLabel_->setStyleSheet(QStringLiteral("color:#D70015; font-size:11px;"));
            connectionLabel_->setText(QStringLiteral("● 连接失败"));
            connectionLabel_->show();
        }
        traceBannerPalette(true, bannerBg, bannerBorder, bannerFg);
    } else {
        text = QStringLiteral("● 已与中继服务器断开连接，正在自动重连…");
        if (connectionLabel_) {
            connectionLabel_->setStyleSheet(QStringLiteral("color:#D70015; font-size:11px;"));
            connectionLabel_->setText(QStringLiteral("● 已断线，正在重连…"));
            connectionLabel_->show();
        }
        traceBannerPalette(true, bannerBg, bannerBorder, bannerFg);
    }
    if (connBanner_ && connBannerLabel_) {
        connBanner_->setFrameShape(QFrame::NoFrame);
        connBanner_->setStyleSheet(
            QStringLiteral("QFrame#ConnectionBanner { background: %1; border: none; border-bottom: 1px solid %2; }"
                           "QFrame#ConnectionBanner QLabel { color:%3; font-size:12px; font-weight:600; background:transparent; border:none; }")
                .arg(bannerBg, bannerBorder, bannerFg));
        connBannerLabel_->setWordWrap(false);
        connBannerLabel_->setText(text);
        connBanner_->show();
        if (winControls_) winControls_->raise();
    }
}

// ---------------- conversations ----------------

void MainWindow::selectSessionRow(const QModelIndex& index) {
    if (!index.isValid()) return;
    selectConversation(index.data(SessionListModel::ConvIdRole).toString());
}

void MainWindow::selectConversation(const QString& convId, const QString& scrollToUuid) {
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

    if (sessionModel_ && sessionList_) {
        const int sRow = sessionModel_->indexOf(convId);
        if (sRow >= 0) {
            sessionList_->setCurrentIndex(sessionModel_->index(sRow));
        }
    }

    if (!scrollToUuid.isEmpty() && currentConvId_ == convId && chat_->hasMessage(scrollToUuid)) {
        pages_->setCurrentIndex(0);
        nav_->setPage(0);
        pendingScrollUuid_.clear();
        chat_->scrollToMessage(scrollToUuid);
        markConversationRead(convId);
        return;
    }

    currentConvId_ = convId;
    pendingScrollUuid_ = scrollToUuid;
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
        if (currentConvId_ != convId) return;
        if (!r.ok) {
            Toast::showMessage(this, QStringLiteral("加载聊天记录失败：") + s(r.error), 1);
            return;
        }
        const auto* list = std::get_if<ipc::MessageList>(&r.result);
        if (!list) return;
        QVector<Message> msgs;
        for (const auto& m : list->messages) msgs.push_back(m);
        chat_->setMessages(msgs, list->has_more);
        if (!pendingScrollUuid_.isEmpty()) {
            const QString targetUuid = pendingScrollUuid_;
            if (chat_->hasMessage(targetUuid)) {
                pendingScrollUuid_.clear();
                chat_->scrollToMessage(targetUuid);
            } else if (list->has_more && chat_->firstLocalId() > 0) {
                fetchOlderAndLocate(convId, targetUuid, chat_->firstLocalId(), 12);
            } else {
                pendingScrollUuid_.clear();
                Toast::showMessage(this, QStringLiteral("未找到该聊天记录"), 1);
            }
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

void MainWindow::fetchOlderAndLocate(const QString& convId, const QString& msgUuid, qint64 beforeId,
                                     int remainingPages) {
    if (convId.isEmpty() || msgUuid.isEmpty() || currentConvId_ != convId ||
        pendingScrollUuid_ != msgUuid)
        return;
    if (remainingPages <= 0 || beforeId <= 0) {
        pendingScrollUuid_.clear();
        Toast::showMessage(this, QStringLiteral("该消息较早，请向上滚动加载"), 1);
        return;
    }
    AppRequest req;
    req.kind = AppRequest::Kind::ListMessages;
    req.text1 = convId.toStdString();
    req.number1 = static_cast<quint64>(beforeId);
    req.number2 = 50;
    ipc_->request(req, [this, convId, msgUuid, remainingPages](const AppResponse& r) {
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
        chat_->prependMessages(older, list->has_more);
        if (chat_->hasMessage(msgUuid)) {
            pendingScrollUuid_.clear();
            chat_->scrollToMessage(msgUuid);
            return;
        }
        if (list->has_more && !older.isEmpty() && chat_->firstLocalId() > 0) {
            fetchOlderAndLocate(convId, msgUuid, chat_->firstLocalId(), remainingPages - 1);
        } else {
            pendingScrollUuid_.clear();
            Toast::showMessage(this, QStringLiteral("未找到该聊天记录"), 1);
        }
    });
}

void MainWindow::openConversation(const QString& convId, const QString& msgUuid) {
    if (!msgUuid.isEmpty() && currentConvId_ == convId && !chat_->hasMessage(msgUuid)) {
        if (pages_) pages_->setCurrentIndex(0);
        if (nav_) nav_->setPage(0);
        pendingScrollUuid_ = msgUuid;
        if (chat_->firstLocalId() > 0) {
            fetchOlderAndLocate(convId, msgUuid, chat_->firstLocalId(), 12);
            return;
        }
    }
    selectConversation(convId, msgUuid);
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
        refreshProfileGroupOptions();
    } else if (const auto* e = std::get_if<ipc::TransferProgressEvent>(&event.kind)) {
        handleTransfer(*e);
    } else if (std::holds_alternative<ipc::IdentityKeyChangedEvent>(event.kind)) {
        // Key updates remain transparent to the user.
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
    const bool viewingConv = pages_ && pages_->currentIndex() == 0 && convId == currentConvId_ &&
                             isVisible() && !isMinimized() && isActiveWindow();
    if (convId == currentConvId_) {
        chat_->appendMessage(msg);
        if (viewingConv) markConversationRead(convId);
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
    if (!msg.is_mine && !viewingConv) {
        bool muted = it != convCache_.end() && it->muted;
        if (!muted) {
            lastNotifyConvId_ = convId;
            startTaskbarFlash();
            if (notifications_) {
                QString title;
                QString body = preview.left(80);
                if (it != convCache_.end() && it->conv_type == "group") {
                    title = conversationTitle(*it);
                    const QString sender = s(msg.sender_name);
                    if (!sender.isEmpty()) body = sender + QStringLiteral(": ") + body;
                } else {
                    title = s(msg.sender_name);
                    if (title.isEmpty() && it != convCache_.end()) title = conversationTitle(*it);
                    if (title.isEmpty()) title = convId;
                }
                notify(title, body);
            }
        }
    }
}

void MainWindow::handleMessageUpdated(const Message& msg) {
    const QString convId = s(msg.conv_id);
    if (convId == currentConvId_) chat_->updateMessage(msg);
    if (msg.send_status == "Failed") Toast::showMessage(this, QStringLiteral("消息发送失败"), 1);
    if (msg.has_attachment) {
        attachmentModel_->upsert(msg.attachment);
        if (pages_->currentIndex() == 2) rebuildFiles();
    }
}

void MainWindow::handleTransfer(const ipc::TransferProgressEvent& e) {
    const QString aid = s(e.attachment_id);
    const QString state = s(e.state);
    chat_->updateTransfer(aid, s(e.msg_uuid), e.transferred, e.total, state, s(e.error));

    if (state == QStringLiteral("Completed") || state == QStringLiteral("Failed")) {
        loadFiles();
        if (state == QStringLiteral("Completed"))
            Toast::showMessage(this, QStringLiteral("文件传输完成"));
        else
            Toast::showMessage(this, QStringLiteral("文件传输失败：") + s(e.error), 1);
    }
}

void MainWindow::handleContactChanged(const Contact& contact) {
    setAvatarForId(s(contact.user_id), s(contact.avatar));
    setUserOnlineStatus(s(contact.user_id), contact.online);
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
    refreshProfileGroupOptions();
    if (sessionList_) sessionList_->viewport()->update();
    if (chat_) {
        for (auto* lv : chat_->findChildren<QListView*>()) lv->viewport()->update();
    }
    if (s(contact.user_id) == selectedContact_) {
        QString name = s(contact.remark.empty() ? contact.nickname : contact.remark);
        if (name.isEmpty()) name = s(contact.user_id);
        contactAvatar_->setIdentity(s(contact.user_id), name);
        contactName_->setText(name);
        contactStatus_->setText(
            contact.online ? QStringLiteral("<span style='color:#0066CC'>●</span> 在线")
                           : QStringLiteral("<span style='color:#7A7A7A'>○</span> 离线"));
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
    if (!notifications_) return;
    if (!tray_) return;
    tray_->showMessage(title, body, unreadTrayIcon(), 5000);
}

void MainWindow::startTaskbarFlash() {
    const bool foreground = isVisible() && !isMinimized() && isActiveWindow();
    if (!foreground) {
        taskbarFlashing_ = true;
#ifdef Q_OS_WIN
        FLASHWINFO fi{};
        fi.cbSize = sizeof(fi);
        fi.hwnd = reinterpret_cast<HWND>(winId());
        fi.dwFlags = FLASHW_ALL | FLASHW_TIMERNOFG;
        fi.uCount = 0;
        fi.dwTimeout = 0;
        ::FlashWindowEx(&fi);
#else
        QApplication::alert(this, 0);
#endif
    }
    if (tray_ && trayBlinkTimer_ && !trayBlinkTimer_->isActive()) {
        trayBlinkOn_ = true;
        tray_->setIcon(unreadTrayIcon());
        tray_->setToolTip(QStringLiteral("邻犀 · 有新消息"));
        trayBlinkTimer_->start();
    }
}

void MainWindow::stopTaskbarFlash() {
    if (taskbarFlashing_) {
#ifdef Q_OS_WIN
        FLASHWINFO fi{};
        fi.cbSize = sizeof(fi);
        fi.hwnd = reinterpret_cast<HWND>(winId());
        fi.dwFlags = FLASHW_STOP;
        ::FlashWindowEx(&fi);
#endif
        taskbarFlashing_ = false;
    }
    if (trayBlinkTimer_ && trayBlinkTimer_->isActive()) {
        trayBlinkTimer_->stop();
    }
    if (tray_) {
        const int total = sessionModel_ ? sessionModel_->totalUnread() : 0;
        tray_->setIcon(total > 0 ? unreadTrayIcon() : appLogoIcon());
        tray_->setToolTip(total > 0 ? QStringLiteral("邻犀 · %1 条未读消息").arg(total)
                                    : QStringLiteral("邻犀"));
    }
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
    if (convId.isEmpty() || paths.isEmpty()) return;
    for (const auto& p : paths) sendAttachment(convId, p);
}

void MainWindow::pickFiles(const QString& convId) {
    if (convId.isEmpty()) return;
    const QStringList files = QFileDialog::getOpenFileNames(
        this, QStringLiteral("选择文件"), QString(), QStringLiteral("所有文件 (*)"));
    if (files.isEmpty()) return;
    if (currentConvId_ != convId) openConversation(convId);
    chat_->stageFiles(files);
}

void MainWindow::pickImage(const QString& convId) {
    if (convId.isEmpty()) return;
    const QStringList files = QFileDialog::getOpenFileNames(
        this, QStringLiteral("选择图片"), QString(),
        QStringLiteral("图片 (*.png *.jpg *.jpeg *.gif *.webp *.bmp)"));
    QStringList validImages;
    for (const auto& p : files) {
        if (isImageFilePath(p)) validImages << p;
    }
    if (validImages.isEmpty()) return;
    if (currentConvId_ != convId) openConversation(convId);
    chat_->stageFiles(validImages);
}

void MainWindow::sendImage(const QString& convId, const QImage& image) {
    if (convId.isEmpty() || image.isNull()) return;
    const QString dir = QDir::tempPath() + QStringLiteral("/lanchat-stage");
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
            if (msg.has_attachment) {
                const QString cid = s(msg.conv_id).isEmpty() ? currentConvId_ : s(msg.conv_id);
                openAttachment(msg.attachment, false, cid);
            }
            break;
        case MsgAction::File:
            if (msg.has_attachment) {
                const QString cid = s(msg.conv_id).isEmpty() ? currentConvId_ : s(msg.conv_id);
                openAttachment(msg.attachment, false, cid);
            }
            break;
        case MsgAction::Pause:
            if (msg.has_attachment) {
                AppRequest req;
                req.kind = AppRequest::Kind::AttachmentAction;
                req.text1 = msg.attachment.attachment_id;
                req.text2 = "pause";
                ipc_->request(req, [this](const AppResponse& r) {
                    if (!r.ok) Toast::showMessage(this, s(r.error), 1);
                });
            }
            break;
        case MsgAction::Resume:
            if (msg.has_attachment) {
                AppRequest req;
                req.kind = AppRequest::Kind::AttachmentAction;
                req.text1 = msg.attachment.attachment_id;
                req.text2 = "resume";
                ipc_->request(req, [this](const AppResponse& r) {
                    if (!r.ok) Toast::showMessage(this, s(r.error), 1);
                });
            }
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
                chat_->restoreText(s(msg.text));
            }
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
    preparePopupMenu(&menu);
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
        if (st == QStringLiteral("preparing") || st == QStringLiteral("active") || st == QStringLiteral("pending")) {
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
    auto* del = addDangerMenuAction(&menu, QStringLiteral("删除"));
    QAction* chosen = menu.exec(globalPos);
    if (!chosen) return;
    if (chosen == copy) {
        QApplication::clipboard()->setText(s(msg.text));
    } else if (chosen == reply) {
        chat_->setReplyTarget(msg);
    } else if (open && chosen == open) {
        const QString cid = s(msg.conv_id).isEmpty() ? currentConvId_ : s(msg.conv_id);
        openAttachment(msg.attachment, false, cid);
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

void MainWindow::openAttachment(const Attachment& att, bool saveAs, const QString& knownConvId) {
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
    const QString st = s(att.transfer_state).toLower();
    if (!thumbOnly) {
        if (st == QStringLiteral("preparing") || st == QStringLiteral("active") || st == QStringLiteral("pending")) {
            AppRequest req;
            req.kind = AppRequest::Kind::AttachmentAction;
            req.text1 = att.attachment_id;
            req.text2 = "pause";
            ipc_->request(req, [this](const AppResponse& r) {
                if (!r.ok) Toast::showMessage(this, s(r.error), 1);
            });
            return;
        }
        if (st == QStringLiteral("paused") || st == QStringLiteral("failed")) {
            AppRequest req;
            req.kind = AppRequest::Kind::AttachmentAction;
            req.text1 = att.attachment_id;
            req.text2 = st == QStringLiteral("failed") ? "retry" : "resume";
            ipc_->request(req, [this](const AppResponse& r) {
                Toast::showMessage(this, r.ok ? QStringLiteral("正在继续传输…")
                                              : QStringLiteral("操作失败：") + s(r.error),
                                   r.ok ? 0 : 1);
            });
            return;
        }
    }
    if (thumbOnly) {
        // Show the thumbnail immediately and fetch the full image in the background.
        AppRequest req;
        req.kind = AppRequest::Kind::AttachmentAction;
        req.text1 = att.attachment_id;
        req.text2 = "resume";
        ipc_->request(req, [](const AppResponse&) {});
    }
    if (!path.isEmpty() && QFileInfo::exists(path)) {
        if (att.is_image) {
            QVector<ImageViewerItem> viewers;
            int current = -1;
            const QString targetAid = s(att.attachment_id);
            const QString targetMsgUuid = s(att.msg_uuid);
            QString resolvedConvId = knownConvId;

            const auto msgs = chat_->allMessages();
            for (const auto& m : msgs) {
                if (!m.has_attachment || !m.attachment.is_image) continue;
                QString p = s(m.attachment.local_path);
                if (p.isEmpty() || !QFileInfo::exists(p)) p = s(m.attachment.thumb_path);
                if (p.isEmpty() || !QFileInfo::exists(p)) continue;
                ImageViewerItem item;
                item.path = p;
                item.title = s(m.attachment.file_name);
                item.convId = !s(m.conv_id).isEmpty()
                                  ? s(m.conv_id)
                                  : (!knownConvId.isEmpty() ? knownConvId : currentConvId_);
                item.msgUuid = s(m.msg_uuid);
                item.attachmentId = s(m.attachment.attachment_id);
                if (item.attachmentId == targetAid ||
                    (!targetMsgUuid.isEmpty() && item.msgUuid == targetMsgUuid)) {
                    current = viewers.size();
                    if (resolvedConvId.isEmpty()) resolvedConvId = item.convId;
                }
                viewers.append(item);
            }
            if (current < 0) {
                viewers.clear();
                ImageViewerItem item;
                item.path = path;
                item.title = s(att.file_name);
                item.convId = resolvedConvId;
                item.msgUuid = targetMsgUuid;
                item.attachmentId = targetAid;
                viewers.append(item);
                current = 0;
            }
            auto onForward = [this](const ImageViewerItem& item, const QImage& editedImage) {
                forwardImageToTarget(item, editedImage);
            };
            auto onLocate = [this](const ImageViewerItem& item) {
                if (item.convId.isEmpty() || item.msgUuid.isEmpty()) return;
                if (pages_) pages_->setCurrentIndex(0);
                if (nav_) nav_->setPage(0);
                openConversation(item.convId, item.msgUuid);
                showNormal();
                raise();
                activateWindow();
            };
            ImageViewer::openItems(viewers, current, s(att.file_name), this, onForward, onLocate);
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

void MainWindow::forwardImageToTarget(const ImageViewerItem& item, const QImage& editedImage) {
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("转发图片"));
    dlg.resize(360, 440);
    auto* v = new QVBoxLayout(&dlg);
    v->setContentsMargins(16, 16, 16, 16);
    v->setSpacing(10);

    auto* titleLbl = new QLabel(QStringLiteral("选择转发对象"), &dlg);
    titleLbl->setStyleSheet(QStringLiteral("font-size:14px; font-weight:600;"));
    v->addWidget(titleLbl);

    auto* filter = new QLineEdit(&dlg);
    filter->setObjectName(QStringLiteral("FormInput"));
    filter->setPlaceholderText(QStringLiteral("搜索会话或联系人"));
    v->addWidget(filter);

    auto* list = new QListWidget(&dlg);
    list->setStyleSheet(QStringLiteral("QListWidget::item { padding: 8px 10px; border-radius: 6px; }"));
    v->addWidget(list, 1);

    struct TargetEntry {
        QString convId;
        QString label;
    };
    QVector<TargetEntry> targets;
    QSet<QString> seen;
    for (const auto& c : allConversations_) {
        const QString cid = s(c.conv_id);
        if (cid.isEmpty() || seen.contains(cid)) continue;
        seen.insert(cid);
        const QString label =
            (c.conv_type == "group" ? QStringLiteral("[群聊] ") : QString()) + s(c.title);
        targets.append({cid, label});
    }
    for (const auto& c : contacts_) {
        const QString uid = s(c.user_id);
        const QString cid = QStringLiteral("direct:") + uid;
        if (uid.isEmpty() || seen.contains(cid)) continue;
        seen.insert(cid);
        const QString name = s(c.remark.empty() ? c.nickname : c.remark);
        targets.append({cid, name.isEmpty() ? uid : name});
    }

    auto populate = [list, &targets](const QString& q) {
        list->clear();
        const QString needle = q.trimmed().toLower();
        for (const auto& t : targets) {
            if (!needle.isEmpty() && !t.label.toLower().contains(needle) &&
                !t.convId.toLower().contains(needle)) {
                continue;
            }
            auto* row = new QListWidgetItem(t.label, list);
            row->setData(Qt::UserRole, t.convId);
        }
        if (list->count() > 0) list->setCurrentRow(0);
    };
    populate(QString());
    connect(filter, &QLineEdit::textChanged, &dlg, populate);
    connect(list, &QListWidget::itemDoubleClicked, &dlg, [&dlg](QListWidgetItem*) { dlg.accept(); });

    auto* btns = new QHBoxLayout();
    btns->addStretch(1);
    auto* cancelBtn = new QPushButton(QStringLiteral("取消"), &dlg);
    cancelBtn->setObjectName(QStringLiteral("Ghost"));
    auto* sendBtn = new QPushButton(QStringLiteral("发送"), &dlg);
    sendBtn->setObjectName(QStringLiteral("Primary"));
    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    connect(sendBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    btns->addWidget(cancelBtn);
    btns->addWidget(sendBtn);
    v->addLayout(btns);

    if (dlg.exec() != QDialog::Accepted) return;
    auto* chosen = list->currentItem();
    if (!chosen) return;
    const QString targetConvId = chosen->data(Qt::UserRole).toString();
    if (targetConvId.isEmpty()) return;

    QString sendPath;
    if (!editedImage.isNull()) {
        const QString dir = QDir::tempPath() + QStringLiteral("/lanchat-stage");
        QDir().mkpath(dir);
        sendPath = dir + QStringLiteral("/forward-%1.png").arg(QDateTime::currentMSecsSinceEpoch());
        if (!editedImage.save(sendPath, "PNG")) {
            Toast::showMessage(this, QStringLiteral("生成转发图片失败"), 1);
            return;
        }
    } else if (!item.path.isEmpty() && QFileInfo::exists(item.path)) {
        sendPath = item.path;
    } else {
        Toast::showMessage(this, QStringLiteral("找不到可转发的图片"), 1);
        return;
    }

    sendAttachment(targetConvId, sendPath);
    Toast::showMessage(this, QStringLiteral("已转发到 ") + chosen->text());
}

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
        search_->onOpenFile = [this](const Attachment& att) { openAttachment(att, false); };
    }
    search_->open();
}

void MainWindow::showChatFiles(const QString& convId) {
    QString title = QStringLiteral("聊天文件");
    if (!convId.isEmpty() && convCache_.contains(convId)) {
        title = QStringLiteral("聊天文件 · %1").arg(conversationTitle(convCache_[convId]));
    }
    auto* dlg = new ChatFilesDialog(title, this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);

    auto fetch = [this, dlg, convId](bool currentOnly) {
        dlg->filesWidget()->setLocateVisible(currentOnly && !convId.isEmpty());
        AppRequest req;
        req.kind = AppRequest::Kind::ListAttachments;
        req.text1 = (currentOnly && !convId.isEmpty()) ? convId.toStdString() : "";
        QPointer<ChatFilesDialog> guard(dlg);
        ipc_->request(req, [guard](const AppResponse& r) {
            if (!guard || !r.ok) return;
            const auto* list = std::get_if<ipc::AttachmentList>(&r.result);
            if (!list) return;
            QVector<Attachment> atts;
            for (const auto& a : list->attachments) atts.push_back(a);
            guard->filesWidget()->setAttachments(atts);
        });
    };

    dlg->filesWidget()->setScopeToggleVisible(!convId.isEmpty());
    dlg->filesWidget()->setCurrentScope(!convId.isEmpty());
    connect(dlg->filesWidget(), &ChatFilesWidget::scopeChanged, dlg,
            [fetch](bool currentOnly) { fetch(currentOnly); });
    connect(dlg->filesWidget(), &ChatFilesWidget::refreshRequested, dlg, [dlg, fetch]() {
        fetch(dlg->filesWidget()->isCurrentScope());
    });
    connect(dlg->filesWidget(), &ChatFilesWidget::openRequested, this,
            [this, dlg, convId](const Attachment& att) {
                const QString scopedConv = dlg->filesWidget()->isCurrentScope() ? convId : QString();
                openAttachment(att, false, scopedConv);
            });
    connect(dlg->filesWidget(), &ChatFilesWidget::saveRequested, this,
            [this](const Attachment& att) { openAttachment(att, true); });
    connect(dlg->filesWidget(), &ChatFilesWidget::locateRequested, this,
            [this, dlg, convId](const Attachment& att) {
                if (convId.isEmpty() || att.msg_uuid.empty()) return;
                dlg->accept();
                openConversation(convId, QString::fromStdString(att.msg_uuid));
                showNormal();
                raise();
                activateWindow();
            });

    fetch(!convId.isEmpty());
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

void MainWindow::startScreenshot() {
    if (currentConvId_.isEmpty()) {
        Toast::showMessage(this, QStringLiteral("请先选择一个会话"), 1);
        return;
    }
    const QString convId = currentConvId_;
    ScreenCapture::begin([this, convId](const QPixmap& pm) {
        if (pm.isNull()) return;
        if (currentConvId_ != convId) openConversation(convId);
        chat_->stageImage(
            pm.toImage(),
            QStringLiteral("截图_%1.png").arg(QDateTime::currentDateTime().toString("HHmmss")));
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
        const QString text = promptMultiLineText(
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
        const QString text = promptText(&d, QStringLiteral("我的群昵称"),
                                        QStringLiteral("昵称"), s(g.my_alias), &ok);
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
        if (!confirmDialog(&d, QStringLiteral("退出群聊"),
                           QStringLiteral("确定退出该群聊？"), QStringLiteral("退出")))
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
        if (!confirmDialog(&d, QStringLiteral("解散群聊"),
                           QStringLiteral("解散后所有成员将被移出，且无法恢复。确定解散？"),
                           QStringLiteral("解散")))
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

void MainWindow::showChatInfo(const QString& convId) {
    if (convId.isEmpty() || !convCache_.contains(convId)) return;
    const Conversation conv = convCache_[convId];
    const QString title = conversationTitle(conv);

    QDialog d(this);
    d.setWindowTitle(QStringLiteral("聊天信息"));
    d.resize(360, 320);
    auto* v = new QVBoxLayout(&d);
    v->setContentsMargins(22, 20, 22, 18);
    v->setSpacing(14);

    auto* top = new QHBoxLayout();
    top->setSpacing(12);
    auto* av = new AvatarWidget(&d);
    av->setSize(48);
    av->setIdentity(s(conv.peer_id), title);
    top->addWidget(av);
    auto* infoCol = new QVBoxLayout();
    infoCol->setSpacing(2);
    auto* nameLbl = new QLabel(title, &d);
    nameLbl->setStyleSheet(QStringLiteral("font-size:16px; font-weight:600;"));
    infoCol->addWidget(nameLbl);
    if (!conv.peer_id.empty()) {
        auto* idLbl = new QLabel(QStringLiteral("账号：") + s(conv.peer_id), &d);
        idLbl->setObjectName(QStringLiteral("Sub"));
        infoCol->addWidget(idLbl);
    }
    top->addLayout(infoCol, 1);
    v->addLayout(top);

    auto* quickRow = new QHBoxLayout();
    quickRow->setSpacing(8);
    auto* searchBtn = new QPushButton(QStringLiteral("查找聊天内容"), &d);
    searchBtn->setObjectName(QStringLiteral("Ghost"));
    auto* filesBtn = new QPushButton(QStringLiteral("聊天文件"), &d);
    filesBtn->setObjectName(QStringLiteral("Ghost"));
    quickRow->addWidget(searchBtn);
    quickRow->addWidget(filesBtn);
    v->addLayout(quickRow);

    auto* pinBox = new QCheckBox(QStringLiteral("置顶聊天"), &d);
    pinBox->setChecked(conv.pinned);
    auto* muteBox = new QCheckBox(QStringLiteral("消息免打扰"), &d);
    muteBox->setChecked(conv.muted);
    v->addWidget(pinBox);
    v->addWidget(muteBox);
    v->addStretch(1);

    auto* bottomRow = new QHBoxLayout();
    auto* delBtn = new QPushButton(QStringLiteral("删除会话"), &d);
    delBtn->setObjectName(QStringLiteral("Danger"));
    auto* closeBtn = new QPushButton(QStringLiteral("关闭"), &d);
    closeBtn->setObjectName(QStringLiteral("Ghost"));
    bottomRow->addWidget(delBtn);
    bottomRow->addStretch(1);
    bottomRow->addWidget(closeBtn);
    v->addLayout(bottomRow);

    connect(searchBtn, &QPushButton::clicked, &d, [this, &d]() {
        d.accept();
        showSearch();
    });
    connect(filesBtn, &QPushButton::clicked, &d, [this, &d, convId]() {
        d.accept();
        showChatFiles(convId);
    });
    auto updateFlags = [this, convId, pinBox, muteBox]() {
        AppRequest req;
        req.kind = AppRequest::Kind::SetConversationFlags;
        req.text1 = convId.toStdString();
        req.flag1 = pinBox->isChecked();
        req.flag2 = muteBox->isChecked();
        ipc_->request(req, [this](const AppResponse& r) {
            if (!r.ok) Toast::showMessage(this, s(r.error), 1);
        });
    };
    connect(pinBox, &QCheckBox::toggled, &d, [updateFlags](bool) { updateFlags(); });
    connect(muteBox, &QCheckBox::toggled, &d, [updateFlags](bool) { updateFlags(); });
    connect(delBtn, &QPushButton::clicked, &d, [this, &d, convId]() {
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
        d.accept();
    });
    connect(closeBtn, &QPushButton::clicked, &d, &QDialog::accept);
    d.exec();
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
    preparePopupMenu(&menu);
    auto* who = menu.addAction(QStringLiteral("%1  (%2)").arg(myNick_, myId_));
    who->setEnabled(false);
    menu.addSeparator();
    auto* editProfile = menu.addAction(QStringLiteral("编辑个人资料 / 分组"));
    auto* theme = menu.addAction(QStringLiteral("切换浅色/深色主题"));
    menu.addSeparator();
    auto* logout = menu.addAction(QStringLiteral("退出登录"));
    auto* quit = menu.addAction(QStringLiteral("退出程序"));
    QAction* chosen = menu.exec(QCursor::pos());
    if (!chosen) return;
    if (chosen == editProfile) {
        if (nav_) nav_->setPage(3);
    } else if (chosen == theme) {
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
    applyAppPalette(ThemeManager::instance().theme());
    qApp->setStyleSheet(appStyleSheet(ThemeManager::instance().theme()));
    if (connBanner_ && connBanner_->isVisible()) {
        updateConnectionState(connBannerState_, connBannerDetail_);
    }
    const auto& t = ThemeManager::instance().theme();
    if (winControls_) {
        for (auto* b : winControls_->findChildren<QToolButton*>()) {
            const int iconId = b->property("ctrlIcon").toInt();
            Icon ic = static_cast<Icon>(iconId);
            // Top bar is always pure black: controls use light on-dark ink.
            QColor col("#CCCCCC");
            if (b == maxBtn_ && isMaximized()) ic = Icon::Restore;
            if (b == pinBtn_ && alwaysOnTop_) {
                ic = Icon::PinFilled;
                col = QColor("#2997FF");
            }
            b->setIcon(makeIcon(ic, col, 14));
        }
    }
    auto applySearchPalette = [&t](QLineEdit* ed) {
        if (!ed) return;
        QPalette ep = ed->palette();
        ep.setColor(QPalette::PlaceholderText, t.muted);
        ep.setColor(QPalette::Text, t.text);
        ed->setPalette(ep);
        for (auto* act : ed->actions()) {
            act->setIcon(makeIcon(Icon::Search, t.muted, 14));
        }
    };
    applySearchPalette(sessionSearch_);
    applySearchPalette(contactSearch_);
    if (pages_) {
        for (auto* b : pages_->findChildren<QToolButton*>(QStringLiteral("SessionPlus"))) {
            const QVariant v = b->property("plusIcon");
            if (v.isValid()) {
                b->setIcon(makeIcon(static_cast<Icon>(v.toInt()), t.text, 15));
            }
        }
    }
    if (nav_) nav_->refreshIcons();
    if (themeLightBtn_ && themeDarkBtn_) {
        QSignalBlocker b1(themeLightBtn_);
        QSignalBlocker b2(themeDarkBtn_);
        const bool isDark = name == QStringLiteral("dark");
        themeLightBtn_->setChecked(!isDark);
        themeDarkBtn_->setChecked(isDark);
    }
    if (filesView_) filesView_->refreshTheme();
    if (profileGroupCombo_) profileGroupCombo_->refreshTheme();
    if (contactList_)
        rebuildContacts();
    if (loggedIn_ && filesView_) rebuildFiles();
}

void MainWindow::refreshProfileGroupOptions(const QString& preferredGroup) {
    if (!profileGroupCombo_) return;
    const QString keep = !preferredGroup.isNull()
                             ? preferredGroup
                             : (profileGroupCombo_->count() > 0
                                    ? profileGroupCombo_->currentData().toString()
                                    : contactGroupFor(myId_));
    QSignalBlocker bg(profileGroupCombo_);
    profileGroupCombo_->clear();
    profileGroupCombo_->addItem(QStringLiteral("未分组"), QString());
    QStringList seen;
    int targetIdx = 0;
    for (const auto& g : contactGroups_) {
        const QString gid = s(g.group_id);
        const QString gname = s(g.name);
        if (gid.isEmpty() || seen.contains(gid)) continue;
        seen.push_back(gid);
        profileGroupCombo_->addItem(gname, gid);
        if (gid == keep || gname == keep) targetIdx = profileGroupCombo_->count() - 1;
    }
    if (!keep.isEmpty() && targetIdx == 0) {
        profileGroupCombo_->addItem(keep, keep);
        targetIdx = profileGroupCombo_->count() - 1;
    }
    profileGroupCombo_->setCurrentIndex(targetIdx);
}

void MainWindow::refreshProfileCard() {
    if (!profileNickEdit_ || !profileGroupCombo_ || !profileAvatarPreview_) return;
    if (profileIdLabel_) {
        profileIdLabel_->setText(myId_.isEmpty() ? QStringLiteral("账号：未登录")
                                                 : QStringLiteral("账号：") + myId_);
    }
    {
        QSignalBlocker bn(profileNickEdit_);
        profileNickEdit_->setText(myNick_);
    }
    draftAvatarSpec_ = myAvatar_;
    const QString display = myNick_.isEmpty() ? myId_ : myNick_;
    profileAvatarPreview_->setIdentity(myId_.isEmpty() ? QStringLiteral("me") : myId_, display);
    profileAvatarPreview_->setAvatarSpec(draftAvatarSpec_);

    if (profileAvatarGroup_) {
        const bool prevExcl = profileAvatarGroup_->exclusive();
        profileAvatarGroup_->setExclusive(false);
        for (auto* btn : profilePresetBtns_) {
            btn->setChecked(btn->property("avatarId").toString() == draftAvatarSpec_);
        }
        profileAvatarGroup_->setExclusive(prevExcl);
    }

    refreshProfileGroupOptions(contactGroupFor(myId_));
}

void MainWindow::pickProfileAvatar() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择头像图片"), QDir::homePath(),
        QStringLiteral("图片文件 (*.png *.jpg *.jpeg *.webp *.bmp)"));
    if (path.isEmpty()) return;
    QImage img(path);
    if (img.isNull()) {
        Toast::showMessage(this, QStringLiteral("无法读取所选图片"), 1);
        return;
    }
    const QString encoded = encodeAvatarImage(img);
    if (encoded.isEmpty()) {
        Toast::showMessage(this, QStringLiteral("图片处理后仍过大，请换一张图片"), 1);
        return;
    }
    draftAvatarSpec_ = encoded;
    if (profileAvatarGroup_) {
        const bool prevExcl = profileAvatarGroup_->exclusive();
        profileAvatarGroup_->setExclusive(false);
        for (auto* btn : profilePresetBtns_) btn->setChecked(false);
        profileAvatarGroup_->setExclusive(prevExcl);
    }
    if (profileAvatarPreview_) {
        profileAvatarPreview_->setAvatarSpec(draftAvatarSpec_);
    }
}

void MainWindow::saveProfile() {
    if (!loggedIn_ || !profileNickEdit_) return;
    const QString nextNick = profileNickEdit_->text().trimmed();
    if (nextNick.isEmpty()) {
        Toast::showMessage(this, QStringLiteral("昵称不能为空"), 1);
        profileNickEdit_->setFocus();
        return;
    }
    const QString nextAvatar = draftAvatarSpec_;
    const QString targetGroup =
        profileGroupCombo_ ? profileGroupCombo_->currentData().toString().trimmed() : QString();
    const QString prevGroup = contactGroupFor(myId_);

    if (profileSaveBtn_) {
        profileSaveBtn_->setEnabled(false);
        profileSaveBtn_->setText(QStringLiteral("保存中…"));
    }

    auto commitProfile = [this, nextNick, nextAvatar, targetGroup]() {
        AppRequest req;
        req.kind = AppRequest::Kind::UpdateProfile;
        req.text1 = nextNick.toStdString();
        req.text2 = nextAvatar.toStdString();
        ipc_->request(req, [this, nextNick, nextAvatar, targetGroup](const AppResponse& r) {
            if (profileSaveBtn_) {
                profileSaveBtn_->setEnabled(true);
                profileSaveBtn_->setText(QStringLiteral("保存个人资料"));
            }
            if (!r.ok) {
                Toast::showMessage(this, QStringLiteral("保存个人资料失败：") + s(r.error), 1);
                return;
            }
            if (const auto* acc = std::get_if<ipc::Account>(&r.result)) {
                myNick_ = s(acc->nickname);
                myAvatar_ = s(acc->avatar);
            } else {
                myNick_ = nextNick;
                myAvatar_ = nextAvatar;
            }
            setAvatarForId(myId_, myAvatar_);
            if (nav_) nav_->setIdentity(myId_, myNick_);
            if (sessionList_) sessionList_->viewport()->update();
            if (chat_) {
                for (auto* lv : chat_->findChildren<QListView*>()) lv->viewport()->update();
            }
            rebuildContacts();
            refreshProfileCard();
            refreshProfileGroupOptions(targetGroup);
            Toast::showMessage(this, QStringLiteral("个人资料已更新"));
        });
    };

    if (targetGroup != prevGroup) {
        const std::string myStdId = myId_.toStdString();
        for (auto& g : contactGroups_) {
            auto& ids = g.member_ids;
            ids.erase(std::remove(ids.begin(), ids.end(), myStdId), ids.end());
        }
        if (!targetGroup.isEmpty()) {
            bool placed = false;
            for (auto& g : contactGroups_) {
                if (s(g.group_id) == targetGroup || s(g.name) == targetGroup) {
                    g.member_ids.push_back(myStdId);
                    placed = true;
                    break;
                }
            }
            if (!placed) {
                ipc::ContactGroup g;
                g.group_id = targetGroup.toStdString();
                g.name = targetGroup.toStdString();
                g.member_ids.push_back(myStdId);
                contactGroups_.push_back(g);
            }
        }
        persistContactGroups(targetGroup, [this, commitProfile](bool ok) {
            if (!ok) {
                if (profileSaveBtn_) {
                    profileSaveBtn_->setEnabled(true);
                    profileSaveBtn_->setText(QStringLiteral("保存个人资料"));
                }
                return;
            }
            commitProfile();
        });
    } else {
        commitProfile();
    }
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
    stopTaskbarFlash();
    lastNotifyConvId_.clear();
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
    st.avatar = myAvatar_.toStdString();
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
                    myAvatar_ = s(st->avatar);
                    setAvatarForId(myId_, myAvatar_);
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
            if (login_) {
                login_->close();
                login_ = nullptr;
            }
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
    if (watched && watched->property("dragWindow").toBool()) {
        auto* w = qobject_cast<QWidget*>(watched);
        auto isInteractiveWidget = [w](QWidget* cur) {
            while (cur && cur != w) {
                if (qobject_cast<QAbstractButton*>(cur) || qobject_cast<QLineEdit*>(cur) ||
                    qobject_cast<QComboBox*>(cur) || qobject_cast<QAbstractSpinBox*>(cur) ||
                    qobject_cast<QAbstractSlider*>(cur) || qobject_cast<QScrollBar*>(cur) ||
                    qobject_cast<QTextEdit*>(cur) || qobject_cast<QPlainTextEdit*>(cur) ||
                    qobject_cast<AvatarWidget*>(cur)) {
                    return true;
                }
                cur = cur->parentWidget();
            }
            return false;
        };
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton && windowHandle() && w) {
                QWidget* child = w->childAt(me->pos());
                if (!isInteractiveWidget(child)) {
                    windowHandle()->startSystemMove();
                    return true;
                }
            }
        } else if (event->type() == QEvent::MouseButtonDblClick) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton && w) {
                QWidget* child = w->childAt(me->pos());
                if (!isInteractiveWidget(child)) {
                    isMaximized() ? showNormal() : showMaximized();
                    return true;
                }
            }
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
        rounded.addRoundedRect(QRectF(rect()), 10, 10);
        setMask(QRegion(rounded.toFillPolygon().toPolygon()));
    }
}

void MainWindow::changeEvent(QEvent* e) {
    QMainWindow::changeEvent(e);
    if ((e->type() == QEvent::ActivationChange || e->type() == QEvent::WindowStateChange) &&
        isVisible() && !isMinimized() && isActiveWindow()) {
        stopTaskbarFlash();
        if (pages_ && pages_->currentIndex() == 0 && !currentConvId_.isEmpty()) {
            auto it = convCache_.find(currentConvId_);
            if (it != convCache_.end() && it->unread_count > 0) {
                markConversationRead(currentConvId_);
            }
        }
    }
    if (e->type() == QEvent::WindowStateChange && maxBtn_) {
        maxBtn_->setIcon(makeIcon(isMaximized() ? Icon::Restore : Icon::Maximize,
                                  QColor("#CCCCCC"), 14));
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
