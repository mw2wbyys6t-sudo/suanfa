// NexusTransfer — TLS 监听服务：接受传入的 P2P 连接，为每个连接创建 PeerConnection
#pragma once

#include <QObject>
#include <QSslConfiguration>
#include <QTcpServer>

namespace nx::network {

class PeerConnection;

// 内部使用的 TLS TCP 服务器：重写 incomingConnection，把原始 socket 描述符交给 QSslSocket 进行服务端握手
class SslTcpServer : public QTcpServer {
    Q_OBJECT
public:
    explicit SslTcpServer(const QSslConfiguration& cfg, QObject* parent = nullptr)
        : QTcpServer(parent), cfg_(cfg) {}

signals:
    void sslSocketReady(QSslSocket* socket);

protected:
    void incomingConnection(qintptr handle) override;

private:
    QSslConfiguration cfg_;
};

class PeerServer : public QObject {
    Q_OBJECT
public:
    explicit PeerServer(QObject* parent = nullptr);
    ~PeerServer() override;

    bool start(quint16 port, const QSslConfiguration& cfg, QString* error = nullptr);
    void stop();
    bool isListening() const;
    quint16 port() const;

signals:
    // 连接对象所有权移交给接收者（TransferNode）
    void incomingConnection(nx::network::PeerConnection* conn);

private slots:
    void onSslSocketReady(QSslSocket* socket);

private:
    SslTcpServer* server_ = nullptr;
};

} // namespace nx::network
