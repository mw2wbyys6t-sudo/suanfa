#include "engine/transfer_node.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostInfo>
#include <QJsonDocument>
#include <QSysInfo>
#include <QThreadPool>
#include <QtConcurrent>

#include "algorithms/search.hpp"
#include "core/crypto.hpp"
#include "data_structures/bitmap.hpp"
#include "data_structures/file_tree.hpp"
#include "data_structures/merkle_tree.hpp"
#include "data_structures/stack.hpp"

namespace nx::engine {

namespace {

constexpr int kChunkSizeMin = 64 * 1024;
constexpr int kChunkSizeMax = 16 * 1024 * 1024;
constexpr int kMaxFilesPerOffer = 10000;
constexpr int kMaxChunksPerFile = 2000000;
constexpr int kMaxManifestNodes = 100000;
constexpr qint64 kMaxOfferTotalSize = 4LL * 1024 * 1024 * 1024 * 1024; // 4 TB
constexpr int kMaxTextLength = 64 * 1024;
constexpr const char* kAppVersion = "1.0.0";

QString hexOf(const crypto::Sha256& h) {
    return QString::fromStdString(crypto::toHex(h));
}

bool parseSha(const QString& s, crypto::Sha256& out) {
    return crypto::fromHex(toStd(s), out);
}

nx::json::Value makeShas(const QString& sha256, const QString& merkleRoot, const std::string& leavesB64) {
    nx::json::Value v = nx::json::Value::object();
    v.set("sha256", toStd(sha256));
    v.set("merkleRoot", toStd(merkleRoot));
    v.set("leaves", leavesB64);
    return v;
}

} // namespace

// ============================================================================
// 构造 / 启动 / 停止
// ============================================================================

TransferNode::TransferNode(QObject* parent) : QObject(parent) {
    lastSchedTickMs_ = 0;
}

TransferNode::~TransferNode() {
    shutdown();
}

qint64 TransferNode::wallMs() {
    return QDateTime::currentMSecsSinceEpoch();
}

QString TransferNode::fingerprint() const {
    return identity_.fingerprint();
}

quint16 TransferNode::transferPort() const {
    return server_.port();
}

quint16 TransferNode::discoveryPort() const {
    return discovery_.port();
}

QString TransferNode::osName() const {
    if (!cfg_.announceOs.isEmpty()) return cfg_.announceOs;
#if defined(Q_OS_WIN)
    return QStringLiteral("Windows");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macOS");
#elif defined(Q_OS_LINUX)
    return QStringLiteral("Linux");
#elif defined(Q_OS_ANDROID)
    return QStringLiteral("Android");
#elif defined(Q_OS_IOS)
    return QStringLiteral("iOS");
#else
    return QSysInfo::prettyProductName();
#endif
}

bool TransferNode::start(const NodeConfig& config, QString* error) {
    if (running_) shutdown();
    // 重置运行期状态（支持在同一对象上停止后重新启动）
    for (QFile* f : openTempFiles_) {
        if (f) { f->flush(); f->close(); delete f; }
    }
    openTempFiles_.clear();
    tasks_.clear();
    fileToTask_.clear();
    transferTasks_.clear();
    pendingOffers_.clear();
    pendingTexts_.clear();
    offersOut_.clear();
    pendingManifests_.clear();
    offerRootName_.clear();
    dirTransfers_.clear();
    activeSendTasks_.clear();
    inPendingHeap_.clear();
    inReadyQueue_.clear();
    readyQueue_.clear();
    peerSessions_.clear();
    readyPeers_.clear();
    deviceMap_.clear();
    recentOrder_.clear();
    byeTimestamps_.clear();
    historyList_.clear();
    graph_.clear();
    stats_ = Stats{};
    lastReceiveDir_.clear();
    cfg_ = config;
    clock_.start();
    if (cfg_.dataDir.isEmpty()) {
        if (error) *error = QStringLiteral("dataDir 不能为空");
        return false;
    }
    QDir().mkpath(cfg_.dataDir);
    if (cfg_.acceptDir.isEmpty()) cfg_.acceptDir = QDir(cfg_.dataDir).filePath(QStringLiteral("received"));
    QDir().mkpath(cfg_.acceptDir);
    QDir().mkpath(QDir(cfg_.acceptDir).filePath(QStringLiteral(".nxincoming")));
    cfg_.chunkSize = qBound(kChunkSizeMin, cfg_.chunkSize, kChunkSizeMax);
    cfg_.maxConcurrentTasks = qBound(1, cfg_.maxConcurrentTasks, 16);
    cfg_.windowChunks = qBound(1, cfg_.windowChunks, 256);

    QString dberr;
    if (!db_.open(QDir(cfg_.dataDir).filePath(QStringLiteral("nexus.db")), &dberr)) {
        if (error) *error = QStringLiteral("数据库打开失败: ") + dberr;
        return false;
    }

    // 设备身份：持久化 deviceId / deviceName
    if (cfg_.deviceId.isEmpty()) cfg_.deviceId = db_.setting(QStringLiteral("device.id"));
    if (cfg_.deviceId.isEmpty()) {
        cfg_.deviceId = makeTransferId();
        db_.setSetting(QStringLiteral("device.id"), cfg_.deviceId);
    }
    if (cfg_.deviceName.trimmed().isEmpty()) {
        cfg_.deviceName = db_.setting(QStringLiteral("device.name"));
    }
    if (cfg_.deviceName.trimmed().isEmpty()) {
        cfg_.deviceName = QHostInfo::localHostName();
        if (cfg_.deviceName.trimmed().isEmpty()) cfg_.deviceName = QStringLiteral("NexusDevice");
    }
    cfg_.deviceName = cfg_.deviceName.left(64);
    db_.setSetting(QStringLiteral("device.name"), cfg_.deviceName);

    QString ierr;
    if (!identity_.loadOrCreate(QDir(cfg_.dataDir).filePath(QStringLiteral("identity")), cfg_.deviceId,
                                cfg_.deviceName, &ierr)) {
        if (error) *error = QStringLiteral("设备身份初始化失败: ") + ierr;
        return false;
    }

    // 恢复拓扑图（仅保留已信任设备的顶点）
    const QString graphJson = db_.setting(QStringLiteral("graph.json"));
    if (!graphJson.isEmpty()) graph_.fromJson(toStd(graphJson));
    graph_.addVertex(toStd(cfg_.deviceId), toStd(cfg_.deviceName));
    graph_.setLabel(graph_.indexOf(toStd(cfg_.deviceId)), toStd(cfg_.deviceName));

    QString serr;
    if (!server_.start(cfg_.transferPort, identity_.serverConfiguration(), &serr)) {
        if (error) *error = serr;
        return false;
    }
    connect(&server_, &network::PeerServer::incomingConnection, this,
            &TransferNode::onIncomingConnection, Qt::UniqueConnection);

    if (cfg_.enableDiscovery) {
        network::DeviceAnnouncement self;
        self.deviceId = cfg_.deviceId;
        self.name = cfg_.deviceName;
        self.os = osName();
        self.fingerprint = identity_.fingerprint();
        self.port = server_.port();
        discovery_.setSelfInfo(self);
        QString derr;
        connect(&discovery_, &network::DiscoveryService::deviceAnnounced, this,
                &TransferNode::onAnnounce, Qt::UniqueConnection);
        connect(&discovery_, &network::DiscoveryService::deviceBye, this, &TransferNode::onBye,
                Qt::UniqueConnection);
        if (!discovery_.start(cfg_.discoveryPort, &derr)) {
            log(QStringLiteral("warn"), QStringLiteral("设备发现不可用: ") + derr);
        } else {
            discovery_.setAnnounceIntervalMs(cfg_.discoveryIntervalMs);
            discovery_.announceNow();
        }
    }

    // 载入历史设备
    for (const storage::DeviceRecord& r : db_.devices()) {
        DeviceEntry e;
        e.record = r;
        e.online = false;
        deviceMap_.insertOrAssign(toStd(r.deviceId), e);
        recentOrder_.pushBack(r.deviceId);
    }
    // 载入历史记录（链表头为最新）
    const QList<storage::HistoryRecord> hist = db_.history(1000);
    for (auto it = hist.rbegin(); it != hist.rend(); ++it) historyList_.pushFront(*it);

    // 调度器：优先队列（基础优先级 + 等待老化），比较器使用当前时间计算有效键
    auto keyFn = [this](const PendingRef& r) -> long long {
        return effectivePriority(r.basePriority, nowMs() - r.enqueuedAtMs);
    };
    auto cmpFn = [keyFn](const PendingRef& a, const PendingRef& b) { return keyFn(a) > keyFn(b); };
    pendingHeap_ = std::make_unique<nx::ds::PriorityQueue<PendingRef, SchedComparator, SchedKey>>(cmpFn, keyFn);

    restoreIncompleteTasks();

    running_ = true;
    lastSchedTickMs_ = nowMs();
    lastTokenMs_ = 0;
    tokenBucket_ = 0.0;
    schedTimer_ = new QTimer(this);
    schedTimer_->setInterval(80);
    connect(schedTimer_, &QTimer::timeout, this, &TransferNode::onSchedulerTick);
    schedTimer_->start();
    houseTimer_ = new QTimer(this);
    houseTimer_->setInterval(1000);
    connect(houseTimer_, &QTimer::timeout, this, &TransferNode::onHousekeepingTick);
    houseTimer_->start();

    log(QStringLiteral("info"), QStringLiteral("节点已启动：%1（ID %2，传输端口 %3）")
                                    .arg(cfg_.deviceName, cfg_.deviceId)
                                    .arg(server_.port()));
    return true;
}

void TransferNode::shutdown() {
    if (!running_) {
        if (schedTimer_) { schedTimer_->stop(); schedTimer_->deleteLater(); schedTimer_ = nullptr; }
        if (houseTimer_) { houseTimer_->stop(); houseTimer_->deleteLater(); houseTimer_ = nullptr; }
        return;
    }
    running_ = false;
    if (schedTimer_) { schedTimer_->stop(); schedTimer_->deleteLater(); schedTimer_ = nullptr; }
    if (houseTimer_) { houseTimer_->stop(); houseTimer_->deleteLater(); houseTimer_ = nullptr; }

    // 持久化所有未完成任务
    for (auto it = tasks_.constBegin(); it != tasks_.constEnd(); ++it) {
        if (!isTerminal(it->state)) persistTask(it.value());
    }
    if (graph_.vertexCount() > 0) db_.setSetting(QStringLiteral("graph.json"), fromStd(graph_.toJson()));

    // 通知对端并关闭连接
    const QList<network::PeerConnection*> conns = peerSessions_.keys();
    for (network::PeerConnection* conn : conns) {
        conn->disconnect(this);
        conn->sendByeAndClose();
        conn->deleteLater();
    }
    peerSessions_.clear();
    readyPeers_.clear();
    if (cfg_.enableDiscovery) {
        // 发送 bye 报文
        const QByteArray pkt = QByteArray("{\"nx\":1,\"t\":\"bye\",\"id\":\"") + cfg_.deviceId.toUtf8() +
                               QByteArray("\",\"name\":\"\",\"os\":\"\",\"fp\":\"\",\"port\":1}");
        discovery_.sendAnnouncementTo(QHostAddress::Broadcast, cfg_.discoveryPort);
        discovery_.sendAnnouncementTo(QHostAddress::LocalHost, cfg_.discoveryPort);
        Q_UNUSED(pkt);
        discovery_.stop();
    }
    server_.stop();
    for (QFile* f : openTempFiles_) {
        if (f) { f->flush(); f->close(); delete f; }
    }
    openTempFiles_.clear();
    db_.close();
}

// ============================================================================
// 运行期设置与消息发送辅助
// ============================================================================

void TransferNode::setDeviceName(const QString& name) {
    const QString n = name.trimmed().left(64);
    if (n.isEmpty()) return;
    cfg_.deviceName = n;
    if (db_.isOpen()) db_.setSetting(QStringLiteral("device.name"), n);
    const int myIdx = graph_.indexOf(toStd(cfg_.deviceId));
    if (myIdx >= 0) graph_.setLabel(myIdx, toStd(n));
    refreshAnnounceLinks();
    emit devicesChanged();
}

void TransferNode::setMaxConcurrent(int n) {
    cfg_.maxConcurrentTasks = qBound(1, n, 16);
    if (db_.isOpen()) db_.setSetting(QStringLiteral("settings.maxConcurrent"), cfg_.maxConcurrentTasks);
}

void TransferNode::setRateLimit(qint64 bytesPerSec) {
    cfg_.rateLimitBytesPerSec = qMax<qint64>(0, bytesPerSec);
    tokenBucket_ = 0.0;
    lastTokenMs_ = 0;
}

void TransferNode::setWindowChunks(int n) {
    cfg_.windowChunks = qBound(1, n, 256);
}

void TransferNode::sendToPeer(const QString& peerId, proto::MsgType type, const nx::json::Value& body) {
    if (network::PeerConnection* conn = connForPeer(peerId)) conn->sendMessage(type, body);
}

void TransferNode::sendToConn(network::PeerConnection* conn, proto::MsgType type, const nx::json::Value& body) {
    if (conn) conn->sendMessage(type, body);
}

// ============================================================================
// 设备注册与拓扑
// ============================================================================

void TransferNode::log(const QString& level, const QString& msg) {
    emit logMessage(level, msg);
}

void TransferNode::emitTasksChanged() {
    lastTasksEmitMs_ = nowMs();
    emit tasksChanged();
}

void TransferNode::upsertDeviceEntry(const QString& deviceId, const QString& name, const QString& os,
                                     const QString& fingerprint, const QString& ip, quint16 port,
                                     bool online, bool trusted, int latencyMs, double bandwidthMbps) {
    if (deviceId.isEmpty() || deviceId == cfg_.deviceId) return;
    DeviceEntry* e = deviceMap_.find(toStd(deviceId));
    if (!e) {
        DeviceEntry fresh;
        fresh.record.deviceId = deviceId;
        deviceMap_.insert(toStd(deviceId), fresh);
        e = deviceMap_.find(toStd(deviceId));
        if (!e) return;
    }
    storage::DeviceRecord& r = e->record;
    if (!name.isEmpty()) r.name = name;
    if (!os.isEmpty()) r.os = os;
    if (!fingerprint.isEmpty()) r.fingerprint = fingerprint;
    if (!ip.isEmpty()) r.lastIp = ip;
    if (port > 0) r.lastPort = port;
    r.lastSeen = wallMs();
    if (trusted) r.trusted = true;
    if (latencyMs >= 0) r.latencyMs = latencyMs;
    if (bandwidthMbps > 0) r.bandwidthMbps = bandwidthMbps;
    e->online = online;
    e->lastAnnounceMs = nowMs();
    db_.upsertDevice(r);
    touchRecentPeer(deviceId);
}

void TransferNode::touchRecentPeer(const QString& peerId) {
    // 双向链表维护最近活跃设备顺序：已存在则移动到链表头
    const int idx = recentOrder_.indexOf(peerId);
    if (idx == 0) return;
    if (idx > 0) {
        recentOrder_.move(static_cast<std::size_t>(idx), 0);
    } else {
        recentOrder_.pushFront(peerId);
        if (recentOrder_.size() > 64) {
            // 裁剪尾部最旧记录
            while (recentOrder_.size() > 64) {
                const std::size_t n = recentOrder_.size();
                recentOrder_.removeAt(n - 1);
            }
        }
    }
}

QList<storage::DeviceRecord> TransferNode::collectDevices() const {
    QList<storage::DeviceRecord> onlineList, offlineList;
    deviceMap_.forEach([&](const std::string&, const DeviceEntry& e) {
        if (e.record.deviceId.isEmpty()) return;
        if (e.online) onlineList.append(e.record);
        else offlineList.append(e.record);
    });
    // 在线设备按最近活跃链表顺序排列（最近活跃在前）
    QList<storage::DeviceRecord> sorted;
    QSet<QString> added;
    recentOrder_.forEach([&](const QString& id, std::size_t) {
        for (const storage::DeviceRecord& r : onlineList) {
            if (r.deviceId == id && !added.contains(id)) {
                sorted.append(r);
                added.insert(id);
            }
        }
    });
    for (const storage::DeviceRecord& r : onlineList) {
        if (!added.contains(r.deviceId)) sorted.append(r);
    }
    std::sort(offlineList.begin(), offlineList.end(),
              [](const storage::DeviceRecord& a, const storage::DeviceRecord& b) {
                  return a.lastSeen > b.lastSeen;
              });
    sorted.append(offlineList);
    return sorted;
}

QList<storage::DeviceRecord> TransferNode::devices() const {
    return collectDevices();
}

QList<network::DeviceAnnouncement> TransferNode::discoveredDevices() const {
    QList<network::DeviceAnnouncement> out;
    for (const storage::DeviceRecord& r : collectDevices()) {
        if (!isOnline(r.deviceId)) continue;
        network::DeviceAnnouncement a;
        a.deviceId = r.deviceId;
        a.name = r.name;
        a.os = r.os;
        a.fingerprint = r.fingerprint;
        a.ip = r.lastIp;
        a.port = static_cast<quint16>(r.lastPort);
        out.append(a);
    }
    return out;
}

bool TransferNode::isOnline(const QString& peerId) const {
    return readyPeers_.contains(peerId);
}

bool TransferNode::isDiscovered(const QString& peerId) const {
    const DeviceEntry* e = deviceMap_.find(toStd(peerId));
    return e && e->online;
}

bool TransferNode::isTrusted(const QString& peerId) const {
    const DeviceEntry* e = deviceMap_.find(toStd(peerId));
    return e && e->record.trusted;
}

void TransferNode::updateGraphEdge(const QString& peerId, qint64 rttMs, double bandwidthMbps) {
    if (peerId.isEmpty() || peerId == cfg_.deviceId) return;
    const std::string self = toStd(cfg_.deviceId);
    const std::string peer = toStd(peerId);
    graph_.addVertex(self, toStd(cfg_.deviceName));
    const QString peerName = deviceMap_.find(peer) ? deviceMap_.find(peer)->record.name : peerId;
    graph_.addVertex(peer, toStd(peerName));
    // 路径代价：RTT(ms) + 带宽代价(1000 / Mbps)，非负
    const double rtt = rttMs > 0 ? static_cast<double>(rttMs) : 8.0;
    const double bw = bandwidthMbps > 0.05 ? bandwidthMbps : 5.0;
    const double cost = rtt + 1000.0 / bw;
    if (!graph_.hasEdge(self, peer)) graph_.addEdge(self, peer, cost);
    else graph_.setEdgeWeight(self, peer, cost);
}

void TransferNode::removeGraphEdge(const QString& peerId) {
    const std::string self = toStd(cfg_.deviceId);
    const std::string peer = toStd(peerId);
    if (graph_.hasEdge(self, peer)) graph_.removeEdge(self, peer);
}

void TransferNode::refreshAnnounceLinks() {
    if (!cfg_.enableDiscovery || !discovery_.isRunning()) return;
    network::DeviceAnnouncement self = discovery_.selfInfo();
    self.port = server_.port();
    self.name = cfg_.deviceName;
    self.links.clear();
    for (auto it = readyPeers_.constBegin(); it != readyPeers_.constEnd(); ++it) {
        network::PeerConnection* conn = it.value();
        if (!conn) continue;
        const qint64 rtt = conn->lastRttMs() > 0 ? conn->lastRttMs() : 10;
        self.links.append(qMakePair(it.key(), static_cast<int>(rtt)));
    }
    discovery_.setSelfInfo(self);
    discovery_.announceNow();
}

void TransferNode::onAnnounce(const network::DeviceAnnouncement& info) {
    if (info.deviceId == cfg_.deviceId) return;
    byeTimestamps_.remove(info.deviceId);
    DeviceEntry* existing = deviceMap_.find(toStd(info.deviceId));
    const bool trustedFp = existing && existing->record.trusted && !info.fingerprint.isEmpty() &&
                           existing->record.fingerprint.compare(info.fingerprint, Qt::CaseInsensitive) == 0;
    // 指纹不一致的「同名设备」视为可疑：不改写已有可信设备的指纹
    QString fp = info.fingerprint;
    if (existing && existing->record.trusted && !fp.isEmpty() && !trustedFp) fp.clear();
    upsertDeviceEntry(info.deviceId, info.name, info.os, fp, info.ip, info.port, true,
                      existing ? existing->record.trusted : false, -1, 0.0);

    // 仅采信已信任设备宣告的已验证链路，用于多跳路径规划（权重来自实测 RTT）
    if (trustedFp) {
        const std::string self = toStd(cfg_.deviceId);
        const std::string from = toStd(info.deviceId);
        for (const auto& link : info.links) {
            if (link.first.isEmpty() || link.first == cfg_.deviceId || link.first == info.deviceId) continue;
            const std::string targetId = toStd(link.first);
            if (!deviceMap_.find(targetId)) continue; // 未知设备不加入拓扑
            if (graph_.hasEdge(self, targetId)) continue; // 直连边优先
            const double rtt = link.second > 0 ? static_cast<double>(link.second) : 10.0;
            const double cost = rtt + 1000.0 / 5.0;
            if (!graph_.hasEdge(from, targetId)) {
                graph_.addEdge(from, targetId, cost);
            }
        }
    }
    emit devicesChanged();
}

void TransferNode::onBye(const QString& deviceId) {
    DeviceEntry* e = deviceMap_.find(toStd(deviceId));
    if (!e) return;
    if (readyPeers_.contains(deviceId)) return; // 已有活跃连接，忽略 bye
    byeTimestamps_.insert(deviceId, nowMs());
    if (e->online) {
        e->online = false;
        emit devicesChanged();
    }
}

// ============================================================================
// 连接管理
// ============================================================================

void TransferNode::onIncomingConnection(network::PeerConnection* conn) {
    if (!running_) {
        conn->abort();
        conn->deleteLater();
        return;
    }
    PeerSession s;
    s.conn = conn;
    s.outgoing = false;
    s.address = conn->peerAddress();
    s.port = conn->peerPort();
    s.connectedAt = nowMs();
    conn->setHeartbeat(cfg_.heartbeatIntervalMs, cfg_.heartbeatTimeoutMs);
    peerSessions_.insert(conn, s);
    log(QStringLiteral("info"), QStringLiteral("收到来自 %1:%2 的连接").arg(s.address).arg(s.port));

    connect(conn, &network::PeerConnection::handshaked, this,
            [this, conn]() { handlePeerHandshaked(conn); });
    connect(conn, &network::PeerConnection::messageReceived, this,
            [this, conn](proto::MsgType t, const nx::json::Value& b) { handlePeerMessage(conn, t, b); });
    connect(conn, &network::PeerConnection::chunkReceived, this,
            [this, conn](const proto::ChunkHeader& h, const QByteArray& d) {
                handlePeerChunk(conn, h, d);
            });
    connect(conn, &network::PeerConnection::disconnected, this,
            [this, conn]() { handlePeerDisconnected(conn); });
    connect(conn, &network::PeerConnection::protocolError, this,
            [this, conn](const QString& m) { handlePeerProtocolError(conn, m); });
    if (conn->state() == network::PeerConnection::State::Handshaked) handlePeerHandshaked(conn);
}

bool TransferNode::connectTo(const QString& host, quint16 port, const QString& expectedDeviceId,
                             const QString& expectedFingerprint) {
    if (!running_ || host.isEmpty() || port == 0) return false;
    if (!expectedDeviceId.isEmpty() && readyPeers_.contains(expectedDeviceId)) return true;
    log(QStringLiteral("info"), QStringLiteral("正在连接 %1:%2 …").arg(host).arg(port));

    auto* conn = new network::PeerConnection(this);
    PeerSession s;
    s.conn = conn;
    s.outgoing = true;
    s.address = host;
    s.port = port;
    s.deviceId = expectedDeviceId; // 期望值；握手时以 HELLO 为准并校验
    s.fingerprint = expectedFingerprint;
    s.connectedAt = nowMs();
    conn->setHeartbeat(cfg_.heartbeatIntervalMs, cfg_.heartbeatTimeoutMs);
    peerSessions_.insert(conn, s);

    connect(conn, &network::PeerConnection::handshaked, this,
            [this, conn]() { handlePeerHandshaked(conn); });
    connect(conn, &network::PeerConnection::messageReceived, this,
            [this, conn](proto::MsgType t, const nx::json::Value& b) { handlePeerMessage(conn, t, b); });
    connect(conn, &network::PeerConnection::chunkReceived, this,
            [this, conn](const proto::ChunkHeader& h, const QByteArray& d) {
                handlePeerChunk(conn, h, d);
            });
    connect(conn, &network::PeerConnection::disconnected, this,
            [this, conn]() { handlePeerDisconnected(conn); });
    connect(conn, &network::PeerConnection::protocolError, this,
            [this, conn](const QString& m) { handlePeerProtocolError(conn, m); });
    conn->connectToHost(host, port, identity_.clientConfiguration());
    return true;
}

bool TransferNode::connectToDevice(const QString& deviceId) {
    const DeviceEntry* e = deviceMap_.find(toStd(deviceId));
    if (!e || e->record.lastIp.isEmpty() || e->record.lastPort <= 0) return false;
    return connectTo(e->record.lastIp, static_cast<quint16>(e->record.lastPort), deviceId,
                     e->record.fingerprint);
}

void TransferNode::disconnectPeer(const QString& peerId) {
    network::PeerConnection* conn = readyPeers_.value(peerId, nullptr);
    if (!conn) return;
    conn->sendByeAndClose();
}

void TransferNode::forgetDevice(const QString& peerId) {
    disconnectPeer(peerId);
    DeviceEntry* e = deviceMap_.find(toStd(peerId));
    if (!e) return;
    removeGraphEdge(peerId);
    deviceMap_.remove(toStd(peerId));
    const int idx = recentOrder_.indexOf(peerId);
    if (idx >= 0) recentOrder_.removeAt(static_cast<std::size_t>(idx));
    // 取消信任并清理设备记录
    db_.setTrusted(peerId, false);
    db_.upsertDevice(e->record);
    emit devicesChanged();
}

network::PeerConnection* TransferNode::connForPeer(const QString& peerId) const {
    return readyPeers_.value(peerId, nullptr);
}

void TransferNode::handlePeerHandshaked(network::PeerConnection* conn) {
    auto it = peerSessions_.find(conn);
    if (it == peerSessions_.end()) return;
    PeerSession& s = it.value();
    const QString fp = conn->peerFingerprint();

    if (s.outgoing) {
        // 出站连接：若预期指纹已知（来自发现报文或历史记录），必须一致
        if (!s.fingerprint.isEmpty() && !fp.isEmpty() &&
            s.fingerprint.compare(fp, Qt::CaseInsensitive) != 0) {
            log(QStringLiteral("warn"), QStringLiteral("设备指纹与发现报文不一致，已中止连接（疑似冒充）"));
            conn->abort();
            cleanupSession(conn);
            return;
        }
        s.fingerprint = fp;
        nx::json::Value hello = nx::json::Value::object();
        hello.set("proto", static_cast<int64_t>(proto::kProtocolVersion));
        hello.set("deviceId", toStd(cfg_.deviceId));
        hello.set("name", toStd(cfg_.deviceName));
        hello.set("os", toStd(osName()));
        hello.set("port", static_cast<int64_t>(server_.port()));
        hello.set("appVersion", kAppVersion);
        conn->sendMessage(proto::MsgType::Hello, hello);
    } else {
        s.fingerprint = fp;
    }
}

void TransferNode::handlePeerMessage(network::PeerConnection* conn, proto::MsgType type,
                                     const nx::json::Value& body) {
    auto it = peerSessions_.find(conn);
    if (it == peerSessions_.end()) return;
    conn->touch();

    // 握手 / 配对阶段允许的消息
    if (!it->ready) {
        switch (type) {
        case proto::MsgType::Hello: handleHello(conn, body); return;
        case proto::MsgType::HelloAck: handleHelloAck(conn, body); return;
        case proto::MsgType::PairRequest: handlePairRequest(conn, body); return;
        case proto::MsgType::PairConfirm: handlePairConfirm(conn, body); return;
        case proto::MsgType::PairResult: handlePairResult(conn, body); return;
        case proto::MsgType::Error: handleError(conn, body); return;
        case proto::MsgType::Bye: conn->abort(); cleanupSession(conn); return;
        default:
            // 未完成信任认证的对端不得发送业务消息
            log(QStringLiteral("warn"), QStringLiteral("未认证连接发送了业务消息，已断开"));
            conn->abort();
            cleanupSession(conn);
            return;
        }
    }

    switch (type) {
    case proto::MsgType::Text: handleTextMessage(conn, body); break;
    case proto::MsgType::OfferFiles: handleOfferFiles(conn, body); break;
    case proto::MsgType::OfferResponse: handleOfferResponse(conn, body); break;
    case proto::MsgType::ChunkAck: handleChunkAck(conn, body); break;
    case proto::MsgType::RequestChunks: handleRequestChunks(conn, body); break;
    case proto::MsgType::FileComplete: handleFileComplete(conn, body); break;
    case proto::MsgType::ResumeQuery: handleResumeQuery(conn, body); break;
    case proto::MsgType::ResumeState: handleResumeState(conn, body); break;
    case proto::MsgType::Pause: handlePause(body); break;
    case proto::MsgType::Resume: handleResume(body); break;
    case proto::MsgType::Cancel: handleCancel(body); break;
    case proto::MsgType::DirManifest: handleDirManifest(conn, body); break;
    case proto::MsgType::Heartbeat: break;
    case proto::MsgType::Bye:
        log(QStringLiteral("info"), QStringLiteral("对端主动断开连接"));
        conn->abort();
        cleanupSession(conn);
        break;
    case proto::MsgType::Error: handleError(conn, body); break;
    default: break;
    }
}

void TransferNode::handleHello(network::PeerConnection* conn, const nx::json::Value& body) {
    auto it = peerSessions_.find(conn);
    if (it == peerSessions_.end()) return;
    PeerSession& s = it.value();
    if (!s.outgoing) {
        const int64_t ver = body["proto"].asInt(0);
        if (ver != proto::kProtocolVersion) {
            nx::json::Value e = nx::json::Value::object();
            e.set("code", "protocol_version");
            e.set("message", "协议版本不一致");
            conn->sendMessage(proto::MsgType::Error, e);
            conn->abort();
            cleanupSession(conn);
            return;
        }
        const QString deviceId = fromStd(body["deviceId"].str());
        const QString name = fromStd(body["name"].str()).left(64);
        const QString os = fromStd(body["os"].str()).left(64);
        const int64_t port = body["port"].asInt(0);
        if (deviceId.isEmpty() || deviceId.size() > 64 || port <= 0 || port > 65535) {
            conn->abort();
            cleanupSession(conn);
            return;
        }
        if (deviceId == cfg_.deviceId) { // 自连接（本机另一实例/端口冲突）
            conn->abort();
            cleanupSession(conn);
            return;
        }
        // 已有期望设备 ID 时必须一致
        if (!s.deviceId.isEmpty() && s.deviceId != deviceId) {
            log(QStringLiteral("warn"), QStringLiteral("对端设备 ID 与预期不符，已断开"));
            conn->abort();
            cleanupSession(conn);
            return;
        }
        s.deviceId = deviceId;
        s.name = name;
        s.os = os;
        s.port = static_cast<quint16>(port);
        s.address = conn->peerAddress();

        // 指纹一致性：同一 deviceId 的已记录指纹不同则拒绝（防设备冒充）
        const DeviceEntry* existing = deviceMap_.find(toStd(deviceId));
        if (existing && !existing->record.fingerprint.isEmpty() && !s.fingerprint.isEmpty() &&
            existing->record.fingerprint.compare(s.fingerprint, Qt::CaseInsensitive) != 0) {
            log(QStringLiteral("warn"),
                QStringLiteral("设备 %1 的证书指纹与历史记录不一致，已拒绝连接").arg(name));
            nx::json::Value e = nx::json::Value::object();
            e.set("code", "fingerprint_mismatch");
            e.set("message", "设备指纹不一致");
            conn->sendMessage(proto::MsgType::Error, e);
            conn->abort();
            cleanupSession(conn);
            return;
        }
        const bool trusted = existing && existing->record.trusted && !s.fingerprint.isEmpty() &&
                             existing->record.fingerprint.compare(s.fingerprint, Qt::CaseInsensitive) == 0;
        upsertDeviceEntry(s.deviceId, s.name, s.os, s.fingerprint, s.address, s.port, true, trusted,
                          -1, 0.0);

        nx::json::Value ack = nx::json::Value::object();
        ack.set("proto", static_cast<int64_t>(proto::kProtocolVersion));
        ack.set("deviceId", toStd(cfg_.deviceId));
        ack.set("name", toStd(cfg_.deviceName));
        ack.set("os", toStd(osName()));
        ack.set("port", static_cast<int64_t>(server_.port()));
        ack.set("needPair", !trusted);
        conn->sendMessage(proto::MsgType::HelloAck, ack);

        if (trusted) {
            onSessionReady(s);
        } else {
            beginPairing(conn, s);
        }
    }
    // 出站方不处理 HELLO（只应收到 HELLO_ACK）
}

void TransferNode::handleHelloAck(network::PeerConnection* conn, const nx::json::Value& body) {
    auto it = peerSessions_.find(conn);
    if (it == peerSessions_.end()) return;
    PeerSession& s = it.value();
    if (!s.outgoing) return;
    const int64_t ver = body["proto"].asInt(0);
    if (ver != proto::kProtocolVersion) {
        conn->abort();
        cleanupSession(conn);
        return;
    }
    const QString deviceId = fromStd(body["deviceId"].str());
    const QString name = fromStd(body["name"].str()).left(64);
    const QString os = fromStd(body["os"].str()).left(64);
    const int64_t port = body["port"].asInt(0);
    if (deviceId.isEmpty() || port <= 0 || port > 65535 || deviceId == cfg_.deviceId) {
        conn->abort();
        cleanupSession(conn);
        return;
    }
    if (!s.deviceId.isEmpty() && s.deviceId != deviceId) {
        log(QStringLiteral("warn"), QStringLiteral("对端设备 ID 与预期不符，已断开"));
        conn->abort();
        cleanupSession(conn);
        return;
    }
    s.deviceId = deviceId;
    s.name = name;
    s.os = os;
    s.port = static_cast<quint16>(port);

    const DeviceEntry* existing = deviceMap_.find(toStd(deviceId));
    if (existing && !existing->record.fingerprint.isEmpty() && !s.fingerprint.isEmpty() &&
        existing->record.fingerprint.compare(s.fingerprint, Qt::CaseInsensitive) != 0) {
        log(QStringLiteral("warn"), QStringLiteral("设备证书指纹与历史记录不一致，已拒绝连接"));
        conn->abort();
        cleanupSession(conn);
        return;
    }
    upsertDeviceEntry(s.deviceId, s.name, s.os, s.fingerprint, s.address, s.port, true, false, -1, 0.0);
    const bool needPair = body["needPair"].asBool(true);
    if (!needPair) {
        onSessionReady(s);
    }
    // 否则等待对方发送 PAIR_REQUEST（携带配对码）
}

void TransferNode::beginPairing(network::PeerConnection* conn, PeerSession& s) {
    // 6 位数字配对码：由服务端生成，双方界面显示，用户比对一致后确认（数字比较配对）
    uint32_t r = 0;
    const std::vector<uint8_t> rnd = crypto::randomBytes(4);
    for (int i = 0; i < 4; ++i) r = (r << 8) | rnd[static_cast<std::size_t>(i)];
    s.pairingCode = QStringLiteral("%1").arg(r % 1000000, 6, 10, QLatin1Char('0'));
    s.pairResolved = false;
    s.localPairAccepted = cfg_.autoAccept;
    s.peerConfirmed = false;
    nx::json::Value req = nx::json::Value::object();
    req.set("code", toStd(s.pairingCode));
    conn->sendMessage(proto::MsgType::PairRequest, req);
    emit pairingRequested(s.deviceId, s.name, s.pairingCode);
    log(QStringLiteral("info"), QStringLiteral("等待配对确认：%1（确认码 %2）").arg(s.name, s.pairingCode));
}

void TransferNode::handlePairRequest(network::PeerConnection* conn, const nx::json::Value& body) {
    auto it = peerSessions_.find(conn);
    if (it == peerSessions_.end() || !it->outgoing) return;
    PeerSession& s = it.value();
    const QString code = fromStd(body["code"].str());
    if (code.size() != 6) {
        conn->abort();
        cleanupSession(conn);
        return;
    }
    s.pairingCode = code;
    emit pairingRequested(s.deviceId, s.name, code);
    log(QStringLiteral("info"), QStringLiteral("设备 %1 请求配对，确认码 %2").arg(s.name, code));
    if (cfg_.autoAccept) confirmPairing(s.deviceId, true);
}

void TransferNode::handlePairConfirm(network::PeerConnection* conn, const nx::json::Value& body) {
    auto it = peerSessions_.find(conn);
    if (it == peerSessions_.end() || it->outgoing) return;
    PeerSession& s = it.value();
    const QString code = fromStd(body["code"].str());
    const QByteArray a = code.toUtf8();
    const QByteArray b = s.pairingCode.toUtf8();
    const bool codeOk = a.size() == 6 && b.size() == 6 &&
                        crypto::constantTimeEquals(reinterpret_cast<const uint8_t*>(a.constData()),
                                                   reinterpret_cast<const uint8_t*>(b.constData()), 6);
    if (!codeOk) {
        log(QStringLiteral("warn"), QStringLiteral("配对码校验不一致，拒绝配对"));
        completePairing(conn, s, false);
        return;
    }
    s.peerConfirmed = true;
    if (s.localPairAccepted) completePairing(conn, s, true);
}

void TransferNode::handlePairResult(network::PeerConnection* conn, const nx::json::Value& body) {
    auto it = peerSessions_.find(conn);
    if (it == peerSessions_.end() || !it->outgoing) return;
    PeerSession& s = it.value();
    const bool accepted = body["accepted"].asBool(false);
    if (!accepted) {
        emit pairingFinished(s.deviceId, false, QStringLiteral("对方拒绝了配对请求"));
        conn->flushAndClose();
        return;
    }
    // 配对成功：将对方设备与指纹写入信任列表
    upsertDeviceEntry(s.deviceId, s.name, s.os, s.fingerprint, s.address, s.port, true, true, -1, 0.0);
    db_.setTrusted(s.deviceId, true);
    s.pairResolved = true;
    onSessionReady(s);
}

void TransferNode::confirmPairing(const QString& peerId, bool accept) {
    // 查找该 peerId 对应的未就绪会话
    for (auto it = peerSessions_.begin(); it != peerSessions_.end(); ++it) {
        if (it->deviceId != peerId || it->ready) continue;
        network::PeerConnection* conn = it.key();
        if (it->outgoing) {
            if (!accept) {
                emit pairingFinished(peerId, false, QStringLiteral("已取消配对"));
                conn->abort();
                cleanupSession(conn);
                return;
            }
            if (it->pairingCode.size() != 6) return;
            nx::json::Value confirm = nx::json::Value::object();
            confirm.set("code", toStd(it->pairingCode));
            conn->sendMessage(proto::MsgType::PairConfirm, confirm);
            return;
        }
        // 服务端（被连接方）：记录本地用户决定
        it->localPairAccepted = accept;
        if (!accept) {
            completePairing(conn, it.value(), false);
        } else if (it->peerConfirmed) {
            completePairing(conn, it.value(), true);
        }
        return;
    }
}

void TransferNode::completePairing(network::PeerConnection* conn, PeerSession& s, bool accepted) {
    nx::json::Value res = nx::json::Value::object();
    res.set("accepted", accepted);
    conn->sendMessage(proto::MsgType::PairResult, res);
    if (!accepted) {
        emit pairingFinished(s.deviceId, false, QStringLiteral("配对被拒绝"));
        log(QStringLiteral("warn"), QStringLiteral("与 %1 的配对被拒绝").arg(s.name));
        conn->flushAndClose();
        return;
    }
    // 服务端确认配对：将发起方加入信任列表
    upsertDeviceEntry(s.deviceId, s.name, s.os, s.fingerprint, s.address, s.port, true, true, -1, 0.0);
    db_.setTrusted(s.deviceId, true);
    s.pairResolved = true;
    onSessionReady(s);
}

void TransferNode::onSessionReady(PeerSession& s) {
    if (s.ready) return;
    s.ready = true;
    s.trusted = true;
    network::PeerConnection* conn = s.conn;
    const QString peerId = s.deviceId;

    // 若同一设备存在旧连接，先断开旧连接
    if (network::PeerConnection* old = readyPeers_.value(peerId, nullptr)) {
        if (old != conn) {
            old->disconnect(this);
            old->abort();
            if (peerSessions_.contains(old)) {
                PeerSession os = peerSessions_.take(old);
                os.ready = false;
            }
            old->deleteLater();
        }
    }
    readyPeers_.insert(peerId, conn);
    if (auto it = peerSessions_.find(conn); it != peerSessions_.end()) {
        it->connectedAt = nowMs();
    }

    upsertDeviceEntry(peerId, s.name, s.os, s.fingerprint, s.address, s.port, true, true, -1, 0.0);
    updateGraphEdge(peerId, conn->lastRttMs(), 0.0);
    refreshAnnounceLinks();

    log(QStringLiteral("info"), QStringLiteral("已与 %1 建立加密连接（TLS 1.2+，指纹 %2…）")
                                    .arg(s.name, s.fingerprint.left(16)));
    emit peerConnected(peerId);
    emit devicesChanged();
    emit pairingFinished(peerId, true, QStringLiteral("配对成功，已建立信任"));

    resumeTasksForPeer(peerId);
}

void TransferNode::cleanupSession(network::PeerConnection* conn) {
    auto it = peerSessions_.find(conn);
    if (it == peerSessions_.end()) {
        conn->deleteLater();
        return;
    }
    const PeerSession s = it.value();
    peerSessions_.erase(it);
    if (!s.deviceId.isEmpty()) {
        if (readyPeers_.value(s.deviceId, nullptr) == conn) readyPeers_.remove(s.deviceId);
    }
    conn->disconnect(this);
    conn->deleteLater();
}

void TransferNode::handlePeerDisconnected(network::PeerConnection* conn) {
    auto it = peerSessions_.find(conn);
    if (it == peerSessions_.end()) return;
    const PeerSession s = it.value();
    const bool wasReady = s.ready;
    const QString peerId = s.deviceId;
    cleanupSession(conn);
    if (!wasReady || peerId.isEmpty()) return;

    // 该设备的未完成任务进入暂停（可恢复）状态
    bool changed = false;
    for (auto tit = tasks_.begin(); tit != tasks_.end(); ++tit) {
        Task& t = tit.value();
        if (t.peerId != peerId || isTerminal(t.state)) continue;
        if (t.state == TaskState::Preparing) continue; // 准备线程完成后会自行等待
        t.state = TaskState::Paused;
        t.error = QStringLiteral("连接中断，等待重连后恢复");
        t.speedBps = 0;
        t.inFlight.clear();
        t.resuming = false;
        persistTask(t);
        changed = true;
    }
    if (changed) {
        activeSendTasks_.clear();
        inReadyQueue_.clear();
        readyQueue_.clear();
        syncReadyQueue();
    }
    if (DeviceEntry* e = deviceMap_.find(toStd(peerId))) {
        e->online = false;
        e->record.lastSeen = wallMs();
        db_.upsertDevice(e->record);
    }
    removeGraphEdge(peerId);
    refreshAnnounceLinks();
    log(QStringLiteral("warn"), QStringLiteral("与 %1 的连接已断开").arg(peerId.left(8)));
    emit peerDisconnected(peerId);
    emit devicesChanged();
    if (changed) emitTasksChanged();
}

void TransferNode::handlePeerProtocolError(network::PeerConnection* conn, const QString& message) {
    stats_.protocolErrors++;
    log(QStringLiteral("warn"), QStringLiteral("连接异常: ") + message);
    conn->abort();
    handlePeerDisconnected(conn);
}

void TransferNode::handlePeerChunk(network::PeerConnection* conn, const proto::ChunkHeader& header,
                                   const QByteArray& data) {
    auto it = peerSessions_.find(conn);
    if (it == peerSessions_.end() || !it->ready) return; // 未认证连接不得传输数据
    conn->touch();
    handleChunkData(it->deviceId, header, data);
}

// ============================================================================
// 发送端：任务创建、哈希准备、邀约
// ============================================================================

QString TransferNode::createSendTask(const QString& transferId, const QString& peerId,
                                     const QString& path, const QString& relPath, const QString& name,
                                     int priority) {
    QFileInfo fi(path);
    Task t;
    t.taskId = makeTransferId();
    t.transferId = transferId;
    t.fileId = fromStd(proto::newUuid());
    t.peerId = peerId;
    t.direction = Direction::Send;
    t.fileName = name;
    t.relPath = relPath;
    t.localPath = fi.absoluteFilePath();
    t.size = fi.size();
    t.mtime = fi.lastModified().toMSecsSinceEpoch() / 1000;
    t.chunkSize = qBound(kChunkSizeMin, cfg_.chunkSize, kChunkSizeMax);
    t.totalChunks = t.size <= 0 ? 0 : static_cast<int>((t.size + t.chunkSize - 1) / t.chunkSize);
    t.bitmap = nx::ds::Bitmap(static_cast<std::size_t>(t.totalChunks), false);
    t.state = TaskState::Preparing;
    t.priority = qBound(0, priority, 3);
    t.createdAt = wallMs();
    t.updatedAt = t.createdAt;
    const QString taskId = t.taskId;
    tasks_.insert(taskId, t);
    fileToTask_.insertOrAssign(toStd(t.fileId), toStd(taskId));
    transferTasks_[transferId].append(taskId);
    stats_.tasksCreated++;
    persistTask(tasks_[taskId]);
    return taskId;
}

void TransferNode::startPreparation(const QString& taskId) {
    auto it = tasks_.find(taskId);
    if (it == tasks_.end()) return;
    const Task& t = it.value();
    const QString path = t.localPath;
    const int chunkSize = t.chunkSize;
    const qint64 expectedSize = t.size;
    const qint64 expectedMtime = t.mtime;
    if (t.localPath.isEmpty()) return;

    auto* watcher = new QFutureWatcher<PrepResult>(this);
    connect(watcher, &QFutureWatcher<PrepResult>::finished, this, [this, taskId, watcher]() {
        const PrepResult res = watcher->result();
        watcher->deleteLater();
        onPrepFinished(taskId, res);
    });
    watcher->setFuture(QtConcurrent::run([path, chunkSize, expectedSize, expectedMtime]() -> PrepResult {
        PrepResult res;
        QFileInfo fi(path);
        if (!fi.exists() || !fi.isFile()) {
            res.error = QStringLiteral("源文件不存在");
            return res;
        }
        if (fi.isSymLink()) {
            res.error = QStringLiteral("不支持传输符号链接");
            return res;
        }
        if (fi.size() != expectedSize || fi.lastModified().toMSecsSinceEpoch() / 1000 != expectedMtime) {
            res.error = QStringLiteral("源文件在准备期间被修改");
            return res;
        }
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            res.error = QStringLiteral("无法打开源文件");
            return res;
        }
        crypto::Sha256Stream whole;
        if (!whole.init()) {
            res.error = QStringLiteral("哈希初始化失败");
            return res;
        }
        QByteArray buf;
        buf.resize(chunkSize);
        qint64 remaining = expectedSize;
        while (remaining > 0) {
            const qint64 want = qMin<qint64>(chunkSize, remaining);
            qint64 got = 0;
            while (got < want) {
                const qint64 n = f.read(buf.data() + got, want - got);
                if (n <= 0) break;
                got += n;
            }
            if (got != want) {
                res.error = QStringLiteral("读取源文件失败（文件可能已被修改）");
                return res;
            }
            res.leaves.push_back(crypto::sha256(buf.constData(), static_cast<std::size_t>(want)));
            whole.update(buf.constData(), static_cast<std::size_t>(want));
            remaining -= got;
        }
        crypto::Sha256 full{};
        if (!whole.final(full)) {
            res.error = QStringLiteral("哈希计算失败");
            return res;
        }
        res.sha256 = hexOf(full);
        if (res.leaves.empty()) {
            // 空文件：Merkle 根约定为 SHA-256("")
            res.merkleRoot = hexOf(crypto::sha256("", 0));
        } else {
            nx::ds::MerkleTree mt;
            mt.build(res.leaves);
            res.merkleRoot = hexOf(mt.root());
        }
        res.fileSize = expectedSize;
        res.mtime = expectedMtime;
        res.ok = true;
        return res;
    }));
}

