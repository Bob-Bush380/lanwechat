#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

namespace lw {

// Central design-token source for the QML UI.
// Visual language follows the WeChat 4 desktop reference: tone-layered
// columns (chrome / panel / canvas) without connecting hairlines, restrained
// corner radii (4 / 6 / 8 / 10), accent-colored selected states everywhere,
// and flat bubbles with the active theme color.
class ThemeBridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool dark READ dark NOTIFY themeChanged)
    Q_PROPERTY(QString name READ name NOTIFY themeChanged)
    Q_PROPERTY(QString accentId READ accentId NOTIFY themeChanged)
    Q_PROPERTY(QVariantList accentChoices READ accentChoices NOTIFY themeChanged)
    Q_PROPERTY(int revision READ revision NOTIFY themeChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily CONSTANT)

    // Brand / accent
    Q_PROPERTY(QString accent READ accent NOTIFY themeChanged)
    Q_PROPERTY(QString accentHover READ accentHover NOTIFY themeChanged)
    Q_PROPERTY(QString accentSoft READ accentSoft NOTIFY themeChanged)
    Q_PROPERTY(QString accentText READ accentText NOTIFY themeChanged)

    // Tone-layered columns
    Q_PROPERTY(QString chrome READ chrome NOTIFY themeChanged)
    Q_PROPERTY(QString panel READ panel NOTIFY themeChanged)
    Q_PROPERTY(QString canvas READ canvas NOTIFY themeChanged)
    Q_PROPERTY(QString window READ window NOTIFY themeChanged)

    // Surfaces & lines
    Q_PROPERTY(QString surface READ surface NOTIFY themeChanged)
    Q_PROPERTY(QString surfaceAlt READ surfaceAlt NOTIFY themeChanged)
    Q_PROPERTY(QString surfaceHover READ surfaceHover NOTIFY themeChanged)
    Q_PROPERTY(QString surfaceSelected READ surfaceSelected NOTIFY themeChanged)
    Q_PROPERTY(QString subtleBg READ subtleBg NOTIFY themeChanged)
    Q_PROPERTY(QString border READ border NOTIFY themeChanged)
    Q_PROPERTY(QString inputSurface READ inputSurface NOTIFY themeChanged)
    Q_PROPERTY(QString quoteBar READ quoteBar NOTIFY themeChanged)
    Q_PROPERTY(QString controlKnob READ controlKnob NOTIFY themeChanged)
    Q_PROPERTY(QString composerBg READ composerBg NOTIFY themeChanged)
    Q_PROPERTY(QString composerBorder READ composerBorder NOTIFY themeChanged)
    Q_PROPERTY(QString searchFill READ searchFill NOTIFY themeChanged)
    Q_PROPERTY(QString searchBorder READ searchBorder NOTIFY themeChanged)
    Q_PROPERTY(QString controlBorder READ controlBorder NOTIFY themeChanged)
    Q_PROPERTY(QString brandPanel READ brandPanel NOTIFY themeChanged)
    Q_PROPERTY(QString brandOn READ brandOn NOTIFY themeChanged)
    Q_PROPERTY(QString brandMuted READ brandMuted NOTIFY themeChanged)
    Q_PROPERTY(QString windowBorder READ windowBorder NOTIFY themeChanged)

    // Text & icons
    Q_PROPERTY(QString textPrimary READ textPrimary NOTIFY themeChanged)
    Q_PROPERTY(QString textSecondary READ textSecondary NOTIFY themeChanged)
    Q_PROPERTY(QString textTertiary READ textTertiary NOTIFY themeChanged)
    Q_PROPERTY(QString icon READ icon NOTIFY themeChanged)

    // Messages
    Q_PROPERTY(QString messageIncoming READ messageIncoming NOTIFY themeChanged)
    Q_PROPERTY(QString messageOutgoing READ messageOutgoing NOTIFY themeChanged)
    Q_PROPERTY(QString messageIncomingText READ messageIncomingText NOTIFY themeChanged)
    Q_PROPERTY(QString messageOutgoingText READ messageOutgoingText NOTIFY themeChanged)

    // Status
    Q_PROPERTY(QString success READ success NOTIFY themeChanged)
    Q_PROPERTY(QString warning READ warning NOTIFY themeChanged)
    Q_PROPERTY(QString danger READ danger NOTIFY themeChanged)
    Q_PROPERTY(QString info READ info NOTIFY themeChanged)
    Q_PROPERTY(QString offline READ offline NOTIFY themeChanged)
    Q_PROPERTY(QString badge READ badge NOTIFY themeChanged)
    Q_PROPERTY(QString badgeText READ badgeText NOTIFY themeChanged)
    Q_PROPERTY(QString dangerSoft READ dangerSoft NOTIFY themeChanged)

    // Overlays, scrims, transient surfaces
    Q_PROPERTY(QString scrim READ scrim NOTIFY themeChanged)
    Q_PROPERTY(QString shadowColor READ shadowColor NOTIFY themeChanged)
    Q_PROPERTY(QString toastBg READ toastBg NOTIFY themeChanged)
    Q_PROPERTY(QString toastText READ toastText NOTIFY themeChanged)
    Q_PROPERTY(QString toastBorder READ toastBorder NOTIFY themeChanged)
    Q_PROPERTY(QString toastDangerBg READ toastDangerBg NOTIFY themeChanged)
    Q_PROPERTY(QString toastDangerText READ toastDangerText NOTIFY themeChanged)
    Q_PROPERTY(QString tooltipBg READ tooltipBg NOTIFY themeChanged)
    Q_PROPERTY(QString tooltipText READ tooltipText NOTIFY themeChanged)
    Q_PROPERTY(QString tooltipBorder READ tooltipBorder NOTIFY themeChanged)
    Q_PROPERTY(QString overlayBg READ overlayBg NOTIFY themeChanged)
    Q_PROPERTY(QString overlayBar READ overlayBar NOTIFY themeChanged)
    Q_PROPERTY(QString overlayHover READ overlayHover NOTIFY themeChanged)
    Q_PROPERTY(QString overlayBorder READ overlayBorder NOTIFY themeChanged)
    Q_PROPERTY(QString overlayText READ overlayText NOTIFY themeChanged)
    Q_PROPERTY(QString overlayTextMuted READ overlayTextMuted NOTIFY themeChanged)

    // Radii: restrained rounded corners (4 / 6 / 8 / 10), pills only for badges & switches.
    Q_PROPERTY(int radiusSmall READ radiusSmall CONSTANT)
    Q_PROPERTY(int radiusMedium READ radiusMedium CONSTANT)
    Q_PROPERTY(int radiusLarge READ radiusLarge CONSTANT)
    Q_PROPERTY(int radiusXLarge READ radiusXLarge CONSTANT)
    Q_PROPERTY(int radiusPill READ radiusPill CONSTANT)

    // Spacing scale (4 px base)
    Q_PROPERTY(int space2 READ space2 CONSTANT)
    Q_PROPERTY(int space4 READ space4 CONSTANT)
    Q_PROPERTY(int space8 READ space8 CONSTANT)
    Q_PROPERTY(int space12 READ space12 CONSTANT)
    Q_PROPERTY(int space16 READ space16 CONSTANT)
    Q_PROPERTY(int space20 READ space20 CONSTANT)
    Q_PROPERTY(int space24 READ space24 CONSTANT)
    Q_PROPERTY(int space32 READ space32 CONSTANT)

    // Control metrics
    Q_PROPERTY(int navWidth READ navWidth CONSTANT)
    Q_PROPERTY(int listWidth READ listWidth CONSTANT)
    Q_PROPERTY(int listMinWidth READ listMinWidth CONSTANT)
    Q_PROPERTY(int listMaxWidth READ listMaxWidth CONSTANT)
    Q_PROPERTY(int listItemHeight READ listItemHeight CONSTANT)
    Q_PROPERTY(int avatarSize READ avatarSize CONSTANT)
    Q_PROPERTY(int chatHeaderHeight READ chatHeaderHeight CONSTANT)
    Q_PROPERTY(int searchHeight READ searchHeight CONSTANT)
    Q_PROPERTY(int buttonHeight READ buttonHeight CONSTANT)
    Q_PROPERTY(int iconButtonSize READ iconButtonSize CONSTANT)
    Q_PROPERTY(int composerMinHeight READ composerMinHeight CONSTANT)
    Q_PROPERTY(int progressHeight READ progressHeight CONSTANT)

    // Typography scale (scaled by the user-selected font size)
    Q_PROPERTY(int fontPageTitle READ fontPageTitle NOTIFY fontSizeChanged)
    Q_PROPERTY(int fontTitle READ fontTitle NOTIFY fontSizeChanged)
    Q_PROPERTY(int fontBody READ fontBody NOTIFY fontSizeChanged)
    Q_PROPERTY(int fontSecondary READ fontSecondary NOTIFY fontSizeChanged)
    Q_PROPERTY(int fontCaption READ fontCaption NOTIFY fontSizeChanged)
    Q_PROPERTY(int fontButton READ fontButton NOTIFY fontSizeChanged)
    Q_PROPERTY(double fontScale READ fontScale NOTIFY fontSizeChanged)
    Q_PROPERTY(QString fontSizeId READ fontSizeId NOTIFY fontSizeChanged)
    Q_PROPERTY(QVariantList fontSizeChoices READ fontSizeChoices CONSTANT)
    Q_PROPERTY(int fontWeight READ fontWeight CONSTANT)

    // Motion (ms)
    Q_PROPERTY(int motionFast READ motionFast CONSTANT)
    Q_PROPERTY(int motionBase READ motionBase CONSTANT)
    Q_PROPERTY(int motionPanel READ motionPanel CONSTANT)
    Q_PROPERTY(int motionTooltip READ motionTooltip CONSTANT)

    // Window chrome: floating rounded window on Windows, square on Linux (compositor-safe).
    Q_PROPERTY(int windowRadius READ windowRadius CONSTANT)
    Q_PROPERTY(bool roundedWindow READ roundedWindow CONSTANT)

