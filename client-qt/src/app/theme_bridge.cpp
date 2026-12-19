#include "theme_bridge.hpp"

#include <QColor>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QPalette>
#include <QSettings>
#include <QStyleHints>
#include <QVariantMap>

namespace lw {

namespace {

struct AccentSpec {
    const char* id;
    const char* name;
    const char* lightAccent;
    const char* lightHover;
    const char* lightSoft;
    const char* lightText;
    const char* lightBubble;
    const char* lightBubbleText;
    const char* darkAccent;
    const char* darkHover;
    const char* darkSoft;
    const char* darkText;
    const char* darkBubble;
    const char* darkBubbleText;
};

const AccentSpec kAccents[] = {
    // Refined WeChat green default: richer legible accent, calmer soft mint
    // outgoing bubble in light mode, deep emerald bubble with crisp light ink in dark mode.
    {"green", "微信绿", "#07B55B", "#069E4F", "#E6F7EE", "#FFFFFF", "#D6F5D9", "#12331E",
     "#18A86B", "#1FBC79", "#163628", "#FFFFFF", "#1B5E42", "#EDF9F2"},
    {"blue", "经典蓝", "#2578E5", "#1D66C7", "#E9F2FD", "#FFFFFF", "#2578E5", "#FFFFFF",
     "#4B9BFF", "#64AAFF", "#192F4D", "#08192E", "#244F85", "#EDF4FF"},
    {"purple", "暮光紫", "#6D4CF5", "#5A3AE0", "#EFEBFD", "#FFFFFF", "#6D4CF5", "#FFFFFF",
     "#947DFF", "#A794FF", "#282047", "#140D2E", "#4A378A", "#F2EEFF"},
    {"orange", "活力橙", "#D9621C", "#BF5212", "#FEF0E7", "#FFFFFF", "#D9621C", "#FFFFFF",
     "#F28E4E", "#F6A068", "#3B2416", "#291407", "#7D4420", "#FFF3EB"},
    {"rose", "玫瑰红", "#CF386B", "#B62C5B", "#FDEBF1", "#FFFFFF", "#CF386B", "#FFFFFF",
     "#EC719C", "#F289AE", "#3B1C28", "#290C16", "#7A2E4B", "#FFF0F5"},
};

const AccentSpec* accentSpec(const QString& id) {
    for (const auto& a : kAccents) {
        if (id == QLatin1String(a.id)) return &a;
    }
    return &kAccents[0];
}

} // namespace

ThemeBridge::ThemeBridge(QObject* parent) : QObject(parent) {
    // Follow the OS scheme on first start when no saved theme exists yet.
    bool preferDark = false;
    if (auto* hints = QGuiApplication::styleHints()) {
        preferDark = hints->colorScheme() == Qt::ColorScheme::Dark;
    }
    dark_ = preferDark;
    accentId_ = QStringLiteral("green");
    // Font size is a local UI preference (persists regardless of account state).
    {
        QSettings qs;
        const QString saved = qs.value(QStringLiteral("ui/fontSizeId"), QStringLiteral("normal")).toString();
        if (saved == QLatin1String("small")) { fontSizeId_ = saved; fontScale_ = 0.90; }
        else if (saved == QLatin1String("large")) { fontSizeId_ = saved; fontScale_ = 1.12; }
        else if (saved == QLatin1String("xlarge")) { fontSizeId_ = saved; fontScale_ = 1.25; }
    }
    apply();
}

QVariantList ThemeBridge::fontSizeChoices() const {
    QVariantList out;
    const struct { const char* id; const char* name; double scale; } kSizes[] = {
        {"small", "小", 0.90},
        {"normal", "标准", 1.00},
        {"large", "大", 1.12},
        {"xlarge", "特大", 1.25},
    };
    for (const auto& s : kSizes) {
        QVariantMap m;
        m.insert(QStringLiteral("id"), QString::fromLatin1(s.id));
        m.insert(QStringLiteral("name"), QString::fromUtf8(s.name));
        m.insert(QStringLiteral("scale"), s.scale);
        out.push_back(m);
    }
    return out;
}

void ThemeBridge::setFontSize(const QString& id) {
    QString next = QStringLiteral("normal");
    double scale = 1.0;
    if (id == QLatin1String("small")) { next = id; scale = 0.90; }
    else if (id == QLatin1String("large")) { next = id; scale = 1.12; }
    else if (id == QLatin1String("xlarge")) { next = id; scale = 1.25; }
    if (fontSizeId_ == next) return;
    fontSizeId_ = next;
    fontScale_ = scale;
    QSettings().setValue(QStringLiteral("ui/fontSizeId"), fontSizeId_);
    emit fontSizeChanged();
}

int ThemeBridge::scaledFont(int base) const {
    return qMax(10, qRound(base * fontScale_));
}

int ThemeBridge::windowRadius() const {
#ifdef Q_OS_WIN
    return 10;
#else
    // Linux: square corners; transparent frameless windows depend on the compositor.
    return 0;
#endif
}

bool ThemeBridge::roundedWindow() const {
#ifdef Q_OS_WIN
    return true;
#else
    return false;
#endif
}

QVariantList ThemeBridge::accentChoices() const {
    QVariantList out;
    for (const auto& a : kAccents) {
        QVariantMap m;
        m.insert(QStringLiteral("id"), QString::fromLatin1(a.id));
        m.insert(QStringLiteral("name"), QString::fromUtf8(a.name));
        m.insert(QStringLiteral("color"), QString::fromLatin1(dark_ ? a.darkAccent : a.lightAccent));
        m.insert(QStringLiteral("textColor"), QString::fromLatin1(dark_ ? a.darkText : a.lightText));
        out.push_back(m);
    }
    return out;
}

void ThemeBridge::setTheme(const QString& spec) {
    const QStringList parts = spec.trimmed().split(QLatin1Char('|'));
    const QString mode = parts.value(0);
    const bool wantDark = mode.compare(QStringLiteral("dark"), Qt::CaseInsensitive) == 0;
    QString nextAccent = accentId_;
    if (parts.size() > 1) {
        const QString candidate = parts.at(1).trimmed().toLower();
        for (const auto& a : kAccents) {
            if (candidate == QLatin1String(a.id)) {
                nextAccent = candidate;
                break;
            }
        }
    }
    if (dark_ == wantDark && accentId_ == nextAccent) return;
    dark_ = wantDark;
    accentId_ = nextAccent;
    apply();
    emit themeChanged();
}

void ThemeBridge::setDark(bool dark) {
    if (dark_ == dark) return;
    dark_ = dark;
    apply();
    emit themeChanged();
}

void ThemeBridge::setAccent(const QString& id) {
    const QString candidate = id.trimmed().toLower();
    QString next = QStringLiteral("green");
    for (const auto& a : kAccents) {
        if (candidate == QLatin1String(a.id)) {
            next = candidate;
            break;
        }
    }
    if (accentId_ == next) return;
    accentId_ = next;
    apply();
    emit themeChanged();
}

void ThemeBridge::toggle() { setDark(!dark_); }

void ThemeBridge::applyAccent() {
    const AccentSpec* a = accentSpec(accentId_);
    c_.accent = QString::fromLatin1(dark_ ? a->darkAccent : a->lightAccent);
    c_.accentHover = QString::fromLatin1(dark_ ? a->darkHover : a->lightHover);
    c_.accentSoft = QString::fromLatin1(dark_ ? a->darkSoft : a->lightSoft);
    c_.accentText = QString::fromLatin1(dark_ ? a->darkText : a->lightText);
    c_.messageOutgoing = QString::fromLatin1(dark_ ? a->darkBubble : a->lightBubble);
    c_.messageOutgoingText = QString::fromLatin1(dark_ ? a->darkBubbleText : a->lightBubbleText);

    // Login brand panel: accent-tinted surface derived from the chosen accent
    // (soft mint in light, deep brand-tinted green/blue/... in dark) so it is
    // never a plain white or black block.
    {
        const QColor base(dark_ ? QStringLiteral("#15171C") : QStringLiteral("#F7F8FA"));
        const QColor ac(c_.accent);
        const double t = dark_ ? 0.26 : 0.13;
        const auto mix = [](const QColor& x, const QColor& y, double k) {
            return QColor(qRound(x.red() * (1 - k) + y.red() * k),
                          qRound(x.green() * (1 - k) + y.green() * k),
                          qRound(x.blue() * (1 - k) + y.blue() * k));
        };
        c_.brandPanel = mix(base, ac, t).name();
        c_.brandOn = dark_ ? QStringLiteral("#F2F5F8") : c_.textPrimary;
        c_.brandMuted = dark_ ? QStringLiteral("#A6B3C2") : c_.textSecondary;
    }
}

void ThemeBridge::apply() {
    if (!dark_) {
        // Light: airy cool-neutral ladder — chrome #E8EAED, panel #F1F3F5,
        // soft canvas #F7F8FA so pure-white #FFFFFF bubbles/cards pop crisply.
        c_.chrome = QStringLiteral("#E8EAED");
        c_.panel = QStringLiteral("#F1F3F5");
        c_.canvas = QStringLiteral("#F7F8FA");
        c_.surface = QStringLiteral("#FFFFFF");
        c_.surfaceAlt = QStringLiteral("#EEF0F3");
        c_.surfaceHover = QStringLiteral("#E5E8EC");
        c_.surfaceSelected = QStringLiteral("#E2E7EE");
        c_.subtleBg = QStringLiteral("#F0F2F5");
        c_.border = QStringLiteral("#E2E5EA");
        c_.inputSurface = QStringLiteral("#FFFFFF");
        c_.quoteBar = QStringLiteral("#C2C9D3");
        c_.controlKnob = QStringLiteral("#FFFFFF");
        c_.composerBg = QStringLiteral("#FFFFFF");
        c_.composerBorder = QStringLiteral("#DFE3E8");
        c_.searchFill = QStringLiteral("#FFFFFF");
        c_.searchBorder = QStringLiteral("#DCDFE5");
        c_.controlBorder = QStringLiteral("#D5D9E0");
        c_.windowBorder = QStringLiteral("#C8CDD6");
        c_.textPrimary = QStringLiteral("#171A1F");
        c_.textSecondary = QStringLiteral("#4E5561");
        c_.textTertiary = QStringLiteral("#8B93A1");
        c_.icon = QStringLiteral("#5F6672");
        c_.messageIncoming = QStringLiteral("#FFFFFF");
        c_.messageIncomingText = QStringLiteral("#171A1F");
        c_.success = QStringLiteral("#16A35B");
        c_.warning = QStringLiteral("#D99026");
        c_.danger = QStringLiteral("#E5484D");
        c_.info = QStringLiteral("#1C8CE6");
        c_.offline = QStringLiteral("#ADB4C0");
        c_.badge = QStringLiteral("#E5484D");
        c_.badgeText = QStringLiteral("#FFFFFF");
        c_.dangerSoft = QStringLiteral("#FDEEEF");
        c_.scrim = QStringLiteral("#5C0F172A");
        c_.shadowColor = QStringLiteral("#140F172A");
        c_.toastBg = QStringLiteral("#F01D2129");
        c_.toastText = QStringLiteral("#FFFFFF");
        c_.toastBorder = QStringLiteral("#1AFFFFFF");
        c_.toastDangerBg = QStringLiteral("#F2E5484D");
        c_.toastDangerText = QStringLiteral("#FFFFFF");
        c_.tooltipBg = QStringLiteral("#F01D2129");
        c_.tooltipText = QStringLiteral("#FFFFFF");
        c_.tooltipBorder = QStringLiteral("#1AFFFFFF");
    } else {
        // Dark: calm cool-graphite ladder — chrome #181A1F, panel #1F2229,
        // deep canvas #15171C so elevated #242830 cards/bubbles stay crisp.
        c_.chrome = QStringLiteral("#181A1F");
        c_.panel = QStringLiteral("#1F2229");
        c_.canvas = QStringLiteral("#15171C");
        c_.surface = QStringLiteral("#242830");
        c_.surfaceAlt = QStringLiteral("#2D323C");
        c_.surfaceHover = QStringLiteral("#2A2F38");
        c_.surfaceSelected = QStringLiteral("#2E3440");
        c_.subtleBg = QStringLiteral("#262A33");
        c_.border = QStringLiteral("#323742");
        c_.inputSurface = QStringLiteral("#1C1F26");
        c_.quoteBar = QStringLiteral("#4A5160");
        c_.controlKnob = QStringLiteral("#F2F4F8");
        c_.composerBg = QStringLiteral("#1F2229");
        c_.composerBorder = QStringLiteral("#323742");
        c_.searchFill = QStringLiteral("#282C35");
        c_.searchBorder = QStringLiteral("#343A46");
        c_.controlBorder = QStringLiteral("#414856");
        c_.windowBorder = QStringLiteral("#2E333E");
        c_.textPrimary = QStringLiteral("#ECEFF4");
        c_.textSecondary = QStringLiteral("#B2B8C4");
        c_.textTertiary = QStringLiteral("#7D8594");
        c_.icon = QStringLiteral("#9AA2B0");
        c_.messageIncoming = QStringLiteral("#242830");
        c_.messageIncomingText = QStringLiteral("#ECEFF4");
        c_.success = QStringLiteral("#3CC17F");
        c_.warning = QStringLiteral("#E2AE55");
        c_.danger = QStringLiteral("#F26569");
        c_.info = QStringLiteral("#64A8EC");
        c_.offline = QStringLiteral("#68707F");
        c_.badge = QStringLiteral("#E5484D");
        c_.badgeText = QStringLiteral("#FFFFFF");
        c_.dangerSoft = QStringLiteral("#3D2024");
        c_.scrim = QStringLiteral("#99000000");
        c_.shadowColor = QStringLiteral("#66000000");
        c_.toastBg = QStringLiteral("#F22C313B");
        c_.toastText = QStringLiteral("#F2F4F8");
        c_.toastBorder = QStringLiteral("#3E4554");
        c_.toastDangerBg = QStringLiteral("#F2D94D52");
        c_.toastDangerText = QStringLiteral("#FFFFFF");
        c_.tooltipBg = QStringLiteral("#F22C313B");
        c_.tooltipText = QStringLiteral("#F2F4F8");
        c_.tooltipBorder = QStringLiteral("#3E4554");
    }
    // Image viewer / screenshot overlay always sit on a dark canvas.
    c_.overlayBg = QStringLiteral("#0E1013");
    c_.overlayBar = QStringLiteral("#F01C1C1E");
    c_.overlayHover = QStringLiteral("#26FFFFFF");
    c_.overlayBorder = QStringLiteral("#26FFFFFF");
    c_.overlayText = QStringLiteral("#FFFFFF");
    c_.overlayTextMuted = QStringLiteral("#B3FFFFFF");

    applyAccent();

    // Keep Qt Quick Controls Basic style in sync.
    if (auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        QPalette pal = app->palette();
        pal.setColor(QPalette::Window, QColor(c_.canvas));
        pal.setColor(QPalette::WindowText, QColor(c_.textPrimary));
        pal.setColor(QPalette::Base, QColor(c_.surface));
        pal.setColor(QPalette::AlternateBase, QColor(c_.surfaceAlt));
        pal.setColor(QPalette::Text, QColor(c_.textPrimary));
        pal.setColor(QPalette::Button, QColor(c_.surface));
        pal.setColor(QPalette::ButtonText, QColor(c_.textPrimary));
        pal.setColor(QPalette::Highlight, QColor(c_.accent));
        pal.setColor(QPalette::HighlightedText, QColor(c_.accentText));
        pal.setColor(QPalette::ToolTipBase, QColor(c_.tooltipBg));
        pal.setColor(QPalette::ToolTipText, QColor(c_.tooltipText));
        pal.setColor(QPalette::PlaceholderText, QColor(c_.textTertiary));
        pal.setColor(QPalette::Mid, QColor(c_.border));
        pal.setColor(QPalette::Dark, QColor(c_.border));
        app->setPalette(pal);
    }
    ++revision_;
}

} // namespace lw