void TransferNode::onPrepFinished(const QString& taskId, const PrepResult& res) {
    auto it = tasks_.find(taskId);
    if (it == tasks_.end()) return;
    Task& t = it.value();
    if (isTerminal(t.state)) return;
    if (!res.ok) {
        failTask(t, res.error, false);
        return;
    }
    t.chunkHashes = res.leaves;
    t.sha256 = res.sha256;
    t.merkleRoot = res.merkleRoot;
    t.size = res.fileSize;
    t.mtime = res.mtime;
    t.prepared = true;
    t.state = TaskState::WaitingAccept;
    t.updatedAt = wallMs();
    persistTask(t);
    emitTasksChanged();

    const QString transferId = t.transferId;
    // 同一 transfer 下所有待准备的发送任务都准备完成后，统一发出邀约
    const QStringList ids = transferTasks_.value(transferId);
    bool allReady = true;
    for (const QString& id : ids) {
        auto tit = tasks_.find(id);
        if (tit == tasks_.end()) continue;
        if (tit->state == TaskState::Preparing) {
            allReady = false;
            break;
        }
    }
    if (allReady) sendOffer(transferId);
}

void TransferNode::sendOffer(const QString& transferId) {
    const QStringList ids = transferTasks_.value(transferId);
    if (ids.isEmpty()) return;
    QString peerId;
    nx::json::Value files = nx::json::Value::array();
    QStringList offeredIds;
    for (const QString& id : ids) {
        auto it = tasks_.find(id);
        if (it == tasks_.end()) continue;
        Task& t = it.value();
        if (t.direction != Direction::Send || !t.prepared) continue;
        if (t.offered) continue;
        if (t.state != TaskState::WaitingAccept && t.state != TaskState::Paused) continue;
        peerId = t.peerId;
        nx::json::Value fo = nx::json::Value::object();
        fo.set("fileId", toStd(t.fileId));
        fo.set("name", toStd(t.fileName));
        fo.set("relPath", toStd(t.relPath));
        fo.set("size", static_cast<int64_t>(t.size));
        fo.set("mtime", static_cast<int64_t>(t.mtime));
        fo.set("totalChunks", static_cast<int64_t>(t.totalChunks));
        fo.set("sha256", toStd(t.sha256));
        fo.set("merkleRoot", toStd(t.merkleRoot));
        fo.set("leaves", crypto::base64Encode(nx::ds::MerkleTree::packLeaves(t.chunkHashes)));
        files.push(std::move(fo));
        offeredIds.append(id);
    }
    if (offeredIds.isEmpty() || peerId.isEmpty()) return;
    network::PeerConnection* conn = connForPeer(peerId);
    if (!conn) {
        for (const QString& id : offeredIds) {
            auto it = tasks_.find(id);
            if (it == tasks_.end()) continue;
            it->state = TaskState::Paused;
            it->error = QStringLiteral("设备未连接，等待重连后继续");
            persistTask(it.value());
        }
        emitTasksChanged();
        return;
    }
    nx::json::Value body = nx::json::Value::object();
    body.set("transferId", toStd(transferId));
    body.set("chunkSize", static_cast<int64_t>(cfg_.chunkSize));
    body.set("dir", dirTransfers_.contains(transferId));
    body.set("rootName", toStd(offerRootName_.value(transferId)));
    body.set("files", std::move(files));
    conn->sendMessage(proto::MsgType::OfferFiles, body);
    offersOut_[transferId] = ids;
    for (const QString& id : offeredIds) {
        auto it = tasks_.find(id);
        if (it == tasks_.end()) continue;
        it->offered = true;
        it->state = TaskState::WaitingAccept;
        persistTask(it.value());
    }
    log(QStringLiteral("info"), QStringLiteral("已发送文件邀约：%1 个文件").arg(offeredIds.size()));
    emitTasksChanged();
}

