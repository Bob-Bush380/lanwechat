#include "chat_widgets.hpp"
#include "ui_common.hpp"

#include <QApplication>
#include <QClipboard>
#include <functional>
#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QDateTime>
#include <QDialog>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollBar>
#include <QScreen>
#include <QStackedWidget>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace lanwechat::ui {

// ---------- ChatTitleBar ----------

ChatTitleBar::ChatTitleBar(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("ChatTitleBar"));
    setFixedHeight(60);
    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(12, 0, 12, 0);
    lay->setSpacing(8);

    back_ = new QToolButton(this);
    back_->setIcon(makeIcon(Icon::Back, ThemeManager::instance().theme().text, 20));
    back_->setFixedSize(30, 30);
    back_->hide();
    connect(back_, &QToolButton::clicked, this, &ChatTitleBar::backClicked);
    lay->addWidget(back_);

    auto* textCol = new QVBoxLayout();
    textCol->setSpacing(1);
    textCol->setContentsMargins(0, 0, 0, 0);
    title_ = new QLabel(this);
    title_->setStyleSheet(QStringLiteral("font-size:16px; font-weight:600;"));
    subtitle_ = new QLabel(this);
    subtitle_->setObjectName(QStringLiteral("Sub"));
    textCol->addWidget(title_);
    textCol->addWidget(subtitle_);
    auto* textWrap = new QWidget(this);
    textWrap->setLayout(textCol);
    textWrap->setCursor(Qt::PointingHandCursor);
    lay->addWidget(textWrap, 1);

    search_ = new QToolButton(this);
    search_->setFixedSize(32, 32);
    search_->setToolTip(QStringLiteral("搜索聊天记录 (Ctrl+F)"));
    connect(search_, &QToolButton::clicked, this, &ChatTitleBar::searchClicked);
    lay->addWidget(search_);

    more_ = new QToolButton(this);
    more_->setFixedSize(32, 32);
    more_->setToolTip(QStringLiteral("会话信息"));
    connect(more_, &QToolButton::clicked, this, &ChatTitleBar::moreClicked);
    lay->addWidget(more_);

    connect(textWrap, &QWidget::customContextMenuRequested, this, [] {});
    auto refresh = [this]() {
        const auto& t = ThemeManager::instance().theme();
        search_->setIcon(makeIcon(Icon::Search, t.subText, 19));
        more_->setIcon(makeIcon(Icon::More, t.subText, 19));
        back_->setIcon(makeIcon(Icon::Back, t.text, 20));
    };
    refresh();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, refresh);

    // QLabel has no clicked signal; install an event filter via a small helper.
    class ClickFilter : public QObject {
    public:
        std::function<void()> fn;
        using QObject::QObject;
        bool eventFilter(QObject* o, QEvent* e) override {
            if (e->type() == QEvent::MouseButtonRelease && fn) fn();
            return QObject::eventFilter(o, e);
        }
    };
    auto* filter = new ClickFilter(textWrap);
    filter->fn = [this]() { emit titleClicked(); };
    textWrap->installEventFilter(filter);
}

void ChatTitleBar::setConversation(const QString& title, const QString& subtitle, bool group) {
    group_ = group;
    title_->setText(title);
    subtitle_->setText(subtitle);
}

void ChatTitleBar::setConnectionState(const QString& state) { subtitle_->setText(state); }

void ChatTitleBar::setBackVisible(bool visible) { back_->setVisible(visible); }

// ---------- EmojiPanel ----------

EmojiPanel::EmojiPanel(QWidget* parent) : QFrame(parent, Qt::Popup | Qt::FramelessWindowHint) {
    setObjectName(QStringLiteral("EmojiPanel"));
    setFixedSize(398, 382);
    setAttribute(Qt::WA_TranslucentBackground, false);
    auto* grid = new QGridLayout(this);
    grid->setContentsMargins(12, 12, 12, 12);
    grid->setSpacing(3);
    // A compact WeChat-style tray: familiar yellow-face expressions first,
    // then gestures and everyday objects. 8 x 8 keeps it two rows shorter
    // than a desktop emoji keyboard while making each glyph finger-sized.
    const QStringList emojis = {
        QStringLiteral("😀"), QStringLiteral("😁"), QStringLiteral("😂"), QStringLiteral("😃"),
        QStringLiteral("😄"), QStringLiteral("😅"), QStringLiteral("😆"), QStringLiteral("😉"),
        QStringLiteral("😊"), QStringLiteral("😋"), QStringLiteral("😎"), QStringLiteral("😍"),
        QStringLiteral("😘"), QStringLiteral("🥰"), QStringLiteral("😗"), QStringLiteral("🙂"),
        QStringLiteral("🤗"), QStringLiteral("🤔"), QStringLiteral("😐"), QStringLiteral("😑"),
        QStringLiteral("😶"), QStringLiteral("🙄"), QStringLiteral("😏"), QStringLiteral("😣"),
        QStringLiteral("😥"), QStringLiteral("😮"), QStringLiteral("🤐"), QStringLiteral("😯"),
        QStringLiteral("😪"), QStringLiteral("😫"), QStringLiteral("🥱"), QStringLiteral("😴"),
        QStringLiteral("😌"), QStringLiteral("😛"), QStringLiteral("😜"), QStringLiteral("😝"),
        QStringLiteral("🤤"), QStringLiteral("😒"), QStringLiteral("😓"), QStringLiteral("😔"),
        QStringLiteral("😕"), QStringLiteral("🙃"), QStringLiteral("🤑"), QStringLiteral("😲"),
        QStringLiteral("🙁"), QStringLiteral("😖"), QStringLiteral("😞"), QStringLiteral("😟"),
        QStringLiteral("😤"), QStringLiteral("😢"), QStringLiteral("😭"), QStringLiteral("😨"),
        QStringLiteral("😩"), QStringLiteral("🤯"), QStringLiteral("😬"), QStringLiteral("😰"),
        QStringLiteral("😱"), QStringLiteral("🥵"), QStringLiteral("😳"), QStringLiteral("🤪"),
        QStringLiteral("😵"), QStringLiteral("🥴"), QStringLiteral("😡"), QStringLiteral("🤡")};
    int r = 0, c = 0;
    for (const auto& e : emojis) {
        auto* b = new QToolButton(this);
        b->setText(e);
        b->setFixedSize(44, 42);
        QFont f = b->font();
        f.setPixelSize(28);
        f.setFamilies({QStringLiteral("Segoe UI Emoji"), QStringLiteral("Apple Color Emoji"),
                       QStringLiteral("Noto Color Emoji")});
        b->setFont(f);
        b->setAutoRaise(true);
        b->setStyleSheet(QStringLiteral(
            "QToolButton { border:none; border-radius:9px; background:transparent; }"
            "QToolButton:hover { background:rgba(7,193,96,0.10); }"
            "QToolButton:pressed { background:rgba(7,193,96,0.18); }"));
        connect(b, &QToolButton::clicked, this, [this, e]() {
            emit emojiPicked(e);
            hide();
        });
        grid->addWidget(b, r, c);
        if (++c == 8) {
            c = 0;
            ++r;
        }
    }
}

