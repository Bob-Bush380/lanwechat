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
    // WeChat green (sampled from the reference UI) is the default accent.
    // Selected options use accent + accentText; outgoing bubbles use the
    // classic light mint (dark text) and the reference deep green in dark mode.
    {"green", "微信绿", "#07C160", "#06AD56", "#E6F7EE", "#FFFFFF", "#95EC69", "#10261A",
     "#0DA869", "#16AB6E", "#163D2C", "#FFFFFF", "#0DA869", "#062117"},
    // Blue matches the accent defined in the design system document.
    {"blue", "经典蓝", "#3390EC", "#287FCF", "#E8F3FD", "#FFFFFF", "#3390EC", "#FFFFFF",
     "#4FA8F5", "#6BB8F8", "#17334A", "#061C2E", "#4FA8F5", "#061C2E"},
    {"purple", "暮光紫", "#7C5CFF", "#6A49F0", "#EFEBFF", "#FFFFFF", "#7C5CFF", "#FFFFFF",
     "#9F87FF", "#B29EFF", "#251E45", "#171030", "#9F87FF", "#171030"},
    {"orange", "活力橙", "#E06A24", "#CC5A18", "#FFF0E6", "#FFFFFF", "#E06A24", "#FFFFFF",
     "#FF9A5C", "#FFAE7A", "#3A2216", "#2A1608", "#FF9A5C", "#2A1608"},
    {"rose", "玫瑰红", "#D93F75", "#C63368", "#FFEAF2", "#FFFFFF", "#D93F75", "#FFFFFF",
     "#F27BA5", "#F793B6", "#3B1B28", "#2B0E18", "#F27BA5", "#2B0E18"},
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
        const QColor base(dark_ ? QStringLiteral("#1E1E1F") : QStringLiteral("#FAFAFA"));
        const QColor ac(c_.accent);
        const double t = dark_ ? 0.30 : 0.16;
        const auto mix = [](const QColor& x, const QColor& y, double k) {
            return QColor(qRound(x.red() * (1 - k) + y.red() * k),
                          qRound(x.green() * (1 - k) + y.green() * k),
                          qRound(x.blue() * (1 - k) + y.blue() * k));
        };
        c_.brandPanel = mix(base, ac, t).name();
        c_.brandOn = dark_ ? QStringLiteral("#F3F8F5") : c_.textPrimary;
        c_.brandMuted = dark_ ? QStringLiteral("#A7BFB4") : c_.textSecondary;
    }
}