QStringList TransferNode::sendFiles(const QString& peerId, const QStringList& paths, int priority) {
    QStringList created;
    if (!running_ || paths.isEmpty()) return created;
    if (!isOnline(peerId)) {
        log(QStringLiteral("warn"), QStringLiteral("目标设备当前未连接，无法发送"));
        return created;
    }
    const QString peerName = deviceMap_.find(toStd(peerId)) ? deviceMap_.find(toStd(peerId))->record.name
                                                             : peerId;
    const QString transferId = makeTransferId();
    transferTasks_.insert(transferId, {});
    for (const QString& p : paths) {
        QFileInfo fi(p);
        if (!fi.exists()) {
            log(QStringLiteral("warn"), QStringLiteral("文件不存在，已跳过: ") + p);
            continue;
        }
        if (fi.isSymLink()) {
            log(QStringLiteral("warn"), QStringLiteral("跳过符号链接: ") + p);
            continue;
        }
        if (fi.isDir()) {
            created.append(sendFolder(peerId, fi.absoluteFilePath(), priority));
            continue;
        }
        if (!fi.isFile()) continue;
        const QString taskId = createSendTask(transferId, peerId, fi.absoluteFilePath(), fi.fileName(),
                                              fi.fileName(), priority);
        if (auto it = tasks_.find(taskId); it != tasks_.end()) it->peerName = peerName;
        created.append(taskId);
    }
    if (created.isEmpty()) {
        transferTasks_.remove(transferId);
        return created;
    }
    if (transferTasks_.value(transferId).isEmpty()) transferTasks_.remove(transferId);
    // 仅对本次文件夹外的普通文件启动准备（文件夹任务已自行启动）
    for (const QString& taskId : created) {
        auto it = tasks_.find(taskId);
        if (it == tasks_.end()) continue;
        if (it->transferId == transferId && it->state == TaskState::Preparing) startPreparation(taskId);
    }
    emitTasksChanged();
    return created;
}