void EmojiPanel::popupAt(QWidget* anchor) {
    const QPoint g = anchor->mapToGlobal(QPoint(0, 0));
    const QRect avail = anchor->screen() ? anchor->screen()->availableGeometry()
                                         : QRect(g, QSize(0, 0));
    QPoint pos(g.x() - width() / 2 + anchor->width() / 2, g.y() - height() - 8);
    pos.setX(qBound(avail.left() + 8, pos.x(), avail.right() - width() - 8));
    pos.setY(qMax(avail.top() + 8, pos.y()));
    move(pos);
    ensurePolished();
    show();
    raise();
}

void EmojiPanel::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const auto& t = ThemeManager::instance().theme();
    p.setPen(QPen(t.border, 1));
    p.setBrush(t.cardBg);
    p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 12, 12);
}

// ---------- ChatInputEdit ----------

ChatInputEdit::ChatInputEdit(QWidget* parent) : QTextEdit(parent) {
    setObjectName(QStringLiteral("ChatInput"));
    setAcceptDrops(true);
    setFrameShape(QFrame::NoFrame);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setPlaceholderText(QStringLiteral("输入消息…"));
}

void ChatInputEdit::keyPressEvent(QKeyEvent* e) {
    const bool isEnter = e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter;
    if (isEnter) {
        const bool shift = e->modifiers().testFlag(Qt::ShiftModifier);
        const bool ctrl = e->modifiers().testFlag(Qt::ControlModifier);
        if ((enterSends_ && !shift) || (!enterSends_ && ctrl)) {
            emit sendRequested();
            return;
        }
    }
    QTextEdit::keyPressEvent(e);
}

void ChatInputEdit::insertFromMimeData(const QMimeData* source) {
    if (source->hasUrls()) {
        QStringList paths;
        for (const auto& u : source->urls()) {
            if (u.isLocalFile()) paths << u.toLocalFile();
        }
        if (!paths.isEmpty()) {
            // Pasting files (including copied image files) stages them above
            // the composer; several batches can be sent together.
            emit filesPasted(paths);
            return;
        }
    }
    if (source->hasImage()) {
        const QImage img = qvariant_cast<QImage>(source->imageData());
        if (!img.isNull()) {
            emit imagePasted(img);
            return;
        }
    }
    QTextEdit::insertFromMimeData(source);
}

void ChatInputEdit::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls() || e->mimeData()->hasImage()) e->acceptProposedAction();
}

void ChatInputEdit::dropEvent(QDropEvent* e) {
    if (e->mimeData()->hasImage()) {
        const QImage img = qvariant_cast<QImage>(e->mimeData()->imageData());
        if (!img.isNull()) {
            emit imagePasted(img);
            e->acceptProposedAction();
            return;
        }
    }
    QStringList paths;
    for (const auto& u : e->mimeData()->urls())
        if (u.isLocalFile()) paths << u.toLocalFile();
    if (!paths.isEmpty()) {
        emit filesDropped(paths);
        e->acceptProposedAction();
        return;
    }
    QTextEdit::dropEvent(e);
}

void ChatInputEdit::resizeEvent(QResizeEvent* e) { QTextEdit::resizeEvent(e); }

// ---------- ChatInputPanel ----------

