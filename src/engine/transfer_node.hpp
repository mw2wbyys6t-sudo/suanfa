// NexusTransfer — 传输节点（无界面引擎核心）
// 职责：
//   - 设备身份、TLS 监听、UDP 发现、P2P 连接与配对信任
//   - 文件 / 文件夹 / 文本 的发送与接收、分块、完整性校验、断点续传
//   - 基于优先队列 + 老化机制的调度、并发上限、滑动窗口、超时重传、限速
//   - SQLite 持久化（任务断点、历史、设备、文件索引）、拓扑图维护
// CLI 与 QML 界面均通过本类完成全部业务，自动化测试直接驱动本类。
#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QUuid>

#include <functional>
#include <memory>
#include <optional>

#include <QFutureWatcher>

#include "core/events.hpp"
#include "data_structures/doubly_linked_list.hpp"
#include "data_structures/graph.hpp"
#include "data_structures/hash_map.hpp"
#include "data_structures/priority_queue.hpp"
#include "data_structures/queue.hpp"
#include "engine/types.hpp"
#include "engine/verify.hpp"
#include "network/discovery.hpp"
#include "network/peer_connection.hpp"
#include "network/peer_server.hpp"
#include "security/identity.hpp"
#include "storage/database.hpp"

class QFile;

namespace nx::engine {

struct NodeConfig {
    QString dataDir;        // 身份、数据库所在目录
    QString acceptDir;      // 默认接收目录
    QString deviceName;
    QString deviceId;       // 为空则自动生成并持久化
    quint16 transferPort = 45655; // 0 = 系统分配
    quint16 discoveryPort = proto::kDefaultDiscoveryPort;
    bool enableDiscovery = true;
    bool autoAccept = false;       // 自动接收（CLI / 测试使用；GUI 默认关闭，需用户确认）
    bool acceptText = false;       // 自动接收文本
    bool skipDuplicates = true;    // 检测到本地已有相同内容文件时跳过重复传输
    int maxConcurrentTasks = 2;    // 最大并发任务数
    int windowChunks = 16;         // 每任务滑动窗口（待确认分块上限）
    int chunkSize = 1 << 20;       // 分块大小（默认 1 MiB）
    qint64 rateLimitBytesPerSec = 0; // 发送限速（0 = 不限速）
    int heartbeatIntervalMs = 5000;
    int heartbeatTimeoutMs = 20000;
    int chunkTimeoutMs = 15000;
    int maxRetries = 6;
    int discoveryIntervalMs = 2000;
    QString announceOs;            // 仅测试用；默认可自动识别
};

class TransferNode : public QObject {
    Q_OBJECT
public:
    explicit TransferNode(QObject* parent = nullptr);
    ~TransferNode() override;

    bool start(const NodeConfig& config, QString* error = nullptr);
    void shutdown();
    bool isRunning() const { return running_; }

    const NodeConfig& config() const { return cfg_; }
    QString deviceId() const { return cfg_.deviceId; }
    QString deviceName() const { return cfg_.deviceName; }
    QString fingerprint() const;
    quint16 transferPort() const;
    quint16 discoveryPort() const;
    storage::Database& db() { return db_; }
    nx::ds::Graph& topology() { return graph_; }
    nx::ds::DoublyLinkedList<QString>& recentPeers() { return recentPeers_; }

    // ---- 设置 ----
    void setDeviceName(const QString& name);
    void setAutoAccept(bool on) { cfg_.autoAccept = on; }
    void setAcceptText(bool on) { cfg_.acceptText = on; }
    void setMaxConcurrent(int n);
    void setRateLimit(qint64 bytesPerSec);
    void setWindowChunks(int n);
    void setSkipDuplicates(bool on) { cfg_.skipDuplicates = on; }
    void setAcceptDir(const QString& dir) { cfg_.acceptDir = dir; }

    // ---- 设备 ----
    QList<storage::DeviceRecord> devices() const; // 在线设备在前，其后为历史设备
    bool isOnline(const QString& peerId) const;     // 已建立可传输的 TLS 会话
    bool isDiscovered(const QString& peerId) const; // 通过局域网发现报文可见（尚未连接）
    bool isTrusted(const QString& peerId) const;
    bool connectTo(const QString& host, quint16 port, const QString& expectedDeviceId = QString(),
                   const QString& expectedFingerprint = QString());
    bool connectToDevice(const QString& deviceId);
    void disconnectPeer(const QString& peerId);
    void forgetDevice(const QString& peerId);
    QList<network::DeviceAnnouncement> discoveredDevices() const;

