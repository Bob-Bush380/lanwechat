#include "chat_widgets.hpp"
#include "overlays.hpp"
#include "ui_common.hpp"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyle>
#include <QTextCursor>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace lanwechat::ui {

namespace {

QPixmap makeStageThumb(const QImage& img, const QString& path, int size) {
    QPixmap src;
    if (!img.isNull()) {
        src = QPixmap::fromImage(img);
    } else if (!path.isEmpty()) {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        const QImage loaded = reader.read();
        if (!loaded.isNull()) src = QPixmap::fromImage(loaded);
    }
    if (src.isNull()) return {};
    const QPixmap scaled =
        src.scaled(size, size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    const QRect crop((scaled.width() - size) / 2, (scaled.height() - size) / 2, size, size);
    QPixmap out(size, size);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(0, 0, size, size), 11, 11);
    p.setClipPath(clip);
    p.drawPixmap(0, 0, scaled.copy(crop));
    return out;
}

} // namespace

// ---------- ChatTitleBar ----------

ChatTitleBar::ChatTitleBar(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("ChatTitleBar"));
    setFixedHeight(58);

    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(24, 16, 16, 10);
    root->setSpacing(10);

    back_ = new QToolButton(this);
    back_->setIcon(makeIcon(Icon::Back, ThemeManager::instance().theme().text, 18));
    back_->setFixedSize(34, 34);
    back_->setCursor(Qt::PointingHandCursor);
    back_->hide();
    connect(back_, &QToolButton::clicked, this, &ChatTitleBar::backClicked);
    root->addWidget(back_, 0, Qt::AlignVCenter);

    auto* textWrap = new QWidget(this);
    auto* tv = new QVBoxLayout(textWrap);
    tv->setContentsMargins(0, 0, 0, 0);
    tv->setSpacing(1);

    auto* titleRow = new QHBoxLayout();
    titleRow->setContentsMargins(0, 0, 0, 0);
    titleRow->setSpacing(6);
    title_ = new QLabel(textWrap);
    title_->setStyleSheet(
        QStringLiteral("font-size:21px; font-weight:600; letter-spacing:0.2px; color:%1;")
            .arg(ThemeManager::instance().theme().text.name()));
    titleRow->addWidget(title_);
    titleRow->addStretch(1);
    tv->addLayout(titleRow);

    subtitle_ = new QLabel(textWrap);
    subtitle_->setObjectName(QStringLiteral("Hint"));
    subtitle_->setStyleSheet(QStringLiteral("font-size:12px;"));
    subtitle_->hide();
    tv->addWidget(subtitle_);

    root->addWidget(textWrap, 1, Qt::AlignVCenter);

    auto* actions = new QHBoxLayout();
    actions->setContentsMargins(0, 0, 0, 0);
    actions->setSpacing(4);

    search_ = new QToolButton(this);
    search_->setIcon(makeIcon(Icon::Search, ThemeManager::instance().theme().subText, 17));
    search_->setFixedSize(34, 34);
    search_->setCursor(Qt::PointingHandCursor);
    search_->setToolTip(QStringLiteral("查找聊天内容 (Ctrl+F)"));
    search_->setAccessibleName(QStringLiteral("查找聊天内容"));
    actions->addWidget(search_);

    more_ = new QToolButton(this);
    more_->setIcon(makeIcon(Icon::More, ThemeManager::instance().theme().subText, 18));
    more_->setFixedSize(34, 34);
    more_->setCursor(Qt::PointingHandCursor);
    more_->setToolTip(QStringLiteral("聊天详情"));
    more_->setAccessibleName(QStringLiteral("聊天详情"));
    actions->addWidget(more_);

    root->addLayout(actions);

    connect(search_, &QToolButton::clicked, this, &ChatTitleBar::searchClicked);
    connect(more_, &QToolButton::clicked, this, &ChatTitleBar::moreClicked);
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this]() {
        const auto& t = ThemeManager::instance().theme();
        back_->setIcon(makeIcon(Icon::Back, t.text, 18));
        search_->setIcon(makeIcon(Icon::Search, t.subText, 17));
        more_->setIcon(makeIcon(Icon::More, t.subText, 18));
        title_->setStyleSheet(
            QStringLiteral("font-size:21px; font-weight:600; letter-spacing:0.2px; color:%1;")
                .arg(t.text.name()));
    });

    textWrap->setAttribute(Qt::WA_TransparentForMouseEvents, true);
}

void ChatTitleBar::setConversation(const QString& title, const QString& subtitle, bool group) {
    group_ = group;
    title_->setText(title);
    if (!subtitle.isEmpty()) {
        subtitle_->setText(subtitle);
        subtitle_->show();
    } else {
        subtitle_->clear();
        subtitle_->hide();
    }
}

void ChatTitleBar::setConnectionState(const QString& state) {
    if (state.isEmpty()) {
        subtitle_->clear();
        subtitle_->hide();
    } else {
        subtitle_->setText(state);
        subtitle_->show();
    }
}

void ChatTitleBar::setBackVisible(bool visible) { back_->setVisible(visible); }

// ---------- EmojiPanel ----------

QStringList EmojiPanel::recentEmojis_ = {
    QStringLiteral("😂"), QStringLiteral("👌"), QStringLiteral("😭"), QStringLiteral("💔"),
    QStringLiteral("😅"), QStringLiteral("👍"), QStringLiteral("😘"), QStringLiteral("🙏"),
    QStringLiteral("😴"), QStringLiteral("😲")};

