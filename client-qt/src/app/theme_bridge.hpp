#pragma once

#include <QObject>
#include <QString>

namespace lw {

class ThemeBridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool dark READ dark NOTIFY themeChanged)
    Q_PROPERTY(QString name READ name NOTIFY themeChanged)
    Q_PROPERTY(QString accentId READ accentId NOTIFY themeChanged)
    Q_PROPERTY(int revision READ revision NOTIFY themeChanged)
    Q_PROPERTY(QString windowBg READ windowBg NOTIFY themeChanged)
    Q_PROPERTY(QString sidebarBg READ sidebarBg NOTIFY themeChanged)
    Q_PROPERTY(QString sidebarHover READ sidebarHover NOTIFY themeChanged)
    Q_PROPERTY(QString sidebarActive READ sidebarActive NOTIFY themeChanged)
    Q_PROPERTY(QString panelBg READ panelBg NOTIFY themeChanged)
    Q_PROPERTY(QString chatBg READ chatBg NOTIFY themeChanged)
    Q_PROPERTY(QString inputBg READ inputBg NOTIFY themeChanged)
    Q_PROPERTY(QString searchBg READ searchBg NOTIFY themeChanged)
    Q_PROPERTY(QString hoverBg READ hoverBg NOTIFY themeChanged)
    Q_PROPERTY(QString selectedBg READ selectedBg NOTIFY themeChanged)
    Q_PROPERTY(QString text READ text NOTIFY themeChanged)
    Q_PROPERTY(QString subText READ subText NOTIFY themeChanged)
    Q_PROPERTY(QString muted READ muted NOTIFY themeChanged)
    Q_PROPERTY(QString controlBorder READ controlBorder NOTIFY themeChanged)
    Q_PROPERTY(QString accent READ accent NOTIFY themeChanged)
    Q_PROPERTY(QString accentHover READ accentHover NOTIFY themeChanged)
    Q_PROPERTY(QString accentSoft READ accentSoft NOTIFY themeChanged)
    Q_PROPERTY(QString border READ border NOTIFY themeChanged)
    Q_PROPERTY(QString divider READ divider NOTIFY themeChanged)
    Q_PROPERTY(QString danger READ danger NOTIFY themeChanged)
    Q_PROPERTY(QString badge READ badge NOTIFY themeChanged)
    Q_PROPERTY(QString bubbleMine READ bubbleMine NOTIFY themeChanged)
    Q_PROPERTY(QString bubbleOther READ bubbleOther NOTIFY themeChanged)
    Q_PROPERTY(QString bubbleTextMine READ bubbleTextMine NOTIFY themeChanged)
    Q_PROPERTY(QString bubbleTextOther READ bubbleTextOther NOTIFY themeChanged)
    Q_PROPERTY(QString cardBg READ cardBg NOTIFY themeChanged)
    Q_PROPERTY(QString topBar READ topBar NOTIFY themeChanged)
    Q_PROPERTY(QString onTopBar READ onTopBar NOTIFY themeChanged)
    Q_PROPERTY(QString onTopBarMuted READ onTopBarMuted NOTIFY themeChanged)
    Q_PROPERTY(QString windowBorder READ windowBorder NOTIFY themeChanged)
    Q_PROPERTY(int windowRadius READ windowRadius NOTIFY themeChanged)
    Q_PROPERTY(bool roundedWindow READ roundedWindow NOTIFY themeChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily CONSTANT)

public:
    explicit ThemeBridge(QObject* parent = nullptr);

    bool dark() const { return dark_; }
    QString name() const { return dark_ ? QStringLiteral("dark") : QStringLiteral("light"); }
    QString accentId() const { return accentId_; }
    QString themeSpec() const { return name() + QLatin1Char('|') + accentId_; }
    int revision() const { return revision_; }
    QString windowBg() const { return c_.windowBg; }
    QString sidebarBg() const { return c_.sidebarBg; }
    QString sidebarHover() const { return c_.sidebarHover; }
    QString sidebarActive() const { return c_.sidebarActive; }
    QString panelBg() const { return c_.panelBg; }
    QString chatBg() const { return c_.chatBg; }
    QString inputBg() const { return c_.inputBg; }
    QString searchBg() const { return c_.searchBg; }
    QString hoverBg() const { return c_.hoverBg; }
    QString selectedBg() const { return c_.selectedBg; }
    QString text() const { return c_.text; }
    QString subText() const { return c_.subText; }
    QString muted() const { return c_.muted; }
    QString controlBorder() const { return c_.controlBorder; }
    QString accent() const { return c_.accent; }
    QString accentHover() const { return c_.accentHover; }
    QString accentSoft() const { return c_.accentSoft; }
    QString border() const { return c_.border; }
    QString divider() const { return c_.divider; }
    QString danger() const { return c_.danger; }
    QString badge() const { return c_.badge; }
    QString bubbleMine() const { return c_.bubbleMine; }
    QString bubbleOther() const { return c_.bubbleOther; }
    QString bubbleTextMine() const { return c_.bubbleTextMine; }
    QString bubbleTextOther() const { return c_.bubbleTextOther; }
    QString cardBg() const { return c_.cardBg; }
    QString topBar() const { return c_.topBar; }
    QString onTopBar() const { return c_.onTopBar; }
    QString onTopBarMuted() const { return c_.onTopBarMuted; }
    QString windowBorder() const { return c_.windowBorder; }
    int windowRadius() const;
    bool roundedWindow() const;
    QString fontFamily() const {
        return QStringLiteral("Inter, Microsoft YaHei UI, PingFang SC, Noto Sans CJK SC, sans-serif");
    }

    Q_INVOKABLE void setTheme(const QString& name);
    Q_INVOKABLE void setDark(bool dark);
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void setAccent(const QString& id);

signals:
    void themeChanged();

private:
    struct Palette {
        QString windowBg, sidebarBg, sidebarHover, sidebarActive, panelBg, chatBg, inputBg,
            searchBg, hoverBg, selectedBg, text, subText, muted, controlBorder, accent,
            accentHover, accentSoft, border, divider, danger, badge, bubbleMine, bubbleOther,
            bubbleTextMine, bubbleTextOther, cardBg, topBar, onTopBar, onTopBarMuted, windowBorder;
    };
    void apply();
    void applyAccent();

    bool dark_ = false;
    QString accentId_ = QStringLiteral("green");
    int revision_ = 0;
    Palette c_;
};

} // namespace lw
