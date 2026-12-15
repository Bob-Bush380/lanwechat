#pragma once

#include <QColor>
#include <QComboBox>
#include <QIcon>
#include <QImage>
#include <QObject>
#include <QPixmap>
#include <QString>
#include <QVector>
#include <QWidget>

class QAction;
class QMenu;
class QPainter;

namespace lanwechat::ui {

struct Theme {
    QString name;
    bool dark = false;
    QColor windowBg;
    QColor sidebarBg;
    QColor sidebarHover;
    QColor sidebarActive;
    QColor panelBg;
    QColor chatBg;
    QColor inputBg;
    QColor searchBg;
    QColor hoverBg;
    QColor selectedBg;
    QColor text;
    QColor subText;
    QColor muted;
    QColor controlBorder;
    QColor accent;
    QColor accentHover;
    QColor accentSoft;
    QColor border;
    QColor divider;
    QColor danger;
    QColor badge;
    QColor bubbleMine;
    QColor bubbleOther;
    QColor bubbleTextMine;
    QColor bubbleTextOther;
    QColor cardBg;

    static Theme light();
    static Theme darkTheme();
};

class ThemeManager : public QObject {
    Q_OBJECT
public:
    static ThemeManager& instance();
    const Theme& theme() const { return theme_; }
    QString themeName() const { return theme_.name; }
    void setTheme(const QString& name);
    void toggle();

signals:
    void themeChanged();

private:
    ThemeManager();
    Theme theme_;
};

QString appStyleSheet(const Theme& t);
void applyAppPalette(const Theme& t);
void preparePopupMenu(QMenu* menu);
QAction* addDangerMenuAction(QMenu* menu, const QString& text);

QString promptText(QWidget* parent, const QString& title, const QString& label,
                   const QString& initial, bool* ok, bool password = false);
QString promptMultiLineText(QWidget* parent, const QString& title, const QString& label,
                            const QString& initial, bool* ok);
bool confirmDialog(QWidget* parent, const QString& title, const QString& text,
                   const QString& confirmText = QStringLiteral("确定"));

void setUserOnlineStatus(const QString& userId, bool online);
bool isUserOnlineStatus(const QString& userId);

enum class Icon {
    Chat,
    ChatFilled,
    Contacts,
    ContactsFilled,
    Folder,
    FolderFilled,
    Settings,
    SettingsFilled,
    Search,
    Plus,
    Minus,
    Close,
    Maximize,
    Restore,
    Emoji,
    Scissors,
    FileSend,
    More,
    Back,
    Send,
    Image,
    File,
    Download,
    Pause,
    Play,
    Retry,
    Trash,
    Reply,
    Pin,
    PinFilled,
    Mute,
    Check,
    Shield,
    Camera,
    Video,
    Phone,
    Wifi,
    WifiOff,
    ArrowDown,
    Edit,
    Bell,
    BellOff,
    Logout,
    Key,
    Info,
    Copy,
    Eye,
    Sun,
    Moon,
};

QPixmap iconPixmap(Icon icon, const QColor& color, int size = 24, qreal dpr = 1.0);
QIcon makeIcon(Icon icon, const QColor& color, int size = 24);
QPixmap appLogoPixmap(int size, qreal dpr = 1.0);
QIcon appLogoIcon();

struct PresetAvatar {
    QString id;
    QString label;
    QString resourcePath;
};

const QVector<PresetAvatar>& presetAvatars();
void setAvatarForId(const QString& id, const QString& avatarSpec);
QString avatarForId(const QString& id);
QPixmap avatarPixmapForSpec(const QString& avatarSpec, int size);
QString encodeAvatarImage(const QImage& image);

QPixmap renderAvatar(const QString& id, const QString& name, int size);
QPixmap renderGroupAvatar(const QStringList& memberIds, int size);
QPixmap renderFileBadge(const QString& fileName, int w, int h);
bool isImageFilePath(const QString& path);
QColor colorForId(const QString& id);
QString initialsFor(const QString& name);

class AvatarWidget : public QWidget {
    Q_OBJECT
public:
    explicit AvatarWidget(QWidget* parent = nullptr);
    void setIdentity(const QString& id, const QString& name);
    void setAvatarSpec(const QString& spec);
    void clearAvatarSpecOverride();
    void setImage(const QString& path);
    void setGroup(const QStringList& memberIds);
    void setSize(int size);
    void setClickable(bool c) { clickable_ = c; }
    QString identity() const { return id_; }

signals:
    void clicked();

protected:
    void paintEvent(QPaintEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;

private:
    QString id_;
    QString name_;
    QStringList members_;
    QPixmap image_;
    QString specOverride_;
    bool hasSpecOverride_ = false;
    int size_ = 44;
    bool clickable_ = false;
};

class ElidedLabel : public QWidget {
public:
    explicit ElidedLabel(QWidget* parent = nullptr);
    void setText(const QString& text);
    void setColor(const QColor& c);
    void setFontSize(int px, int weight = QFont::Normal);
    QString text() const { return text_; }

protected:
    void paintEvent(QPaintEvent*) override;
    QSize sizeHint() const override;

private:
    QString text_;
    QColor color_;
    QFont font_;
};

class UnreadBadge : public QWidget {
public:
    explicit UnreadBadge(QWidget* parent = nullptr);
    void setCount(int count);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent*) override;

private:
    int count_ = 0;
};

class StyledComboBox : public QComboBox {
public:
    explicit StyledComboBox(QWidget* parent = nullptr);
    void refreshTheme();
    void showPopup() override;
};

} // namespace lanwechat::ui