ChatInputPanel::ChatInputPanel(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("InputPanel"));
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(14, 8, 14, 10);
    root->setSpacing(6);

    replyBanner_ = new QWidget(this);
    replyBanner_->setObjectName(QStringLiteral("ReplyBanner"));
    replyBanner_->setFixedHeight(34);
    auto* rb = new QHBoxLayout(replyBanner_);
    rb->setContentsMargins(10, 0, 4, 0);
    replyLabel_ = new QLabel(replyBanner_);
    replyLabel_->setStyleSheet(QStringLiteral("font-size:12px;"));
    rb->addWidget(replyLabel_, 1);
    replyClose_ = new QToolButton(replyBanner_);
    replyClose_->setIcon(makeIcon(Icon::Close, ThemeManager::instance().theme().subText, 12));
    replyClose_->setFixedSize(24, 24);
    connect(replyClose_, &QToolButton::clicked, this, &ChatInputPanel::clearReply);
    rb->addWidget(replyClose_);
    replyBanner_->hide();
    root->addWidget(replyBanner_);

    stagedBar_ = new QWidget(this);
    stagedBar_->setObjectName(QStringLiteral("StagedBar"));
    auto* stagedLay = new QVBoxLayout(stagedBar_);
    stagedLay->setContentsMargins(10, 6, 10, 6);
    stagedLay->setSpacing(3);
    auto* stagedHead = new QHBoxLayout();
    stagedTitle_ = new QLabel(stagedBar_);
    stagedTitle_->setStyleSheet(QStringLiteral("font-size:11px; font-weight:600;"));
    stagedHead->addWidget(stagedTitle_);
    stagedHead->addStretch(1);
    auto* clearStaged = new QToolButton(stagedBar_);
    clearStaged->setText(QStringLiteral("清空"));
    clearStaged->setToolTip(QStringLiteral("清空待发送文件"));
    clearStaged->setStyleSheet(QStringLiteral(
        "QToolButton { border:none; background:transparent; color:#8E8E93; font-size:11px; }"
        "QToolButton:hover { color:#FA5151; }"));
    connect(clearStaged, &QToolButton::clicked, this, &ChatInputPanel::clearStagedFiles);
    stagedHead->addWidget(clearStaged);
    stagedLay->addLayout(stagedHead);
    stagedList_ = new QListWidget(stagedBar_);
    stagedList_->setObjectName(QStringLiteral("StagedList"));
    stagedList_->setFrameShape(QFrame::NoFrame);
    stagedList_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    stagedList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    stagedList_->setSelectionMode(QAbstractItemView::NoSelection);
    stagedList_->setFixedHeight(0);
    stagedLay->addWidget(stagedList_);
    stagedBar_->hide();
    root->addWidget(stagedBar_);

    auto* tools = new QHBoxLayout();
    tools->setSpacing(4);
    emojiBtn_ = new QToolButton(this);
    emojiBtn_->setIcon(makeIcon(Icon::Emoji, ThemeManager::instance().theme().subText, 21));
    emojiBtn_->setFixedSize(30, 30);
    emojiBtn_->setToolTip(QStringLiteral("表情"));
    emojiBtn_->setAccessibleName(QStringLiteral("表情"));
    imageBtn_ = new QToolButton(this);
    imageBtn_->setIcon(makeIcon(Icon::Image, ThemeManager::instance().theme().subText, 21));
    imageBtn_->setFixedSize(30, 30);
    imageBtn_->setToolTip(QStringLiteral("发送图片"));
    imageBtn_->setAccessibleName(QStringLiteral("发送图片"));
    fileBtn_ = new QToolButton(this);
    fileBtn_->setIcon(makeIcon(Icon::File, ThemeManager::instance().theme().subText, 21));
    fileBtn_->setFixedSize(30, 30);
    fileBtn_->setToolTip(QStringLiteral("发送文件"));
    fileBtn_->setAccessibleName(QStringLiteral("发送文件"));
    shotBtn_ = new QToolButton(this);
    shotBtn_->setIcon(makeIcon(Icon::Scissors, ThemeManager::instance().theme().subText, 21));
    shotBtn_->setFixedSize(30, 30);
    shotBtn_->setToolTip(QStringLiteral("截图 (Ctrl+Alt+A)"));
    shotBtn_->setAccessibleName(QStringLiteral("截图"));
    historyBtn_ = new QToolButton(this);
    historyBtn_->setIcon(makeIcon(Icon::Folder, ThemeManager::instance().theme().subText, 21));
    historyBtn_->setFixedSize(30, 30);
    historyBtn_->setToolTip(QStringLiteral("聊天文件"));
    historyBtn_->setAccessibleName(QStringLiteral("聊天文件"));
    tools->addWidget(emojiBtn_);
    tools->addWidget(imageBtn_);
    tools->addWidget(fileBtn_);
    tools->addWidget(shotBtn_);
    tools->addWidget(historyBtn_);
    tools->addStretch(1);
    root->addLayout(tools);

    edit_ = new ChatInputEdit(this);
    edit_->setFixedHeight(72);
    root->addWidget(edit_);

    auto* bottom = new QHBoxLayout();
    bottom->setContentsMargins(0, 0, 0, 0);
    hint_ = new QLabel(QStringLiteral("Enter 发送，Shift+Enter 换行"), this);
    hint_->setObjectName(QStringLiteral("Hint"));
    bottom->addWidget(hint_);
    bottom->addStretch(1);
    sendBtn_ = new QPushButton(QStringLiteral("发送(S)"), this);
    sendBtn_->setObjectName(QStringLiteral("Primary"));
    sendBtn_->setFixedSize(96, 30);
    bottom->addWidget(sendBtn_);
    root->addLayout(bottom);

    emojiPanel_ = new EmojiPanel(this);

    connect(sendBtn_, &QPushButton::clicked, this, &ChatInputPanel::submit);
    connect(edit_, &ChatInputEdit::sendRequested, this, &ChatInputPanel::submit);
    connect(emojiBtn_, &QToolButton::clicked, this,
            [this]() { emojiPanel_->popupAt(emojiBtn_); });
    connect(emojiPanel_, &EmojiPanel::emojiPicked, this, &ChatInputPanel::insertEmoji);
    connect(imageBtn_, &QToolButton::clicked, this, [this]() {
        const QImage img = QApplication::clipboard()->image();
        if (!img.isNull()) {
            emit sendImage(img);
        } else {
            // Image button is image-only: never fall back to the file picker.
            emit pickImageRequested();
        }
    });
    connect(fileBtn_, &QToolButton::clicked, this, [this]() { emit sendFiles(QStringList()); });
    connect(shotBtn_, &QToolButton::clicked, this, &ChatInputPanel::screenshotRequested);
    connect(historyBtn_, &QToolButton::clicked, this, &ChatInputPanel::historyRequested);
    connect(edit_, &QTextEdit::textChanged, this, [this]() {
        updateHeight();
        sendBtn_->setEnabled(enabled_ &&
                             (!edit_->toPlainText().trimmed().isEmpty() || !stagedFiles_.isEmpty()));
    });
    connect(edit_, &ChatInputEdit::imagePasted, this, &ChatInputPanel::sendImage);
    connect(edit_, &ChatInputEdit::filesPasted, this, &ChatInputPanel::stageFiles);
    connect(edit_, &ChatInputEdit::filesDropped, this, &ChatInputPanel::filesDropped);

    auto refresh = [this]() {
        const auto& t = ThemeManager::instance().theme();
        emojiBtn_->setIcon(makeIcon(Icon::Emoji, t.subText, 21));
        imageBtn_->setIcon(makeIcon(Icon::Image, t.subText, 21));
        fileBtn_->setIcon(makeIcon(Icon::File, t.subText, 21));
        shotBtn_->setIcon(makeIcon(Icon::Scissors, t.subText, 21));
        historyBtn_->setIcon(makeIcon(Icon::Folder, t.subText, 21));
        replyClose_->setIcon(makeIcon(Icon::Close, t.subText, 12));
    };
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, refresh);

    setEnabledForChat(false);
    updateHeight();
}

