#pragma once

#include <QColor>
#include <QStringList>
class QPainter;
#include <QImage>
#include <QString>

namespace lw::icons {

enum class Icon {
    Chat, ChatFilled, Contacts, ContactsFilled, Folder, FolderFilled,
    Settings, SettingsFilled, Search, Plus, Minus, Close, Maximize, Restore,
    Emoji, Scissors, FileSend, More, Back, Send, Image, File, Download,
    Pause, Play, Retry, Trash, Reply, Pin, PinFilled, Mute, Check, Shield,
    Camera, Video, Phone, Wifi, WifiOff, ArrowDown, Edit, Bell, BellOff,
    Logout, Key, Info, Copy, Eye, Sun, Moon, Ocr,
};

void drawIconShape(QPainter& p, Icon icon, const QColor& color);
QImage renderIcon(const QString& name, const QColor& color, int pixelSize);
QStringList iconNames();

} // namespace lw::icons