QStringList TransferNode::sendFolder(const QString& peerId, const QString& dirPath, int priority) {
    QStringList created;
    if (!isOnline(peerId)) return created;
    QFileInfo rootInfo(dirPath);
    if (!rootInfo.exists() || !rootInfo.isDir() || rootInfo.isSymLink()) {
        log(QStringLiteral("warn"), QStringLiteral("文件夹不存在或为符号链接: ") + dirPath);
        return created;
    }
    const QString rootName = rootInfo.fileName().isEmpty() ? QStringLiteral("folder") : rootInfo.fileName();

    // 1. 扫描目录构建多叉树（FileTree，跳过符号链接，限制规模）
    nx::ds::FileTree tree;
    nx::ds::Stack<QPair<nx::ds::FileNode*, QString>> stack; // 迭代扫描，避免深目录递归
    stack.push(qMakePair(tree.root(), rootInfo.absoluteFilePath()));
    int nodeCount = 0;
    int depthGuard = 0;
    while (!stack.empty()) {
        auto cur = stack.pop();
        if (!cur) break;
        const nx::ds::FileNode* parentNode = cur->first;
        const QString dirAbs = cur->second;
        if (++depthGuard > 200000) break; // 防御异常目录
        QDir dir(dirAbs);
        const QFileInfoList entries = dir.entryInfoList(
            QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
            QDir::Name | QDir::IgnoreCase);
        for (const QFileInfo& fi : entries) {
            if (fi.isSymLink()) continue;
            if (++nodeCount > kMaxManifestNodes) {
                log(QStringLiteral("warn"), QStringLiteral("文件夹节点数超过上限，已取消发送"));
                return created;
            }
            nx::ds::FileNode* node = nullptr;
            if (fi.isDir()) {
                node = tree.addNode(const_cast<nx::ds::FileNode*>(parentNode), toStd(fi.fileName()), true, 0,
                                    fi.lastModified().toMSecsSinceEpoch() / 1000);
                if (node) stack.push(qMakePair(node, fi.absoluteFilePath()));
            } else if (fi.isFile()) {
                tree.addNode(const_cast<nx::ds::FileNode*>(parentNode), toStd(fi.fileName()), false,
                             static_cast<uint64_t>(fi.size()),
                             fi.lastModified().toMSecsSinceEpoch() / 1000);
            }
        }
    }
    tree.computeDirSize(tree.root());
    const std::vector<nx::ds::FileNode*> files = tree.allFiles();
    if (files.size() > static_cast<std::size_t>(kMaxFilesPerOffer)) {
        log(QStringLiteral("warn"), QStringLiteral("文件夹内文件数量超过上限，已取消发送"));
        return created;
    }

    const QString transferId = makeTransferId();
    transferTasks_.insert(transferId, {});
    dirTransfers_.insert(transferId);
    offerRootName_[transferId] = rootName;
    pendingManifests_.insert(transferId, fromStd(tree.serialize()));

    // 2. 发送目录清单（接收端据此恢复空目录结构）
    if (network::PeerConnection* conn = connForPeer(peerId)) {
        nx::json::Value manifest = nx::json::Value::object();
        manifest.set("transferId", toStd(transferId));
        manifest.set("manifest", tree.serialize());
        conn->sendMessage(proto::MsgType::DirManifest, manifest);
    }

    // 3. 为每个文件创建发送任务
    const QString peerName = deviceMap_.find(toStd(peerId)) ? deviceMap_.find(toStd(peerId))->record.name : peerId;
    QStringList taskIds;
    std::function<void(nx::ds::FileNode*)> walk = [&](nx::ds::FileNode* n) {
        if (!n) return;
        if (!n->isDir) {
            const QString relPath = rootName + QLatin1Char('/') + fromStd(n->relPath);
            const QString abs = QDir(rootInfo.absoluteFilePath()).filePath(fromStd(n->relPath));
            const QString taskId = createSendTask(transferId, peerId, abs, relPath, fromStd(n->name), priority);
            if (auto it = tasks_.find(taskId); it != tasks_.end()) it->peerName = peerName;
            taskIds.append(taskId);
        }
        for (nx::ds::FileNode* c : n->children) walk(c);
    };
    walk(tree.root());
    if (taskIds.isEmpty()) {
        // 空文件夹：仍发送邀约（仅清单），接收端创建空目录
        nx::json::Value body = nx::json::Value::object();
        body.set("transferId", toStd(transferId));
        body.set("chunkSize", static_cast<int64_t>(cfg_.chunkSize));
        body.set("dir", true);
        body.set("rootName", toStd(rootName));
        body.set("files", nx::json::Value::array());
        if (network::PeerConnection* conn = connForPeer(peerId)) {
            conn->sendMessage(proto::MsgType::OfferFiles, body);
        }
        return created;
    }
    for (const QString& taskId : taskIds) startPreparation(taskId);
    emitTasksChanged();
    return taskIds;
}

bool TransferNode::sendText(const QString& peerId, const QString& text) {
    network::PeerConnection* conn = connForPeer(peerId);
    if (!conn) return false;
    if (text.isEmpty() || text.size() > kMaxTextLength) return false;
    const QString requestId = makeTransferId();
    nx::json::Value body = nx::json::Value::object();
    body.set("requestId", toStd(requestId));
    body.set("text", toStd(text));
    body.set("name", toStd(cfg_.deviceName));
    conn->sendMessage(proto::MsgType::Text, body);
    storage::TextRecord rec;
    rec.text = text;
    rec.peerId = peerId;
    rec.peerName = deviceMap_.find(toStd(peerId)) ? deviceMap_.find(toStd(peerId))->record.name : peerId;
    rec.direction = 0;
    rec.createdAt = wallMs();
    db_.addText(rec);
    emit textsChanged();
    return true;
}

// ============================================================================
// 接收端：邀约校验、应答、分块落盘、校验合并
// ============================================================================

bool TransferNode::sanitizeRelPath(const QString& relPath, QString* normalized, QString* error) {
    const QString err = QStringLiteral("非法文件路径");
    if (relPath.isEmpty() || relPath.size() > 1024) {
        if (error) *error = err;
        return false;
    }
    if (relPath.startsWith(QLatin1Char('/')) || relPath.contains(QLatin1Char('\\')) ||
        relPath.contains(QChar(0)) || relPath.contains(QLatin1Char(':'))) {
        if (error) *error = err;
        return false;
    }
    const QStringList parts = relPath.split(QLatin1Char('/'));
    QStringList clean;
    static const QSet<QString> reserved = {QStringLiteral("CON"), QStringLiteral("PRN"),
                                           QStringLiteral("AUX"), QStringLiteral("NUL")};
    for (const QString& part : parts) {
        if (part.isEmpty() || part == QStringLiteral(".") || part == QStringLiteral("..")) {
            if (error) *error = err;
            return false;
        }
        if (part.size() > 255 || part.endsWith(QLatin1Char(' ')) || part.endsWith(QLatin1Char('.'))) {
            if (error) *error = err;
            return false;
        }
        // Windows 保留设备名（含带扩展名形式，如 AUX.txt）
        if (reserved.contains(part.toUpper()) || reserved.contains(part.section(QLatin1Char('.'), 0, 0).toUpper())) {
            if (error) *error = err;
            return false;
        }
        clean.append(part);
    }
    if (clean.isEmpty()) {
        if (error) *error = err;
        return false;
    }
    if (normalized) *normalized = clean.join(QLatin1Char('/'));
    return true;
}

void TransferNode::handleDirManifest(network::PeerConnection* conn, const nx::json::Value& body) {
    auto sit = peerSessions_.find(conn);
    if (sit == peerSessions_.end() || !sit->ready) return;
    const QString transferId = fromStd(body["transferId"].str());
    const std::string manifest = body["manifest"].str();
    if (transferId.isEmpty() || manifest.empty() || manifest.size() > 16u * 1024u * 1024u) {
        stats_.malformedOffers++;
        return;
    }
    nx::ds::FileTree tree;
    std::string perr;
    if (!nx::ds::FileTree::deserialize(manifest, tree, &perr)) {
        stats_.malformedOffers++;
        return;
    }
    if (tree.nodeCount() > static_cast<std::size_t>(kMaxManifestNodes)) {
        stats_.malformedOffers++;
        return;
    }
    pendingManifests_.insert(transferId, fromStd(manifest));
    offerRootName_[transferId] = fromStd(tree.root()->name);
    dirTransfers_.insert(transferId);
}

void TransferNode::handleOfferFiles(network::PeerConnection* conn, const nx::json::Value& body) {
    auto sit = peerSessions_.find(conn);
    if (sit == peerSessions_.end() || !sit->ready) return;
    const QString peerId = sit->deviceId;
    const QString peerName = sit->name;

    PendingOffer po;
    po.transferId = fromStd(body["transferId"].str());
    po.peerId = peerId;
    po.peerName = peerName;
    po.receivedAt = wallMs();
    po.isDir = body["dir"].asBool(false);
    po.rootName = fromStd(body["rootName"].str()).left(255);

    const int64_t chunkSize = body["chunkSize"].asInt(0);
    const nx::json::Value& files = body["files"];
    bool valid = !po.transferId.isEmpty() && chunkSize >= kChunkSizeMin && chunkSize <= kChunkSizeMax &&
                 files.isArray() && files.size() <= static_cast<std::size_t>(kMaxFilesPerOffer);
    po.chunkSize = static_cast<int>(chunkSize);
    QSet<QString> seenIds, seenPaths;
    qint64 totalSize = 0;
    if (valid) {
        for (std::size_t i = 0; i < files.size() && valid; ++i) {
            const nx::json::Value& f = files[i];
            OfferItem item;
            item.fileId = fromStd(f["fileId"].str());
            uint8_t uuidBytes[16];
            if (item.fileId.isEmpty() || !proto::uuidToBytes(toStd(item.fileId), uuidBytes)) { valid = false; break; }
            QString relNorm;
            if (!sanitizeRelPath(fromStd(f["relPath"].str()), &relNorm, nullptr)) { valid = false; break; }
            item.relPath = relNorm;
            item.name = QFileInfo(relNorm).fileName();
            item.size = f["size"].asInt(-1);
            item.mtime = f["mtime"].asInt(0);
            item.totalChunks = static_cast<int>(f["totalChunks"].asInt(-1));
            item.sha256 = fromStd(f["sha256"].str());
            item.merkleRoot = fromStd(f["merkleRoot"].str());
            if (item.size < 0 || item.size > kMaxOfferTotalSize) { valid = false; break; }
            const int expectedChunks = item.size == 0 ? 0
                                                      : static_cast<int>((item.size + chunkSize - 1) / chunkSize);
            if (item.totalChunks != expectedChunks || item.totalChunks > kMaxChunksPerFile) { valid = false; break; }
            crypto::Sha256 shaTest{}, rootTest{};
            if (!parseSha(item.sha256, shaTest) || !parseSha(item.merkleRoot, rootTest)) { valid = false; break; }
            bool b64ok = false;
            const std::vector<uint8_t> raw = crypto::base64Decode(f["leaves"].str(), &b64ok);
            if (!b64ok || !nx::ds::MerkleTree::unpackLeaves(raw, static_cast<std::size_t>(item.totalChunks), item.leaves)) {
                valid = false;
                break;
            }
            // 用叶子重算 Merkle 根，确保与邀约声明一致（拒绝篡改/伪造的分块哈希集合）
            crypto::Sha256 actualRoot{};
            if (item.leaves.empty()) {
                actualRoot = crypto::sha256("", 0);
            } else {
                nx::ds::MerkleTree mt;
                mt.build(item.leaves);
                actualRoot = mt.root();
            }
            if (!crypto::constantTimeEquals(actualRoot.data(), rootTest.data(), 32)) { valid = false; break; }
            if (seenIds.contains(item.fileId) || seenPaths.contains(item.relPath)) { valid = false; break; }
            seenIds.insert(item.fileId);
            seenPaths.insert(item.relPath);
            totalSize += item.size;
            if (totalSize > kMaxOfferTotalSize) { valid = false; break; }
            po.items.append(item);
        }
    }
    if (!valid) {
        stats_.malformedOffers++;
        log(QStringLiteral("warn"), QStringLiteral("收到非法的文件邀约，已拒绝"));
        nx::json::Value e = nx::json::Value::object();
        e.set("code", "bad_offer");
        e.set("message", "文件邀约校验失败");
        conn->sendMessage(proto::MsgType::Error, e);
        return;
    }
    if (pendingOffers_.contains(po.transferId)) return; // 幂等：忽略重复邀约
    po.totalSize = totalSize;
    po.fileCount = static_cast<int>(po.items.size());
    pendingOffers_.insert(po.transferId, po);
    emit offerReceived(po.transferId);
    if (cfg_.autoAccept) respondOffer(po.transferId, true);
}

