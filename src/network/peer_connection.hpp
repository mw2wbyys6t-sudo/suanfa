// NexusTransfer — P2P 连接（TLS over TCP），负责帧编解码、消息收发与心跳超时
#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>
#include <QString>

#include <QSslConfiguration>
#include <QSslSocket>

#include "core/json.hpp"
#include "protocol/message.hpp"

class QTimer;

namespace nx::network {

class PeerConnection : public QObject {
    Q_OBJECT
public:
    enum class State { Idle, Handshaking, Handshaked, Closed };

    explicit PeerConnection(QObject* parent = nullptr);
    ~PeerConnection() override;

    // 作为发起方连接对端（TLS 客户端模式）
    void connectToHost(const QString& host, quint16 port, const QSslConfiguration& cfg);
    // 接管一个已完成 startServerEncryption 的服务端 socket（TLS 服务端模式）
    void adoptSocket(QSslSocket* socket);

    void sendMessage(proto::MsgType type, const nx::json::Value& body = nx::json::Value::object());
    void sendChunk(const proto::ChunkHeader& header, const QByteArray& data);
    void sendRaw(const std::vector<uint8_t>& bytes);
    void sendByeAndClose();
    void flushAndClose(); // 冲刷发送缓冲后正常关闭（保证已写入的错误/拒绝报文能送达对端）
    void abort();

    State state() const { return state_; }
    bool isConnected() const { return state_ == State::Handshaked && socket_ &&
                                     socket_->state() == QAbstractSocket::ConnectedState; }
    QString peerFingerprint() const { return peerFingerprint_; }
    QString peerAddress() const;
    quint16 peerPort() const;
    qint64 bytesSent() const { return bytesSent_; }
    qint64 bytesReceived() const { return bytesReceived_; }
    qint64 lastRxElapsedMs() const { return sinceRx_.elapsed(); }
    qint64 lastRttMs() const { return lastRttMs_; }
    void setHeartbeat(int intervalMs, int timeoutMs);
    // 记录一次对端主动心跳/任意消息的到达时间（外部收到消息时也刷新）
    void touch();
    void setApplicationReady() { ready_ = true; }
    bool applicationReady() const { return ready_; }

signals:
    void handshaked();
    void messageReceived(nx::proto::MsgType type, const nx::json::Value& body);
    void chunkReceived(const nx::proto::ChunkHeader& header, const QByteArray& data);
    void disconnected();
    void protocolError(const QString& message);

private slots:
    void onEncrypted();
    void onReadyRead();
    void onDisconnected();
    void onSocketError(QAbstractSocket::SocketError error);
    void onSslErrors(const QList<QSslError>& errors);
    void onHeartbeatTick();

private:
    QSslSocket* socket_ = nullptr;
    State state_ = State::Idle;
    QByteArray buffer_;
    QString peerFingerprint_;
    qint64 bytesSent_ = 0;
    qint64 bytesReceived_ = 0;
    qint64 lastRttMs_ = -1;
    bool ready_ = false;
    bool closingGracefully_ = false;
    QElapsedTimer sinceRx_;
    QElapsedTimer pingTimer_;
    QTimer* heartbeatTimer_ = nullptr;
    int heartbeatIntervalMs_ = 5000;
    int heartbeatTimeoutMs_ = 20000;

    void attachSocketSignals();
    void processBuffer();
    void handleDisconnect();
};

} // namespace nx::network
