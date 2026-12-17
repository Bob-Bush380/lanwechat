#include "theme_bridge.hpp"

#include <QGuiApplication>
#include <QStyleHints>

namespace lw {

namespace {

struct AccentSpec {
    const char* id;
    const char* lightAccent;
    const char* lightHover;
    const char* lightSoft;
    const char* lightBubble;
    const char* lightBubbleText;
    const char* darkAccent;
    const char* darkHover;
    const char* darkSoft;
    const char* darkBubble;
    const char* darkBubbleText;
};

const AccentSpec kAccents[] = {
    // WeChat green is the default theme colour.
    {"green", "#07C160", "#06AD56", "#E6F7EE", "#95EC69", "#1D1D1F",
     "#07C160", "#2DD480", "#123B29", "#35D28D", "#1D1D1F"},
    {"blue", "#0066CC", "#0071E3", "#E9F2FC", "#0066CC", "#FFFFFF",
     "#0066CC", "#0071E3", "#0E2A45", "#0066CC", "#FFFFFF"},
    {"purple", "#7C5CFF", "#8F73FF", "#EFEBFF", "#7C5CFF", "#FFFFFF",
     "#8F73FF", "#A38CFF", "#241C44", "#7C5CFF", "#FFFFFF"},
    {"orange", "#F5732C", "#FF8540", "#FFF0E6", "#F5732C", "#FFFFFF",
     "#FF8A4C", "#FF9E6B", "#3A2015", "#F5732C", "#FFFFFF"},
    {"rose", "#E94F86", "#F4699A", "#FFEAF2", "#E94F86", "#FFFFFF",
     "#F4699A", "#F981AA", "#3A1826", "#E94F86", "#FFFFFF"},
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
    apply();
}

int ThemeBridge::windowRadius() const {
#ifdef Q_OS_WIN
    return dark_ ? 10 : 10;
#else
    // Linux: use square corners. Transparent frameless windows depend on the
    // compositor; opaque square surfaces are reliable on X11 and Wayland alike.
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
    c_.sidebarActive = c_.accentSoft;
    c_.badge = c_.accent;
    c_.bubbleMine = QString::fromLatin1(dark_ ? a->darkBubble : a->lightBubble);
    c_.bubbleTextMine = QString::fromLatin1(dark_ ? a->darkBubbleText : a->lightBubbleText);
}

void ThemeBridge::apply() {
    if (!dark_) {
        c_ = Palette{
            QStringLiteral("#F0F1F4"), QStringLiteral("#EBECEF"), QStringLiteral("#E1E3E8"),
            QStringLiteral("#E3EEFA"), QStringLiteral("#F4F5F7"), QStringLiteral("#EFF1F4"),
            QStringLiteral("#FFFFFF"), QStringLiteral("#FFFFFF"), QStringLiteral("#E8E9ED"),
            QStringLiteral("#E4E6EB"), QStringLiteral("#1D1D1F"), QStringLiteral("#333333"),
            QStringLiteral("#6F6F75"), QStringLiteral("#CFD2D9"), QStringLiteral("#0066CC"),
            QStringLiteral("#0071E3"), QStringLiteral("#E9F2FC"), QStringLiteral("#D6D8DE"),
            QStringLiteral("#E2E4E9"), QStringLiteral("#D70015"), QStringLiteral("#0066CC"),
            QStringLiteral("#0066CC"), QStringLiteral("#FFFFFF"), QStringLiteral("#FFFFFF"),
            QStringLiteral("#1D1D1F"), QStringLiteral("#FFFFFF"),
            QStringLiteral("#F5F5F7"), QStringLiteral("#1D1D1F"), QStringLiteral("#6E6E73"),
            QStringLiteral("#C2C5CC")};
    } else {
        c_ = Palette{
            QStringLiteral("#000000"), QStringLiteral("#1D1D1F"), QStringLiteral("#2A2A2C"),
            QStringLiteral("#0E2A45"), QStringLiteral("#1D1D1F"), QStringLiteral("#000000"),
            QStringLiteral("#1D1D1F"), QStringLiteral("#272729"), QStringLiteral("#272729"),
            QStringLiteral("#2A2A2C"), QStringLiteral("#F5F5F7"), QStringLiteral("#CCCCCC"),
            QStringLiteral("#A1A1A6"), QStringLiteral("#3A3A3C"), QStringLiteral("#0066CC"),
            QStringLiteral("#0071E3"), QStringLiteral("#0E2A45"), QStringLiteral("#333336"),
            QStringLiteral("#252527"), QStringLiteral("#FF6961"), QStringLiteral("#0066CC"),
            QStringLiteral("#0066CC"), QStringLiteral("#272729"), QStringLiteral("#FFFFFF"),
            QStringLiteral("#F5F5F7"), QStringLiteral("#1D1D1F"),
            QStringLiteral("#18181A"), QStringLiteral("#F5F5F7"), QStringLiteral("#A1A1A6"),
            QStringLiteral("#333338")};
    }
    applyAccent();
    ++revision_;
}

} // namespace lw
