#include "ui_common.hpp"

#include <QFont>
#include <QFontMetrics>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QStringList>
#include <QtMath>

namespace lanwechat::ui {

Theme Theme::light() {
    Theme t;
    t.name = QStringLiteral("light");
    t.windowBg = QColor("#F2F2F7");
    t.sidebarBg = QColor("#2C2C2E");
    t.sidebarHover = QColor("#3A3A3C");
    t.sidebarActive = QColor("#48484A");
    t.panelBg = QColor("#FFFFFF");
    t.chatBg = QColor("#F2F2F7");
    t.inputBg = QColor("#FFFFFF");
    t.searchBg = QColor("#E9E9ED");
    t.hoverBg = QColor("#F2F2F7");
    t.selectedBg = QColor("#E5E5EA");
    t.text = QColor("#1D1D1F");
    t.subText = QColor("#6E6E73");
    t.muted = QColor("#6E6E73");
    t.accent = QColor("#07C160");
    t.accentHover = QColor("#06AD56");
    t.accentSoft = QColor("#E3F7EC");
    t.border = QColor("#D9D9DE");
    t.divider = QColor("#E5E5EA");
    t.danger = QColor("#D70015");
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
    t.windowBg = QColor("#000000");
    t.sidebarBg = QColor("#1C1C1E");
    t.sidebarHover = QColor("#2C2C2E");
    t.sidebarActive = QColor("#3A3A3C");
    t.panelBg = QColor("#1C1C1E");
    t.chatBg = QColor("#000000");
    t.inputBg = QColor("#1C1C1E");
    t.searchBg = QColor("#2C2C2E");
    t.hoverBg = QColor("#2C2C2E");
    t.selectedBg = QColor("#3A3A3C");
    t.text = QColor("#F5F5F7");
    t.subText = QColor("#AEAEB2");
    t.muted = QColor("#8E8E93");
    t.accent = QColor("#30D158");
    t.accentHover = QColor("#4ADE80");
    t.accentSoft = QColor("#12351F");
    t.border = QColor("#38383A");
    t.divider = QColor("#2C2C2E");
    t.danger = QColor("#FF6961");
    t.badge = QColor("#FF453A");
    t.bubbleMine = QColor("#30D158");
    t.bubbleOther = QColor("#2C2C2E");
    t.bubbleTextMine = QColor("#0B0B0B");
    t.bubbleTextOther = QColor("#F5F5F7");
    t.cardBg = QColor("#1C1C1E");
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

QString appStyleSheet(const Theme& t) {
    return QStringLiteral(R"(
QWidget { color: %1; font-family: "Microsoft YaHei UI", "Microsoft YaHei", "PingFang SC", sans-serif; font-size: 13px; }
QWidget#Root { background: %2; border-radius: 14px; }
QWidget#LoginCard { background: %7; border: 1px solid %5; border-radius: 16px; }
QWidget#NavBar { background: %3; }
QWidget#SessionPanel { background: %4; border: none; border-right: none; border-top-left-radius: 14px; border-bottom-left-radius: 14px; }
QWidget#ChatPanel { background: %6; border-top-right-radius: 14px; border-bottom-right-radius: 14px; }
QWidget#ChatTitleBar { background: %4; border: none; border-bottom: none; border-top-right-radius: 14px; }
QWidget#InputPanel { background: %6; border: none; border-top: none; }
QWidget#StagedBar { background: %10; border: 1px solid %5; border-radius: 10px; }
QListWidget#StagedList { background: transparent; border: none; }
QListWidget#StagedList::item { border: none; background: transparent; }
QWidget#SearchHeader { background: %4; }
QWidget#SettingsPage, QWidget#FilesPage, QWidget#ContactsPage { background: %6; }
QWidget#SettingsCard, QWidget#FileCard, QWidget#ContactCard { background: %7; border: 1px solid %5; border-radius: 12px; }
QWidget#ReplyBanner { background: %8; border-left: 3px solid %9; border-radius: 8px; }
QWidget#Toast { background: rgba(0,0,0,0.82); border-radius: 10px; }

QLineEdit, QTextEdit, QPlainTextEdit { background: transparent; border: none; selection-background-color: %9; selection-color: white; placeholder-text-color: %21; }
QLineEdit#SearchBox { background: %10; border-radius: 8px; padding: 7px 10px 7px 30px; color: %1; }
QLineEdit#SearchBox:focus { background: %11; border: 1px solid %9; }
QLineEdit#FormInput { background: %10; border: 1px solid %5; border-radius: 8px; padding: 9px 12px; }
QLineEdit#FormInput:focus { border: 1px solid %9; }
QTextEdit#ChatInput { background: %10; border: 1px solid transparent; border-radius: 12px; padding: 9px 12px; color: %1; font-size: 14px; }
QTextEdit#ChatInput:focus { background: %10; border: 1px solid transparent; }

QPushButton#Primary { background: %9; color: white; border: none; border-radius: 8px; padding: 10px 22px; font-size: 14px; font-weight: 600; }
QPushButton#Primary:hover { background: %12; }
QPushButton#Primary:disabled { background: %13; color: %14; }
QPushButton#Primary:pressed { padding-top: 11px; padding-bottom: 9px; }
QPushButton#Ghost { background: transparent; color: %1; border: 1px solid %5; border-radius: 8px; padding: 7px 14px; }
QPushButton#Ghost:hover { background: %11; }
QPushButton#Danger { background: transparent; color: %15; border: 1px solid %15; border-radius: 8px; padding: 7px 14px; }
QPushButton#Danger:hover { background: rgba(250,81,81,0.12); }
QPushButton#Link { background: transparent; border: none; color: %16; padding: 2px 4px; }
QPushButton#Link:hover { text-decoration: underline; }

QToolButton { background: transparent; border: none; border-radius: 6px; padding: 4px; }
QToolButton:hover { background: %11; }
QToolButton:pressed { background: %17; }
QToolButton#NavButton { border-radius: 10px; padding: 8px; }
QToolButton#NavButton:hover { background: %18; }
QToolButton#NavButton:checked { background: %19; }
QToolButton#TitleButton { border-radius: 8px; padding: 0px; }
QToolButton#TitleButton:hover { background: %11; }
QToolButton#CloseButton:hover { background: #E81123; }

QListView { background: transparent; border: none; outline: none; }
QListView#SessionList::item { border: none; }
QListView#MessageList { background: %6; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px 2px 2px 0; }
QScrollBar::handle:vertical { background: %20; min-height: 32px; border-radius: 4px; }
QScrollBar::handle:vertical:hover { background: %14; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: none; }
QScrollBar:horizontal { height: 10px; background: transparent; }
QScrollBar::handle:horizontal { background: %20; border-radius: 4px; }

QMenu { background: %7; border: 1px solid %5; border-radius: 10px; padding: 6px; min-width: 120px; }
QMenu::item { padding: 7px 18px; border-radius: 6px; }
QMenu::item:selected { background: %11; }
QMenu::separator { height: 1px; background: %5; margin: 4px 8px; }

QCheckBox { spacing: 8px; }
QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid %14; border-radius: 4px; background: transparent; }
QCheckBox::indicator:checked { background: %9; border-color: %9; image: none; }
QComboBox { background: %10; border: 1px solid %5; border-radius: 8px; padding: 7px 10px; }
QComboBox::drop-down { border: none; width: 20px; }
QComboBox QAbstractItemView { background: %7; border: 1px solid %5; selection-background-color: %11; }

QDialog { background: %4; }
QToolTip { background: %7; color: %1; border: 1px solid %5; padding: 5px 8px; border-radius: 6px; }
QProgressBar { background: %10; border: none; border-radius: 3px; height: 5px; text-align: center; }
QProgressBar::chunk { background: %9; border-radius: 3px; }
QLabel#PageTitle { font-size: 22px; font-weight: 600; }
QLabel#SectionTitle { font-size: 15px; font-weight: 600; }
QLabel#Hint { color: %21; font-size: 12px; }
QLabel#Sub { color: %21; font-size: 12px; }
)")
        .arg(t.text.name(), t.windowBg.name(), t.sidebarBg.name(), t.panelBg.name(),
             t.border.name(), t.chatBg.name(), t.cardBg.name(), t.accentSoft.name(),
             t.accent.name(), t.searchBg.name(), t.hoverBg.name(), t.accentHover.name(),
             t.border.name(), t.muted.name(), t.danger.name(), t.accent.name(),
             t.selectedBg.name(), t.sidebarHover.name(), t.sidebarActive.name(), t.border.name(),
             t.subText.name(), t.muted.name());
}

static void drawIconShape(QPainter& p, Icon icon, const QColor& c) {
    QPen pen(c, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    switch (icon) {
        case Icon::Chat: {
            QPainterPath path;
            path.addRoundedRect(QRectF(3, 4, 18, 13), 4, 4);
            p.drawPath(path);
            QPainterPath tail;
            tail.moveTo(7.5, 17);
            tail.lineTo(7.5, 21);
            tail.lineTo(12.5, 17);
            p.drawPath(tail);
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            for (int i = 0; i < 3; ++i) p.drawEllipse(QPointF(8.2 + i * 3.9, 10.5), 1.05, 1.05);
            break;
        }
        case Icon::Contacts: {
            p.drawEllipse(QPointF(9.2, 8.6), 3.2, 3.2);
            QPainterPath body;
            body.moveTo(3.2, 19.6);
            body.cubicTo(3.2, 14.6, 15.2, 14.6, 15.2, 19.6);
            p.drawPath(body);
            p.drawArc(QRectF(14.2, 5.8, 5.6, 5.6), -70 * 16, 220 * 16);
            QPainterPath b2;
            b2.moveTo(16.8, 14.4);
            b2.cubicTo(20.4, 14.8, 21.4, 17.4, 21.4, 19.6);
            p.drawPath(b2);
            break;
        }
        case Icon::Folder: {
            QPainterPath path;
            path.moveTo(3, 7);
            path.lineTo(9, 7);
            path.lineTo(11, 9.2);
            path.lineTo(21, 9.2);
            path.lineTo(21, 19);
            path.lineTo(3, 19);
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case Icon::Settings: {
            p.drawEllipse(QPointF(12, 12), 3.1, 3.1);
            for (int i = 0; i < 8; ++i) {
                const double a = i * M_PI / 4.0;
                p.drawLine(QPointF(12 + std::cos(a) * 5.6, 12 + std::sin(a) * 5.6),
                           QPointF(12 + std::cos(a) * 8.4, 12 + std::sin(a) * 8.4));
            }
            break;
        }
        case Icon::Search: {
            p.drawEllipse(QPointF(10.6, 10.6), 6.1, 6.1);
            p.drawLine(QPointF(15.2, 15.2), QPointF(20.6, 20.6));
            break;
        }
        case Icon::Plus:
            p.drawLine(QPointF(12, 4.5), QPointF(12, 19.5));
            p.drawLine(QPointF(4.5, 12), QPointF(19.5, 12));
            break;
        case Icon::Minus:
            p.drawLine(QPointF(4.5, 12), QPointF(19.5, 12));
            break;
        case Icon::Close:
            p.drawLine(QPointF(5.5, 5.5), QPointF(18.5, 18.5));
            p.drawLine(QPointF(18.5, 5.5), QPointF(5.5, 18.5));
            break;
        case Icon::Maximize:
            p.drawRect(QRectF(5.5, 5.5, 13, 13));
            break;
        case Icon::Restore:
            p.drawRect(QRectF(5.5, 8.5, 10, 10));
            p.drawLine(QPointF(8.5, 8.5), QPointF(8.5, 5.5));
            p.drawLine(QPointF(8.5, 5.5), QPointF(18.5, 5.5));
            p.drawLine(QPointF(18.5, 5.5), QPointF(18.5, 15.5));
            p.drawLine(QPointF(15.5, 15.5), QPointF(18.5, 15.5));
            break;
        case Icon::Emoji: {
            p.drawEllipse(QPointF(12, 12), 8.4, 8.4);
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(9.2, 9.8), 1.05, 1.05);
            p.drawEllipse(QPointF(14.8, 9.8), 1.05, 1.05);
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            p.drawArc(QRectF(7.8, 9.8, 8.4, 7.2), 200 * 16, 140 * 16);
            break;
        }
        case Icon::Scissors: {
            p.drawEllipse(QPointF(7, 18), 2.4, 2.4);
            p.drawEllipse(QPointF(17, 18), 2.4, 2.4);
            p.drawLine(QPointF(8.7, 15.9), QPointF(18.4, 4.6));
            p.drawLine(QPointF(15.3, 15.9), QPointF(5.6, 4.6));
            break;
        }
        case Icon::FileSend: {
            QPainterPath path;
            path.moveTo(5, 3.5);
            path.lineTo(14, 3.5);
            path.lineTo(19, 8.5);
            path.lineTo(19, 20.5);
            path.lineTo(5, 20.5);
            path.closeSubpath();
            p.drawPath(path);
            p.drawLine(QPointF(14, 3.5), QPointF(14, 8.5));
            p.drawLine(QPointF(14, 8.5), QPointF(19, 8.5));
            p.drawLine(QPointF(8, 14), QPointF(15, 14));
            p.drawLine(QPointF(8, 17), QPointF(13, 17));
            break;
        }
        case Icon::More:
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            for (int i = 0; i < 3; ++i) p.drawEllipse(QPointF(6 + i * 6, 12), 1.6, 1.6);
            break;
        case Icon::Back:
            p.drawLine(QPointF(14.5, 5), QPointF(7.5, 12));
            p.drawLine(QPointF(7.5, 12), QPointF(14.5, 19));
            break;
        case Icon::Send: {
            QPainterPath path;
            path.moveTo(3.5, 12);
            path.lineTo(20.5, 4);
            path.lineTo(14.5, 20);
            path.lineTo(11.2, 13.2);
            path.closeSubpath();
            p.drawPath(path);
            p.drawLine(QPointF(11.2, 13.2), QPointF(20.5, 4));
            break;
        }
        case Icon::Image: {
            p.drawRoundedRect(QRectF(3.5, 4.5, 17, 15), 2.5, 2.5);
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(8.4, 9.2), 1.5, 1.5);
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            QPainterPath path;
            path.moveTo(5, 18);
            path.lineTo(10, 12.5);
            path.lineTo(13.5, 16);
            path.lineTo(16.5, 13);
            path.lineTo(19.5, 17);
            p.drawPath(path);
            break;
        }
        case Icon::File: {
            QPainterPath path;
            path.moveTo(6, 3.5);
            path.lineTo(14.5, 3.5);
            path.lineTo(19, 8);
            path.lineTo(19, 20.5);
            path.lineTo(6, 20.5);
            path.closeSubpath();
            p.drawPath(path);
            p.drawLine(QPointF(14.5, 3.5), QPointF(14.5, 8));
            p.drawLine(QPointF(14.5, 8), QPointF(19, 8));
            break;
        }
        case Icon::Download:
            p.drawLine(QPointF(12, 4), QPointF(12, 15));
            p.drawLine(QPointF(7.5, 10.8), QPointF(12, 15.3));
            p.drawLine(QPointF(16.5, 10.8), QPointF(12, 15.3));
            p.drawLine(QPointF(4.5, 19.5), QPointF(19.5, 19.5));
            break;
        case Icon::Pause:
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(QRectF(7, 5, 3.2, 14), 1.2, 1.2);
            p.drawRoundedRect(QRectF(13.8, 5, 3.2, 14), 1.2, 1.2);
            break;
        case Icon::Play: {
            QPainterPath path;
            path.moveTo(7.5, 4.5);
            path.lineTo(19, 12);
            path.lineTo(7.5, 19.5);
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case Icon::Retry: {
            p.drawArc(QRectF(4.5, 4.5, 15, 15), 40 * 16, 280 * 16);
            QPainterPath path;
            path.moveTo(18.5, 4);
            path.lineTo(19.5, 9.6);
            path.lineTo(14, 9);
            p.drawPath(path);
            break;
        }
        case Icon::Trash:
            p.drawLine(QPointF(4, 6.5), QPointF(20, 6.5));
            p.drawLine(QPointF(9, 6.5), QPointF(9, 4.2));
            p.drawLine(QPointF(9, 4.2), QPointF(15, 4.2));
            p.drawLine(QPointF(15, 4.2), QPointF(15, 6.5));
            p.drawRoundedRect(QRectF(6, 6.5, 12, 14), 1.5, 1.5);
            p.drawLine(QPointF(10, 10), QPointF(10, 17));
            p.drawLine(QPointF(14, 10), QPointF(14, 17));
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
            path.moveTo(9, 3.5);
            path.lineTo(15, 3.5);
            path.lineTo(14.2, 9);
            path.lineTo(18, 13);
            path.lineTo(13, 13);
            path.lineTo(13, 20.5);
            path.lineTo(11, 20.5);
            path.lineTo(11, 13);
            path.lineTo(6, 13);
            path.lineTo(9.8, 9);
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
            p.drawLine(QPointF(4.5, 12.5), QPointF(9.5, 17.5));
            p.drawLine(QPointF(9.5, 17.5), QPointF(19.5, 6.5));
            break;
        case Icon::Shield: {
            QPainterPath path;
            path.moveTo(12, 3);
            path.cubicTo(15, 4.6, 18, 5.4, 20, 5.6);
            path.lineTo(20, 11.5);
            path.cubicTo(20, 16.4, 16.5, 19.8, 12, 21.5);
            path.cubicTo(7.5, 19.8, 4, 16.4, 4, 11.5);
            path.lineTo(4, 5.6);
            path.cubicTo(6, 5.4, 9, 4.6, 12, 3);
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case Icon::Camera: {
            p.drawRoundedRect(QRectF(3.5, 7, 17, 12.5), 2.2, 2.2);
            p.drawEllipse(QPointF(12, 13.2), 3.6, 3.6);
            p.drawLine(QPointF(8.5, 7), QPointF(9.8, 4.5));
            p.drawLine(QPointF(9.8, 4.5), QPointF(14.2, 4.5));
            p.drawLine(QPointF(14.2, 4.5), QPointF(15.5, 7));
            break;
        }
        case Icon::Video: {
            p.drawRoundedRect(QRectF(3, 6, 12.5, 12), 2, 2);
            QPainterPath path;
            path.moveTo(15.5, 10);
            path.lineTo(21, 7);
            path.lineTo(21, 17);
            path.lineTo(15.5, 14);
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
            p.drawEllipse(QPointF(12, 17), 1.4, 1.4);
            break;
        }
        case Icon::WifiOff: {
            p.drawArc(QRectF(3.5, 3.5, 17, 17), 45 * 16, 90 * 16);
            p.drawArc(QRectF(7, 7, 10, 10), 45 * 16, 90 * 16);
            p.setBrush(c);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(12, 17), 1.4, 1.4);
            p.setPen(QPen(c, 1.8, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(4, 4), QPointF(20, 20));
            break;
        }
        case Icon::ArrowDown:
            p.drawLine(QPointF(12, 4), QPointF(12, 19));
            p.drawLine(QPointF(6, 13), QPointF(12, 19));
            p.drawLine(QPointF(18, 13), QPointF(12, 19));
            break;
        case Icon::Edit:
            p.drawLine(QPointF(4, 20), QPointF(5.2, 15.2));
            p.drawLine(QPointF(5.2, 15.2), QPointF(16, 4.4));
            p.drawLine(QPointF(16, 4.4), QPointF(19.6, 8));
            p.drawLine(QPointF(19.6, 8), QPointF(8.8, 18.8));
            p.drawLine(QPointF(8.8, 18.8), QPointF(4, 20));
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
            p.drawEllipse(QPointF(12, 8), 1.1, 1.1);
            p.setPen(pen);
            p.drawLine(QPointF(12, 11), QPointF(12, 17));
            break;
        }
        case Icon::Copy:
            p.drawRoundedRect(QRectF(8, 8, 11, 12), 2, 2);
            p.drawLine(QPointF(8, 16), QPointF(5.5, 16));
            p.drawLine(QPointF(5.5, 16), QPointF(5.5, 4.5));
            p.drawLine(QPointF(5.5, 4.5), QPointF(15, 4.5));
            p.drawLine(QPointF(15, 4.5), QPointF(15, 7));
            break;
        case Icon::Eye:
            QPainterPath path;
            path.moveTo(3, 12);
            path.cubicTo(6, 6.5, 18, 6.5, 21, 12);
            path.cubicTo(18, 17.5, 6, 17.5, 3, 12);
            p.drawPath(path);
            p.drawEllipse(QPointF(12, 12), 2.8, 2.8);
            break;
    }
}

QPixmap iconPixmap(Icon icon, const QColor& color, int size, qreal dpr) {
    QPixmap pm(QSize(size, size) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(size / 24.0, size / 24.0);
    drawIconShape(p, icon, color);
    return pm;
}

QIcon makeIcon(Icon icon, const QColor& color, int size) {
    return QIcon(iconPixmap(icon, color, size));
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

static void paintAvatarPixmap(QPainter& p, const QRectF& r, const QString& id,
                              const QString& name) {
    const QColor base = colorForId(id);
    QLinearGradient g(r.topLeft(), r.bottomRight());
    g.setColorAt(0, base.lighter(118));
    g.setColorAt(1, base.darker(112));
    QPainterPath path;
    path.addRoundedRect(r, r.width() * 0.18, r.width() * 0.18);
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
    return pm;
}

QPixmap renderGroupAvatar(const QStringList& memberIds, int size) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath bg;
    bg.addRoundedRect(QRectF(0, 0, size, size), size * 0.18, size * 0.18);
    p.fillPath(bg, QColor(0, 0, 0, 26));
    QStringList ids = memberIds;
    if (ids.isEmpty()) ids << QStringLiteral("group");
    const int n = qMin(ids.size(), 9);
    if (n == 1) {
        p.save();
        QPainterPath clip;
        clip.addRoundedRect(QRectF(0, 0, size, size), size * 0.18, size * 0.18);
        p.setClipPath(clip);
        p.drawPixmap(0, 0, renderAvatar(ids[0], ids[0], size));
        p.restore();
        return pm;
    }
    p.setClipPath(bg);
    const qreal gap = size * 0.035;
    // Each member tile is filled "cover"-style: scale proportionally and crop
    // the centre. Never squash a square avatar into a portrait/landscape slot.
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
        path.addRoundedRect(rect(), size_ * 0.18, size_ * 0.18);
        p.setClipPath(path);
        p.drawPixmap(rect(), image_.scaled(size_, size_, Qt::KeepAspectRatioByExpanding,
                                          Qt::SmoothTransformation));
    } else if (!members_.isEmpty()) {
        p.drawPixmap(0, 0, renderGroupAvatar(members_, size_));
    } else {
        paintAvatarPixmap(p, rect(), id_, name_);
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
    setFixedHeight(18);
    hide();
}

void UnreadBadge::setCount(int count) {
    count_ = count;
    setVisible(count_ > 0);
    setFixedWidth(count_ > 99 ? 26 : (count_ > 9 ? 22 : 18));
    update();
}

QSize UnreadBadge::sizeHint() const { return QSize(count_ > 9 ? 22 : 18, 18); }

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