void ThemeBridge::apply() {
    if (!dark_) {
        // Light: WeChat 4 desktop reference — cool neutral chrome #E0E0E0,
        // list panel #EEEEF0, near-white canvas #FAFAFA, #FAFAFA search with
        // a hairline #DDDDDD edge, #E4E4E6 row hover, ink #19191A.
        c_.chrome = QStringLiteral("#E0E0E0");
        c_.panel = QStringLiteral("#EEEEF0");
        c_.canvas = QStringLiteral("#FAFAFA");
        c_.surface = QStringLiteral("#FFFFFF");
        c_.surfaceAlt = QStringLiteral("#F2F2F4");
        c_.surfaceHover = QStringLiteral("#E4E4E6");
        c_.surfaceSelected = QStringLiteral("#E4E4E6");
        c_.subtleBg = QStringLiteral("#F0F0F2");
        c_.border = QStringLiteral("#E0E0E2");
        c_.inputSurface = QStringLiteral("#F5F5F6");
        c_.quoteBar = QStringLiteral("#C8C8CC");
        c_.controlKnob = QStringLiteral("#FFFFFF");
        c_.composerBg = QStringLiteral("#FAFAFA");
        c_.composerBorder = QStringLiteral("#E2E2E2");
        c_.searchFill = QStringLiteral("#FAFAFA");
        c_.searchBorder = QStringLiteral("#DDDDDD");
        c_.controlBorder = QStringLiteral("#D2D2D6");
        c_.windowBorder = QStringLiteral("#CFCFD2");
        c_.textPrimary = QStringLiteral("#19191A");
        c_.textSecondary = QStringLiteral("#4C4C4D");
        c_.textTertiary = QStringLiteral("#9F9FA6");
        c_.icon = QStringLiteral("#656565");
        c_.messageIncoming = QStringLiteral("#FFFFFF");
        c_.messageIncomingText = QStringLiteral("#19191A");
        c_.success = QStringLiteral("#07C160");
        c_.warning = QStringLiteral("#E6A23C");
        c_.danger = QStringLiteral("#FA5151");
        c_.info = QStringLiteral("#10AEFF");
        c_.offline = QStringLiteral("#B2B2B6");
        c_.badge = QStringLiteral("#FA5151");
        c_.badgeText = QStringLiteral("#FFFFFF");
        c_.dangerSoft = QStringLiteral("#FDECEC");
        c_.scrim = QStringLiteral("#66000000");
        c_.shadowColor = QStringLiteral("#14000000");
        c_.toastBg = QStringLiteral("#F22B2B2D");
        c_.toastText = QStringLiteral("#FFFFFF");
        c_.toastBorder = QStringLiteral("#00000000");
        c_.toastDangerBg = QStringLiteral("#F2FA5151");
        c_.toastDangerText = QStringLiteral("#FFFFFF");
        c_.tooltipBg = QStringLiteral("#F22B2B2D");
        c_.tooltipText = QStringLiteral("#FFFFFF");
        c_.tooltipBorder = QStringLiteral("#00000000");
    } else {
        // Dark: sampled reference palette — chrome #252526, list #2F2F30,
        // canvas #1E1E1F, search/input #39393A, ink #E1E1E5, selected row #0DA869.
        c_.chrome = QStringLiteral("#252526");
        c_.panel = QStringLiteral("#2F2F30");
        c_.canvas = QStringLiteral("#1E1E1F");
        c_.surface = QStringLiteral("#2C2C2E");
        c_.surfaceAlt = QStringLiteral("#39393A");
        c_.surfaceHover = QStringLiteral("#3A3A3C");
        c_.surfaceSelected = QStringLiteral("#3A3A3C");
        c_.subtleBg = QStringLiteral("#2A2A2B");
        c_.border = QStringLiteral("#3E3E41");
        c_.inputSurface = QStringLiteral("#39393A");
        c_.quoteBar = QStringLiteral("#555558");
        c_.controlKnob = QStringLiteral("#F1F1F3");
        c_.composerBg = QStringLiteral("#1E1E1F");
        c_.composerBorder = QStringLiteral("#2E2E30");
        c_.searchFill = QStringLiteral("#39393A");
        c_.searchBorder = QStringLiteral("#39393A");
        c_.controlBorder = QStringLiteral("#505055");
        c_.windowBorder = QStringLiteral("#3C3C3E");
        c_.textPrimary = QStringLiteral("#E1E1E5");
        c_.textSecondary = QStringLiteral("#B0B0B5");
        c_.textTertiary = QStringLiteral("#7B7B80");
        c_.icon = QStringLiteral("#98989D");
        c_.messageIncoming = QStringLiteral("#2F2F30");
        c_.messageIncomingText = QStringLiteral("#E1E1E5");
        c_.success = QStringLiteral("#4CC38A");
        c_.warning = QStringLiteral("#E0AE5C");
        c_.danger = QStringLiteral("#FA5151");
        c_.info = QStringLiteral("#6CAFE8");
        c_.offline = QStringLiteral("#7C7F84");
        c_.badge = QStringLiteral("#FA5151");
        c_.badgeText = QStringLiteral("#FFFFFF");
        c_.dangerSoft = QStringLiteral("#3A2224");
        c_.scrim = QStringLiteral("#99000000");
        c_.shadowColor = QStringLiteral("#66000000");
        c_.toastBg = QStringLiteral("#F238383A");
        c_.toastText = QStringLiteral("#F2F2F2");
        c_.toastBorder = QStringLiteral("#454545");
        c_.toastDangerBg = QStringLiteral("#F2E05A5A");
        c_.toastDangerText = QStringLiteral("#FFFFFF");
        c_.tooltipBg = QStringLiteral("#F238383A");
        c_.tooltipText = QStringLiteral("#F2F2F2");
        c_.tooltipBorder = QStringLiteral("#454545");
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