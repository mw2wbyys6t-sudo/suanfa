#include "application/app_controller.hpp"

#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <cmath>

#include "algorithms/search.hpp"
#include "algorithms/sort.hpp"

namespace nx::app {

using namespace nx::engine;

namespace {

QString stateKind(int state) {
    switch (static_cast<TaskState>(state)) {
    case TaskState::Completed: return QStringLiteral("success");
    case TaskState::Failed: return QStringLiteral("danger");
    case TaskState::Cancelled: return QStringLiteral("muted");
    case TaskState::Paused: return QStringLiteral("warning");
    case TaskState::Transferring:
    case TaskState::Verifying: return QStringLiteral("accent");
    default: return QStringLiteral("info");
    }
}

QString relativeTime(qint64 ms) {
    if (ms <= 0) return QStringLiteral("--");
    const QDateTime t = QDateTime::fromMSecsSinceEpoch(ms);
    const QDate today = QDate::currentDate();
    if (t.date() == today) return QStringLiteral("今天 ") + t.toString(QStringLiteral("HH:mm"));
    if (t.date() == today.addDays(-1)) return QStringLiteral("昨天 ") + t.toString(QStringLiteral("HH:mm"));
    return t.toString(QStringLiteral("MM-dd HH:mm"));
}

QString sortFieldLabel(const QString& f) {
    if (f == QStringLiteral("name")) return QStringLiteral("文件名称");
    if (f == QStringLiteral("size")) return QStringLiteral("文件大小");
    if (f == QStringLiteral("time")) return QStringLiteral("传输时间");
    if (f == QStringLiteral("status")) return QStringLiteral("任务状态");
    if (f == QStringLiteral("speed")) return QStringLiteral("平均速度");
    if (f == QStringLiteral("direction")) return QStringLiteral("传输方向");
    return f;
}

QString sortAlgoLabel(const QString& a) {
    if (a == QStringLiteral("insertion")) return QStringLiteral("插入排序");
    if (a == QStringLiteral("quick")) return QStringLiteral("快速排序");
    if (a == QStringLiteral("merge")) return QStringLiteral("归并排序");
    if (a == QStringLiteral("adaptive")) return QStringLiteral("自适应选择");
    return a;
}

} // namespace

AppController::AppController(QObject* parent) : QObject(parent) {
    flushTimer_ = new QTimer(this);
    flushTimer_->setInterval(90);
    connect(flushTimer_, &QTimer::timeout, this, &AppController::onFlushTick);
    flushTimer_->start();
}

AppController::~AppController() {
    if (node_) node_->shutdown();
}

bool AppController::startNode(const QString& dataDir) {
    dataDir_ = dataDir.isEmpty()
                   ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                   : dataDir;
    if (dataDir_.isEmpty()) dataDir_ = QDir::homePath() + QStringLiteral("/.nexustransfer");
    QDir().mkpath(dataDir_);

    NodeConfig cfg;
    cfg.dataDir = dataDir_;
    // 预读已保存设置
    {
        storage::Database probe;
        if (probe.open(QDir(dataDir_).filePath(QStringLiteral("nexus.db")))) {
            cfg.acceptDir = probe.setting(QStringLiteral("settings.acceptDir"));
            cfg.maxConcurrentTasks = probe.settingInt(QStringLiteral("settings.maxConcurrent"), 2);
            cfg.rateLimitBytesPerSec =
                probe.settingInt64(QStringLiteral("settings.rateLimitKBps"), 0) * 1024;
            cfg.autoAccept = probe.settingBool(QStringLiteral("settings.autoAccept"), false);
            cfg.acceptText = probe.settingBool(QStringLiteral("settings.acceptText"), false);
            cfg.skipDuplicates = probe.settingBool(QStringLiteral("settings.skipDuplicates"), true);
            cfg.chunkSize = probe.settingInt(QStringLiteral("settings.chunkSizeKB"), 1024) * 1024;
            cfg.windowChunks = probe.settingInt(QStringLiteral("settings.windowChunks"), 16);
        }
        probe.close();
    }
    if (cfg.acceptDir.trimmed().isEmpty()) {
        QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        if (downloads.isEmpty() || !QDir(downloads).exists()) {
            cfg.acceptDir = QDir(dataDir_).filePath(QStringLiteral("received"));
        } else {
            cfg.acceptDir = QDir(downloads).filePath(QStringLiteral("NexusTransfer"));
        }
    }
    QDir().mkpath(cfg.acceptDir);
    QDir().mkpath(QDir(cfg.acceptDir).filePath(QStringLiteral(".nxincoming")));

    node_ = std::make_unique<TransferNode>();
    QString err;
    if (!node_->start(cfg, &err)) {
        emit toast(QStringLiteral("启动失败"), err, QStringLiteral("danger"));
        return false;
    }
    hookNodeSignals();
    refreshAll();
    return true;
}

void AppController::hookNodeSignals() {
    connect(node_.get(), &TransferNode::tasksChanged, this, &AppController::onTasksChanged);
    connect(node_.get(), &TransferNode::devicesChanged, this, &AppController::onDevicesChanged);
    connect(node_.get(), &TransferNode::historyChanged, this, &AppController::onHistoryChanged);
    connect(node_.get(), &TransferNode::logMessage, this, &AppController::onLog);
    connect(node_.get(), &TransferNode::offerReceived, this, &AppController::onOfferReceived);
    connect(node_.get(), &TransferNode::offerResolved, this, &AppController::onOfferResolved);
    connect(node_.get(), &TransferNode::textReceived, this, &AppController::onTextReceived);
    connect(node_.get(), &TransferNode::textsChanged, this, &AppController::refreshTexts,
            Qt::QueuedConnection);
    connect(node_.get(), &TransferNode::pairingRequested, this, &AppController::onPairingRequested);
    connect(node_.get(), &TransferNode::pairingFinished, this, &AppController::onPairingFinished);
    connect(node_.get(), &TransferNode::taskNotification, this, &AppController::onTaskNotification);
    connect(node_.get(), &TransferNode::peerConnected, this, &AppController::onPeerConnected);
    connect(node_.get(), &TransferNode::peerDisconnected, this, &AppController::onPeerDisconnected);
}

// ============================ 属性 ============================

QString AppController::deviceName() const { return node_ ? node_->deviceName() : QString(); }
QString AppController::deviceId() const { return node_ ? node_->deviceId() : QString(); }
QString AppController::fingerprint() const { return node_ ? node_->fingerprint() : QString(); }
QString AppController::acceptDir() const { return node_ ? node_->config().acceptDir : QString(); }
int AppController::transferPort() const { return node_ ? node_->transferPort() : 0; }
int AppController::onlineCount() const { return node_ ? node_->onlinePeerCount() : 0; }
bool AppController::discoveryEnabled() const { return node_ ? node_->config().enableDiscovery : false; }
QString AppController::dataDir() const { return dataDir_; }
bool AppController::autoAccept() const { return node_ && node_->config().autoAccept; }
bool AppController::acceptText() const { return node_ && node_->config().acceptText; }
bool AppController::skipDuplicates() const { return node_ && node_->config().skipDuplicates; }
int AppController::maxConcurrent() const { return node_ ? node_->config().maxConcurrentTasks : 2; }
int AppController::rateLimitKBps() const {
    return node_ ? static_cast<int>(node_->config().rateLimitBytesPerSec / 1024) : 0;
}
int AppController::chunkSizeKB() const { return node_ ? node_->config().chunkSize / 1024 : 1024; }
int AppController::windowChunks() const { return node_ ? node_->config().windowChunks : 16; }

void AppController::persistSetting(const QString& key, const QVariant& value) {
    if (node_ && node_->db().isOpen()) node_->db().setSetting(key, value);
}

void AppController::setDeviceName(const QString& name) {
    if (!node_ || name.trimmed().isEmpty() || name == node_->deviceName()) return;
    node_->setDeviceName(name);
    persistSetting(QStringLiteral("settings.deviceName"), node_->deviceName());
    emit infoChanged();
}

void AppController::setAcceptDir(const QString& dir) {
    if (!node_ || dir.isEmpty()) return;
    if (!QDir().mkpath(dir)) {
        emit toast(QStringLiteral("无法使用该目录"), dir, QStringLiteral("danger"));
        return;
    }
    node_->setAcceptDir(dir);
    QDir().mkpath(QDir(dir).filePath(QStringLiteral(".nxincoming")));
    persistSetting(QStringLiteral("settings.acceptDir"), dir);
    backStack_.clear();
    forwardStack_.clear();
    browseRel_.clear();
    refreshBrowse();
    refreshStorage();
    emit infoChanged();
}

void AppController::setAutoAccept(bool on) {
    if (!node_) return;
    node_->setAutoAccept(on);
    persistSetting(QStringLiteral("settings.autoAccept"), on);
    emit settingsChanged();
}

void AppController::setAcceptText(bool on) {
    if (!node_) return;
    node_->setAcceptText(on);
    persistSetting(QStringLiteral("settings.acceptText"), on);
    emit settingsChanged();
}

void AppController::setSkipDuplicates(bool on) {
    if (!node_) return;
    node_->setSkipDuplicates(on);
    persistSetting(QStringLiteral("settings.skipDuplicates"), on);
    emit settingsChanged();
}

void AppController::setMaxConcurrent(int n) {
    if (!node_) return;
    node_->setMaxConcurrent(n);
    persistSetting(QStringLiteral("settings.maxConcurrent"), node_->config().maxConcurrentTasks);
    emit settingsChanged();
}

void AppController::setRateLimitKBps(int kbps) {
    if (!node_) return;
    const int v = qMax(0, kbps);
    node_->setRateLimit(static_cast<qint64>(v) * 1024);
    persistSetting(QStringLiteral("settings.rateLimitKBps"), v);
    emit settingsChanged();
}

void AppController::setChunkSizeKB(int kb) {
    if (!node_) return;
    const int v = qBound(64, kb, 16384);
    persistSetting(QStringLiteral("settings.chunkSizeKB"), v);
    emit settingsChanged();
    emit toast(QStringLiteral("分块大小已保存"),
               QStringLiteral("新分块大小（%1 KB）将在应用重启后对新建任务生效").arg(v),
               QStringLiteral("info"));
}

void AppController::setWindowChunks(int n) {
    if (!node_) return;
    node_->setWindowChunks(n);
    persistSetting(QStringLiteral("settings.windowChunks"), node_->config().windowChunks);
    emit settingsChanged();
}

void AppController::setHistoryQuery(const QString& q) {
    if (historyQuery_ == q) return;
    historyQuery_ = q;
    applyHistoryView();
    emit historyChanged();
}

void AppController::setHistoryFilter(const QString& f) {
    if (historyFilter_ == f) return;
    historyFilter_ = f;
    applyHistoryView();
    emit historyChanged();
}

void AppController::setHistorySortField(const QString& f) {
    if (historySortField_ == f) return;
    historySortField_ = f;
    applyHistoryView();
    emit historyChanged();
}

void AppController::setHistorySortAlgo(const QString& a) {
    if (historySortAlgo_ == a) return;
    historySortAlgo_ = a;
    applyHistoryView();
    emit historyChanged();
}

void AppController::setHistorySortAsc(bool asc) {
    if (historySortAsc_ == asc) return;
    historySortAsc_ = asc;
    applyHistoryView();
    emit historyChanged();
}

void AppController::setHistorySearchMode(const QString& m) {
    if (historySearchMode_ == m) return;
    historySearchMode_ = (m == QStringLiteral("binary") || m == QStringLiteral("hash"))
                             ? m
                             : QStringLiteral("linear");
    applyHistoryView();
    emit historyChanged();
}

// ============================ 数据刷新 ============================

QVariantMap AppController::deviceToMap(const storage::DeviceRecord& d) const {
    QVariantMap m;
    const bool online = node_ && node_->isOnline(d.deviceId);
    m.insert("id", d.deviceId);
    m.insert("shortId", d.deviceId.left(8));
    m.insert("name", d.name.isEmpty() ? QStringLiteral("未知设备") : d.name);
    m.insert("os", d.os.isEmpty() ? QStringLiteral("Unknown") : d.os);
    m.insert("online", online);
    m.insert("discovered", node_ && node_->isDiscovered(d.deviceId));
    m.insert("trusted", d.trusted);
    m.insert("ip", d.lastIp);
    m.insert("port", d.lastPort);
    m.insert("latencyMs", d.latencyMs);
    m.insert("bandwidthMbps", d.bandwidthMbps);
    m.insert("fingerprintShort", d.fingerprint.left(16));
    m.insert("fingerprint", d.fingerprint);
    m.insert("lastSeenText", relativeTime(d.lastSeen));
    m.insert("addressText", d.lastPort > 0 ? QStringLiteral("%1:%2").arg(d.lastIp).arg(d.lastPort) : QStringLiteral("--"));
    int bars = 0;
    if (online) {
        if (d.latencyMs > 0 && d.latencyMs < 30) bars = 4;
        else if (d.latencyMs > 0 && d.latencyMs < 80) bars = 3;
        else if (d.latencyMs > 0) bars = 2;
        else bars = 3; // 刚连接尚未测得 RTT
    }
    m.insert("signalBars", bars);
    return m;
}

void AppController::refreshDevices() {
    if (!node_) return;
    QVariantList list;
    for (const storage::DeviceRecord& d : node_->devices()) list.append(deviceToMap(d));
    devices_ = list;
    emit devicesChanged();
}

void AppController::refreshTasks() {
    if (!node_) return;
    QVariantList list;
    for (const TaskInfo& t : node_->tasks()) {
        QVariantMap m;
        m.insert("taskId", t.taskId);
        m.insert("shortId", t.taskId.left(8));
        m.insert("transferId", t.transferId);
        m.insert("fileId", t.fileId);
        m.insert("peerId", t.peerId);
        m.insert("peerName", t.peerName);
        m.insert("direction", t.direction);
        m.insert("directionName", t.direction == 0 ? QStringLiteral("发送") : QStringLiteral("接收"));
        m.insert("fileName", t.fileName);
        m.insert("relPath", t.relPath);
        m.insert("localPath", t.localPath);
        m.insert("size", t.size);
        m.insert("sizeText", formatBytes(t.size));
        m.insert("chunkSize", t.chunkSize);
        m.insert("totalChunks", t.totalChunks);
        m.insert("chunksDone", t.chunksDone);
        m.insert("state", t.state);
        m.insert("stateName", t.stateName);
        m.insert("stateKind", stateKind(t.state));
        m.insert("priority", t.priority);
        m.insert("priorityName", QStringList{QStringLiteral("低"), QStringLiteral("普通"), QStringLiteral("高"),
                                              QStringLiteral("紧急")}
                                       .value(qBound(0, t.priority, 3)));
        m.insert("bytesDone", t.bytesDone);
        m.insert("bytesDoneText", formatBytes(t.bytesDone));
        m.insert("speedBps", t.speedBps);
        m.insert("speedText", formatSpeed(t.speedBps));
        const double progress = t.size > 0 ? qBound(0.0, static_cast<double>(t.bytesDone) / static_cast<double>(t.size), 1.0)
                                           : (t.state == static_cast<int>(TaskState::Completed) ? 1.0 : 0.0);
        m.insert("progress", progress);
        m.insert("etaText", t.etaSeconds >= 0 ? formatDuration(static_cast<qint64>(t.etaSeconds * 1000.0))
                                               : QStringLiteral("--"));
        m.insert("error", t.error);
        m.insert("note", t.note);
        m.insert("createdAt", t.createdAt);
        m.insert("finishedAt", t.finishedAt);
        m.insert("resumable", t.resumable);
        m.insert("createdText", relativeTime(t.createdAt));
        list.append(m);
    }
    tasks_ = list;
    emit tasksChanged();
}

void AppController::rebuildHistoryIndex() {
    historyShaIndex_.clear();
    historyNameIndex_.clear();
    for (std::size_t i = 0; i < historyCache_.size(); ++i) {
        const storage::HistoryRecord& h = historyCache_[i];
        if (!h.sha256.isEmpty()) historyShaIndex_.insertOrAssign(toStd(h.sha256.toLower()), static_cast<int>(i));
        if (!h.fileName.isEmpty()) historyNameIndex_.insertOrAssign(toStd(h.fileName.toLower()), static_cast<int>(i));
    }
}

void AppController::refreshHistory() {
    historyCache_.clear();
    if (node_) {
        for (const storage::HistoryRecord& h : node_->history(1000)) historyCache_.pushBack(h);
    }
    rebuildHistoryIndex();
    applyHistoryView();
    emit historyChanged();
}

void AppController::applyHistoryView() {
    // 1) 状态筛选
    ds::ArrayList<storage::HistoryRecord> filtered;
    for (std::size_t i = 0; i < historyCache_.size(); ++i) {
        const storage::HistoryRecord& h = historyCache_[i];
        bool keep = true;
        if (historyFilter_ == QStringLiteral("completed")) keep = h.status == static_cast<int>(TaskState::Completed);
        else if (historyFilter_ == QStringLiteral("failed")) keep = h.status == static_cast<int>(TaskState::Failed);
        else if (historyFilter_ == QStringLiteral("cancelled")) keep = h.status == static_cast<int>(TaskState::Cancelled);
        else if (historyFilter_ == QStringLiteral("send")) keep = h.direction == 0;
        else if (historyFilter_ == QStringLiteral("receive")) keep = h.direction == 1;
        if (keep) filtered.pushBack(h);
    }

    // 2) 查找（顺序 / 二分 / 哈希）—— 真实执行自研查找算法并统计比较次数
    ds::ArrayList<storage::HistoryRecord> result;
    const QString q = historyQuery_.trimmed();
    QString searchAlgoName = QStringLiteral("未搜索");
    long long searchComparisons = 0;
    double searchElapsedMs = 0.0;
    if (q.isEmpty()) {
        result = filtered;
    } else {
        QElapsedTimer timer;
        timer.start();
        if (historySearchMode_ == QStringLiteral("hash")) {
            searchAlgoName = QStringLiteral("哈希查找（HashMap 链地址法）");
            const std::string key = toStd(q.toLower());
            bool found = false;
            ++searchComparisons;
            if (q.size() == 64) {
                if (const int* idx = historyShaIndex_.find(key)) {
                    result.pushBack(historyCache_[static_cast<std::size_t>(*idx)]);
                    found = true;
                }
            }
            if (!found) {
                ++searchComparisons;
                if (const int* idx = historyNameIndex_.find(key)) {
                    const int last = *idx;
                    // 同一文件名可能有多条历史：沿文件名索引收集（线性扫描同键记录）
                    for (std::size_t i = 0; i < historyCache_.size(); ++i) {
                        if (historyCache_[i].fileName.compare(q, Qt::CaseInsensitive) == 0) {
                            result.pushBack(historyCache_[i]);
                        }
                    }
                    (void)last;
                }
            }
        } else if (historySearchMode_ == QStringLiteral("binary")) {
            searchAlgoName = QStringLiteral("二分查找（归并排序 + lowerBound）");
            // 二分前提：按文件名有序。使用真实归并排序构造有序副本，再用 lowerBound 定位前缀区间
            ds::ArrayList<storage::HistoryRecord> sorted = filtered;
            auto lessRec = [](const storage::HistoryRecord& a, const storage::HistoryRecord& b) {
                return a.fileName.toLower() < b.fileName.toLower();
            };
            algo::mergeSort(sorted, lessRec);
            struct RecKeyLess {
                bool operator()(const storage::HistoryRecord& r, const QString& key) const {
                    return r.fileName.toLower() < key;
                }
            };
            const QString prefix = q.toLower();
            const auto lb = algo::lowerBound(sorted, prefix, RecKeyLess{});
            searchComparisons += lb.comparisons;
            for (std::size_t i = static_cast<std::size_t>(qMax(0, lb.index)); i < sorted.size(); ++i) {
                ++searchComparisons;
                if (!sorted[i].fileName.toLower().startsWith(prefix)) break;
                result.pushBack(sorted[i]);
            }
        } else {
            searchAlgoName = QStringLiteral("顺序查找");
            const QString needle = q.toLower();
            for (std::size_t i = 0; i < filtered.size(); ++i) {
                ++searchComparisons;
                if (filtered[i].fileName.toLower().contains(needle)) result.pushBack(filtered[i]);
            }
        }
        searchElapsedMs = static_cast<double>(timer.nsecsElapsed()) / 1e6;
    }

    // 3) 排序（插入 / 快速 / 归并 / 自适应）—— 真实执行自研排序算法
    const QString field = historySortField_;
    const bool asc = historySortAsc_;
    auto cmpField = [field](const storage::HistoryRecord& a, const storage::HistoryRecord& b) -> int {
        if (field == QStringLiteral("name")) {
            const int c = QString::compare(a.fileName, b.fileName, Qt::CaseInsensitive);
            return c < 0 ? -1 : (c > 0 ? 1 : 0);
        }
        if (field == QStringLiteral("size")) return a.size < b.size ? -1 : (a.size > b.size ? 1 : 0);
        if (field == QStringLiteral("status")) return a.status < b.status ? -1 : (a.status > b.status ? 1 : 0);
        if (field == QStringLiteral("speed")) return a.avgSpeed < b.avgSpeed ? -1 : (a.avgSpeed > b.avgSpeed ? 1 : 0);
        if (field == QStringLiteral("direction")) return a.direction < b.direction ? -1 : (a.direction > b.direction ? 1 : 0);
        return a.finishedAt < b.finishedAt ? -1 : (a.finishedAt > b.finishedAt ? 1 : 0);
    };
    auto less = [&cmpField, asc](const storage::HistoryRecord& a, const storage::HistoryRecord& b) {
        const int c = cmpField(a, b);
        if (c != 0) return asc ? c < 0 : c > 0;
        return asc ? a.id < b.id : a.id > b.id; // 次级键保证顺序确定（稳定）
    };
    algo::SortStats ss;
    const QString algoKey = historySortAlgo_;
    if (algoKey == QStringLiteral("insertion")) ss = algo::insertionSort(result, less);
    else if (algoKey == QStringLiteral("quick")) ss = algo::quickSort(result, less);
    else if (algoKey == QStringLiteral("merge")) ss = algo::mergeSort(result, less);
    else ss = algo::adaptiveSort(result, less, field == QStringLiteral("name"));

    QVariantList view;
    for (std::size_t i = 0; i < result.size(); ++i) {
        const storage::HistoryRecord& h = result[i];
        QVariantMap m;
        m.insert("id", h.id);
        m.insert("taskId", h.taskId);
        m.insert("direction", h.direction);
        m.insert("directionName", h.direction == 0 ? QStringLiteral("发送") : QStringLiteral("接收"));
        m.insert("peerName", h.peerName);
        m.insert("fileName", h.fileName);
        m.insert("relPath", h.relPath);
        m.insert("localPath", h.localPath);
        m.insert("size", h.size);
        m.insert("sizeText", formatBytes(h.size));
        m.insert("sha256", h.sha256);
        m.insert("status", h.status);
        m.insert("statusName", taskStateName(static_cast<TaskState>(h.status)));
        m.insert("statusKind", stateKind(h.status));
        m.insert("priority", h.priority);
        m.insert("startedAt", h.startedAt);
        m.insert("finishedAt", h.finishedAt);
        m.insert("timeText", relativeTime(h.finishedAt));
        m.insert("durationMs", h.durationMs);
        m.insert("durationText", formatDuration(h.durationMs));
        m.insert("avgSpeed", h.avgSpeed);
        m.insert("speedText", formatSpeed(h.avgSpeed));
        m.insert("error", h.error);
        m.insert("fileExists", h.direction == 1 && !h.localPath.isEmpty() && QFileInfo::exists(h.localPath));
        view.append(m);
    }
    historyView_ = view;

    lastSortInfo_ = QVariantMap{
        {"field", field},
        {"fieldLabel", sortFieldLabel(field)},
        {"algorithm", QString::fromStdString(ss.algorithm)},
        {"algorithmName", sortAlgoLabel(algoKey) +
                              (algoKey == QStringLiteral("adaptive")
                                   ? QStringLiteral(" → ") + QString::fromStdString(ss.algorithm)
                                   : QString())},
        {"n", static_cast<int>(ss.n)},
        {"comparisons", static_cast<qlonglong>(ss.comparisons)},
        {"moves", static_cast<qlonglong>(ss.moves)},
        {"elapsedMs", ss.elapsedMs},
        {"ascending", asc},
    };
    lastSearchInfo_ = QVariantMap{
        {"mode", historySearchMode_},
        {"algorithmName", searchAlgoName},
        {"query", q},
        {"comparisons", static_cast<qlonglong>(searchComparisons)},
        {"results", static_cast<int>(result.size())},
        {"elapsedMs", searchElapsedMs},
        {"total", static_cast<int>(historyCache_.size())},
    };
}

void AppController::refreshTexts() {
    QVariantList list;
    if (node_) {
        for (const storage::TextRecord& r : node_->db().texts(100)) {
            QVariantMap m;
            m.insert("id", r.id);
            m.insert("text", r.text);
            m.insert("peerName", r.peerName);
            m.insert("direction", r.direction);
            m.insert("directionName", r.direction == 0 ? QStringLiteral("发送") : QStringLiteral("接收"));
            m.insert("timeText", relativeTime(r.createdAt));
            m.insert("createdAt", r.createdAt);
            m.insert("preview", r.text.left(120));
            list.append(m);
        }
    }
    texts_ = list;
    emit textsChanged();
}

void AppController::refreshOverview() {
    QVariantMap m;
    int active = 0, sending = 0, receiving = 0, paused = 0;
    double totalSpeed = 0.0;
    if (node_) {
        for (const TaskInfo& t : node_->tasks()) {
            if (t.state == static_cast<int>(TaskState::Paused)) ++paused;
            else if (t.state == static_cast<int>(TaskState::Transferring) ||
                     t.state == static_cast<int>(TaskState::Verifying) ||
                     t.state == static_cast<int>(TaskState::Queued) ||
                     t.state == static_cast<int>(TaskState::Preparing) ||
                     t.state == static_cast<int>(TaskState::WaitingAccept)) {
                ++active;
                totalSpeed += t.speedBps;
            }
            if (t.direction == 0) ++sending;
            else ++receiving;
        }
    }
    int completed = 0, failed = 0, receivedCount = 0;
    qint64 receivedBytes = 0;
    for (std::size_t i = 0; i < historyCache_.size(); ++i) {
        const storage::HistoryRecord& h = historyCache_[i];
        if (h.status == static_cast<int>(TaskState::Completed)) {
            ++completed;
            if (h.direction == 1) {
                ++receivedCount;
                receivedBytes += h.size;
            }
        } else if (h.status == static_cast<int>(TaskState::Failed)) {
            ++failed;
        }
    }
    m.insert("onlineCount", node_ ? node_->onlinePeerCount() : 0);
    m.insert("deviceCount", devices_.size());
    m.insert("activeTasks", active);
    m.insert("sendingTasks", sending);
    m.insert("receivingTasks", receiving);
    m.insert("pausedTasks", paused);
    m.insert("totalSpeed", totalSpeed);
    m.insert("totalSpeedText", formatSpeed(totalSpeed));
    m.insert("completedCount", completed);
    m.insert("failedCount", failed);
    m.insert("receivedCount", receivedCount);
    m.insert("receivedBytesText", formatBytes(receivedBytes));
    m.insert("pendingOfferCount", pendingOffer_.isEmpty() ? 0 : 1);
    m.insert("port", node_ ? node_->transferPort() : 0);
    m.insert("fingerprintShort", node_ ? node_->fingerprint().left(16) : QString());
    m.insert("name", deviceName());
    overview_ = m;
    emit overviewChanged();
}

void AppController::refreshStorage() {
    QVariantMap m;
    if (!node_) return;
    const QStorageInfo si(node_->config().acceptDir);
    m.insert("acceptDir", node_->config().acceptDir);
    m.insert("freeBytes", static_cast<qlonglong>(si.bytesAvailable()));
    m.insert("totalBytes", static_cast<qlonglong>(si.bytesTotal()));
    m.insert("freeText", formatBytes(si.bytesAvailable()));
    m.insert("totalText", formatBytes(si.bytesTotal()));
    m.insert("usedPercent", si.bytesTotal() > 0
                                ? static_cast<double>(si.bytesTotal() - si.bytesAvailable()) /
                                      static_cast<double>(si.bytesTotal())
                                : 0.0);
    // 接收目录统计（限制扫描数量，避免大目录阻塞界面）
    qint64 dirFiles = 0;
    qint64 dirBytes = 0;
    ds::Stack<QString> stack;
    stack.push(node_->config().acceptDir);
    QStringList visited;
    int scanned = 0;
    while (!stack.empty() && scanned < 4000) {
        auto cur = stack.pop();
        if (!cur) break;
        const QFileInfoList entries = QDir(*cur).entryInfoList(
            QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
        for (const QFileInfo& fi : entries) {
            if (fi.fileName() == QStringLiteral(".nxincoming")) continue;
            if (++scanned > 4000) break;
            if (fi.isDir()) stack.push(fi.absoluteFilePath());
            else {
                ++dirFiles;
                dirBytes += fi.size();
            }
        }
    }
    qint64 tempCount = 0;
    qint64 tempBytes = 0;
    const QFileInfoList temps = QDir(QDir(node_->config().acceptDir).filePath(QStringLiteral(".nxincoming")))
                                    .entryInfoList(QStringList{QStringLiteral("*.nxpart")}, QDir::Files);
    for (const QFileInfo& fi : temps) {
        ++tempCount;
        tempBytes += fi.size();
    }
    const QFileInfo dbInfo(QDir(dataDir_).filePath(QStringLiteral("nexus.db")));
    m.insert("receivedFiles", dirFiles);
    m.insert("receivedBytes", dirBytes);
    m.insert("receivedBytesText", formatBytes(dirBytes));
    m.insert("tempFiles", tempCount);
    m.insert("tempBytesText", formatBytes(tempBytes));
    m.insert("dbBytesText", formatBytes(dbInfo.exists() ? dbInfo.size() : 0));
    m.insert("historyCount", static_cast<int>(historyCache_.size()));
    storageInfo_ = m;
    emit storageChanged();
}

void AppController::refreshBrowse() {
    QVariantList entries;
    if (node_) {
        const QString base = node_->config().acceptDir;
        const QString abs = browseRel_.isEmpty() ? base : base + QLatin1Char('/') + browseRel_;
        const QFileInfoList list = QDir(abs).entryInfoList(
            QDir::AllEntries | QDir::NoDotAndDotDot | QDir::NoSymLinks,
            QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);
        for (const QFileInfo& fi : list) {
            if (fi.fileName() == QStringLiteral(".nxincoming")) continue;
            QVariantMap m;
            m.insert("name", fi.fileName());
            m.insert("relPath", browseRel_.isEmpty() ? fi.fileName() : browseRel_ + QLatin1Char('/') + fi.fileName());
            m.insert("absPath", fi.absoluteFilePath());
            m.insert("isDir", fi.isDir());
            m.insert("size", fi.size());
            m.insert("sizeText", fi.isDir() ? QStringLiteral("文件夹") : formatBytes(fi.size()));
            m.insert("modifiedText", relativeTime(fi.lastModified().toMSecsSinceEpoch()));
            m.insert("ext", fi.isDir() ? QString() : fi.suffix().toLower());
            entries.append(m);
        }
        browsePath_ = QStringLiteral("/") + (browseRel_.isEmpty() ? QStringLiteral("接收目录") : browseRel_);
    }
    browseEntries_ = entries;
    emit browseChanged();
}

// ============================ 槽：引擎信号 ============================

void AppController::scheduleFlush() {
    // flushTimer_ 持续运行，这里仅置脏标记（节流到 ~11Hz）
    tasksDirty_ = true;
    overviewDirty_ = true;
}

void AppController::onFlushTick() {
    if (tasksDirty_) {
        tasksDirty_ = false;
        refreshTasks();
    }
    if (devicesDirty_) {
        devicesDirty_ = false;
        refreshDevices();
    }
    if (overviewDirty_) {
        overviewDirty_ = false;
        refreshOverview();
    }
}

void AppController::onTasksChanged() { scheduleFlush(); }

void AppController::onDevicesChanged() { devicesDirty_ = true; }

void AppController::onHistoryChanged() {
    refreshHistory();
    refreshStorage();
    overviewDirty_ = true;
}

void AppController::onLog(const QString& level, const QString& message) {
    QVariantMap m;
    m.insert("time", QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")));
    m.insert("level", level);
    m.insert("message", message);
    logs_.append(m);
    while (logs_.size() > 300) logs_.removeFirst();
    emit logsChanged();
}

void AppController::onOfferReceived(const QString& transferId) {
    if (!node_) return;
    for (const PendingOffer& o : node_->pendingOffers()) {
        if (o.transferId != transferId) continue;
        QVariantMap m;
        m.insert("transferId", o.transferId);
        m.insert("shortId", o.transferId.left(8));
        m.insert("peerId", o.peerId);
        m.insert("peerName", o.peerName);
        m.insert("isDir", o.isDir);
        m.insert("rootName", o.rootName);
        m.insert("fileCount", o.fileCount);
        m.insert("totalSize", o.totalSize);
        m.insert("totalSizeText", formatBytes(o.totalSize));
        QVariantList items;
        for (const OfferItem& it : o.items) {
            QVariantMap im;
            im.insert("relPath", it.relPath);
            im.insert("size", it.size);
            im.insert("sizeText", formatBytes(it.size));
            im.insert("totalChunks", it.totalChunks);
            im.insert("sha256Short", it.sha256.left(16));
            items.append(im);
        }
        m.insert("items", items);
        pendingOffer_ = m;
        emit pendingChanged();
        return;
    }
}

void AppController::onOfferResolved(const QString& transferId, bool accepted) {
    Q_UNUSED(transferId);
    Q_UNUSED(accepted);
    if (!node_) return;
    if (node_->pendingOffers().isEmpty()) {
        pendingOffer_ = QVariantMap();
        emit pendingChanged();
    }
    overviewDirty_ = true;
}

void AppController::onTextReceived(const QString& requestId) {
    if (!node_) return;
    for (const PendingText& t : node_->pendingTexts()) {
        if (t.requestId != requestId) continue;
        pendingText_ = QVariantMap{{"requestId", t.requestId},
                                   {"peerId", t.peerId},
                                   {"peerName", t.peerName},
                                   {"text", t.text},
                                   {"timeText", relativeTime(t.receivedAt)}};
        emit pendingChanged();
        return;
    }
}

void AppController::onPairingRequested(const QString& peerId, const QString& name, const QString& code) {
    pairingPrompt_ = QVariantMap{{"peerId", peerId},
                                 {"peerName", name},
                                 {"code", code},
                                 {"shortId", peerId.left(8)}};
    emit pendingChanged();
    emit pairingRequestedSignal(peerId);
}

void AppController::onPairingFinished(const QString& peerId, bool ok, const QString& message) {
    if (!pairingPrompt_.isEmpty() && pairingPrompt_.value("peerId").toString() == peerId) {
        pairingPrompt_ = QVariantMap();
        emit pendingChanged();
    }
    emit toast(ok ? QStringLiteral("配对成功") : QStringLiteral("配对失败"), message,
               ok ? QStringLiteral("success") : QStringLiteral("warning"));
    devicesDirty_ = true;
}

void AppController::onTaskNotification(const QString& taskId, const QString& title, const QString& message) {
    Q_UNUSED(taskId);
    const QString level = title.contains(QStringLiteral("失败")) ? QStringLiteral("danger")
                                                                : QStringLiteral("success");
    emit toast(title, message, level);
}

void AppController::onPeerConnected(const QString& peerId) {
    QString name = peerId.left(8);
    for (const QVariant& v : devices_) {
        const QVariantMap d = v.toMap();
        if (d.value("id").toString() == peerId) name = d.value("name").toString();
    }
    emit toast(QStringLiteral("设备已连接"), name + QStringLiteral(" 已建立加密连接（TLS）"),
               QStringLiteral("success"));
    devicesDirty_ = true;
    overviewDirty_ = true;
}

void AppController::onPeerDisconnected(const QString& peerId) {
    emit toast(QStringLiteral("连接已断开"), QStringLiteral("与设备 %1 的连接中断，进行中的任务已暂停，重连后可续传").arg(peerId.left(8)),
               QStringLiteral("warning"));
    devicesDirty_ = true;
    overviewDirty_ = true;
}

// ============================ 设备操作 ============================

void AppController::connectToDevice(const QString& deviceId) {
    if (!node_) return;
    if (!node_->connectToDevice(deviceId)) {
        emit toast(QStringLiteral("无法连接"), QStringLiteral("缺少设备地址信息，请使用手动连接"), QStringLiteral("warning"));
    }
}

void AppController::connectManual(const QString& host, const QString& port) {
    if (!node_) return;
    bool ok = false;
    const int p = port.toInt(&ok);
    if (host.trimmed().isEmpty() || !ok || p <= 0 || p > 65535) {
        emit toast(QStringLiteral("参数无效"), QStringLiteral("请输入正确的 IP 地址与端口"), QStringLiteral("warning"));
        return;
    }
    node_->connectTo(host.trimmed(), static_cast<quint16>(p));
}

void AppController::disconnectPeer(const QString& peerId) {
    if (node_) node_->disconnectPeer(peerId);
}

void AppController::forgetDevice(const QString& peerId) {
    if (!node_) return;
    node_->forgetDevice(peerId);
    emit toast(QStringLiteral("已移除设备"), QStringLiteral("已取消对该设备的信任"), QStringLiteral("info"));
    devicesDirty_ = true;
}

void AppController::refreshAll() {
    devicesDirty_ = true;
    tasksDirty_ = true;
    overviewDirty_ = true;
    if (node_) {
        refreshDevices();
        refreshTasks();
        refreshHistory();
        refreshTexts();
        refreshOverview();
        refreshStorage();
        refreshBrowse();
    }
}

// ============================ 发送 ============================

QString AppController::localPathOf(const QString& urlText) const {
    if (urlText.startsWith(QStringLiteral("file:"), Qt::CaseInsensitive)) {
        return QUrl(urlText).toLocalFile();
    }
    return urlText;
}

bool AppController::sendFiles(const QString& peerId, const QVariantList& urls) {
    if (!node_) return false;
    if (!node_->isOnline(peerId)) {
        emit toast(QStringLiteral("设备未连接"), QStringLiteral("请先连接目标设备"), QStringLiteral("warning"));
        return false;
    }
    QStringList paths;
    for (const QVariant& v : urls) {
        const QString p = localPathOf(v.toString());
        if (!p.isEmpty()) paths << p;
    }
    if (paths.isEmpty()) return false;
    const QStringList ids = node_->sendFiles(peerId, paths);
    if (ids.isEmpty()) {
        emit toast(QStringLiteral("无法发送"), QStringLiteral("没有可发送的文件"), QStringLiteral("warning"));
        return false;
    }
    emit toast(QStringLiteral("已加入发送队列"), QStringLiteral("%1 个文件等待对方确认").arg(ids.size()),
               QStringLiteral("info"));
    tasksDirty_ = true;
    return true;
}

bool AppController::sendFolder(const QString& peerId, const QString& urlText) {
    if (!node_) return false;
    if (!node_->isOnline(peerId)) {
        emit toast(QStringLiteral("设备未连接"), QStringLiteral("请先连接目标设备"), QStringLiteral("warning"));
        return false;
    }
    const QString path = localPathOf(urlText);
    const QStringList ids = node_->sendFolder(peerId, path);
    if (ids.isEmpty()) {
        emit toast(QStringLiteral("无法发送文件夹"), QStringLiteral("文件夹为空或不可读"), QStringLiteral("warning"));
        return false;
    }
    emit toast(QStringLiteral("已加入发送队列"), QStringLiteral("文件夹内 %1 个文件等待确认").arg(ids.size()),
               QStringLiteral("info"));
    tasksDirty_ = true;
    return true;
}

bool AppController::sendText(const QString& peerId, const QString& text) {
    if (!node_) return false;
    if (text.trimmed().isEmpty()) return false;
    if (!node_->isOnline(peerId)) {
        emit toast(QStringLiteral("设备未连接"), QStringLiteral("请先连接目标设备"), QStringLiteral("warning"));
        return false;
    }
    const bool ok = node_->sendText(peerId, text);
    emit toast(ok ? QStringLiteral("文本已发送") : QStringLiteral("发送失败"), QStringLiteral("剪贴板文本已加密发送"),
               ok ? QStringLiteral("success") : QStringLiteral("danger"));
    if (ok) refreshTexts();
    return ok;
}

// ============================ 接收确认 ============================

void AppController::acceptOffer(const QString& transferId) {
    if (node_) node_->respondOffer(transferId, true);
    pendingOffer_ = QVariantMap();
    emit pendingChanged();
}

void AppController::rejectOffer(const QString& transferId) {
    if (node_) node_->respondOffer(transferId, false);
    pendingOffer_ = QVariantMap();
    emit pendingChanged();
}

void AppController::acceptText(const QString& requestId) {
    if (node_) node_->respondText(requestId, true);
    pendingText_ = QVariantMap();
    emit pendingChanged();
    refreshTexts();
}

void AppController::rejectText(const QString& requestId) {
    if (node_) node_->respondText(requestId, false);
    pendingText_ = QVariantMap();
    emit pendingChanged();
}

void AppController::acceptPairing(const QString& peerId) {
    if (node_) node_->confirmPairing(peerId, true);
    pairingPrompt_ = QVariantMap();
    emit pendingChanged();
}

void AppController::rejectPairing(const QString& peerId) {
    if (node_) node_->confirmPairing(peerId, false);
    pairingPrompt_ = QVariantMap();
    emit pendingChanged();
}

// ============================ 任务控制 ============================

void AppController::pauseTask(const QString& taskId) {
    if (!node_) return;
    if (!node_->pauseTask(taskId)) emit toast(QStringLiteral("无法暂停"), QStringLiteral("任务当前状态不支持暂停"), QStringLiteral("warning"));
    tasksDirty_ = true;
}

void AppController::resumeTask(const QString& taskId) {
    if (!node_) return;
    if (!node_->resumeTask(taskId)) {
        emit toast(QStringLiteral("无法恢复"), QStringLiteral("请确认设备已连接后重试"), QStringLiteral("warning"));
    }
    tasksDirty_ = true;
}

void AppController::cancelTask(const QString& taskId) {
    if (!node_) return;
    if (node_->cancelTask(taskId)) {
        emit toast(QStringLiteral("任务已取消"), QStringLiteral("临时文件已清理，此操作不可撤销"), QStringLiteral("info"));
    }
    tasksDirty_ = true;
}

void AppController::setTaskPriority(const QString& taskId, int priority) {
    if (!node_) return;
    node_->setTaskPriority(taskId, priority);
    tasksDirty_ = true;
}

void AppController::cancelAllTasks() {
    if (!node_) return;
    const QStringList ids = [&]() {
        QStringList out;
        for (const TaskInfo& t : node_->tasks()) out << t.taskId;
        return out;
    }();
    for (const QString& id : ids) node_->cancelTask(id);
    tasksDirty_ = true;
}

// ============================ 历史与文件 ============================

void AppController::clearHistory() {
    if (!node_) return;
    node_->db().clearHistory();
    // 同步清空内存历史链表
    refreshHistory();
    refreshStorage();
    emit toast(QStringLiteral("历史已清空"), QStringLiteral("仅清除历史记录，不会删除已接收的文件"), QStringLiteral("info"));
}

void AppController::openLocalFile(const QString& path) {
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        emit toast(QStringLiteral("文件不存在"), path, QStringLiteral("warning"));
        return;
    }
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path))) {
        emit toast(QStringLiteral("无法打开文件"), QStringLiteral("系统未找到可用的打开方式"), QStringLiteral("warning"));
    }
}