void ChatInputPanel::setReply(const QString& uuid, const QString& name, const QString& preview) {
    replyUuid_ = uuid;
    QString p = preview.simplified();
    if (p.size() > 40) p = p.left(40) + QStringLiteral("…");
    replyLabel_->setText(QStringLiteral("回复 %1：%2").arg(name, p));
    replyBanner_->show();
    updateHeight();
    edit_->setFocus();
}

void ChatInputPanel::clearReply() {
    replyUuid_.clear();
    replyBanner_->hide();
    updateHeight();
}

void ChatInputPanel::setEnterSends(bool v) {
    edit_->setEnterSends(v);
    hint_->setText(v ? QStringLiteral("Enter 发送，Shift+Enter 换行")
                     : QStringLiteral("Ctrl+Enter 发送，Enter 换行"));
}

void ChatInputPanel::setEnabledForChat(bool v) {
    enabled_ = v;
    edit_->setEnabled(v);
    sendBtn_->setEnabled(v && (!edit_->toPlainText().trimmed().isEmpty() ||
                               !stagedFiles_.isEmpty()));
    edit_->setPlaceholderText(v ? QStringLiteral("输入消息…") : QStringLiteral("选择一个会话开始聊天"));
}

void ChatInputPanel::setDraft(const QString& text) { edit_->setPlainText(text); }

QString ChatInputPanel::text() const { return edit_->toPlainText(); }

void ChatInputPanel::setText(const QString& text) {
    edit_->setPlainText(text);
    edit_->moveCursor(QTextCursor::End);
}

void ChatInputPanel::focusInput() { edit_->setFocus(); }

void ChatInputPanel::insertEmoji(const QString& emoji) {
    edit_->insertPlainText(emoji);
    edit_->setFocus();
}

void ChatInputPanel::stageFiles(const QStringList& paths) {
    for (const auto& p : paths) {
        if (p.isEmpty() || !QFileInfo::exists(p)) continue;
        const QString abs = QFileInfo(p).absoluteFilePath();
        if (stagedFiles_.contains(abs)) continue;
        stagedFiles_ << abs;
        if (stagedFiles_.size() >= 20) break;
    }
    updateStagedBar();
    edit_->setFocus();
}

void ChatInputPanel::clearStagedFiles() {
    stagedFiles_.clear();
    updateStagedBar();
}

