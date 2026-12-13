#pragma once
#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QString>
#include <QTcpSocket>
#include <cstdint>
#include <functional>

namespace joe {

// Minimal zero-dependency HTTP/2 (h2c prior knowledge) gRPC client for localhost Android Emulator.
class GrpcClient final : public QObject {
    Q_OBJECT
public:
    using MessageCallback = std::function<void(const QByteArray&)>;
    using FinishCallback = std::function<void(bool ok, const QString& detail)>;

    explicit GrpcClient(QObject* parent = nullptr);
    ~GrpcClient() override;

    void connectToEmulator(int port, const QString& authToken);
    void disconnectFromEmulator();
    bool isConnected() const { return connected_; }
    bool isConnecting() const { return socket_.state() == QAbstractSocket::ConnectingState || socket_.state() == QAbstractSocket::HostLookupState; }
    int port() const { return port_; }

    // Starts a unary or server-streaming gRPC call on /android.emulation.control.EmulatorController/<method>.
    // Returns stream ID (>0) or 0 if not connected.
    std::uint32_t call(const QString& method,
                       const QByteArray& requestPayload,
                       MessageCallback onMessage,
                       FinishCallback onFinish = {});

    void cancelStream(std::uint32_t streamId);

signals:
    void connected();
    void disconnected(QString reason);

private:
    struct Stream {
        MessageCallback onMessage;
        FinishCallback onFinish;
        QByteArray rxBuf;
        qsizetype rxPos = 0;
        std::uint32_t unackedBytes = 0;
        bool receivedMessage = false;
    };

    void onSocketConnected();
    void onSocketReadyRead();
    void onSocketDisconnected();
    void onSocketError(QAbstractSocket::SocketError err);

    void sendFrame(std::uint8_t type, std::uint8_t flags, std::uint32_t streamId,
                   const QByteArray& payload);
    void sendWindowUpdate(std::uint32_t streamId, std::uint32_t increment);
    void handleFrame(std::uint8_t type, std::uint8_t flags, std::uint32_t streamId,
                     const char* payload, qsizetype payloadLen);
    void finishStream(std::uint32_t streamId, bool ok, const QString& detail);
    QByteArray encodeHeaders(const QString& method) const;

    QTcpSocket socket_;
    int port_ = 0;
    QString token_;
    bool connected_ = false;
    std::uint32_t nextStreamId_ = 1;
    std::uint32_t connUnackedBytes_ = 0;
    QByteArray rxRaw_;
    qsizetype rxRawPos_ = 0;
    QHash<std::uint32_t, Stream> streams_;
};

}  // namespace joe
