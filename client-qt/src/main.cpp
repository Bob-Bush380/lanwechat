#include "app/app_controller.hpp"
#include "app/app_util.hpp"
#include "app/providers.hpp"
#include "app/theme_bridge.hpp"
#include "ipc/ipc_client.hpp"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QUrl>

using namespace lw;

int main(int argc, char** argv) {
    // QApplication is used for QSystemTrayIcon only; all visible UI is QML/Qt Quick.
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    QApplication::setApplicationName(QStringLiteral("邻犀"));
    QApplication::setApplicationDisplayName(QStringLiteral("邻犀"));
    QApplication::setOrganizationName(QStringLiteral("LanWeChat"));
    QApplication::setApplicationVersion(QStringLiteral("0.1.0"));
    QApplication::setWindowIcon(appLogoIcon());

    for (const char* path : {":/fonts/Inter-Light.ttf", ":/fonts/Inter-Regular.ttf",
                             ":/fonts/Inter-SemiBold.ttf", ":/fonts/Inter-Bold.ttf"}) {
        QFontDatabase::addApplicationFont(QString::fromLatin1(path));
    }
    QFont font;
    font.setFamilies({QStringLiteral("Microsoft YaHei UI"), QStringLiteral("Microsoft YaHei"),
                      QStringLiteral("Segoe UI"), QStringLiteral("Noto Sans CJK SC"),
                      QStringLiteral("Noto Sans")});
    font.setPixelSize(14);
    // Medium (500) renders as a solid normal weight on Windows instead of the
    // thin Light face that the bundled Inter family could resolve to.
    font.setWeight(QFont::Medium);
    QApplication::setFont(font);

    // Weak Linux targets (no DRI device, or explicit opt-in) can run the flat QML
    // UI on the software scene graph backend. The UI avoids shader effects,
    // shadows and blur so both GPU and software paths render identically.
#ifdef Q_OS_LINUX
    if (!qEnvironmentVariableIsSet("LANWECHAT_SOFTWARE_RENDER") &&
        !QFileInfo::exists(QStringLiteral("/dev/dri"))) {
        qputenv("LANWECHAT_SOFTWARE_RENDER", "1");
    }
#endif
    if (qEnvironmentVariable("LANWECHAT_SOFTWARE_RENDER") == QLatin1String("1")) {
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    }
    // Qt Quick Controls Basic style: lightweight, fully custom-styled, no native
    // platform theme/widget dependencies.
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("icon"), new IconImageProvider());
    engine.addImageProvider(QStringLiteral("avatar"), new AvatarImageProvider());

    ThemeBridge theme;
    ipc::IpcClient ipc;
    AppController controller(&ipc, &theme);

    engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
    engine.rootContext()->setContextProperty(QStringLiteral("bridge"), &controller);

    QObject::connect(&ipc, &ipc::IpcClient::logMessage, [](const QString& line) {
        std::fprintf(stderr, "%s\n", line.toUtf8().constData());
    });

    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) return -1;

    controller.start();
    return app.exec();
}