EmojiPanel::EmojiPanel(QWidget* parent) : QFrame(parent, Qt::Popup | Qt::FramelessWindowHint) {
    setObjectName(QStringLiteral("EmojiPanel"));
    setFixedSize(432, 388);
    setAttribute(Qt::WA_TranslucentBackground, true);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(1, 1, 1, 1);
    outer->setSpacing(0);

    scroll_ = new QScrollArea(this);
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setWidgetResizable(true);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    content_ = new QWidget(scroll_);
    auto* cv = new QVBoxLayout(content_);
    cv->setContentsMargins(14, 12, 10, 12);
    cv->setSpacing(6);

    recentLabel_ = new QLabel(QStringLiteral("最近使用"), content_);
    cv->addWidget(recentLabel_);
    sectionAnchors_.append(recentLabel_);

    recentGrid_ = new QGridLayout();
    recentGrid_->setContentsMargins(0, 2, 0, 6);
    recentGrid_->setHorizontalSpacing(2);
    recentGrid_->setVerticalSpacing(4);
    cv->addLayout(recentGrid_);

    allLabel_ = new QLabel(QStringLiteral("所有表情"), content_);
    cv->addWidget(allLabel_);
    sectionAnchors_.append(allLabel_);

    struct EmojiCat {
        QString tabGlyph;
        QString tip;
        QStringList items;
    };
    const QVector<EmojiCat> cats = {
        {QStringLiteral("😀"), QStringLiteral("经典表情"),
         {QStringLiteral("🙂"), QStringLiteral("😀"), QStringLiteral("😁"), QStringLiteral("😂"),
          QStringLiteral("😃"), QStringLiteral("😄"), QStringLiteral("😅"), QStringLiteral("😆"),
          QStringLiteral("😉"), QStringLiteral("😊"), QStringLiteral("😋"), QStringLiteral("😎"),
          QStringLiteral("😍"), QStringLiteral("😘"), QStringLiteral("🥰"), QStringLiteral("😗"),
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
          QStringLiteral("😵"), QStringLiteral("🥴"), QStringLiteral("😡"), QStringLiteral("🤬"),
          QStringLiteral("😷"), QStringLiteral("🤒"), QStringLiteral("🤕"), QStringLiteral("🥺"),
          QStringLiteral("🥳"), QStringLiteral("🤡")}},
        {QStringLiteral("❤️"), QStringLiteral("心意与情绪"),
         {QStringLiteral("❤️"), QStringLiteral("🧡"), QStringLiteral("💛"), QStringLiteral("💚"),
          QStringLiteral("💙"), QStringLiteral("💜"), QStringLiteral("🖤"), QStringLiteral("🤍"),
          QStringLiteral("💔"), QStringLiteral("💕"), QStringLiteral("💞"), QStringLiteral("💓"),
          QStringLiteral("💗"), QStringLiteral("💖"), QStringLiteral("💘"), QStringLiteral("💝"),
          QStringLiteral("💢"), QStringLiteral("💥"), QStringLiteral("💦"), QStringLiteral("💨")}},
        {QStringLiteral("👍"), QStringLiteral("手势与动作"),
         {QStringLiteral("👍"), QStringLiteral("👎"), QStringLiteral("👌"), QStringLiteral("✌️"),
          QStringLiteral("🤞"), QStringLiteral("🤟"), QStringLiteral("🤘"), QStringLiteral("🤙"),
          QStringLiteral("👋"), QStringLiteral("🤚"), QStringLiteral("🖐️"), QStringLiteral("👏"),
          QStringLiteral("🙌"), QStringLiteral("🤝"), QStringLiteral("🙏"), QStringLiteral("💪"),
          QStringLiteral("✊"), QStringLiteral("👊"), QStringLiteral("☝️"), QStringLiteral("🫶")}},
        {QStringLiteral("🎉"), QStringLiteral("庆祝与日常"),
         {QStringLiteral("🎉"), QStringLiteral("🎊"), QStringLiteral("🎁"), QStringLiteral("🎂"),
          QStringLiteral("🎈"), QStringLiteral("✨"), QStringLiteral("🔥"), QStringLiteral("⭐"),
          QStringLiteral("🌟"), QStringLiteral("💯"), QStringLiteral("🌹"), QStringLiteral("🥀"),
          QStringLiteral("🍀"), QStringLiteral("☀️"), QStringLiteral("🌙"), QStringLiteral("🌈"),
          QStringLiteral("☕"), QStringLiteral("🍺"), QStringLiteral("🥂"), QStringLiteral("🍉")}},
    };

    for (int ci = 0; ci < cats.size(); ++ci) {
        if (ci > 0) {
            auto* anchor = new QWidget(content_);
            anchor->setFixedHeight(2);
            cv->addWidget(anchor);
            sectionAnchors_.append(anchor);
        }
        auto* grid = new QGridLayout();
        grid->setContentsMargins(0, 2, 0, 2);
        grid->setHorizontalSpacing(2);
        grid->setVerticalSpacing(4);
        int r = 0, c = 0;
        for (const auto& e : cats[ci].items) {
            auto* b = new QToolButton(content_);
            b->setText(e);
            b->setFixedSize(38, 38);
            QFont f = b->font();
            f.setPixelSize(26);
            f.setFamilies({QStringLiteral("Segoe UI Emoji"), QStringLiteral("Apple Color Emoji"),
                           QStringLiteral("Noto Color Emoji")});
            b->setFont(f);
            b->setAutoRaise(true);
            b->setCursor(Qt::PointingHandCursor);
            connect(b, &QToolButton::clicked, this, [this, e]() { pickEmoji(e); });
            emojiButtons_.append(b);
            grid->addWidget(b, r, c);
            if (++c == 10) {
                c = 0;
                ++r;
            }
        }
        cv->addLayout(grid);
    }
    cv->addStretch(1);
    scroll_->setWidget(content_);
    outer->addWidget(scroll_, 1);

    bottomBar_ = new QWidget(this);
    bottomBar_->setFixedHeight(40);
    auto* bl = new QHBoxLayout(bottomBar_);
    bl->setContentsMargins(12, 4, 12, 4);
    bl->setSpacing(6);
    for (int i = 0; i < cats.size(); ++i) {
        auto* tb = new QToolButton(bottomBar_);
        tb->setText(cats[i].tabGlyph);
        tb->setToolTip(cats[i].tip);
        tb->setCheckable(true);
        tb->setChecked(i == 0);
        tb->setFixedSize(32, 30);
        tb->setCursor(Qt::PointingHandCursor);
        QFont tf = tb->font();
        tf.setPixelSize(18);
        tf.setFamilies({QStringLiteral("Segoe UI Emoji"), QStringLiteral("Apple Color Emoji"),
                        QStringLiteral("Noto Color Emoji")});
        tb->setFont(tf);
        const int anchorIdx = i + 1;
        connect(tb, &QToolButton::clicked, this, [this, i, anchorIdx]() {
            for (int j = 0; j < categoryTabs_.size(); ++j)
                categoryTabs_[j]->setChecked(j == i);
            if (i == 0) {
                scroll_->verticalScrollBar()->setValue(0);
            } else if (anchorIdx < sectionAnchors_.size()) {
                scroll_->verticalScrollBar()->setValue(
                    qMax(0, sectionAnchors_[anchorIdx]->y() - 8));
            }
        });
        categoryTabs_.append(tb);
        bl->addWidget(tb);
    }
    bl->addStretch(1);
    outer->addWidget(bottomBar_);

    rebuildRecent();
    applyTheme();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, &EmojiPanel::applyTheme);
}

