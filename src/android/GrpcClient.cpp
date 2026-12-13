#include "GrpcClient.h"
#include <QHostAddress>

namespace joe {
namespace {

void appendU32BE(QByteArray& out, std::uint32_t v) {
    out.append(static_cast<char>((v >> 24) & 0xFFu));
    out.append(static_cast<char>((v >> 16) & 0xFFu));
    out.append(static_cast<char>((v >> 8) & 0xFFu));
    out.append(static_cast<char>(v & 0xFFu));
}

std::uint32_t readU32BE(const char* p) {
    return (static_cast<std::uint32_t>(static_cast<unsigned char>(p[0])) << 24) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(p[1])) << 16) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(p[2])) << 8) |
           static_cast<std::uint32_t>(static_cast<unsigned char>(p[3]));
}

void appendHpackInt(QByteArray& out, std::uint8_t prefixByte, int prefixBits, std::uint64_t val) {
    const std::uint64_t maxPrefix = (1ULL << prefixBits) - 1;
    if (val < maxPrefix) {
        out.append(static_cast<char>(prefixByte | static_cast<std::uint8_t>(val)));
        return;
    }
    out.append(static_cast<char>(prefixByte | static_cast<std::uint8_t>(maxPrefix)));
    val -= maxPrefix;
    while (val >= 128) {
        out.append(static_cast<char>((val & 0x7Fu) | 0x80u));
        val >>= 7;
    }
    out.append(static_cast<char>(val));
}

void appendHpackString(QByteArray& out, const QByteArray& s) {
    appendHpackInt(out, 0x00, 7, static_cast<std::uint64_t>(s.size()));
    out.append(s);
}

void appendLiteralHeaderIndexedName(QByteArray& out, std::uint64_t nameIndex,
                                    const QByteArray& value) {
    // Literal Header Field without Indexing (0000xxxx, 4-bit prefix)
    appendHpackInt(out, 0x00, 4, nameIndex);
    appendHpackString(out, value);
}

void appendLiteralHeaderNewName(QByteArray& out, const QByteArray& name, const QByteArray& value) {
    out.append(static_cast<char>(0x00));
    appendHpackString(out, name);
    appendHpackString(out, value);
}

}  // namespace

GrpcClient::GrpcClient(QObject* parent) : QObject(parent), socket_(this) {
    socket_.setSocketOption(QAbstractSocket::LowDelayOption, 1);
    connect(&socket_, &QTcpSocket::connected, this, &GrpcClient::onSocketConnected);
    connect(&socket_, &QTcpSocket::readyRead, this, &GrpcClient::onSocketReadyRead);
    connect(&socket_, &QTcpSocket::disconnected, this, &GrpcClient::onSocketDisconnected);
    connect(&socket_, &QTcpSocket::errorOccurred, this, &GrpcClient::onSocketError);
}

GrpcClient::~GrpcClient() {
    disconnectFromEmulator();
}

void GrpcClient::connectToEmulator(int port, const QString& authToken) {
    disconnectFromEmulator();
    if (port <= 0 || port > 65535) return;
    port_ = port;
    token_ = authToken.trimmed();
    nextStreamId_ = 1;
    connUnackedBytes_ = 0;
    rxRaw_.clear();
    rxRawPos_ = 0;
    socket_.connectToHost(QHostAddress::LocalHost, static_cast<quint16>(port));
}

void GrpcClient::disconnectFromEmulator() {
    const bool wasConnected = connected_;
    connected_ = false;
    auto copy = std::move(streams_);
    streams_.clear();
    for (auto it = copy.begin(); it != copy.end(); ++it) {
        if (it.value().onFinish) it.value().onFinish(false, QStringLiteral("gRPC 连接已关闭"));
    }
    rxRaw_.clear();
    rxRawPos_ = 0;
    if (socket_.state() != QAbstractSocket::UnconnectedState) {
        socket_.abort();
    }
    port_ = 0;
    if (wasConnected) emit disconnected(QStringLiteral("已断开"));
}