void AppController::openLocalFolder(const QString& path) {
    QString dir = path;
    const QFileInfo fi(path);
    if (fi.exists() && !fi.isDir()) dir = fi.absolutePath();
    if (dir.isEmpty() || !QDir(dir).exists()) {
        emit toast(QStringLiteral("目录不存在"), path, QStringLiteral("warning"));
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

void AppController::copyToClipboard(const QString& text) {
    if (QClipboard* cb = QGuiApplication::clipboard()) cb->setText(text);
    emit toast(QStringLiteral("已复制到剪贴板"), QStringLiteral("内容已复制"), QStringLiteral("info"));
}

QString AppController::clipboardText() const {
    if (QClipboard* cb = QGuiApplication::clipboard()) return cb->text();
    return {};
}

void AppController::browseHome() {
    backStack_.clear();
    forwardStack_.clear();
    browseRel_.clear();
    refreshBrowse();
}

void AppController::browseOpen(const QString& relPath) {
    // 只允许向接收目录内的子目录导航
    if (relPath.contains(QStringLiteral(".."))) return;
    if (!browseRel_.isEmpty() || true) backStack_.push(browseRel_);
    forwardStack_.clear();
    browseRel_ = relPath;
    refreshBrowse();
}

void AppController::browseUp() {
    if (browseRel_.isEmpty()) return;
    backStack_.push(browseRel_);
    forwardStack_.clear();
    const int slash = browseRel_.lastIndexOf(QLatin1Char('/'));
    browseRel_ = slash < 0 ? QString() : browseRel_.left(slash);
    refreshBrowse();
}

void AppController::browseBack() {
    auto prev = backStack_.pop();
    if (!prev) return;
    forwardStack_.push(browseRel_);
    browseRel_ = *prev;
    refreshBrowse();
}

void AppController::browseForward() {
    auto next = forwardStack_.pop();
    if (!next) return;
    backStack_.push(browseRel_);
    browseRel_ = *next;
    refreshBrowse();
}

void AppController::deleteFile(const QString& path) {
    if (!node_ || path.isEmpty()) return;
    // 安全限制：仅允许删除接收目录内的普通文件（不接受符号链接）
    const QString base = QFileInfo(node_->config().acceptDir).canonicalFilePath();
    const QFileInfo fi(path);
    const QString abs = fi.absoluteFilePath();
    if (!base.isEmpty() && !abs.startsWith(base)) {
        emit toast(QStringLiteral("拒绝删除"), QStringLiteral("只能删除接收目录内的文件"), QStringLiteral("danger"));
        return;
    }
    if (fi.isSymLink() || !fi.isFile()) {
        emit toast(QStringLiteral("拒绝删除"), QStringLiteral("目标不是普通文件"), QStringLiteral("danger"));
        return;
    }
    if (QFile::remove(abs)) {
        emit toast(QStringLiteral("文件已删除"), QStringLiteral("文件删除不可撤销"), QStringLiteral("info"));
        refreshBrowse();
        refreshStorage();
    } else {
        emit toast(QStringLiteral("删除失败"), QStringLiteral("无法删除该文件"), QStringLiteral("danger"));
    }
}

} // namespace nx::app