void TransferNode::respondOffer(const QString& transferId, bool accept) {
    if (!pendingOffers_.contains(transferId)) return;
    const PendingOffer po = pendingOffers_.take(transferId);
    network::PeerConnection* conn = connForPeer(po.peerId);
    if (!conn) {
        emit offerResolved(transferId, false);
        return;
    }
    if (!accept) {
        nx::json::Value resp = nx::json::Value::object();
        resp.set("transferId", toStd(transferId));
        resp.set("accepted", false);
        resp.set("reason", "rejected_by_user");
        conn->sendMessage(proto::MsgType::OfferResponse, resp);
        stats_.offersRejected++;
        emit offerResolved(transferId, false);
        return;
    }

    // 文件夹传输：按目录清单恢复目录结构（包含空目录），并校验路径安全
    if (po.isDir && pendingManifests_.contains(transferId)) {
        nx::ds::FileTree tree;
        std::string perr;
        if (!nx::ds::FileTree::deserialize(toStd(pendingManifests_.value(transferId)), tree, &perr)) {
            log(QStringLiteral("warn"), QStringLiteral("目录清单解析失败，已拒绝"));
            emit offerResolved(transferId, false);
            return;
        }
        QString rootName = fromStd(tree.root()->name);
        if (rootName.isEmpty() || rootName.contains(QLatin1Char('/')) || rootName == QStringLiteral("..")) {
            rootName = po.rootName.isEmpty() ? QStringLiteral("folder") : po.rootName;
        }
        QString dir, err;
        if (!ensureSafeDir(rootName, &dir, &err)) {
            log(QStringLiteral("warn"), QStringLiteral("创建目录失败: ") + err);
            emit offerResolved(transferId, false);
            return;
        }
        for (nx::ds::FileNode* d : tree.allDirs()) {
            if (d->relPath.empty()) continue;
            QString path, e2;
            if (!ensureSafeDir(rootName + QLatin1Char('/') + fromStd(d->relPath), &path, &e2)) {
                log(QStringLiteral("warn"), QStringLiteral("创建子目录失败: ") + e2);
                emit offerResolved(transferId, false);
                return;
            }
        }
    }

    // 创建接收任务；若本地已有断点记录则复用位图
    const QString now = QString(); // 占位（避免未使用变量警告）
    Q_UNUSED(now);
    nx::json::Value respFiles = nx::json::Value::array();
    QStringList readyIds;
    QList<QString> completedIds;

    for (const OfferItem& item : po.items) {
        Task t;
        t.taskId = makeTransferId();
        t.transferId = transferId;
        t.fileId = item.fileId;
        t.peerId = po.peerId;
        t.peerName = po.peerName;
        t.direction = Direction::Receive;
        t.fileName = item.name;
        t.relPath = item.relPath;
        t.size = item.size;
        t.mtime = item.mtime;
        t.chunkSize = qBound(kChunkSizeMin, po.chunkSize > 0 ? po.chunkSize : cfg_.chunkSize, kChunkSizeMax);
        t.totalChunks = item.totalChunks;
        t.chunkHashes = item.leaves;
        t.sha256 = item.sha256;
        t.merkleRoot = item.merkleRoot;
        t.createdAt = wallMs();
        t.updatedAt = t.createdAt;
        t.bitmap = nx::ds::Bitmap(static_cast<std::size_t>(t.totalChunks), false);
        t.tempPath = QDir(QDir(cfg_.acceptDir).filePath(QStringLiteral(".nxincoming")))
                         .filePath(item.fileId + QStringLiteral(".nxpart"));
        QDir().mkpath(QFileInfo(t.tempPath).absolutePath());

        bool haveResume = false;
        bool alreadyHave = false;

        // 1) 已有相同内容文件（去重检测）
        if (cfg_.skipDuplicates) {
            const auto existing = db_.findByHash(item.sha256);
            if (existing && QFile::exists(existing->path) &&
                QFileInfo(existing->path).size() == item.size) {
                alreadyHave = true;
                t.bitmap.setAll();
                t.localPath = existing->path;
                t.note = QStringLiteral("本地已存在相同文件，已跳过重复传输");
                stats_.duplicateSkipped++;
            }
        }
        // 2) 本地断点记录（应用重启后恢复）
        if (!alreadyHave) {
            const auto rec = db_.transferByFileId(item.fileId);
            if (rec && rec->direction == 1 && rec->sha256 == item.sha256 && rec->size == item.size &&
                rec->totalChunks == item.totalChunks && QFile::exists(rec->tempPath)) {
                nx::ds::Bitmap bm;
                if (nx::ds::Bitmap::fromBytes(std::vector<uint8_t>(rec->bitmap.constBegin(), rec->bitmap.constEnd()),
                                              static_cast<std::size_t>(t.totalChunks), bm)) {
                    t.bitmap = bm;
                    haveResume = true;
                }
            }
        }
        // 3) 创建 / 修正临时文件（预分配稀疏文件，按偏移随机写入）
        if (!alreadyHave) {
            QFile tmp(t.tempPath);
            if (!tmp.open(QIODevice::ReadWrite)) {
                log(QStringLiteral("error"), QStringLiteral("无法创建临时文件（磁盘空间不足或权限不足）"));
                recordHistory(t, TaskState::Failed);
                continue;
            }
            if (tmp.size() != t.size) {
                if (!tmp.resize(t.size)) {
                    log(QStringLiteral("error"), QStringLiteral("磁盘空间不足，无法预分配文件"));
                    tmp.close();
                    QFile::remove(t.tempPath);
                    recordHistory(t, TaskState::Failed);
                    continue;
                }
            }
            tmp.close();
            // 移除旧的同名任务记录，避免 fileId 冲突
            if (const auto old = db_.transferByFileId(item.fileId); old && old->taskId != t.taskId) {
                db_.removeTransfer(old->taskId);
            }
        }

        t.bytesDone = bytesFromBitmap(t, t.bitmap);
        const QString taskId = t.taskId;
        tasks_.insert(taskId, t);
        fileToTask_.insertOrAssign(toStd(t.fileId), toStd(taskId));
        transferTasks_[transferId].append(taskId);
        stats_.tasksCreated++;
        persistTask(tasks_[taskId]);

        nx::json::Value fo = nx::json::Value::object();
        fo.set("fileId", toStd(t.fileId));
        fo.set("bitmap", crypto::base64Encode(t.bitmap.toBytes()));
        respFiles.push(std::move(fo));

        if (alreadyHave) {
            completedIds.append(taskId);
        } else {
            readyIds.append(taskId);
            if (haveResume) {
                log(QStringLiteral("info"), QStringLiteral("发现未完成传输 %1，将从 %2 个已校验分块继续")
                                                .arg(t.fileName)
                                                .arg(t.bitmap.count()));
            }
        }
    }

    nx::json::Value resp = nx::json::Value::object();
    resp.set("transferId", toStd(transferId));
    resp.set("accepted", true);
    resp.set("files", std::move(respFiles));
    conn->sendMessage(proto::MsgType::OfferResponse, resp);
    emit offerResolved(transferId, true);

    // 已存在的重复文件：直接完成（接收端无需任何分块），并通知发送端结束任务
    for (const QString& id : completedIds) {
        auto it = tasks_.find(id);
        if (it == tasks_.end()) continue;
        const QString transferId2 = it->transferId;
        const QString fileId2 = it->fileId;
        const QString peerId2 = it->peerId;
        log(QStringLiteral("info"), QStringLiteral("重复文件已存在，跳过传输: %1").arg(it->fileName));
        sendToPeer(peerId2, proto::MsgType::FileComplete,
                   [&]() {
                       nx::json::Value v = nx::json::Value::object();
                       v.set("transferId", toStd(transferId2));
                       v.set("fileId", toStd(fileId2));
                       v.set("ok", true);
                       v.set("note", "对方已有相同文件，去重跳过");
                       return v;
                   }());
        completeTask(it.value());
    }
    // 空文件（0 个分块）：直接进入完整性校验与合并
    for (const QString& id : readyIds) {
        auto it = tasks_.find(id);
        if (it == tasks_.end()) continue;
        if (it->totalChunks == 0 && !it->writing) {
            it->writing = true;
            it->state = TaskState::Verifying;
            it->startedAt = wallMs();
            persistTask(it.value());
            startVerify(id);
        }
    }
    emitTasksChanged();
}

void TransferNode::handleOfferResponse(network::PeerConnection* conn, const nx::json::Value& body) {
    auto sit = peerSessions_.find(conn);
    if (sit == peerSessions_.end() || !sit->ready) return;
    const QString transferId = fromStd(body["transferId"].str());
    if (!offersOut_.contains(transferId)) return;
    const bool accepted = body["accepted"].asBool(false);
    const QStringList ids = offersOut_.value(transferId);

    if (!accepted) {
        const QString reason = fromStd(body["reason"].str());
        for (const QString& id : ids) {
            auto it = tasks_.find(id);
            if (it == tasks_.end() || it->direction != Direction::Send) continue;
            if (isTerminal(it->state)) continue;
            failTask(it.value(), QStringLiteral("对方拒绝接收") + (reason.isEmpty() ? QString() : QStringLiteral("：") + reason),
                     false);
        }
        stats_.offersRejected++;
        emit offerResolved(transferId, false);
        return;
    }

    // 解析接收端回报的位图（表示接收端已拥有的分块）
    QHash<QString, nx::ds::Bitmap> peerBitmaps;
    const nx::json::Value& files = body["files"];
    if (files.isArray()) {
        for (std::size_t i = 0; i < files.size(); ++i) {
            const QString fileId = fromStd(files[i]["fileId"].str());
            auto tit = fileToTask_.find(toStd(fileId));
            if (!tit) continue;
            auto it = tasks_.find(fromStd(*tit));
            if (it == tasks_.end() || it->direction != Direction::Send) continue;
            nx::ds::Bitmap bm;
            if (nx::ds::Bitmap::fromBase64(files[i]["bitmap"].str(), static_cast<std::size_t>(it->totalChunks), bm)) {
                peerBitmaps.insert(fileId, bm);
            }
        }
    }

    for (const QString& id : ids) {
        auto it = tasks_.find(id);
        if (it == tasks_.end() || it->direction != Direction::Send) continue;
        Task& t = it.value();
        if (isTerminal(t.state)) continue;
        if (peerBitmaps.contains(t.fileId)) {
            t.bitmap = peerBitmaps.value(t.fileId);
            t.bytesDone = bytesFromBitmap(t, t.bitmap);
        }
        t.offered = true;
        t.error.clear();
        if (t.bitmap.allSet()) {
            // 接收端已拥有全部数据（例如重复文件被跳过）
            t.state = TaskState::Verifying;
            persistTask(t);
        } else {
            enqueueSendTask(t);
        }
    }
    emitTasksChanged();
}

// ============================================================================
// 调度与发送
// ============================================================================

qint64 TransferNode::chunkLen(const Task& t, int index) const {
    if (index < 0 || index >= t.totalChunks) return 0;
    const qint64 offset = static_cast<qint64>(index) * t.chunkSize;
    return qMin<qint64>(t.chunkSize, t.size - offset);
}

qint64 TransferNode::bytesFromBitmap(const Task& t, const nx::ds::Bitmap& bm) const {
    qint64 total = 0;
    for (int i = 0; i < t.totalChunks; ++i) {
        if (bm.test(static_cast<std::size_t>(i))) total += chunkLen(t, i);
    }
    return total;
}

void TransferNode::enqueueSendTask(Task& t) {
    if (!pendingHeap_) return;
    if (inPendingHeap_.contains(t.taskId) || activeSendTasks_.contains(t.taskId) ||
        inReadyQueue_.contains(t.taskId)) {
        return;
    }
    t.state = TaskState::Queued;
    t.enqueuedAtMs = nowMs();
    t.scanCursor = 0;
    t.updatedAt = wallMs();
    PendingRef ref;
    ref.taskId = t.taskId;
    ref.basePriority = t.priority;
    ref.enqueuedAtMs = t.enqueuedAtMs;
    pendingHeap_->push(ref);
    inPendingHeap_.insert(t.taskId);
    persistTask(t);
    viz::live(viz::Cat::Sched, "enqueue", 0, -1, t.priority);
}

void TransferNode::removeFromScheduler(const QString& taskId) {
    if (pendingHeap_) {
        const int idx = pendingHeap_->indexIf([&taskId](const PendingRef& r) { return r.taskId == taskId; });
        if (idx >= 0) pendingHeap_->removeAt(static_cast<std::size_t>(idx));
    }
    inPendingHeap_.remove(taskId);
    inReadyQueue_.remove(taskId);
    activeSendTasks_.remove(taskId);
}

void TransferNode::dropTaskRuntime(const QString& taskId) {
    removeFromScheduler(taskId);
    closeTempFile(taskId);
    if (auto it = tasks_.find(taskId); it != tasks_.end()) {
        const QString fileId = it->fileId;
        const QString transferId = it->transferId;
        fileToTask_.remove(toStd(fileId));
        if (transferTasks_.contains(transferId)) {
            transferTasks_[transferId].removeAll(taskId);
            if (transferTasks_.value(transferId).isEmpty()) transferTasks_.remove(transferId);
        }
    }
}

void TransferNode::syncReadyQueue() {
    // 就绪队列（链式队列）与活动任务集合保持一致：等待分块发送循环处理
    readyQueue_.clear();
    inReadyQueue_.clear();
    for (const QString& id : activeSendTasks_) {
        readyQueue_.enqueue(id);
        inReadyQueue_.insert(id);
    }
}

void TransferNode::rebuildPendingHeap() {
    if (!pendingHeap_) return;
    nx::ds::ArrayList<PendingRef> items;
    for (const PendingRef& r : pendingHeap_->data()) items.pushBack(r);
    pendingHeap_->build(items);
}

bool TransferNode::rateAllows(qint64 bytes, qint64 now) {
    Q_UNUSED(now);
    if (cfg_.rateLimitBytesPerSec <= 0) return true;
    return tokenBucket_ >= static_cast<double>(bytes);
}

void TransferNode::consumeRate(qint64 bytes, qint64 now) {
    Q_UNUSED(now);
    if (cfg_.rateLimitBytesPerSec <= 0) return;
    tokenBucket_ = qMax(0.0, tokenBucket_ - static_cast<double>(bytes));
}

void TransferNode::dispatchTaskChunks(Task& t) {
    if (t.direction != Direction::Send || t.state != TaskState::Transferring) return;
    if (t.bitmap.allSet()) {
        maybeFinishSending(t.taskId);
        return;
    }
    network::PeerConnection* conn = connForPeer(t.peerId);
    if (!conn) return;
    QFile f(t.localPath);
    if (!f.open(QIODevice::ReadOnly)) {
        failTask(t, QStringLiteral("无法打开源文件: ") + QFileInfo(t.localPath).fileName());
        return;
    }
    const qint64 now = nowMs();
    const int window = qMax(1, cfg_.windowChunks);
    int dispatched = 0;
    while (static_cast<int>(t.inFlight.size()) < window) {
        // 寻找下一个未发送且不在途的分块（扫描游标 + 回绕，处理重传与乱序确认）
        int found = -1;
        for (int pass = 0; pass < 2 && found < 0; ++pass) {
            const int start = pass == 0 ? t.scanCursor : 0;
            for (int i = start; i < t.totalChunks; ++i) {
                if (!t.bitmap.test(static_cast<std::size_t>(i)) &&
                    !t.inFlight.contains(static_cast<quint32>(i))) {
                    found = i;
                    break;
                }
            }
            if (found >= 0) t.scanCursor = found + 1;
            if (t.scanCursor >= t.totalChunks) t.scanCursor = 0;
        }
        if (found < 0) break;
        const qint64 offset = static_cast<qint64>(found) * t.chunkSize;
        const qint64 len = chunkLen(t, found);
        if (len <= 0) {
            t.bitmap.set(static_cast<std::size_t>(found), true);
            continue;
        }
        if (!rateAllows(len, now)) break;
        if (!f.seek(offset)) {
            failTask(t, QStringLiteral("定位源文件失败"));
            return;
        }
        const QByteArray data = f.read(len);
        if (data.size() != len) {
            failTask(t, QStringLiteral("源文件读取不完整（内容已变化）"));
            return;
        }
        // 源文件变更检测：实际读取的分块哈希必须与邀约中的叶子哈希一致
        const crypto::Sha256 h = crypto::sha256(data.constData(), static_cast<std::size_t>(data.size()));
        if (static_cast<int>(t.chunkHashes.size()) != t.totalChunks ||
            !crypto::constantTimeEquals(h.data(), t.chunkHashes[static_cast<std::size_t>(found)].data(), 32)) {
            failTask(t, QStringLiteral("源文件内容在传输过程中发生变化，已取消以防新旧数据混合"));
            return;
        }
        proto::ChunkHeader hdr;
        proto::uuidToBytes(toStd(t.fileId), hdr.fileId);
        hdr.chunkIndex = static_cast<uint32_t>(found);
        hdr.offset = static_cast<uint64_t>(offset);
        hdr.dataLen = static_cast<uint32_t>(len);
        std::memcpy(hdr.sha256, h.data(), 32);
        conn->sendChunk(hdr, data);
        t.inFlight.insert(static_cast<quint32>(found), now);
        t.lastActivityMs = now;
        consumeRate(len, now);
        stats_.chunksSent++;
        stats_.bytesSent += static_cast<quint64>(len);
        ++dispatched;
    }
    if (dispatched > 0) emitTasksChanged();
}

void TransferNode::onChunkAcked(Task& t, quint32 index) {
    t.inFlight.remove(index);
    t.lastActivityMs = nowMs();
    if (index < static_cast<quint32>(t.totalChunks) && !t.bitmap.test(index)) {
        t.bitmap.set(index, true);
        t.bytesDone += chunkLen(t, static_cast<int>(index));
    }
}

void TransferNode::maybeFinishSending(const QString& taskId) {
    auto it = tasks_.find(taskId);
    if (it == tasks_.end()) return;
    Task& t = it.value();
    if (t.direction != Direction::Send || t.state != TaskState::Transferring) return;
    if (t.bitmap.allSet() && t.inFlight.isEmpty()) {
        t.state = TaskState::Verifying; // 等待接收端整文件校验结果
        t.updatedAt = wallMs();
        persistTask(t);
        emitTasksChanged();
    }
}

void TransferNode::updateSpeeds(qint64 now, double dtSec) {
    Q_UNUSED(dtSec);
    bool changed = false;
    for (auto it = tasks_.begin(); it != tasks_.end(); ++it) {
        Task& t = it.value();
        if (t.state != TaskState::Transferring) {
            if (t.speedBps != 0.0) {
                t.speedBps = 0.0;
                changed = true;
            }
            continue;
        }
        if (t.lastSampleMs == 0) {
            t.lastSampleMs = now;
            t.lastSampleBytes = t.bytesDone;
            continue;
        }
        const qint64 dt = now - t.lastSampleMs;
        if (dt >= 350) {
            const double speed = static_cast<double>(t.bytesDone - t.lastSampleBytes) * 1000.0 /
                                 static_cast<double>(dt);
            t.speedBps = qMax(0.0, speed);
            t.lastSampleMs = now;
            t.lastSampleBytes = t.bytesDone;
            changed = true;
        }
    }
    if (changed) emitTasksChanged();
}

