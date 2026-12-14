#include "ipc/ipc_client.hpp"
#include "ui/main_window.hpp"
#include "ui/ui_common.hpp"

#include <QApplication>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QStyleFactory>
#include <QTimer>
#include <QVBoxLayout>

using namespace lanwechat;

class StartupSplash : public QWidget {
public:
    explicit StartupSplash() {
        setWindowFlags(Qt::SplashScreen | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        setAttribute(Qt::WA_TranslucentBackground, true);
        setFixedSize(440, 210);
        auto* v = new QVBoxLayout(this);
        v->setContentsMargins(36, 30, 36, 24);
        v->setSpacing(6);

        auto* logo = new QLabel(this);
        logo->setPixmap(ui::appLogoPixmap(56, 2.0));
        v->addWidget(logo);
        auto* title = new QLabel(QStringLiteral("邻犀"), this);
        title->setStyleSheet(
            QStringLiteral("font-size:22px; font-weight:700; letter-spacing:3px; color:#1A1A1A;"));
        v->addWidget(title);
        auto* sub = new QLabel(QStringLiteral("局域网即时通讯"), this);
        sub->setStyleSheet(QStringLiteral("font-size:12px; color:#7A7A7A;"));
        v->addWidget(sub);
        status_ = new QLabel(QStringLiteral("正在启动服务…"), this);
        status_->setStyleSheet(QStringLiteral("font-size:12px; color:#0284C7;"));
        v->addSpacing(10);
        v->addWidget(status_);
        v->addStretch(1);

        dots_ = new QTimer(this);
        dots_->setInterval(400);
        connect(dots_, &QTimer::timeout, this, [this]() {
            dotCount_ = (dotCount_ + 1) % 4;
            if (statusText_.isEmpty()) return;
            status_->setText(statusText_ + QString(dotCount_, QChar('.')));
        });
        dots_->start();
    }

    void setStatus(const QString& text) {
        statusText_ = text;
        status_->setText(text);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        QPainterPath path;
        path.addRoundedRect(rect().adjusted(1, 1, -1, -1), 18, 18);
        p.fillPath(path, QColor("#FFFFFF"));
        p.setPen(QPen(QColor("#E5E5E5"), 1));
        p.drawPath(path);
    }

private:
    QLabel* status_ = nullptr;
    QTimer* dots_ = nullptr;
    QString statusText_ = QStringLiteral("正在启动服务");
    int dotCount_ = 0;
};

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("邻犀"));
    QApplication::setApplicationDisplayName(QStringLiteral("邻犀"));
    QApplication::setOrganizationName(QStringLiteral("LanWeChat"));
    QApplication::setApplicationVersion(QStringLiteral("0.1.0"));
    QApplication::setWindowIcon(ui::appLogoIcon());
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    QFont font;
    font.setFamilies({QStringLiteral("Microsoft YaHei UI"), QStringLiteral("PingFang SC"),
                      QStringLiteral("Noto Sans CJK SC"), QStringLiteral("Microsoft YaHei"),
                      QStringLiteral("Segoe UI")});
    font.setPixelSize(13);
    font.setStyleStrategy(QFont::PreferAntialias);
    QApplication::setFont(font);
    qApp->setStyleSheet(ui::appStyleSheet(ui::ThemeManager::instance().theme()));

    auto* splash = new StartupSplash();
    if (auto* screen = QGuiApplication::primaryScreen()) {
        const QRect g = screen->availableGeometry();
        splash->move(g.center() - QPoint(splash->width() / 2, splash->height() / 2));
    }
    splash->show();

    ipc::IpcClient ipc;
    ui::MainWindow window(&ipc);

    QObject::connect(&ipc, &ipc::IpcClient::errorReceived, splash,
                     [splash](quint32 code, const QString& message) {
                         if (code <= 3)
                             splash->setStatus(QStringLiteral("无法连接核心：") + message);
                     });

    ipc.startAndConnect();
    window.start();

    // Close the splash as soon as the login window or the main window is up.
    auto* poll = new QTimer(&app);
    poll->setInterval(150);
    QObject::connect(poll, &QTimer::timeout, splash, [splash, &window]() {
        if (window.isVisible()) {
            splash->close();
            return;
        }
        for (auto* w : QApplication::topLevelWidgets()) {
            if (w != splash && w->isWindow() && w->isVisible()) {
                splash->close();
                return;
            }
        }
    });
    poll->start();

    return app.exec();
}