void ChatInputPanel::updateStagedBar() {
    if (!stagedBar_ || !stagedList_) return;
    stagedList_->clear();
    qint64 total = 0;
    for (int i = 0; i < stagedFiles_.size(); ++i) {
        const QString path = stagedFiles_.at(i);
        const QFileInfo fi(path);
        total += fi.size();
        auto* item = new QListWidgetItem(stagedList_);
        item->setSizeHint(QSize(0, 30));
        auto* row = new QWidget(stagedList_);
        row->setObjectName(QStringLiteral("StagedRow"));
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(4, 0, 2, 0);
        h->setSpacing(6);
        auto* name = new QLabel(fi.fileName(), row);
        name->setToolTip(fi.absoluteFilePath());
        name->setStyleSheet(QStringLiteral("font-size:12px; color:#1D1D1F;"));
        h->addWidget(name, 1);
        auto* size = new QLabel(
            QLocale().formattedDataSize(fi.size(), 1, QLocale::DataSizeTraditionalFormat), row);
        size->setStyleSheet(QStringLiteral("font-size:11px; color:#8E8E93;"));
        h->addWidget(size);
        auto* remove = new QToolButton(row);
        remove->setText(QStringLiteral("✕"));
        remove->setToolTip(QStringLiteral("移出待发送列表"));
        remove->setFixedSize(22, 22);
        remove->setStyleSheet(QStringLiteral(
            "QToolButton { border:none; border-radius:11px; background:transparent;"
            " color:#8E8E93; font-size:12px; }"
            "QToolButton:hover { background:#FFE8E8; color:#FA5151; }"));
        connect(remove, &QToolButton::clicked, this, [this, path]() {
            stagedFiles_.removeAll(path);
            updateStagedBar();
        });
        h->addWidget(remove);
        stagedList_->setItemWidget(item, row);
    }
    const int rows = qMin(3, stagedFiles_.size());
    const int listH = rows > 0 ? rows * 30 + 2 : 0;
    stagedList_->setFixedHeight(listH);
    stagedBar_->setFixedHeight(34 + listH);
    stagedTitle_->setText(
        QStringLiteral("待发送 %1 个文件 · %2")
            .arg(stagedFiles_.size())
            .arg(QLocale().formattedDataSize(total, 1, QLocale::DataSizeTraditionalFormat)));
    stagedBar_->setVisible(!stagedFiles_.isEmpty());
    sendBtn_->setEnabled(enabled_ &&
                         (!edit_->toPlainText().trimmed().isEmpty() || !stagedFiles_.isEmpty()));
    updateHeight();
}

void ChatInputPanel::submit() {
    if (!enabled_) return;
    const QString text = edit_->toPlainText().trimmed();
    if (text.isEmpty() && stagedFiles_.isEmpty()) return;
    const QStringList files = stagedFiles_;
    const QString reply = replyUuid_;
    if (!text.isEmpty()) {
        emit sendText(text, reply);
        edit_->clear();
    }
    if (!files.isEmpty()) {
        stagedFiles_.clear();
        updateStagedBar();
        emit sendFiles(files);
    }
    clearReply();
    updateHeight();
}

void ChatInputPanel::updateHeight() {
    // The composer is deliberately fixed-height: dragging the chat window
    // changes the message area, never the input box.
    edit_->setFixedHeight(72);
    int panelH = 8 + 10 + 30 + 6 + 72 + 6 + 30;
    if (replyBanner_->isVisible()) panelH += 34 + 6;
    if (stagedBar_ && stagedBar_->isVisible()) panelH += stagedBar_->height() + 6;
    setFixedHeight(panelH);
}

void ChatInputPanel::positionEmojiPanel() {}

// ---------- MessageListView ----------

MessageListView::MessageListView(QWidget* parent) : QListView(parent) {
    setObjectName(QStringLiteral("MessageList"));
    model_ = new MessageListModel(this);
    setModel(model_);
    delegate_ = new MessageItemDelegate(model_, this);
    setItemDelegate(delegate_);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setMouseTracking(true);
    setUniformItemSizes(false);
    setSpacing(0);
    setContextMenuPolicy(Qt::DefaultContextMenu);

    scrollBtn_ = new QToolButton(this);
    scrollBtn_->setObjectName(QStringLiteral("ScrollBottom"));
    scrollBtn_->setFixedSize(34, 34);
    scrollBtn_->setCursor(Qt::PointingHandCursor);
    scrollBtn_->setStyleSheet(
        QStringLiteral("QToolButton { background: rgba(255,255,255,0.95); border: 1px solid "
                       "#DDDDDD; border-radius: 17px; }"
                       "QToolButton:hover { background: #FFFFFF; }"));
    scrollBtn_->setIcon(makeIcon(Icon::ArrowDown, QColor("#555555"), 18));
    scrollBtn_->hide();
    connect(scrollBtn_, &QToolButton::clicked, this, [this]() { scrollToBottom(true); });

    connect(delegate_, &MessageItemDelegate::destroyed, [] {});
    delegate_->onAction = [this](const ipc::Message& m, MsgAction a) { emit messageAction(m, a); };

    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int v) {
        if (v == 0 && model_->hasMore() && !convId_.isEmpty())
            emit loadMoreRequested(convId_, model_->count() ? static_cast<qint64>(model_->at(0).local_id) : 0);
        if (v >= verticalScrollBar()->maximum() - 40) scrollBtn_->hide();
    });

    connect(model_, &QAbstractItemModel::rowsAboutToBeInserted, this,
            [this](const QModelIndex&, int first, int) {
                insertFirst_ = first;
                oldMax_ = verticalScrollBar()->maximum();
                oldVal_ = verticalScrollBar()->value();
                nearBeforeInsert_ = isNearBottom();
            });
    connect(model_, &QAbstractItemModel::rowsInserted, this, [this](const QModelIndex&, int, int) {
        if (insertFirst_ == 0) {
            const int delta = verticalScrollBar()->maximum() - oldMax_;
            verticalScrollBar()->setValue(oldVal_ + qMax(0, delta));
        } else if (nearBeforeInsert_) {
            QTimer::singleShot(0, this, [this]() { scrollToBottom(true); });
        }
    });
}

