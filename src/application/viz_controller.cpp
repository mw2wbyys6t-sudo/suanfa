#include "application/viz_controller.hpp"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QTimer>

#include <cmath>
#include <limits>

#include "algorithms/search.hpp"
#include "algorithms/sort.hpp"
#include "data_structures/array_list.hpp"
#include "data_structures/bitmap.hpp"
#include "data_structures/doubly_linked_list.hpp"
#include "data_structures/file_tree.hpp"
#include "data_structures/hash_map.hpp"
#include "data_structures/merkle_tree.hpp"
#include "data_structures/priority_queue.hpp"
#include "data_structures/queue.hpp"
#include "data_structures/stack.hpp"
#include "engine/transfer_node.hpp"

namespace nx::app {

using namespace nx::engine;

namespace {

QVariantList toVariantList(const ds::ArrayList<long long>& arr) {
    QVariantList out;
    out.reserve(static_cast<int>(arr.size()));
    for (std::size_t i = 0; i < arr.size(); ++i) out.append(static_cast<qlonglong>(arr[i]));
    return out;
}

ds::ArrayList<long long> fromVariantList(const QVariantList& values) {
    ds::ArrayList<long long> arr;
    for (const QVariant& v : values) arr.pushBack(v.toLongLong());
    return arr;
}

QString shortHash(const crypto::Sha256& h) {
    return QString::fromStdString(crypto::toHex(h)).left(10);
}

} // namespace

VizController::VizController(engine::TransferNode* node, QObject* parent) : QObject(parent), node_(node) {
    // 订阅引擎事件总线：实时接收调度 / 位图 / 哈希 / 图等真实算法事件（已按类别节流采样）
    viz::EventBus::instance().setSink([this](const viz::Event& e) {
        std::lock_guard<std::mutex> lock(mu_);
        if (pending_.size() >= 400) pending_.pop_front();
        pending_.push_back(e);
    });
    auto* timer = new QTimer(this);
    timer->setInterval(120);
    connect(timer, &QTimer::timeout, this, &VizController::onDrain);
    timer->start();
}

VizController::~VizController() {
    viz::EventBus::instance().setSink(nullptr);
}

void VizController::setLiveEnabled(bool on) {
    if (liveEnabled_ == on) return;
    liveEnabled_ = on;
    if (!on) {
        viz::EventBus::instance().setGlobalEnabled(false);
    } else {
        viz::EventBus::instance().setGlobalEnabled(true);
    }
    emit liveEnabledChanged();
}

void VizController::setSampling(bool on) {
    if (sampling_ == on) return;
    sampling_ = on;
    viz::EventBus::instance().setMinIntervalMs(on ? 40 : 0);
    emit liveEnabledChanged();
}

void VizController::clearLive() {
    liveEvents_.clear();
    emit liveEventsChanged();
}

void VizController::resetLiveFilter() {
    clearLive();
}

void VizController::onDrain() {
    std::deque<viz::Event> local;
    {
        std::lock_guard<std::mutex> lock(mu_);
        local.swap(pending_);
    }
    if (local.empty()) return;
    for (const viz::Event& e : local) {
        liveEvents_.append(describe(e));
    }
    while (liveEvents_.size() > 80) liveEvents_.removeFirst();
    if (liveEnabled_) emit liveEventsChanged();
}

QVariantMap VizController::describe(const viz::Event& e) const {
    QVariantMap m;
    const QString cat = QString::fromLatin1(viz::catName(e.cat));
    const QString op = QString::fromStdString(e.op);
    QString text = cat + QStringLiteral(" · ") + op;
    if (e.a >= 0) {
        text += QStringLiteral(" [%1").arg(e.a);
        if (e.b >= 0) text += QStringLiteral(",%1").arg(e.b);
        text += QStringLiteral("]");
    }
    if (!e.text.empty()) text += QStringLiteral(" ") + QString::fromStdString(e.text);
    m.insert("cat", cat);
    m.insert("op", op);
    m.insert("text", text);
    m.insert("ts", QDateTime::currentMSecsSinceEpoch());
    return m;
}

// ============================ 排序可视化 ============================
QVariantMap VizController::sortTrace(const QString& algorithm, const QVariantList& values) {
    QVariantMap out;
    QVariantList initial;
    ds::ArrayList<long long> arr = fromVariantList(values);
    if (arr.size() > 96) {
        // 界面允许的上限，超出部分截断（保证逐帧回放流畅）
        ds::ArrayList<long long> clipped;
        for (std::size_t i = 0; i < 96; ++i) clipped.pushBack(arr[i]);
        arr = clipped;
    }
    initial = toVariantList(arr);
    auto less = [](long long a, long long b) { return a < b; };

    viz::MemoryTracer tracer(120000);
    algo::SortStats st;
    QString key = algorithm;
    QString display;
    QVariantMap complexity;
    QStringList pseudocode;
    if (algorithm == QStringLiteral("insertion")) {
        st = algo::insertionSort(arr, less, &tracer);
        display = QStringLiteral("插入排序");
        complexity = {{"best", "O(n)"}, {"average", "O(n²)"}, {"worst", "O(n²)"},
                      {"space", "O(1)"}, {"stable", true}};
        pseudocode = {QStringLiteral("for i = 1 .. n-1:"),
                      QStringLiteral("    j = i"),
                      QStringLiteral("    while j > 0 and a[j] < a[j-1]:"),
                      QStringLiteral("        swap(a[j], a[j-1]);  j--")};
    } else if (algorithm == QStringLiteral("merge")) {
        st = algo::mergeSort(arr, less, &tracer);
        display = QStringLiteral("归并排序");
        complexity = {{"best", "O(n log n)"}, {"average", "O(n log n)"}, {"worst", "O(n log n)"},
                      {"space", "O(n)"}, {"stable", true}};
        pseudocode = {QStringLiteral("mergeSort(lo, hi):"),
                      QStringLiteral("    mid = (lo + hi) / 2"),
                      QStringLiteral("    mergeSort(lo, mid); mergeSort(mid+1, hi)"),
                      QStringLiteral("    if a[mid] <= a[mid+1]: return   // 已有序，跳过"),
                      QStringLiteral("    merge(aux[lo..hi] -> a[lo..hi])")};
    } else {
        key = QStringLiteral("quick");
        st = algo::quickSort(arr, less, &tracer);
        display = QStringLiteral("快速排序（三路划分 + 三数取中）");
        complexity = {{"best", "O(n log n)"}, {"average", "O(n log n)"}, {"worst", "O(n²)"},
                      {"space", "O(log n)"}, {"stable", false}};
        pseudocode = {QStringLiteral("pivot = median(a[lo], a[mid], a[hi])"),
                      QStringLiteral("三路划分: < pivot | == pivot | > pivot"),
                      QStringLiteral("  lt=lo, i=lo, gt=hi"),
                      QStringLiteral("  while i <= gt: ...  // Dutch National Flag"),
                      QStringLiteral("递归较短一侧，较长一侧循环处理")};
    }

    // 按 Tracer 事件回放：swap / set 事件驱动数组镜像，compare / pivot 仅高亮
    QVariantList frames;
    QVariantList mirror = initial;
    bool truncated = tracer.truncated();
    const std::vector<viz::Event>& events = tracer.events();
    for (const viz::Event& e : events) {
        const QString op = QString::fromStdString(e.op);
        if (op == QStringLiteral("swap")) {
            if (e.a >= 0 && e.b >= 0 && e.a < mirror.size() && e.b < mirror.size() && e.a != e.b)
                mirror.swapItemsAt(e.a, e.b);
        } else if (op == QStringLiteral("set")) {
            if (e.a >= 0 && e.a < mirror.size()) mirror[e.a] = static_cast<qlonglong>(e.x);
        }
        QVariantMap f;
        f.insert("op", op);
        f.insert("a", e.a);
        f.insert("b", e.b);
        f.insert("x", static_cast<qlonglong>(e.x));
        f.insert("y", static_cast<qlonglong>(e.y));
        f.insert("array", mirror);
        frames.append(f);
        if (frames.size() >= 5000) {
            truncated = true;
            break;
        }
    }
    out.insert("algorithm", key);
    out.insert("displayName", display);
    out.insert("n", static_cast<int>(st.n));
    out.insert("initial", initial);
    out.insert("frames", frames);
    out.insert("result", toVariantList(arr));
    out.insert("sorted", algo::isSorted(arr, less));
    out.insert("comparisons", static_cast<qlonglong>(st.comparisons));
    out.insert("moves", static_cast<qlonglong>(st.moves));
    out.insert("elapsedMs", st.elapsedMs);
    out.insert("truncated", truncated);
    out.insert("complexity", complexity);
    out.insert("pseudocode", pseudocode);
    return out;
}

// ============================ 查找可视化 ============================
QVariantMap VizController::searchTrace(const QString& algorithm, const QVariantList& values, int target) {
    QVariantMap out;
    ds::ArrayList<long long> arr = fromVariantList(values);
    if (arr.size() > 96) {
        ds::ArrayList<long long> clipped;
        for (std::size_t i = 0; i < 96; ++i) clipped.pushBack(arr[i]);
        arr = clipped;
    }
    auto less = [](long long a, long long b) { return a < b; };
    const bool wasSorted = algo::isSorted(arr, less);
    bool sortedByViz = false;
    QString mode = algorithm;
    QString display;
    QStringList pseudocode;

    if (mode == QStringLiteral("linear")) {
        display = QStringLiteral("顺序查找");
        pseudocode = {QStringLiteral("for i = 0 .. n-1:"),
                      QStringLiteral("    if a[i] == key: return i"),
                      QStringLiteral("return -1")};
    } else {
        if (!wasSorted) {
            // 二分查找前提：序列必须有序。若输入无序，先用真实快速排序使其有序并注明
            algo::quickSort(arr, less);
            sortedByViz = true;
        }
        if (mode == QStringLiteral("lowerBound")) {
            display = QStringLiteral("二分查找 · 下界 (lowerBound)");
            pseudocode = {QStringLiteral("lo = 0, hi = n"),
                          QStringLiteral("while lo < hi:"),
                          QStringLiteral("    mid = (lo + hi) / 2"),
                          QStringLiteral("    if a[mid] < key: lo = mid + 1 else hi = mid"),
                          QStringLiteral("return lo")};
        } else {
            mode = QStringLiteral("binary");
            display = QStringLiteral("二分查找");
            pseudocode = {QStringLiteral("lo = 0, hi = n - 1"),
                          QStringLiteral("while lo <= hi:"),
                          QStringLiteral("    mid = lo + (hi - lo) / 2"),
                          QStringLiteral("    if a[mid] < key: lo = mid + 1"),
                          QStringLiteral("    else if a[mid] > key: hi = mid - 1"),
                          QStringLiteral("    else: return mid"),
                          QStringLiteral("return -1")};
        }
    }

    viz::MemoryTracer tracer(20000);
    algo::SearchStats st;
    if (mode == QStringLiteral("linear")) {
        st = algo::linearSearch(arr, static_cast<long long>(target), less, &tracer);
    } else if (mode == QStringLiteral("lowerBound")) {
        st = algo::lowerBound(arr, static_cast<long long>(target), less, &tracer);
    } else {
        st = algo::binarySearch(arr, static_cast<long long>(target), less, &tracer);
    }

    QVariantList mirror = toVariantList(arr);
    QVariantList frames;
    int lo = 0;
    int hi = static_cast<int>(arr.size()) - 1;
    bool found = false;
    int probe = -1;
    int result = st.index;
    for (const viz::Event& e : tracer.events()) {
        const QString op = QString::fromStdString(e.op);
        QVariantMap f;
        f.insert("op", op);
        if (op == QStringLiteral("range")) {
            lo = e.a;
            hi = e.b;
            f.insert("lo", lo);
            f.insert("hi", hi);
            f.insert("probe", -1);
            f.insert("array", mirror);
        } else if (op == QStringLiteral("probe")) {
            probe = e.a;
            f.insert("lo", lo);
            f.insert("hi", hi);
            f.insert("probe", probe);
            f.insert("array", mirror);
        } else if (op == QStringLiteral("found")) {
            found = true;
            result = e.a;
            f.insert("lo", lo);
            f.insert("hi", hi);
            f.insert("probe", e.a);
            f.insert("array", mirror);
        } else {
            f.insert("lo", lo);
            f.insert("hi", hi);
            f.insert("probe", probe);
            f.insert("array", mirror);
        }
        f.insert("comparisons", static_cast<qlonglong>(e.x > 0 ? e.x : 0));
        frames.append(f);
    }
    out.insert("algorithm", mode);
    out.insert("displayName", display);
    out.insert("target", target);
    out.insert("array", mirror);
    out.insert("frames", frames);
    out.insert("index", mode == QStringLiteral("lowerBound") ? st.index : st.index);
    out.insert("found", mode == QStringLiteral("lowerBound") ? (st.index < static_cast<int>(arr.size()))
                                                              : found);
    out.insert("comparisons", static_cast<qlonglong>(st.comparisons));
    out.insert("elapsedMs", st.elapsedMs);
    out.insert("sortedByViz", sortedByViz);
    out.insert("pseudocode", pseudocode);
    QVariantMap complexity;
    if (mode == QStringLiteral("linear")) {
        complexity = {{"average", "O(n)"}, {"worst", "O(n)"}, {"space", "O(1)"}, {"requirement", "无（可无序）"}};
    } else {
        complexity = {{"average", "O(log n)"}, {"worst", "O(log n)"}, {"space", "O(1)"}, {"requirement", "序列必须有序"}};
    }
    out.insert("complexity", complexity);
    out.insert("resultIndex", result);
    return out;
}

// ============================ 优先队列调度（二叉堆 + 老化）============================
QVariantMap VizController::scheduleTrace(const QVariantList& priorities, const QVariantList& waitSeconds) {
    struct Job {
        int id = 0;
        int base = 1;
        long long enqueuedAt = 0; // 虚拟时钟（毫秒）
    };
    long long now = 0; // 虚拟时钟
    auto keyOf = [&now](const Job& j) { return TransferNode::effectivePriority(j.base, now - j.enqueuedAt); };
    auto cmp = [&now](const Job& a, const Job& b) {
        return TransferNode::effectivePriority(a.base, now - a.enqueuedAt) >
               TransferNode::effectivePriority(b.base, now - b.enqueuedAt);
    };
    ds::PriorityQueue<Job, decltype(cmp), decltype(keyOf)> pq(cmp, keyOf);
    static const char* kNames[] = {"低", "普通", "高", "紧急"};

    auto snapshot = [&]() {
        QVariantList arr;
        for (const Job& j : pq.data()) {
            QVariantMap m;
            m.insert("id", j.id);
            m.insert("label", QStringLiteral("任务%1").arg(j.id + 1));
            m.insert("base", j.base);
            m.insert("baseName", QString::fromUtf8(kNames[qBound(0, j.base, 3)]));
            m.insert("key", static_cast<qlonglong>(keyOf(j)));
            m.insert("waitS", static_cast<int>((now - j.enqueuedAt) / 1000));
            arr.append(m);
        }
        return arr;
    };

    QVariantList frames;
    QVariantList order;
    const int n = qMin(priorities.size(), 8);
    for (int i = 0; i < n; ++i) {
        Job j;
        j.id = i;
        j.base = qBound(0, priorities[i].toInt(), 3);
        const qint64 waitS = (i < waitSeconds.size()) ? waitSeconds[i].toLongLong() : 0;
        j.enqueuedAt = -(waitS * 1000);
        pq.push(j);
        QVariantMap f;
        f.insert("op", "push");
        f.insert("text", QStringLiteral("入队 任务%1（基础优先级：%2，已等待 %3 秒）")
                             .arg(i + 1)
                             .arg(QString::fromUtf8(kNames[j.base]))
                             .arg(waitS));
        f.insert("array", snapshot());
        f.insert("active", i);
        frames.append(f);
    }
    int step = 0;
    while (!pq.empty() && step < 32) {
        auto top = pq.pop();
        if (!top) break;
        const Job popped = *top;
        QVariantMap p;
        p.insert("id", popped.id);
        p.insert("label", QStringLiteral("任务%1").arg(popped.id + 1));
        p.insert("base", popped.base);
        p.insert("key", static_cast<qlonglong>(keyOf(popped)));
        order.append(p);

        QVariantMap f;
        f.insert("op", "pop");
        f.insert("text", QStringLiteral("出队执行 %1（有效优先级 %2）")
                             .arg(QStringLiteral("任务%1").arg(popped.id + 1))
                             .arg(keyOf(popped)));
        f.insert("array", snapshot());
        f.insert("active", popped.id);
        frames.append(f);

        // 模拟 10 秒后：等待老化使有效优先级变化 → 用 build() 重建堆（与调度器每个 tick 的做法一致）
        now += 10000;
        ds::ArrayList<Job> items = pq.data();
        pq.build(std::move(items));
        ++step;
    }
    QVariantMap out;
    out.insert("frames", frames);
    out.insert("order", order);
    out.insert("comparisons", static_cast<qlonglong>(pq.comparisons()));
    out.insert("swaps", static_cast<qlonglong>(pq.swaps()));
    out.insert("rule", QStringLiteral("有效优先级 = 基础优先级 × 1e6 + min(等待ms × 100, 3e6)："
                                      "每等待 10 秒 +1 级（最多 +3 级），低优先级任务不会长期饥饿；"
                                      "同有效优先级时等待更久者优先。"));
    out.insert("complexity", QVariantMap{{"push", "O(log n)"}, {"pop", "O(log n)"},
                                          {"build", "O(n)"}, {"top", "O(1)"}, {"space", "O(n)"}});
    return out;
}

// ============================ 双向链表操作回放 ============================
QVariantMap VizController::listTrace(const QStringList& ops) {
    ds::DoublyLinkedList<long long> list;
    QVariantList frames;
    long long valueSeed = 10;
    auto snap = [&](const QString& op, const QString& text, int a, int b, int size, int cmp) {
        QVariantList arr;
        list.forEach([&](long long v, std::size_t) { arr.append(static_cast<qlonglong>(v)); });
        QVariantMap f;
        f.insert("op", op);
        f.insert("text", text);
        f.insert("a", a);
        f.insert("b", b);
        f.insert("size", size);
        f.insert("comparisons", cmp);
        f.insert("array", arr);
        frames.append(f);
    };
    for (const QString& raw : ops) {
        const QString line = raw.trimmed();
        if (line.isEmpty()) continue;
        const QStringList parts = line.split(QLatin1Char(':'));
        const QString op = parts.first();
        if (op == QStringLiteral("pushBack") && parts.size() > 1) {
            const long long v = parts[1].toLongLong();
            list.pushBack(v);
            snap(op, QStringLiteral("尾插 %1 → 新节点链接到 tail，tail 后移").arg(v),
                 static_cast<int>(list.size()) - 1, -1, static_cast<int>(list.size()), 0);
        } else if (op == QStringLiteral("pushFront") && parts.size() > 1) {
            const long long v = parts[1].toLongLong();
            list.pushFront(v);
            snap(op, QStringLiteral("头插 %1 → 新节点链接到 head，head 前移").arg(v), 0, -1,
                 static_cast<int>(list.size()), 0);
        } else if (op == QStringLiteral("insertAt") && parts.size() > 2) {
            const int idx = parts[1].toInt();
            const long long v = parts[2].toLongLong();
            const bool ok = list.insertAt(static_cast<std::size_t>(qMax(0, idx)), v);
            snap(op, ok ? QStringLiteral("下标 %1 插入 %2（从较近一端遍历 O(min(i, n-i))）").arg(idx).arg(v)
                        : QStringLiteral("插入失败：下标越界"),
                 idx, -1, static_cast<int>(list.size()), 0);
        } else if (op == QStringLiteral("removeAt") && parts.size() > 1) {
            const int idx = parts[1].toInt();
            const auto removed = list.removeAt(static_cast<std::size_t>(qMax(0, idx)));
            snap(op, removed ? QStringLiteral("删除下标 %1（值 %2）：断开 prev/next 并释放节点").arg(idx).arg(*removed)
                             : QStringLiteral("删除失败：下标越界"),
                 idx, -1, static_cast<int>(list.size()), 0);
        } else if (op == QStringLiteral("move") && parts.size() > 2) {
            const int from = parts[1].toInt();
            const int to = parts[2].toInt();
            const bool ok = list.move(static_cast<std::size_t>(qMax(0, from)), static_cast<std::size_t>(qMax(0, to)));
            snap(op, ok ? QStringLiteral("节点 %1 → 位置 %2（摘链 + 重新链接，用于任务顺序调整）").arg(from).arg(to)
                        : QStringLiteral("移动失败"),
                 from, to, static_cast<int>(list.size()), 0);
        } else if (op == QStringLiteral("reverse")) {
            list.reverse();
            snap(op, QStringLiteral("原地反转：逐个交换 prev/next 指针后交换 head/tail，O(n)"), -1, -1,
                 static_cast<int>(list.size()), 0);
        } else if (op == QStringLiteral("find") && parts.size() > 1) {
            const long long target = parts[1].toLongLong();
            long long cmp = 0;
            const int idx = list.findIf([target](long long v) { return v == target; }, &cmp);
            snap(op, idx >= 0 ? QStringLiteral("顺序查找 %1：从 head 起比较 %2 次后命中下标 %3").arg(target).arg(cmp).arg(idx)
                              : QStringLiteral("顺序查找 %1：比较 %2 次未找到").arg(target).arg(cmp),
                 idx, -1, static_cast<int>(list.size()), static_cast<int>(cmp));
        } else if (op == QStringLiteral("clear")) {
            list.clear();
            snap(op, QStringLiteral("清空链表：逐个释放节点 O(n)"), -1, -1, 0, 0);
        } else {
            // 简写：直接 pushBack 数值
            bool ok = false;
            const long long v = line.toLongLong(&ok);
            if (ok) {
                list.pushBack(v);
                snap(QStringLiteral("pushBack"), QStringLiteral("尾插 %1").arg(v),
                     static_cast<int>(list.size()) - 1, -1, static_cast<int>(list.size()), 0);
            }
        }
        Q_UNUSED(valueSeed);
    }
    QVariantMap out;
    out.insert("frames", frames);
    out.insert("size", static_cast<int>(list.size()));
    out.insert("complexity", QVariantMap{{"头尾插删", "O(1)"}, {"按下标插删/移动", "O(min(i, n-i))"},
                                          {"顺序查找", "O(n)"}, {"遍历/反转", "O(n)"}, {"空间", "O(n)"}});
    return out;
}

// ============================ 栈 / 队列 ============================
QVariantMap VizController::stackTrace(const QVariantList& values, int popCount) {
    ds::Stack<long long> st;
    QVariantList mirror;
    QVariantList frames;
    for (const QVariant& v : values) {
        const long long x = v.toLongLong();
        st.push(x);
        mirror.append(static_cast<qlonglong>(x));
        QVariantMap f;
        f.insert("op", "push");
        f.insert("value", static_cast<qlonglong>(x));
        f.insert("array", mirror);
        f.insert("top", static_cast<int>(mirror.size()) - 1);
        f.insert("capacity", static_cast<int>(st.capacity()));
        f.insert("text", QStringLiteral("入栈 %1 → 栈顶下标 %2").arg(x).arg(mirror.size() - 1));
        frames.append(f);
    }
    for (int i = 0; i < popCount && !st.empty(); ++i) {
        const auto v = st.pop();
        if (v) mirror.removeLast();
        QVariantMap f;
        f.insert("op", "pop");
        f.insert("value", static_cast<qlonglong>(v.value_or(0)));
        f.insert("array", mirror);
        f.insert("top", static_cast<int>(mirror.size()) - 1);
        f.insert("capacity", static_cast<int>(st.capacity()));
        f.insert("text", QStringLiteral("出栈 %1 → 栈顶下标 %2").arg(v.value_or(0)).arg(mirror.size() - 1));
        frames.append(f);
    }
    QVariantMap out;
    out.insert("frames", frames);
    out.insert("array", mirror);
    out.insert("complexity", QVariantMap{{"push/pop/top", "均摊 O(1)"}, {"扩容", "2 倍增长，均摊 O(1)"},
                                          {"空间", "O(n)"}});
    out.insert("note", QStringLiteral("顺序栈用于目录导航、DFS 显式栈与可撤销操作历史"));
    return out;
}

QVariantMap VizController::queueTrace(const QVariantList& values, int popCount) {
    const int cap = qMax(4, values.size());
    ds::CircularQueue<long long> q(static_cast<std::size_t>(cap));
    QVariantList frames;
    auto snap = [&](const QString& op, const QString& text, qint64 value) {
        QVariantList arr;
        q.forEach([&](long long v, std::size_t) { arr.append(static_cast<qlonglong>(v)); });
        QVariantMap f;
        f.insert("op", op);
        f.insert("text", text);
        f.insert("value", static_cast<qlonglong>(value));
        f.insert("array", arr);
        f.insert("head", static_cast<int>(q.headIndex()));
        f.insert("tail", static_cast<int>(q.tailIndex()));
        f.insert("size", static_cast<int>(q.size()));
        f.insert("capacity", cap);
        frames.append(f);
    };
    for (const QVariant& v : values) {
        const long long x = v.toLongLong();
        const bool ok = q.enqueue(x);
        snap("enqueue", ok ? QStringLiteral("入队 %1 到 tail=%2，tail=(tail+1) mod %3").arg(x).arg((q.tailIndex() + cap - 1) % cap).arg(cap)
                           : QStringLiteral("队列已满，入队 %1 被拒绝").arg(x), x);
    }
    for (int i = 0; i < popCount; ++i) {
        const auto v = q.dequeue();
        snap("dequeue", v ? QStringLiteral("从 head 出队 %1，head=(head+1) mod %2，数据不搬移").arg(*v).arg(cap)
                          : QStringLiteral("队列为空，出队失败"), v ? *v : 0);
        // 出队后立刻补入一个新元素，展示环形回绕
        if (v) {
            const long long nx = 100 + i;
            q.enqueue(nx);
            snap("enqueue", QStringLiteral("环形回绕：新元素 %1 写入 tail 槽位").arg(nx), nx);
        }
    }
    QVariantMap out;
    out.insert("frames", frames);
    out.insert("capacity", cap);
    out.insert("complexity", QVariantMap{{"enqueue/dequeue/front", "O(1)"}, {"空间", "O(capacity) 预分配"},
                                          {"特点", "head/tail 取模复用，避免元素搬移"}});
    out.insert("note", QStringLiteral("循环队列用于数据分块接收缓冲；链式队列用于等待发送/接收任务排队"));
    return out;
}

// ============================ 多叉目录树 ============================
QVariantMap VizController::treeTrace(const QString& mode) {
    ds::FileTree tree;
    QString source = QStringLiteral("demo");
    int nodeBudget = 240;
    int scanned = 0;

    // 优先使用真实接收目录构建目录树
    const QString acceptDir = node_ ? node_->config().acceptDir : QString();
    if (!acceptDir.isEmpty() && QDir(acceptDir).exists()) {
        QDir root(acceptDir);
        const QFileInfoList top = root.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
                                                     QDir::Name);
        if (!top.isEmpty()) {
            source = QStringLiteral("real");
            ds::Stack<QPair<ds::FileNode*, QString>> stack;
            stack.push(qMakePair(tree.root(), acceptDir));
            int depth = 0;
            while (!stack.empty() && scanned < nodeBudget) {
                auto cur = stack.pop();
                if (!cur) break;
                const QString dirAbs = cur->second;
                if (++depth > 2000) break;
                const QFileInfoList entries = QDir(dirAbs).entryInfoList(
                    QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
                for (const QFileInfo& fi : entries) {
                    if (fi.fileName() == QStringLiteral(".nxincoming")) continue;
                    if (++scanned > nodeBudget) break;
                    if (fi.isDir()) {
                        ds::FileNode* n = tree.addNode(cur->first, toStd(fi.fileName()), true);
                        if (n) stack.push(qMakePair(n, fi.absoluteFilePath()));
                    } else {
                        tree.addNode(cur->first, toStd(fi.fileName()), false,
                                     static_cast<uint64_t>(fi.size()));
                    }
                }
            }
            tree.computeDirSize(tree.root());
        }
    }
    if (source == QStringLiteral("demo")) {
        // 无真实文件时使用内置示例目录（结构与真实传输的 FileTree 完全一致）
        auto* proj = tree.addNode(tree.root(), "NexusTransfer-Demo", true);
        auto* docs = tree.addNode(proj, "文档", true);
        auto* src = tree.addNode(proj, "源码", true);
        auto* assets = tree.addNode(proj, "resources", true);
        auto* empty = tree.addNode(proj, "空目录", true);
        tree.addNode(proj, "README.md", false, 2048);
        tree.addNode(docs, "设计说明.md", false, 8192);
        tree.addNode(docs, "测试报告.md", false, 4096);
        auto* api = tree.addNode(docs, "api", true);
        tree.addNode(api, "protocol.md", false, 3072);
        tree.addNode(src, "main.cpp", false, 5120);
        auto* core = tree.addNode(src, "core", true);
        tree.addNode(core, "hash.cpp", false, 1536);
        tree.addNode(core, "bitmap.cpp", false, 2048);
        tree.addNode(assets, "logo.png", false, 10240);
        Q_UNUSED(empty);
        tree.computeDirSize(tree.root());
    }

    viz::MemoryTracer tracer(20000);
    std::vector<ds::FileNode*> order =
        (mode == QStringLiteral("bfs")) ? tree.bfs(&tracer) : tree.dfsPreorder(&tracer);
    QVariantList frames;
    auto depthOf = [](ds::FileNode* n) {
        int d = 0;
        for (ds::FileNode* p = n->parent; p; p = p->parent) ++d;
        return d;
    };
    for (ds::FileNode* n : order) {
        QVariantMap f;
        f.insert("op", "visit");
        f.insert("relPath", n->relPath.empty() ? QStringLiteral("/") : QString::fromStdString(n->relPath));
        f.insert("name", n->relPath.empty() ? QStringLiteral("接收目录") : QString::fromStdString(n->name));
        f.insert("depth", depthOf(n));
        f.insert("isDir", n->isDir);
        f.insert("size", static_cast<qlonglong>(n->size));
        frames.append(f);
    }
    // 节点列表（供界面绘制树结构）：按 DFS 前序给出带深度信息
    QVariantList nodes;
    for (ds::FileNode* n : tree.dfsPreorder()) {
        QVariantMap m;
        m.insert("relPath", n->relPath.empty() ? QStringLiteral("/") : QString::fromStdString(n->relPath));
        m.insert("name", n->relPath.empty() ? QStringLiteral("接收目录") : QString::fromStdString(n->name));
        m.insert("depth", depthOf(n));
        m.insert("isDir", n->isDir);
        m.insert("size", static_cast<qlonglong>(n->size));
        nodes.append(m);
    }
    QVariantMap out;
    out.insert("mode", mode);
    out.insert("source", source);
    out.insert("frames", frames);
    out.insert("nodes", nodes);
    out.insert("nodeCount", static_cast<int>(tree.nodeCount()));
    out.insert("fileCount", static_cast<int>(tree.fileCount()));
    out.insert("totalSize", static_cast<qlonglong>(tree.computeDirSize(tree.root())));
    out.insert("complexity", QVariantMap{{"遍历 DFS/BFS", "O(n)"}, {"目录大小递归统计", "O(n)"},
                                          {"序列化/反序列化", "O(n)"}});
    return out;
}

// ============================ Merkle 树 ============================
QVariantMap VizController::merkleTrace(int chunkCount) {
    const int n = qBound(2, chunkCount, 16);
    std::vector<crypto::Sha256> leaves;
    for (int i = 0; i < n; ++i) {
        leaves.push_back(crypto::sha256(std::string("NexusTransfer-chunk-") + std::to_string(i)));
    }
    viz::MemoryTracer tracer(10000);
    ds::MerkleTree tree;
    tree.build(leaves, &tracer);

    QVariantList frames;
    for (const viz::Event& e : tracer.events()) {
        QVariantMap f;
        f.insert("op", QString::fromStdString(e.op));
        f.insert("level", e.a);
        f.insert("index", e.b);
        f.insert("left", static_cast<int>(e.x));
        f.insert("right", static_cast<int>(e.y));
        f.insert("hash", QString::fromStdString(e.text).left(10));
        frames.append(f);
    }
    QVariantList levels;
    for (std::size_t lv = 0; lv < tree.levelCount(); ++lv) {
        QVariantMap lm;
        QVariantList hashes;
        for (std::size_t i = 0; i < tree.levelSize(lv); ++i) {
            hashes.append(shortHash(tree.nodeAt(lv, i)));
        }
        lm.insert("level", static_cast<int>(lv));
        lm.insert("label", lv == 0 ? QStringLiteral("分块哈希（叶子）")
                                    : (lv + 1 == tree.levelCount() ? QStringLiteral("Merkle 根")
                                                                   : QStringLiteral("第 %1 层").arg(lv)));
        lm.insert("hashes", hashes);
        levels.append(lm);
    }

    // 损坏定位演示：篡改某一个分块哈希，验证根校验失败并定位损坏分块
    const int corruptIdx = n / 3;
    std::vector<crypto::Sha256> tampered = leaves;
    tampered[static_cast<std::size_t>(corruptIdx)] = crypto::sha256("corrupted-chunk");
    const auto bad = ds::MerkleTree::locateCorrupted(leaves, tampered);
    QVariantList badList;
    for (std::size_t i : bad) badList.append(static_cast<int>(i));
    const bool goodValid = ds::MerkleTree::verifyLeaves(leaves, tree.root());
    const bool badValid = ds::MerkleTree::verifyLeaves(tampered, tree.root());
    // 单个叶子的 Merkle 证明
    const auto proof = tree.proof(static_cast<std::size_t>(corruptIdx));
    const bool proofOk = ds::MerkleTree::verifyProof(static_cast<std::size_t>(corruptIdx),
                                                     static_cast<std::size_t>(n),
                                                     leaves[static_cast<std::size_t>(corruptIdx)], proof,
                                                     tree.root());

    QVariantMap out;
    out.insert("n", n);
    out.insert("frames", frames);
    out.insert("levels", levels);
    out.insert("root", QString::fromStdString(crypto::toHex(tree.root())));
    out.insert("corruptIndex", corruptIdx);
    out.insert("corruptFound", badList);
    out.insert("goodValid", goodValid);
    out.insert("badValid", badValid);
    out.insert("proofLength", static_cast<int>(proof.size()));
    out.insert("proofOk", proofOk);
    out.insert("complexity", QVariantMap{{"构建", "O(n)"}, {"根获取", "O(1)"},
                                          {"证明生成/验证", "O(log n)"}, {"损坏定位", "O(n)"}, {"空间", "O(n)"}});
    out.insert("note", QStringLiteral("哈希由 OpenSSL SHA-256 计算；示例叶子来自确定性示例数据"));
    return out;
}

// ============================ 设备拓扑图 ============================
QVariantMap VizController::graphSnapshot() {
    QVariantMap out;
    if (!node_) return out;
    ds::Graph& g = node_->topology();
    QVariantList nodes;
    QVariantList edges;
    const std::string selfId = node_->deviceId().toUtf8().toStdString();
    const std::vector<int> alive = g.aliveVertices();
    for (int v : alive) {
        QVariantMap m;
        const std::string id = g.idAt(v);
        m.insert("id", QString::fromStdString(id));
        m.insert("label", QString::fromStdString(g.labelAt(v)));
        m.insert("isSelf", id == selfId);
        bool online = false;
        for (const storage::DeviceRecord& d : node_->devices()) {
            if (d.deviceId == QString::fromStdString(id)) {
                online = node_->isOnline(d.deviceId);
                m.insert("online", online);
                m.insert("latencyMs", d.latencyMs);
                m.insert("bandwidthMbps", d.bandwidthMbps);
                break;
            }
        }
        if (!m.contains("online")) m.insert("online", id == selfId);
        nodes.append(m);
    }
    for (int v : alive) {
        for (const ds::Graph::Edge& e : g.neighbors(v)) {
            if (e.to <= v) continue; // 无向边只输出一次
            QVariantMap em;
            em.insert("from", QString::fromStdString(g.idAt(v)));
            em.insert("to", QString::fromStdString(g.idAt(e.to)));
            em.insert("weight", e.weight);
            edges.append(em);
        }
    }
    out.insert("nodes", nodes);
    out.insert("edges", edges);
    out.insert("selfId", node_->deviceId());
    out.insert("onlineCount", node_->onlinePeerCount());
    return out;
}

QVariantMap VizController::graphTrace(const QString& fromId, const QString& toId) {
    QVariantMap out;
    out.insert("ok", false);
    if (!node_) return out;
    ds::Graph& g = node_->topology();
    const int src = g.indexOf(toStd(fromId));
    const int dst = g.indexOf(toStd(toId));
    if (src < 0 || dst < 0) {
        out.insert("error", QStringLiteral("顶点不存在（请先建立已验证的设备连接）"));
        return out;
    }
    viz::MemoryTracer tracer(5000);
    const ds::Graph::ShortestPathResult res = g.dijkstra(src, dst, &tracer);
    QVariantList frames;
    for (const viz::Event& e : tracer.events()) {
        QVariantMap f;
        f.insert("op", QString::fromStdString(e.op));
        f.insert("a", e.a);
        f.insert("b", e.b);
        f.insert("aLabel", e.a >= 0 ? QString::fromStdString(g.labelAt(e.a)) : QString());
        f.insert("bLabel", (e.b >= 0 && e.b < static_cast<int>(g.vertexCount())) ? QString::fromStdString(g.labelAt(e.b)) : QString());
        f.insert("dist", static_cast<double>(e.x) / 1000.0);
        f.insert("settled", static_cast<int>(e.y));
        frames.append(f);
    }
    QVariantList path;
    for (int v : res.path) {
        QVariantMap m;
        m.insert("id", QString::fromStdString(g.idAt(v)));
        m.insert("label", QString::fromStdString(g.labelAt(v)));
        m.insert("index", v);
        path.append(m);
    }
    QVariantList distList;
    for (int v : g.aliveVertices()) {
        QVariantMap m;
        m.insert("id", QString::fromStdString(g.idAt(v)));
        m.insert("label", QString::fromStdString(g.labelAt(v)));
        const double d = (v < static_cast<int>(res.dist.size())) ? res.dist[static_cast<std::size_t>(v)]
                                                                 : std::numeric_limits<double>::infinity();
        m.insert("dist", std::isfinite(d) ? d : -1.0);
        m.insert("settled", frames.size() > 0);
        distList.append(m);
    }
    out.insert("ok", true);
    out.insert("found", res.found);
    out.insert("distance", res.distance);
    out.insert("path", path);
    out.insert("frames", frames);
    out.insert("settled", res.settled);
    out.insert("relaxations", res.relaxations);
    out.insert("comparisons", static_cast<qlonglong>(res.comparisons));
    out.insert("dists", distList);
    out.insert("fromLabel", QString::fromStdString(g.labelAt(src)));
    out.insert("toLabel", QString::fromStdString(g.labelAt(dst)));
    out.insert("note", QStringLiteral("边仅在真实 TLS 握手成功并验证后建立，权重 = RTT(ms) + 1000 / 带宽(Mbps)；"
                                      "路径规划用于后续中继传输，当前版本未实现多跳数据转发"));
    out.insert("complexity", QVariantMap{{"BFS/DFS", "O(V+E)"}, {"Dijkstra（二叉堆）", "O((V+E) log V)"},
                                          {"空间", "O(V+E)"}});
    return out;
}

// ============================ 分块位图实时快照 ============================
QVariantMap VizController::bitmapSnapshot(const QString& taskId) {
    QVariantMap out;
    out.insert("ok", false);
    if (!node_) return out;
    auto info = node_->task(taskId);
    auto bm = node_->taskBitmap(taskId);
    if (!info || !bm) {
        out.insert("error", QStringLiteral("任务不存在或已结束"));
        return out;
    }
    out.insert("ok", true);
    out.insert("taskId", info->taskId);
    out.insert("fileName", info->fileName);
    out.insert("state", info->state);
    out.insert("stateName", info->stateName);
    out.insert("direction", info->direction);
    out.insert("chunkSize", info->chunkSize);
    out.insert("size", info->size);
    const int total = info->totalChunks;
    out.insert("totalChunks", total);
    out.insert("chunksDone", info->chunksDone);
    out.insert("bytesDone", info->bytesDone);
    // 大文件降采样展示（每个格子代表若干个分块）
    int stride = 1;
    while (total / stride > 1024) stride *= 2;
    QVariantList bits;
    int on = 0;
    int buckets = 0;
    for (int i = 0; i < total; i += stride) {
        bool any = false;
        for (int k = i; k < qMin(i + stride, total); ++k) {
            if (bm->test(static_cast<std::size_t>(k))) any = true;
        }
        bits.append(any ? 1 : 0);
        if (any) ++on;
        ++buckets;
    }
    out.insert("bits", bits);
    out.insert("stride", stride);
    out.insert("buckets", buckets);
    out.insert("bucketsOn", on);
    return out;
}

// ============================ 复杂度速查表 ============================
QVariantList VizController::complexityTable() {
    auto row = [](const QString& name, const QString& op, const QString& time, const QString& space,
                  const QString& note) {
        QVariantMap m;
        m.insert("name", name);
        m.insert("op", op);
        m.insert("time", time);
        m.insert("space", space);
        m.insert("note", note);
        return m;
    };
    QVariantList rows;
    rows << row(QStringLiteral("双向链表"), QStringLiteral("头/尾插入删除"), QStringLiteral("O(1)"), QStringLiteral("O(n)"),
                QStringLiteral("传输任务动态管理、最近设备、历史记录"))
         << row(QStringLiteral("双向链表"), QStringLiteral("按下标插入/删除/移动"), QStringLiteral("O(min(i, n−i))"), QStringLiteral("O(n)"),
                QStringLiteral("选择较近一端遍历"))
         << row(QStringLiteral("双向链表"), QStringLiteral("查找 / 遍历 / 反转"), QStringLiteral("O(n)"), QStringLiteral("O(1) 额外"),
                QStringLiteral("原地反转交换 prev/next"))
         << row(QStringLiteral("动态数组 ArrayList"), QStringLiteral("尾部追加"), QStringLiteral("均摊 O(1)"), QStringLiteral("O(n)"),
                QStringLiteral("2 倍扩容，栈/堆/哈希桶/排序底层"))
         << row(QStringLiteral("链式队列"), QStringLiteral("入队 / 出队 / 队首"), QStringLiteral("O(1)"), QStringLiteral("O(n)"),
                QStringLiteral("等待发送与接收任务排队"))
         << row(QStringLiteral("循环队列"), QStringLiteral("入队 / 出队 / 队首"), QStringLiteral("O(1)"), QStringLiteral("O(capacity)"),
                QStringLiteral("分块环形缓冲，本轮已实现于队列结构"))
         << row(QStringLiteral("优先队列（二叉堆）"), QStringLiteral("top"), QStringLiteral("O(1)"), QStringLiteral("O(n)"),
                QStringLiteral("任务调度：优先级 + 等待老化"))
         << row(QStringLiteral("优先队列（二叉堆）"), QStringLiteral("push / pop / 调优先级 / 删除任意"), QStringLiteral("O(log n)"), QStringLiteral("O(n)"),
                QStringLiteral("调度器每个 tick 用 build() 重建以应用老化"))
         << row(QStringLiteral("顺序栈"), QStringLiteral("push / pop / top"), QStringLiteral("均摊 O(1)"), QStringLiteral("O(n)"),
                QStringLiteral("目录导航、DFS、可撤销操作"))
         << row(QStringLiteral("哈希表（链地址法）"), QStringLiteral("插入 / 查找 / 删除"), QStringLiteral("平均 O(1)，最坏 O(n)"), QStringLiteral("O(n)"),
                QStringLiteral("质数桶 + 装载因子 0.75 扩容；设备/任务/分块路由/文件哈希索引"))
         << row(QStringLiteral("顺序查找"), QStringLiteral("查找"), QStringLiteral("O(n)"), QStringLiteral("O(1)"),
                QStringLiteral("无序设备列表、历史记录线性检索"))
         << row(QStringLiteral("二分查找 lowerBound"), QStringLiteral("查找"), QStringLiteral("O(log n)"), QStringLiteral("O(1)"),
                QStringLiteral("要求有序；排序历史记录前缀检索"))
         << row(QStringLiteral("哈希查找"), QStringLiteral("查找"), QStringLiteral("平均 O(1)"), QStringLiteral("O(1)"),
                QStringLiteral("设备 id → 任务、fileId → 任务、哈希去重"))
         << row(QStringLiteral("插入排序"), QStringLiteral("排序"), QStringLiteral("最好 O(n)，平均/最坏 O(n²)"), QStringLiteral("O(1)"),
                QStringLiteral("稳定；小规模 / 近乎有序"))
         << row(QStringLiteral("快速排序（三路划分）"), QStringLiteral("排序"), QStringLiteral("平均 O(n log n)，最坏 O(n²)"), QStringLiteral("O(log n)"),
                QStringLiteral("三数取中 + 大量重复元素不退化；不稳定"))
         << row(QStringLiteral("归并排序"), QStringLiteral("排序"), QStringLiteral("O(n log n)"), QStringLiteral("O(n)"),
                QStringLiteral("稳定；近乎有序时跳过合并；适合稳定性要求"))
         << row(QStringLiteral("多叉目录树 FileTree"), QStringLiteral("DFS / BFS 遍历、大小统计、序列化"), QStringLiteral("O(n)"), QStringLiteral("O(n)"),
                QStringLiteral("文件夹传输清单与空目录恢复"))
         << row(QStringLiteral("Merkle 树 (SHA-256)"), QStringLiteral("构建 / 根 / 证明 / 定位损坏"), QStringLiteral("O(n) / O(1) / O(log n) / O(n)"), QStringLiteral("O(n)"),
                QStringLiteral("分块完整性校验与损坏分块定位"))
         << row(QStringLiteral("位图 Bitmap"), QStringLiteral("test / set / clear / count"), QStringLiteral("O(1) / O(n/64)"), QStringLiteral("O(n/8)"),
                QStringLiteral("断点续传：每位一个分块"))
         << row(QStringLiteral("图（邻接表）"), QStringLiteral("BFS / DFS"), QStringLiteral("O(V+E)"), QStringLiteral("O(V+E)"),
                QStringLiteral("设备拓扑连通性分析"))
         << row(QStringLiteral("Dijkstra（二叉堆）"), QStringLiteral("最短路径"), QStringLiteral("O((V+E) log V)"), QStringLiteral("O(V+E)"),
                QStringLiteral("基于 RTT / 带宽 / 丢包换算的统一路径代价"));
    return rows;
}

} // namespace nx::app
