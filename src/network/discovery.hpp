// NexusTransfer — 局域网设备发现服务（UDP 广播）
// 每台设备周期性向广播地址与本机回环发送 announce 报文（设备身份、TCP 端口、指纹、已验证链路），
// 同时监听同一发现端口，收到报文后交给上层维护「已发现设备」列表。退出时发送 bye 报文。
#pragma once

#include <QHostAddress>
#include <QList>
#include <QObject>
#include <QString>

class QUdpSocket;
class QTimer;

namespace nx::network {

struct DeviceAnnouncement {
    QString deviceId;
    QString name;
    QString os;
    QString fingerprint;
    QString ip;
    quint16 port = 0;
    qint64 timestamp = 0;
    QList<QPair<QString, int>> links; // 对端宣告的已验证连接：{peerId, rttMs}
};

class DiscoveryService : public QObject {
    Q_OBJECT
public:
    explicit DiscoveryService(QObject* parent = nullptr);
    ~DiscoveryService() override;

    bool start(quint16 listenPort, QString* error = nullptr);
    void stop();
    bool isRunning() const { return running_; }
    quint16 port() const { return port_; }
    void setSelfInfo(const DeviceAnnouncement& self) { self_ = self; }
    const DeviceAnnouncement& selfInfo() const { return self_; }
    void setAnnounceIntervalMs(int ms);
    void announceNow();

    // 向指定地址发送一次 announce（用于测试与手动发现）
    void sendAnnouncementTo(const QHostAddress& addr, quint16 port);
    // 解析一条 announce/bye 报文（公开以便单元测试）
    static bool parsePacket(const QByteArray& data, DeviceAnnouncement& out, bool& isBye);

    // 统计（测试用）
    qint64 packetsReceived() const { return packetsReceived_; }
    qint64 malformedPackets() const { return malformedPackets_; }

signals:
    void deviceAnnounced(const nx::network::DeviceAnnouncement& info);
    void deviceBye(const QString& deviceId);

private slots:
    void onReadyRead();
    void onAnnounceTimer();

private:
    QUdpSocket* socket_ = nullptr;
    QTimer* timer_ = nullptr;
    DeviceAnnouncement self_;
    quint16 port_ = 0;
    bool running_ = false;
    int intervalMs_ = 2000;
    qint64 packetsReceived_ = 0;
    qint64 malformedPackets_ = 0;

    QByteArray buildPacket() const;
    QList<QHostAddress> broadcastTargets() const;
};

} // namespace nx::network