void EmojiPanel::pickEmoji(const QString& emoji) {
    recentEmojis_.removeAll(emoji);
    recentEmojis_.prepend(emoji);
    while (recentEmojis_.size() > 10) recentEmojis_.removeLast();
    rebuildRecent();
    emit emojiPicked(emoji);
    hide();
}

void EmojiPanel::rebuildRecent() {
    while (QLayoutItem* item = recentGrid_->takeAt(0)) {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }
    const auto& t = ThemeManager::instance().theme();
    const QString hoverBg =
        t.dark ? QStringLiteral("rgba(255,255,255,0.10)") : QStringLiteral("rgba(0,0,0,0.06)");
    const QString pressBg =
        t.dark ? QStringLiteral("rgba(255,255,255,0.16)") : QStringLiteral("rgba(0,0,0,0.11)");
    const QString btnCss = QStringLiteral(
                               "QToolButton { border:none; border-radius:11px; background:transparent; padding:0px; }"
                               "QToolButton:hover { background:%1; }"
                               "QToolButton:pressed { background:%2; }")
                               .arg(hoverBg, pressBg);
    for (int i = 0; i < qMin(10, recentEmojis_.size()); ++i) {
        const QString e = recentEmojis_.at(i);
        auto* b = new QToolButton(content_);
        b->setText(e);
        b->setFixedSize(38, 38);
        QFont f = b->font();
        f.setPixelSize(26);
        f.setFamilies({QStringLiteral("Segoe UI Emoji"), QStringLiteral("Apple Color Emoji"),
                       QStringLiteral("Noto Color Emoji")});
        b->setFont(f);
        b->setAutoRaise(true);
        b->setCursor(Qt::PointingHandCursor);
        b->setStyleSheet(btnCss);
        connect(b, &QToolButton::clicked, this, [this, e]() { pickEmoji(e); });
        recentGrid_->addWidget(b, 0, i);
    }
}

void EmojiPanel::applyTheme() {
    const auto& t = ThemeManager::instance().theme();
    const QString lblCss =
        QStringLiteral("color:%1; font-size:12px; background:transparent; padding-left:2px;")
            .arg(t.subText.name());
    if (recentLabel_) recentLabel_->setStyleSheet(lblCss);
    if (allLabel_) allLabel_->setStyleSheet(lblCss);
    if (scroll_) {
        scroll_->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; }"));
        scroll_->viewport()->setAutoFillBackground(false);
        scroll_->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    }
    if (content_) {
        content_->setObjectName(QStringLiteral("EmojiContent"));
        content_->setStyleSheet(QStringLiteral("QWidget#EmojiContent { background: transparent; }"));
    }
    if (bottomBar_) {
        bottomBar_->setStyleSheet(
            QStringLiteral("background: %1; border-top: 1px solid %2; border-bottom-left-radius: 18px; "
                           "border-bottom-right-radius: 18px;")
                .arg(t.cardBg.name(), t.divider.name()));
    }
    const QString hoverBg =
        t.dark ? QStringLiteral("rgba(255,255,255,0.10)") : QStringLiteral("rgba(0,0,0,0.06)");
    const QString pressBg =
        t.dark ? QStringLiteral("rgba(255,255,255,0.16)") : QStringLiteral("rgba(0,0,0,0.11)");
    const QString btnCss = QStringLiteral(
                               "QToolButton { border:none; border-radius:11px; background:transparent; padding:0px; }"
                               "QToolButton:hover { background:%1; }"
                               "QToolButton:pressed { background:%2; }")
                               .arg(hoverBg, pressBg);
    for (auto* b : emojiButtons_) b->setStyleSheet(btnCss);
    const QString tabCss = QStringLiteral(
                               "QToolButton { border:none; border-radius:11px; background:transparent; padding:0px; }"
                               "QToolButton:hover { background:%1; }"
                               "QToolButton:checked { background:%2; color:%3; }")
                               .arg(hoverBg, t.accentSoft.name(), t.accent.name());
    for (auto* tb : categoryTabs_) tb->setStyleSheet(tabCss);
    rebuildRecent();
    update();
}

void EmojiPanel::popupAt(QWidget* anchor) {
    applyTheme();
    const QPoint g = anchor->mapToGlobal(QPoint(0, 0));
    const QRect avail = anchor->screen() ? anchor->screen()->availableGeometry()
                                         : QRect(g, QSize(0, 0));
    QPoint pos(g.x() - 28, g.y() - height() - 8);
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
    p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 18, 18);
}

// ---------- ChatInputEdit ----------

ChatInputEdit::ChatInputEdit(QWidget* parent) : QTextEdit(parent) {
    setObjectName(QStringLiteral("ChatInput"));
    setAcceptDrops(true);
    setFrameShape(QFrame::NoFrame);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setPlaceholderText(QString());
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
    if (e->mimeData()->hasUrls() || e->mimeData()->hasImage()) {
        e->acceptProposedAction();
        return;
    }
    QTextEdit::dragEnterEvent(e);
}

void ChatInputEdit::dragMoveEvent(QDragMoveEvent* e) {
    if (e->mimeData()->hasUrls() || e->mimeData()->hasImage()) {
        e->acceptProposedAction();
        return;
    }
    QTextEdit::dragMoveEvent(e);
}

void ChatInputEdit::dropEvent(QDropEvent* e) {
    if (e->mimeData()->hasUrls()) {
        QStringList paths;
        for (const auto& u : e->mimeData()->urls()) {
            if (u.isLocalFile()) paths << u.toLocalFile();
        }
        if (!paths.isEmpty()) {
            emit filesDropped(paths);
            e->acceptProposedAction();
            return;
        }
    }
    if (e->mimeData()->hasImage()) {
        const QImage img = qvariant_cast<QImage>(e->mimeData()->imageData());
        if (!img.isNull()) {
            emit imageDropped(img);
            e->acceptProposedAction();
            return;
        }
    }
    QTextEdit::dropEvent(e);
}

