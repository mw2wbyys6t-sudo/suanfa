#include "storage/database.hpp"

#include <QFileInfo>
#include <QDir>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

namespace nx::storage {

Database::Database() {
    connName_ = QStringLiteral("nx_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
}

Database::~Database() {
    close();
}

bool Database::open(const QString& path, QString* error) {
    if (open_) close();
    QFileInfo fi(path);
    if (!fi.absoluteDir().exists()) fi.absoluteDir().mkpath(QStringLiteral("."));

    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connName_);
    db.setDatabaseName(path);
    if (!db.open()) {
        lastError_ = db.lastError().text();
        if (error) *error = lastError_;
        QSqlDatabase::removeDatabase(connName_);
        return false;
    }
    open_ = true;
    // 性能与并发：WAL 日志 + 外键
    exec(QStringLiteral("PRAGMA journal_mode=WAL;"));
    exec(QStringLiteral("PRAGMA synchronous=NORMAL;"));
    exec(QStringLiteral("PRAGMA foreign_keys=ON;"));
    migrate();
    return true;
}

void Database::close() {
    if (!open_) return;
    {
        QSqlDatabase db = QSqlDatabase::database(connName_, false);
        if (db.isOpen()) db.close();
    }
    QSqlDatabase::removeDatabase(connName_);
    open_ = false;
}

void Database::exec(const QString& sql) const {
    QSqlQuery q(QSqlDatabase::database(connName_));
    if (!q.exec(sql)) lastError_ = q.lastError().text();
}

void Database::migrate() {
    QSqlQuery q(QSqlDatabase::database(connName_));
    const QStringList stmts = {
        QStringLiteral("CREATE TABLE IF NOT EXISTS meta(key TEXT PRIMARY KEY, value TEXT)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS devices("
                       "device_id TEXT PRIMARY KEY, name TEXT, os TEXT, fingerprint TEXT, "
                       "last_ip TEXT, last_port INTEGER DEFAULT 0, last_seen INTEGER DEFAULT 0, "
                       "trusted INTEGER DEFAULT 0, latency_ms INTEGER DEFAULT 0, "
                       "bandwidth_mbps REAL DEFAULT 0)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS transfers("
                       "task_id TEXT PRIMARY KEY, direction INTEGER, peer_id TEXT, peer_name TEXT, "
                       "transfer_id TEXT, file_id TEXT, file_name TEXT, rel_path TEXT, "
                       "local_path TEXT, temp_path TEXT, size INTEGER, mtime INTEGER, "
                       "chunk_size INTEGER, total_chunks INTEGER, bitmap BLOB, state INTEGER, "
                       "priority INTEGER, bytes_done INTEGER, created_at INTEGER, updated_at INTEGER, "
                       "sha256 TEXT, merkle_root TEXT, chunk_hashes BLOB, error TEXT)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_transfers_file ON transfers(file_id)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_transfers_state ON transfers(state)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS history("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT, task_id TEXT, direction INTEGER, "
                       "peer_id TEXT, peer_name TEXT, file_name TEXT, rel_path TEXT, local_path TEXT, "
                       "size INTEGER, sha256 TEXT, status INTEGER, priority INTEGER, "
                       "started_at INTEGER, finished_at INTEGER, duration_ms INTEGER, "
                       "avg_speed REAL, error TEXT)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_history_finished ON history(finished_at)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS idx_history_name ON history(file_name)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS file_index("
                       "sha256 TEXT PRIMARY KEY, path TEXT, name TEXT, size INTEGER, "
                       "updated_at INTEGER)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS texts("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT, text TEXT, peer_id TEXT, "
                       "peer_name TEXT, direction INTEGER, created_at INTEGER)"),
    };
    for (const QString& s : stmts) {
        if (!q.exec(s)) lastError_ = q.lastError().text();
    }
}

// ---------------- 设备 ----------------

void Database::upsertDevice(const DeviceRecord& r) {
    if (!open_) return;
    QSqlQuery q(QSqlDatabase::database(connName_));
    q.prepare(QStringLiteral(
        "INSERT INTO devices(device_id,name,os,fingerprint,last_ip,last_port,last_seen,trusted,"
        "latency_ms,bandwidth_mbps) VALUES(?,?,?,?,?,?,?,?,?,?) "
        "ON CONFLICT(device_id) DO UPDATE SET name=excluded.name, os=excluded.os, "
        "fingerprint=CASE WHEN excluded.fingerprint<>'' THEN excluded.fingerprint ELSE devices.fingerprint END, "
        "last_ip=excluded.last_ip, last_port=excluded.last_port, last_seen=excluded.last_seen, "
        "trusted=MAX(devices.trusted, excluded.trusted), latency_ms=excluded.latency_ms, "
        "bandwidth_mbps=excluded.bandwidth_mbps"));
    q.addBindValue(r.deviceId);
    q.addBindValue(r.name);
    q.addBindValue(r.os);
    q.addBindValue(r.fingerprint);
    q.addBindValue(r.lastIp);
    q.addBindValue(r.lastPort);
    q.addBindValue(r.lastSeen);
    q.addBindValue(r.trusted ? 1 : 0);
    q.addBindValue(r.latencyMs);
    q.addBindValue(r.bandwidthMbps);
    if (!q.exec()) lastError_ = q.lastError().text();
}

std::optional<DeviceRecord> Database::device(const QString& deviceId) const {
    std::optional<DeviceRecord> out;
    if (!open_) return out;
    QSqlQuery q(QSqlDatabase::database(connName_));
    q.prepare(QStringLiteral("SELECT device_id,name,os,fingerprint,last_ip,last_port,last_seen,"
                             "trusted,latency_ms,bandwidth_mbps FROM devices WHERE device_id=?"));
    q.addBindValue(deviceId);
    if (q.exec() && q.next()) {
        DeviceRecord r;
        r.deviceId = q.value(0).toString();
        r.name = q.value(1).toString();
        r.os = q.value(2).toString();
        r.fingerprint = q.value(3).toString();
        r.lastIp = q.value(4).toString();
        r.lastPort = q.value(5).toInt();
        r.lastSeen = q.value(6).toLongLong();
        r.trusted = q.value(7).toInt() != 0;
        r.latencyMs = q.value(8).toInt();
        r.bandwidthMbps = q.value(9).toDouble();
        out = r;
    }
    return out;
}

QList<DeviceRecord> Database::devices() const {
    QList<DeviceRecord> out;
    if (!open_) return out;
    QSqlQuery q(QSqlDatabase::database(connName_));
    if (!q.exec(QStringLiteral("SELECT device_id,name,os,fingerprint,last_ip,last_port,last_seen,"
                               "trusted,latency_ms,bandwidth_mbps FROM devices ORDER BY last_seen DESC"))) {
        return out;
    }
    while (q.next()) {
        DeviceRecord r;
        r.deviceId = q.value(0).toString();
        r.name = q.value(1).toString();
        r.os = q.value(2).toString();
        r.fingerprint = q.value(3).toString();
        r.lastIp = q.value(4).toString();
        r.lastPort = q.value(5).toInt();
        r.lastSeen = q.value(6).toLongLong();
        r.trusted = q.value(7).toInt() != 0;
        r.latencyMs = q.value(8).toInt();
        r.bandwidthMbps = q.value(9).toDouble();
        out.append(r);
    }
    return out;
}

void Database::setTrusted(const QString& deviceId, bool trusted) {
    if (!open_) return;
    QSqlQuery q(QSqlDatabase::database(connName_));
    q.prepare(QStringLiteral("UPDATE devices SET trusted=? WHERE device_id=?"));
    q.addBindValue(trusted ? 1 : 0);
    q.addBindValue(deviceId);
    if (!q.exec()) lastError_ = q.lastError().text();
}

// ---------------- 传输任务 ----------------

void Database::saveTransfer(const TransferRecord& r) {
    if (!open_) return;
    QSqlQuery q(QSqlDatabase::database(connName_));
    q.prepare(QStringLiteral(
        "INSERT INTO transfers(task_id,direction,peer_id,peer_name,transfer_id,file_id,file_name,"
        "rel_path,local_path,temp_path,size,mtime,chunk_size,total_chunks,bitmap,state,priority,"
        "bytes_done,created_at,updated_at,sha256,merkle_root,chunk_hashes,error) "
        "VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?) "
        "ON CONFLICT(task_id) DO UPDATE SET state=excluded.state, priority=excluded.priority, "
        "bitmap=excluded.bitmap, bytes_done=excluded.bytes_done, updated_at=excluded.updated_at, "
        "local_path=excluded.local_path, temp_path=excluded.temp_path, error=excluded.error"));
    q.addBindValue(r.taskId);
    q.addBindValue(r.direction);
    q.addBindValue(r.peerId);
    q.addBindValue(r.peerName);
    q.addBindValue(r.transferId);
    q.addBindValue(r.fileId);
    q.addBindValue(r.fileName);
    q.addBindValue(r.relPath);
    q.addBindValue(r.localPath);
    q.addBindValue(r.tempPath);
    q.addBindValue(r.size);
    q.addBindValue(r.mtime);
    q.addBindValue(r.chunkSize);
    q.addBindValue(r.totalChunks);
    q.addBindValue(r.bitmap);
    q.addBindValue(r.state);
    q.addBindValue(r.priority);
    q.addBindValue(r.bytesDone);
    q.addBindValue(r.createdAt);
    q.addBindValue(r.updatedAt);
    q.addBindValue(r.sha256);
    q.addBindValue(r.merkleRoot);
    q.addBindValue(r.chunkHashes);
    q.addBindValue(r.error);
    if (!q.exec()) lastError_ = q.lastError().text();
}

void Database::removeTransfer(const QString& taskId) {
    if (!open_) return;
    QSqlQuery q(QSqlDatabase::database(connName_));
    q.prepare(QStringLiteral("DELETE FROM transfers WHERE task_id=?"));
    q.addBindValue(taskId);
    if (!q.exec()) lastError_ = q.lastError().text();
}

namespace {
TransferRecord readTransfer(const QSqlQuery& q) {
    TransferRecord r;
    r.taskId = q.value(0).toString();
    r.direction = q.value(1).toInt();
    r.peerId = q.value(2).toString();
    r.peerName = q.value(3).toString();
    r.transferId = q.value(4).toString();
    r.fileId = q.value(5).toString();
    r.fileName = q.value(6).toString();
    r.relPath = q.value(7).toString();
    r.localPath = q.value(8).toString();
    r.tempPath = q.value(9).toString();
    r.size = q.value(10).toLongLong();
    r.mtime = q.value(11).toLongLong();
    r.chunkSize = q.value(12).toInt();
    r.totalChunks = q.value(13).toInt();
    r.bitmap = q.value(14).toByteArray();
    r.state = q.value(15).toInt();
    r.priority = q.value(16).toInt();
    r.bytesDone = q.value(17).toLongLong();
    r.createdAt = q.value(18).toLongLong();
    r.updatedAt = q.value(19).toLongLong();
    r.sha256 = q.value(20).toString();
    r.merkleRoot = q.value(21).toString();
    r.chunkHashes = q.value(22).toByteArray();
    r.error = q.value(23).toString();
    return r;
}
const char* kTransferSelect =
    "SELECT task_id,direction,peer_id,peer_name,transfer_id,file_id,file_name,rel_path,local_path,"
    "temp_path,size,mtime,chunk_size,total_chunks,bitmap,state,priority,bytes_done,created_at,"
    "updated_at,sha256,merkle_root,chunk_hashes,error FROM transfers ";
} // namespace

std::optional<TransferRecord> Database::transfer(const QString& taskId) const {
    if (!open_) return std::nullopt;
    QSqlQuery q(QSqlDatabase::database(connName_));
    q.prepare(QString::fromLatin1(kTransferSelect) + QStringLiteral("WHERE task_id=?"));
    q.addBindValue(taskId);
    if (q.exec() && q.next()) return readTransfer(q);
    return std::nullopt;
}

std::optional<TransferRecord> Database::transferByFileId(const QString& fileId) const {
    if (!open_) return std::nullopt;
    QSqlQuery q(QSqlDatabase::database(connName_));
    q.prepare(QString::fromLatin1(kTransferSelect) +
              QStringLiteral("WHERE file_id=? AND direction=1 ORDER BY updated_at DESC LIMIT 1"));
    q.addBindValue(fileId);
    if (q.exec() && q.next()) return readTransfer(q);
    return std::nullopt;
}

QList<TransferRecord> Database::transfers() const {
    QList<TransferRecord> out;
    if (!open_) return out;
    QSqlQuery q(QSqlDatabase::database(connName_));
    if (!q.exec(QString::fromLatin1(kTransferSelect) + QStringLiteral("ORDER BY created_at ASC"))) return out;
    while (q.next()) out.append(readTransfer(q));
    return out;
}

// ---------------- 历史 ----------------

qint64 Database::addHistory(const HistoryRecord& r) {
    if (!open_) return -1;
    QSqlQuery q(QSqlDatabase::database(connName_));
    q.prepare(QStringLiteral(
        "INSERT INTO history(task_id,direction,peer_id,peer_name,file_name,rel_path,local_path,"
        "size,sha256,status,priority,started_at,finished_at,duration_ms,avg_speed,error) "
        "VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)"));
    q.addBindValue(r.taskId);
    q.addBindValue(r.direction);
    q.addBindValue(r.peerId);
    q.addBindValue(r.peerName);
    q.addBindValue(r.fileName);
    q.addBindValue(r.relPath);
    q.addBindValue(r.localPath);
    q.addBindValue(r.size);
    q.addBindValue(r.sha256);
    q.addBindValue(r.status);
    q.addBindValue(r.priority);
    q.addBindValue(r.startedAt);
    q.addBindValue(r.finishedAt);
    q.addBindValue(r.durationMs);
    q.addBindValue(r.avgSpeed);
    q.addBindValue(r.error);
    if (!q.exec()) {
        lastError_ = q.lastError().text();
        return -1;
    }
    return q.lastInsertId().toLongLong();
}

QList<HistoryRecord> Database::history(int limit) const {
    QList<HistoryRecord> out;
    if (!open_) return out;
    QSqlQuery q(QSqlDatabase::database(connName_));
    QString sql = QStringLiteral(
        "SELECT id,task_id,direction,peer_id,peer_name,file_name,rel_path,local_path,size,sha256,"
        "status,priority,started_at,finished_at,duration_ms,avg_speed,error FROM history "
        "ORDER BY finished_at DESC, id DESC");
    if (limit > 0) sql += QStringLiteral(" LIMIT %1").arg(limit);
    if (!q.exec(sql)) return out;
    while (q.next()) {
        HistoryRecord r;
        r.id = q.value(0).toLongLong();
        r.taskId = q.value(1).toString();
        r.direction = q.value(2).toInt();
        r.peerId = q.value(3).toString();
        r.peerName = q.value(4).toString();
        r.fileName = q.value(5).toString();
        r.relPath = q.value(6).toString();
        r.localPath = q.value(7).toString();
        r.size = q.value(8).toLongLong();
        r.sha256 = q.value(9).toString();
        r.status = q.value(10).toInt();
        r.priority = q.value(11).toInt();
        r.startedAt = q.value(12).toLongLong();
        r.finishedAt = q.value(13).toLongLong();
        r.durationMs = q.value(14).toLongLong();
        r.avgSpeed = q.value(15).toDouble();
        r.error = q.value(16).toString();
        out.append(r);
    }
    return out;
}

void Database::clearHistory() {
    if (!open_) return;
    exec(QStringLiteral("DELETE FROM history"));
}

// ---------------- 文件索引 ----------------

void Database::indexFile(const FileIndexRecord& r) {
    if (!open_ || r.sha256.isEmpty()) return;
    QSqlQuery q(QSqlDatabase::database(connName_));
    q.prepare(QStringLiteral("INSERT INTO file_index(sha256,path,name,size,updated_at) VALUES(?,?,?,?,?) "
                             "ON CONFLICT(sha256) DO UPDATE SET path=excluded.path, name=excluded.name, "
                             "size=excluded.size, updated_at=excluded.updated_at"));
    q.addBindValue(r.sha256);
    q.addBindValue(r.path);
    q.addBindValue(r.name);
    q.addBindValue(r.size);
    q.addBindValue(r.updatedAt);
    if (!q.exec()) lastError_ = q.lastError().text();
}

std::optional<FileIndexRecord> Database::findByHash(const QString& sha256) const {
    if (!open_ || sha256.isEmpty()) return std::nullopt;
    QSqlQuery q(QSqlDatabase::database(connName_));
    q.prepare(QStringLiteral("SELECT sha256,path,name,size,updated_at FROM file_index WHERE sha256=?"));
    q.addBindValue(sha256);
    if (q.exec() && q.next()) {
        FileIndexRecord r;
        r.sha256 = q.value(0).toString();
        r.path = q.value(1).toString();
        r.name = q.value(2).toString();
        r.size = q.value(3).toLongLong();
        r.updatedAt = q.value(4).toLongLong();
        return r;
    }
    return std::nullopt;
}

QList<FileIndexRecord> Database::fileIndex() const {
    QList<FileIndexRecord> out;
    if (!open_) return out;
    QSqlQuery q(QSqlDatabase::database(connName_));
    if (!q.exec(QStringLiteral("SELECT sha256,path,name,size,updated_at FROM file_index ORDER BY updated_at DESC"))) {
        return out;
    }
    while (q.next()) {
        FileIndexRecord r;
        r.sha256 = q.value(0).toString();
        r.path = q.value(1).toString();
        r.name = q.value(2).toString();
        r.size = q.value(3).toLongLong();
        r.updatedAt = q.value(4).toLongLong();
        out.append(r);
    }
    return out;
}

// ---------------- 文本 ----------------

qint64 Database::addText(const TextRecord& r) {
    if (!open_) return -1;
    QSqlQuery q(QSqlDatabase::database(connName_));
    q.prepare(QStringLiteral("INSERT INTO texts(text,peer_id,peer_name,direction,created_at) VALUES(?,?,?,?,?)"));
    q.addBindValue(r.text);
    q.addBindValue(r.peerId);
    q.addBindValue(r.peerName);
    q.addBindValue(r.direction);
    q.addBindValue(r.createdAt);
    if (!q.exec()) {
        lastError_ = q.lastError().text();
        return -1;
    }
    return q.lastInsertId().toLongLong();
}

QList<TextRecord> Database::texts(int limit) const {
    QList<TextRecord> out;
    if (!open_) return out;
    QSqlQuery q(QSqlDatabase::database(connName_));
    q.prepare(QStringLiteral("SELECT id,text,peer_id,peer_name,direction,created_at FROM texts "
                             "ORDER BY created_at DESC, id DESC LIMIT ?"));
    q.addBindValue(limit);
    if (!q.exec()) return out;
    while (q.next()) {
        TextRecord r;
        r.id = q.value(0).toLongLong();
        r.text = q.value(1).toString();
        r.peerId = q.value(2).toString();
        r.peerName = q.value(3).toString();
        r.direction = q.value(4).toInt();
        r.createdAt = q.value(5).toLongLong();
        out.append(r);
    }
    return out;
}

// ---------------- 设置 ----------------

QString Database::setting(const QString& key, const QString& def) const {
    if (!open_) return def;
    QSqlQuery q(QSqlDatabase::database(connName_));
    q.prepare(QStringLiteral("SELECT value FROM meta WHERE key=?"));
    q.addBindValue(key);
    if (q.exec() && q.next()) return q.value(0).toString();
    return def;
}

int Database::settingInt(const QString& key, int def) const {
    const QString v = setting(key);
    bool ok = false;
    const int n = v.toInt(&ok);
    return ok ? n : def;
}

qint64 Database::settingInt64(const QString& key, qint64 def) const {
    const QString v = setting(key);
    bool ok = false;
    const qint64 n = v.toLongLong(&ok);
    return ok ? n : def;
}

double Database::settingDouble(const QString& key, double def) const {
    const QString v = setting(key);
    bool ok = false;
    const double n = v.toDouble(&ok);
    return ok ? n : def;
}

bool Database::settingBool(const QString& key, bool def) const {
    const QString v = setting(key);
    if (v == QStringLiteral("1") || v.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0) return true;
    if (v == QStringLiteral("0") || v.compare(QStringLiteral("false"), Qt::CaseInsensitive) == 0) return false;
    return def;
}

void Database::setSetting(const QString& key, const QVariant& value) {
    if (!open_) return;
    QSqlQuery q(QSqlDatabase::database(connName_));
    q.prepare(QStringLiteral("INSERT INTO meta(key,value) VALUES(?,?) "
                             "ON CONFLICT(key) DO UPDATE SET value=excluded.value"));
    q.addBindValue(key);
    q.addBindValue(value.toString());
    if (!q.exec()) lastError_ = q.lastError().text();
}

} // namespace nx::storage