void GrpcClient::onSocketConnected() {
    // HTTP/2 client connection preface (RFC 7540 Section 3.5)
    socket_.write("PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n", 24);

    // Client SETTINGS: INITIAL_WINDOW_SIZE=32MB, MAX_FRAME_SIZE=16MB-1
    QByteArray settings;
    settings.append(static_cast<char>(0x00));
    settings.append(static_cast<char>(0x04));  // SETTINGS_INITIAL_WINDOW_SIZE
    appendU32BE(settings, 32u * 1024u * 1024u);
    settings.append(static_cast<char>(0x00));
    settings.append(static_cast<char>(0x05));  // SETTINGS_MAX_FRAME_SIZE
    appendU32BE(settings, 16777215u);
    sendFrame(0x04, 0x00, 0, settings);

    // Open connection-level receive window by +64MB for smooth 30-60fps RGBA8888 streaming
    sendWindowUpdate(0, 64u * 1024u * 1024u);
    socket_.flush();

    connected_ = true;
    emit connected();
}

void GrpcClient::onSocketDisconnected() {
    if (!connected_ && streams_.isEmpty()) return;
    connected_ = false;
    auto copy = std::move(streams_);
    streams_.clear();
    for (auto it = copy.begin(); it != copy.end(); ++it) {
        if (it.value().onFinish) it.value().onFinish(false, QStringLiteral("gRPC 连接已断开"));
    }
    emit disconnected(QStringLiteral("gRPC 连接已断开"));
}

void GrpcClient::onSocketError(QAbstractSocket::SocketError) {
    if (!connected_ && streams_.isEmpty()) return;
    auto reason = socket_.errorString();
    connected_ = false;
    auto copy = std::move(streams_);
    streams_.clear();
    for (auto it = copy.begin(); it != copy.end(); ++it) {
        if (it.value().onFinish) it.value().onFinish(false, reason);
    }
    emit disconnected(reason);
}

void GrpcClient::sendFrame(std::uint8_t type, std::uint8_t flags, std::uint32_t streamId,
                           const QByteArray& payload) {
    const std::uint32_t len = static_cast<std::uint32_t>(payload.size());
    char hdr[9];
    hdr[0] = static_cast<char>((len >> 16) & 0xFFu);
    hdr[1] = static_cast<char>((len >> 8) & 0xFFu);
    hdr[2] = static_cast<char>(len & 0xFFu);
    hdr[3] = static_cast<char>(type);
    hdr[4] = static_cast<char>(flags);
    hdr[5] = static_cast<char>((streamId >> 24) & 0x7Fu);
    hdr[6] = static_cast<char>((streamId >> 16) & 0xFFu);
    hdr[7] = static_cast<char>((streamId >> 8) & 0xFFu);
    hdr[8] = static_cast<char>(streamId & 0xFFu);
    socket_.write(hdr, 9);
    if (!payload.isEmpty()) socket_.write(payload);
}

void GrpcClient::sendWindowUpdate(std::uint32_t streamId, std::uint32_t increment) {
    if (increment == 0) return;
    QByteArray p;
    appendU32BE(p, increment & 0x7FFFFFFFu);
    sendFrame(0x08, 0x00, streamId, p);
}

QByteArray GrpcClient::encodeHeaders(const QString& method) const {
    QByteArray h;
    // :method: POST (static table index 3)
    h.append(static_cast<char>(0x83));
    // :scheme: http (static table index 6)
    h.append(static_cast<char>(0x86));
    // :path (static index 4)
    const QByteArray path =
        QByteArray("/android.emulation.control.EmulatorController/") + method.toUtf8();
    appendLiteralHeaderIndexedName(h, 4, path);
    // :authority (static index 1)
    appendLiteralHeaderIndexedName(h, 1, QByteArray("127.0.0.1:") + QByteArray::number(port_));
    // content-type (static index 31)
    appendLiteralHeaderIndexedName(h, 31, QByteArray("application/grpc"));
    // te: trailers
    appendLiteralHeaderNewName(h, QByteArray("te"), QByteArray("trailers"));
    // grpc-encoding: identity
    appendLiteralHeaderNewName(h, QByteArray("grpc-encoding"), QByteArray("identity"));
    // authorization (static index 23)
    if (!token_.isEmpty()) {
        appendLiteralHeaderIndexedName(h, 23, QByteArray("Bearer ") + token_.toUtf8());
    }
    return h;
}