void MessageListView::setConversation(const QString& convId, bool group) {
    convId_ = convId;
    group_ = group;
    delegate_->showSenderName = group;
    model_->clear();
    scrollBtn_->hide();
    verticalScrollBar()->setValue(0);
}

void MessageListView::scrollToBottom(bool force) {
    if (!force && !isNearBottom()) {
        scrollBtn_->show();
        scrollBtn_->raise();
        return;
    }
    QTimer::singleShot(0, this, [this]() {
        verticalScrollBar()->setValue(verticalScrollBar()->maximum());
        scrollBtn_->hide();
    });
}

bool MessageListView::isNearBottom() const {
    const auto* sb = verticalScrollBar();
    return sb->maximum() - sb->value() < 100;
}

void MessageListView::notifyNewMessage() {
    if (isNearBottom())
        scrollToBottom(true);
    else {
        scrollBtn_->show();
        scrollBtn_->raise();
    }
}

void MessageListView::resizeEvent(QResizeEvent* e) {
    QListView::resizeEvent(e);
    scrollBtn_->move(width() - 54, height() - 56);
}

void MessageListView::contextMenuEvent(QContextMenuEvent* e) {
    const QModelIndex idx = indexAt(e->pos());
    if (idx.isValid()) emit contextMenuRequested(e->globalPos(), idx);
}

void MessageListView::mouseReleaseEvent(QMouseEvent* e) {
    // Attachment hit-testing lives in MessageItemDelegate::editorEvent, where
    // the exact image/file card rectangle is known.
    QListView::mouseReleaseEvent(e);
}

void MessageListView::wheelEvent(QWheelEvent* e) {
    QListView::wheelEvent(e);
    if (!isNearBottom()) {
        scrollBtn_->show();
        scrollBtn_->raise();
    }
}

// ---------- ChatPanel ----------

static bool confirmDroppedFiles(QWidget* parent, const QStringList& paths) {
    if (paths.isEmpty()) return false;
    QDialog d(parent);
    d.setWindowTitle(QStringLiteral("发送文件"));
    d.resize(430, 330);
    auto* v = new QVBoxLayout(&d);
    v->setContentsMargins(24, 22, 24, 20);
    v->setSpacing(10);
    auto* title = new QLabel(QStringLiteral("发送文件"), &d);
    title->setObjectName(QStringLiteral("PageTitle"));
    v->addWidget(title);
    qint64 total = 0;
    for (const auto& p : paths) total += QFileInfo(p).size();
    auto* sub = new QLabel(
        QStringLiteral("将发送 %1 个文件，共 %2。")
            .arg(paths.size())
            .arg(QLocale().formattedDataSize(total, 1, QLocale::DataSizeTraditionalFormat)),
        &d);
    sub->setObjectName(QStringLiteral("Hint"));
    v->addWidget(sub);
    auto* list = new QListWidget(&d);
    list->setObjectName(QStringLiteral("DropFileList"));
    list->setMinimumHeight(140);
    list->setSelectionMode(QAbstractItemView::NoSelection);
    list->setFocusPolicy(Qt::NoFocus);
    list->setStyleSheet(QStringLiteral(
        "QListWidget#DropFileList { background:#FFFFFF; border:1px solid #E8E8ED;"
        " border-radius:10px; padding:6px; }"
        "QListWidget#DropFileList::item { padding:8px 10px; color:#1D1D1F; }"));
    for (const auto& p : paths) {
        const QFileInfo fi(p);
        auto* item = new QListWidgetItem(
            QStringLiteral("%1    %2")
                .arg(fi.fileName(),
                     QLocale().formattedDataSize(fi.size(), 1, QLocale::DataSizeTraditionalFormat)),
            list);
        item->setToolTip(fi.absoluteFilePath());
    }
    v->addWidget(list, 1);
    auto* row = new QHBoxLayout();
    row->addStretch(1);
    auto* cancel = new QPushButton(QStringLiteral("取消"), &d);
    cancel->setObjectName(QStringLiteral("Ghost"));
    cancel->setAutoDefault(false);
    QObject::connect(cancel, &QPushButton::clicked, &d, &QDialog::reject);
    row->addWidget(cancel);
    auto* send = new QPushButton(QStringLiteral("发送"), &d);
    send->setObjectName(QStringLiteral("Primary"));
    send->setAutoDefault(false);
    send->setDefault(false);
    QObject::connect(send, &QPushButton::clicked, &d, &QDialog::accept);
    row->addWidget(send);
    v->addLayout(row);
    return d.exec() == QDialog::Accepted;
}