void ChatInputEdit::resizeEvent(QResizeEvent* e) { QTextEdit::resizeEvent(e); }

// ---------- ChatInputPanel ----------

ChatInputPanel::ChatInputPanel(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("InputPanel"));
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(18, 2, 18, 14);
    outer->setSpacing(0);

    composerBox_ = new QFrame(this);
    composerBox_->setObjectName(QStringLiteral("ComposerBox"));
    outer->addWidget(composerBox_, 1);

    auto* root = new QVBoxLayout(composerBox_);
    root->setContentsMargins(16, 10, 16, 12);
    root->setSpacing(6);

    replyBanner_ = new QWidget(composerBox_);
    replyBanner_->setObjectName(QStringLiteral("ReplyBanner"));
    replyBanner_->setFixedHeight(30);
    auto* rb = new QHBoxLayout(replyBanner_);
    rb->setContentsMargins(10, 0, 4, 0);
    replyLabel_ = new QLabel(replyBanner_);
    replyLabel_->setStyleSheet(QStringLiteral("font-size:12px;"));
    rb->addWidget(replyLabel_, 1);
    replyClose_ = new QToolButton(replyBanner_);
    replyClose_->setIcon(makeIcon(Icon::Close, ThemeManager::instance().theme().subText, 12));
    replyClose_->setFixedSize(22, 22);
    connect(replyClose_, &QToolButton::clicked, this, &ChatInputPanel::clearReply);
    rb->addWidget(replyClose_);
    replyBanner_->hide();
    root->addWidget(replyBanner_);

    stagedScroll_ = new QScrollArea(composerBox_);
    stagedScroll_->setObjectName(QStringLiteral("StagedTray"));
    stagedScroll_->setFrameShape(QFrame::NoFrame);
    stagedScroll_->setWidgetResizable(true);
    stagedScroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    stagedScroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    stagedScroll_->setFixedHeight(86);
    stagedScroll_->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; }"));
    stagedContainer_ = new QWidget(stagedScroll_);
    stagedContainer_->setObjectName(QStringLiteral("StagedContainer"));
    stagedContainer_->setStyleSheet(QStringLiteral("QWidget#StagedContainer { background: transparent; }"));
    stagedLayout_ = new QHBoxLayout(stagedContainer_);
    stagedLayout_->setContentsMargins(0, 2, 0, 4);
    stagedLayout_->setSpacing(8);
    stagedScroll_->setWidget(stagedContainer_);
    stagedScroll_->hide();
    root->addWidget(stagedScroll_);

    edit_ = new ChatInputEdit(composerBox_);
    edit_->setMinimumHeight(58);
    root->addWidget(edit_, 1);
    setMinimumHeight(142);
    setMaximumHeight(460);

    auto* bottom = new QHBoxLayout();
    bottom->setContentsMargins(2, 4, 2, 0);
    bottom->setSpacing(4);

    auto makeToolBtn = [this](Icon icon, const QString& tip) {
        auto* b = new QToolButton(composerBox_);
        b->setIcon(makeIcon(icon, ThemeManager::instance().theme().subText, 20));
        b->setFixedSize(34, 34);
        b->setIconSize(QSize(20, 20));
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        b->setCursor(Qt::PointingHandCursor);
        return b;
    };

    emojiBtn_ = makeToolBtn(Icon::Emoji, QStringLiteral("表情"));
    imageBtn_ = makeToolBtn(Icon::Image, QStringLiteral("发送图片"));
    fileBtn_ = makeToolBtn(Icon::File, QStringLiteral("发送文件"));
    shotBtn_ = makeToolBtn(Icon::Scissors, QStringLiteral("截图 (Ctrl+Alt+A)"));
    historyBtn_ = makeToolBtn(Icon::Folder, QStringLiteral("聊天文件"));

    bottom->addWidget(emojiBtn_);
    bottom->addWidget(imageBtn_);
    bottom->addWidget(fileBtn_);
    bottom->addWidget(shotBtn_);
    bottom->addWidget(historyBtn_);

    bottom->addSpacing(8);
    stagedSummary_ = new QLabel(composerBox_);
    stagedSummary_->setObjectName(QStringLiteral("Hint"));
    stagedSummary_->hide();
    bottom->addWidget(stagedSummary_);

    clearStagedBtn_ = new QToolButton(composerBox_);
    clearStagedBtn_->setText(QStringLiteral("清空"));
    clearStagedBtn_->setToolTip(QStringLiteral("清空待发送图片和文件"));
    clearStagedBtn_->setCursor(Qt::PointingHandCursor);
    clearStagedBtn_->setStyleSheet(QStringLiteral(
        "QToolButton { border:none; border-radius:13px; background:transparent; color:#7A7A7A; font-size:12px; font-weight:600; padding:4px 10px; }"
        "QToolButton:hover { background:#FCEBEC; color:#D70015; }"));
    clearStagedBtn_->hide();
    bottom->addWidget(clearStagedBtn_);

    bottom->addStretch(1);

    sendBtn_ = new QPushButton(QStringLiteral("发送"), composerBox_);
    sendBtn_->setObjectName(QStringLiteral("SendBtn"));
    sendBtn_->setProperty("ready", false);
    sendBtn_->setFixedSize(88, 34);
    sendBtn_->setToolTip(QStringLiteral("Enter 发送，Shift+Enter 换行"));
    sendBtn_->setCursor(Qt::PointingHandCursor);
    bottom->addWidget(sendBtn_);
    root->addLayout(bottom);

    emojiPanel_ = new EmojiPanel(this);

    connect(sendBtn_, &QPushButton::clicked, this, &ChatInputPanel::submit);
    connect(edit_, &ChatInputEdit::sendRequested, this, &ChatInputPanel::submit);
    connect(emojiBtn_, &QToolButton::clicked, this,
            [this]() { emojiPanel_->popupAt(emojiBtn_); });
    connect(emojiPanel_, &EmojiPanel::emojiPicked, this, &ChatInputPanel::insertEmoji);
    connect(imageBtn_, &QToolButton::clicked, this, [this]() { emit pickImageRequested(); });
    connect(fileBtn_, &QToolButton::clicked, this, [this]() { emit pickFilesRequested(); });
    connect(shotBtn_, &QToolButton::clicked, this, &ChatInputPanel::screenshotRequested);
    connect(historyBtn_, &QToolButton::clicked, this, &ChatInputPanel::historyRequested);
    connect(clearStagedBtn_, &QToolButton::clicked, this, &ChatInputPanel::clearStagedFiles);

    connect(edit_, &QTextEdit::textChanged, this, [this]() { updateSendButtonState(); });
    connect(edit_, &ChatInputEdit::imagePasted, this,
            [this](const QImage& img) { stageImage(img); });
    connect(edit_, &ChatInputEdit::filesPasted, this, &ChatInputPanel::stageFiles);
    connect(edit_, &ChatInputEdit::filesDropped, this, &ChatInputPanel::stageFiles);
    connect(edit_, &ChatInputEdit::imageDropped, this,
            [this](const QImage& img) { stageImage(img); });

    auto refresh = [this]() {
        const auto& t = ThemeManager::instance().theme();
        emojiBtn_->setIcon(makeIcon(Icon::Emoji, t.subText, 20));
        imageBtn_->setIcon(makeIcon(Icon::Image, t.subText, 20));
        fileBtn_->setIcon(makeIcon(Icon::File, t.subText, 20));
        shotBtn_->setIcon(makeIcon(Icon::Scissors, t.subText, 20));
        historyBtn_->setIcon(makeIcon(Icon::Folder, t.subText, 20));
        replyClose_->setIcon(makeIcon(Icon::Close, t.subText, 12));
        rebuildStagedTray();
    };
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, refresh);

    setEnabledForChat(false);
    updateHeight();
    updateSendButtonState();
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
    sendBtn_->setToolTip(v ? QStringLiteral("Enter 发送，Shift+Enter 换行")
                         : QStringLiteral("Ctrl+Enter 发送，Enter 换行"));
}

