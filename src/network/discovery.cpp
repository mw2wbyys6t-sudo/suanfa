#include "network/discovery.hpp"

#include <QDateTime>
#include <QNetworkInterface>
#include <QTimer>
#include <QUdpSocket>

#include "core/json.hpp"

namespace nx::network {

namespace {
constexpr int kMaxDatagramSize = 2048; // 超过则视为异常报文丢弃
constexpr int kMaxFieldLen = 256;

QString clip(const std::string& s) {
    return QString::fromUtf8(s.c_str(), static_cast<int>(s.size())).left(kMaxFieldLen);
}
} // namespace

DiscoveryService::DiscoveryService(QObject* parent) : QObject(parent) {
    self_.name = QStringLiteral("NexusDevice");
    self_.os = QStringLiteral("Unknown");
}

DiscoveryService::~DiscoveryService() {
    stop();
}

bool DiscoveryService::start(quint16 listenPort, QString* error) {
    stop();
    socket_ = new QUdpSocket(this);
    // ShareAddress + ReuseAddressHint：同一台机器上运行多个实例（不同 receiving 目录）也能共同监听发现端口
    const bool bound = socket_->bind(QHostAddress::AnyIPv4, listenPort,
                                     QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint);
    if (!bound) {
        if (error) *error = QStringLiteral("UDP 端口绑定失败: ") + socket_->errorString();
        delete socket_;
        socket_ = nullptr;
        return false;
    }
    port_ = socket_->localPort();
    connect(socket_, &QUdpSocket::readyRead, this, &DiscoveryService::onReadyRead);
    timer_ = new QTimer(this);
    connect(timer_, &QTimer::timeout, this, &DiscoveryService::onAnnounceTimer);
    timer_->start(intervalMs_);
    running_ = true;
    return true;
}

void DiscoveryService::stop() {
    if (timer_) {
        timer_->stop();
        timer_->deleteLater();
        timer_ = nullptr;
    }
    if (socket_) {
        socket_->close();
        socket_->deleteLater();
        socket_ = nullptr;
    }
    running_ = false;
}

void DiscoveryService::setAnnounceIntervalMs(int ms) {
    intervalMs_ = ms < 200 ? 200 : ms;
    if (timer_) timer_->start(intervalMs_);
}

QByteArray DiscoveryService::buildPacket() const {
    nx::json::Value obj = nx::json::Value::object();
    obj.set("nx", 1);
    obj.set("t", "announce");
    obj.set("id", self_.deviceId.toUtf8().toStdString());
    obj.set("name", self_.name.toUtf8().toStdString());
    obj.set("os", self_.os.toUtf8().toStdString());
    obj.set("fp", self_.fingerprint.toUtf8().toStdString());
    obj.set("port", static_cast<int64_t>(self_.port));
    obj.set("ts", static_cast<int64_t>(QDateTime::currentMSecsSinceEpoch()));
    nx::json::Value links = nx::json::Value::array();
    for (const auto& l : self_.links) {
        nx::json::Value lo = nx::json::Value::object();
        lo.set("id", l.first.toUtf8().toStdString());
        lo.set("rtt", static_cast<int64_t>(l.second));
        links.push(std::move(lo));
    }
    obj.set("links", std::move(links));
    const std::string dumped = obj.dump();
    return QByteArray(dumped.c_str(), static_cast<int>(dumped.size()));
}

QList<QHostAddress> DiscoveryService::broadcastTargets() const {
    QList<QHostAddress> targets;
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& iface : interfaces) {
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning)) continue;
        if (flags & QNetworkInterface::IsLoopBack) continue;
        for (const QNetworkAddressEntry& e : iface.addressEntries()) {
            if (e.ip().protocol() != QAbstractSocket::IPv4Protocol) continue;
            if (!e.broadcast().isNull() && !targets.contains(e.broadcast())) targets.append(e.broadcast());
        }
    }
    // 本机回环：便于同机多实例演示与自动化测试
    if (!targets.contains(QHostAddress::LocalHost)) targets.append(QHostAddress::LocalHost);
    if (!targets.contains(QHostAddress::Broadcast)) targets.append(QHostAddress::Broadcast);
    return targets;
}

