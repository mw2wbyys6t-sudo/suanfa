// NexusTransfer — 应用业务控制器（连接传输引擎与 QML 界面）
// 负责：节点生命周期、设备/任务/历史/文本/日志的数据快照、文件浏览导航（自研栈）、
//       历史检索（顺序/二分/哈希）与排序（插入/快速/归并/自适应）等业务逻辑。
#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <memory>

#include "data_structures/array_list.hpp"
#include "data_structures/doubly_linked_list.hpp"
#include "data_structures/hash_map.hpp"
#include "data_structures/stack.hpp"
#include "engine/transfer_node.hpp"
#include "storage/database.hpp"

class QTimer;

namespace nx::app {

class AppController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString deviceName READ deviceName WRITE setDeviceName NOTIFY infoChanged)
    Q_PROPERTY(QString deviceId READ deviceId NOTIFY infoChanged)
    Q_PROPERTY(QString fingerprint READ fingerprint NOTIFY infoChanged)
    Q_PROPERTY(QString acceptDir READ acceptDir WRITE setAcceptDir NOTIFY infoChanged)
    Q_PROPERTY(int transferPort READ transferPort NOTIFY infoChanged)
    Q_PROPERTY(int onlineCount READ onlineCount NOTIFY devicesChanged)
    Q_PROPERTY(bool discoveryEnabled READ discoveryEnabled NOTIFY infoChanged)
    Q_PROPERTY(QString dataDir READ dataDir NOTIFY infoChanged)
    Q_PROPERTY(bool autoAccept READ autoAccept WRITE setAutoAccept NOTIFY settingsChanged)
    Q_PROPERTY(bool acceptText READ acceptText WRITE setAcceptText NOTIFY settingsChanged)
    Q_PROPERTY(bool skipDuplicates READ skipDuplicates WRITE setSkipDuplicates NOTIFY settingsChanged)
    Q_PROPERTY(int maxConcurrent READ maxConcurrent WRITE setMaxConcurrent NOTIFY settingsChanged)
    Q_PROPERTY(int rateLimitKBps READ rateLimitKBps WRITE setRateLimitKBps NOTIFY settingsChanged)
    Q_PROPERTY(int chunkSizeKB READ chunkSizeKB WRITE setChunkSizeKB NOTIFY settingsChanged)
    Q_PROPERTY(int windowChunks READ windowChunks WRITE setWindowChunks NOTIFY settingsChanged)
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(QVariantList tasks READ tasks NOTIFY tasksChanged)
    Q_PROPERTY(QVariantList history READ history NOTIFY historyChanged)
    Q_PROPERTY(QVariantList texts READ texts NOTIFY textsChanged)
    Q_PROPERTY(QVariantList logs READ logs NOTIFY logsChanged)
    Q_PROPERTY(QVariantMap overview READ overview NOTIFY overviewChanged)
    Q_PROPERTY(QVariantMap storageInfo READ storageInfo NOTIFY storageChanged)
    Q_PROPERTY(QVariantMap pendingOffer READ pendingOffer NOTIFY pendingChanged)
    Q_PROPERTY(QVariantMap pendingText READ pendingText NOTIFY pendingChanged)
    Q_PROPERTY(QVariantMap pairingPrompt READ pairingPrompt NOTIFY pendingChanged)
    Q_PROPERTY(QVariantMap lastSortInfo READ lastSortInfo NOTIFY historyChanged)
    Q_PROPERTY(QVariantMap lastSearchInfo READ lastSearchInfo NOTIFY historyChanged)
    Q_PROPERTY(QString historyQuery READ historyQuery WRITE setHistoryQuery NOTIFY historyChanged)
    Q_PROPERTY(QString historyFilter READ historyFilter WRITE setHistoryFilter NOTIFY historyChanged)
    Q_PROPERTY(QString historySortField READ historySortField WRITE setHistorySortField NOTIFY historyChanged)
    Q_PROPERTY(QString historySortAlgo READ historySortAlgo WRITE setHistorySortAlgo NOTIFY historyChanged)
    Q_PROPERTY(bool historySortAsc READ historySortAsc WRITE setHistorySortAsc NOTIFY historyChanged)
    Q_PROPERTY(QString historySearchMode READ historySearchMode WRITE setHistorySearchMode NOTIFY historyChanged)
    Q_PROPERTY(QVariantList browseEntries READ browseEntries NOTIFY browseChanged)
    Q_PROPERTY(QString browsePath READ browsePath NOTIFY browseChanged)
    Q_PROPERTY(bool browseCanBack READ browseCanBack NOTIFY browseChanged)
    Q_PROPERTY(bool browseCanForward READ browseCanForward NOTIFY browseChanged)