public:
    explicit ThemeBridge(QObject* parent = nullptr);

    bool dark() const { return dark_; }
    QString name() const { return dark_ ? QStringLiteral("dark") : QStringLiteral("light"); }
    QString accentId() const { return accentId_; }
    QString themeSpec() const { return name() + QLatin1Char('|') + accentId_; }
    QVariantList accentChoices() const;
    int revision() const { return revision_; }
    QString fontFamily() const {
        // Microsoft YaHei UI renders Latin and CJK at a consistent normal
        // weight on Windows; the rest are fallbacks for Linux desktops.
        return QStringLiteral("Microsoft YaHei UI, Microsoft YaHei, Segoe UI, Noto Sans CJK SC, Noto Sans, sans-serif");
    }

    QString accent() const { return c_.accent; }
    QString accentHover() const { return c_.accentHover; }
    QString accentSoft() const { return c_.accentSoft; }
    QString accentText() const { return c_.accentText; }

    QString chrome() const { return c_.chrome; }
    QString panel() const { return c_.panel; }
    QString canvas() const { return c_.canvas; }
    QString window() const { return c_.canvas; }

    QString surface() const { return c_.surface; }
    QString surfaceAlt() const { return c_.surfaceAlt; }
    QString surfaceHover() const { return c_.surfaceHover; }
    QString surfaceSelected() const { return c_.surfaceSelected; }
    QString subtleBg() const { return c_.subtleBg; }
    QString border() const { return c_.border; }
    QString inputSurface() const { return c_.inputSurface; }
    QString quoteBar() const { return c_.quoteBar; }
    QString controlKnob() const { return c_.controlKnob; }
    QString composerBg() const { return c_.composerBg; }
    QString composerBorder() const { return c_.composerBorder; }
    QString searchFill() const { return c_.searchFill; }
    QString searchBorder() const { return c_.searchBorder; }
    QString controlBorder() const { return c_.controlBorder; }
    QString brandPanel() const { return c_.brandPanel; }
    QString brandOn() const { return c_.brandOn; }
    QString brandMuted() const { return c_.brandMuted; }
    QString windowBorder() const { return c_.windowBorder; }

    QString textPrimary() const { return c_.textPrimary; }
    QString textSecondary() const { return c_.textSecondary; }
    QString textTertiary() const { return c_.textTertiary; }
    QString icon() const { return c_.icon; }

    QString messageIncoming() const { return c_.messageIncoming; }
    QString messageOutgoing() const { return c_.messageOutgoing; }
    QString messageIncomingText() const { return c_.messageIncomingText; }
    QString messageOutgoingText() const { return c_.messageOutgoingText; }

    QString success() const { return c_.success; }
    QString warning() const { return c_.warning; }
    QString danger() const { return c_.danger; }
    QString info() const { return c_.info; }
    QString offline() const { return c_.offline; }
    QString badge() const { return c_.badge; }
    QString badgeText() const { return c_.badgeText; }
    QString dangerSoft() const { return c_.dangerSoft; }

    QString scrim() const { return c_.scrim; }
    QString shadowColor() const { return c_.shadowColor; }
    QString toastBg() const { return c_.toastBg; }
    QString toastText() const { return c_.toastText; }
    QString toastBorder() const { return c_.toastBorder; }
    QString toastDangerBg() const { return c_.toastDangerBg; }
    QString toastDangerText() const { return c_.toastDangerText; }
    QString tooltipBg() const { return c_.tooltipBg; }
    QString tooltipText() const { return c_.tooltipText; }
    QString tooltipBorder() const { return c_.tooltipBorder; }
    QString overlayBg() const { return c_.overlayBg; }
    QString overlayBar() const { return c_.overlayBar; }
    QString overlayHover() const { return c_.overlayHover; }
    QString overlayBorder() const { return c_.overlayBorder; }
    QString overlayText() const { return c_.overlayText; }
    QString overlayTextMuted() const { return c_.overlayTextMuted; }

    int radiusSmall() const { return 4; }
    int radiusMedium() const { return 6; }
    int radiusLarge() const { return 8; }
    int radiusXLarge() const { return 10; }
    int radiusPill() const { return 999; }

    int space2() const { return 2; }
    int space4() const { return 4; }
    int space8() const { return 8; }
    int space12() const { return 12; }
    int space16() const { return 16; }
    int space20() const { return 20; }
    int space24() const { return 24; }
    int space32() const { return 32; }

    int navWidth() const { return 60; }
    int listWidth() const { return 280; }
    int listMinWidth() const { return 240; }
    int listMaxWidth() const { return 360; }
    int listItemHeight() const { return 66; }
    int avatarSize() const { return 42; }
    int chatHeaderHeight() const { return 48; }
    int searchHeight() const { return 34; }
    int buttonHeight() const { return 34; }
    int iconButtonSize() const { return 32; }
    int composerMinHeight() const { return 96; }
    int progressHeight() const { return 4; }

    int fontPageTitle() const { return scaledFont(18); }
    int fontTitle() const { return scaledFont(16); }
    int fontBody() const { return scaledFont(14); }
    int fontSecondary() const { return scaledFont(13); }
    int fontCaption() const { return scaledFont(12); }
    int fontButton() const { return scaledFont(13); }
    int fontWeight() const { return 500; } // Medium: normal, readable weight for Segoe UI / YaHei UI

    double fontScale() const { return fontScale_; }
    QString fontSizeId() const { return fontSizeId_; }
    QVariantList fontSizeChoices() const;

    int motionFast() const { return 120; }
    int motionBase() const { return 160; }
    int motionPanel() const { return 200; }
    int motionTooltip() const { return 500; }

    int windowRadius() const;
    bool roundedWindow() const;

    Q_INVOKABLE void setTheme(const QString& name);
    Q_INVOKABLE void setDark(bool dark);
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void setAccent(const QString& id);
    Q_INVOKABLE void setFontSize(const QString& id);