    // ---- 发送 ----
    QStringList sendFiles(const QString& peerId, const QStringList& paths, int priority = 1);
    QStringList sendFolder(const QString& peerId, const QString& dirPath, int priority = 1);
    bool sendText(const QString& peerId, const QString& text);

    // ---- 接收确认 ----
    QList<PendingOffer> pendingOffers() const { return pendingOffers_.values(); }
    void respondOffer(const QString& transferId, bool accept);
    QList<PendingText> pendingTexts() const { return pendingTexts_.values(); }
    void respondText(const QString& requestId, bool accept);
    // 配对确认（交互模式下由用户点击确认/拒绝）
    void confirmPairing(const QString& peerId, bool accept);

    // ---- 任务 ----
    QList<TaskInfo> tasks() const;
    std::optional<TaskInfo> task(const QString& taskId) const;
    QList<storage::HistoryRecord> history(int limit = -1) const;
    const nx::ds::DoublyLinkedList<storage::HistoryRecord>& historyList() const { return historyList_; }
    bool pauseTask(const QString& taskId);
    bool resumeTask(const QString& taskId);
    bool cancelTask(const QString& taskId);
    bool setTaskPriority(const QString& taskId, int priority);
    QString lastReceivedDir() const { return lastReceiveDir_; }
    // 获取任务的分块位图快照（算法可视化中心实时展示分块接收状态）
    std::optional<nx::ds::Bitmap> taskBitmap(const QString& taskId) const;

    // ---- 纯函数（供测试与上层复用）----
    // 相对路径安全校验：拒绝绝对路径、.. 回溯、反斜杠、盘符、非法字符与保留名
    static bool sanitizeRelPath(const QString& relPath, QString* normalized, QString* error);
    // 调度有效优先级：基础优先级 * 1e6 + 等待老化（每等待 10 秒 +1 级，最多 +3 级），防止低优先级任务饥饿
    static long long effectivePriority(int basePriority, qint64 waitMs) {
        const long long aging = qMin<long long>(qMax<qint64>(0, waitMs) * 100LL, 3000000LL);
        return static_cast<long long>(basePriority) * 1000000LL + aging;
    }

    // 网络状态
    int onlinePeerCount() const { return readyPeers_.size(); }

    // 只读统计（测试 / 诊断）
    struct Stats {
        quint64 tasksCreated = 0;
        quint64 tasksCompleted = 0;
        quint64 tasksFailed = 0;
        quint64 chunksSent = 0;
        quint64 chunksReceived = 0;
        quint64 chunkRetries = 0;
        quint64 bytesSent = 0;
        quint64 bytesReceived = 0;
        quint64 offersRejected = 0;
        quint64 protocolErrors = 0;
        quint64 resumeQueries = 0;
        quint64 malformedOffers = 0;
        quint64 duplicateSkipped = 0;
    };
    const Stats& stats() const { return stats_; }

signals:
    void devicesChanged();
    void tasksChanged();
    void historyChanged();
    void textsChanged();
    void offerReceived(const QString& transferId);
    void offerResolved(const QString& transferId, bool accepted);
    void textReceived(const QString& requestId);
    void pairingRequested(const QString& peerId, const QString& peerName, const QString& code);
    void pairingFinished(const QString& peerId, bool ok, const QString& message);
    void peerConnected(const QString& peerId);
    void peerDisconnected(const QString& peerId);
    void logMessage(const QString& level, const QString& message);
    void taskNotification(const QString& taskId, const QString& title, const QString& message);

private slots:
    void onAnnounce(const nx::network::DeviceAnnouncement& info);
    void onBye(const QString& deviceId);
    void onSchedulerTick();
    void onHousekeepingTick();

private:
    void onIncomingConnection(nx::network::PeerConnection* conn);
    void handlePeerHandshaked(network::PeerConnection* conn);
    void handlePeerMessage(network::PeerConnection* conn, proto::MsgType type, const nx::json::Value& body);
    void handlePeerChunk(network::PeerConnection* conn, const proto::ChunkHeader& header, const QByteArray& data);
    void handlePeerDisconnected(network::PeerConnection* conn);
    void handlePeerProtocolError(network::PeerConnection* conn, const QString& message);

private:
    struct PeerSession {
        network::PeerConnection* conn = nullptr;
        QString deviceId;
        QString name;
        QString os;
        QString fingerprint;
        QString address;
        quint16 port = 0;
        bool outgoing = false;
        bool ready = false;
        bool trusted = false;
        bool pairResolved = false;
        bool localPairAccepted = false;
        bool peerConfirmed = false;
        QString pairingCode;
        qint64 connectedAt = 0;
    };

