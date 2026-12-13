#pragma once

#include "pb_wire.hpp"

#include <QByteArray>
#include <QHash>
#include <QLocalSocket>
#include <QObject>
#include <QProcess>
#include <QString>
#include <cstdint>
#include <functional>

namespace lanwechat::ipc {

class IpcClient : public QObject {
    Q_OBJECT
public:
    using ResponseCallback = std::function<void(const AppResponse&)>;

    explicit IpcClient(QObject* parent = nullptr);
    ~IpcClient() override;

    bool startAndConnect(const QString& coreExecutablePath = QString(),
                         const QString& dataDir = QString());

    void sendPing(const QString& echoPayload);
    void requestShutdown(const QString& reason = QStringLiteral("ui_exit"));
    void request(const AppRequest& req, ResponseCallback cb = {});
    void attachToCore(const QString& dataDir = QString());

    bool isAuthenticated() const { return authenticated_; }
    QString endpoint() const { return endpoint_; }
    QString dataDir() const { return dataDir_; }
    static QString defaultDataDir();
    static QString defaultEndpoint();

signals:
    void authenticated(const QString& coreVersion);
    void coreReady(const QString& dataDir, const QString& ipcEndpoint);
    void pongReceived(quint64 requestId, qint64 clientTsMs, qint64 coreTsMs, const QString& echo);
    void heartbeatReceived(qint64 coreTsMs, quint64 uptimeSecs);
    void errorReceived(quint32 code, const QString& message);
    void eventReceived(const lanwechat::ipc::CoreEvent& event);
    void disconnected();
    void logMessage(const QString& line);

private slots:
    void onSocketConnected();
    void onSocketReadyRead();
    void onSocketError(QLocalSocket::LocalSocketError err);
    void onCoreFinished(int exitCode, QProcess::ExitStatus status);

private:
    void tryConnectNext();
    void sendRawPacket(const IpcPacket& pkt);
    void handleDecodedPacket(const IpcPacket& pkt);
    QString resolveCoreBinary(const QString& explicitPath) const;
    QString readToken() const;
    void ensureCoreProcess(const QString& explicitPath);

    QProcess* coreProc_ = nullptr;
    QLocalSocket* socket_ = nullptr;
    QByteArray readBuf_;
    QString endpoint_;
    QString dataDir_;
    QString authToken_;
    uint64_t nextReqId_ = 1;
    int connectRetries_ = 0;
    bool authenticated_ = false;
    bool shuttingDown_ = false;
    bool launchedCore_ = false;
    QHash<quint64, ResponseCallback> pending_;
};

} // namespace lanwechat::ipc
