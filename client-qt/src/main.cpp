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
        QPixmap pm(56, 56);
        pm.fill(Qt::transparent);
        {
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing, true);
            QLinearGradient g(0, 0, 56, 56);
            g.setColorAt(0, QColor("#0ADB6D"));
            g.setColorAt(1, QColor("#05A24F"));
            p.setBrush(g);
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(QRectF(0, 0, 56, 56), 14, 14);
            p.drawPixmap(14, 14, ui::iconPixmap(ui::Icon::Chat, Qt::white, 28));
        }
        logo->setPixmap(pm);
        v->addWidget(logo);
        auto* title = new QLabel(QStringLiteral("LAN WECHAT"), this);
        title->setStyleSheet(
            QStringLiteral("font-size:22px; font-weight:600; letter-spacing:2px; color:#1A1A1A;"));
        v->addWidget(title);
        auto* sub = new QLabel(QStringLiteral("局域网 · 端到端加密"), this);
        sub->setStyleSheet(QStringLiteral("font-size:12px; color:#7A7A7A;"));
        v->addWidget(sub);
        status_ = new QLabel(QStringLiteral("正在启动加密核心…"), this);
        status_->setStyleSheet(QStringLiteral("font-size:12px; color:#07A854;"));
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
    QString statusText_ = QStringLiteral("正在启动加密核心");
    int dotCount_ = 0;
};

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("LAN WECHAT"));
    QApplication::setOrganizationName(QStringLiteral("LanWeChat"));
    QApplication::setApplicationVersion(QStringLiteral("0.1.0"));
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    QFont font(QStringLiteral("Microsoft YaHei UI"));
    font.setPixelSize(13);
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