ChatPanel::ChatPanel(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("ChatPanel"));
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    stack_ = new QStackedWidget(this);

    emptyPage_ = new QWidget(stack_);
    auto* ev = new QVBoxLayout(emptyPage_);
    ev->setAlignment(Qt::AlignCenter);
    ev->setSpacing(12);
    auto* logo = new QLabel(emptyPage_);
    QPixmap logoPm(104, 104);
    logoPm.fill(Qt::transparent);
    {
        QPainter p(&logoPm);
        p.setRenderHint(QPainter::Antialiasing, true);
        QLinearGradient g(0, 0, 104, 104);
        g.setColorAt(0, QColor("#30D158"));
        g.setColorAt(1, QColor("#07A854"));
        p.setBrush(g);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(0, 0, 104, 104), 26, 26);
        p.drawPixmap(26, 26, iconPixmap(Icon::Chat, QColor("#FFFFFF"), 52));
    }
    logo->setPixmap(logoPm);
    logo->setAlignment(Qt::AlignCenter);
    ev->addWidget(logo);
    auto* name = new QLabel(QStringLiteral("LAN WECHAT"), emptyPage_);
    name->setStyleSheet(QStringLiteral("font-size:20px; font-weight:600; letter-spacing:2px;"));
    name->setAlignment(Qt::AlignCenter);
    ev->addWidget(name);
    auto* hint = new QLabel(QStringLiteral("局域网端到端加密通讯"), emptyPage_);
    hint->setObjectName(QStringLiteral("Sub"));
    hint->setAlignment(Qt::AlignCenter);
    ev->addWidget(hint);
    auto* actionHint = new QLabel(QStringLiteral("从左侧选择会话，或按 Ctrl+F 搜索联系人"), emptyPage_);
    actionHint->setObjectName(QStringLiteral("Hint"));
    actionHint->setAlignment(Qt::AlignCenter);
    ev->addWidget(actionHint);
    stack_->addWidget(emptyPage_);

    chatPage_ = new QWidget(stack_);
    auto* cv = new QVBoxLayout(chatPage_);
    cv->setContentsMargins(0, 0, 0, 0);
    cv->setSpacing(0);
    title_ = new ChatTitleBar(chatPage_);
    list_ = new MessageListView(chatPage_);
    input_ = new ChatInputPanel(chatPage_);
    cv->addWidget(title_);
    cv->addWidget(list_, 1);
    cv->addWidget(input_);
    stack_->addWidget(chatPage_);

    root->addWidget(stack_);
    stack_->setCurrentWidget(emptyPage_);

    connect(title_, &ChatTitleBar::searchClicked, this, &ChatPanel::searchRequested);
    connect(title_, &ChatTitleBar::moreClicked, this, [this]() {
        emit infoRequested(convId_, group_);
    });
    connect(title_, &ChatTitleBar::titleClicked, this, [this]() {
        if (!convId_.isEmpty()) emit infoRequested(convId_, group_);
    });
    connect(input_, &ChatInputPanel::sendText, this, [this](const QString& text, const QString& reply) {
        if (!convId_.isEmpty()) emit sendText(convId_, text, reply);
    });
    connect(input_, &ChatInputPanel::sendFiles, this, [this](const QStringList& paths) {
        if (convId_.isEmpty()) return;
        if (paths.isEmpty()) {
            emit sendFiles(convId_, paths);
            return;
        }
        for (const auto& p : paths) {
            if (!QFileInfo::exists(p)) return;
        }
        emit sendFiles(convId_, paths);
    });
    connect(input_, &ChatInputPanel::filesDropped, this, [this](const QStringList& paths) {
        if (convId_.isEmpty() || paths.isEmpty()) return;
        const QString target = convId_;
        // 等拖拽的鼠标释放事件结束再弹确认框，避免释放事件误触“发送”。
        QTimer::singleShot(120, this, [this, target, paths]() {
            if (target.isEmpty() || !confirmDroppedFiles(this, paths)) return;
            emit sendFiles(target, paths);
        });
    });
    connect(input_, &ChatInputPanel::pickImageRequested, this, [this]() {
        if (!convId_.isEmpty()) emit pickImage(convId_);
    });
    connect(input_, &ChatInputPanel::sendImage, this, [this](const QImage& img) {
        if (!convId_.isEmpty()) emit sendImage(convId_, img);
    });
    connect(input_, &ChatInputPanel::screenshotRequested, this, &ChatPanel::screenshotRequested);
    connect(input_, &ChatInputPanel::historyRequested, this, &ChatPanel::historyRequested);
    connect(list_, &MessageListView::loadMoreRequested, this, &ChatPanel::loadMore);
    connect(list_, &MessageListView::messageAction, this,
            [this](const ipc::Message& msg, MsgAction a) {
                if (a == MsgAction::Reply) {
                    setReplyTarget(msg);
                    return;
                }
                if (a == MsgAction::Reedit) {
                    emit messageAction(msg, a);
                    return;
                }
                emit messageAction(msg, a);
            });
    connect(list_, &MessageListView::contextMenuRequested, this,
            [this](const QPoint& pos, const QModelIndex& idx) {
                if (idx.isValid()) emit messageContextMenu(pos, list_->messages()->at(idx.row()));
            });
}

void ChatPanel::setConversation(const ipc::Conversation& conv, bool group) {
    convId_ = QString::fromStdString(conv.conv_id);
    group_ = group;
    stack_->setCurrentWidget(chatPage_);
    QString title = QString::fromStdString(conv.title);
    if (title.isEmpty()) title = QString::fromStdString(conv.peer_id);
    if (title.isEmpty()) title = convId_;
    QString sub;
    if (group) {
        sub = QStringLiteral("%1 人 · 端到端加密").arg(conv.member_ids.size());
    } else {
        sub = QStringLiteral("端到端加密");
    }
    title_->setConversation(title, sub, group);
    input_->setEnabledForChat(true);
    input_->setDraft(QString::fromStdString(conv.draft));
    list_->setConversation(convId_, group);
    input_->focusInput();
    emit markRead(convId_);
}