    struct DeviceEntry {
        storage::DeviceRecord record;
        bool online = false;
        qint64 lastAnnounceMs = 0;
        QString announceOs;
    };

    struct PendingRef {
        QString taskId;
        int basePriority = 1;
        qint64 enqueuedAtMs = 0;
    };

    struct PrepResult {
        bool ok = false;
        QString error;
        QString sha256;
        QString merkleRoot;
        std::vector<crypto::Sha256> leaves;
        qint64 fileSize = 0;
        qint64 mtime = 0;
    };

    struct VerifyResultInternal { // 保留占位（实际校验结构见 engine/verify.hpp）
    };

    // ---- 配置与基础设施 ----
    NodeConfig cfg_;
    bool running_ = false;
    storage::Database db_;
    security::Identity identity_;
    network::PeerServer server_;
    network::DiscoveryService discovery_;
    nx::ds::Graph graph_;
    nx::ds::DoublyLinkedList<QString> recentPeers_;

    // ---- 会话 ----
    QHash<network::PeerConnection*, PeerSession> peerSessions_; // 所有活动连接
    QHash<QString, network::PeerConnection*> readyPeers_;       // 已完成握手与信任的 peerId -> conn
    QHash<network::PeerConnection*, QString> pendingExpect_;    // 出站连接期望的 deviceId

    // ---- 设备注册表（自研容器：HashMap 查找 + 双向链表维护最近顺序）----
    nx::ds::HashMap<std::string, DeviceEntry> deviceMap_;
    nx::ds::DoublyLinkedList<QString> recentOrder_; // 最近活跃设备（链表头最新）
    QHash<QString, qint64> byeTimestamps_;

    // ---- 任务 ----
    QHash<QString, Task> tasks_;
    nx::ds::HashMap<std::string, std::string> fileToTask_; // fileId -> taskId（分块路由 O(1) 哈希查找）
    QHash<QString, QStringList> transferTasks_;            // transferId -> taskIds
    nx::ds::DoublyLinkedList<storage::HistoryRecord> historyList_; // 传输历史（链表头最新）
    QHash<QString, QString> pendingOffersPeer_;            // transferId -> peerId
    QHash<QString, PendingOffer> pendingOffers_;
    QHash<QString, PendingText> pendingTexts_;
    QHash<QString, QStringList> offersOut_; // transferId -> 待应答/已应答的发送任务
    QHash<QString, QString> pendingManifests_; // transferId -> 目录树 JSON（文件夹传输）
    QHash<QString, QString> offerRootName_;    // transferId -> 文件夹根名称
    QSet<QString> dirTransfers_;               // 属于文件夹传输的 transferId
    QHash<QString, QFile*> openTempFiles_;     // 接收端：taskId -> 保持打开的分块临时文件
    qint64 lastTasksEmitMs_ = 0;

    // ---- 调度：优先队列（二叉堆）+ 就绪队列（链式队列）----
    using SchedComparator = std::function<bool(const PendingRef&, const PendingRef&)>;
    using SchedKey = std::function<long long(const PendingRef&)>;
    std::unique_ptr<nx::ds::PriorityQueue<PendingRef, SchedComparator, SchedKey>> pendingHeap_;
    nx::ds::LinkedQueue<QString> readyQueue_; // 已获得执行槽位、等待发送循环的任务
    QSet<QString> inPendingHeap_;
    QSet<QString> inReadyQueue_;
    QSet<QString> activeSendTasks_; // 当前占用并发槽位的发送任务

    // ---- 线路速率与统计 ----
    QElapsedTimer clock_; // 节点启动后的单调时钟（毫秒）
    QTimer* schedTimer_ = nullptr;
    QTimer* houseTimer_ = nullptr;
    qint64 lastSchedTickMs_ = 0;
    qint64 lastHouseTickMs_ = 0;
    double tokenBucket_ = 0.0;
    qint64 lastTokenMs_ = 0;

    Stats stats_;
    QString lastReceiveDir_;
    qint64 lastPersistMs_ = 0;