void DiscoveryService::sendAnnouncementTo(const QHostAddress& addr, quint16 port) {
    if (!socket_ || !running_) return; // socket 由 start() 创建
    const QByteArray pkt = buildPacket();
    socket_->writeDatagram(pkt, addr, port);
}

void DiscoveryService::announceNow() {
    if (!socket_ || !running_) return;
    const QByteArray pkt = buildPacket();
    for (const QHostAddress& addr : broadcastTargets()) {
        socket_->writeDatagram(pkt, addr, port_);
    }
}

void DiscoveryService::onAnnounceTimer() {
    announceNow();
}

void DiscoveryService::onReadyRead() {
    if (!socket_) return;
    while (socket_->hasPendingDatagrams()) {
        const qint64 pending = socket_->pendingDatagramSize();
        if (pending <= 0 || pending > kMaxDatagramSize) {
            QByteArray dump;
            dump.resize(static_cast<int>(pending > 0 ? pending : 1));
            socket_->readDatagram(dump.data(), dump.size());
            ++malformedPackets_;
            continue;
        }
        QByteArray data;
        data.resize(static_cast<int>(pending));
        QHostAddress sender;
        quint16 senderPort = 0;
        const qint64 n = socket_->readDatagram(data.data(), data.size(), &sender, &senderPort);
        if (n <= 0) continue;
        data.truncate(static_cast<int>(n));
        Q_UNUSED(senderPort);

        DeviceAnnouncement info;
        bool isBye = false;
        if (!parsePacket(data, info, isBye)) {
            ++malformedPackets_;
            continue;
        }
        if (info.deviceId.isEmpty() || info.deviceId == self_.deviceId) continue;
        ++packetsReceived_;
        if (info.ip.isEmpty()) {
            // 发送方地址由数据报来源决定，避免伪造报文中的 ip 字段
            if (sender.protocol() == QAbstractSocket::IPv4Protocol) info.ip = sender.toString();
            else info.ip = QStringLiteral("127.0.0.1");
        }
        if (isBye) emit deviceBye(info.deviceId);
        else emit deviceAnnounced(info);
    }
}

bool DiscoveryService::parsePacket(const QByteArray& data, DeviceAnnouncement& out, bool& isBye) {
    isBye = false;
    nx::json::Value v;
    if (!nx::json::Value::parse(std::string(data.constData(), static_cast<std::size_t>(data.size())), v)) {
        return false;
    }
    if (!v.isObject() || v["nx"].asInt(0) != 1) return false;
    const std::string t = v["t"].str();
    if (t != "announce" && t != "bye") return false;
    out.deviceId = clip(v["id"].str());
    if (out.deviceId.isEmpty()) return false;
    isBye = (t == "bye");
    out.name = clip(v["name"].str());
    out.os = clip(v["os"].str());
    out.fingerprint = clip(v["fp"].str());
    const int64_t port = v["port"].asInt(0);
    if (port <= 0 || port > 65535) return false;
    out.port = static_cast<quint16>(port);
    out.timestamp = v["ts"].asInt(0);
    out.links.clear();
    const nx::json::Value& links = v["links"];
    if (links.isArray()) {
        const std::size_t maxLinks = 64; // 防止异常报文造成资源耗尽
        for (std::size_t i = 0; i < links.size() && i < maxLinks; ++i) {
            const QString id = clip(links[i]["id"].str());
            const int rtt = static_cast<int>(links[i]["rtt"].asInt(0));
            if (!id.isEmpty()) out.links.append(qMakePair(id, rtt < 0 ? 0 : rtt));
        }
    }
    return true;
}

} // namespace nx::network