std::uint32_t GrpcClient::call(const QString& method, const QByteArray& requestPayload,
                               MessageCallback onMessage, FinishCallback onFinish) {
    if (!connected_ || socket_.state() != QAbstractSocket::ConnectedState) {
        if (onFinish) onFinish(false, QStringLiteral("gRPC 未连接"));
        return 0;
    }

    const std::uint32_t sid = nextStreamId_;
    nextStreamId_ += 2;

    Stream st;
    st.onMessage = std::move(onMessage);
    st.onFinish = std::move(onFinish);
    streams_.insert(sid, std::move(st));

    // 1. HEADERS (END_HEADERS = 0x04)
    sendFrame(0x01, 0x04, sid, encodeHeaders(method));

    // 2. gRPC length-prefixed DATA frame(s), ending with END_STREAM (0x01)
    QByteArray body;
    body.reserve(5 + requestPayload.size());
    body.append(static_cast<char>(0x00));  // uncompressed
    appendU32BE(body, static_cast<std::uint32_t>(requestPayload.size()));
    body.append(requestPayload);

    constexpr qsizetype kChunk = 16384;
    qsizetype offset = 0;
    while (offset < body.size()) {
        const qsizetype n = std::min(kChunk, body.size() - offset);
        const bool last = (offset + n >= body.size());
        sendFrame(0x00, last ? 0x01 : 0x00, sid, body.mid(offset, n));
        offset += n;
    }
    socket_.flush();
    return sid;
}

void GrpcClient::cancelStream(std::uint32_t streamId) {
    if (streamId == 0) return;
    if (streams_.remove(streamId) && connected_ &&
        socket_.state() == QAbstractSocket::ConnectedState) {
        QByteArray errCode;
        appendU32BE(errCode, 0x08u);  // CANCEL
        sendFrame(0x03, 0x00, streamId, errCode);
        socket_.flush();
    }
}

void GrpcClient::onSocketReadyRead() {
    rxRaw_.append(socket_.readAll());
    bool needFlush = false;
    while (rxRaw_.size() - rxRawPos_ >= 9) {
        const char* p = rxRaw_.constData() + rxRawPos_;
        const std::uint32_t len =
            (static_cast<std::uint32_t>(static_cast<unsigned char>(p[0])) << 16) |
            (static_cast<std::uint32_t>(static_cast<unsigned char>(p[1])) << 8) |
            static_cast<std::uint32_t>(static_cast<unsigned char>(p[2]));
        if (rxRaw_.size() - rxRawPos_ < static_cast<qsizetype>(9 + len)) break;

        const std::uint8_t type = static_cast<std::uint8_t>(p[3]);
        const std::uint8_t flags = static_cast<std::uint8_t>(p[4]);
        const std::uint32_t sid = readU32BE(p + 5) & 0x7FFFFFFFu;
        const char* payloadPtr = p + 9;
        rxRawPos_ += static_cast<qsizetype>(9 + len);

        handleFrame(type, flags, sid, payloadPtr, static_cast<qsizetype>(len));
        needFlush = true;
        if (!connected_) return;
    }
    if (rxRawPos_ >= rxRaw_.size()) {
        rxRaw_.clear();
        rxRawPos_ = 0;
    } else if (rxRawPos_ >= 131072) {
        rxRaw_.remove(0, rxRawPos_);
        rxRawPos_ = 0;
    }
    if (needFlush && connected_) socket_.flush();
}