void ChatInputPanel::setEnabledForChat(bool v) {
    enabled_ = v;
    edit_->setEnabled(v);
    emojiBtn_->setEnabled(v);
    imageBtn_->setEnabled(v);
    fileBtn_->setEnabled(v);
    shotBtn_->setEnabled(v);
    historyBtn_->setEnabled(v);
    updateSendButtonState();
}

void ChatInputPanel::setDraft(const QString& text) {
    edit_->setPlainText(text);
    updateSendButtonState();
}

QString ChatInputPanel::text() const { return edit_->toPlainText(); }

void ChatInputPanel::setText(const QString& text) {
    edit_->setPlainText(text);
    QTextCursor c = edit_->textCursor();
    c.movePosition(QTextCursor::End);
    edit_->setTextCursor(c);
    edit_->setFocus();
    updateSendButtonState();
}

void ChatInputPanel::focusInput() { edit_->setFocus(); }

void ChatInputPanel::insertEmoji(const QString& emoji) {
    edit_->insertPlainText(emoji);
    edit_->setFocus();
}

void ChatInputPanel::stageFiles(const QStringList& paths) {
    bool changed = false;
    for (const auto& p : paths) {
        if (p.isEmpty() || !QFileInfo::exists(p)) continue;
        const QFileInfo fi(p);
        if (fi.isDir()) continue;
        const QString abs = fi.absoluteFilePath();
        bool dup = false;
        for (const auto& existing : stagedItems_) {
            if (!existing.path.isEmpty() && existing.path == abs) {
                dup = true;
                break;
            }
        }
        if (dup) continue;
        if (stagedItems_.size() >= 20) break;

        StagedItem item;
        item.isImage = isImageFilePath(abs);
        item.path = abs;
        item.name = fi.fileName();
        item.size = fi.size();
        stagedItems_.push_back(item);
        changed = true;
    }
    if (changed) {
        rebuildStagedTray();
        emit stagedChanged();
    }
    edit_->setFocus();
}

void ChatInputPanel::stageImage(const QImage& image, const QString& label) {
    if (image.isNull() || stagedItems_.size() >= 20) return;
    StagedItem item;
    item.isImage = true;
    item.image = image;
    item.name = label.isEmpty()
                    ? QStringLiteral("图片 %1×%2").arg(image.width()).arg(image.height())
                    : label;
    item.size = image.sizeInBytes();
    stagedItems_.push_back(item);
    rebuildStagedTray();
    emit stagedChanged();
    edit_->setFocus();
}

void ChatInputPanel::setStagedItems(const QVector<StagedItem>& items) {
    stagedItems_ = items;
    rebuildStagedTray();
}

void ChatInputPanel::clearStagedFiles() {
    if (stagedItems_.isEmpty()) return;
    stagedItems_.clear();
    rebuildStagedTray();
    emit stagedChanged();
}