    // ---- 内部工具 ----
    qint64 nowMs() const { return clock_.isValid() ? clock_.elapsed() : 0; }
    static qint64 wallMs();
    void log(const QString& level, const QString& msg);
    void emitTasksChanged();
    void failTask(Task& t, const QString& error, bool notifyPeer = true, const QString& cancelReason = QString());
    void completeTask(Task& t);
    void recordHistory(const Task& t, TaskState status);
    TaskInfo toInfo(const Task& t) const;
    void persistTask(const Task& t);
    void removeTaskCompletely(const QString& taskId, TaskState finalState, const QString& error = QString());
    network::PeerConnection* connForPeer(const QString& peerId) const;
    void sendToPeer(const QString& peerId, proto::MsgType type, const nx::json::Value& body);
    void sendToConn(network::PeerConnection* conn, proto::MsgType type, const nx::json::Value& body);
    // 设备注册
    void upsertDeviceEntry(const QString& deviceId, const QString& name, const QString& os,
                           const QString& fingerprint, const QString& ip, quint16 port,
                           bool online, bool trusted, int latencyMs, double bandwidthMbps);
    QList<storage::DeviceRecord> collectDevices() const;
    void touchRecentPeer(const QString& peerId);
    void updateGraphEdge(const QString& peerId, qint64 rttMs, double bandwidthMbps);
    void removeGraphEdge(const QString& peerId);
    void refreshAnnounceLinks();
    // 连接与握手
    void onSessionReady(PeerSession& s);
    void handleHello(network::PeerConnection* conn, const nx::json::Value& body);
    void handleHelloAck(network::PeerConnection* conn, const nx::json::Value& body);
    void handlePairRequest(network::PeerConnection* conn, const nx::json::Value& body);
    void handlePairConfirm(network::PeerConnection* conn, const nx::json::Value& body);
    void handlePairResult(network::PeerConnection* conn, const nx::json::Value& body);
    void beginPairing(network::PeerConnection* conn, PeerSession& s);
    void completePairing(network::PeerConnection* conn, PeerSession& s, bool accepted);
    // 发送流程
    QString createSendTask(const QString& transferId, const QString& peerId, const QString& path,
                           const QString& relPath, const QString& name, int priority);
    void startPreparation(const QString& taskId);
    void startVerify(const QString& taskId);
    QFile* tempFileFor(Task& t);
    void closeTempFile(const QString& taskId);
    qint64 bytesFromBitmap(const Task& t, const nx::ds::Bitmap& bm) const;
    qint64 chunkLen(const Task& t, int index) const;
    void removeFromScheduler(const QString& taskId);
    void dropTaskRuntime(const QString& taskId);
    void syncReadyQueue();
    void cleanupSession(network::PeerConnection* conn);
    bool ensureSafeDir(const QString& relDir, QString* outDir, QString* error) const;
    void onPrepFinished(const QString& taskId, const PrepResult& res);
    void sendOffer(const QString& transferId);
    void handleOfferFiles(network::PeerConnection* conn, const nx::json::Value& body);
    void handleOfferResponse(network::PeerConnection* conn, const nx::json::Value& body);
    // 接收流程
    void handleChunkAck(network::PeerConnection* conn, const nx::json::Value& body);
    void handleFileComplete(network::PeerConnection* conn, const nx::json::Value& body);
    void handleRequestChunks(network::PeerConnection* conn, const nx::json::Value& body);
    void handleChunkData(const QString& peerId, const nx::proto::ChunkHeader& header,
                         const QByteArray& data);
    void verifyAndFinalize(const QString& taskId);
    bool finalizeFile(Task& t);
    QString resolveFinalPath(const QString& relPath, const QString& baseDir, bool* ok) const;
    // 续传
    void handleResumeQuery(network::PeerConnection* conn, const nx::json::Value& body);
    void handleResumeState(network::PeerConnection* conn, const nx::json::Value& body);
    void queryResume(Task& t);
    bool sourceUnchanged(const Task& t, QString* why = nullptr) const;
    void resumeTasksForPeer(const QString& peerId);
    // 调度
    void enqueueSendTask(Task& t);
    void rebuildPendingHeap();
    void dispatchTaskChunks(Task& t);
    void onChunkAcked(Task& t, quint32 index);
    void maybeFinishSending(const QString& taskId);
    void updateSpeeds(qint64 now, double dtSec);
    bool rateAllows(qint64 bytes, qint64 now);
    void consumeRate(qint64 bytes, qint64 now);
    // 控制消息
    void handlePause(const nx::json::Value& body);
    void handleResume(const nx::json::Value& body);
    void handleCancel(const nx::json::Value& body);
    void handleTextMessage(network::PeerConnection* conn, const nx::json::Value& body);
    void handleDirManifest(network::PeerConnection* conn, const nx::json::Value& body);
    void handleError(network::PeerConnection* conn, const nx::json::Value& body);
    // 工具
    QString osName() const;
    void loadPersistedState();
    void restoreIncompleteTasks();
    QString makeTransferId() const { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
};

} // namespace nx::engine
