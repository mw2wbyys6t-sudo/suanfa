// NexusTransfer — 算法运行事件总线（纯 C++，不依赖 Qt）
// 所有自行实现的数据结构与算法均在关键操作处上报事件：
//   - 实时可视化：通过 EventBus 节流后转发给界面（采样/降频，避免影响传输性能）
//   - 单步回放：通过 Tracer 全量记录一次真实算法运行过程（用于可视化中心单步查看）
#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace nx::viz {

enum class Cat : int {
    List = 0,   // 双向链表
    Queue,      // 队列 / 循环队列
    Heap,       // 优先队列（二叉堆）
    Stack,      // 栈
    Hash,       // 哈希表
    Search,     // 查找算法
    Sort,       // 排序算法
    Tree,       // 多叉目录树
    Merkle,     // Merkle 树
    Bitmap,     // 位图
    Graph,      // 设备拓扑图 + Dijkstra
    Sched,      // 调度器
    Count
};

inline const char* catName(Cat c) {
    switch (c) {
    case Cat::List: return "list";
    case Cat::Queue: return "queue";
    case Cat::Heap: return "heap";
    case Cat::Stack: return "stack";
    case Cat::Hash: return "hash";
    case Cat::Search: return "search";
    case Cat::Sort: return "sort";
    case Cat::Tree: return "tree";
    case Cat::Merkle: return "merkle";
    case Cat::Bitmap: return "bitmap";
    case Cat::Graph: return "graph";
    case Cat::Sched: return "sched";
    default: return "unknown";
    }
}

// 事件结构：通用字段 + 可选文本描述。
// a/b 通常表示索引，x/y 通常表示数值（元素值、键等），op 表示操作语义。
struct Event {
    Cat cat = Cat::List;
    std::string op;
    int a = -1;
    int b = -1;
    long long x = 0;
    long long y = 0;
    std::string text;
};

class EventBus {
public:
    using Sink = std::function<void(const Event&)>;
    static EventBus& instance();

    // 设置实时接收器（在事件产生线程中被调用，由接收端负责切回 UI 线程）
    void setSink(Sink sink);
    void setCategoryEnabled(Cat c, bool on);
    bool enabled(Cat c) const { return enabled_[static_cast<int>(c)].load(std::memory_order_relaxed); }
    bool hasSink() const { return hasSink_.load(std::memory_order_relaxed); }

    // 每个类别的最小事件间隔（毫秒），用于节流采样
    void setMinIntervalMs(int ms) { minIntervalMs_.store(ms); }
    int minIntervalMs() const { return minIntervalMs_.load(); }

    // 计数（用于测试 / 性能统计：被丢弃和被转发的事件数）
    long long publishedCount(Cat c) const { return published_[static_cast<int>(c)].load(); }
    long long droppedCount(Cat c) const { return dropped_[static_cast<int>(c)].load(); }
    void resetCounters();

    void publish(const Event& e);
    void setGlobalEnabled(bool on);
    bool globalEnabled() const { return global_.load(); }

private:
    EventBus();
    std::atomic<bool> enabled_[static_cast<int>(Cat::Count)];
    std::atomic<long long> published_[static_cast<int>(Cat::Count)];
    std::atomic<long long> dropped_[static_cast<int>(Cat::Count)];
    std::atomic<bool> hasSink_{false};
    std::atomic<bool> global_{true};
    std::atomic<int> minIntervalMs_{40};
    mutable std::mutex mu_;
    Sink sink_;
    std::chrono::steady_clock::time_point last_[static_cast<int>(Cat::Count)];
};

// 快速路径：未启用或没有接收者时零开销返回（不构造字符串）
inline void live(Cat cat, std::string op, int a = -1, int b = -1, long long x = 0, long long y = 0,
                 std::string text = {}) {
    EventBus& bus = EventBus::instance();
    if (!bus.hasSink() || !bus.enabled(cat)) return;
    bus.publish(Event{cat, std::move(op), a, b, x, y, std::move(text)});
}

// 单步回放记录器：为一次真实算法调用全量记录事件
class Tracer {
public:
    virtual ~Tracer() = default;
    virtual void onEvent(const Event&) = 0;
};

// 内存记录器，带容量上限，防止超大输入耗尽内存
class MemoryTracer final : public Tracer {
public:
    explicit MemoryTracer(std::size_t maxEvents = 200000) : maxEvents_(maxEvents) {}
    void onEvent(const Event& e) override {
        if (events_.size() < maxEvents_) events_.push_back(e);
        else truncated_ = true;
    }
    const std::vector<Event>& events() const { return events_; }
    bool truncated() const { return truncated_; }
    void clear() { events_.clear(); truncated_ = false; }

private:
    std::size_t maxEvents_;
    std::vector<Event> events_;
    bool truncated_ = false;
};

} // namespace nx::viz