void ChatInputPanel::rebuildStagedTray() {
    if (!stagedLayout_ || !stagedScroll_) return;
    while (QLayoutItem* child = stagedLayout_->takeAt(0)) {
        if (QWidget* w = child->widget()) w->deleteLater();
        delete child;
    }

    const auto& t = ThemeManager::instance().theme();
    qint64 totalBytes = 0;

    for (int i = 0; i < stagedItems_.size(); ++i) {
        const StagedItem item = stagedItems_.at(i);
        totalBytes += item.size;

        if (item.isImage) {
            auto* card = new QWidget(stagedContainer_);
            card->setFixedSize(80, 80);

            auto* thumbBtn = new QToolButton(card);
            thumbBtn->setGeometry(0, 6, 74, 74);
            thumbBtn->setCursor(Qt::PointingHandCursor);
            thumbBtn->setToolTip(QStringLiteral("%1（点击查看大图）").arg(item.name));
            thumbBtn->setStyleSheet(QStringLiteral(
                "QToolButton { border:1px solid %1; border-radius:11px; padding:0; background:%2; }"
                "QToolButton:hover { border-color:%3; }")
                                        .arg(t.border.name(), t.cardBg.name(), t.accent.name()));
            const QPixmap pm = makeStageThumb(item.image, item.path, 72);
            if (!pm.isNull()) {
                thumbBtn->setIcon(QIcon(pm));
                thumbBtn->setIconSize(QSize(72, 72));
            } else {
                thumbBtn->setIcon(makeIcon(Icon::Image, t.muted, 24));
                thumbBtn->setIconSize(QSize(24, 24));
            }
            connect(thumbBtn, &QToolButton::clicked, this, [this, item]() {
                if (!item.path.isEmpty()) {
                    ImageViewer::open({item.path}, 0, item.name, window());
                } else if (!item.image.isNull()) {
                    ImageViewer::openImage(item.image, item.name, window());
                }
            });

            auto* removeBtn = new QToolButton(card);
            removeBtn->setGeometry(62, 0, 18, 18);
            removeBtn->setText(QStringLiteral("✕"));
            removeBtn->setToolTip(QStringLiteral("移出待发送列表"));
            removeBtn->setCursor(Qt::PointingHandCursor);
            removeBtn->setStyleSheet(QStringLiteral(
                "QToolButton { border:none; border-radius:9px; background:rgba(29,29,31,0.78);"
                " color:#FFFFFF; font-size:10px; font-weight:600; padding:0; }"
                "QToolButton:hover { background:#D70015; }"));
            connect(removeBtn, &QToolButton::clicked, this, [this, i]() {
                if (i >= 0 && i < stagedItems_.size()) {
                    stagedItems_.removeAt(i);
                    rebuildStagedTray();
                    emit stagedChanged();
                }
            });
            removeBtn->raise();

            stagedLayout_->addWidget(card);
        } else {
            auto* card = new QWidget(stagedContainer_);
            card->setObjectName(QStringLiteral("StagedFileCard"));
            card->setFixedSize(196, 70);
            card->setToolTip(item.path.isEmpty() ? item.name : item.path);

            auto* h = new QHBoxLayout(card);
            h->setContentsMargins(10, 8, 22, 8);
            h->setSpacing(9);

            auto* badge = new QLabel(card);
            badge->setFixedSize(34, 40);
            badge->setPixmap(renderFileBadge(item.name, 34, 40));
            h->addWidget(badge);

            auto* info = new QVBoxLayout();
            info->setSpacing(2);
            auto* nameLbl = new QLabel(card);
            const QFontMetrics fm(nameLbl->font());
            nameLbl->setText(fm.elidedText(item.name, Qt::ElideMiddle, 108));
            nameLbl->setStyleSheet(
                QStringLiteral("font-size:12px; font-weight:600; color:%1;").arg(t.text.name()));
            info->addWidget(nameLbl);

            auto* sizeLbl = new QLabel(
                QLocale().formattedDataSize(item.size, 1, QLocale::DataSizeTraditionalFormat),
                card);
            sizeLbl->setStyleSheet(QStringLiteral("font-size:11px; color:%1;").arg(t.subText.name()));
            info->addWidget(sizeLbl);
            h->addLayout(info, 1);

            auto* removeBtn = new QToolButton(card);
            removeBtn->setGeometry(162, 4, 18, 18);
            removeBtn->setText(QStringLiteral("✕"));
            removeBtn->setToolTip(QStringLiteral("移出待发送列表"));
            removeBtn->setCursor(Qt::PointingHandCursor);
            removeBtn->setStyleSheet(QStringLiteral(
                "QToolButton { border:none; border-radius:9px; background:transparent;"
                " color:%1; font-size:11px; padding:0; }"
                "QToolButton:hover { background:#FCEBEC; color:#D70015; }")
                                         .arg(t.muted.name()));
            connect(removeBtn, &QToolButton::clicked, this, [this, i]() {
                if (i >= 0 && i < stagedItems_.size()) {
                    stagedItems_.removeAt(i);
                    rebuildStagedTray();
                    emit stagedChanged();
                }
            });
            removeBtn->raise();

            stagedLayout_->addWidget(card);
        }
    }
    stagedLayout_->addStretch(1);

    const bool hasStaged = !stagedItems_.isEmpty();
    stagedScroll_->setVisible(hasStaged);
    stagedSummary_->setVisible(hasStaged);
    clearStagedBtn_->setVisible(hasStaged);
    if (hasStaged) {
        stagedSummary_->setText(
            QStringLiteral("待发送 %1 项 · %2")
                .arg(stagedItems_.size())
                .arg(QLocale().formattedDataSize(totalBytes, 1, QLocale::DataSizeTraditionalFormat)));
    }
    updateHeight();
    updateSendButtonState();
}

void ChatInputPanel::updateSendButtonState() {
    const bool ready =
        enabled_ && (!edit_->toPlainText().trimmed().isEmpty() || !stagedItems_.isEmpty());
    sendBtn_->setEnabled(ready);
    if (sendBtn_->property("ready").toBool() != ready) {
        sendBtn_->setProperty("ready", ready);
        sendBtn_->style()->unpolish(sendBtn_);
        sendBtn_->style()->polish(sendBtn_);
    }
}

void ChatInputPanel::submit() {
    if (!enabled_) return;
    const QString text = edit_->toPlainText().trimmed();
    if (text.isEmpty() && stagedItems_.isEmpty()) return;

    const QVector<StagedItem> items = stagedItems_;
    const QString reply = replyUuid_;

    if (!text.isEmpty()) {
        emit sendText(text, reply);
        edit_->clear();
    }

    if (!items.isEmpty()) {
        stagedItems_.clear();
        rebuildStagedTray();
        emit stagedChanged();

        QStringList filePaths;
        for (const auto& item : items) {
            if (!item.path.isEmpty()) {
                filePaths << item.path;
            } else if (!item.image.isNull()) {
                emit sendImage(item.image);
            }
        }
        if (!filePaths.isEmpty()) {
            emit sendFiles(filePaths);
        }
    }

    clearReply();
    updateHeight();
    updateSendButtonState();
}

void ChatInputPanel::updateHeight() {
    const bool hasStaged = stagedScroll_ && stagedScroll_->isVisible();
    const int minEditH = 58;
    int minPanelH = 16 + 26 + minEditH + 8 + 38;
    if (replyBanner_->isVisible()) minPanelH += 28 + 6;
    if (hasStaged) minPanelH += stagedScroll_->height() + 6;
    setMinimumHeight(minPanelH);
    if (auto* sp = qobject_cast<QSplitter*>(parentWidget())) {
        QList<int> sizes = sp->sizes();
        if (sizes.size() == 2 && sizes[1] < minPanelH) {
            const int delta = minPanelH - sizes[1];
            sizes[0] = qMax(140, sizes[0] - delta);
            sizes[1] = minPanelH;
            sp->setSizes(sizes);
        }
    }
}

