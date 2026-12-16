#include "theme_bridge.hpp"

#include <QGuiApplication>
#include <QStyleHints>

namespace lw {

ThemeBridge::ThemeBridge(QObject* parent) : QObject(parent) {
    // Follow the OS scheme on first start when no saved theme exists yet.
    bool preferDark = false;
    if (auto* hints = QGuiApplication::styleHints()) {
        preferDark = hints->colorScheme() == Qt::ColorScheme::Dark;
    }
    dark_ = preferDark;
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

void ThemeBridge::setTheme(const QString& name) {
    const bool wantDark = name.trimmed().compare(QStringLiteral("dark"), Qt::CaseInsensitive) == 0;
    setDark(wantDark);
}

void ThemeBridge::setDark(bool dark) {
    if (dark_ == dark) return;
    dark_ = dark;
    apply();
    emit themeChanged();
}

void ThemeBridge::toggle() { setDark(!dark_); }

void ThemeBridge::apply() {
    if (!dark_) {
        c_ = Palette{
            QStringLiteral("#FFFFFF"), QStringLiteral("#F5F5F7"), QStringLiteral("#EBEBED"),
            QStringLiteral("#E9F2FC"), QStringLiteral("#F5F5F7"), QStringLiteral("#FFFFFF"),
            QStringLiteral("#F5F5F7"), QStringLiteral("#FFFFFF"), QStringLiteral("#EBEBED"),
            QStringLiteral("#F0F0F2"), QStringLiteral("#1D1D1F"), QStringLiteral("#333333"),
            QStringLiteral("#7A7A7A"), QStringLiteral("#D2D2D7"), QStringLiteral("#0066CC"),
            QStringLiteral("#0071E3"), QStringLiteral("#E9F2FC"), QStringLiteral("#E0E0E0"),
            QStringLiteral("#F0F0F0"), QStringLiteral("#D70015"), QStringLiteral("#0066CC"),
            QStringLiteral("#0066CC"), QStringLiteral("#F5F5F7"), QStringLiteral("#FFFFFF"),
            QStringLiteral("#1D1D1F"), QStringLiteral("#FFFFFF")};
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
            QStringLiteral("#F5F5F7"), QStringLiteral("#1D1D1F")};
    }
    ++revision_;
}

} // namespace lw