void TransferNode::onSchedulerTick() {
    if (!running_) return;
    const qint64 now = nowMs();
    const double dt = qBound(0.0, static_cast<double>(now - lastSchedTickMs_) / 1000.0, 1.0);
    lastSchedTickMs_ = now;

    // 令牌桶限速补充
    if (cfg_.rateLimitBytesPerSec > 0) {
        const double rate = static_cast<double>(cfg_.rateLimitBytesPerSec);
        const double cap = qMax(rate * 0.5, static_cast<double>(cfg_.chunkSize) * 2.0);
        if (lastTokenMs_ == 0) {
            lastTokenMs_ = now;
            tokenBucket_ = cap;
        }
        const double dtSec = static_cast<double>(now - lastTokenMs_) / 1000.0;
        lastTokenMs_ = now;
        tokenBucket_ = qMin(cap, tokenBucket_ + rate * dtSec);
    } else {
        tokenBucket_ = 0.0;
        lastTokenMs_ = now;
    }

    // 1) 超时重传检测
    const QList<QString> activeIds = activeSendTasks_.values();
    for (const QString& id : activeIds) {
        auto it = tasks_.find(id);
        if (it == tasks_.end()) {
            activeSendTasks_.remove(id);
            continue;
        }
        Task& t = it.value();
        if (t.state != TaskState::Transferring) continue;
        QList<quint32> timedOut;
        for (auto fit = t.inFlight.constBegin(); fit != t.inFlight.constEnd(); ++fit) {
            if (now - fit.value() > cfg_.chunkTimeoutMs) timedOut.append(fit.key());
        }
        for (quint32 idx : timedOut) {
            t.inFlight.remove(idx);
            const int attempts = ++t.chunkAttempts[idx];
            stats_.chunkRetries++;
            if (attempts > cfg_.maxRetries) {
                failTask(t, QStringLiteral("分块 %1 确认超时，重试次数耗尽").arg(idx));
                break;
            }
            viz::live(viz::Cat::Sched, "retry", 0, static_cast<int>(idx), attempts);
        }
    }

    // 2) 老化重建优先队列 → 领取并发槽位（多任务并发 + 优先级调度）
    rebuildPendingHeap();
    while (static_cast<int>(activeSendTasks_.size()) < cfg_.maxConcurrentTasks && !pendingHeap_->empty()) {
        auto ref = pendingHeap_->pop();
        if (!ref) break;
        inPendingHeap_.remove(ref->taskId);
        auto it = tasks_.find(ref->taskId);
        if (it == tasks_.end()) continue;
        Task& t = it.value();
        if (t.direction != Direction::Send || t.state != TaskState::Queued) continue;
        if (!connForPeer(t.peerId)) {
            t.state = TaskState::Paused;
            t.error = QStringLiteral("设备未连接");
            persistTask(t);
            emitTasksChanged();
            continue;
        }
        activeSendTasks_.insert(t.taskId);
        if (t.inFlight.isEmpty()) t.scanCursor = 0;
        t.state = TaskState::Transferring;
        if (t.startedAt == 0) t.startedAt = wallMs();
        t.lastSampleMs = now;
        t.lastSampleBytes = t.bytesDone;
        t.lastActivityMs = now;
        t.updatedAt = wallMs();
        viz::live(viz::Cat::Sched, "start", 0, -1, t.priority, t.enqueuedAtMs);
        log(QStringLiteral("info"), QStringLiteral("开始发送 %1（优先级 %2）").arg(t.fileName).arg(t.priority));
    }
    syncReadyQueue();

    // 3) 遍历就绪队列，按滑动窗口派发分块
    readyQueue_.forEach([this](const QString& id, std::size_t) {
        auto it = tasks_.find(id);
        if (it == tasks_.end()) return;
        if (it->state == TaskState::Transferring) dispatchTaskChunks(it.value());
        else if (it->state == TaskState::Verifying) maybeFinishSending(id);
    });

    // 4) 速度统计
    updateSpeeds(now, dt);
}

// ============================================================================
// 分块确认 / 重传请求 / 完成通知
// ============================================================================

void TransferNode::handleChunkAck(network::PeerConnection* conn, const nx::json::Value& body) {
    auto sit = peerSessions_.find(conn);
    if (sit == peerSessions_.end() || !sit->ready) return;
    const QString fileId = fromStd(body["fileId"].str());
    auto fid = fileToTask_.find(toStd(fileId));
    if (!fid) return;
    auto it = tasks_.find(fromStd(*fid));
    if (it == tasks_.end()) return;
    Task& t = it.value();
    if (t.direction != Direction::Send || t.peerId != sit->deviceId || isTerminal(t.state)) return;
    const quint32 index = static_cast<quint32>(body["chunkIndex"].asInt(-1));
    const QString status = fromStd(body["status"].str());
    if (index >= static_cast<quint32>(t.totalChunks)) return;

    if (status == QStringLiteral("ok")) {
        onChunkAcked(t, index);
        if (t.bitmap.allSet()) maybeFinishSending(t.taskId);
        emitTasksChanged();
    } else {
        t.inFlight.remove(index);
        const int attempts = ++t.chunkAttempts[index];
        stats_.chunkRetries++;
        viz::live(viz::Cat::Sched, "retry", 0, static_cast<int>(index), attempts);
        if (attempts > cfg_.maxRetries) {
            failTask(t, QStringLiteral("分块 %1 处理失败（%2），重试次数耗尽").arg(index).arg(status));
        } else {
            log(QStringLiteral("warn"), QStringLiteral("分块 %1 被拒绝（%2），将重传（第 %3 次）")
                                            .arg(index).arg(status).arg(attempts));
        }
    }
}

void TransferNode::handleRequestChunks(network::PeerConnection* conn, const nx::json::Value& body) {
    auto sit = peerSessions_.find(conn);
    if (sit == peerSessions_.end() || !sit->ready) return;
    const QString fileId = fromStd(body["fileId"].str());
    auto fid = fileToTask_.find(toStd(fileId));
    if (!fid) return;
    auto it = tasks_.find(fromStd(*fid));
    if (it == tasks_.end()) return;
    Task& t = it.value();
    if (t.direction != Direction::Send || t.peerId != sit->deviceId) return;
    const nx::json::Value& indices = body["indices"];
    if (!indices.isArray() || indices.size() > 100000) return;
    for (std::size_t i = 0; i < indices.size(); ++i) {
        const int idx = static_cast<int>(indices[i].asInt(-1));
        if (idx < 0 || idx >= t.totalChunks) continue;
        if (t.bitmap.test(static_cast<std::size_t>(idx))) {
            t.bitmap.set(static_cast<std::size_t>(idx), false);
            t.bytesDone = qMax<qint64>(0, t.bytesDone - chunkLen(t, idx));
        }
        t.inFlight.remove(static_cast<quint32>(idx));
        t.chunkAttempts.remove(static_cast<quint32>(idx));
    }
    t.error.clear();
    if (isTerminal(t.state)) return;
    if (t.state == TaskState::Verifying) {
        t.state = TaskState::Transferring;
    }
    if (!activeSendTasks_.contains(t.taskId)) enqueueSendTask(t);
    emitTasksChanged();
}

void TransferNode::handleFileComplete(network::PeerConnection* conn, const nx::json::Value& body) {
    auto sit = peerSessions_.find(conn);
    if (sit == peerSessions_.end() || !sit->ready) return;
    const QString fileId = fromStd(body["fileId"].str());
    auto fid = fileToTask_.find(toStd(fileId));
    if (!fid) {
        // 接收端完成的通知：在发送端找任务
        return;
    }
    auto it = tasks_.find(fromStd(*fid));
    if (it == tasks_.end()) return;
    Task& t = it.value();
    if (t.direction != Direction::Send || t.peerId != sit->deviceId || isTerminal(t.state)) return;
    const bool ok = body["ok"].asBool(false);
    if (ok) {
        t.note = fromStd(body["note"].str());
        completeTask(t);
    } else {
        const QString err = fromStd(body["error"].str());
        failTask(t, err.isEmpty() ? QStringLiteral("接收方校验失败") : err, false);
    }
}

// ============================================================================
// 接收分块 / 校验 / 最终合并
// ============================================================================

QFile* TransferNode::tempFileFor(Task& t) {
    auto it = openTempFiles_.find(t.taskId);
    if (it != openTempFiles_.end() && it.value() && it.value()->isOpen()) return it.value();
    auto* f = new QFile(t.tempPath);
    if (!f->open(QIODevice::ReadWrite)) {
        delete f;
        return nullptr;
    }
    openTempFiles_.insert(t.taskId, f);
    return f;
}

void TransferNode::closeTempFile(const QString& taskId) {
    QFile* f = openTempFiles_.take(taskId);
    if (f) {
        f->flush();
        f->close();
        delete f;
    }
}

void TransferNode::handleChunkData(const QString& peerId, const proto::ChunkHeader& header,
                                   const QByteArray& data) {
    const QString fileId = fromStd(proto::bytesToUuid(header.fileId));
    auto fid = fileToTask_.find(toStd(fileId));
    if (!fid) {
        // 不存在对应接收任务：通知对端停止发送该文件
        nx::json::Value ack = nx::json::Value::object();
        ack.set("fileId", toStd(fileId));
        ack.set("chunkIndex", static_cast<int64_t>(header.chunkIndex));
        ack.set("status", "unknown_file");
        sendToPeer(peerId, proto::MsgType::ChunkAck, ack);
        return;
    }
    auto it = tasks_.find(fromStd(*fid));
    if (it == tasks_.end()) return;
    Task& t = it.value();
    if (t.direction != Direction::Receive || t.peerId != peerId || isTerminal(t.state)) return;

    const auto sendAck = [&](const char* status) {
        nx::json::Value ack = nx::json::Value::object();
        ack.set("fileId", toStd(t.fileId));
        ack.set("chunkIndex", static_cast<int64_t>(header.chunkIndex));
        ack.set("status", status);
        sendToPeer(peerId, proto::MsgType::ChunkAck, ack);
    };

    if (t.state == TaskState::Paused || t.state == TaskState::Verifying || t.writing) {
        // 暂停/校验中：不确认，待恢复后由发送端重传
        return;
    }
    const int idx = static_cast<int>(header.chunkIndex);
    if (idx < 0 || idx >= t.totalChunks || idx >= static_cast<int>(t.chunkHashes.size())) {
        sendAck("bad_request");
        return;
    }
    const qint64 expectOffset = static_cast<qint64>(idx) * t.chunkSize;
    const qint64 expectLen = chunkLen(t, idx);
    if (static_cast<qint64>(header.offset) != expectOffset || data.size() != expectLen) {
        sendAck("bad_request");
        return;
    }
    const crypto::Sha256 h = crypto::sha256(data.constData(), static_cast<std::size_t>(data.size()));
    if (!crypto::constantTimeEquals(h.data(), t.chunkHashes[static_cast<std::size_t>(idx)].data(), 32)) {
        sendAck("hash_mismatch");
        return;
    }
    if (!t.bitmap.test(static_cast<std::size_t>(idx))) {
        QFile* f = tempFileFor(t);
        if (!f || !f->seek(expectOffset) || f->write(data) != data.size()) {
            sendAck("io_error");
            return;
        }
        t.bitmap.set(static_cast<std::size_t>(idx), true);
        t.bytesDone += expectLen;
        stats_.chunksReceived++;
        stats_.bytesReceived += static_cast<quint64>(expectLen);
    }
    if (t.state == TaskState::Queued || t.state == TaskState::Paused) {
        t.state = TaskState::Transferring;
        if (t.startedAt == 0) t.startedAt = wallMs();
        t.lastSampleMs = nowMs();
        t.lastSampleBytes = t.bytesDone;
    }
    sendAck("ok");

    if (t.bitmap.allSet() && !t.writing) {
        t.writing = true;
        t.state = TaskState::Verifying;
        t.updatedAt = wallMs();
        persistTask(t);
        startVerify(t.taskId);
        emitTasksChanged();
    } else {
        emitTasksChanged();
    }
}

void TransferNode::startVerify(const QString& taskId) {
    auto it = tasks_.find(taskId);
    if (it == tasks_.end()) return;
    const Task& t = it.value();
    closeTempFile(taskId);
    const QString tempPath = t.tempPath;
    const qint64 size = t.size;
    const int chunkSize = t.chunkSize;
    const QString sha = t.sha256;
    const std::vector<crypto::Sha256> leaves = t.chunkHashes;

    auto* watcher = new QFutureWatcher<VerifyResult>(this);
    connect(watcher, &QFutureWatcher<VerifyResult>::finished, this, [this, taskId, watcher]() {
        const VerifyResult res = watcher->result();
        watcher->deleteLater();
        auto tit = tasks_.find(taskId);
        if (tit == tasks_.end()) return;
        Task& t = tit.value();
        t.writing = false;
        if (isTerminal(t.state)) return;

        if (res.ok) {
            const QString transferId = t.transferId;
            const QString fileId = t.fileId;
            const QString peerId = t.peerId;
            const QString finalName = QFileInfo(t.localPath).fileName();
            const QString note = t.note;
            if (!finalizeFile(t)) {
                const QString reason = t.error.isEmpty() ? QStringLiteral("无法写入目标文件") : t.error;
                failTask(t, reason, false);
                nx::json::Value done = nx::json::Value::object();
                done.set("transferId", toStd(transferId));
                done.set("fileId", toStd(fileId));
                done.set("ok", false);
                done.set("error", toStd(reason));
                sendToPeer(peerId, proto::MsgType::FileComplete, done);
                return;
            }
            nx::json::Value done = nx::json::Value::object();
            done.set("transferId", toStd(transferId));
            done.set("fileId", toStd(fileId));
            done.set("ok", true);
            done.set("name", toStd(QFileInfo(t.localPath).fileName()));
            done.set("note", toStd(note));
            sendToPeer(peerId, proto::MsgType::FileComplete, done);
            completeTask(t);
            return;
        }
        // 校验失败：定位损坏分块并请求重传（最多 3 轮）
        if (!res.badChunks.isEmpty() && t.verifyFailures < 3) {
            t.verifyFailures++;
            nx::json::Value indices = nx::json::Value::array();
            for (quint32 idx : res.badChunks) {
                if (idx < static_cast<quint32>(t.totalChunks) && t.bitmap.test(idx)) {
                    t.bitmap.set(idx, false);
                    t.bytesDone = qMax<qint64>(0, t.bytesDone - chunkLen(t, static_cast<int>(idx)));
                }
                indices.push(static_cast<int64_t>(idx));
            }
            stats_.chunkRetries += static_cast<quint64>(res.badChunks.size());
            t.state = TaskState::Transferring;
            t.error = QStringLiteral("检测到 %1 个损坏分块，正在请求重传").arg(res.badChunks.size());
            persistTask(t);
            nx::json::Value req = nx::json::Value::object();
            req.set("transferId", toStd(t.transferId));
            req.set("fileId", toStd(t.fileId));
            req.set("indices", std::move(indices));
            sendToPeer(t.peerId, proto::MsgType::RequestChunks, req);
            log(QStringLiteral("warn"), QStringLiteral("文件 %1 校验失败，已定位 %2 个损坏分块并请求重传")
                                            .arg(t.fileName)
                                            .arg(res.badChunks.size()));
            emitTasksChanged();
            return;
        }
        const QString reason = res.error.isEmpty() ? QStringLiteral("完整性校验失败") : res.error;
        const QString transferId = t.transferId;
        const QString fileId = t.fileId;
        const QString peerId = t.peerId;
        failTask(t, reason, false);
        nx::json::Value done = nx::json::Value::object();
        done.set("transferId", toStd(transferId));
        done.set("fileId", toStd(fileId));
        done.set("ok", false);
        done.set("error", toStd(reason));
        sendToPeer(peerId, proto::MsgType::FileComplete, done);
    });

    watcher->setFuture(QtConcurrent::run([tempPath, size, chunkSize, sha, leaves]() -> VerifyResult {
        return verifyAssembledFile(tempPath, size, chunkSize, sha, leaves);
    }));
}

bool TransferNode::ensureSafeDir(const QString& relDir, QString* outDir, QString* error) const {
    const QString base = QFileInfo(cfg_.acceptDir).canonicalFilePath().isEmpty()
                             ? QDir(cfg_.acceptDir).absolutePath()
                             : QFileInfo(cfg_.acceptDir).canonicalFilePath();
    if (relDir.trimmed().isEmpty() || relDir == QStringLiteral(".")) {
        if (outDir) *outDir = base;
        return true;
    }
    const QString clean = QDir::cleanPath(relDir);
    if (QDir::isAbsolutePath(relDir) || clean.startsWith(QStringLiteral("..")) ||
        clean.contains(QStringLiteral("/../")) || clean == QStringLiteral("..")) {
        if (error) *error = QStringLiteral("非法目标路径");
        return false;
    }
    QString cur = base;
    const QStringList parts = clean.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString& part : parts) {
        if (part == QStringLiteral(".") || part == QStringLiteral("..") || part.contains(QLatin1Char(':')) ||
            part.isEmpty()) {
            if (error) *error = QStringLiteral("非法路径段");
            return false;
        }
        cur = cur + QLatin1Char('/') + part;
        const QFileInfo fi(cur);
        if (fi.exists()) {
            if (fi.isSymLink()) {
                if (error) *error = QStringLiteral("目标路径包含符号链接，已拒绝写入");
                return false;
            }
            if (!fi.isDir()) {
                if (error) *error = QStringLiteral("目标路径存在同名文件");
                return false;
            }
        } else if (!QDir().mkdir(cur)) {
            if (error) *error = QStringLiteral("无法创建目录");
            return false;
        }
    }
    if (!cur.startsWith(base)) {
        if (error) *error = QStringLiteral("非法目标路径");
        return false;
    }
    if (outDir) *outDir = cur;
    return true;
}