void ChatInputPanel::positionEmojiPanel() {}

// ---------- MessageListView ----------

MessageListView::MessageListView(QWidget* parent) : QListView(parent) {
    setObjectName(QStringLiteral("MessageList"));
    setAcceptDrops(true);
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
    auto refreshScrollBtn = [this]() {
        const auto& t = ThemeManager::instance().theme();
        scrollBtn_->setStyleSheet(
            QStringLiteral("QToolButton { background: %1; border: 1px solid %2; border-radius: 17px; }"
                           "QToolButton:hover { background: %3; }")
                .arg(t.cardBg.name(), t.border.name(), t.hoverBg.name()));
        scrollBtn_->setIcon(makeIcon(Icon::ArrowDown, t.subText, 18));
    };
    refreshScrollBtn();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, refreshScrollBtn);
    scrollBtn_->hide();
    connect(scrollBtn_, &QToolButton::clicked, this, [this]() { scrollToBottom(true); });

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
    highlightTimer_ = new QTimer(this);
    highlightTimer_->setSingleShot(true);
    highlightTimer_->setInterval(1800);
    connect(highlightTimer_, &QTimer::timeout, this, [this]() {
        if (delegate_) delegate_->highlightUuid.clear();
        viewport()->update();
    });
}

void MessageListView::setConversation(const QString& convId, bool group) {
    convId_ = convId;
    group_ = group;
    delegate_->showSenderName = group;
    delegate_->highlightUuid.clear();
    if (highlightTimer_) highlightTimer_->stop();
    model_->clear();
    scrollBtn_->hide();
    verticalScrollBar()->setValue(0);
}

void MessageListView::scrollToMessage(const QString& uuid) {
    const int idx = model_->indexOfUuid(uuid);
    if (idx < 0) return;
    const QModelIndex mi = model_->index(idx);
    delegate_->highlightUuid = uuid;
    setCurrentIndex(mi);
    doItemsLayout();
    scrollTo(mi, QAbstractItemView::PositionAtCenter);
    viewport()->update();
    if (highlightTimer_) highlightTimer_->start();

    QTimer::singleShot(30, this, [this, uuid]() {
        const int row = model_->indexOfUuid(uuid);
        if (row < 0) return;
        const QModelIndex idx2 = model_->index(row);
        scrollTo(idx2, QAbstractItemView::PositionAtCenter);
        setCurrentIndex(idx2);
        scrollBtn_->setVisible(!isNearBottom());
        if (scrollBtn_->isVisible()) scrollBtn_->raise();
        viewport()->update();
    });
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
    const int oldH = e->oldSize().height();
    const int newH = e->size().height();
    auto* sb = verticalScrollBar();
    const int oldVal = sb->value();
    const bool atBottom = (sb->maximum() - oldVal) <= 12;
    QListView::resizeEvent(e);
    scrollBtn_->move(width() - 52, height() - 52);
    if (oldH > 0 && newH > 0 && oldH != newH) {
        const int target = atBottom ? sb->maximum()
                                    : qBound(0, oldVal + (oldH - newH), sb->maximum());
        sb->setValue(target);
        if (sb->value() >= sb->maximum() - 40) scrollBtn_->hide();
    }
}

void MessageListView::contextMenuEvent(QContextMenuEvent* e) {
    const QModelIndex idx = indexAt(e->pos());
    if (idx.isValid()) emit contextMenuRequested(e->globalPos(), idx);
}

void MessageListView::mouseReleaseEvent(QMouseEvent* e) {
    QListView::mouseReleaseEvent(e);
}

void MessageListView::wheelEvent(QWheelEvent* e) {
    QListView::wheelEvent(e);
    if (!isNearBottom()) {
        scrollBtn_->show();
        scrollBtn_->raise();
    }
}

void MessageListView::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls() || e->mimeData()->hasImage()) {
        e->acceptProposedAction();
        return;
    }
    QListView::dragEnterEvent(e);
}

void MessageListView::dragMoveEvent(QDragMoveEvent* e) {
    if (e->mimeData()->hasUrls() || e->mimeData()->hasImage()) {
        e->acceptProposedAction();
        return;
    }
    QListView::dragMoveEvent(e);
}

void MessageListView::dropEvent(QDropEvent* e) {
    if (e->mimeData()->hasUrls()) {
        QStringList paths;
        for (const auto& u : e->mimeData()->urls()) {
            if (u.isLocalFile()) paths << u.toLocalFile();
        }
        if (!paths.isEmpty()) {
            emit filesDropped(paths);
            e->acceptProposedAction();
            return;
        }
    }
    if (e->mimeData()->hasImage()) {
        const QImage img = qvariant_cast<QImage>(e->mimeData()->imageData());
        if (!img.isNull()) {
            emit imageDropped(img);
            e->acceptProposedAction();
            return;
        }
    }
    QListView::dropEvent(e);
}

// ---------- ChatPanel ----------

