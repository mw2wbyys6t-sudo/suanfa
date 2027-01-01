// NexusTransfer — SQLite 持久化层（设备、任务/断点状态、历史、文件索引、文本记录、设置）
// 每张表对应一个业务概念；Database 实例持有独立的 SQLite 连接，可同时存在多个实例（测试用）。
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QVariant>

#include <optional>

namespace nx::storage {

struct DeviceRecord {
    QString deviceId;
    QString name;
    QString os;
    QString fingerprint;
    QString lastIp;
    int lastPort = 0;
    qint64 lastSeen = 0;
    bool trusted = false;
    int latencyMs = 0;
    double bandwidthMbps = 0.0;
};

struct TransferRecord {
    QString taskId;
    int direction = 0; // 0 = send, 1 = receive
    QString peerId;
    QString peerName;
    QString transferId;
    QString fileId;
    QString fileName;
    QString relPath;
    QString localPath; // 发送端：源文件路径；接收端：最终目标路径
    QString tempPath;  // 接收端：临时文件路径
    qint64 size = 0;
    qint64 mtime = 0;
    int chunkSize = 0;
    int totalChunks = 0;
    QByteArray bitmap; // 每 bit 对应一个分块
    int state = 0;
    int priority = 1;
    qint64 bytesDone = 0;
    qint64 createdAt = 0;
    qint64 updatedAt = 0;
    QString sha256;
    QString merkleRoot;
    QByteArray chunkHashes; // 32 字节 * totalChunks
    QString error;
};

struct HistoryRecord {
    qint64 id = 0;
    QString taskId;
    int direction = 0;
    QString peerId;
    QString peerName;
    QString fileName;
    QString relPath;
    QString localPath;
    qint64 size = 0;
    QString sha256;
    int status = 0; // 对应 TaskState
    int priority = 1;
    qint64 startedAt = 0;
    qint64 finishedAt = 0;
    qint64 durationMs = 0;
    double avgSpeed = 0.0; // bytes/s
    QString error;
};

struct FileIndexRecord {
    QString sha256;
    QString path;
    QString name;
    qint64 size = 0;
    qint64 updatedAt = 0;
};

struct TextRecord {
    qint64 id = 0;
    QString text;
    QString peerId;
    QString peerName;
    int direction = 0; // 0 = sent, 1 = received
    qint64 createdAt = 0;
};

class Database {
public:
    Database();
    ~Database();
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    bool open(const QString& path, QString* error = nullptr);
    void close();
    bool isOpen() const { return open_; }

    // ---- 设备 ----
    void upsertDevice(const DeviceRecord& rec);
    std::optional<DeviceRecord> device(const QString& deviceId) const;
    QList<DeviceRecord> devices() const;
    void setTrusted(const QString& deviceId, bool trusted);

    // ---- 传输任务（断点状态）----
    void saveTransfer(const TransferRecord& rec);
    void removeTransfer(const QString& taskId);
    std::optional<TransferRecord> transfer(const QString& taskId) const;
    std::optional<TransferRecord> transferByFileId(const QString& fileId) const;
    QList<TransferRecord> transfers() const;

    // ---- 历史 ----
    qint64 addHistory(const HistoryRecord& rec);
    QList<HistoryRecord> history(int limit = -1) const; // 按完成时间倒序
    void clearHistory();

    // ---- 文件索引（去重）----
    void indexFile(const FileIndexRecord& rec);
    std::optional<FileIndexRecord> findByHash(const QString& sha256) const;
    QList<FileIndexRecord> fileIndex() const;

    // ---- 文本记录 ----
    qint64 addText(const TextRecord& rec);
    QList<TextRecord> texts(int limit = 100) const;

    // ---- 设置（key-value）----
    QString setting(const QString& key, const QString& def = QString()) const;
    int settingInt(const QString& key, int def) const;
    qint64 settingInt64(const QString& key, qint64 def) const;
    double settingDouble(const QString& key, double def) const;
    bool settingBool(const QString& key, bool def) const;
    void setSetting(const QString& key, const QVariant& value);

    QString lastError() const { return lastError_; }

private:
    QString connName_;
    bool open_ = false;
    mutable QString lastError_;

    void exec(const QString& sql) const;
    void migrate();
};

} // namespace nx::storage