signals:
    void themeChanged();
    void fontSizeChanged();

private:
    struct Palette {
        QString accent, accentHover, accentSoft, accentText;
        QString chrome, panel, canvas;
        QString surface, surfaceAlt, surfaceHover, surfaceSelected, subtleBg, border, inputSurface, quoteBar, controlKnob;
        QString composerBg, composerBorder, searchFill, searchBorder, controlBorder, windowBorder;
    QString brandPanel, brandOn, brandMuted;
        QString textPrimary, textSecondary, textTertiary, icon;
        QString messageIncoming, messageOutgoing, messageIncomingText, messageOutgoingText;
        QString success, warning, danger, info, offline, badge, badgeText, dangerSoft;
        QString scrim, shadowColor;
        QString toastBg, toastText, toastBorder, toastDangerBg, toastDangerText;
        QString tooltipBg, tooltipText, tooltipBorder;
        QString overlayBg, overlayBar, overlayHover, overlayBorder, overlayText, overlayTextMuted;
    };
    void apply();
    void applyAccent();
    int scaledFont(int base) const;

    bool dark_ = false;
    QString accentId_ = QStringLiteral("green");
    QString fontSizeId_ = QStringLiteral("normal");
    double fontScale_ = 1.0;
    int revision_ = 0;
    Palette c_;
};

} // namespace lw