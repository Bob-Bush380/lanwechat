#include "ipc_client.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTextStream>
#include <QTimer>

#include <cstring>

#ifndef Q_OS_WIN
#include <unistd.h>
#endif

namespace lanwechat::ipc {

QString IpcClient::defaultDataDir() {
    const QString override = qEnvironmentVariable("LANWECHAT_DATA_DIR").trimmed();
    if (!override.isEmpty()) return override;
    QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
#ifndef Q_OS_WIN
#ifndef Q_OS_MACOS
    if (docs.isEmpty()) {
        const QString cnDocs = QDir::homePath() + QStringLiteral("/文档");
        const QString enDocs = QDir::homePath() + QStringLiteral("/Documents");
        if (QFileInfo::exists(cnDocs) && !QFileInfo::exists(enDocs)) {
            docs = cnDocs;
        }
    }
#endif
#endif
    if (docs.isEmpty()) {
        docs = QDir::homePath() + QStringLiteral("/Documents");
    }
    if (!docs.isEmpty()) {
        return QDir(docs).filePath(QStringLiteral("lanchat"));
    }
    return QDir::currentPath() + QStringLiteral("/lanchat");
}

QString IpcClient::defaultEndpoint() {
#ifdef Q_OS_WIN
    const QString override = qEnvironmentVariable("LANWECHAT_IPC_ENDPOINT");
    if (!override.isEmpty()) return override;
    return QStringLiteral("\\\\.\\pipe\\lanwechat-core-v1");
#else
    const QString override = qEnvironmentVariable("LANWECHAT_IPC_ENDPOINT");
    if (!override.isEmpty()) return override;
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR", QStringLiteral("/tmp"));
    return runtime + QStringLiteral("/lanwechat-core-%1.sock").arg(::getuid());
#endif
}

IpcClient::IpcClient(QObject* parent) : QObject(parent) {
    socket_ = new QLocalSocket(this);
    connect(socket_, &QLocalSocket::connected, this, &IpcClient::onSocketConnected);
    connect(socket_, &QLocalSocket::readyRead, this, &IpcClient::onSocketReadyRead);
    connect(socket_, &QLocalSocket::errorOccurred, this, &IpcClient::onSocketError);
    connect(socket_, &QLocalSocket::disconnected, this, [this]() {
        authenticated_ = false;
        const auto pendingCopy = pending_;
        pending_.clear();
        for (auto it = pendingCopy.constBegin(); it != pendingCopy.constEnd(); ++it) {
            if (it.value()) {
                AppResponse fail;
                fail.ok = false;
                fail.error = "与核心服务连接已断开";
                it.value()(fail);
            }
        }
        emit disconnected();
        if (!shuttingDown_ && !endpoint_.isEmpty()) {
            QTimer::singleShot(300, this, [this]() { tryConnectNext(); });
        }
    });
}

IpcClient::~IpcClient() {
    if (coreProc_ && coreProc_->state() != QProcess::NotRunning) {
        coreProc_->terminate();
        if (!coreProc_->waitForFinished(1500)) coreProc_->kill();
    }
}

QString IpcClient::resolveCoreBinary(const QString& explicitPath) const {
    if (!explicitPath.isEmpty() && QFileInfo::exists(explicitPath)) return explicitPath;
    const QString env = qEnvironmentVariable("LANWECHAT_CORE_BIN");
    if (!env.isEmpty() && QFileInfo::exists(env)) return env;

    QStringList candidates;
    const QString appDir = QCoreApplication::applicationDirPath();
#ifdef Q_OS_WIN
    candidates << appDir + QStringLiteral("/wechat-core.exe")
               << appDir + QStringLiteral("/core-daemon.exe")
               << appDir + QStringLiteral("/../core-daemon/wechat-core.exe")
               << appDir + QStringLiteral("/../core-daemon/core-daemon.exe")
               << appDir + QStringLiteral("/../../target/release/wechat-core.exe")
               << appDir + QStringLiteral("/../../target/release/core-daemon.exe")
               << appDir + QStringLiteral("/../../../target/release/wechat-core.exe")
               << appDir + QStringLiteral("/../../../target/release/core-daemon.exe")
               << appDir + QStringLiteral("/../../target/debug/wechat-core.exe")
               << appDir + QStringLiteral("/../../target/debug/core-daemon.exe")
               << appDir + QStringLiteral("/../../../target/debug/wechat-core.exe")
               << appDir + QStringLiteral("/../../../target/debug/core-daemon.exe");
#else
    candidates << appDir + QStringLiteral("/wechat-core")
               << appDir + QStringLiteral("/core-daemon")
               << appDir + QStringLiteral("/../core-daemon/wechat-core")
               << appDir + QStringLiteral("/../core-daemon/core-daemon")
               << appDir + QStringLiteral("/../../target/release/wechat-core")
               << appDir + QStringLiteral("/../../target/release/core-daemon")
               << appDir + QStringLiteral("/../../../target/release/wechat-core")
               << appDir + QStringLiteral("/../../../target/release/core-daemon")
               << appDir + QStringLiteral("/../../target/debug/wechat-core")
               << appDir + QStringLiteral("/../../target/debug/core-daemon")
               << appDir + QStringLiteral("/../../../target/debug/wechat-core")
               << appDir + QStringLiteral("/../../../target/debug/core-daemon");
#endif
    for (const auto& c : candidates) {
        if (QFileInfo::exists(c)) return QFileInfo(c).absoluteFilePath();
    }
    QString inPath = QStandardPaths::findExecutable(QStringLiteral("wechat-core"));
    if (inPath.isEmpty()) inPath = QStandardPaths::findExecutable(QStringLiteral("core-daemon"));
    return inPath;
}

QString IpcClient::readToken() const {
    QFile f(dataDir_ + QStringLiteral("/ipc.token"));
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll()).trimmed();
}