void ChatPanel::clearConversation() {
    convId_.clear();
    stack_->setCurrentWidget(emptyPage_);
}

void ChatPanel::setMessages(const QVector<ipc::Message>& messages, bool hasMore) {
    list_->messages()->setMessages(messages);
    list_->messages()->setHasMore(hasMore);
    list_->scrollToBottom(true);
}

void ChatPanel::appendMessage(const ipc::Message& msg) {
    if (list_->messages()->indexOfUuid(QString::fromStdString(msg.msg_uuid)) >= 0) {
        list_->messages()->updateMessage(msg);
        return;
    }
    const bool near = list_->isNearBottom();
    list_->messages()->appendMessage(msg);
    if (near) list_->scrollToBottom(true);
    else list_->notifyNewMessage();
}

void ChatPanel::updateMessage(const ipc::Message& msg) {
    if (!list_->messages()->updateMessage(msg)) {
        appendMessage(msg);
        return;
    }
}

void ChatPanel::prependMessages(const QVector<ipc::Message>& messages, bool hasMore) {
    list_->messages()->prependMessages(messages, hasMore);
}

void ChatPanel::removeMessage(const QString& uuid) { list_->messages()->removeMessage(uuid); }

void ChatPanel::updateConversationMeta(const ipc::Conversation& conv, bool group) {
    if (QString::fromStdString(conv.conv_id) != convId_) return;
    QString title = QString::fromStdString(conv.title);
    if (title.isEmpty()) title = QString::fromStdString(conv.peer_id);
    if (title.isEmpty()) title = convId_;
    QString sub = group ? QStringLiteral("%1 人 · 端到端加密").arg(conv.member_ids.size())
                        : QStringLiteral("端到端加密");
    title_->setConversation(title, sub, group);
}

void ChatPanel::updateTransfer(const QString& attachmentId, const QString& msgUuid,
                               quint64 transferred, quint64 total, const QString& state,
                               const QString& error) {
    auto* model = list_->messages();
    for (int i = 0; i < model->count(); ++i) {
        ipc::Message m = model->at(i);
        if (!m.has_attachment) continue;
        if (QString::fromStdString(m.msg_uuid) != msgUuid &&
            QString::fromStdString(m.attachment.attachment_id) != attachmentId)
            continue;
        m.attachment.transferred_bytes = transferred;
        if (total > 0) m.attachment.total_bytes = total;
        m.attachment.transfer_state = state.toStdString();
        m.attachment.error = error.toStdString();
        if (state == QStringLiteral("Completed") || state == QStringLiteral("Done"))
            m.attachment.transfer_state = "done";
        if (state == QStringLiteral("Failed"))
            m.attachment.transfer_state = "failed";
        if (state == QStringLiteral("Active"))
            m.attachment.transfer_state = "active";
        if (state == QStringLiteral("Paused"))
            m.attachment.transfer_state = "paused";
        model->updateMessage(m);
    }
}

void ChatPanel::scrollToMessage(const QString& uuid) {
    const int idx = list_->messages()->indexOfUuid(uuid);
    if (idx < 0) return;
    const QModelIndex mi = list_->messages()->index(idx);
    list_->scrollTo(mi, QAbstractItemView::PositionAtCenter);
    list_->setCurrentIndex(mi);
}

bool ChatPanel::hasMessage(const QString& uuid) const {
    return list_->messages()->indexOfUuid(uuid) >= 0;
}

void ChatPanel::setReplyTarget(const ipc::Message& msg) {
    QString name = QString::fromStdString(msg.sender_name);
    if (name.isEmpty()) name = msg.is_mine ? QStringLiteral("我") : QStringLiteral("对方");
    QString preview = QString::fromStdString(msg.text);
    if (preview.isEmpty() && msg.has_attachment)
        preview = msg.attachment.is_image ? QStringLiteral("[图片]") : QStringLiteral("[文件]");
    input_->setReply(QString::fromStdString(msg.msg_uuid), name, preview);
}

void ChatPanel::setReeditText(const QString& text) { input_->setText(text); }

void ChatPanel::setDraft(const QString& text) { input_->setDraft(text); }

void ChatPanel::setEnterSends(bool v) { input_->setEnterSends(v); }

void ChatPanel::setConnectionState(const QString& state) {
    if (currentText().isEmpty() && stack_->currentWidget() == chatPage_)
        title_->setConnectionState(state);
}

void ChatPanel::setGroup(bool group) { group_ = group; }

void ChatPanel::focusInput() { input_->focusInput(); }

QString ChatPanel::currentText() const { return input_->text(); }

void ChatPanel::restoreText(const QString& text) { input_->setText(text); }

qint64 ChatPanel::firstLocalId() const {
    if (list_->messages()->count() == 0) return 0;
    return static_cast<qint64>(list_->messages()->at(0).local_id);
}

qint64 ChatPanel::lastLocalId() const {
    if (list_->messages()->count() == 0) return 0;
    return static_cast<qint64>(list_->messages()->at(list_->messages()->count() - 1).local_id);
}

QVector<ipc::Message> ChatPanel::allMessages() const {
    QVector<ipc::Message> out;
    out.reserve(list_->messages()->count());
    for (int i = 0; i < list_->messages()->count(); ++i) out.push_back(list_->messages()->at(i));
    return out;
}

} // namespace lanwechat::ui
