// NexusTransfer — 传输引擎公共类型（任务状态机、任务记录、邀约条目）
#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>

#include <optional>
#include <vector>

#include "core/crypto.hpp"
#include "data_structures/bitmap.hpp"

namespace nx::engine {

inline std::string toStd(const QString& s) { return s.toUtf8().toStdString(); }
inline QString fromStd(const std::string& s) { return QString::fromUtf8(s.c_str(), static_cast<int>(s.size())); }
inline std::string toStd(const QByteArray& b) { return std::string(b.constData(), static_cast<std::size_t>(b.size())); }
inline QByteArray fromStdBytes(const std::string& s) { return QByteArray(s.data(), static_cast<int>(s.size())); }

// 传输任务状态机：
//   Queued -> Preparing -> WaitingAccept -> Queued -> Transferring -> Verifying -> Completed
//   任意非终态 <-> Paused（暂停 / 断线中断 / 应用重启后恢复）
//   任意非终态 -> Cancelled / Failed
enum class TaskState : int {
    Queued = 0,
    WaitingAccept = 1,
    Preparing = 2,
    Transferring = 3,
    Paused = 4,
    Verifying = 5,
    Completed = 6,
    Failed = 7,
    Cancelled = 8,
};

enum class Direction : int { Send = 0, Receive = 1 };

QString taskStateName(TaskState s);
QString directionName(Direction d);
bool isTerminal(TaskState s);
bool isActive(TaskState s);
QString formatBytes(qint64 bytes);
QString formatSpeed(double bytesPerSec);
QString formatDuration(qint64 ms);

// 传输任务运行时记录（主线程独占访问）
struct Task {
    QString taskId;
    QString transferId;
    QString fileId;
    QString peerId;
    QString peerName;
    Direction direction = Direction::Send;

    QString fileName;
    QString relPath;
    QString localPath; // 发送端：源文件路径；接收端：最终目标路径
    QString tempPath;  // 接收端：.nxpart 临时文件
    qint64 size = 0;
    qint64 mtime = 0;
    int chunkSize = 1 << 20;
    int totalChunks = 0;

    nx::ds::Bitmap bitmap;                     // 发送端：已确认分块；接收端：已校验落盘分块
    std::vector<crypto::Sha256> chunkHashes;   // 每个分块的期望哈希（来自邀约）
    QString sha256;                            // 整文件 SHA-256
    QString merkleRoot;                        // 分块哈希 Merkle 根

    TaskState state = TaskState::Queued;
    int priority = 1; // 0 低 / 1 普通 / 2 高 / 3 紧急
    qint64 bytesDone = 0;
    QString error;
    qint64 createdAt = 0;
    qint64 updatedAt = 0;
    qint64 startedAt = 0;
    qint64 finishedAt = 0;

    // ---- 运行时字段（不持久化）----
    bool prepared = false;    // 发送端：分块哈希与整文件哈希已计算完成
    bool offered = false;     // 发送端：邀约已发出
    qint64 enqueuedAtMs = 0;  // 进入调度队列时间（老化）
    qint64 lastSampleMs = 0;
    qint64 lastSampleBytes = 0;
    double speedBps = 0.0;
    qint64 lastActivityMs = 0;
    QHash<quint32, qint64> inFlight;          // 已发送未确认分块 -> 发送时间
    QHash<quint32, int> chunkAttempts;        // 分块重试次数
    int scanCursor = 0;                       // 发送端：下一个待检查分块位置
    int sendFailures = 0;
    int verifyFailures = 0;
    bool writing = false;                     // 接收端：正在执行完整性校验（避免重复进入）
    QString note;                             // 附加提示（如「重复文件」）
    bool resuming = false;                    // 已发出续传查询，等待对端应答
};

struct TaskInfo {
    QString taskId;
    QString transferId;
    QString fileId;
    QString peerId;
    QString peerName;
    int direction = 0;
    QString fileName;
    QString relPath;
    QString localPath;
    qint64 size = 0;
    int chunkSize = 0;
    int totalChunks = 0;
    int chunksDone = 0;
    int state = 0;
    QString stateName;
    int priority = 1;
    qint64 bytesDone = 0;
    double speedBps = 0.0;
    double etaSeconds = -1.0;
    QString error;
    QString note;
    qint64 createdAt = 0;
    qint64 finishedAt = 0;
    bool resumable = false;
};

struct OfferItem {
    QString fileId;
    QString name;
    QString relPath;
    qint64 size = 0;
    qint64 mtime = 0;
    int totalChunks = 0;
    QString sha256;
    QString merkleRoot;
    std::vector<crypto::Sha256> leaves;
};

struct PendingOffer {
    QString transferId;
    QString peerId;
    QString peerName;
    bool isDir = false;
    QString rootName;
    int chunkSize = 0;
    qint64 totalSize = 0;
    int fileCount = 0;
    qint64 receivedAt = 0;
    QList<OfferItem> items;
};

struct PendingText {
    QString requestId;
    QString peerId;
    QString peerName;
    QString text;
    qint64 receivedAt = 0;
};

} // namespace nx::engine
