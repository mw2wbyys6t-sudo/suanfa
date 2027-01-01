#include "network/peer_server.hpp"

#include <QSslSocket>

#include "network/peer_connection.hpp"

namespace nx::network {

void SslTcpServer::incomingConnection(qintptr handle) {
    auto* socket = new QSslSocket(this);
    if (!socket->setSocketDescriptor(handle)) {
        delete socket;
        return;
    }
    socket->setSslConfiguration(cfg_);
    socket->setPeerVerifyMode(QSslSocket::VerifyNone);
    socket->startServerEncryption();
    emit sslSocketReady(socket);
}

PeerServer::PeerServer(QObject* parent) : QObject(parent) {}

PeerServer::~PeerServer() {
    stop();
}

bool PeerServer::start(quint16 port, const QSslConfiguration& cfg, QString* error) {
    stop();
    server_ = new SslTcpServer(cfg, this);
    connect(server_, &SslTcpServer::sslSocketReady, this, &PeerServer::onSslSocketReady);
    if (!server_->listen(QHostAddress::Any, port)) {
        if (error) *error = QStringLiteral("监听端口失败: ") + server_->errorString();
        server_->deleteLater();
        server_ = nullptr;
        return false;
    }
    return true;
}

void PeerServer::stop() {
    if (server_) {
        server_->close();
        server_->deleteLater();
        server_ = nullptr;
    }
}

bool PeerServer::isListening() const {
    return server_ && server_->isListening();
}

quint16 PeerServer::port() const {
    return server_ ? server_->serverPort() : 0;
}

void PeerServer::onSslSocketReady(QSslSocket* socket) {
    auto* conn = new PeerConnection(this);
    conn->adoptSocket(socket);
    emit incomingConnection(conn);
}

} // namespace nx::network