public:
    explicit AppController(QObject* parent = nullptr);
    ~AppController() override;

    bool startNode(const QString& dataDir = QString());
    engine::TransferNode* node() { return node_.get(); }

    // ---- 属性读取 ----
    QString deviceName() const;
    QString deviceId() const;
    QString fingerprint() const;
    QString acceptDir() const;
    int transferPort() const;
    int onlineCount() const;
    bool discoveryEnabled() const;
    QString dataDir() const;
    bool autoAccept() const;
    bool acceptText() const;
    bool skipDuplicates() const;
    int maxConcurrent() const;
    int rateLimitKBps() const;
    int chunkSizeKB() const;
    int windowChunks() const;

    QVariantList devices() const { return devices_; }
    QVariantList tasks() const { return tasks_; }
    QVariantList history() const { return historyView_; }
    QVariantList texts() const { return texts_; }
    QVariantList logs() const { return logs_; }
    QVariantMap overview() const { return overview_; }
    QVariantMap storageInfo() const { return storageInfo_; }
    QVariantMap pendingOffer() const { return pendingOffer_; }
    QVariantMap pendingText() const { return pendingText_; }
    QVariantMap pairingPrompt() const { return pairingPrompt_; }
    QVariantMap lastSortInfo() const { return lastSortInfo_; }
    QVariantMap lastSearchInfo() const { return lastSearchInfo_; }
    QString historyQuery() const { return historyQuery_; }
    QString historyFilter() const { return historyFilter_; }
    QString historySortField() const { return historySortField_; }
    QString historySortAlgo() const { return historySortAlgo_; }
    bool historySortAsc() const { return historySortAsc_; }
    QString historySearchMode() const { return historySearchMode_; }
    QVariantList browseEntries() const { return browseEntries_; }
    QString browsePath() const { return browsePath_; }
    bool browseCanBack() const { return !backStack_.empty(); }
    bool browseCanForward() const { return !forwardStack_.empty(); }

    // ---- 属性写入 ----
    void setDeviceName(const QString& name);
    void setAcceptDir(const QString& dir);
    void setAutoAccept(bool on);
    void setAcceptText(bool on);
    void setSkipDuplicates(bool on);
    void setMaxConcurrent(int n);
    void setRateLimitKBps(int kbps);
    void setChunkSizeKB(int kb);
    void setWindowChunks(int n);
    void setHistoryQuery(const QString& q);
    void setHistoryFilter(const QString& f);
    void setHistorySortField(const QString& f);
    void setHistorySortAlgo(const QString& a);
    void setHistorySortAsc(bool asc);
    void setHistorySearchMode(const QString& m);

    // ---- 设备操作 ----
    Q_INVOKABLE void connectToDevice(const QString& deviceId);
    Q_INVOKABLE void connectManual(const QString& host, const QString& port);
    Q_INVOKABLE void disconnectPeer(const QString& peerId);
    Q_INVOKABLE void forgetDevice(const QString& peerId);
    Q_INVOKABLE void refreshAll();

    // ---- 发送 ----
    Q_INVOKABLE bool sendFiles(const QString& peerId, const QVariantList& urls);
    Q_INVOKABLE bool sendFolder(const QString& peerId, const QString& urlText);
    Q_INVOKABLE bool sendText(const QString& peerId, const QString& text);
    Q_INVOKABLE QString localPathOf(const QString& urlText) const;

    // ---- 接收确认 ----
    Q_INVOKABLE void acceptOffer(const QString& transferId);
    Q_INVOKABLE void rejectOffer(const QString& transferId);
    Q_INVOKABLE void acceptText(const QString& requestId);
    Q_INVOKABLE void rejectText(const QString& requestId);
    Q_INVOKABLE void acceptPairing(const QString& peerId);
    Q_INVOKABLE void rejectPairing(const QString& peerId);

    // ---- 任务控制 ----
    Q_INVOKABLE void pauseTask(const QString& taskId);
    Q_INVOKABLE void resumeTask(const QString& taskId);
    Q_INVOKABLE void cancelTask(const QString& taskId);
    Q_INVOKABLE void setTaskPriority(const QString& taskId, int priority);
    Q_INVOKABLE void cancelAllTasks();

    // ---- 历史与文件 ----
    Q_INVOKABLE void clearHistory();
    Q_INVOKABLE void openLocalFile(const QString& path);
    Q_INVOKABLE void openLocalFolder(const QString& path);
    Q_INVOKABLE void copyToClipboard(const QString& text);
    Q_INVOKABLE QString clipboardText() const;
    Q_INVOKABLE void browseHome();
    Q_INVOKABLE void browseOpen(const QString& relPath);
    Q_INVOKABLE void browseUp();
    Q_INVOKABLE void browseBack();
    Q_INVOKABLE void browseForward();
    Q_INVOKABLE void deleteFile(const QString& path); // 不可逆：仅删除接收目录内的文件，无撤销

