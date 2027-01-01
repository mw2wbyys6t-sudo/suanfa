// NexusTransfer — 算法可视化控制器
// 所有可视化数据均来自真实运行的自研数据结构 / 算法：
//   - 单步回放：用 Tracer 全量记录一次真实算法执行事件，再按事件逐帧回放
//   - 实时事件：订阅 EventBus（节流采样），展示传输过程中调度 / 位图 / 哈希等真实算法活动
//   - 业务快照：拓扑图、分块位图、目录树直接取自引擎当前状态
#pragma once

#include <QObject>
#include <QVariantList>
#include <QVariantMap>

#include <deque>
#include <mutex>

#include "core/events.hpp"

namespace nx::engine {
class TransferNode;
}

namespace nx::app {

class VizController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList liveEvents READ liveEvents NOTIFY liveEventsChanged)
    Q_PROPERTY(bool liveEnabled READ liveEnabled WRITE setLiveEnabled NOTIFY liveEnabledChanged)
    Q_PROPERTY(bool sampling READ sampling WRITE setSampling NOTIFY liveEnabledChanged)
public:
    explicit VizController(engine::TransferNode* node, QObject* parent = nullptr);
    ~VizController() override;

    QVariantList liveEvents() const { return liveEvents_; }
    bool liveEnabled() const { return liveEnabled_; }
    void setLiveEnabled(bool on);
    bool sampling() const { return sampling_; }
    void setSampling(bool on);

    // ---- 排序：插入 / 快速 / 归并（支持逐帧回放）----
    Q_INVOKABLE QVariantMap sortTrace(const QString& algorithm, const QVariantList& values);
    // ---- 查找：顺序 / 二分 / 下界 ----
    Q_INVOKABLE QVariantMap searchTrace(const QString& algorithm, const QVariantList& values, int target);
    // ---- 优先队列调度：二叉堆 + 等待老化 ----
    Q_INVOKABLE QVariantMap scheduleTrace(const QVariantList& priorities, const QVariantList& waitSeconds);
    // ---- 双向链表操作序列 ----
    Q_INVOKABLE QVariantMap listTrace(const QStringList& ops);
    // ---- 栈 / 循环队列 ----
    Q_INVOKABLE QVariantMap stackTrace(const QVariantList& values, int popCount);
    Q_INVOKABLE QVariantMap queueTrace(const QVariantList& values, int popCount);
    // ---- 多叉目录树 DFS / BFS（使用真实接收目录构建，空目录则使用内置示例）----
    Q_INVOKABLE QVariantMap treeTrace(const QString& mode);
    // ---- Merkle 树构建与损坏定位 ----
    Q_INVOKABLE QVariantMap merkleTrace(int chunkCount);
    // ---- 设备拓扑图与 Dijkstra 最短路径 ----
    Q_INVOKABLE QVariantMap graphSnapshot();
    Q_INVOKABLE QVariantMap graphTrace(const QString& fromId, const QString& toId);
    // ---- 任务分块位图实时快照 ----
    Q_INVOKABLE QVariantMap bitmapSnapshot(const QString& taskId);
    // ---- 复杂度速查表 ----
    Q_INVOKABLE QVariantList complexityTable();

    Q_INVOKABLE void clearLive();
    Q_INVOKABLE void resetLiveFilter();

signals:
    void liveEventsChanged();
    void liveEnabledChanged();

private slots:
    void onDrain();

private:
    engine::TransferNode* node_ = nullptr;
    bool liveEnabled_ = true;
    bool sampling_ = true;
    mutable std::mutex mu_;
    std::deque<viz::Event> pending_;
    QVariantList liveEvents_;

    QVariantMap describe(const viz::Event& e) const;
};

} // namespace nx::app
