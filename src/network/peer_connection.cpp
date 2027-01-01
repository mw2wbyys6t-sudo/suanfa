#include "network/peer_connection.hpp"

#include <QDateTime>
#include <QHostAddress>
#include <QTimer>

#include "security/identity.hpp"

namespace nx::network {

PeerConnection::PeerConnection(QObject* parent) : QObject(parent) {
    sinceRx_.start();
    pingTimer_.start();
    heartbeatTimer_ = new QTimer(this);
    heartbeatTimer_->setInterval(250);
    connect(heartbeatTimer_, &QTimer::timeout, this, &PeerConnection::onHeartbeatTick);
    heartbeatTimer_->start();
}

PeerConnection::~PeerConnection() {
    if (socket_) {
        // 断开全部信号并立即销毁底层 socket，避免父子对象析构顺序导致的悬空访问
        socket_->disconnect();
        socket_->abort();
        delete socket_;
        socket_ = nullptr;
    }
}

void PeerConnection::attachSocketSignals() {
    connect(socket_, &QSslSocket::encrypted, this, &PeerConnection::onEncrypted);
    connect(socket_, &QSslSocket::readyRead, this, &PeerConnection::onReadyRead);
    connect(socket_, &QSslSocket::disconnected, this, &PeerConnection::onDisconnected);
    connect(socket_, &QSslSocket::errorOccurred, this, &PeerConnection::onSocketError);
    connect(socket_, &QSslSocket::sslErrors, this, &PeerConnection::onSslErrors);
}

void PeerConnection::connectToHost(const QString& host, quint16 port, const QSslConfiguration& cfg) {
    if (socket_) {
        socket_->deleteLater();
        socket_ = nullptr;
    }
    buffer_.clear();
    bytesSent_ = bytesReceived_ = 0;
    state_ = State::Handshaking;
    socket_ = new QSslSocket(this);
    socket_->setSslConfiguration(cfg);
    socket_->setPeerVerifyMode(QSslSocket::QueryPeer);
    attachSocketSignals();
    // 连接超时保护
    QTimer::singleShot(10000, this, [this]() {
        if (state_ == State::Handshaking) {
            emit protocolError(QStringLiteral("连接超时"));
            handleDisconnect();
        }
    });
    socket_->connectToHostEncrypted(host, port);
}

void PeerConnection::adoptSocket(QSslSocket* socket) {
    socket_ = socket;
    // 无条件接管 socket 所有权，避免与 SslTcpServer 的父子析构顺序冲突
    socket_->setParent(this);
    buffer_.clear();
    bytesSent_ = bytesReceived_ = 0;
    state_ = State::Handshaking;
    attachSocketSignals();
    // 若握手已在 adopt 之前完成（极端情况），直接触发
    if (socket_->isEncrypted()) onEncrypted();
}

void PeerConnection::setHeartbeat(int intervalMs, int timeoutMs) {
    heartbeatIntervalMs_ = intervalMs;
    heartbeatTimeoutMs_ = timeoutMs;
}

void PeerConnection::touch() {
    sinceRx_.restart();
}

void PeerConnection::sendMessage(proto::MsgType type, const nx::json::Value& body) {
    if (!socket_ || state_ != State::Handshaked) return;
    const std::string payload = body.isObject() || body.isArray() || !body.isNull() ? body.dump() : "{}";
    sendRaw(proto::encodeFrame(type, payload));
}

void PeerConnection::sendChunk(const proto::ChunkHeader& header, const QByteArray& data) {
    if (!socket_ || state_ != State::Handshaked) return;
    const std::vector<uint8_t> payload = proto::encodeChunkPayload(
        header, reinterpret_cast<const uint8_t*>(data.constData()),
        static_cast<std::size_t>(data.size()));
    sendRaw(proto::encodeFrame(proto::MsgType::Chunk,
                               std::string(reinterpret_cast<const char*>(payload.data()), payload.size())));
}

void PeerConnection::sendRaw(const std::vector<uint8_t>& bytes) {
    if (!socket_ || state_ != State::Handshaked) return;
    const qint64 n = socket_->write(reinterpret_cast<const char*>(bytes.data()),
                                    static_cast<qint64>(bytes.size()));
    if (n > 0) bytesSent_ += n;
}

void PeerConnection::sendByeAndClose() {
    if (socket_ && state_ == State::Handshaked) {
        sendMessage(proto::MsgType::Bye);
        flushAndClose();
    } else {
        handleDisconnect();
    }
}

void PeerConnection::flushAndClose() {
    if (socket_ && state_ == State::Handshaked) {
        closingGracefully_ = true;
        socket_->flush();
        socket_->disconnectFromHost();
    } else {
        handleDisconnect();
    }
}

void PeerConnection::abort() {
    closingGracefully_ = true;
    if (socket_) socket_->abort();
    handleDisconnect();
}

void PeerConnection::onSslErrors(const QList<QSslError>& errors) {
    // 自签名证书产生的校验错误在此忽略；身份认证由应用层的证书指纹校验完成
    Q_UNUSED(errors);
    if (socket_) socket_->ignoreSslErrors();
}

void PeerConnection::onEncrypted() {
    if (!socket_) return;
    const QSslCertificate cert = socket_->peerCertificate();
    if (!cert.isNull()) peerFingerprint_ = security::Identity::fingerprintOf(cert);
    state_ = State::Handshaked;
    sinceRx_.restart();
    pingTimer_.restart();
    emit handshaked();
}

void PeerConnection::onReadyRead() {
    if (!socket_) return;
    buffer_.append(socket_->readAll());
    bytesReceived_ += 0; // 统计在 processBuffer 中按帧累加
    sinceRx_.restart();
    processBuffer();
}

void PeerConnection::processBuffer() {
    while (true) {
        proto::MsgType type{};
        std::string payload;
        std::string err;
        const long long consumed = proto::decodeFrame(
            reinterpret_cast<const uint8_t*>(buffer_.constData()),
            static_cast<std::size_t>(buffer_.size()), type, payload, &err);
        if (consumed == 0) break;
        if (consumed < 0) {
            emit protocolError(QStringLiteral("协议错误: ") + QString::fromStdString(err));
            abort();
            return;
        }
        bytesReceived_ += consumed;
        buffer_.remove(0, static_cast<int>(consumed));

        if (type == proto::MsgType::Chunk) {
            proto::ChunkHeader header;
            if (!proto::decodeChunkHeader(reinterpret_cast<const uint8_t*>(payload.data()),
                                          payload.size(), header)) {
                emit protocolError(QStringLiteral("分块报文格式错误"));
                abort();
                return;
            }
            const QByteArray data(payload.data() + proto::kChunkHeaderSize,
                                  static_cast<int>(payload.size() - proto::kChunkHeaderSize));
            emit chunkReceived(header, data);
            continue;
        }
        nx::json::Value body;
        std::string jerr;
        if (!payload.empty() && !nx::json::Value::parse(payload, body, &jerr)) {
            emit protocolError(QStringLiteral("控制报文 JSON 解析失败: ") + QString::fromStdString(jerr));
            abort();
            return;
        }
        if (type == proto::MsgType::Heartbeat) {
            const qint64 ts = body["ts"].asInt(0);
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            if (body["ack"].asBool(false) && ts > 0) {
                // 对端回显的时间戳用于 RTT 估算
                lastRttMs_ = now - ts;
            }
            // 回复 ack 便于对端估算 RTT
            if (!body["ack"].asBool(false)) {
                nx::json::Value ack = nx::json::Value::object();
                ack.set("ts", ts);
                ack.set("ack", true);
                sendMessage(proto::MsgType::Heartbeat, ack);
            }
            continue;
        }
        emit messageReceived(type, body);
    }
    // 防御：单帧长度已限制为 64MiB，此处再加一层缓冲上限保护
    if (buffer_.size() > static_cast<int>(proto::kMaxPayloadSize) + 64) {
        emit protocolError(QStringLiteral("接收缓冲区超限"));
        abort();
    }
}

void PeerConnection::onDisconnected() {
    handleDisconnect();
}

void PeerConnection::onSocketError(QAbstractSocket::SocketError error) {
    Q_UNUSED(error);
    if (state_ == State::Handshaking) {
        emit protocolError(QStringLiteral("TLS 连接失败: ") + (socket_ ? socket_->errorString() : QString()));
        handleDisconnect();
    } else if (state_ == State::Handshaked && socket_ &&
               socket_->state() == QAbstractSocket::UnconnectedState) {
        handleDisconnect();
    }
}

void PeerConnection::onHeartbeatTick() {
    if (!socket_) return;
    if (state_ == State::Handshaked) {
        if (sinceRx_.elapsed() > heartbeatTimeoutMs_) {
            emit protocolError(QStringLiteral("心跳超时，连接已断开"));
            abort();
            return;
        }
        if (pingTimer_.elapsed() >= heartbeatIntervalMs_) {
            pingTimer_.restart();
            nx::json::Value hb = nx::json::Value::object();
            hb.set("ts", static_cast<int64_t>(QDateTime::currentMSecsSinceEpoch()));
            hb.set("ack", false);
            sendMessage(proto::MsgType::Heartbeat, hb);
        }
    }
}

void PeerConnection::handleDisconnect() {
    if (state_ == State::Closed) return;
    const bool wasHandshaked = (state_ == State::Handshaked);
    state_ = State::Closed;
    if (socket_) {
        socket_->disconnect(this);
    }
    if (wasHandshaked) emit disconnected();
}

QString PeerConnection::peerAddress() const {
    if (!socket_) return {};
    return socket_->peerAddress().toString();
}

quint16 PeerConnection::peerPort() const {
    if (!socket_) return 0;
    return socket_->peerPort();
}

} // namespace nx::network