QString TransferNode::resolveFinalPath(const QString& relPath, const QString& baseDir, bool* ok) const {
    if (ok) *ok = false;
    QString norm;
    if (!sanitizeRelPath(relPath, &norm, nullptr)) return {};
    const QString dirPart = QFileInfo(norm).path();
    const QString baseName = QFileInfo(norm).fileName();
    QString targetDir = baseDir;
    if (!dirPart.isEmpty() && dirPart != QStringLiteral(".")) {
        targetDir = baseDir + QLatin1Char('/') + dirPart;
    }
    const QFileInfo fi(baseName);
    const QString stem = fi.completeBaseName();
    const QString suffix = fi.suffix();
    QString candidate = targetDir + QLatin1Char('/') + baseName;
    int n = 0;
    while (QFileInfo::exists(candidate) || QFileInfo(candidate).isSymLink()) {
        ++n;
        if (n > 9999) return {};
        const QString altName = suffix.isEmpty() ? QStringLiteral("%1 (%2)").arg(stem).arg(n)
                                                 : QStringLiteral("%1 (%2).%3").arg(stem).arg(n).arg(suffix);
        candidate = targetDir + QLatin1Char('/') + altName;
    }
    if (ok) *ok = true;
    return candidate;
}

bool TransferNode::finalizeFile(Task& t) {
    closeTempFile(t.taskId);
    const QString relDir = QFileInfo(t.relPath).path();
    QString dir, err;
    if (!ensureSafeDir(relDir == QStringLiteral(".") ? QString() : relDir, &dir, &err)) {
        t.error = err;
        return false;
    }
    // 临时文件必须是普通文件（不允许被替换为符号链接）
    const QFileInfo tmpInfo(t.tempPath);
    if (!tmpInfo.exists() || tmpInfo.isSymLink() || !tmpInfo.isFile()) {
        t.error = QStringLiteral("临时文件缺失或被篡改");
        return false;
    }
    bool ok = false;
    QString target = resolveFinalPath(t.relPath, cfg_.acceptDir, &ok);
    if (!ok || target.isEmpty()) {
        t.error = QStringLiteral("非法目标路径");
        return false;
    }
    if (!QFile::rename(t.tempPath, target)) {
        // 名称竞争：重新解析可用名称后重试
        QString alt = resolveFinalPath(QFileInfo(t.relPath).fileName(), dir, &ok);
        if (!ok || alt.isEmpty() || !QFile::rename(t.tempPath, alt)) {
            t.error = QStringLiteral("无法将临时文件合并到目标位置");
            return false;
        }
        target = alt;
        (void)dir;
    }
    t.localPath = target;
    lastReceiveDir_ = QFileInfo(target).absolutePath();
    storage::FileIndexRecord fi;
    fi.sha256 = t.sha256;
    fi.path = target;
    fi.name = QFileInfo(target).fileName();
    fi.size = t.size;
    fi.updatedAt = wallMs();
    db_.indexFile(fi);
    return true;
}

// ============================================================================
// 任务收尾
// ============================================================================

void TransferNode::persistTask(const Task& t) {
    if (!db_.isOpen()) return;
    storage::TransferRecord r;
    r.taskId = t.taskId;
    r.direction = static_cast<int>(t.direction);
    r.peerId = t.peerId;
    r.peerName = t.peerName;
    r.transferId = t.transferId;
    r.fileId = t.fileId;
    r.fileName = t.fileName;
    r.relPath = t.relPath;
    r.localPath = t.localPath;
    r.tempPath = t.tempPath;
    r.size = t.size;
    r.mtime = t.mtime;
    r.chunkSize = t.chunkSize;
    r.totalChunks = t.totalChunks;
    const std::vector<uint8_t> bytes = t.bitmap.toBytes();
    r.bitmap = QByteArray(reinterpret_cast<const char*>(bytes.data()), static_cast<int>(bytes.size()));
    r.state = static_cast<int>(t.state);
    r.priority = t.priority;
    r.bytesDone = t.bytesDone;
    r.createdAt = t.createdAt;
    r.updatedAt = wallMs();
    r.sha256 = t.sha256;
    r.merkleRoot = t.merkleRoot;
    const std::vector<uint8_t> packed = nx::ds::MerkleTree::packLeaves(t.chunkHashes);
    r.chunkHashes = QByteArray(reinterpret_cast<const char*>(packed.data()), static_cast<int>(packed.size()));
    r.error = t.error;
    db_.saveTransfer(r);
}

void TransferNode::recordHistory(const Task& t, TaskState status) {
    storage::HistoryRecord rec;
    rec.taskId = t.taskId;
    rec.direction = static_cast<int>(t.direction);
    rec.peerId = t.peerId;
    rec.peerName = t.peerName;
    rec.fileName = t.fileName;
    rec.relPath = t.relPath;
    rec.localPath = t.localPath;
    rec.size = t.size;
    rec.sha256 = t.sha256;
    rec.status = static_cast<int>(status);
    rec.priority = t.priority;
    rec.startedAt = t.startedAt > 0 ? t.startedAt : t.createdAt;
    rec.finishedAt = t.finishedAt > 0 ? t.finishedAt : wallMs();
    rec.durationMs = qMax<qint64>(0, rec.finishedAt - rec.startedAt);
    rec.avgSpeed = rec.durationMs > 0 ? static_cast<double>(t.size) * 1000.0 / static_cast<double>(rec.durationMs) : 0.0;
    rec.error = t.error;
    rec.id = db_.addHistory(rec);
    historyList_.pushFront(rec);
    while (historyList_.size() > 1000) {
        while (historyList_.size() > 1000) {
            const std::size_t n = historyList_.size();
            historyList_.removeAt(n - 1);
        }
    }
    emit historyChanged();
}

TaskInfo TransferNode::toInfo(const Task& t) const {
    TaskInfo i;
    i.taskId = t.taskId;
    i.transferId = t.transferId;
    i.fileId = t.fileId;
    i.peerId = t.peerId;
    i.peerName = t.peerName;
    i.direction = static_cast<int>(t.direction);
    i.fileName = t.fileName;
    i.relPath = t.relPath;
    i.localPath = t.localPath;
    i.size = t.size;
    i.chunkSize = t.chunkSize;
    i.totalChunks = t.totalChunks;
    i.chunksDone = static_cast<int>(t.bitmap.count());
    i.state = static_cast<int>(t.state);
    i.stateName = taskStateName(t.state);
    i.priority = t.priority;
    i.bytesDone = t.bytesDone;
    i.speedBps = t.speedBps;
    if (t.speedBps > 1.0 && t.size > t.bytesDone) {
        i.etaSeconds = static_cast<double>(t.size - t.bytesDone) / t.speedBps;
    }
    i.error = t.error;
    i.note = t.note;
    i.createdAt = t.createdAt;
    i.finishedAt = t.finishedAt;
    i.resumable = (t.state == TaskState::Paused);
    return i;
}

QList<TaskInfo> TransferNode::tasks() const {
    QList<TaskInfo> out;
    for (auto it = tasks_.constBegin(); it != tasks_.constEnd(); ++it) out.append(toInfo(it.value()));
    std::sort(out.begin(), out.end(), [](const TaskInfo& a, const TaskInfo& b) {
        if (a.direction != b.direction) return a.direction < b.direction;
        return a.createdAt < b.createdAt;
    });
    return out;
}

std::optional<TaskInfo> TransferNode::task(const QString& taskId) const {
    auto it = tasks_.constFind(taskId);
    if (it == tasks_.constEnd()) return std::nullopt;
    return toInfo(it.value());
}

std::optional<nx::ds::Bitmap> TransferNode::taskBitmap(const QString& taskId) const {
    auto it = tasks_.constFind(taskId);
    if (it == tasks_.constEnd()) return std::nullopt;
    return it.value().bitmap;
}

QList<storage::HistoryRecord> TransferNode::history(int limit) const {
    QList<storage::HistoryRecord> out;
    historyList_.forEach([&](const storage::HistoryRecord& r, std::size_t) {
        if (limit <= 0 || out.size() < limit) out.append(r);
    });
    return out;
}

void TransferNode::completeTask(Task& t) {
    if (isTerminal(t.state)) return;
    t.state = TaskState::Completed;
    t.finishedAt = wallMs();
    t.speedBps = 0.0;
    t.bytesDone = t.size;
    t.error.clear();
    stats_.tasksCompleted++;
    const QString taskId = t.taskId;
    const QString name = t.fileName;
    const QString note = t.note;
    const QString peerId = t.peerId;
    const qint64 size = t.size;
    const qint64 startedAt = t.startedAt;
    const qint64 finishedAt = t.finishedAt;
    recordHistory(t, TaskState::Completed);
    db_.removeTransfer(taskId);
    dropTaskRuntime(taskId);
    // 估算对端带宽（用于拓扑权重）
    if (startedAt > 0) {
        const qint64 dur = qMax<qint64>(1, finishedAt - startedAt);
        const double mbps = static_cast<double>(size) * 1000.0 / static_cast<double>(dur) * 8.0 / 1e6;
        if (DeviceEntry* e = deviceMap_.find(toStd(peerId))) {
            if (mbps > e->record.bandwidthMbps) e->record.bandwidthMbps = mbps;
        }
    }
    tasks_.remove(taskId);
    syncReadyQueue();
    emit taskNotification(taskId, QStringLiteral("传输完成"),
                          name + (note.isEmpty() ? QString() : QStringLiteral("（") + note + QStringLiteral("）")));
    log(QStringLiteral("info"), QStringLiteral("传输完成: %1").arg(name));
    emitTasksChanged();
}

void TransferNode::failTask(Task& t, const QString& error, bool notifyPeer, const QString& cancelReason) {
    if (isTerminal(t.state)) return;
    t.state = TaskState::Failed;
    t.error = error;
    t.finishedAt = wallMs();
    t.speedBps = 0.0;
    stats_.tasksFailed++;
    const QString taskId = t.taskId;
    const QString name = t.fileName;
    const QString transferId = t.transferId;
    const QString fileId = t.fileId;
    const QString peerId = t.peerId;
    const Direction dir = t.direction;
    const QString tempPath = t.tempPath;
    recordHistory(t, TaskState::Failed);
    db_.removeTransfer(taskId);
    dropTaskRuntime(taskId);
    if (dir == Direction::Receive && !tempPath.isEmpty()) QFile::remove(tempPath);
    tasks_.remove(taskId);
    syncReadyQueue();
    if (notifyPeer && !fileId.isEmpty()) {
        nx::json::Value b = nx::json::Value::object();
        b.set("transferId", toStd(transferId));
        b.set("fileId", toStd(fileId));
        b.set("reason", toStd(cancelReason.isEmpty() ? error : cancelReason));
        sendToPeer(peerId, proto::MsgType::Cancel, b);
    }
    emit taskNotification(taskId, QStringLiteral("传输失败"), name + QStringLiteral("：") + error);
    log(QStringLiteral("warn"), QStringLiteral("传输失败: %1 - %2").arg(name, error));
    emitTasksChanged();
}

void TransferNode::handleTextMessage(network::PeerConnection* conn, const nx::json::Value& body) {
    auto sit = peerSessions_.find(conn);
    if (sit == peerSessions_.end() || !sit->ready) return;
    const QString text = fromStd(body["text"].str());
    const QString requestId = fromStd(body["requestId"].str());
    if (text.isEmpty() || text.size() > kMaxTextLength || requestId.isEmpty()) return;
    PendingText pt;
    pt.requestId = requestId;
    pt.peerId = sit->deviceId;
    pt.peerName = sit->name;
    pt.text = text;
    pt.receivedAt = wallMs();
    pendingTexts_.insert(requestId, pt);
    emit textReceived(requestId);
    if (cfg_.acceptText) respondText(requestId, true);
}

void TransferNode::respondText(const QString& requestId, bool accept) {
    if (!pendingTexts_.contains(requestId)) return;
    const PendingText pt = pendingTexts_.take(requestId);
    if (!accept) return;
    storage::TextRecord rec;
    rec.text = pt.text;
    rec.peerId = pt.peerId;
    rec.peerName = pt.peerName;
    rec.direction = 1;
    rec.createdAt = wallMs();
    db_.addText(rec);
    emit textsChanged();
    log(QStringLiteral("info"), QStringLiteral("已接收来自 %1 的文本（%2 字符）").arg(pt.peerName).arg(pt.text.size()));
}

void TransferNode::handleError(network::PeerConnection* conn, const nx::json::Value& body) {
    log(QStringLiteral("warn"), QStringLiteral("对端报告错误: %1 %2").arg(fromStd(body["code"].str()),
                                                                         fromStd(body["message"].str())));
    Q_UNUSED(conn);
}

// ============================================================================
// 暂停 / 恢复 / 取消 / 优先级
// ============================================================================

bool TransferNode::pauseTask(const QString& taskId) {
    auto it = tasks_.find(taskId);
    if (it == tasks_.end()) return false;
    Task& t = it.value();
    if (isTerminal(t.state) || t.state == TaskState::Paused) return false;
    t.state = TaskState::Paused;
    t.speedBps = 0.0;
    t.error.clear();
    t.inFlight.clear();
    t.resuming = false;
    removeFromScheduler(taskId);
    persistTask(t);
    nx::json::Value b = nx::json::Value::object();
    b.set("transferId", toStd(t.transferId));
    b.set("fileId", toStd(t.fileId));
    sendToPeer(t.peerId, proto::MsgType::Pause, b);
    syncReadyQueue();
    log(QStringLiteral("info"), QStringLiteral("已暂停: %1").arg(t.fileName));
    emitTasksChanged();
    return true;
}

bool TransferNode::resumeTask(const QString& taskId) {
    auto it = tasks_.find(taskId);
    if (it == tasks_.end()) return false;
    Task& t = it.value();
    if (t.state != TaskState::Paused) return false;
    if (!isOnline(t.peerId)) {
        t.error = QStringLiteral("设备未连接，无法恢复");
        emitTasksChanged();
        return false;
    }
    t.error.clear();
    if (t.direction == Direction::Send) {
        if (!sourceUnchanged(t)) {
            QString why;
            sourceUnchanged(t, &why);
            failTask(t, why.isEmpty() ? QStringLiteral("源文件已变化，无法续传") : why, true, "source_changed");
            return true;
        }
        if (!t.prepared) {
            t.state = TaskState::Preparing;
            persistTask(t);
            emitTasksChanged();
            startPreparation(taskId);
            return true;
        }
        if (!t.offered) {
            t.state = TaskState::WaitingAccept;
            persistTask(t);
            sendOffer(t.transferId);
            return true;
        }
        queryResume(t);
        return true;
    }
    // 接收任务：向发送端查询续传状态并请求继续
    queryResume(t);
    return true;
}

bool TransferNode::cancelTask(const QString& taskId) {
    auto it = tasks_.find(taskId);
    if (it == tasks_.end()) return false;
    Task& t = it.value();
    if (isTerminal(t.state)) return false;
    const QString transferId = t.transferId;
    const QString fileId = t.fileId;
    const QString peerId = t.peerId;
    const QString name = t.fileName;
    const Direction dir = t.direction;
    const QString tempPath = t.tempPath;
    bool wasActive = !isTerminal(t.state);
    t.state = TaskState::Cancelled;
    t.error = QStringLiteral("用户取消");
    t.finishedAt = wallMs();
    t.speedBps = 0.0;
    recordHistory(t, TaskState::Cancelled);
    db_.removeTransfer(taskId);
    dropTaskRuntime(taskId);
    if (dir == Direction::Receive && !tempPath.isEmpty()) QFile::remove(tempPath);
    tasks_.remove(taskId);
    syncReadyQueue();
    if (wasActive) {
        nx::json::Value b = nx::json::Value::object();
        b.set("transferId", toStd(transferId));
        b.set("fileId", toStd(fileId));
        b.set("reason", "cancelled_by_user");
        sendToPeer(peerId, proto::MsgType::Cancel, b);
    }
    log(QStringLiteral("info"), QStringLiteral("已取消: %1").arg(name));
    emitTasksChanged();
    return true;
}

bool TransferNode::setTaskPriority(const QString& taskId, int priority) {
    auto it = tasks_.find(taskId);
    if (it == tasks_.end()) return false;
    Task& t = it.value();
    if (isTerminal(t.state)) return false;
    t.priority = qBound(0, priority, 3);
    persistTask(t);
    if (pendingHeap_) {
        const int idx = pendingHeap_->indexIf([&taskId](const PendingRef& r) { return r.taskId == taskId; });
        if (idx >= 0) {
            PendingRef ref;
            ref.taskId = taskId;
            ref.basePriority = t.priority;
            ref.enqueuedAtMs = t.enqueuedAtMs;
            pendingHeap_->updateAt(static_cast<std::size_t>(idx), ref);
            viz::live(viz::Cat::Sched, "priority", 0, -1, t.priority);
        }
    }
    emitTasksChanged();
    return true;
}

