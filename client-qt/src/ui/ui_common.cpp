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
#include <QListView>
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
    // Apple DESIGN.md tokens: Action Blue accent, Ink/Parchment/Canvas surfaces.
    Theme t;
    t.name = QStringLiteral("light");
    t.windowBg = QColor("#FFFFFF");
    t.sidebarBg = QColor("#F5F5F7");
    t.sidebarHover = QColor("#EBEBED");
    t.sidebarActive = QColor("#E9F2FC");
    t.panelBg = QColor("#F5F5F7");
    t.chatBg = QColor("#FFFFFF");
    t.inputBg = QColor("#F5F5F7");
    t.searchBg = QColor("#FFFFFF");
    t.hoverBg = QColor("#EBEBED");
    t.selectedBg = QColor("#F0F0F2");
    t.text = QColor("#1D1D1F");
    t.subText = QColor("#333333");
    t.muted = QColor("#7A7A7A");
    t.controlBorder = QColor("#D2D2D7");
    t.accent = QColor("#0066CC");
    t.accentHover = QColor("#0071E3");
    t.accentSoft = QColor("#E9F2FC");
    t.border = QColor("#E0E0E0");
    t.divider = QColor("#F0F0F0");
    t.danger = QColor("#D70015");
    t.badge = QColor("#0066CC");
    t.bubbleMine = QColor("#0066CC");
    t.bubbleOther = QColor("#F5F5F7");
    t.bubbleTextMine = QColor("#FFFFFF");
    t.bubbleTextOther = QColor("#1D1D1F");
    t.cardBg = QColor("#FFFFFF");
    return t;
}

