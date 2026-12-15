#include "ui_common.hpp"

#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QCryptographicHash>
#include <QDialog>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmapCache>
#include <QPlainTextEdit>
#include <QPolygonF>
#include <QPushButton>
#include <QRegularExpression>
#include <QStringList>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <QtMath>
#include <cmath>

namespace lanwechat::ui {

Theme Theme::light() {
    Theme t;
    t.name = QStringLiteral("light");
    t.windowBg = QColor("#F5F5F5");
    t.sidebarBg = QColor("#EDEDED");
    t.sidebarHover = QColor("#E2E2E2");
    t.sidebarActive = QColor("#E2E2E2");
    t.panelBg = QColor("#F7F7F7");
    t.chatBg = QColor("#F5F5F5");
    t.inputBg = QColor("#F5F5F5");
    t.searchBg = QColor("#EAEAEA");
    t.hoverBg = QColor("#EFEFEF");
    t.selectedBg = QColor("#E1E1E1");
    t.text = QColor("#111111");
    t.subText = QColor("#4A4A4A");
    t.muted = QColor("#666666");
    t.controlBorder = QColor("#B8B8B8");
    t.accent = QColor("#07C160");
    t.accentHover = QColor("#06AD56");
    t.accentSoft = QColor("#E6F7EE");
    t.border = QColor("#E5E5E5");
    t.divider = QColor("#E7E7E7");
    t.danger = QColor("#FA5151");
    t.badge = QColor("#FA5151");
    t.bubbleMine = QColor("#95EC69");
    t.bubbleOther = QColor("#FFFFFF");
    t.bubbleTextMine = QColor("#111111");
    t.bubbleTextOther = QColor("#111111");
    t.cardBg = QColor("#FFFFFF");
    return t;
}

Theme Theme::darkTheme() {
    Theme t;
    t.name = QStringLiteral("dark");
    t.dark = true;
    t.windowBg = QColor("#191919");
    t.sidebarBg = QColor("#232323");
    t.sidebarHover = QColor("#2F2F2F");
    t.sidebarActive = QColor("#2F2F2F");
    t.panelBg = QColor("#1E1E1E");
    t.chatBg = QColor("#191919");
    t.inputBg = QColor("#191919");
    t.searchBg = QColor("#2A2A2A");
    t.hoverBg = QColor("#272727");
    t.selectedBg = QColor("#333333");
    t.text = QColor("#E5E5E5");
    t.subText = QColor("#C7C7C7");
    t.muted = QColor("#9A9A9A");
    t.controlBorder = QColor("#4A4A4A");
    t.accent = QColor("#07C160");
    t.accentHover = QColor("#06AD56");
    t.accentSoft = QColor("#143624");
    t.border = QColor("#2C2C2C");
    t.divider = QColor("#282828");
    t.danger = QColor("#FA5151");
    t.badge = QColor("#FA5151");
    t.bubbleMine = QColor("#2B8D52");
    t.bubbleOther = QColor("#2C2C2C");
    t.bubbleTextMine = QColor("#FFFFFF");
    t.bubbleTextOther = QColor("#E5E5E5");
    t.cardBg = QColor("#252525");
    return t;
}

ThemeManager& ThemeManager::instance() {
    static ThemeManager mgr;
    return mgr;
}

ThemeManager::ThemeManager() : theme_(Theme::light()) {}

void ThemeManager::setTheme(const QString& name) {
    Theme next = (name == QStringLiteral("dark")) ? Theme::darkTheme() : Theme::light();
    if (next.name == theme_.name) return;
    theme_ = next;
    emit themeChanged();
}

void ThemeManager::toggle() { setTheme(theme_.dark ? QStringLiteral("light") : QStringLiteral("dark")); }

static QString checkmarkPngPath() {
    static QString cached;
    // Keep the pixmap at the indicator's logical size (16x16): Qt's style
    // sheet draws `image` unscaled from the top-left, so a larger bitmap gets
    // clipped and the check mark disappears entirely.
    const QString path = QDir::tempPath() + QStringLiteral("/lanwechat_check_v2.png");
    if (!cached.isEmpty() && QFileInfo::exists(path)) return cached;
    QPixmap pm(16, 16);
    pm.fill(Qt::transparent);
    {
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        QPen pen(Qt::white, 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(pen);
        QPolygonF check;
        check << QPointF(3.2, 8.3) << QPointF(6.6, 11.6) << QPointF(12.8, 4.6);
        p.drawPolyline(check);
    }
    pm.save(path, "PNG");
    cached = QDir::fromNativeSeparators(path);
    return cached;
}

static QString comboArrowPngUrl(const QColor& color) {
    const QString key = color.name(QColor::HexRgb).mid(1);
    static QHash<QString, QString> cache;
    const QString path =
        QDir::tempPath() + QStringLiteral("/lanwechat_arrow_%1_v2.png").arg(key);
    if (cache.contains(key) && QFileInfo::exists(path)) return cache.value(key);
    // Matches QComboBox::down-arrow { width: 10px; height: 10px; }.
    QPixmap pm(10, 10);
    pm.fill(Qt::transparent);
    {
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        QPen pen(color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(pen);
        QPolygonF arrow;
        arrow << QPointF(2.2, 3.6) << QPointF(5.0, 6.4) << QPointF(7.8, 3.6);
        p.drawPolyline(arrow);
    }
    pm.save(path, "PNG");
    const QString url = QDir::fromNativeSeparators(path);
    cache.insert(key, url);
    return url;
}

QString appStyleSheet(const Theme& t) {
    const QString checkUrl = checkmarkPngPath();
    const QString arrowUrl = comboArrowPngUrl(t.subText);
    return QStringLiteral(R"(
QWidget { color: %1; font-family: "Microsoft YaHei UI", "PingFang SC", "Noto Sans CJK SC", "Microsoft YaHei", "Segoe UI", sans-serif; font-size: 13px; }
QWidget#Root { background: %2; border-radius: 10px; }
QWidget#LoginCard { background: %7; border: 1px solid %5; border-radius: 14px; }
QWidget#NavBar { background: %3; border-right: 1px solid %22; }
QWidget#SessionPanel { background: %4; border: none; border-right: 1px solid %22; }
QWidget#ChatPanel { background: %6; }
QWidget#ChatTitleBar { background: %6; border: none; border-bottom: 1px solid %22; }
QWidget#InputPanel { background: %6; border: none; }
QFrame#ComposerBox { background: %7; border: 1px solid %5; border-radius: 8px; }
QFrame#TransferBanner { background: %7; border-top: 1px solid %22; }
QSplitter#ChatSplitter::handle { background: %6; border-top: 1px solid %22; }
QSplitter#ChatSplitter::handle:hover { border-top: 1px solid %9; }
QWidget#StagedTray { background: transparent; border: none; }
QWidget#StagedFileCard { background: %7; border: 1px solid %5; border-radius: 6px; }
QWidget#SearchHeader { background: %4; }
QWidget#SettingsPage, QWidget#SettingsScrollContent, QWidget#FilesPage, QWidget#ContactsPage { background: %6; }
QWidget#SettingsPage QScrollArea, QWidget#SettingsPage QScrollArea > QWidget { background: transparent; border: none; }
QWidget#SettingsCard, QWidget#FileCard, QWidget#ContactCard { background: %7; border: 1px solid %5; border-radius: 10px; }
QWidget#ReplyBanner { background: %10; border-left: 3px solid %9; border-radius: 6px; }
QWidget#Toast { background: rgba(0,0,0,0.82); border-radius: 8px; }

QLineEdit, QTextEdit, QPlainTextEdit { background: transparent; border: none; selection-background-color: %9; selection-color: white; placeholder-text-color: %21; }
QLineEdit#SearchBox { background: %10; border: 1px solid transparent; border-radius: 6px; padding: 5px 10px 5px 28px; color: %1; font-size: 12px; }
QLineEdit#SearchBox:focus { background: %7; border: 1px solid %9; }
QLineEdit#FormInput { background: %10; border: 1px solid %5; border-radius: 6px; padding: 8px 12px; }
QLineEdit#FormInput:focus { border: 1px solid %9; }
QTextEdit#ChatInput { background: transparent; border: none; padding: 2px 0px; color: %1; font-size: 14px; }
QTextEdit#ChatInput:focus { background: transparent; border: none; }

QPushButton#Primary { background: %9; color: white; border: none; border-radius: 6px; padding: 8px 20px; font-size: 13px; font-weight: 600; }
QPushButton#Primary:hover { background: %12; }
QPushButton#Primary:disabled { background: %10; color: %21; border: 1px solid %5; }
QPushButton#Primary:pressed { padding-top: 9px; padding-bottom: 7px; }
QPushButton#SendBtn { background: %10; color: %21; border: none; border-radius: 6px; font-size: 13px; font-weight: 500; }
QPushButton#SendBtn[ready="true"] { background: %9; color: #FFFFFF; font-weight: 600; }
QPushButton#SendBtn[ready="true"]:hover { background: %12; }
QPushButton#SendBtn[ready="true"]:pressed { padding-top: 1px; }
QPushButton#Ghost { background: transparent; color: %1; border: 1px solid %5; border-radius: 6px; padding: 6px 14px; }
QPushButton#Ghost:hover { background: %11; }
QPushButton#FilterTab { background: transparent; color: %21; border: none; border-radius: 6px; padding: 5px 12px; font-size: 12px; font-weight: 500; }
QPushButton#FilterTab:hover { background: %11; color: %1; }
QPushButton#FilterTab:checked { background: %8; color: %9; font-weight: 600; }
QPushButton#Danger { background: transparent; color: %15; border: 1px solid %15; border-radius: 6px; padding: 6px 14px; }
QPushButton#Danger:hover { background: rgba(250,81,81,0.12); }
QPushButton#Link { background: transparent; border: none; color: %16; padding: 2px 4px; }
QPushButton#Link:hover { text-decoration: underline; }
QFrame#ThemeTrack, QWidget#ThemeTrack { background: %10; border: 1px solid %5; border-radius: 8px; }
QPushButton#ThemeSegBtn { background: transparent; color: %21; border: none; border-radius: 5px; padding: 5px 18px; font-size: 13px; font-weight: 500; }
QPushButton#ThemeSegBtn:hover { color: %1; }
QPushButton#ThemeSegBtn:checked { background: %7; color: %1; border: 1px solid %5; font-weight: 600; }

QToolButton { background: transparent; border: none; border-radius: 6px; padding: 4px; }
QToolButton:hover { background: %11; }
QToolButton:pressed { background: %17; }
QToolButton#NavButton { border-radius: 8px; padding: 6px; }
QToolButton#NavButton:hover { background: %18; }
QToolButton#NavButton:checked { background: %19; }
QToolButton#TitleButton { border-radius: 6px; padding: 0px; }
QToolButton#TitleButton:hover { background: %11; }
QToolButton#WinCtrlBtn { border-radius: 0px; padding: 0px; background: transparent; }
QToolButton#WinCtrlBtn:hover { background: rgba(128,128,128,0.15); }
QToolButton#WinCloseBtn { border-radius: 0px; padding: 0px; background: transparent; }
QToolButton#WinCloseBtn:hover { background: #E81123; }
QToolButton#CloseButton:hover { background: #E81123; }
QToolButton#SessionPlus { background: %10; border: none; border-radius: 6px; padding: 0px; }
QToolButton#SessionPlus:hover { background: %17; }
QToolButton#AvatarPresetBtn { background: %10; border: 2px solid transparent; border-radius: 10px; padding: 2px; }
QToolButton#AvatarPresetBtn:hover { border-color: %25; background: %11; }
QToolButton#AvatarPresetBtn:checked { border-color: %9; background: %8; }

QListView { background: transparent; border: none; outline: none; }
QListView#SessionList::item { border: none; }
QListView#MessageList { background: %6; }
QScrollBar:vertical { background: transparent; width: 8px; margin: 2px 2px 2px 0; }
QScrollBar::handle:vertical { background: %20; min-height: 32px; border-radius: 4px; }
QScrollBar::handle:vertical:hover { background: %25; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: none; }
QScrollBar:horizontal { height: 6px; background: transparent; }
QScrollBar::handle:horizontal { background: %20; border-radius: 3px; }

QMenu { background: %7; border: 1px solid %5; border-radius: 8px; padding: 6px; min-width: 164px; }
QMenu::item { padding: 8px 18px; border-radius: 6px; color: %1; font-size: 13px; }
QMenu::item:selected { background: %9; color: #FFFFFF; }
QMenu::item:disabled { color: %21; background: transparent; }
QMenu::separator { height: 1px; background: %5; margin: 5px 8px; }
QMenu::indicator { width: 14px; height: 14px; margin-left: 8px; border: 1.5px solid %25; border-radius: 3px; background: transparent; }
QMenu::indicator:checked { background: %9; border-color: %9; image: url("%23"); }

QCheckBox { spacing: 8px; }
QCheckBox::indicator, QAbstractItemView::indicator { width: 16px; height: 16px; border: 1.5px solid %25; border-radius: 4px; background: transparent; }
QCheckBox::indicator:hover, QAbstractItemView::indicator:hover { border-color: %9; }
QCheckBox::indicator:checked, QAbstractItemView::indicator:checked { background: %9; border-color: %9; image: url("%23"); }
QComboBox { combobox-popup: 0; background: %10; color: %1; border: 1px solid %5; border-radius: 6px; padding: 6px 28px 6px 10px; min-height: 18px; }
QComboBox:hover { border-color: %25; }
QComboBox:focus { border: 1px solid %9; }
QComboBox::drop-down { border: none; width: 24px; background: transparent; subcontrol-origin: padding; subcontrol-position: top right; }
QComboBox::down-arrow { image: url("%24"); width: 10px; height: 10px; }
QComboBox QAbstractItemView { background: %7; color: %1; border: 1px solid %5; border-radius: 8px; padding: 4px; selection-background-color: %9; selection-color: #FFFFFF; outline: none; }
QComboBox QAbstractItemView::item { padding: 6px 10px; border-radius: 5px; min-height: 22px; color: %1; }
QComboBox QAbstractItemView::item:hover { background: %11; }
QComboBoxPrivateContainer { background: %7; border: 1px solid %5; border-radius: 8px; }

QDialog { background: %4; }
QToolTip { background: %7; color: %1; border: 1px solid %5; padding: 5px 8px; border-radius: 6px; }
QProgressBar { background: %10; border: none; border-radius: 3px; height: 5px; text-align: center; }
QProgressBar::chunk { background: %9; border-radius: 3px; }
QLabel#PageTitle { font-size: 20px; font-weight: 500; }
QLabel#SectionTitle { font-size: 15px; font-weight: 600; }
QLabel#Hint { color: %21; font-size: 12px; }
QLabel#Sub { color: %21; font-size: 12px; }
)")
        .arg(t.text.name(), t.windowBg.name(), t.sidebarBg.name(), t.panelBg.name(),
             t.border.name(), t.chatBg.name(), t.cardBg.name(), t.accentSoft.name(),
             t.accent.name(), t.searchBg.name(), t.hoverBg.name(), t.accentHover.name(),
             t.border.name(), t.muted.name(), t.danger.name(), t.accent.name(),
             t.selectedBg.name(), t.sidebarHover.name(), t.sidebarActive.name(), t.border.name(),
             t.subText.name(), t.divider.name(), checkUrl, arrowUrl, t.controlBorder.name());
}

void applyAppPalette(const Theme& t) {
    QPalette p;
    p.setColor(QPalette::Window, t.windowBg);
    p.setColor(QPalette::WindowText, t.text);
    p.setColor(QPalette::Base, t.cardBg);
    p.setColor(QPalette::AlternateBase, t.searchBg);
    p.setColor(QPalette::ToolTipBase, t.cardBg);
    p.setColor(QPalette::ToolTipText, t.text);
    p.setColor(QPalette::Text, t.text);
    p.setColor(QPalette::Button, t.cardBg);
    p.setColor(QPalette::ButtonText, t.text);
    p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::Highlight, t.accent);
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Link, t.accent);
    p.setColor(QPalette::PlaceholderText, t.subText);
    p.setColor(QPalette::Mid, t.border);
    p.setColor(QPalette::Dark, t.border);
    p.setColor(QPalette::Light, t.cardBg);
    // Disabled group: keep readable contrast (used by disabled primary buttons).
    p.setColor(QPalette::Disabled, QPalette::ButtonText, t.subText);
    p.setColor(QPalette::Disabled, QPalette::Text, t.subText);
    p.setColor(QPalette::Disabled, QPalette::WindowText, t.subText);
    if (qApp) {
        qApp->setPalette(p);
    }
}

QString promptText(QWidget* parent, const QString& title, const QString& label,
                   const QString& initial, bool* ok, bool password) {
    if (ok) *ok = false;
    QDialog dlg(parent);
    dlg.setWindowTitle(title);
    dlg.setMinimumWidth(330);
    auto* lay = new QVBoxLayout(&dlg);
    lay->setContentsMargins(22, 18, 22, 16);
    lay->setSpacing(10);
    auto* lbl = new QLabel(label, &dlg);
    lay->addWidget(lbl);
    auto* edit = new QLineEdit(&dlg);
    edit->setObjectName(QStringLiteral("FormInput"));
    edit->setText(initial);
    edit->setMinimumHeight(34);
    if (password) edit->setEchoMode(QLineEdit::Password);
    lay->addWidget(edit);
    auto* row = new QHBoxLayout();
    row->addStretch(1);
    auto* cancelBtn = new QPushButton(QStringLiteral("取消"), &dlg);
    cancelBtn->setObjectName(QStringLiteral("Ghost"));
    auto* okBtn = new QPushButton(QStringLiteral("确定"), &dlg);
    okBtn->setObjectName(QStringLiteral("Primary"));
    okBtn->setDefault(true);
    row->addWidget(cancelBtn);
    row->addWidget(okBtn);
    lay->addLayout(row);
    QObject::connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    QObject::connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    QObject::connect(edit, &QLineEdit::returnPressed, &dlg, &QDialog::accept);
    edit->setFocus();
    edit->selectAll();
    if (dlg.exec() == QDialog::Accepted) {
        if (ok) *ok = true;
        return edit->text();
    }
    return {};
}

QString promptMultiLineText(QWidget* parent, const QString& title, const QString& label,
                            const QString& initial, bool* ok) {
    if (ok) *ok = false;
    QDialog dlg(parent);
    dlg.setWindowTitle(title);
    dlg.resize(380, 230);
    auto* lay = new QVBoxLayout(&dlg);
    lay->setContentsMargins(22, 18, 22, 16);
    lay->setSpacing(10);
    lay->addWidget(new QLabel(label, &dlg));
    auto* edit = new QPlainTextEdit(&dlg);
    edit->setPlainText(initial);
    lay->addWidget(edit, 1);
    auto* row = new QHBoxLayout();
    row->addStretch(1);
    auto* cancelBtn = new QPushButton(QStringLiteral("取消"), &dlg);
    cancelBtn->setObjectName(QStringLiteral("Ghost"));
    auto* okBtn = new QPushButton(QStringLiteral("确定"), &dlg);
    okBtn->setObjectName(QStringLiteral("Primary"));
    okBtn->setDefault(true);
    row->addWidget(cancelBtn);
    row->addWidget(okBtn);
    lay->addLayout(row);
    QObject::connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    QObject::connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    edit->setFocus();
    if (dlg.exec() == QDialog::Accepted) {
        if (ok) *ok = true;
        return edit->toPlainText();
    }
    return {};
}

bool confirmDialog(QWidget* parent, const QString& title, const QString& text,
                   const QString& confirmText) {
    QDialog dlg(parent);
    dlg.setWindowTitle(title);
    dlg.setMinimumWidth(320);
    auto* lay = new QVBoxLayout(&dlg);
    lay->setContentsMargins(22, 18, 22, 16);
    lay->setSpacing(12);
    auto* lbl = new QLabel(text, &dlg);
    lbl->setWordWrap(true);
    lay->addWidget(lbl);
    auto* row = new QHBoxLayout();
    row->addStretch(1);
    auto* cancelBtn = new QPushButton(QStringLiteral("取消"), &dlg);
    cancelBtn->setObjectName(QStringLiteral("Ghost"));
    auto* okBtn = new QPushButton(confirmText, &dlg);
    okBtn->setObjectName(QStringLiteral("Primary"));
    okBtn->setDefault(true);
    row->addWidget(cancelBtn);
    row->addWidget(okBtn);
    lay->addLayout(row);
    QObject::connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    QObject::connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    return dlg.exec() == QDialog::Accepted;
}

void preparePopupMenu(QMenu* menu) {
    if (!menu) return;
    menu->setWindowFlags(menu->windowFlags() | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    menu->setAttribute(Qt::WA_TranslucentBackground, true);
}

QAction* addDangerMenuAction(QMenu* menu, const QString& text) {
    if (!menu) return nullptr;
    auto* wa = new QWidgetAction(menu);
    auto* btn = new QPushButton(text, menu);
    btn->setFlat(true);
    btn->setCursor(Qt::PointingHandCursor);
    const auto& t = ThemeManager::instance().theme();
    btn->setStyleSheet(QStringLiteral(
        "QPushButton { text-align: left; background: transparent; border: none; "
        "border-radius: 6px; padding: 8px 18px; color: %1; font-size: 13px; font-weight: 400; }"
        "QPushButton:hover { background: %1; color: #FFFFFF; }")
                           .arg(t.danger.name()));
    wa->setDefaultWidget(btn);
    QObject::connect(btn, &QPushButton::clicked, menu, [wa, menu]() {
        wa->trigger();
        menu->close();
    });
    menu->addAction(wa);
    return wa;
}

static void drawIconShape(QPainter& p, Icon icon, const QColor& c) {
    QPen pen(c, 1.55, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    switch (icon) {
        case Icon::Chat: {
            QPainterPath path;
            path.moveTo(7.2, 4.2);
            path.lineTo(16.8, 4.2);
            path.quadTo(20.6, 4.2, 20.6, 8.0);
            path.lineTo(20.6, 13.4);
            path.quadTo(20.6, 17.2, 16.8, 17.2);
            path.lineTo(11.4, 17.2);
            path.lineTo(7.4, 20.3);
            path.quadTo(6.6, 20.8, 6.7, 19.7);
            path.lineTo(7.0, 17.2);
            path.quadTo(3.4, 17.0, 3.4, 13.4);
            path.lineTo(3.4, 8.0);
            path.quadTo(3.4, 4.2, 7.2, 4.2);
            path.closeSubpath();
            p.drawPath(path);
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            for (int i = 0; i < 3; ++i)
                p.drawEllipse(QPointF(8.3 + i * 3.7, 10.7), 1.0, 1.0);
            break;
        }
        case Icon::Contacts: {
            p.drawEllipse(QPointF(9.5, 8.0), 3.1, 3.1);
            QPainterPath body;
            body.moveTo(3.6, 19.5);
            body.cubicTo(3.6, 14.8, 15.4, 14.8, 15.4, 19.5);
            p.drawPath(body);
            p.drawEllipse(QPointF(16.4, 9.2), 2.3, 2.3);
            QPainterPath b2;
            b2.moveTo(15.2, 14.4);
            b2.cubicTo(18.8, 14.4, 20.8, 16.5, 20.8, 19.5);
            p.drawPath(b2);
            break;
        }
        case Icon::Folder: {
            QPainterPath path;
            path.moveTo(3.2, 6.8);
            path.quadTo(3.2, 5.2, 4.8, 5.2);
            path.lineTo(9.2, 5.2);
            path.quadTo(10.1, 5.2, 10.7, 6.0);
            path.lineTo(11.8, 7.5);
            path.lineTo(19.2, 7.5);
            path.quadTo(20.8, 7.5, 20.8, 9.1);
            path.lineTo(20.8, 17.6);
            path.quadTo(20.8, 19.2, 19.2, 19.2);
            path.lineTo(4.8, 19.2);
            path.quadTo(3.2, 19.2, 3.2, 17.6);
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case Icon::Settings: {
            p.drawEllipse(QPointF(12.0, 12.0), 2.9, 2.9);
            QPainterPath gear;
            const int teeth = 8;
            const double rOut = 8.9;
            const double rIn = 6.9;
            const double step = (2.0 * M_PI) / teeth;
            for (int i = 0; i < teeth; ++i) {
                const double a0 = i * step - 0.19;
                const double a1 = i * step + 0.19;
                const double a2 = (i + 0.5) * step - 0.18;
                const double a3 = (i + 0.5) * step + 0.18;
                const QPointF p0(12 + std::cos(a0) * rOut, 12 + std::sin(a0) * rOut);
                const QPointF p1(12 + std::cos(a1) * rOut, 12 + std::sin(a1) * rOut);
                const QPointF p2(12 + std::cos(a2) * rIn, 12 + std::sin(a2) * rIn);
                const QPointF p3(12 + std::cos(a3) * rIn, 12 + std::sin(a3) * rIn);
                if (i == 0) gear.moveTo(p0);
                else gear.lineTo(p0);
                gear.lineTo(p1);
                gear.lineTo(p2);
                gear.lineTo(p3);
            }
            gear.closeSubpath();
            p.drawPath(gear);
            break;
        }
        case Icon::Search: {
            p.drawEllipse(QPointF(10.6, 10.6), 5.9, 5.9);
            p.drawLine(QPointF(15.0, 15.0), QPointF(19.8, 19.8));
            break;
        }
        case Icon::Plus:
            p.drawLine(QPointF(12, 5.0), QPointF(12, 19.0));
            p.drawLine(QPointF(5.0, 12), QPointF(19.0, 12));
            break;
        case Icon::Minus:
            p.setPen(QPen(c, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawLine(QPointF(5.5, 12), QPointF(18.5, 12));
            break;
        case Icon::Close:
            p.setPen(QPen(c, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawLine(QPointF(6.2, 6.2), QPointF(17.8, 17.8));
            p.drawLine(QPointF(17.8, 6.2), QPointF(6.2, 17.8));
            break;
        case Icon::Maximize:
            p.setPen(QPen(c, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawRoundedRect(QRectF(6.0, 6.0, 12.0, 12.0), 1.6, 1.6);
            break;
        case Icon::Restore:
            p.setPen(QPen(c, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawRoundedRect(QRectF(5.6, 8.6, 9.6, 9.6), 1.4, 1.4);
            p.drawLine(QPointF(8.6, 8.4), QPointF(8.6, 5.8));
            p.drawLine(QPointF(8.6, 5.8), QPointF(18.2, 5.8));
            p.drawLine(QPointF(18.2, 5.8), QPointF(18.2, 15.4));
            p.drawLine(QPointF(15.4, 15.4), QPointF(18.2, 15.4));
            break;
        case Icon::Emoji: {
            p.drawEllipse(QPointF(12, 12), 8.5, 8.5);
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(9.1, 9.8), 1.05, 1.05);
            p.drawEllipse(QPointF(14.9, 9.8), 1.05, 1.05);
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            p.drawArc(QRectF(7.9, 9.9, 8.2, 7.0), 205 * 16, 130 * 16);
            break;
        }
        case Icon::Scissors: {
            p.drawEllipse(QPointF(7.2, 17.6), 2.3, 2.3);
            p.drawEllipse(QPointF(16.8, 17.6), 2.3, 2.3);
            p.drawLine(QPointF(8.7, 15.6), QPointF(17.6, 4.8));
            p.drawLine(QPointF(15.3, 15.6), QPointF(6.4, 4.8));
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(12.0, 11.6), 0.95, 0.95);
            break;
        }
        case Icon::FileSend: {
            QPainterPath path;
            path.moveTo(6.6, 3.6);
            path.lineTo(14.0, 3.6);
            path.lineTo(19.0, 8.6);
            path.lineTo(19.0, 18.8);
            path.quadTo(19.0, 20.4, 17.4, 20.4);
            path.lineTo(6.6, 20.4);
            path.quadTo(5.0, 20.4, 5.0, 18.8);
            path.lineTo(5.0, 5.2);
            path.quadTo(5.0, 3.6, 6.6, 3.6);
            path.closeSubpath();
            p.drawPath(path);
            p.drawLine(QPointF(14.0, 3.6), QPointF(14.0, 8.6));
            p.drawLine(QPointF(14.0, 8.6), QPointF(19.0, 8.6));
            p.drawLine(QPointF(8.2, 13.8), QPointF(15.6, 13.8));
            p.drawLine(QPointF(8.2, 16.9), QPointF(13.4, 16.9));
            break;
        }
        case Icon::More:
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            for (int i = 0; i < 3; ++i) p.drawEllipse(QPointF(6.4 + i * 5.6, 12), 1.45, 1.45);
            break;
        case Icon::Back:
            p.drawLine(QPointF(14.5, 5.2), QPointF(7.8, 12));
            p.drawLine(QPointF(7.8, 12), QPointF(14.5, 18.8));
            break;
        case Icon::Send: {
            QPainterPath path;
            path.moveTo(3.8, 11.6);
            path.lineTo(20.2, 4.2);
            path.lineTo(14.6, 19.8);
            path.lineTo(11.3, 13.1);
            path.closeSubpath();
            p.drawPath(path);
            p.drawLine(QPointF(11.3, 13.1), QPointF(20.2, 4.2));
            break;
        }
        case Icon::Image: {
            p.drawRoundedRect(QRectF(3.6, 4.6, 16.8, 14.8), 2.8, 2.8);
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(8.6, 9.2), 1.35, 1.35);
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            QPainterPath path;
            path.moveTo(5.2, 17.6);
            path.lineTo(10.0, 12.6);
            path.lineTo(13.4, 15.8);
            path.lineTo(16.2, 13.0);
            path.lineTo(18.9, 16.8);
            p.drawPath(path);
            break;
        }
        case Icon::File: {
            QPainterPath path;
            path.moveTo(7.0, 3.6);
            path.lineTo(14.2, 3.6);
            path.lineTo(18.8, 8.2);
            path.lineTo(18.8, 18.8);
            path.quadTo(18.8, 20.4, 17.2, 20.4);
            path.lineTo(7.0, 20.4);
            path.quadTo(5.4, 20.4, 5.4, 18.8);
            path.lineTo(5.4, 5.2);
            path.quadTo(5.4, 3.6, 7.0, 3.6);
            path.closeSubpath();
            p.drawPath(path);
            p.drawLine(QPointF(14.2, 3.6), QPointF(14.2, 8.2));
            p.drawLine(QPointF(14.2, 8.2), QPointF(18.8, 8.2));
            break;
        }
        case Icon::Download:
            p.drawLine(QPointF(12, 4.2), QPointF(12, 15.0));
            p.drawLine(QPointF(7.6, 10.8), QPointF(12, 15.2));
            p.drawLine(QPointF(16.4, 10.8), QPointF(12, 15.2));
            p.drawLine(QPointF(4.8, 19.4), QPointF(19.2, 19.4));
            break;
        case Icon::Pause:
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(QRectF(7.2, 5.2, 3.1, 13.6), 1.3, 1.3);
            p.drawRoundedRect(QRectF(13.7, 5.2, 3.1, 13.6), 1.3, 1.3);
            break;
        case Icon::Play: {
            QPainterPath path;
            path.moveTo(7.8, 4.8);
            path.lineTo(18.8, 12.0);
            path.lineTo(7.8, 19.2);
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case Icon::Retry: {
            p.drawArc(QRectF(4.6, 4.6, 14.8, 14.8), 40 * 16, 280 * 16);
            QPainterPath path;
            path.moveTo(18.4, 4.2);
            path.lineTo(19.4, 9.6);
            path.lineTo(14.0, 9.0);
            p.drawPath(path);
            break;
        }
        case Icon::Trash:
            p.drawLine(QPointF(4.4, 6.6), QPointF(19.6, 6.6));
            p.drawLine(QPointF(9.2, 6.6), QPointF(9.2, 4.4));
            p.drawLine(QPointF(9.2, 4.4), QPointF(14.8, 4.4));
            p.drawLine(QPointF(14.8, 4.4), QPointF(14.8, 6.6));
            p.drawRoundedRect(QRectF(6.2, 6.6, 11.6, 13.6), 2.0, 2.0);
            p.drawLine(QPointF(10.0, 10.2), QPointF(10.0, 16.8));
            p.drawLine(QPointF(14.0, 10.2), QPointF(14.0, 16.8));
            break;
        case Icon::Reply: {
            QPainterPath path;
            path.moveTo(9, 5);
            path.lineTo(3.5, 10.2);
            path.lineTo(9, 15.4);
            p.drawPath(path);
            QPainterPath path2;
            path2.moveTo(3.5, 10.2);
            path2.cubicTo(14, 10.2, 19.5, 13, 20, 20);
            p.drawPath(path2);
            break;
        }
        case Icon::Pin: {
            QPainterPath path;
            path.moveTo(9, 3.8);
            path.lineTo(15, 3.8);
            path.lineTo(14.2, 9.2);
            path.lineTo(17.8, 13.0);
            path.lineTo(13, 13.0);
            path.lineTo(13, 20.2);
            path.lineTo(11, 20.2);
            path.lineTo(11, 13.0);
            path.lineTo(6.2, 13.0);
            path.lineTo(9.8, 9.2);
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case Icon::Mute: {
            QPainterPath path;
            path.moveTo(4, 9.5);
            path.lineTo(7.5, 9.5);
            path.lineTo(12, 5.5);
            path.lineTo(12, 18.5);
            path.lineTo(7.5, 14.5);
            path.lineTo(4, 14.5);
            path.closeSubpath();
            p.drawPath(path);
            p.drawLine(QPointF(15.5, 9), QPointF(20, 15));
            p.drawLine(QPointF(20, 9), QPointF(15.5, 15));
            break;
        }
        case Icon::Check:
            p.drawLine(QPointF(4.8, 12.4), QPointF(9.6, 17.2));
            p.drawLine(QPointF(9.6, 17.2), QPointF(19.2, 6.8));
            break;
        case Icon::Shield: {
            QPainterPath path;
            path.moveTo(12, 3.2);
            path.cubicTo(15, 4.8, 18, 5.5, 19.8, 5.8);
            path.lineTo(19.8, 11.5);
            path.cubicTo(19.8, 16.4, 16.5, 19.6, 12, 21.2);
            path.cubicTo(7.5, 19.6, 4.2, 16.4, 4.2, 11.5);
            path.lineTo(4.2, 5.8);
            path.cubicTo(6, 5.5, 9, 4.8, 12, 3.2);
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case Icon::Camera: {
            p.drawRoundedRect(QRectF(3.6, 7, 16.8, 12.4), 2.5, 2.5);
            p.drawEllipse(QPointF(12, 13.2), 3.4, 3.4);
            p.drawLine(QPointF(8.6, 7), QPointF(9.8, 4.6));
            p.drawLine(QPointF(9.8, 4.6), QPointF(14.2, 4.6));
            p.drawLine(QPointF(14.2, 4.6), QPointF(15.4, 7));
            break;
        }
        case Icon::Video: {
            p.drawRoundedRect(QRectF(3.2, 6.2, 12.4, 11.6), 2.4, 2.4);
            QPainterPath path;
            path.moveTo(15.6, 10);
            path.lineTo(20.8, 7.2);
            path.lineTo(20.8, 16.8);
            path.lineTo(15.6, 14);
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case Icon::Phone: {
            QPainterPath path;
            path.moveTo(6.5, 3.5);
            path.cubicTo(5, 3.5, 3.5, 5, 3.5, 6.5);
            path.cubicTo(3.5, 14.5, 9.5, 20.5, 17.5, 20.5);
            path.cubicTo(19, 20.5, 20.5, 19, 20.5, 17.5);
            path.lineTo(20.5, 15.5);
            path.lineTo(15.8, 14.2);
            path.lineTo(14.2, 16.2);
            path.cubicTo(11.2, 15, 9, 12.8, 7.8, 9.8);
            path.lineTo(9.8, 8.2);
            path.lineTo(8.5, 3.5);
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case Icon::Wifi: {
            p.drawArc(QRectF(3.5, 3.5, 17, 17), 45 * 16, 90 * 16);
            p.drawArc(QRectF(7, 7, 10, 10), 45 * 16, 90 * 16);
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(12, 17), 1.35, 1.35);
            break;
        }
        case Icon::WifiOff: {
            p.drawArc(QRectF(3.5, 3.5, 17, 17), 45 * 16, 90 * 16);
            p.drawArc(QRectF(7, 7, 10, 10), 45 * 16, 90 * 16);
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(12, 17), 1.35, 1.35);
            p.setPen(pen);
            p.drawLine(QPointF(4, 4), QPointF(20, 20));
            break;
        }
        case Icon::ArrowDown:
            p.drawLine(QPointF(12, 4.4), QPointF(12, 18.6));
            p.drawLine(QPointF(6.4, 13.2), QPointF(12, 18.8));
            p.drawLine(QPointF(17.6, 13.2), QPointF(12, 18.8));
            break;
        case Icon::Edit:
            p.drawLine(QPointF(4.4, 19.6), QPointF(5.6, 15.0));
            p.drawLine(QPointF(5.6, 15.0), QPointF(16.0, 4.6));
            p.drawLine(QPointF(16.0, 4.6), QPointF(19.4, 8.0));
            p.drawLine(QPointF(19.4, 8.0), QPointF(9.0, 18.4));
            p.drawLine(QPointF(9.0, 18.4), QPointF(4.4, 19.6));
            break;
        case Icon::Bell: {
            QPainterPath path;
            path.moveTo(6, 16.5);
            path.cubicTo(7.2, 15, 7.2, 12, 7.2, 10);
            path.cubicTo(7.2, 6.8, 9, 4.2, 12, 4.2);
            path.cubicTo(15, 4.2, 16.8, 6.8, 16.8, 10);
            path.cubicTo(16.8, 12, 16.8, 15, 18, 16.5);
            path.closeSubpath();
            p.drawPath(path);
            p.drawArc(QRectF(9.6, 16.4, 4.8, 4.6), 0, -180 * 16);
            break;
        }
        case Icon::BellOff: {
            QPainterPath path;
            path.moveTo(6, 16.5);
            path.cubicTo(7.2, 15, 7.2, 12, 7.2, 10);
            path.cubicTo(7.2, 6.8, 9, 4.2, 12, 4.2);
            path.cubicTo(15, 4.2, 16.8, 6.8, 16.8, 10);
            path.cubicTo(16.8, 12, 16.8, 15, 18, 16.5);
            path.closeSubpath();
            p.drawPath(path);
            p.drawArc(QRectF(9.6, 16.4, 4.8, 4.6), 0, -180 * 16);
            p.drawLine(QPointF(4, 4), QPointF(20, 20));
            break;
        }
        case Icon::Logout: {
            p.drawLine(QPointF(10, 4.5), QPointF(5, 4.5));
            p.drawLine(QPointF(5, 4.5), QPointF(5, 19.5));
            p.drawLine(QPointF(5, 19.5), QPointF(10, 19.5));
            p.drawLine(QPointF(10, 12), QPointF(20, 12));
            p.drawLine(QPointF(16, 8), QPointF(20, 12));
            p.drawLine(QPointF(16, 16), QPointF(20, 12));
            break;
        }
        case Icon::Key: {
            p.drawEllipse(QPointF(8, 9), 4, 4);
            p.drawLine(QPointF(11, 12), QPointF(20, 21));
            p.drawLine(QPointF(16, 17), QPointF(18, 15));
            p.drawLine(QPointF(18.5, 19.5), QPointF(20.5, 17.5));
            break;
        }
        case Icon::Info: {
            p.drawEllipse(QPointF(12, 12), 8.4, 8.4);
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(12, 8), 1.05, 1.05);
            p.setPen(pen);
            p.drawLine(QPointF(12, 11), QPointF(12, 17));
            break;
        }
        case Icon::Copy:
            p.drawRoundedRect(QRectF(8.2, 8.2, 10.6, 11.6), 2.0, 2.0);
            p.drawLine(QPointF(8.2, 15.8), QPointF(5.5, 15.8));
            p.drawLine(QPointF(5.5, 15.8), QPointF(5.5, 4.8));
            p.drawLine(QPointF(5.5, 4.8), QPointF(15, 4.8));
            p.drawLine(QPointF(15, 4.8), QPointF(15, 7.2));
            break;
        case Icon::Eye: {
            QPainterPath path;
            path.moveTo(3, 12);
            path.cubicTo(6, 6.5, 18, 6.5, 21, 12);
            path.cubicTo(18, 17.5, 6, 17.5, 3, 12);
            p.drawPath(path);
            p.drawEllipse(QPointF(12, 12), 2.8, 2.8);
            break;
        }
    }
}

QPixmap iconPixmap(Icon icon, const QColor& color, int size, qreal dpr) {
    const int pw = qRound(size * dpr);
    QPixmap pm(pw, pw);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(size / 24.0, size / 24.0);
    drawIconShape(p, icon, color);
    return pm;
}

QIcon makeIcon(Icon icon, const QColor& color, int size) {
    QIcon out;
    out.addPixmap(iconPixmap(icon, color, size, 1.0));
    out.addPixmap(iconPixmap(icon, color, size, 1.5));
    out.addPixmap(iconPixmap(icon, color, size, 2.0));
    out.addPixmap(iconPixmap(icon, color, size, 3.0));
    return out;
}

QPixmap appLogoPixmap(int size, qreal dpr) {
    const int pw = qRound(size * dpr);
    QPixmap pm(pw, pw);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(size / 64.0, size / 64.0);

    // Rich sapphire-blue to luminous cyan-teal squircle
    QLinearGradient bgGrad(4, 4, 60, 60);
    bgGrad.setColorAt(0.0, QColor("#1D4ED8"));
    bgGrad.setColorAt(0.52, QColor("#0284C7"));
    bgGrad.setColorAt(1.0, QColor("#0D9488"));
    QPainterPath squircle;
    squircle.addRoundedRect(QRectF(2, 2, 60, 60), 15.0, 15.0);
    p.setPen(Qt::NoPen);
    p.setBrush(bgGrad);
    p.drawPath(squircle);

    // Subtle top-left glass sheen & inner rim
    p.save();
    p.setClipPath(squircle);
    QRadialGradient glow(QPointF(16.0, 14.0), 42.0);
    glow.setColorAt(0.0, QColor(255, 255, 255, 58));
    glow.setColorAt(1.0, QColor(255, 255, 255, 0));
    p.setBrush(glow);
    p.drawEllipse(QPointF(16.0, 14.0), 42.0, 42.0);
    p.restore();
    p.setPen(QPen(QColor(255, 255, 255, 42), 1.1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(2.6, 2.6, 58.8, 58.8), 14.4, 14.4);

    // LAN transmission ripples radiating from bottom-left origin node
    const QPointF node(17.5, 46.5);
    p.setBrush(Qt::NoBrush);
    QPen arcPen1(QColor(255, 255, 255, 190), 2.1, Qt::SolidLine, Qt::RoundCap);
    p.setPen(arcPen1);
    p.drawArc(QRectF(node.x() - 8.5, node.y() - 8.5, 17.0, 17.0), 12 * 16, 66 * 16);
    QPen arcPen2(QColor(255, 255, 255, 115), 2.0, Qt::SolidLine, Qt::RoundCap);
    p.setPen(arcPen2);
    p.drawArc(QRectF(node.x() - 14.5, node.y() - 14.5, 29.0, 29.0), 16 * 16, 58 * 16);

    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 65));
    p.drawEllipse(node, 5.2, 5.2);
    p.setBrush(QColor("#FFFFFF"));
    p.drawEllipse(node, 2.9, 2.9);

    // Subtle soft shadow behind origami swift
    p.setBrush(QColor(8, 35, 92, 48));
    QPolygonF shadowWing;
    shadowWing << QPointF(16.0, 29.8) << QPointF(49.5, 16.3) << QPointF(37.2, 48.8)
               << QPointF(29.8, 36.2);
    p.drawPolygon(shadowWing);

    // Faceted 3D origami swift / paper-dart soaring top-right
    QPolygonF upperWing;
    upperWing << QPointF(15.2, 28.0) << QPointF(49.5, 14.5) << QPointF(29.2, 33.8);
    p.setBrush(QColor("#FFFFFF"));
    p.drawPolygon(upperWing);

    QPolygonF lowerWing;
    lowerWing << QPointF(29.2, 33.8) << QPointF(49.5, 14.5) << QPointF(36.8, 47.2)
              << QPointF(31.2, 38.4);
    p.setBrush(QColor("#CCFBF1"));
    p.drawPolygon(lowerWing);

    QPolygonF keelFold;
    keelFold << QPointF(29.2, 33.8) << QPointF(49.5, 14.5) << QPointF(31.4, 39.2)
             << QPointF(26.8, 41.2);
    p.setBrush(QColor("#7DD3FC"));
    p.drawPolygon(keelFold);

    return pm;
}

QIcon appLogoIcon() {
    static QIcon cached;
    if (cached.isNull()) {
        for (int sz : {16, 24, 32, 48, 64, 128}) {
            cached.addPixmap(appLogoPixmap(sz, 1.0));
            cached.addPixmap(appLogoPixmap(sz, 2.0));
        }
    }
    return cached;
}

bool isImageFilePath(const QString& path) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    return QStringList{QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
                       QStringLiteral("gif"), QStringLiteral("webp"), QStringLiteral("bmp")}
        .contains(suffix);
}

QPixmap renderFileBadge(const QString& fileName, int w, int h) {
    const qreal dpr = 2.0;
    QPixmap pm(qRound(w * dpr), qRound(h * dpr));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QString ext = QFileInfo(fileName).suffix().toUpper();
    QColor fill("#64748B");
    if (ext == QStringLiteral("PDF")) {
        fill = QColor("#E5484D");
    } else if (ext == QStringLiteral("DOC") || ext == QStringLiteral("DOCX") ||
               ext == QStringLiteral("RTF")) {
        fill = QColor("#3B82F6");
    } else if (ext == QStringLiteral("XLS") || ext == QStringLiteral("XLSX") ||
               ext == QStringLiteral("CSV")) {
        fill = QColor("#10B981");
    } else if (ext == QStringLiteral("PPT") || ext == QStringLiteral("PPTX")) {
        fill = QColor("#F97316");
    } else if (ext == QStringLiteral("ZIP") || ext == QStringLiteral("RAR") ||
               ext == QStringLiteral("7Z") || ext == QStringLiteral("TAR") ||
               ext == QStringLiteral("GZ")) {
        fill = QColor("#D97706");
    } else if (ext == QStringLiteral("MP4") || ext == QStringLiteral("MOV") ||
               ext == QStringLiteral("MKV") || ext == QStringLiteral("AVI")) {
        fill = QColor("#8B5CF6");
    } else if (ext == QStringLiteral("MP3") || ext == QStringLiteral("WAV") ||
               ext == QStringLiteral("FLAC")) {
        fill = QColor("#EC4899");
    } else if (ext == QStringLiteral("EXE") || ext == QStringLiteral("MSI")) {
        fill = QColor("#5B6B82");
    }

    const qreal fold = qMin(w, h) * 0.28;
    QPainterPath doc;
    doc.moveTo(4, 1);
    doc.lineTo(w - fold - 1, 1);
    doc.lineTo(w - 1, fold + 1);
    doc.lineTo(w - 1, h - 4);
    doc.quadTo(w - 1, h - 1, w - 4, h - 1);
    doc.lineTo(4, h - 1);
    doc.quadTo(1, h - 1, 1, h - 4);
    doc.lineTo(1, 4);
    doc.quadTo(1, 1, 4, 1);
    doc.closeSubpath();

    QLinearGradient fg(0, 1, 0, h - 1);
    fg.setColorAt(0.0, fill.lighter(110));
    fg.setColorAt(1.0, fill.darker(108));
    p.setPen(Qt::NoPen);
    p.setBrush(fg);
    p.drawPath(doc);

    QPainterPath corner;
    corner.moveTo(w - fold - 1, 1);
    corner.lineTo(w - fold - 1, fold + 1);
    corner.lineTo(w - 1, fold + 1);
    corner.closeSubpath();
    p.setBrush(QColor(255, 255, 255, 85));
    p.drawPath(corner);

    const QString label = ext.isEmpty() ? QStringLiteral("FILE") : ext.left(4);
    QFont f = p.font();
    f.setPixelSize(label.size() >= 4 ? qMax(8, w / 4) : qMax(9, w / 3 - 2));
    f.setWeight(QFont::Bold);
    p.setFont(f);
    p.setPen(Qt::white);
    p.drawText(QRectF(2, h * 0.42, w - 4, h * 0.50), Qt::AlignCenter, label);
    return pm;
}

QColor colorForId(const QString& id) {
    const uint h = qHash(id);
    const int hue = static_cast<int>(h % 360);
    return QColor::fromHsl(hue, 135 + static_cast<int>((h >> 9) % 50), 128);
}

QString initialsFor(const QString& name) {
    const QString t = name.trimmed();
    if (t.isEmpty()) return QStringLiteral("?");
    const QChar first = t.at(0);
    if (first.script() == QChar::Script_Han || first.script() == QChar::Script_Hiragana ||
        first.script() == QChar::Script_Katakana) {
        return t.left(1);
    }
    QStringList parts = t.split(QRegularExpression(QStringLiteral("[\\s_\\-.]+")),
                                Qt::SkipEmptyParts);
    if (parts.size() >= 2)
        return (parts[0].left(1) + parts[1].left(1)).toUpper();
    return t.left(1).toUpper();
}

static QHash<QString, QString>& avatarRegistry() {
    static QHash<QString, QString> reg;
    return reg;
}

const QVector<PresetAvatar>& presetAvatars() {
    static const QVector<PresetAvatar> kPresets = {
        {QStringLiteral("preset:01"), QStringLiteral("碧海蓝鲸"), QStringLiteral(":/avatars/avatar_01.png")},
        {QStringLiteral("preset:02"), QStringLiteral("绯红晴空"), QStringLiteral(":/avatars/avatar_02.png")},
        {QStringLiteral("preset:03"), QStringLiteral("森屿青松"), QStringLiteral(":/avatars/avatar_03.png")},
        {QStringLiteral("preset:04"), QStringLiteral("琥珀暖阳"), QStringLiteral(":/avatars/avatar_04.png")},
        {QStringLiteral("preset:05"), QStringLiteral("暮紫星云"), QStringLiteral(":/avatars/avatar_05.png")},
        {QStringLiteral("preset:06"), QStringLiteral("薄荷微风"), QStringLiteral(":/avatars/avatar_06.png")},
        {QStringLiteral("preset:07"), QStringLiteral("珊瑚海湾"), QStringLiteral(":/avatars/avatar_07.png")},
        {QStringLiteral("preset:08"), QStringLiteral("极光靛蓝"), QStringLiteral(":/avatars/avatar_08.png")},
        {QStringLiteral("preset:09"), QStringLiteral("松石几何"), QStringLiteral(":/avatars/avatar_09.png")},
        {QStringLiteral("preset:10"), QStringLiteral("蜜桃日落"), QStringLiteral(":/avatars/avatar_10.png")},
        {QStringLiteral("preset:11"), QStringLiteral("雪岭冷灰"), QStringLiteral(":/avatars/avatar_11.png")},
        {QStringLiteral("preset:12"), QStringLiteral("金橘秋叶"), QStringLiteral(":/avatars/avatar_12.png")},
        {QStringLiteral("preset:13"), QStringLiteral("绀青夜航"), QStringLiteral(":/avatars/avatar_13.png")},
        {QStringLiteral("preset:14"), QStringLiteral("樱粉云朵"), QStringLiteral(":/avatars/avatar_14.png")},
        {QStringLiteral("preset:15"), QStringLiteral("翡翠山峦"), QStringLiteral(":/avatars/avatar_15.png")},
        {QStringLiteral("preset:16"), QStringLiteral("云端白鹤"), QStringLiteral(":/avatars/avatar_16.png")},
    };
    return kPresets;
}

void setAvatarForId(const QString& id, const QString& avatarSpec) {
    const QString key = id.trimmed();
    if (key.isEmpty()) return;
    if (avatarSpec.trimmed().isEmpty()) {
        avatarRegistry().remove(key);
    } else {
        avatarRegistry().insert(key, avatarSpec.trimmed());
    }
}

QString avatarForId(const QString& id) {
    return avatarRegistry().value(id.trimmed());
}

static QPixmap loadRawAvatarSpec(const QString& spec) {
    const QString s = spec.trimmed();
    if (s.isEmpty()) return {};
    if (s.startsWith(QStringLiteral("preset:"))) {
        for (const auto& p : presetAvatars()) {
            if (p.id == s) {
                QPixmap pm(p.resourcePath);
                if (!pm.isNull()) return pm;
            }
        }
        return {};
    }
    if (s.startsWith(QStringLiteral("data:image/"), Qt::CaseInsensitive)) {
        const int comma = s.indexOf(QLatin1Char(','));
        if (comma > 0) {
            const QByteArray b64 = QByteArray::fromBase64(s.mid(comma + 1).toLatin1());
            QImage img;
            if (img.loadFromData(b64)) {
                return QPixmap::fromImage(img);
            }
        }
        return {};
    }
    if (QFileInfo::exists(s)) {
        QPixmap pm(s);
        if (!pm.isNull()) return pm;
    }
    return {};
}

QPixmap avatarPixmapForSpec(const QString& avatarSpec, int size) {
    const QString spec = avatarSpec.trimmed();
    if (spec.isEmpty() || size <= 0) return {};
    const QByteArray digest =
        QCryptographicHash::hash(spec.toUtf8(), QCryptographicHash::Sha1).toHex();
    const QString cacheKey = QStringLiteral("av:%1:%2").arg(QString::fromLatin1(digest)).arg(size);
    QPixmap cached;
    if (QPixmapCache::find(cacheKey, &cached)) return cached;

    QPixmap src = loadRawAvatarSpec(spec);
    if (src.isNull()) return {};

    QPixmap scaled = src.scaled(size, size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    const int cx = qMax(0, (scaled.width() - size) / 2);
    const int cy = qMax(0, (scaled.height() - size) / 2);
    QPixmap cropped = scaled.copy(cx, cy, size, size);

    QPixmap out(size, size);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(0, 0, size, size), size * 0.15, size * 0.15);
    p.setClipPath(clip);
    p.drawPixmap(0, 0, cropped);
    QPixmapCache::insert(cacheKey, out);
    return out;
}

QString encodeAvatarImage(const QImage& image) {
    if (image.isNull()) return {};
    const int edge = qMin(image.width(), image.height());
    const int x = (image.width() - edge) / 2;
    const int y = (image.height() - edge) / 2;
    QImage square = image.copy(x, y, edge, edge)
                        .scaled(128, 128, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                        .convertToFormat(QImage::Format_RGBA8888);

    QByteArray pngBytes;
    {
        QBuffer buf(&pngBytes);
        buf.open(QIODevice::WriteOnly);
        square.save(&buf, "PNG");
    }
    if (!pngBytes.isEmpty()) {
        const QString pngUri =
            QStringLiteral("data:image/png;base64,") + QString::fromLatin1(pngBytes.toBase64());
        if (pngUri.toUtf8().size() <= 96 * 1024) return pngUri;
    }

    for (int quality : {88, 76, 62}) {
        QByteArray jpgBytes;
        QBuffer buf(&jpgBytes);
        buf.open(QIODevice::WriteOnly);
        square.convertToFormat(QImage::Format_RGB888).save(&buf, "JPEG", quality);
        const QString jpgUri =
            QStringLiteral("data:image/jpeg;base64,") + QString::fromLatin1(jpgBytes.toBase64());
        if (jpgUri.toUtf8().size() <= 96 * 1024) return jpgUri;
    }
    return {};
}

static QHash<QString, bool>& userOnlineMap() {
    static QHash<QString, bool> map;
    return map;
}

void setUserOnlineStatus(const QString& userId, bool online) {
    const QString key = userId.trimmed();
    if (key.isEmpty()) return;
    userOnlineMap().insert(key, online);
}

bool isUserOnlineStatus(const QString& userId) {
    const QString key = userId.trimmed();
    if (key.isEmpty()) return true;
    auto it = userOnlineMap().constFind(key);
    return it == userOnlineMap().constEnd() ? true : it.value();
}

QPixmap grayscalePixmap(const QPixmap& src) {
    if (src.isNull()) return src;
    QImage img = src.toImage().convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < img.height(); ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const QRgb c = row[x];
            const int gray = qGray(c);
            row[x] = qRgba(gray, gray, gray, qAlpha(c));
        }
    }
    return QPixmap::fromImage(img);
}

static void paintAvatarPixmap(QPainter& p, const QRectF& r, const QString& id,
                              const QString& name) {
    const QString spec = avatarForId(id);
    if (!spec.isEmpty()) {
        const int edge = qMax(1, qRound(qMax(r.width(), r.height())));
        const QPixmap av = avatarPixmapForSpec(spec, edge);
        if (!av.isNull()) {
            p.drawPixmap(r.topLeft(), av);
            return;
        }
    }
    const QColor base = colorForId(id);
    QLinearGradient g(r.topLeft(), r.bottomRight());
    g.setColorAt(0, base.lighter(118));
    g.setColorAt(1, base.darker(112));
    QPainterPath path;
    path.addRoundedRect(r, r.width() * 0.15, r.width() * 0.15);
    p.fillPath(path, g);
    p.setPen(QColor(255, 255, 255, 235));
    p.setBrush(Qt::NoBrush);
    QFont f = p.font();
    f.setPixelSize(qMax(9, static_cast<int>(r.width() * 0.38)));
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    p.drawText(r, Qt::AlignCenter, initialsFor(name));
}

QPixmap renderAvatar(const QString& id, const QString& name, int size) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    paintAvatarPixmap(p, QRectF(0, 0, size, size), id, name);
    if (!isUserOnlineStatus(id)) {
        return grayscalePixmap(pm);
    }
    return pm;
}

QPixmap renderGroupAvatar(const QStringList& memberIds, int size) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath bg;
    bg.addRoundedRect(QRectF(0, 0, size, size), size * 0.15, size * 0.15);
    p.fillPath(bg, QColor(0, 0, 0, 26));
    QStringList ids = memberIds;
    if (ids.isEmpty()) ids << QStringLiteral("group");
    const int n = qMin(ids.size(), 9);
    if (n == 1) {
        p.save();
        QPainterPath clip;
        clip.addRoundedRect(QRectF(0, 0, size, size), size * 0.15, size * 0.15);
        p.setClipPath(clip);
        p.drawPixmap(0, 0, renderAvatar(ids[0], ids[0], size));
        p.restore();
        return pm;
    }
    p.setClipPath(bg);
    const qreal gap = size * 0.035;
    auto drawCover = [&](const QRectF& dst, const QString& id) {
        const int edge = qMax(1, qCeil(qMax(dst.width(), dst.height())));
        const QPixmap src = renderAvatar(id, id, edge);
        const QSize target = dst.size().toSize();
        if (target.isEmpty()) return;
        const QPixmap scaled =
            src.scaled(target, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        const QRect crop((scaled.width() - target.width()) / 2,
                         (scaled.height() - target.height()) / 2, target.width(),
                         target.height());
        p.drawPixmap(dst.topLeft(), scaled, crop);
    };
    if (n == 2) {
        const qreal w = (size - gap * 3) / 2.0;
        for (int i = 0; i < 2; ++i)
            drawCover(QRectF(gap + i * (w + gap), gap, w, size - gap * 2), ids[i]);
    } else if (n == 3) {
        const qreal big = size * 0.58;
        drawCover(QRectF(gap, gap, big - gap, size - gap * 2), ids[0]);
        const qreal sw = size - big - gap * 2;
        drawCover(QRectF(big + gap, gap, sw, sw), ids[1]);
        drawCover(QRectF(big + gap, gap * 2 + sw, sw, sw), ids[2]);
    } else {
        const int cols = n <= 4 ? 2 : 3;
        const qreal cell = (size - gap * (cols + 1)) / cols;
        for (int i = 0; i < n; ++i) {
            const int r = i / cols;
            const int c = i % cols;
            drawCover(QRectF(gap + c * (cell + gap), gap + r * (cell + gap), cell, cell),
                      ids[i]);
        }
    }
    return pm;
}

AvatarWidget::AvatarWidget(QWidget* parent) : QWidget(parent) { setAttribute(Qt::WA_TransparentForMouseEvents, false); }

void AvatarWidget::setIdentity(const QString& id, const QString& name) {
    id_ = id;
    name_ = name;
    members_.clear();
    image_ = QPixmap();
    hasSpecOverride_ = false;
    specOverride_.clear();
    update();
}

void AvatarWidget::setAvatarSpec(const QString& spec) {
    specOverride_ = spec.trimmed();
    hasSpecOverride_ = true;
    image_ = QPixmap();
    update();
}

void AvatarWidget::clearAvatarSpecOverride() {
    hasSpecOverride_ = false;
    specOverride_.clear();
    update();
}

void AvatarWidget::setImage(const QString& path) {
    image_.load(path);
    update();
}

void AvatarWidget::setGroup(const QStringList& memberIds) {
    members_ = memberIds;
    id_.clear();
    name_.clear();
    image_ = QPixmap();
    hasSpecOverride_ = false;
    specOverride_.clear();
    update();
}

void AvatarWidget::setSize(int size) {
    size_ = size;
    setFixedSize(size, size);
    update();
}

void AvatarWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    if (!image_.isNull()) {
        QPainterPath path;
        path.addRoundedRect(rect(), size_ * 0.15, size_ * 0.15);
        p.setClipPath(path);
        p.drawPixmap(rect(), image_.scaled(size_, size_, Qt::KeepAspectRatioByExpanding,
                                          Qt::SmoothTransformation));
    } else if (!members_.isEmpty()) {
        p.drawPixmap(0, 0, renderGroupAvatar(members_, size_));
    } else if (hasSpecOverride_) {
        if (!specOverride_.isEmpty()) {
            QPixmap av = avatarPixmapForSpec(specOverride_, size_);
            if (!av.isNull()) {
                if (!id_.isEmpty() && !isUserOnlineStatus(id_)) av = grayscalePixmap(av);
                p.drawPixmap(0, 0, av);
                return;
            }
        }
        const QColor base = colorForId(id_);
        QLinearGradient g(rect().topLeft(), rect().bottomRight());
        g.setColorAt(0, base.lighter(118));
        g.setColorAt(1, base.darker(112));
        QPainterPath path;
        path.addRoundedRect(rect(), size_ * 0.15, size_ * 0.15);
        p.fillPath(path, g);
        p.setPen(QColor(255, 255, 255, 235));
        p.setBrush(Qt::NoBrush);
        QFont f = p.font();
        f.setPixelSize(qMax(9, static_cast<int>(size_ * 0.38)));
        f.setWeight(QFont::DemiBold);
        p.setFont(f);
        p.drawText(rect(), Qt::AlignCenter, initialsFor(name_));
        if (!id_.isEmpty() && !isUserOnlineStatus(id_)) {
            // Keep the placeholder grey as well when the user is offline.
            p.setCompositionMode(QPainter::CompositionMode_SourceAtop);
            p.fillRect(rect(), QColor(128, 128, 128, 255));
        }
    } else {
        p.drawPixmap(0, 0, renderAvatar(id_, name_, size_));
    }
}

void AvatarWidget::mouseReleaseEvent(QMouseEvent* e) {
    if (clickable_ && rect().contains(e->pos())) emit clicked();
    QWidget::mouseReleaseEvent(e);
}

ElidedLabel::ElidedLabel(QWidget* parent) : QWidget(parent), color_(QColor("#1A1A1A")) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void ElidedLabel::setText(const QString& text) {
    text_ = text;
    update();
}

void ElidedLabel::setColor(const QColor& c) {
    color_ = c;
    update();
}

void ElidedLabel::setFontSize(int px, int weight) {
    font_.setPixelSize(px);
    font_.setWeight(static_cast<QFont::Weight>(weight));
    update();
}

void ElidedLabel::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.setFont(font_);
    p.setPen(color_);
    const QFontMetrics fm(font_);
    p.drawText(rect(), Qt::AlignLeft | Qt::AlignVCenter,
               fm.elidedText(text_, Qt::ElideRight, width()));
}

QSize ElidedLabel::sizeHint() const {
    const QFontMetrics fm(font_);
    return QSize(fm.horizontalAdvance(text_), fm.height());
}

UnreadBadge::UnreadBadge(QWidget* parent) : QWidget(parent) {
    setFixedHeight(17);
    hide();
}

void UnreadBadge::setCount(int count) {
    count_ = count;
    setVisible(count_ > 0);
    setFixedWidth(count_ > 99 ? 26 : (count_ > 9 ? 21 : 17));
    update();
}

QSize UnreadBadge::sizeHint() const { return QSize(count_ > 9 ? 21 : 17, 17); }

void UnreadBadge::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(ThemeManager::instance().theme().badge);
    p.drawRoundedRect(rect(), height() / 2.0, height() / 2.0);
    p.setPen(Qt::white);
    QFont f = font();
    f.setPixelSize(10);
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    p.drawText(rect(), Qt::AlignCenter,
               count_ > 99 ? QStringLiteral("99+") : QString::number(count_));
}

} // namespace lanwechat::ui