void TransferNode::handlePause(const nx::json::Value& body) {
    const QString fileId = fromStd(body["fileId"].str());
    const QString transferId = fromStd(body["transferId"].str());
    bool changed = false;
    for (auto it = tasks_.begin(); it != tasks_.end(); ++it) {
        Task& t = it.value();
        if (isTerminal(t.state) || t.state == TaskState::Paused) continue;
        if ((!fileId.isEmpty() && t.fileId == fileId) || (fileId.isEmpty() && t.transferId == transferId)) {
            t.state = TaskState::Paused;
            t.speedBps = 0.0;
            t.inFlight.clear();
            t.resuming = false;
            removeFromScheduler(t.taskId);
            persistTask(t);
            changed = true;
        }
    }
    if (changed) {
        syncReadyQueue();
        log(QStringLiteral("info"), QStringLiteral("对端请求暂停传输"));
        emitTasksChanged();
    }
}

void TransferNode::handleResume(const nx::json::Value& body) {
    const QString fileId = fromStd(body["fileId"].str());
    const QString transferId = fromStd(body["transferId"].str());
    QStringList ids;
    for (auto it = tasks_.constBegin(); it != tasks_.constEnd(); ++it) {
        const Task& t = it.value();
        if (t.state != TaskState::Paused) continue;
        if (!((!fileId.isEmpty() && t.fileId == fileId) || (fileId.isEmpty() && t.transferId == transferId))) continue;
        ids.append(t.taskId);
    }
    for (const QString& id : ids) {
        auto it = tasks_.find(id);
        if (it == tasks_.end()) continue;
        Task& t = it.value();
        if (t.state != TaskState::Paused) continue;
        t.error.clear();
        if (t.direction == Direction::Send) {
            if (!sourceUnchanged(t)) {
                QString why;
                sourceUnchanged(t, &why);
                failTask(t, why.isEmpty() ? QStringLiteral("源文件已变化，无法续传") : why, true, "source_changed");
            } else {
                enqueueSendTask(t);
            }
        } else {
            t.state = TaskState::Transferring;
        }
    }
    log(QStringLiteral("info"), QStringLiteral("对端请求恢复传输"));
    emitTasksChanged();
}

void TransferNode::handleCancel(const nx::json::Value& body) {
    const QString fileId = fromStd(body["fileId"].str());
    const QString transferId = fromStd(body["transferId"].str());
    const QString reason = fromStd(body["reason"].str());
    QStringList toCancel;
    for (auto it = tasks_.constBegin(); it != tasks_.constEnd(); ++it) {
        const Task& t = it.value();
        if (isTerminal(t.state)) continue;
        if ((!fileId.isEmpty() && t.fileId == fileId) || (fileId.isEmpty() && t.transferId == transferId)) {
            toCancel.append(t.taskId);
        }
    }
    for (const QString& id : toCancel) {
        auto it = tasks_.find(id);
        if (it == tasks_.end()) continue;
        Task& t = it.value();
        const QString name = t.fileName;
        const Direction dir = t.direction;
        const QString tempPath = t.tempPath;
        t.state = TaskState::Cancelled;
        t.error = reason.isEmpty() ? QStringLiteral("对端取消") : QStringLiteral("对端取消：") + reason;
        t.finishedAt = wallMs();
        t.speedBps = 0.0;
        recordHistory(t, TaskState::Cancelled);
        db_.removeTransfer(id);
        dropTaskRuntime(id);
        if (dir == Direction::Receive && !tempPath.isEmpty()) QFile::remove(tempPath);
        tasks_.remove(id);
        log(QStringLiteral("info"), QStringLiteral("对端已取消传输: %1").arg(name));
    }
    syncReadyQueue();
    emitTasksChanged();
}

// ============================================================================
// 断点续传
// ============================================================================

bool TransferNode::sourceUnchanged(const Task& t, QString* why) const {
    const QFileInfo fi(t.localPath);
    if (!fi.exists() || !fi.isFile()) {
        if (why) *why = QStringLiteral("源文件已不存在");
        return false;
    }
    if (fi.size() != t.size) {
        if (why) *why = QStringLiteral("源文件大小已变化，已取消续传");
        return false;
    }
    if (fi.lastModified().toMSecsSinceEpoch() / 1000 != t.mtime) {
        if (why) *why = QStringLiteral("源文件修改时间已变化，已取消续传");
        return false;
    }
    return true;
}

void TransferNode::queryResume(Task& t) {
    if (!isOnline(t.peerId)) return;
    nx::json::Value q = nx::json::Value::object();
    q.set("transferId", toStd(t.transferId));
    q.set("fileId", toStd(t.fileId));
    q.set("size", static_cast<int64_t>(t.size));
    q.set("sha256", toStd(t.sha256));
    sendToPeer(t.peerId, proto::MsgType::ResumeQuery, q);
    t.resuming = true;
    stats_.resumeQueries++;
    if (t.state == TaskState::Paused) t.error = QStringLiteral("正在与对端同步断点状态…");
    emitTasksChanged();
}

void TransferNode::resumeTasksForPeer(const QString& peerId) {
    QStringList ids;
    for (auto it = tasks_.constBegin(); it != tasks_.constEnd(); ++it) {
        const Task& t = it.value();
        if (t.peerId != peerId || isTerminal(t.state)) continue;
        if (t.state == TaskState::Paused || t.state == TaskState::Queued || t.state == TaskState::WaitingAccept) {
            if (t.state != TaskState::Paused) {
                // 连接恢复时仍有任务在处理中（极少见）：置为暂停以便统一走续传流程
                continue;
            }
            ids.append(t.taskId);
        }
    }
    for (const QString& id : ids) {
        auto it = tasks_.find(id);
        if (it == tasks_.end()) continue;
        Task& t = it.value();
        if (t.direction == Direction::Send) {
            if (!t.prepared) {
                // 邀约尚未完成哈希计算即断线：重新准备
                t.state = TaskState::Preparing;
                startPreparation(id);
                continue;
            }
            if (!sourceUnchanged(t)) {
                QString why;
                sourceUnchanged(t, &why);
                failTask(t, why.isEmpty() ? QStringLiteral("源文件已变化，已取消续传") : why, true, "source_changed");
                continue;
            }
            if (!t.offered) {
                t.state = TaskState::WaitingAccept;
                sendOffer(t.transferId);
                continue;
            }
            queryResume(t);
        } else if (t.direction == Direction::Receive) {
            queryResume(t);
        }
    }
}

void TransferNode::handleResumeQuery(network::PeerConnection* conn, const nx::json::Value& body) {
    auto sit = peerSessions_.find(conn);
    if (sit == peerSessions_.end() || !sit->ready) return;
    const QString peerId = sit->deviceId;
    const QString fileId = fromStd(body["fileId"].str());
    const QString transferId = fromStd(body["transferId"].str());
    const qint64 size = body["size"].asInt(-1);
    const QString sha = fromStd(body["sha256"].str());

    nx::json::Value state = nx::json::Value::object();
    state.set("transferId", toStd(transferId));
    state.set("fileId", toStd(fileId));
    auto fid = fileToTask_.find(toStd(fileId));
    if (!fid) {
        state.set("ok", false);
        state.set("reason", "no_such_task");
        conn->sendMessage(proto::MsgType::ResumeState, state);
        return;
    }
    auto it = tasks_.find(fromStd(*fid));
    if (it == tasks_.end() || it->peerId != peerId || it->size != size || it->sha256 != sha ||
        isTerminal(it->state)) {
        state.set("ok", false);
        state.set("reason", "state_mismatch");
        conn->sendMessage(proto::MsgType::ResumeState, state);
        return;
    }
    Task& t = it.value();
    state.set("ok", true);
    state.set("bitmap", crypto::base64Encode(t.bitmap.toBytes()));
    state.set("totalChunks", static_cast<int64_t>(t.totalChunks));
    state.set("chunkSize", static_cast<int64_t>(t.chunkSize));
    conn->sendMessage(proto::MsgType::ResumeState, state);
    stats_.resumeQueries++;

    if (t.direction == Direction::Send) {
        if (!t.prepared) {
            t.state = TaskState::Preparing;
            startPreparation(t.taskId);
        } else if (!sourceUnchanged(t)) {
            QString why;
            sourceUnchanged(t, &why);
            failTask(t, why.isEmpty() ? QStringLiteral("源文件已变化，已取消续传") : why, true, "source_changed");
        } else {
            t.inFlight.clear();
            t.error.clear();
            t.resuming = false;
            enqueueSendTask(t);
            log(QStringLiteral("info"), QStringLiteral("对端请求续传，已恢复发送: %1（已有 %2/%3 分块）")
                                            .arg(t.fileName)
                                            .arg(t.bitmap.count())
                                            .arg(t.totalChunks));
        }
    } else {
        t.error.clear();
        t.resuming = false;
        t.state = TaskState::Transferring;
        if (t.startedAt == 0) t.startedAt = wallMs();
    }
    emitTasksChanged();
}

void TransferNode::handleResumeState(network::PeerConnection* conn, const nx::json::Value& body) {
    auto sit = peerSessions_.find(conn);
    if (sit == peerSessions_.end() || !sit->ready) return;
    const QString peerId = sit->deviceId;
    const QString fileId = fromStd(body["fileId"].str());
    auto fid = fileToTask_.find(toStd(fileId));
    if (!fid) return;
    auto it = tasks_.find(fromStd(*fid));
    if (it == tasks_.end() || it->peerId != peerId || isTerminal(it->state)) return;
    Task& t = it.value();
    t.resuming = false;
    const bool ok = body["ok"].asBool(false);
    if (!ok) {
        if (t.direction == Direction::Send) {
            // 对端已丢失该任务状态：重新发起邀约
            t.offered = false;
            t.state = TaskState::WaitingAccept;
            t.error.clear();
            sendOffer(t.transferId);
        } else {
            failTask(t, QStringLiteral("对端不存在该传输任务，无法续传"), false);
        }
        return;
    }
    nx::ds::Bitmap bm;
    if (!nx::ds::Bitmap::fromBase64(body["bitmap"].str(), static_cast<std::size_t>(t.totalChunks), bm)) {
        failTask(t, QStringLiteral("对端返回了非法的断点状态"), false);
        return;
    }
    // 以对端的位图为准（对端实际拥有的分块）
    t.bitmap = bm;
    t.bytesDone = bytesFromBitmap(t, t.bitmap);
    t.verifyFailures = 0;
    t.error.clear();
    if (t.direction == Direction::Send) {
        if (!t.prepared) {
            t.state = TaskState::Preparing;
            startPreparation(t.taskId);
        } else if (!sourceUnchanged(t)) {
            QString why;
            sourceUnchanged(t, &why);
            failTask(t, why.isEmpty() ? QStringLiteral("源文件已变化，已取消续传") : why, true, "source_changed");
            return;
        } else {
            if (t.inFlight.isEmpty()) t.scanCursor = 0;
            enqueueSendTask(t);
            log(QStringLiteral("info"), QStringLiteral("断点续传: %1，跳过已有 %2/%3 分块")
                                            .arg(t.fileName)
                                            .arg(t.bitmap.count())
                                            .arg(t.totalChunks));
        }
    } else {
        t.state = TaskState::Transferring;
        if (t.startedAt == 0) t.startedAt = wallMs();
    }
    emitTasksChanged();
}

// ============================================================================
// 周期维护
// ============================================================================

void TransferNode::onHousekeepingTick() {
    if (!running_) return;
    const qint64 now = nowMs();
    bool devicesDirty = false;

    // 1) 发现超时离线（3 个宣告周期未收到 announce）
    const qint64 offlineAfter = qMax<qint64>(6000, static_cast<qint64>(cfg_.discoveryIntervalMs) * 3);
    const QList<std::string> keys = [this]() {
        QList<std::string> ks;
        deviceMap_.forEach([&ks](const std::string& k, const DeviceEntry&) { ks.append(k); });
        return ks;
    }();
    for (const std::string& k : keys) {
        DeviceEntry* e = deviceMap_.find(k);
        if (!e || !e->online) continue;
        if (readyPeers_.contains(e->record.deviceId)) continue; // 有活跃连接，保持在线
        if (now - e->lastAnnounceMs > offlineAfter) {
            e->online = false;
            devicesDirty = true;
        }
    }

    // 2) 握手后长时间未完成信任认证的连接超时关闭
    QList<network::PeerConnection*> stale;
    for (auto it = peerSessions_.constBegin(); it != peerSessions_.constEnd(); ++it) {
        if (!it->ready && now - it->connectedAt > 20000) stale.append(it.key());
    }
    for (network::PeerConnection* conn : stale) {
        log(QStringLiteral("warn"), QStringLiteral("未完成认证的连接超时，已关闭"));
        conn->abort();
        cleanupSession(conn);
    }

    // 3) 会话 RTT / 带宽估算更新 → 拓扑边权重
    for (auto it = peerSessions_.begin(); it != peerSessions_.end(); ++it) {
        if (!it->ready) continue;
        network::PeerConnection* conn = it.key();
        const qint64 rtt = conn->lastRttMs() > 0 ? conn->lastRttMs() : 8;
        if (DeviceEntry* e = deviceMap_.find(toStd(it->deviceId))) {
            e->record.latencyMs = static_cast<int>(rtt);
            updateGraphEdge(it->deviceId, rtt, e->record.bandwidthMbps);
        }
    }

    // 4) 过期待确认邀约 / 文本
    const QList<QString> offerKeys = pendingOffers_.keys();
    for (const QString& k : offerKeys) {
        if (wallMs() - pendingOffers_.value(k).receivedAt > 5 * 60 * 1000) pendingOffers_.remove(k);
    }
    const QList<QString> textKeys = pendingTexts_.keys();
    for (const QString& k : textKeys) {
        if (wallMs() - pendingTexts_.value(k).receivedAt > 5 * 60 * 1000) pendingTexts_.remove(k);
    }

    // 5) 定期持久化任务进度（位图）与拓扑图
    if (wallMs() - lastPersistMs_ > 3000) {
        lastPersistMs_ = wallMs();
        for (auto it = tasks_.constBegin(); it != tasks_.constEnd(); ++it) {
            const Task& t = it.value();
            if (t.state == TaskState::Transferring || t.state == TaskState::Verifying ||
                t.state == TaskState::Queued || t.state == TaskState::Paused) {
                persistTask(t);
            }
        }
        if (graph_.vertexCount() > 0) db_.setSetting(QStringLiteral("graph.json"), fromStd(graph_.toJson()));
    }
    if (devicesDirty) emit devicesChanged();
}

// ============================================================================
// 启动时恢复未完成任务
// ============================================================================

void TransferNode::restoreIncompleteTasks() {
    const QList<storage::TransferRecord> recs = db_.transfers();
    for (const storage::TransferRecord& r : recs) {
        const TaskState st = static_cast<TaskState>(r.state);
        if (isTerminal(st)) {
            db_.removeTransfer(r.taskId);
            continue;
        }
        Task t;
        t.taskId = r.taskId;
        t.transferId = r.transferId;
        t.fileId = r.fileId;
        t.peerId = r.peerId;
        t.peerName = r.peerName;
        t.direction = static_cast<Direction>(r.direction);
        t.fileName = r.fileName;
        t.relPath = r.relPath;
        t.localPath = r.localPath;
        t.tempPath = r.tempPath;
        t.size = r.size;
        t.mtime = r.mtime;
        t.chunkSize = qBound(kChunkSizeMin, r.chunkSize, kChunkSizeMax);
        t.totalChunks = r.totalChunks;
        t.sha256 = r.sha256;
        t.merkleRoot = r.merkleRoot;
        t.priority = qBound(0, r.priority, 3);
        t.createdAt = r.createdAt;
        t.updatedAt = r.updatedAt;
        nx::ds::Bitmap bm;
        if (!nx::ds::Bitmap::fromBytes(std::vector<uint8_t>(r.bitmap.constBegin(), r.bitmap.constEnd()),
                                       static_cast<std::size_t>(r.totalChunks), bm)) {
            bm = nx::ds::Bitmap(static_cast<std::size_t>(r.totalChunks), false);
        }
        t.bitmap = bm;
        const std::vector<uint8_t> packed(r.chunkHashes.constBegin(), r.chunkHashes.constEnd());
        nx::ds::MerkleTree::unpackLeaves(packed, static_cast<std::size_t>(r.totalChunks), t.chunkHashes);
        t.bytesDone = bytesFromBitmap(t, t.bitmap);
        t.state = TaskState::Paused;
        t.error = QStringLiteral("上次会话中断，等待恢复");
        if (t.direction == Direction::Send) {
            t.prepared = (static_cast<int>(t.chunkHashes.size()) == t.totalChunks) && !t.sha256.isEmpty();
            t.offered = t.prepared;
        } else {
            if (t.tempPath.isEmpty() || !QFile::exists(t.tempPath)) {
                db_.removeTransfer(r.taskId);
                continue;
            }
        }
        tasks_.insert(t.taskId, t);
        fileToTask_.insertOrAssign(toStd(t.fileId), toStd(t.taskId));
        if (!t.transferId.isEmpty()) transferTasks_[t.transferId].append(t.taskId);
    }
}

} // namespace nx::engine