Theme Theme::darkTheme() {
    // Derived from the documented dark product tiles (#000 / #1D1D1F / #272729 / #2A2A2C).
    Theme t;
    t.name = QStringLiteral("dark");
    t.dark = true;
    t.windowBg = QColor("#000000");
    t.sidebarBg = QColor("#1D1D1F");
    t.sidebarHover = QColor("#2A2A2C");
    t.sidebarActive = QColor("#0E2A45");
    t.panelBg = QColor("#1D1D1F");
    t.chatBg = QColor("#000000");
    t.inputBg = QColor("#1D1D1F");
    t.searchBg = QColor("#272729");
    t.hoverBg = QColor("#272729");
    t.selectedBg = QColor("#2A2A2C");
    t.text = QColor("#F5F5F7");
    t.subText = QColor("#CCCCCC");
    t.muted = QColor("#A1A1A6");
    t.controlBorder = QColor("#3A3A3C");
    t.accent = QColor("#0066CC");
    t.accentHover = QColor("#0071E3");
    t.accentSoft = QColor("#0E2A45");
    t.border = QColor("#333336");
    t.divider = QColor("#252527");
    t.danger = QColor("#FF6961");
    t.badge = QColor("#0066CC");
    t.bubbleMine = QColor("#0066CC");
    t.bubbleOther = QColor("#272729");
    t.bubbleTextMine = QColor("#FFFFFF");
    t.bubbleTextOther = QColor("#F5F5F7");
    t.cardBg = QColor("#1D1D1F");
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

static QString substituteTokens(QString css, const Theme& t, const QString& checkUrl,
                                 const QString& arrowUrl) {
    const QList<QPair<QString, QString>> tokens = {
        {QStringLiteral("{{windowBg}}"), t.windowBg.name()},
        {QStringLiteral("{{sidebarBg}}"), t.sidebarBg.name()},
        {QStringLiteral("{{sidebarHover}}"), t.sidebarHover.name()},
        {QStringLiteral("{{sidebarActive}}"), t.sidebarActive.name()},
        {QStringLiteral("{{panelBg}}"), t.panelBg.name()},
        {QStringLiteral("{{chatBg}}"), t.chatBg.name()},
        {QStringLiteral("{{inputBg}}"), t.inputBg.name()},
        {QStringLiteral("{{searchBg}}"), t.searchBg.name()},
        {QStringLiteral("{{hoverBg}}"), t.hoverBg.name()},
        {QStringLiteral("{{selectedBg}}"), t.selectedBg.name()},
        {QStringLiteral("{{text}}"), t.text.name()},
        {QStringLiteral("{{subText}}"), t.subText.name()},
        {QStringLiteral("{{muted}}"), t.muted.name()},
        {QStringLiteral("{{controlBorder}}"), t.controlBorder.name()},
        {QStringLiteral("{{accent}}"), t.accent.name()},
        {QStringLiteral("{{accentHover}}"), t.accentHover.name()},
        {QStringLiteral("{{accentSoft}}"), t.accentSoft.name()},
        {QStringLiteral("{{border}}"), t.border.name()},
        {QStringLiteral("{{divider}}"), t.divider.name()},
        {QStringLiteral("{{danger}}"), t.danger.name()},
        {QStringLiteral("{{badge}}"), t.badge.name()},
        {QStringLiteral("{{cardBg}}"), t.cardBg.name()},
        {QStringLiteral("{{checkUrl}}"), checkUrl},
        {QStringLiteral("{{arrowUrl}}"), arrowUrl},
    };
    for (const auto& kv : tokens) css.replace(kv.first, kv.second);
    return css;
}

QString appStyleSheet(const Theme& t) {
    const QString checkUrl = checkmarkPngPath();
    const QString arrowUrl = comboArrowPngUrl(t.subText);
    const QString raw = QStringLiteral(R"CSS(
QWidget { color: {{text}}; font-family: "Inter", "SF Pro Text", "Microsoft YaHei UI", "PingFang SC", "Noto Sans CJK SC", "Microsoft YaHei", "Segoe UI", sans-serif; font-size: 14px; font-weight: 400; }
QWidget#Root { background: {{windowBg}}; border-radius: 12px; }
QWidget#TopBar { background: #000000; border: none; }
QWidget#TopBar QLabel { color: #FFFFFF; font-size: 14px; font-weight: 600; }
QWidget#TopBar QLabel#Hint { color: #CCCCCC; font-size: 12px; font-weight: 400; }
QWidget#LoginCard { background: {{cardBg}}; border: 1px solid {{border}}; border-radius: 18px; }
QWidget#BrandPanel { background: {{windowBg}}; border-top-left-radius: 18px; border-bottom-left-radius: 18px; }
QWidget#FormPanel { background: {{sidebarBg}}; border-top-right-radius: 18px; border-bottom-right-radius: 18px; }
QWidget#NavBar { background: {{sidebarBg}}; border-right: 1px solid {{border}}; }
QWidget#SessionPanel { background: {{panelBg}}; border-right: 1px solid {{border}}; }
QWidget#ChatPanel { background: {{chatBg}}; }
QWidget#ChatTitleBar { background: {{chatBg}}; border: none; border-bottom: 1px solid {{divider}}; }
QWidget#InputPanel { background: {{chatBg}}; border: none; }
QFrame#ComposerBox { background: {{inputBg}}; border: 1px solid {{border}}; border-radius: 18px; }
QFrame#TransferBanner { background: {{cardBg}}; border-top: 1px solid {{divider}}; }
QSplitter#ChatSplitter::handle { background: transparent; border: none; }
QSplitter#ChatSplitter::handle:hover { background: {{accent}}; }
QWidget#StagedTray { background: transparent; border: none; }
QWidget#StagedFileCard { background: {{cardBg}}; border: 1px solid {{border}}; border-radius: 11px; }
QWidget#SearchHeader { background: {{panelBg}}; }
QWidget#SettingsPage, QWidget#SettingsScrollContent, QWidget#FilesPage, QWidget#ContactsPage { background: {{windowBg}}; }
QScrollArea#SettingsScroll, QWidget#SettingsViewport { background: transparent; border: none; }
QWidget#SettingsCard, QWidget#FileCard, QWidget#ContactCard { background: {{cardBg}}; border: 1px solid {{border}}; border-radius: 18px; }
QWidget#ReplyBanner { background: {{accentSoft}}; border-left: 3px solid {{accent}}; border-radius: 11px; }
QWidget#Toast { background: rgba(29,29,31,0.92); border-radius: 11px; }
QWidget#ContactDetail { background: {{windowBg}}; }

QLineEdit, QTextEdit, QPlainTextEdit { background: transparent; border: none; selection-background-color: {{accent}}; selection-color: #FFFFFF; placeholder-text-color: {{muted}}; }
QLineEdit#SearchBox { background: {{searchBg}}; border: 1px solid {{controlBorder}}; border-radius: 17px; padding: 5px 12px 5px 32px; color: {{text}}; placeholder-text-color: {{muted}}; font-size: 13px; }
QLineEdit#SearchBox:focus { border: 1px solid {{accent}}; }
QLineEdit#FormInput { background: {{cardBg}}; border: 1px solid {{controlBorder}}; border-radius: 22px; padding: 8px 16px; color: {{text}}; placeholder-text-color: {{muted}}; font-size: 14px; }
QLineEdit#FormInput:focus { border: 1px solid {{accent}}; }
QTextEdit#ChatInput { background: transparent; border: none; padding: 4px 2px; color: {{text}}; font-size: 15px; }
QTextEdit#ChatInput:focus { background: transparent; border: none; }
QPlainTextEdit { background: {{searchBg}}; border: 1px solid {{controlBorder}}; border-radius: 11px; padding: 10px; color: {{text}}; }

QPushButton#Primary { background: {{accent}}; color: #FFFFFF; border: none; border-radius: 18px; padding: 9px 22px; font-size: 14px; font-weight: 600; }
QPushButton#Primary:hover { background: {{accentHover}}; }
QPushButton#Primary:pressed { background: #0055B3; padding-top: 10px; padding-bottom: 8px; }
QPushButton#Primary:disabled { background: {{hoverBg}}; color: {{muted}}; border: 1px solid {{border}}; }
QPushButton#SendBtn { background: {{hoverBg}}; color: {{muted}}; border: none; border-radius: 17px; padding: 0px 18px; font-size: 13px; font-weight: 600; }
QPushButton#SendBtn[ready="true"] { background: {{accent}}; color: #FFFFFF; }
QPushButton#SendBtn[ready="true"]:hover { background: {{accentHover}}; }
QPushButton#SendBtn[ready="true"]:pressed { background: #0055B3; }
QPushButton#Ghost { background: {{cardBg}}; color: {{subText}}; border: 1px solid {{border}}; border-radius: 11px; padding: 8px 16px; font-size: 13px; font-weight: 600; }
QPushButton#Ghost:hover { background: {{hoverBg}}; border-color: {{controlBorder}}; }
QPushButton#Ghost:pressed { background: {{selectedBg}}; }
QPushButton#FilterTab { background: {{searchBg}}; color: {{muted}}; border: 1px solid transparent; border-radius: 12px; padding: 5px 14px; font-size: 12px; font-weight: 600; }
QPushButton#FilterTab:hover { background: {{hoverBg}}; color: {{text}}; }
QPushButton#FilterTab:checked { background: {{cardBg}}; color: {{accent}}; border: 1px solid {{accent}}; }
QPushButton#Danger { background: transparent; color: {{danger}}; border: 1px solid {{danger}}; border-radius: 18px; padding: 8px 18px; font-size: 13px; font-weight: 600; }
QPushButton#Danger:hover { background: rgba(215,0,21,0.07); }
QPushButton#Link { background: transparent; border: none; color: {{accent}}; padding: 4px 6px; font-size: 13px; font-weight: 600; }
QPushButton#Link:hover { text-decoration: underline; }
QFrame#ThemeTrack, QWidget#ThemeTrack { background: {{panelBg}}; border: 1px solid {{border}}; border-radius: 18px; }
QPushButton#ThemeSegBtn { background: transparent; color: {{muted}}; border: 1px solid transparent; border-radius: 15px; padding: 5px 18px; font-size: 13px; font-weight: 600; }
QPushButton#ThemeSegBtn:hover { color: {{text}}; }
QPushButton#ThemeSegBtn:checked { background: {{cardBg}}; color: {{accent}}; border: 1px solid {{accent}}; font-weight: 600; }

QToolButton { background: transparent; border: none; border-radius: 12px; padding: 5px; color: {{text}}; }
QToolButton:hover { background: {{hoverBg}}; }
QToolButton:pressed { background: {{selectedBg}}; }
QToolButton:disabled { color: {{muted}}; }
QToolButton#NavButton { border-radius: 14px; padding: 0px; background: transparent; }
QToolButton#NavButton:hover { background: {{hoverBg}}; }
QToolButton#NavButton:checked { background: {{accentSoft}}; }
QToolButton#NavButton:checked:hover { background: {{accentSoft}}; }
QToolButton#TitleButton { border-radius: 12px; padding: 0px; }
QToolButton#TitleButton:hover { background: {{hoverBg}}; }
QToolButton#WinCtrlBtn { border-radius: 0px; padding: 0px; background: transparent; }
QToolButton#WinCtrlBtn:hover { background: rgba(255,255,255,0.14); }
QToolButton#WinCloseBtn { border-radius: 0px; padding: 0px; background: transparent; }
QToolButton#WinCloseBtn:hover { background: #D70015; }
QWidget#TopBar QToolButton:hover { background: rgba(255,255,255,0.14); }
QWidget#TopBar QToolButton#WinCloseBtn:hover { background: #D70015; }
QToolButton#CloseButton:hover { background: #D70015; }
QToolButton#SessionPlus { background: {{cardBg}}; border: 1px solid {{border}}; border-radius: 17px; padding: 0px; }
QToolButton#SessionPlus:hover { background: {{hoverBg}}; border-color: {{controlBorder}}; }
QToolButton#SessionPlus::menu-indicator { image: none; width: 0px; height: 0px; }
QToolButton#AvatarPresetBtn { background: {{panelBg}}; border: 2px solid transparent; border-radius: 14px; padding: 2px; }
QToolButton#AvatarPresetBtn:hover { border-color: {{controlBorder}}; background: {{hoverBg}}; }
QToolButton#AvatarPresetBtn:checked { border-color: {{accent}}; background: {{accentSoft}}; }
QToolButton#ScrollBottom { background: {{cardBg}}; border: 1px solid {{border}}; border-radius: 18px; }
QToolButton#ThemeToggleBtn { background: {{cardBg}}; border: 1px solid {{controlBorder}}; border-radius: 18px; padding: 0px; }
QToolButton#ThemeToggleBtn:hover { border-color: {{accent}}; background: {{hoverBg}}; }
QToolButton#ThemeToggleBtn:pressed { background: {{selectedBg}}; }

QListView { background: transparent; border: none; outline: none; }
QListView#SessionList::item { border: none; }
QListWidget#ContactList { background: transparent; border: none; outline: none; }
QListWidget#ContactList::item { border: none; padding: 0px; }
QListWidget#ContactList::item:hover { background: {{hoverBg}}; }
QListWidget#ContactList::item:selected { background: {{accentSoft}}; }
QListView#MessageList { background: {{chatBg}}; }
QScrollBar:vertical { background: transparent; width: 8px; margin: 2px 2px 2px 0; }
QScrollBar::handle:vertical { background: {{controlBorder}}; min-height: 32px; border-radius: 4px; }
QScrollBar::handle:vertical:hover { background: {{muted}}; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: none; }
QScrollBar:horizontal { height: 6px; background: transparent; }
QScrollBar::handle:horizontal { background: {{controlBorder}}; border-radius: 3px; }

QMenu { background: {{cardBg}}; border: 1px solid {{border}}; border-radius: 12px; padding: 6px; min-width: 176px; }
QMenu::item { padding: 8px 16px; border-radius: 8px; color: {{text}}; font-size: 14px; }
QMenu::item:selected { background: {{accent}}; color: #FFFFFF; }
QMenu::item:disabled { color: {{muted}}; background: transparent; }
QMenu::separator { height: 1px; background: {{divider}}; margin: 5px 8px; }
QMenu::indicator { width: 14px; height: 14px; margin-left: 8px; border: 1.5px solid {{controlBorder}}; border-radius: 4px; background: transparent; }
QMenu::indicator:checked { background: {{accent}}; border-color: {{accent}}; image: url("{{checkUrl}}"); }

QCheckBox { spacing: 8px; }
QCheckBox::indicator, QAbstractItemView::indicator { width: 16px; height: 16px; border: 1.5px solid {{controlBorder}}; border-radius: 5px; background: transparent; }
QCheckBox::indicator:hover, QAbstractItemView::indicator:hover { border-color: {{accent}}; }
QCheckBox::indicator:checked, QAbstractItemView::indicator:checked { background: {{accent}}; border-color: {{accent}}; image: url("{{checkUrl}}"); }
QComboBox { combobox-popup: 0; background: {{cardBg}}; color: {{text}}; border: 1px solid {{controlBorder}}; border-radius: 18px; padding: 6px 28px 6px 14px; min-height: 20px; }
QComboBox:hover { border-color: {{muted}}; }
QComboBox:focus { border: 1px solid {{accent}}; }
QComboBox::drop-down { border: none; width: 24px; background: transparent; subcontrol-origin: padding; subcontrol-position: top right; }
QComboBox::down-arrow { image: url("{{arrowUrl}}"); width: 10px; height: 10px; }
QComboBox QAbstractItemView { background: {{cardBg}}; color: {{text}}; border: 1px solid {{border}}; border-radius: 12px; padding: 4px; selection-background-color: {{accent}}; selection-color: #FFFFFF; outline: none; }
QComboBox QAbstractItemView::item { padding: 7px 10px; border-radius: 8px; min-height: 22px; color: {{text}}; background: transparent; }
QComboBox QAbstractItemView::item:hover { background: {{hoverBg}}; color: {{text}}; }
QComboBox QAbstractItemView::item:selected { background: {{accent}}; color: #FFFFFF; }
QComboBoxPrivateContainer { background: {{cardBg}}; border: 1px solid {{border}}; border-radius: 12px; }

QDialog { background: {{cardBg}}; }
QToolTip { background: {{cardBg}}; color: {{text}}; border: 1px solid {{border}}; padding: 5px 8px; border-radius: 8px; }
QProgressBar { background: {{hoverBg}}; border: none; border-radius: 2px; height: 4px; text-align: center; }
QProgressBar::chunk { background: {{accent}}; border-radius: 2px; }
QLabel#PageTitle { font-size: 34px; font-weight: 600; color: {{text}}; }
QLabel#LoginTitle { color: {{text}}; }
QLabel#EmptyTitle { font-size: 21px; font-weight: 600; letter-spacing: 0.2px; color: {{muted}}; }
QLabel#FieldLabel { color: {{subText}}; }
QLabel#SidebarTitle { font-size: 28px; font-weight: 600; color: {{text}}; }
QLabel#SectionTitle { font-size: 17px; font-weight: 600; color: {{text}}; }
QLabel#Hint { color: {{muted}}; font-size: 12px; font-weight: 400; }
QLabel#Sub { color: {{subText}}; font-size: 14px; font-weight: 400; }
QWidget#TopBar QLabel#Hint { color: #CCCCCC; font-size: 12px; }
)CSS");
    return substituteTokens(raw, t, checkUrl, arrowUrl);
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
    p.setColor(QPalette::PlaceholderText, t.muted);
    p.setColor(QPalette::Mid, t.border);
    p.setColor(QPalette::Dark, t.border);
    p.setColor(QPalette::Light, t.cardBg);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, t.muted);
    p.setColor(QPalette::Disabled, QPalette::Text, t.muted);
    p.setColor(QPalette::Disabled, QPalette::WindowText, t.muted);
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
            path.moveTo(7.4, 4.2);
            path.lineTo(16.6, 4.2);
            path.quadTo(20.6, 4.2, 20.6, 8.2);
            path.lineTo(20.6, 13.4);
            path.quadTo(20.6, 17.4, 16.6, 17.4);
            path.lineTo(11.3, 17.4);
            path.lineTo(7.3, 20.4);
            path.quadTo(6.6, 20.8, 6.7, 19.7);
            path.lineTo(7.0, 17.4);
            path.quadTo(3.4, 17.2, 3.4, 13.4);
            path.lineTo(3.4, 8.2);
            path.quadTo(3.4, 4.2, 7.4, 4.2);
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case Icon::ChatFilled: {
            QPainterPath path;
            path.moveTo(7.4, 4.0);
            path.lineTo(16.6, 4.0);
            path.quadTo(20.8, 4.0, 20.8, 8.2);
            path.lineTo(20.8, 13.4);
            path.quadTo(20.8, 17.6, 16.6, 17.6);
            path.lineTo(11.3, 17.6);
            path.lineTo(7.2, 20.6);
            path.quadTo(6.4, 21.0, 6.5, 19.8);
            path.lineTo(6.8, 17.6);
            path.quadTo(3.2, 17.4, 3.2, 13.4);
            path.lineTo(3.2, 8.2);
            path.quadTo(3.2, 4.0, 7.4, 4.0);
            path.closeSubpath();
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawPath(path);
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
        case Icon::ContactsFilled: {
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawEllipse(QPointF(9.5, 8.0), 3.3, 3.3);
            QPainterPath body;
            body.moveTo(3.4, 19.6);
            body.cubicTo(3.4, 14.4, 15.6, 14.4, 15.6, 19.6);
            body.closeSubpath();
            p.drawPath(body);
            p.drawEllipse(QPointF(16.6, 9.2), 2.4, 2.4);
            QPainterPath b2;
            b2.moveTo(15.0, 14.3);
            b2.cubicTo(18.8, 14.1, 21.0, 16.3, 21.0, 19.6);
            b2.lineTo(15.8, 19.6);
            b2.cubicTo(15.8, 17.3, 15.4, 15.6, 15.0, 14.3);
            b2.closeSubpath();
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
        case Icon::FolderFilled: {
            QPainterPath path;
            path.moveTo(3.0, 6.8);
            path.quadTo(3.0, 5.0, 4.8, 5.0);
            path.lineTo(9.3, 5.0);
            path.quadTo(10.2, 5.0, 10.9, 5.9);
            path.lineTo(12.0, 7.4);
            path.lineTo(19.2, 7.4);
            path.quadTo(21.0, 7.4, 21.0, 9.2);
            path.lineTo(21.0, 17.6);
            path.quadTo(21.0, 19.4, 19.2, 19.4);
            path.lineTo(4.8, 19.4);
            path.quadTo(3.0, 19.4, 3.0, 17.6);
            path.closeSubpath();
            p.setPen(Qt::NoPen);
            p.setBrush(c);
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
        case Icon::SettingsFilled: {
            QPainterPath gear;
            const int teeth = 8;
            const double rOut = 9.2;
            const double rIn = 6.8;
            const double step = (2.0 * M_PI) / teeth;
            for (int i = 0; i < teeth; ++i) {
                const double a0 = i * step - 0.21;
                const double a1 = i * step + 0.21;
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
            QPainterPath hole;
            hole.addEllipse(QPointF(12.0, 12.0), 3.0, 3.0);
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawPath(gear.subtracted(hole));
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
            p.save();
            p.translate(12, 12);
            p.rotate(42.0);
            p.translate(-12, -12);
            p.setPen(QPen(c, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawLine(QPointF(8.6, 5.2), QPointF(15.4, 5.2));
            p.drawLine(QPointF(10.0, 5.2), QPointF(9.2, 10.2));
            p.drawLine(QPointF(14.0, 5.2), QPointF(14.8, 10.2));
            p.drawLine(QPointF(7.2, 13.0), QPointF(16.8, 13.0));
            p.drawLine(QPointF(9.2, 10.2), QPointF(7.2, 13.0));
            p.drawLine(QPointF(14.8, 10.2), QPointF(16.8, 13.0));
            p.drawLine(QPointF(12.0, 13.0), QPointF(12.0, 19.2));
            p.restore();
            break;
        }
        case Icon::PinFilled: {
            p.save();
            p.translate(12, 12);
            p.rotate(42.0);
            p.translate(-12, -12);
            QPainterPath head;
            head.moveTo(8.6, 5.0);
            head.lineTo(15.4, 5.0);
            head.lineTo(14.7, 10.0);
            head.lineTo(17.0, 13.2);
            head.lineTo(7.0, 13.2);
            head.lineTo(9.3, 10.0);
            head.closeSubpath();
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawPath(head);
            p.setPen(QPen(c, 1.7, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(12.0, 13.0), QPointF(12.0, 19.4));
            p.restore();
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
        case Icon::Sun: {
            p.drawEllipse(QPointF(12, 12), 4.1, 4.1);
            p.drawLine(QPointF(12, 2.6), QPointF(12, 4.9));
            p.drawLine(QPointF(12, 19.1), QPointF(12, 21.4));
            p.drawLine(QPointF(2.6, 12), QPointF(4.9, 12));
            p.drawLine(QPointF(19.1, 12), QPointF(21.4, 12));
            p.drawLine(QPointF(5.4, 5.4), QPointF(7.0, 7.0));
            p.drawLine(QPointF(17.0, 17.0), QPointF(18.6, 18.6));
            p.drawLine(QPointF(18.6, 5.4), QPointF(17.0, 7.0));
            p.drawLine(QPointF(7.0, 17.0), QPointF(5.4, 18.6));
            break;
        }
        case Icon::Moon: {
            QPainterPath moon;
            moon.addEllipse(QRectF(3.0, 3.4, 16.8, 16.8));
            QPainterPath cut;
            cut.addEllipse(QRectF(8.8, 1.2, 15.6, 15.6));
            moon = moon.subtracted(cut);
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawPath(moon);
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

    // Apple-style flat Action Blue squircle with a single white speech bubble glyph.
    QPainterPath squircle;
    squircle.addRoundedRect(QRectF(2, 2, 60, 60), 15.0, 15.0);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#0066CC"));
    p.drawPath(squircle);

    QPainterPath bubble;
    bubble.addRoundedRect(QRectF(13, 16, 38, 27), 13, 13);
    QPainterPath tail;
    tail.moveTo(19, 39);
    tail.lineTo(17, 49);
    tail.lineTo(28, 42);
    tail.closeSubpath();
    bubble = bubble.united(tail);
    p.setBrush(QColor("#FFFFFF"));
    p.drawPath(bubble);

    p.setBrush(QColor("#0066CC"));
    for (qreal x : {23.5, 32.0, 40.5}) p.drawEllipse(QPointF(x, 29.5), 2.5, 2.5);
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
    const auto& t = ThemeManager::instance().theme();
    const qreal dpr = 2.0;
    QPixmap pm(qRound(w * dpr), qRound(h * dpr));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QString ext = QFileInfo(fileName).suffix().toUpper();
    const QRectF body(1.0, 1.0, w - 2.0, h - 2.0);
    const qreal fold = qMin(w, h) * 0.24;
    QPainterPath doc;
    doc.moveTo(5, 1);
    doc.lineTo(w - fold - 1, 1);
    doc.lineTo(w - 1, fold + 1);
    doc.lineTo(w - 1, h - 5);
    doc.quadTo(w - 1, h - 1, w - 5, h - 1);
    doc.lineTo(5, h - 1);
    doc.quadTo(1, h - 1, 1, h - 5);
    doc.lineTo(1, 5);
    doc.quadTo(1, 1, 5, 1);
    doc.closeSubpath();
    p.setPen(QPen(t.controlBorder, 1.0));
    p.setBrush(t.dark ? QColor("#272729") : QColor("#FFFFFF"));
    p.drawPath(doc);

    QPainterPath corner;
    corner.moveTo(w - fold - 1, 1);
    corner.lineTo(w - fold - 1, fold + 1);
    corner.lineTo(w - 1, fold + 1);
    p.setBrush(t.dark ? QColor("#2A2A2C") : QColor("#F5F5F7"));
    p.drawPath(corner);

    const QString label = ext.isEmpty() ? QStringLiteral("FILE") : ext.left(4);
    QFont f;
    f.setFamilies({QStringLiteral("Inter"), QStringLiteral("Segoe UI")});
    f.setPixelSize(label.size() >= 4 ? qMax(8, w / 4) : qMax(9, w / 3 - 1));
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    p.setPen(t.accent);
    p.drawText(QRectF(2, h * 0.40, w - 4, h * 0.48), Qt::AlignCenter, label);
    Q_UNUSED(body);
    return pm;
}

QColor colorForId(const QString& id) {
    Q_UNUSED(id);
    const auto& t = ThemeManager::instance().theme();
    return t.dark ? QColor("#333336") : QColor("#E9E9ED");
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
        {QStringLiteral("preset:17"), QStringLiteral("呆萌棕熊"), QStringLiteral(":/avatars/avatar_17.png")},
        {QStringLiteral("preset:18"), QStringLiteral("粉嫩小猪"), QStringLiteral(":/avatars/avatar_18.png")},
        {QStringLiteral("preset:19"), QStringLiteral("元气小蛙"), QStringLiteral(":/avatars/avatar_19.png")},
        {QStringLiteral("preset:20"), QStringLiteral("软萌小鸡"), QStringLiteral(":/avatars/avatar_20.png")},
        {QStringLiteral("preset:21"), QStringLiteral("俏皮小蜜蜂"), QStringLiteral(":/avatars/avatar_21.png")},
        {QStringLiteral("preset:22"), QStringLiteral("软萌小虎"), QStringLiteral(":/avatars/avatar_22.png")},
        {QStringLiteral("preset:23"), QStringLiteral("暖心小狮"), QStringLiteral(":/avatars/avatar_23.png")},
        {QStringLiteral("preset:24"), QStringLiteral("智慧猫头鹰"), QStringLiteral(":/avatars/avatar_24.png")},
        {QStringLiteral("preset:25"), QStringLiteral("圆滚仓鼠"), QStringLiteral(":/avatars/avatar_25.png")},
        {QStringLiteral("preset:26"), QStringLiteral("软云小羊"), QStringLiteral(":/avatars/avatar_26.png")},
        {QStringLiteral("preset:27"), QStringLiteral("雪地北极熊"), QStringLiteral(":/avatars/avatar_27.png")},
        {QStringLiteral("preset:28"), QStringLiteral("活泼小猴"), QStringLiteral(":/avatars/avatar_28.png")},
        {QStringLiteral("preset:29"), QStringLiteral("萌萌小鸭"), QStringLiteral(":/avatars/avatar_29.png")},
        {QStringLiteral("preset:30"), QStringLiteral("机灵浣熊"), QStringLiteral(":/avatars/avatar_30.png")},
        {QStringLiteral("preset:31"), QStringLiteral("红颊小牛"), QStringLiteral(":/avatars/avatar_31.png")},
        {QStringLiteral("preset:32"), QStringLiteral("呆萌章鱼"), QStringLiteral(":/avatars/avatar_32.png")},
        {QStringLiteral("preset:33"), QStringLiteral("萌趣小恐龙"), QStringLiteral(":/avatars/avatar_33.png")},
        {QStringLiteral("preset:34"), QStringLiteral("软萌小象"), QStringLiteral(":/avatars/avatar_34.png")},
        {QStringLiteral("preset:35"), QStringLiteral("星际火箭"), QStringLiteral(":/avatars/avatar_35.png")},
        {QStringLiteral("preset:36"), QStringLiteral("弯月星辰"), QStringLiteral(":/avatars/avatar_36.png")},
        {QStringLiteral("preset:37"), QStringLiteral("土星环游"), QStringLiteral(":/avatars/avatar_37.png")},
        {QStringLiteral("preset:38"), QStringLiteral("暖阳晴天"), QStringLiteral(":/avatars/avatar_38.png")},
        {QStringLiteral("preset:39"), QStringLiteral("萌趣幽灵"), QStringLiteral(":/avatars/avatar_39.png")},
        {QStringLiteral("preset:40"), QStringLiteral("丸子女孩"), QStringLiteral(":/avatars/avatar_40.png")},
        {QStringLiteral("preset:41"), QStringLiteral("元气牛油果"), QStringLiteral(":/avatars/avatar_41.png")},
        {QStringLiteral("preset:42"), QStringLiteral("夏日西瓜"), QStringLiteral(":/avatars/avatar_42.png")},
        {QStringLiteral("preset:43"), QStringLiteral("复古相机"), QStringLiteral(":/avatars/avatar_43.png")},
        {QStringLiteral("preset:44"), QStringLiteral("掌机玩家"), QStringLiteral(":/avatars/avatar_44.png")},
        {QStringLiteral("preset:45"), QStringLiteral("盆栽仙人掌"), QStringLiteral(":/avatars/avatar_45.png")},
        {QStringLiteral("preset:46"), QStringLiteral("彩色热气球"), QStringLiteral(":/avatars/avatar_46.png")},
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
        const auto& list = presetAvatars();
        for (int idx = 0; idx < list.size(); ++idx) {
            const auto& p = list.at(idx);
            if (p.id == s) {
                QPixmap pm(p.resourcePath);
                if (!pm.isNull()) return pm;
                // Fallback synthesized badge if Qt resource was not compiled in yet.
                QPixmap fb(160, 160);
                fb.fill(Qt::transparent);
                QPainter painter(&fb);
                painter.setRenderHint(QPainter::Antialiasing, true);
                const QColor c1 = QColor::fromHsl((idx * 23 + 195) % 360, 175, 132);
                const QColor c2 = QColor::fromHsl((idx * 23 + 228) % 360, 195, 96);
                QLinearGradient grad(0, 0, 160, 160);
                grad.setColorAt(0.0, c1);
                grad.setColorAt(1.0, c2);
                painter.setPen(Qt::NoPen);
                painter.setBrush(grad);
                painter.drawRoundedRect(QRectF(0, 0, 160, 160), 28, 28);
                painter.setBrush(QColor(255, 255, 255, 42));
                painter.drawEllipse(QPointF(120, 38), 46, 46);
                painter.setPen(Qt::white);
                QFont f = painter.font();
                f.setPixelSize(56);
                f.setWeight(QFont::DemiBold);
                painter.setFont(f);
                painter.drawText(fb.rect(), Qt::AlignCenter, p.label.left(1));
                return fb;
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
    clip.addEllipse(QRectF(0.5, 0.5, size - 1.0, size - 1.0));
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
    const auto& th = ThemeManager::instance().theme();
    const QColor base = colorForId(id);
    QPainterPath path;
    path.addEllipse(r.adjusted(0.5, 0.5, -0.5, -0.5));
    p.fillPath(path, base);
    p.setPen(th.dark ? QColor("#F5F5F7") : QColor("#1D1D1F"));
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
    bg.addEllipse(QRectF(0.5, 0.5, size - 1.0, size - 1.0));
    p.fillPath(bg, QColor(0, 0, 0, 26));
    QStringList ids = memberIds;
    if (ids.isEmpty()) ids << QStringLiteral("group");
    const int n = qMin(ids.size(), 9);
    if (n == 1) {
        p.save();
        QPainterPath clip;
        clip.addEllipse(QRectF(0.5, 0.5, size - 1.0, size - 1.0));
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
        path.addEllipse(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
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
        const auto& th = ThemeManager::instance().theme();
        const QColor base = colorForId(id_);
        QPainterPath path;
        path.addEllipse(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
        p.fillPath(path, base);
        p.setPen(th.dark ? QColor("#F5F5F7") : QColor("#1D1D1F"));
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

ElidedLabel::ElidedLabel(QWidget* parent) : QWidget(parent), color_(QColor("#1D1D1F")) {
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

StyledComboBox::StyledComboBox(QWidget* parent) : QComboBox(parent) {
    setCursor(Qt::PointingHandCursor);
    setMaxVisibleItems(8);
    auto* lv = new QListView(this);
    lv->setUniformItemSizes(true);
    lv->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    lv->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    lv->setAutoFillBackground(true);
    lv->viewport()->setAutoFillBackground(true);
    setView(lv);
    refreshTheme();
}

void StyledComboBox::refreshTheme() {
    const Theme& t = ThemeManager::instance().theme();
    const QString arrowUrl = comboArrowPngUrl(t.subText);

    QPalette comboPal = palette();
    comboPal.setColor(QPalette::Window, t.searchBg);
    comboPal.setColor(QPalette::Base, t.cardBg);
    comboPal.setColor(QPalette::Button, t.searchBg);
    comboPal.setColor(QPalette::Text, t.text);
    comboPal.setColor(QPalette::ButtonText, t.text);
    comboPal.setColor(QPalette::WindowText, t.text);
    comboPal.setColor(QPalette::Highlight, t.accent);
    comboPal.setColor(QPalette::HighlightedText, Qt::white);
    setPalette(comboPal);

    if (auto* v = view()) {
        QPalette vp = v->palette();
        vp.setColor(QPalette::Window, t.cardBg);
        vp.setColor(QPalette::Base, t.cardBg);
        vp.setColor(QPalette::AlternateBase, t.hoverBg);
        vp.setColor(QPalette::Text, t.text);
        vp.setColor(QPalette::WindowText, t.text);
        vp.setColor(QPalette::Button, t.cardBg);
        vp.setColor(QPalette::ButtonText, t.text);
        vp.setColor(QPalette::Highlight, t.accent);
        vp.setColor(QPalette::HighlightedText, Qt::white);
        v->setPalette(vp);
        if (v->viewport()) {
            v->viewport()->setPalette(vp);
        }
        if (auto* popup = v->window(); popup && popup != window()) {
            popup->setAttribute(Qt::WA_TranslucentBackground, false);
            popup->setAutoFillBackground(true);
            popup->setPalette(vp);
        }
    }

    setStyleSheet(QStringLiteral(
        "QComboBox { combobox-popup: 0; background: %7; color: %2; border: 1px solid %4; "
        "border-radius: 20px; padding: 6px 30px 6px 14px; min-height: 28px; }"
        "QComboBox:hover { border-color: %3; }"
        "QComboBox:focus { border: 1px solid %5; }"
        "QComboBox::drop-down { border: none; width: 24px; background: transparent; subcontrol-origin: padding; subcontrol-position: top right; }"
        "QComboBox::down-arrow { image: url(\"%6\"); width: 10px; height: 10px; }"
        "QComboBox QAbstractItemView { background: %7; color: %2; border: 1px solid %3; border-radius: 12px; "
        "padding: 4px; selection-background-color: %5; selection-color: #FFFFFF; outline: none; }"
        "QComboBox QAbstractItemView::item { padding: 7px 10px; border-radius: 8px; min-height: 24px; color: %2; background: transparent; }"
        "QComboBox QAbstractItemView::item:hover { background: %8; color: %2; }"
        "QComboBox QAbstractItemView::item:selected { background: %5; color: #FFFFFF; }"
        "QComboBoxPrivateContainer { background: %7; border: 1px solid %3; border-radius: 12px; }")
                      .arg(t.searchBg.name(), t.text.name(), t.border.name(),
                           t.controlBorder.name(), t.accent.name(), arrowUrl,
                           t.cardBg.name(), t.hoverBg.name()));
    update();
}

void StyledComboBox::showPopup() {
    refreshTheme();
    QComboBox::showPopup();
    if (auto* v = view()) {
        if (auto* popup = v->window(); popup && popup != window()) {
            popup->setAttribute(Qt::WA_TranslucentBackground, false);
            popup->setAutoFillBackground(true);
            popup->setPalette(v->palette());
            if (!(popup->windowFlags() & Qt::NoDropShadowWindowHint)) {
                popup->setWindowFlags(popup->windowFlags() | Qt::NoDropShadowWindowHint);
                popup->show();
            }
        }
    }
}

} // namespace lanwechat::ui
