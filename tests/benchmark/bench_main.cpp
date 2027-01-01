// NexusTransfer — 算法性能基准测试（真实运行自研实现，输出 CSV 供报告与绘图使用）
// 用法：nx_bench [输出 CSV 路径]
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "algorithms/search.hpp"
#include "algorithms/sort.hpp"
#include "core/crypto.hpp"
#include "data_structures/array_list.hpp"
#include "data_structures/bitmap.hpp"
#include "data_structures/doubly_linked_list.hpp"
#include "data_structures/file_tree.hpp"
#include "data_structures/graph.hpp"
#include "data_structures/hash_map.hpp"
#include "data_structures/merkle_tree.hpp"
#include "data_structures/priority_queue.hpp"
#include "data_structures/queue.hpp"

using namespace nx;

using Clock = std::chrono::steady_clock;

namespace {

FILE* g_csv = nullptr;

double msSince(Clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
}

void csv(const char* experiment, const char* variant, long long n, const char* metric, double value,
         const char* unit) {
    if (!g_csv) return;
    std::fprintf(g_csv, "%s,%s,%lld,%s,%.4f,%s\n", experiment, variant, n, metric, value, unit);
}

void section(const char* title) {
    std::printf("\n=== %s ===\n", title);
}

std::vector<long long> makeData(int n, int pattern) {
    std::vector<long long> v(static_cast<std::size_t>(n));
    std::mt19937_64 rng(20240101ULL + static_cast<unsigned long long>(n));
    switch (pattern) {
    case 0:
        for (auto& x : v) x = static_cast<long long>(rng() % 1000000000ULL);
        break;
    case 1:
        for (int i = 0; i < n; ++i) v[static_cast<std::size_t>(i)] = i;
        for (int k = 0; k < std::max(1, n / 50); ++k) {
            const int i = static_cast<int>(rng() % static_cast<std::size_t>(n));
            const int j = static_cast<int>(rng() % static_cast<std::size_t>(n));
            std::swap(v[static_cast<std::size_t>(i)], v[static_cast<std::size_t>(j)]);
        }
        break;
    case 2:
        for (int i = 0; i < n; ++i) v[static_cast<std::size_t>(i)] = n - i;
        break;
    case 3:
        for (auto& x : v) x = static_cast<long long>(rng() % 16);
        break;
    default:
        std::fill(v.begin(), v.end(), 7);
        break;
    }
    return v;
}

const char* patternName(int p) {
    static const char* names[] = {"random", "nearlySorted", "reverse", "duplicates", "allEqual"};
    return names[p];
}

// ---------------- 1. 排序 ----------------
void benchSort() {
    section("排序算法（耗时 ms · 比较次数 · 移动次数）");
    std::printf("%-14s %-8s %8s %10s %12s %12s\n", "算法", "数据形态", "n", "耗时(ms)", "比较次数", "移动次数");
    auto less = [](long long a, long long b) { return a < b; };
    const int sizes[] = {1000, 5000, 20000, 100000};
    for (int pattern = 0; pattern < 5; ++pattern) {
        for (int n : sizes) {
            const std::vector<long long> base = makeData(n, pattern);
            struct Algo {
                const char* name;
                int id;
            };
            const Algo algos[] = {{"insertionSort", 0}, {"quickSort", 1}, {"mergeSort", 2}};
            for (const Algo& a : algos) {
                if (a.id == 0 && n > 5000) continue; // 插入排序 O(n²)，大规模跳过
                std::vector<long long> v = base;
                algo::SortStats st;
                if (a.id == 0) st = algo::insertionSort(v, less);
                else if (a.id == 1) st = algo::quickSort(v, less);
                else st = algo::mergeSort(v, less);
                std::printf("%-14s %-10s %8d %10.3f %12lld %12lld\n", a.name, patternName(pattern), n,
                            st.elapsedMs, st.comparisons, st.moves);
                csv("sort", (std::string(a.name) + "-" + patternName(pattern)).c_str(), n, "timeMs", st.elapsedMs, "ms");
                csv("sort", (std::string(a.name) + "-" + patternName(pattern)).c_str(), n, "comparisons",
                    static_cast<double>(st.comparisons), "count");
                csv("sort", (std::string(a.name) + "-" + patternName(pattern)).c_str(), n, "moves",
                    static_cast<double>(st.moves), "count");
            }
        }
    }
}

// ---------------- 2. 查找 ----------------
void benchSearch() {
    section("查找算法（1000 次随机查询平均）");
    std::printf("%-12s %10s %14s %12s %12s\n", "算法", "n", "平均耗时(us)", "平均比较次数", "吞吐(查询/秒)");
    auto less = [](long long a, long long b) { return a < b; };
    for (int n : {1000, 10000, 100000, 1000000}) {
        std::vector<long long> v(static_cast<std::size_t>(n));
        std::mt19937_64 rng(99);
        for (int i = 0; i < n; ++i) v[static_cast<std::size_t>(i)] = static_cast<long long>(i) * 2;
        ds::HashMap<std::string, int> hm(static_cast<std::size_t>(n) * 2);
        for (int i = 0; i < n; ++i) hm.insertOrAssign("k" + std::to_string(v[static_cast<std::size_t>(i)]), i);

        const int queries = 1000;
        std::vector<long long> keys;
        for (int q = 0; q < queries; ++q) keys.push_back(v[static_cast<std::size_t>(rng() % static_cast<std::size_t>(n))]);

        // 顺序查找
        clock_t c0 = std::clock();
        long long cmpLinear = 0;
        auto t0 = Clock::now();
        for (long long k : keys) {
            const auto st = algo::linearSearch(v, k, less);
            cmpLinear += st.comparisons;
        }
        double msLinear = msSince(t0);
        (void)c0;
        // 二分查找
        long long cmpBinary = 0;
        t0 = Clock::now();
        for (long long k : keys) {
            const auto st = algo::binarySearch(v, k, less);
            cmpBinary += st.comparisons;
        }
        const double msBinary = msSince(t0);
        // 哈希查找
        t0 = Clock::now();
        long long found = 0;
        for (long long k : keys) {
            if (hm.find("k" + std::to_string(k))) ++found;
        }
        const double msHash = msSince(t0);
        (void)found;

        struct Row {
            const char* name;
            double ms;
            double cmp;
        };
        const Row rows[] = {{"linearSearch", msLinear, static_cast<double>(cmpLinear) / queries},
                            {"binarySearch", msBinary, static_cast<double>(cmpBinary) / queries},
                            {"hashLookup", msHash, 1.0}};
        for (const Row& r : rows) {
            const double usPerQuery = r.ms * 1000.0 / queries;
            std::printf("%-12s %10d %14.4f %12.1f %12.0f\n", r.name, n, usPerQuery, r.cmp, 1e6 / usPerQuery);
            csv("search", r.name, n, "timeUsPerQuery", usPerQuery, "us");
            csv("search", r.name, n, "comparisons", r.cmp, "count");
        }
    }
}

// ---------------- 3. 链表 ----------------
void benchList() {
    section("双向链表操作（n = 100000，单次操作平均耗时 ns）");
    std::printf("%-22s %14s\n", "操作", "平均耗时(ns)");
    const int n = 100000;
    {   // 预热：消除首次大块内存分配的冷启动影响
        ds::DoublyLinkedList<int> warm;
        for (int i = 0; i < 20000; ++i) warm.pushBack(i);
        for (int i = 0; i < 20000; ++i) warm.pushFront(i);
        while (!warm.empty()) warm.removeAt(0);
    }
    ds::DoublyLinkedList<int> list;
    auto t0 = Clock::now();
    for (int i = 0; i < n; ++i) list.pushBack(i);
    double msPushBack = msSince(t0);

    t0 = Clock::now();
    for (int i = 0; i < n; ++i) list.pushFront(i);
    double msPushFront = msSince(t0);

    t0 = Clock::now();
    for (int i = 0; i < n; ++i) {
        auto v = list.removeAt(static_cast<std::size_t>(i % 2 == 0 ? 0 : list.size() - 1));
        if (!v) break;
    }
    double msRemoveEnds = msSince(t0);

    // 中部插入/删除：O(min(i, n-i))，随规模线性增长
    ds::DoublyLinkedList<int> mid;
    for (int i = 0; i < n; ++i) mid.pushBack(i);
    t0 = Clock::now();
    for (int i = 0; i < 1000; ++i) {
        mid.insertAt(mid.size() / 2, i);
        mid.removeAt(mid.size() / 2);
    }
    double msMid = msSince(t0);

    t0 = Clock::now();
    long long cmp = 0;
    const int idx = mid.findIf([n](int v) { return v == n - 1; }, &cmp);
    double msFind = msSince(t0);
    (void)idx;

    t0 = Clock::now();
    mid.reverse();
    double msReverse = msSince(t0);

    std::printf("%-22s %14.2f\n", "pushBack", msPushBack * 1e6 / n);
    std::printf("%-22s %14.2f\n", "pushFront", msPushFront * 1e6 / n);
    std::printf("%-22s %14.2f\n", "removeFront/Back", msRemoveEnds * 1e6 / n);
    std::printf("%-22s %14.2f\n", "insert+remove@middle", msMid * 1e6 / 2000);
    std::printf("%-22s %14.2f\n", "findIf(full scan)", msFind * 1e6);
    std::printf("%-22s %14.2f\n", "reverse(O(n))", msReverse * 1e6);
    csv("list", "pushBack", n, "timeNsPerOp", msPushBack * 1e6 / n, "ns");
    csv("list", "pushFront", n, "timeNsPerOp", msPushFront * 1e6 / n, "ns");
    csv("list", "removeEnds", n, "timeNsPerOp", msRemoveEnds * 1e6 / n, "ns");
    csv("list", "insertRemoveMiddle", n, "timeNsPerOp", msMid * 1e6 / 2000, "ns");
    csv("list", "findIf", n, "timeNsPerOp", msFind * 1e6, "ns");
    csv("list", "reverse", n, "timeNsPerOp", msReverse * 1e6, "ns");

    // 链表 vs 动态数组：随机位置插入（n=20000，各 2000 次）
    section("双向链表 vs 动态数组：随机下标插入（2000 次平均 ns）");
    const int m = 20000;
    ds::DoublyLinkedList<int> ll;
    ds::ArrayList<int> arr;
    for (int i = 0; i < m; ++i) { ll.pushBack(i); arr.pushBack(i); }
    std::mt19937 rng(5);
    std::vector<std::size_t> pos;
    for (int i = 0; i < 2000; ++i) pos.push_back(static_cast<std::size_t>(rng() % static_cast<std::size_t>(m)));
    t0 = Clock::now();
    for (std::size_t p : pos) ll.insertAt(p, 1);
    double msLl = msSince(t0);
    t0 = Clock::now();
    for (std::size_t p : pos) arr.insertAt(p, 1);
    double msArr = msSince(t0);
    std::printf("%-22s %14.2f\n", "DoublyLinkedList", msLl * 1e6 / 2000);
    std::printf("%-22s %14.2f\n", "ArrayList", msArr * 1e6 / 2000);
    csv("list", "insertRandom-DoublyLinkedList", m, "timeNsPerOp", msLl * 1e6 / 2000, "ns");
    csv("list", "insertRandom-ArrayList", m, "timeNsPerOp", msArr * 1e6 / 2000, "ns");
}

// ---------------- 4. 队列与优先队列 ----------------
void benchQueueHeap() {
    section("队列与优先队列（总耗时 ms，单次操作 ns）");
    for (int n : {100000, 1000000}) {
        // 链式队列
        ds::LinkedQueue<int> q;
        auto t0 = Clock::now();
        for (int i = 0; i < n; ++i) q.enqueue(i);
        for (int i = 0; i < n; ++i) { auto v = q.dequeue(); (void)v; }
        double msQ = msSince(t0);

        // 循环队列（容量 4096，反复回绕）
        ds::CircularQueue<int> cq(4096);
        t0 = Clock::now();
        int pushed = 0, popped = 0;
        while (popped < n) {
            while (pushed < n && cq.enqueue(pushed)) ++pushed;
            auto v = cq.dequeue();
            if (v) ++popped;
        }
        double msCq = msSince(t0);

        std::printf("链式队列        n=%8d  enqueue+dequeue: %9.2f ms  (%.1f ns/对)\n", n, msQ, msQ * 1e6 / n);
        std::printf("循环队列(4096)  n=%8d  enqueue+dequeue: %9.2f ms  (%.1f ns/对)\n", n, msCq, msCq * 1e6 / n);
        csv("queue", "LinkedQueue", n, "timeMs", msQ, "ms");
        csv("queue", "LinkedQueue", n, "nsPerPair", msQ * 1e6 / n, "ns");
        csv("queue", "CircularQueue", n, "timeMs", msCq, "ms");
        csv("queue", "CircularQueue", n, "nsPerPair", msCq * 1e6 / n, "ns");
    }

    // 优先队列：随机 push/pop、Floyd 建堆、优先级更新
    for (int n : {100000, 1000000}) {
        std::vector<long long> keys(static_cast<std::size_t>(n));
        std::mt19937_64 rng(7);
        for (auto& k : keys) k = static_cast<long long>(rng());
        auto cmp = [](long long a, long long b) { return a > b; };
        ds::PriorityQueue<long long, decltype(cmp)> pq(cmp);
        auto t0 = Clock::now();
        for (long long k : keys) pq.push(k);
        const double msPush = msSince(t0);
        t0 = Clock::now();
        for (int i = 0; i < n; ++i) { auto v = pq.pop(); (void)v; }
        const double msPop = msSince(t0);

        ds::ArrayList<long long> items;
        for (long long k : keys) items.pushBack(k);
        ds::PriorityQueue<long long, decltype(cmp)> pq2(cmp);
        t0 = Clock::now();
        pq2.build(items);
        const double msBuild = msSince(t0);

        std::printf("优先队列 n=%8d  push: %8.2f ms  pop: %8.2f ms  Floyd建堆: %8.2f ms\n", n, msPush, msPop, msBuild);
        csv("heap", "push", n, "timeMs", msPush, "ms");
        csv("heap", "push", n, "nsPerOp", msPush * 1e6 / n, "ns");
        csv("heap", "pop", n, "timeMs", msPop, "ms");
        csv("heap", "pop", n, "nsPerOp", msPop * 1e6 / n, "ns");
        csv("heap", "floydBuild", n, "timeMs", msBuild, "ms");
        csv("heap", "floydBuild", n, "nsPerOp", msBuild * 1e6 / n, "ns");
        (void)pq2;
    }

    // 调度场景：老化重建（build O(n)）开销
    {
        auto cmp = [](int a, int b) { return a > b; };
        ds::PriorityQueue<int, decltype(cmp)> pq(cmp);
        for (int i = 0; i < 1000; ++i) pq.push(i);
        auto t0 = Clock::now();
        for (int i = 0; i < 1000; ++i) {
            ds::ArrayList<int> items;
            for (int v : pq.data()) items.pushBack(v);
            pq.build(std::move(items));
        }
        const double ms = msSince(t0);
        std::printf("调度老化重建（1000 个待调度任务 × 1000 次 build）: %.3f ms 总计，每次 %.4f ms\n", ms, ms / 1000);
        csv("heap", "agingRebuild", 1000, "timeMsPerRebuild", ms / 1000, "ms");
    }
}

// ---------------- 5. 目录树 ----------------
void benchTree() {
    section("文件目录多叉树（构建 / DFS / BFS / 统计 / 序列化）");
    for (int nodes : {10000, 100000}) {
        ds::FileTree tree;
        auto t0 = Clock::now();
        std::vector<ds::FileNode*> dirs;
        dirs.push_back(tree.root());
        std::size_t cursor = 0;
        int created = 0;
        while (created < nodes) {
            // 广度优先构建：每个目录最多 8 个子节点，每 3 个节点中有 1 个目录，保证树深为对数级
            while (cursor < dirs.size() && dirs[cursor]->children.size() >= 8) ++cursor;
            ds::FileNode* parent = cursor < dirs.size() ? dirs[cursor] : tree.root();
            const std::string name = "item-" + std::to_string(created);
            if (created % 3 == 0) {
                ds::FileNode* d = tree.addNode(parent, name, true);
                if (d) dirs.push_back(d);
            } else {
                tree.addNode(parent, name, false, 1024 + static_cast<uint64_t>(created));
            }
            ++created;
        }
        const double msBuild = msSince(t0);
        t0 = Clock::now();
        const auto dfs = tree.dfsPreorder();
        const double msDfs = msSince(t0);
        t0 = Clock::now();
        const auto bfs = tree.bfs();
        const double msBfs = msSince(t0);
        t0 = Clock::now();
        const uint64_t total = tree.computeDirSize(tree.root());
        const double msSize = msSince(t0);
        t0 = Clock::now();
        const std::string json = tree.serialize();
        const double msSer = msSince(t0);
        ds::FileTree copy;
        t0 = Clock::now();
        std::string err;
        const bool ok = ds::FileTree::deserialize(json, copy, &err);
        const double msDeser = msSince(t0);
        std::printf("n=%7d  构建 %8.3f  DFS %7.3f  BFS %7.3f  大小统计 %7.3f  序列化 %7.3f  反序列化 %7.3f ms  (总大小 %llu, 反序列化% s)\n",
                    nodes, msBuild, msDfs, msBfs, msSize, msSer, msDeser,
                    static_cast<unsigned long long>(total), ok ? "成功" : "失败");
        csv("tree", "build", nodes, "timeMs", msBuild, "ms");
        csv("tree", "dfs", nodes, "timeMs", msDfs, "ms");
        csv("tree", "bfs", nodes, "timeMs", msBfs, "ms");
        csv("tree", "computeDirSize", nodes, "timeMs", msSize, "ms");
        csv("tree", "serialize", nodes, "timeMs", msSer, "ms");
        csv("tree", "deserialize", nodes, "timeMs", msDeser, "ms");
        if (dfs.size() != bfs.size()) std::printf("  [警告] DFS/BFS 节点数不一致\n");
    }
}

// ---------------- 6. Merkle 树 ----------------
void benchMerkle() {
    section("Merkle 树（SHA-256 叶子，构建 / 证明验证）");
    std::mt19937 rng(3);
    for (int n : {1024, 16384, 131072}) {
        std::vector<crypto::Sha256> leaves(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) leaves[static_cast<std::size_t>(i)] = crypto::sha256("leaf-" + std::to_string(i));
        ds::MerkleTree t;
        auto t0 = Clock::now();
        t.build(leaves);
        const double msBuild = msSince(t0);
        t0 = Clock::now();
        int verified = 0;
        for (int q = 0; q < 1000; ++q) {
            const std::size_t idx = rng() % static_cast<std::size_t>(n);
            const auto proof = t.proof(idx);
            if (ds::MerkleTree::verifyProof(idx, leaves.size(), leaves[idx], proof, t.root())) ++verified;
        }
        const double msVerify = msSince(t0);
        std::printf("n=%7d  构建 %8.3f ms  1000 次证明生成+验证 %8.3f ms (%.2f us/次, 通过 %d)\n", n, msBuild,
                    msVerify, msVerify * 1000.0 / 1000, verified);
        csv("merkle", "build", n, "timeMs", msBuild, "ms");
        csv("merkle", "proofVerify", n, "timeUsPerOp", msVerify * 1000.0 / 1000, "us");
    }
}

// ---------------- 7. 哈希表与位图 ----------------
void benchHashBitmap() {
    section("哈希表（链地址法 + 质数桶）");
    for (int n : {10000, 100000, 1000000}) {
        ds::HashMap<std::string, int> hm;
        auto t0 = Clock::now();
        for (int i = 0; i < n; ++i) hm.insertOrAssign("device-or-task-key-" + std::to_string(i), i);
        const double msInsert = msSince(t0);
        std::string found;
        t0 = Clock::now();
        int hits = 0;
        for (int i = 0; i < n; ++i) {
            if (hm.find("device-or-task-key-" + std::to_string(i))) ++hits;
        }
        const double msFind = msSince(t0);
        std::printf("n=%8d  插入 %8.2f ms (%.1f ns/op)  查找 %8.2f ms (%.1f ns/op)  桶数 %zu  装载因子 %.3f  最长链 %zu  命中 %d\n",
                    n, msInsert, msInsert * 1e6 / n, msFind, msFind * 1e6 / n, hm.bucketCount(),
                    hm.loadFactor(), hm.maxChainLength(), hits);
        csv("hashmap", "insert", n, "nsPerOp", msInsert * 1e6 / n, "ns");
        csv("hashmap", "find", n, "nsPerOp", msFind * 1e6 / n, "ns");
        csv("hashmap", "maxChain", n, "count", static_cast<double>(hm.maxChainLength()), "count");
    }

    section("位图（断点续传 1,000,000 分块）");
    {
        const int n = 1000000;
        ds::Bitmap bm(static_cast<std::size_t>(n), false);
        auto t0 = Clock::now();
        for (int i = 0; i < n; i += 2) bm.set(static_cast<std::size_t>(i));
        const double msSet = msSince(t0);
        t0 = Clock::now();
        const std::size_t c = bm.count();
        const double msCount = msSince(t0);
        t0 = Clock::now();
        const int first = bm.firstClear();
        const double msFirst = msSince(t0);
        t0 = Clock::now();
        const auto bytes = bm.toBytes();
        const double msSer = msSince(t0);
        std::printf("set %d 位: %.3f ms (%0.1f ns/位)  count: %.3f ms (%zu)  firstClear: %.4f ms [%d]  序列化 %.3f ms (%zu 字节)\n",
                    n / 2, msSet, msSet * 1e6 / (n / 2), msCount, c, msFirst, first, msSer, bytes.size());
        csv("bitmap", "set", n, "nsPerOp", msSet * 1e6 / (n / 2), "ns");
        csv("bitmap", "count", n, "timeMs", msCount, "ms");
        csv("bitmap", "serialize", n, "timeMs", msSer, "ms");
    }
}

// ---------------- 8. 图与 Dijkstra ----------------
void benchGraph() {
    section("设备拓扑图（邻接表）BFS / DFS / Dijkstra（50 次平均 ms）");
    std::mt19937 rng(11);
    for (int V : {50, 200, 800}) {
        ds::Graph g;
        for (int i = 0; i < V; ++i) g.addVertex("dev-" + std::to_string(i), "设备" + std::to_string(i));
        int edges = 0;
        for (int i = 0; i < V * 4; ++i) {
            const int u = static_cast<int>(rng() % static_cast<std::size_t>(V));
            const int v = static_cast<int>(rng() % static_cast<std::size_t>(V));
            if (u == v) continue;
            if (g.addEdge("dev-" + std::to_string(u), "dev-" + std::to_string(v),
                          1.0 + static_cast<double>(rng() % 500) / 10.0))
                ++edges;
        }
        auto t0 = Clock::now();
        for (int r = 0; r < 50; ++r) (void)g.bfs(static_cast<int>(rng() % static_cast<std::size_t>(V)));
        const double msBfs = msSince(t0) / 50;
        t0 = Clock::now();
        for (int r = 0; r < 50; ++r) (void)g.dfs(static_cast<int>(rng() % static_cast<std::size_t>(V)));
        const double msDfs = msSince(t0) / 50;
        t0 = Clock::now();
        int found = 0;
        for (int r = 0; r < 50; ++r) {
            const auto res = g.dijkstra(static_cast<int>(rng() % static_cast<std::size_t>(V)),
                                        static_cast<int>(rng() % static_cast<std::size_t>(V)));
            if (res.found) ++found;
        }
        const double msDij = msSince(t0) / 50;
        std::printf("V=%4d E=%5d  BFS %.4f ms  DFS %.4f ms  Dijkstra %.4f ms  (可达 %d/50)\n", V, edges, msBfs,
                    msDfs, msDij, found);
        csv("graph", "bfs", V, "timeMs", msBfs, "ms");
        csv("graph", "dfs", V, "timeMs", msDfs, "ms");
        csv("graph", "dijkstra", V, "timeMs", msDij, "ms");
    }
}

// ---------------- 9. SHA-256 吞吐（分块大小影响） ----------------
void benchSha() {
    section("SHA-256 吞吐（对不同分块大小，64 MiB 数据流式哈希）");
    const int64_t total = 64LL * 1024 * 1024;
    std::vector<char> buf(static_cast<std::size_t>(total));
    std::mt19937 rng(1);
    for (std::size_t i = 0; i < buf.size(); i += 4096) buf[i] = static_cast<char>(rng() & 0xFF);
    for (int chunk : {64 * 1024, 256 * 1024, 1024 * 1024, 4 * 1024 * 1024}) {
        crypto::Sha256Stream st;
        st.init();
        auto t0 = Clock::now();
        for (int64_t off = 0; off < total; off += chunk) {
            const std::size_t len = static_cast<std::size_t>(std::min<int64_t>(chunk, total - off));
            const crypto::Sha256 h = crypto::sha256(buf.data() + off, len);
            (void)h;
            st.update(buf.data() + off, len);
        }
        crypto::Sha256 out{};
        st.final(out);
        const double ms = msSince(t0);
        const double mbps = static_cast<double>(total) / (1024.0 * 1024.0) / (ms / 1000.0);
        std::printf("分块 %6d KB: 整文件哈希+分块哈希 %.2f ms  吞吐 %.1f MB/s\n", chunk / 1024, ms, mbps);
        csv("sha256", "hash", chunk, "throughputMBps", mbps, "MB/s");
    }
}

} // namespace

int main(int argc, char** argv) {
    const char* csvPath = argc > 1 ? argv[1] : "bench_core.csv";
    g_csv = std::fopen(csvPath, "w");
    if (g_csv) std::fprintf(g_csv, "experiment,variant,n,metric,value,unit\n");
    std::printf("NexusTransfer 算法基准测试（结果写入 %s）\n", csvPath);
    benchSort();
    benchSearch();
    benchList();
    benchQueueHeap();
    benchTree();
    benchMerkle();
    benchHashBitmap();
    benchGraph();
    benchSha();
    if (g_csv) std::fclose(g_csv);
    std::printf("\n完成。\n");
    return 0;
}