void GrpcClient::handleFrame(std::uint8_t type, std::uint8_t flags, std::uint32_t streamId,
                             const char* payload, qsizetype payloadLen) {
    switch (type) {
    case 0x04:  // SETTINGS
        if ((flags & 0x01u) == 0) {
            sendFrame(0x04, 0x01, 0, {});  // SETTINGS ACK
        }
        break;

    case 0x06:  // PING
        if ((flags & 0x01u) == 0 && payloadLen == 8) {
            sendFrame(0x06, 0x01, 0, QByteArray(payload, 8));  // PING ACK
        }
        break;

    case 0x03:  // RST_STREAM
        if (streamId != 0) {
            std::uint32_t err = payloadLen >= 4 ? readU32BE(payload) : 0;
            finishStream(streamId, false, QStringLiteral("gRPC 流被重置 (%1)").arg(err));
        }
        break;

    case 0x07:  // GOAWAY
        disconnectFromEmulator();
        break;

    case 0x01:  // HEADERS
    case 0x09:  // CONTINUATION
        if (streamId != 0 && (flags & 0x01u) != 0) {
            // Check literal grpc-status header in HTTP/2 trailers so non-zero gRPC errors never report ok=true.
            const QByteArray raw(payload, payloadLen);
            int grpcStatus = 0;
            bool hasStatus = false;
            const QByteArray key("grpc-status");
            const qsizetype idx = raw.indexOf(key);
            if (idx >= 0 && idx + key.size() + 1 < raw.size()) {
                const unsigned char vLen = static_cast<unsigned char>(raw.at(idx + key.size()));
                if ((vLen & 0x80u) == 0 && vLen > 0 && idx + key.size() + 1 + vLen <= raw.size()) {
                    const QByteArray val = raw.mid(idx + key.size() + 1, vLen);
                    bool okNum = false;
                    int parsed = val.toInt(&okNum);
                    if (okNum) {
                        grpcStatus = parsed;
                        hasStatus = true;
                    }
                }
            }
            const bool ok = !hasStatus || grpcStatus == 0;
            finishStream(streamId, ok,
                         ok ? QString{} : QStringLiteral("gRPC status=%1").arg(grpcStatus));
        }
        break;

    case 0x00: {  // DATA
        const std::uint32_t rawLen = static_cast<std::uint32_t>(payloadLen);
        connUnackedBytes_ += rawLen;
        if (connUnackedBytes_ >= 262144u) {
            sendWindowUpdate(0, connUnackedBytes_);
            connUnackedBytes_ = 0;
        }

        if (streamId == 0) break;
        auto it = streams_.find(streamId);
        if (it == streams_.end()) break;

        it->unackedBytes += rawLen;
        if (it->unackedBytes >= 262144u && (flags & 0x01u) == 0) {
            sendWindowUpdate(streamId, it->unackedBytes);
            it->unackedBytes = 0;
        }

        qsizetype start = 0;
        qsizetype dataLen = payloadLen;
        if ((flags & 0x08u) != 0 && dataLen >= 1) {  // PADDED
            const qsizetype pad = static_cast<unsigned char>(payload[0]);
            start = 1;
            dataLen = std::max<qsizetype>(0, dataLen - 1 - pad);
        }
        if (dataLen > 0) {
            it->rxBuf.append(payload + start, dataLen);
        }

        // Extract all complete gRPC length-prefixed messages with O(1) cursor advance
        while (it != streams_.end() && (it->rxBuf.size() - it->rxPos) >= 5) {
            const char* base = it->rxBuf.constData() + it->rxPos;
            const std::uint32_t msgLen = readU32BE(base + 1);
            if ((it->rxBuf.size() - it->rxPos) < static_cast<qsizetype>(5 + msgLen)) break;
            QByteArray msg(base + 5, static_cast<qsizetype>(msgLen));
            it->rxPos += static_cast<qsizetype>(5 + msgLen);
            if (it->rxPos >= it->rxBuf.size()) {
                it->rxBuf.clear();
                it->rxPos = 0;
            } else if (it->rxPos >= 524288) {
                it->rxBuf.remove(0, it->rxPos);
                it->rxPos = 0;
            }
            it->receivedMessage = true;
            auto cb = it->onMessage;
            if (cb) cb(msg);
            it = streams_.find(streamId);
        }

        if ((flags & 0x01u) != 0) {
            finishStream(streamId, true, {});
        }
        break;
    }

    default:
        break;
    }
}

void GrpcClient::finishStream(std::uint32_t streamId, bool ok, const QString& detail) {
    auto it = streams_.find(streamId);
    if (it == streams_.end()) return;
    auto cb = std::move(it->onFinish);
    streams_.erase(it);
    if (cb) cb(ok, detail);
}

}  // namespace joe