void IpcClient::attachToCore(const QString& dataDir) {
    dataDir_ = dataDir.isEmpty() ? defaultDataDir() : dataDir;
    endpoint_ = defaultEndpoint();
    authToken_ = readToken();
    if (authToken_.isEmpty()) {
        emit logMessage(QStringLiteral("未找到 IPC 令牌，尝试启动核心进程"));
        ensureCoreProcess(QString());
        return;
    }
    tryConnectNext();
}

bool IpcClient::startAndConnect(const QString& coreExecutablePath, const QString& dataDir) {
    dataDir_ = dataDir.isEmpty() ? defaultDataDir() : dataDir;
    QDir().mkpath(dataDir_);
    endpoint_ = defaultEndpoint();
    authToken_ = readToken();

    if (authToken_.isEmpty()) {
        ensureCoreProcess(coreExecutablePath);
    } else {
        // A stale token file may exist while the daemon is gone: connect first,
        // and fall back to launching if the pipe does not accept us.
        connectRetries_ = 0;
        tryConnectNext();
    }
    return true;
}

void IpcClient::ensureCoreProcess(const QString& explicitPath) {
    if (coreProc_ && coreProc_->state() != QProcess::NotRunning) return;
    const QString bin = resolveCoreBinary(explicitPath);
    if (bin.isEmpty()) {
        emit logMessage(QStringLiteral("找不到 wechat-core 可执行文件，请设置 LANWECHAT_CORE_BIN"));
        emit errorReceived(1, QStringLiteral("核心进程不存在"));
        return;
    }
    coreProc_ = new QProcess(this);
    coreProc_->setProcessChannelMode(QProcess::SeparateChannels);
    connect(coreProc_, &QProcess::readyReadStandardError, this, [this]() {
        const QString line = QString::fromUtf8(coreProc_->readAllStandardError()).trimmed();
        if (!line.isEmpty()) emit logMessage(QStringLiteral("[core] ") + line);
    });
    connect(coreProc_, &QProcess::readyReadStandardOutput, this, [this]() {
        const QString line = QString::fromUtf8(coreProc_->readAllStandardOutput()).trimmed();
        if (!line.isEmpty()) emit logMessage(QStringLiteral("[core] ") + line);
    });
    connect(coreProc_, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            &IpcClient::onCoreFinished);

    QStringList args{QStringLiteral("--data-dir"), dataDir_, QStringLiteral("--ipc-endpoint"),
                     endpoint_};
    coreProc_->start(bin, args);
    launchedCore_ = true;
    emit logMessage(QStringLiteral("启动核心进程: ") + bin);

    // Wait for the daemon to create the token file and pipe.
    connectRetries_ = 0;
    QTimer::singleShot(250, this, [this]() { attachToCore(dataDir_); });
}

void IpcClient::tryConnectNext() {
    if (socket_->state() != QLocalSocket::UnconnectedState) return;
    if (authToken_.isEmpty()) authToken_ = readToken();
    if (authToken_.isEmpty()) {
        if (++connectRetries_ < 40) {
            QTimer::singleShot(150, this, [this]() { tryConnectNext(); });
        } else {
            emit errorReceived(2, QStringLiteral("核心进程未就绪（缺少 IPC 令牌）"));
        }
        return;
    }
    socket_->connectToServer(endpoint_);
}

void IpcClient::onSocketConnected() {
    connectRetries_ = 0;
    IpcPacket pkt;
    pkt.request_id = 0;
    pkt.payload = AuthHandshakeRequest{authToken_.toStdString(), kProtocolVersion};
    sendRawPacket(pkt);
}

void IpcClient::onSocketError(QLocalSocket::LocalSocketError err) {
    if (err == QLocalSocket::ServerNotFoundError ||
        err == QLocalSocket::ConnectionRefusedError) {
        if (!launchedCore_) {
            ensureCoreProcess(QString());
            return;
        }
        if (++connectRetries_ < 40) {
            QTimer::singleShot(150, this, [this]() { tryConnectNext(); });
        } else {
            emit errorReceived(3, QStringLiteral("无法连接核心进程"));
        }
    }
}