signals:
    void infoChanged();
    void settingsChanged();
    void devicesChanged();
    void tasksChanged();
    void historyChanged();
    void textsChanged();
    void logsChanged();
    void overviewChanged();
    void storageChanged();
    void pendingChanged();
    void browseChanged();
    void toast(const QString& title, const QString& message, const QString& level);
    void pairingRequestedSignal(const QString& peerId);

private slots:
    void onTasksChanged();
    void onDevicesChanged();
    void onHistoryChanged();
    void onLog(const QString& level, const QString& message);
    void onOfferReceived(const QString& transferId);
    void onOfferResolved(const QString& transferId, bool accepted);
    void onTextReceived(const QString& requestId);
    void onPairingRequested(const QString& peerId, const QString& name, const QString& code);
    void onPairingFinished(const QString& peerId, bool ok, const QString& message);
    void onTaskNotification(const QString& taskId, const QString& title, const QString& message);
    void onPeerConnected(const QString& peerId);
    void onPeerDisconnected(const QString& peerId);
    void onFlushTick();

private:
    std::unique_ptr<engine::TransferNode> node_;
    QString dataDir_;
    QTimer* flushTimer_ = nullptr;
    bool tasksDirty_ = false;
    bool devicesDirty_ = false;
    bool overviewDirty_ = true;

    QVariantList devices_;
    QVariantList tasks_;
    QVariantList historyView_;
    QVariantList texts_;
    QVariantList logs_;
    QVariantMap overview_;
    QVariantMap storageInfo_;
    QVariantMap pendingOffer_;
    QVariantMap pendingText_;
    QVariantMap pairingPrompt_;
    QVariantMap lastSortInfo_;
    QVariantMap lastSearchInfo_;

    // 历史视图（SQLite 快照 + 自研容器索引）
    ds::ArrayList<storage::HistoryRecord> historyCache_;
    ds::HashMap<std::string, int> historyShaIndex_;  // 哈希索引：sha256 -> 下标
    ds::HashMap<std::string, int> historyNameIndex_; // 哈希索引：小写文件名 -> 最近一次下标
    QString historyQuery_;
    QString historyFilter_ = QStringLiteral("all");
    QString historySortField_ = QStringLiteral("time");
    QString historySortAlgo_ = QStringLiteral("adaptive");
    bool historySortAsc_ = false;
    QString historySearchMode_ = QStringLiteral("linear"); // linear / binary / hash

    // 目录浏览（自研栈：后退 / 前进）
    QString browseRel_;
    QVariantList browseEntries_;
    QString browsePath_;
    ds::Stack<QString> backStack_;
    ds::Stack<QString> forwardStack_;

    // ---- 内部 ----
    void hookNodeSignals();
    void refreshDevices();
    void refreshTasks();
    void refreshHistory();
    void rebuildHistoryIndex();
    void applyHistoryView();
    void refreshTexts();
    void refreshOverview();
    void refreshStorage();
    void refreshBrowse();
    void scheduleFlush();
    void persistSetting(const QString& key, const QVariant& value);
    QVariantMap deviceToMap(const storage::DeviceRecord& d) const;
};

} // namespace nx::app