ChatPanel::ChatPanel(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("ChatPanel"));
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    stack_ = new QStackedWidget(this);

    emptyPage_ = new QWidget(stack_);
    auto* ev = new QVBoxLayout(emptyPage_);
    ev->setAlignment(Qt::AlignCenter);
    ev->setSpacing(10);
    auto* logo = new QLabel(emptyPage_);
    QPixmap emptyPm(72, 72);
    emptyPm.fill(Qt::transparent);
    {
        QPainter lp(&emptyPm);
        lp.setOpacity(0.9);
        lp.drawPixmap(0, 0, appLogoPixmap(72, 2.0));
    }
    logo->setPixmap(emptyPm);
    logo->setAlignment(Qt::AlignCenter);
    ev->addWidget(logo);
    ev->addSpacing(6);
    auto* name = new QLabel(QStringLiteral("邻犀"), emptyPage_);
    name->setObjectName(QStringLiteral("EmptyTitle"));
    name->setAlignment(Qt::AlignCenter);
    ev->addWidget(name);
    auto* actionHint = new QLabel(QStringLiteral("选择一个会话开始聊天，或按 Ctrl+F 查找内容"), emptyPage_);
    actionHint->setObjectName(QStringLiteral("Hint"));
    actionHint->setAlignment(Qt::AlignCenter);
    ev->addWidget(actionHint);
    stack_->addWidget(emptyPage_);

    chatPage_ = new QWidget(stack_);
    auto* cv = new QVBoxLayout(chatPage_);
    cv->setContentsMargins(0, 0, 0, 0);
    cv->setSpacing(0);
    title_ = new ChatTitleBar(chatPage_);
    splitter_ = new QSplitter(Qt::Vertical, chatPage_);
    splitter_->setObjectName(QStringLiteral("ChatSplitter"));
    splitter_->setHandleWidth(2);
    splitter_->setChildrenCollapsible(false);
    list_ = new MessageListView(splitter_);
    list_->setMinimumHeight(140);
    input_ = new ChatInputPanel(splitter_);
    splitter_->addWidget(list_);
    splitter_->addWidget(input_);
    splitter_->setStretchFactor(0, 1);
    splitter_->setStretchFactor(1, 0);
    splitter_->setSizes({1000, 188});
    if (auto* h = splitter_->handle(1)) h->setCursor(Qt::SplitVCursor);
    cv->addWidget(title_);
    cv->addWidget(splitter_, 1);
    stack_->addWidget(chatPage_);

    root->addWidget(stack_);
    stack_->setCurrentWidget(emptyPage_);

    connect(title_, &ChatTitleBar::searchClicked, this, &ChatPanel::searchRequested);
    connect(title_, &ChatTitleBar::moreClicked, this, [this]() {
        if (!convId_.isEmpty()) emit infoRequested(convId_, group_);
    });

    connect(input_, &ChatInputPanel::sendText, this, [this](const QString& text, const QString& reply) {
        if (!convId_.isEmpty()) emit sendText(convId_, text, reply);
    });
    connect(input_, &ChatInputPanel::sendFiles, this, [this](const QStringList& paths) {
        if (convId_.isEmpty() || paths.isEmpty()) return;
        QStringList valid;
        for (const auto& p : paths) {
            if (QFileInfo::exists(p)) valid << p;
        }
        if (!valid.isEmpty()) emit sendFiles(convId_, valid);
    });
    connect(input_, &ChatInputPanel::pickFilesRequested, this, [this]() {
        if (!convId_.isEmpty()) emit pickFiles(convId_);
    });
    connect(input_, &ChatInputPanel::pickImageRequested, this, [this]() {
        if (!convId_.isEmpty()) emit pickImage(convId_);
    });
    connect(input_, &ChatInputPanel::sendImage, this, [this](const QImage& img) {
        if (!convId_.isEmpty()) emit sendImage(convId_, img);
    });
    connect(input_, &ChatInputPanel::stagedChanged, this, [this]() {
        if (convId_.isEmpty()) return;
        const auto items = input_->stagedItems();
        if (items.isEmpty()) stagedByConv_.remove(convId_);
        else stagedByConv_.insert(convId_, items);
    });
    connect(input_, &ChatInputPanel::screenshotRequested, this, &ChatPanel::screenshotRequested);
    connect(input_, &ChatInputPanel::historyRequested, this, &ChatPanel::historyRequested);

    connect(list_, &MessageListView::filesDropped, this, [this](const QStringList& paths) {
        if (!convId_.isEmpty()) input_->stageFiles(paths);
    });
    connect(list_, &MessageListView::imageDropped, this, [this](const QImage& img) {
        if (!convId_.isEmpty()) input_->stageImage(img);
    });
    connect(list_, &MessageListView::loadMoreRequested, this, &ChatPanel::loadMore);
    connect(list_, &MessageListView::messageAction, this,
            [this](const ipc::Message& msg, MsgAction a) {
                if (a == MsgAction::Reply) {
                    setReplyTarget(msg);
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
    const QString nextId = QString::fromStdString(conv.conv_id);
    if (!convId_.isEmpty() && convId_ != nextId) {
        const auto prevStaged = input_->stagedItems();
        if (prevStaged.isEmpty()) stagedByConv_.remove(convId_);
        else stagedByConv_.insert(convId_, prevStaged);
    }
    convId_ = nextId;
    group_ = group;
    stack_->setCurrentWidget(chatPage_);
    QString title = QString::fromStdString(conv.title);
    if (title.isEmpty()) title = QString::fromStdString(conv.peer_id);
    if (title.isEmpty()) title = convId_;
    if (group && !conv.member_ids.empty()) {
        title = QStringLiteral("%1 (%2)").arg(title).arg(conv.member_ids.size());
    }
    title_->setConversation(title, QString(), group);
    input_->setEnabledForChat(true);
    input_->setDraft(QString::fromStdString(conv.draft));
    input_->setStagedItems(stagedByConv_.value(convId_));
    list_->setConversation(convId_, group);
    input_->focusInput();
    emit markRead(convId_);
}

void ChatPanel::clearConversation() {
    if (!convId_.isEmpty()) stagedByConv_.remove(convId_);
    convId_.clear();
    input_->clearStagedFiles();
    stack_->setCurrentWidget(emptyPage_);
}

void ChatPanel::stageFiles(const QStringList& paths) {
    if (convId_.isEmpty()) return;
    input_->stageFiles(paths);
}

void ChatPanel::stageImage(const QImage& image, const QString& label) {
    if (convId_.isEmpty()) return;
    input_->stageImage(image, label);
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
    if (group && !conv.member_ids.empty()) {
        title = QStringLiteral("%1 (%2)").arg(title).arg(conv.member_ids.size());
    }
    title_->setConversation(title, QString(), group);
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
        else if (state == QStringLiteral("Failed"))
            m.attachment.transfer_state = "failed";
        else if (state == QStringLiteral("Preparing"))
            m.attachment.transfer_state = "preparing";
        else if (state == QStringLiteral("Active"))
            m.attachment.transfer_state = "active";
        else if (state == QStringLiteral("Pending"))
            m.attachment.transfer_state = "pending";
        else if (state == QStringLiteral("Paused"))
            m.attachment.transfer_state = "paused";
        else if (state == QStringLiteral("Cancelled"))
            m.attachment.transfer_state = "cancelled";
        model->updateMessage(m);
    }
}

void ChatPanel::scrollToMessage(const QString& uuid) {
    list_->scrollToMessage(uuid);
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