void IpcClient::onCoreFinished(int exitCode, QProcess::ExitStatus status) {
    emit logMessage(QStringLiteral("核心进程退出: %1 (%2)")
                        .arg(exitCode)
                        .arg(status == QProcess::CrashExit ? QStringLiteral("crash")
                                                           : QStringLiteral("normal")));
    if (!shuttingDown_) {
        authenticated_ = false;
        emit disconnected();
    }
}

void IpcClient::sendRawPacket(const IpcPacket& pkt) {
    if (socket_->state() != QLocalSocket::ConnectedState) return;
    auto frame = encodeLengthPrefixedFrame(pkt);
    socket_->write(reinterpret_cast<const char*>(frame.data()),
                   static_cast<qint64>(frame.size()));
    socket_->flush();
}

void IpcClient::onSocketReadyRead() {
    readBuf_.append(socket_->readAll());
    while (readBuf_.size() >= 4) {
        const auto* p = reinterpret_cast<const uint8_t*>(readBuf_.constData());
        uint32_t len = (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
                       (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
        if (len == 0 || len > kMaxFrameBytes) {
            emit errorReceived(4, QStringLiteral("IPC 帧长度非法"));
            socket_->disconnectFromServer();
            readBuf_.clear();
            return;
        }
        if (readBuf_.size() < static_cast<int>(4 + len)) return;
        const auto* body = p + 4;
        auto pkt = decodePacket(body, len);
        readBuf_.remove(0, static_cast<int>(4 + len));
        if (!pkt) {
            emit errorReceived(5, QStringLiteral("IPC 数据解析失败"));
            continue;
        }
        handleDecodedPacket(*pkt);
    }
}

void IpcClient::handleDecodedPacket(const IpcPacket& pkt) {
    if (auto* r = std::get_if<AuthHandshakeResponse>(&pkt.payload)) {
        if (r->accepted) {
            authenticated_ = true;
            emit authenticated(QString::fromStdString(r->core_version));
        } else {
            emit errorReceived(6, QString::fromStdString(r->message));
        }
        return;
    }
    if (auto* r = std::get_if<PongResponse>(&pkt.payload)) {
        emit pongReceived(pkt.request_id, r->client_timestamp_ms, r->core_timestamp_ms,
                          QString::fromStdString(r->echo_payload));
        return;
    }
    if (auto* r = std::get_if<ErrorResponse>(&pkt.payload)) {
        emit errorReceived(r->code, QString::fromStdString(r->message));
        return;
    }
    if (auto* ev = std::get_if<CoreEvent>(&pkt.payload)) {
        if (auto* hb = std::get_if<HeartbeatEvent>(&ev->kind)) {
            emit heartbeatReceived(hb->core_timestamp_ms, hb->uptime_secs);
        } else if (auto* ready = std::get_if<CoreReadyEvent>(&ev->kind)) {
            emit coreReady(QString::fromStdString(ready->data_dir),
                           QString::fromStdString(ready->ipc_endpoint));
        }
        emit eventReceived(*ev);
        return;
    }
    if (auto* r = std::get_if<AppResponse>(&pkt.payload)) {
        auto it = pending_.find(pkt.request_id);
        if (it != pending_.end()) {
            auto cb = it.value();
            pending_.erase(it);
            if (cb) cb(*r);
        }
        return;
    }
}

void IpcClient::request(const AppRequest& req, ResponseCallback cb) {
    if (socket_->state() != QLocalSocket::ConnectedState) {
        if (!shuttingDown_ && socket_->state() == QLocalSocket::UnconnectedState && !endpoint_.isEmpty()) {
            tryConnectNext();
        }
        if (cb) {
            QTimer::singleShot(0, this, [cb = std::move(cb)]() {
                AppResponse fail;
                fail.ok = false;
                fail.error = "与核心服务连接尚未就绪，请稍后重试";
                cb(fail);
            });
        }
        return;
    }
    const quint64 id = nextReqId_++;
    if (cb) pending_.insert(id, std::move(cb));
    IpcPacket pkt;
    pkt.request_id = id;
    pkt.payload = req;
    sendRawPacket(pkt);
}

void IpcClient::sendPing(const QString& echoPayload) {
    IpcPacket pkt;
    pkt.request_id = nextReqId_++;
    pkt.payload = PingRequest{QDateTime::currentMSecsSinceEpoch(), echoPayload.toStdString()};
    sendRawPacket(pkt);
}

void IpcClient::requestShutdown(const QString& reason) {
    shuttingDown_ = true;
    IpcPacket pkt;
    pkt.request_id = nextReqId_++;
    pkt.payload = ShutdownRequest{reason.toStdString()};
    sendRawPacket(pkt);
}

} // namespace lanwechat::ipc
