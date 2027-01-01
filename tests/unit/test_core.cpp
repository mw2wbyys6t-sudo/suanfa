// NexusTransfer — 核心数据结构与算法单元测试
#include <gtest/gtest.h>

#include <algorithm>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "algorithms/search.hpp"
#include "algorithms/sort.hpp"
#include "core/events.hpp"
#include "core/json.hpp"
#include "data_structures/array_list.hpp"
#include "data_structures/bitmap.hpp"
#include "data_structures/doubly_linked_list.hpp"
#include "data_structures/file_tree.hpp"
#include "data_structures/graph.hpp"
#include "data_structures/hash_map.hpp"
#include "data_structures/merkle_tree.hpp"
#include "data_structures/priority_queue.hpp"
#include "data_structures/queue.hpp"
#include "data_structures/stack.hpp"

using namespace nx;

// ============================ ArrayList ============================
TEST(ArrayList, BasicOperations) {
    ds::ArrayList<int> a;
    EXPECT_TRUE(a.empty());
    for (int i = 0; i < 1000; ++i) a.pushBack(i);
    EXPECT_EQ(a.size(), 1000u);
    EXPECT_GE(a.capacity(), 1000u);
    a.insertAt(0, -1);
    a.insertAt(500, -2);
    EXPECT_EQ(a[0], -1);
    EXPECT_EQ(a[499], 498);
    EXPECT_EQ(a[500], -2);
    EXPECT_EQ(a[501], 499);
    EXPECT_EQ(a.size(), 1002u);
    a.removeAt(0); // 去掉 -1，-2 前移到下标 499
    EXPECT_EQ(a[499], -2);
    EXPECT_EQ(a[500], 499);
    a.removeAt(499); // 去掉 -2，恢复 0..999
    EXPECT_EQ(a[0], 0);
    EXPECT_EQ(a[499], 499);
    EXPECT_EQ(a[500], 500);
    EXPECT_EQ(a.size(), 1000u);

    ds::ArrayList<int> b = a; // 深拷贝
    b.popBack();
    EXPECT_EQ(a.size(), 1000u);
    EXPECT_EQ(b.size(), 999u);
    ds::ArrayList<int> c = std::move(b);
    EXPECT_EQ(c.size(), 999u);
    EXPECT_TRUE(b.empty());
    c.shrinkToFit();
    EXPECT_EQ(c.capacity(), 999u);
    // 删除所有偶数
    auto before = c.size();
    const std::size_t removed = c.removeIf([](int v) { return v % 2 == 0; });
    EXPECT_EQ(c.size() + removed, before);
    for (int v : c) EXPECT_EQ(v % 2, 1);
    EXPECT_THROW(c.at(99999), std::out_of_range);
}

TEST(ArrayList, StringElements) {
    ds::ArrayList<std::string> a;
    for (int i = 0; i < 200; ++i) a.pushBack("item-" + std::to_string(i));
    a.insertAt(100, "inserted");
    EXPECT_EQ(a[100], "inserted");
    a.removeAt(0);
    EXPECT_EQ(a[0], "item-1");
    ds::ArrayList<std::string> b;
    b = a;
    EXPECT_EQ(b[99], "inserted");
}

// ============================ DoublyLinkedList ============================
TEST(DoublyLinkedList, PushPopInsertRemove) {
    ds::DoublyLinkedList<int> l;
    EXPECT_TRUE(l.empty());
    for (int i = 0; i < 5; ++i) l.pushBack(i);
    l.pushFront(-1);
    EXPECT_EQ(l.size(), 6u);
    EXPECT_EQ(l.front(), -1);
    EXPECT_EQ(l.back(), 4);
    EXPECT_TRUE(l.insertAt(3, 99));
    EXPECT_EQ(l.indexOf(99), 3);
    EXPECT_FALSE(l.insertAt(100, 1)); // 越界
    auto v = l.removeAt(3);
    ASSERT_TRUE(v.has_value());
    EXPECT_EQ(*v, 99);
    EXPECT_EQ(l.indexOf(99), -1);
    EXPECT_FALSE(l.removeAt(99).has_value());
    EXPECT_EQ(*l.popFront(), -1);
    EXPECT_EQ(*l.popBack(), 4);
    EXPECT_EQ(l.size(), 4u);
}

TEST(DoublyLinkedList, MoveAndReverse) {
    ds::DoublyLinkedList<int> l;
    for (int i = 0; i < 6; ++i) l.pushBack(i); // 0 1 2 3 4 5
    EXPECT_TRUE(l.move(0, 5));                  // 1 2 3 4 5 0
    EXPECT_EQ(l.toVector(), (std::vector<int>{1, 2, 3, 4, 5, 0}));
    EXPECT_TRUE(l.move(5, 0)); // 0 1 2 3 4 5
    EXPECT_EQ(l.toVector(), (std::vector<int>{0, 1, 2, 3, 4, 5}));
    EXPECT_TRUE(l.move(3, 1)); // 0 3 1 2 4 5
    EXPECT_EQ(l.toVector(), (std::vector<int>{0, 3, 1, 2, 4, 5}));
    l.reverse();
    EXPECT_EQ(l.toVector(), (std::vector<int>{5, 4, 2, 1, 3, 0}));
    l.reverse();
    EXPECT_EQ(l.toVector(), (std::vector<int>{0, 3, 1, 2, 4, 5}));
    std::vector<int> rev;
    l.reverseForEach([&](int v, std::size_t) { rev.push_back(v); });
    EXPECT_EQ(rev, (std::vector<int>{5, 4, 2, 1, 3, 0}));
}

TEST(DoublyLinkedList, CopyMoveAndFind) {
    ds::DoublyLinkedList<std::string> l;
    l.pushBack("a");
    l.pushBack("b");
    l.pushBack("c");
    long long cmp = 0;
    EXPECT_EQ(l.findIf([](const std::string& s) { return s == "c"; }, &cmp), 2);
    EXPECT_EQ(cmp, 3);
    EXPECT_EQ(l.findIf([](const std::string& s) { return s == "z"; }, &cmp), -1);
    EXPECT_EQ(cmp, 3);

    ds::DoublyLinkedList<std::string> copy = l;
    copy.pushBack("d");
    EXPECT_EQ(l.size(), 3u);
    EXPECT_EQ(copy.size(), 4u);
    ds::DoublyLinkedList<std::string> moved = std::move(copy);
    EXPECT_EQ(moved.size(), 4u);
    EXPECT_TRUE(copy.empty());
    EXPECT_EQ(moved.back(), "d");
    // 迭代器正向/反向
    std::string joined;
    for (const auto& s : moved) joined += s;
    EXPECT_EQ(joined, "abcd");
}

// ============================ 队列 ============================
TEST(Queue, LinkedQueueFifo) {
    ds::LinkedQueue<int> q;
    for (int i = 0; i < 100; ++i) q.enqueue(i);
    EXPECT_EQ(q.size(), 100u);
    for (int i = 0; i < 100; ++i) {
        auto v = q.dequeue();
        ASSERT_TRUE(v.has_value());
        EXPECT_EQ(*v, i);
    }
    EXPECT_TRUE(q.empty());
    EXPECT_FALSE(q.dequeue().has_value());
}

TEST(Queue, CircularQueueRingBuffer) {
    ds::CircularQueue<int> q(4);
    EXPECT_TRUE(q.empty());
    for (int i = 1; i <= 4; ++i) EXPECT_TRUE(q.enqueue(i));
    EXPECT_TRUE(q.full());
    EXPECT_FALSE(q.enqueue(5));
    // 反复入队/出队，验证环形复用（head/tail 取模回绕）
    for (int round = 0; round < 100; ++round) {
        auto v = q.dequeue();
        ASSERT_TRUE(v.has_value());
        EXPECT_EQ(*v, round + 1);
        EXPECT_TRUE(q.enqueue(round + 5));
    }
    // 逻辑顺序与缓冲区一致
    int expect = 101;
    q.forEach([&](int v, std::size_t) { EXPECT_EQ(v, expect++); });
    while (!q.empty()) q.dequeue();
    EXPECT_FALSE(q.dequeue().has_value());
    EXPECT_EQ(q.headIndex(), q.tailIndex());
}

// ============================ 栈 ============================
TEST(Stack, PushPopCapacity) {
    ds::Stack<int> s;
    for (int i = 0; i < 100; ++i) s.push(i);
    EXPECT_EQ(s.size(), 100u);
    EXPECT_GE(s.capacity(), 100u);
    EXPECT_EQ(s.top(), 99);
    for (int i = 99; i >= 0; --i) {
        auto v = s.pop();
        ASSERT_TRUE(v.has_value());
        EXPECT_EQ(*v, i);
    }
    EXPECT_TRUE(s.empty());
    EXPECT_FALSE(s.pop().has_value());
    s.reserve(64);
    EXPECT_GE(s.capacity(), 64u);
    s.shrinkToFit();
    EXPECT_LE(s.capacity(), 64u);
    ds::Stack<std::string> ss;
    ss.push("a");
    ss.push("b");
    EXPECT_EQ(ss.top(), "b");
    ss.clear();
    EXPECT_TRUE(ss.empty());
}

// ============================ 优先队列（二叉堆） ============================
struct TaskLike {
    int id;
    int priority;
};

TEST(PriorityQueue, OrderingMatchesSortedReference) {
    auto cmp = [](const TaskLike& a, const TaskLike& b) {
        if (a.priority != b.priority) return a.priority > b.priority;
        return a.id < b.id;
    };
    auto key = [](const TaskLike& t) { return static_cast<long long>(t.priority); };
    ds::PriorityQueue<TaskLike, decltype(cmp), decltype(key)> pq(cmp, key);
    std::mt19937 rng(7);
    std::vector<TaskLike> ref;
    for (int i = 0; i < 500; ++i) {
        TaskLike t{i, static_cast<int>(rng() % 4)};
        pq.push(t);
        ref.push_back(t);
        ASSERT_TRUE(pq.isValidHeap());
    }
    std::sort(ref.begin(), ref.end(), cmp);
    for (const TaskLike& expect : ref) {
        auto top = pq.pop();
        ASSERT_TRUE(top.has_value());
        EXPECT_EQ(top->id, expect.id);
        ASSERT_TRUE(pq.isValidHeap());
    }
    EXPECT_TRUE(pq.empty());
    EXPECT_GT(pq.comparisons(), 0);
}

TEST(PriorityQueue, UpdateRemoveAndBuild) {
    auto cmp = [](int a, int b) { return a > b; };
    ds::PriorityQueue<int, decltype(cmp)> pq(cmp);
    for (int v : {5, 1, 9, 3, 7}) pq.push(v);
    EXPECT_EQ(pq.top(), 9);
    // 提高某个元素的优先级
    const int idx = pq.indexIf([](int v) { return v == 3; });
    ASSERT_GE(idx, 0);
    EXPECT_TRUE(pq.updateAt(static_cast<std::size_t>(idx), 100));
    EXPECT_TRUE(pq.isValidHeap());
    EXPECT_EQ(pq.top(), 100);
    // 降低优先级
    const int idx2 = pq.indexIf([](int v) { return v == 100; });
    EXPECT_TRUE(pq.updateAt(static_cast<std::size_t>(idx2), 0));
    EXPECT_TRUE(pq.isValidHeap());
    EXPECT_EQ(pq.top(), 9);
    // 任意位置删除
    const int idx3 = pq.indexIf([](int v) { return v == 7; });
    ASSERT_GE(idx3, 0);
    auto removed = pq.removeAt(static_cast<std::size_t>(idx3));
    ASSERT_TRUE(removed.has_value());
    EXPECT_EQ(*removed, 7);
    EXPECT_TRUE(pq.isValidHeap());
    EXPECT_EQ(pq.size(), 4u);
    // O(n) 建堆
    ds::ArrayList<int> items{4, 8, 1, 9, 2, 6, 3};
    pq.build(items);
    EXPECT_TRUE(pq.isValidHeap());
    EXPECT_EQ(pq.top(), 9);
    EXPECT_EQ(pq.pop(), 9);
    EXPECT_EQ(pq.pop(), 8);
}

// ============================ 哈希表 ============================
TEST(HashMap, InsertFindRemoveRehash) {
    ds::HashMap<std::string, int> m(4);
    EXPECT_EQ(m.bucketCount(), 17u); // 初始质数桶
    for (int i = 0; i < 5000; ++i) ASSERT_TRUE(m.insert("key-" + std::to_string(i), i));
    EXPECT_EQ(m.size(), 5000u);
    EXPECT_FALSE(m.insert("key-1", 999)); // 已存在
    EXPECT_LE(m.loadFactor(), 0.75);
    for (int i = 0; i < 5000; ++i) {
        int* v = m.find("key-" + std::to_string(i));
        ASSERT_NE(v, nullptr);
        EXPECT_EQ(*v, i);
    }
    EXPECT_EQ(m.find("missing"), nullptr);
    EXPECT_TRUE(m.remove("key-100"));
    EXPECT_FALSE(m.remove("key-100"));
    EXPECT_EQ(m.size(), 4999u);
    EXPECT_EQ(m.find("key-100"), nullptr);
    int count = 0;
    m.forEach([&](const std::string&, int) { ++count; });
    EXPECT_EQ(count, 4999);
    // 拷贝独立
    ds::HashMap<std::string, int> copy = m;
    copy.insertOrAssign("new", 1);
    EXPECT_EQ(m.find("new"), nullptr);
    EXPECT_NE(copy.find("new"), nullptr);
    // 冲突链非空说明发生了冲突处理（链地址法）
    EXPECT_GE(m.bucketCount(), 5000u);
}

TEST(HashMap, IntegerKeysAndCollisions) {
    ds::HashMap<int, int> m(8);
    for (int i = 0; i < 2000; ++i) m.insertOrAssign(i * 17, i);
    EXPECT_EQ(*m.find(17 * 1999), 1999);
    EXPECT_EQ(m.size(), 2000u);
    EXPECT_GT(m.lastProbes(), 0);
    m.resetProbeStats();
    m.find(12345);
    EXPECT_GE(m.lastProbes(), 1);
    EXPECT_LE(m.maxChainLength(), 20u);
}

// ============================ 位图 ============================
TEST(Bitmap, SetTestCountSerialize) {
    ds::Bitmap bm(130, false);
    EXPECT_EQ(bm.size(), 130u);
    EXPECT_EQ(bm.count(), 0u);
    EXPECT_FALSE(bm.allSet());
    EXPECT_EQ(bm.firstClear(), 0);
    EXPECT_EQ(bm.firstSet(), -1);
    for (int i : {0, 1, 63, 64, 65, 127, 129}) bm.set(static_cast<std::size_t>(i));
    EXPECT_EQ(bm.count(), 7u);
    EXPECT_TRUE(bm.test(64));
    EXPECT_FALSE(bm.test(2));
    EXPECT_EQ(bm.firstClear(), 2);
    bm.set(1000); // 越界忽略
    EXPECT_EQ(bm.size(), 130u);
    bm.clear(64);
    EXPECT_EQ(bm.count(), 6u);

    const std::vector<uint8_t> bytes = bm.toBytes();
    EXPECT_EQ(bytes.size(), (130 + 7) / 8);
    ds::Bitmap restored;
    ASSERT_TRUE(ds::Bitmap::fromBytes(bytes, 130, restored));
    EXPECT_EQ(restored, bm);
    ds::Bitmap b64;
    ASSERT_TRUE(ds::Bitmap::fromBase64(bm.toBase64(), 130, b64));
    EXPECT_EQ(b64, bm);
    EXPECT_FALSE(ds::Bitmap::fromBase64("!!!", 130, b64));

    ds::Bitmap all(70, true);
    EXPECT_TRUE(all.allSet());
    EXPECT_TRUE(all.allSet());
    all.set(69, false);
    EXPECT_EQ(all.firstClear(), 69);
    all.set(69, true);
    EXPECT_TRUE(all.allSet());
    ds::Bitmap empty(0);
    EXPECT_TRUE(empty.allSet());
}

// ============================ Merkle 树 ============================
TEST(MerkleTree, BuildProofVerify) {
    auto leaf = [](int i) { return crypto::sha256("chunk-" + std::to_string(i)); };
    for (int n : {1, 2, 3, 4, 5, 7, 8, 9, 16, 17, 33, 100}) {
        std::vector<crypto::Sha256> leaves;
        for (int i = 0; i < n; ++i) leaves.push_back(leaf(i));
        ds::MerkleTree t;
        t.build(leaves);
        EXPECT_EQ(static_cast<int>(t.leafCount()), n);
        EXPECT_EQ(t.nodeAt(t.levelCount() - 1, 0), t.root());
        for (int i = 0; i < n; ++i) {
            const auto proof = t.proof(static_cast<std::size_t>(i));
            EXPECT_TRUE(ds::MerkleTree::verifyProof(static_cast<std::size_t>(i),
                                                    static_cast<std::size_t>(n), leaves[static_cast<std::size_t>(i)],
                                                    proof, t.root()))
                << "n=" << n << " i=" << i;
            // 篡改叶子后证明必须失败
            crypto::Sha256 bad = leaves[static_cast<std::size_t>(i)];
            bad[0] ^= 0xFF;
            EXPECT_FALSE(ds::MerkleTree::verifyProof(static_cast<std::size_t>(i),
                                                     static_cast<std::size_t>(n), bad, proof, t.root()));
        }
        EXPECT_TRUE(ds::MerkleTree::verifyLeaves(leaves, t.root()));
    }
}

TEST(MerkleTree, LocateCorruptedChunks) {
    std::vector<crypto::Sha256> expected, actual;
    for (int i = 0; i < 50; ++i) {
        expected.push_back(crypto::sha256("data-" + std::to_string(i)));
        actual.push_back(expected.back());
    }
    actual[3] = crypto::sha256("corrupted-3");
    actual[17] = crypto::sha256("corrupted-17");
    actual[49] = crypto::sha256("corrupted-49");
    const auto bad = ds::MerkleTree::locateCorrupted(expected, actual);
    EXPECT_EQ(bad, (std::vector<std::size_t>{3, 17, 49}));
    // 打包/解包往返
    const auto packed = ds::MerkleTree::packLeaves(expected);
    std::vector<crypto::Sha256> unpacked;
    ASSERT_TRUE(ds::MerkleTree::unpackLeaves(packed, expected.size(), unpacked));
    EXPECT_EQ(unpacked, expected);
    EXPECT_FALSE(ds::MerkleTree::unpackLeaves(packed, expected.size() + 1, unpacked));
}

// ============================ 多叉目录树 ============================
TEST(FileTree, BuildTraverseAndSize) {
    ds::FileTree tree;
    auto* docs = tree.addNode(tree.root(), "docs", true);
    auto* sub = tree.addNode(docs, "sub", true);
    tree.addNode(docs, "a.txt", false, 100, 1000);
    tree.addNode(docs, "b.txt", false, 200, 2000);
    tree.addNode(sub, "c.txt", false, 300, 3000);
    tree.addNode(tree.root(), "empty", true);
    EXPECT_NE(tree.addNode(docs, "a.txt", false, 999), nullptr); // 已存在，不重复创建
    EXPECT_EQ(tree.nodeCount(), 7u);
    EXPECT_EQ(tree.fileCount(), 3u);
    EXPECT_EQ(tree.computeDirSize(tree.root()), 600u);
    EXPECT_EQ(docs->size, 600u);
    EXPECT_EQ(sub->size, 300u);
    EXPECT_EQ(tree.totalFileSize(), 600u);

    auto* found = tree.findPath("docs/sub/c.txt");
    ASSERT_NE(found, nullptr);
    EXPECT_EQ(found->name, "c.txt");
    EXPECT_EQ(found->relPath, "docs/sub/c.txt");
    EXPECT_EQ(tree.findPath("docs/nope"), nullptr);
    EXPECT_EQ(tree.findPath(""), tree.root());

    // DFS 前序：显式栈结果应与递归 DFS 完全一致
    const auto dfs = tree.dfsPreorder();
    std::vector<ds::FileNode*> rec;
    tree.dfsRecursive(tree.root(), rec);
    ASSERT_EQ(dfs.size(), rec.size());
    for (std::size_t i = 0; i < dfs.size(); ++i) EXPECT_EQ(dfs[i], rec[i]);
    // BFS：按层访问，第一层是根，第二层是 docs/empty
    const auto bfs = tree.bfs();
    ASSERT_EQ(bfs.size(), dfs.size());
    EXPECT_EQ(bfs[0], tree.root());
    EXPECT_EQ(bfs[1]->name, "docs");
    EXPECT_EQ(bfs[2]->name, "empty");
    EXPECT_EQ(bfs.back()->name, "c.txt");
    EXPECT_EQ(tree.findPath("empty")->children.size(), 0u);

    // 序列化往返
    const std::string json = tree.serialize();
    ds::FileTree copy;
    std::string err;
    ASSERT_TRUE(ds::FileTree::deserialize(json, copy, &err)) << err;
    EXPECT_EQ(copy.nodeCount(), tree.nodeCount());
    EXPECT_EQ(copy.computeDirSize(copy.root()), 600u);
    EXPECT_NE(copy.findPath("docs/sub/c.txt"), nullptr);
    EXPECT_EQ(copy.findPath("docs/sub/c.txt")->size, 300u);
    EXPECT_EQ(copy.findPath("empty")->isDir, true);

    // 删除子树
    EXPECT_TRUE(tree.removeSubtree(sub));
    EXPECT_EQ(tree.findPath("docs/sub"), nullptr);
    EXPECT_EQ(tree.nodeCount(), 5u);
    EXPECT_FALSE(tree.removeSubtree(tree.root()));
    // 非法 JSON
    ds::FileTree bad;
    EXPECT_FALSE(ds::FileTree::deserialize("{not json", bad, &err));
    EXPECT_FALSE(ds::FileTree::deserialize("{\"name\":\"x\",\"isDir\":false}", bad, &err));
}

// ============================ 图 ============================
TEST(Graph, BuildTraverseAndJson) {
    ds::Graph g;
    const int self = g.addVertex("self", "本机");
    const int a = g.addVertex("A", "设备A");
    const int b = g.addVertex("B", "设备B");
    const int c = g.addVertex("C", "设备C");
    EXPECT_EQ(g.addVertex("A"), a); // 幂等
    EXPECT_TRUE(g.hasVertex("A"));
    EXPECT_EQ(g.vertexCount(), 4);
    EXPECT_FALSE(g.addEdge("self", "nope", 1.0));
    EXPECT_TRUE(g.addEdge("self", "A", 3.0));
    EXPECT_TRUE(g.addEdge("A", "B", 2.0));
    EXPECT_TRUE(g.addEdge("B", "C", 4.0));
    EXPECT_FALSE(g.addEdge("A", "B", 9.0)); // 已存在
    EXPECT_FALSE(g.addEdge("A", "A", 1.0)); // 自环拒绝
    EXPECT_EQ(g.edgeCount(), 3);
    EXPECT_DOUBLE_EQ(g.edgeWeight("A", "self"), 3.0);
    EXPECT_TRUE(g.setEdgeWeight("B", "C", 1.0));
    EXPECT_DOUBLE_EQ(g.edgeWeight("C", "B"), 1.0);
    EXPECT_FALSE(g.setEdgeWeight("B", "C", -1.0)); // 负权拒绝

    const auto bfs = g.bfs(self);
    EXPECT_EQ(bfs.size(), 4u);
    EXPECT_EQ(bfs.front(), self);
    const auto dfs = g.dfs(self);
    EXPECT_EQ(dfs.size(), 4u);
    const auto comp = g.connectedComponent(c);
    EXPECT_EQ(comp.size(), 4u);

    // Dijkstra：self->C 经 A,B 代价 3+2+1=6；先加直连边 self-C=10
    EXPECT_TRUE(g.addEdge("self", "C", 10.0));
    auto sp = g.shortestPath("self", "C");
    ASSERT_TRUE(sp.found);
    EXPECT_DOUBLE_EQ(sp.distance, 6.0);
    EXPECT_EQ(sp.path, (std::vector<int>{self, a, b, c}));
    EXPECT_GT(sp.settled, 0);
    EXPECT_GT(sp.relaxations, 0);
    // 直连更优时选择直连
    EXPECT_TRUE(g.setEdgeWeight("self", "C", 1.5));
    sp = g.shortestPath("self", "C");
    ASSERT_TRUE(sp.found);
    EXPECT_DOUBLE_EQ(sp.distance, 1.5);
    EXPECT_EQ(sp.path, (std::vector<int>{self, c}));
    // 不可达
    const int d = g.addVertex("D");
    const auto unreachable = g.dijkstra(self, d);
    EXPECT_FALSE(unreachable.found);
    // 删除顶点连带删除边
    EXPECT_TRUE(g.removeVertex("B"));
    EXPECT_FALSE(g.hasEdge("A", "B"));
    EXPECT_EQ(g.vertexCount(), 4);
    sp = g.shortestPath("self", "C");
    EXPECT_DOUBLE_EQ(sp.distance, 1.5);
    // JSON 往返
    const std::string json = g.toJson();
    ds::Graph copy;
    std::string err;
    ASSERT_TRUE(copy.fromJson(json, &err)) << err;
    EXPECT_EQ(copy.vertexCount(), g.vertexCount());
    EXPECT_DOUBLE_EQ(copy.edgeWeight("self", "A"), 3.0);
    EXPECT_DOUBLE_EQ(copy.edgeWeight("self", "C"), 1.5);
}

TEST(Graph, DijkstraMatchesFloydWarshallOnRandomGraphs) {
    std::mt19937 rng(2024);
    for (int trial = 0; trial < 30; ++trial) {
        const int n = 4 + static_cast<int>(rng() % 12);
        ds::Graph g;
        for (int i = 0; i < n; ++i) g.addVertex("v" + std::to_string(i));
        std::vector<std::vector<double>> dist(static_cast<std::size_t>(n),
                                              std::vector<double>(static_cast<std::size_t>(n), 1e18));
        for (int i = 0; i < n; ++i) dist[static_cast<std::size_t>(i)][static_cast<std::size_t>(i)] = 0.0;
        const int edges = n * 2;
        for (int e = 0; e < edges; ++e) {
            const int u = static_cast<int>(rng() % static_cast<std::size_t>(n));
            const int v = static_cast<int>(rng() % static_cast<std::size_t>(n));
            if (u == v) continue;
            const double w = 0.5 + static_cast<double>(rng() % 1000) / 100.0;
            if (g.addEdge("v" + std::to_string(u), "v" + std::to_string(v), w)) {
                dist[static_cast<std::size_t>(u)][static_cast<std::size_t>(v)] = w;
                dist[static_cast<std::size_t>(v)][static_cast<std::size_t>(u)] = w;
            }
        }
        for (int k = 0; k < n; ++k)
            for (int i = 0; i < n; ++i)
                for (int j = 0; j < n; ++j)
                    dist[static_cast<std::size_t>(i)][static_cast<std::size_t>(j)] =
                        std::min(dist[static_cast<std::size_t>(i)][static_cast<std::size_t>(j)],
                                 dist[static_cast<std::size_t>(i)][static_cast<std::size_t>(k)] +
                                     dist[static_cast<std::size_t>(k)][static_cast<std::size_t>(j)]);
        const int s = static_cast<int>(rng() % static_cast<std::size_t>(n));
        for (int tIdx = 0; tIdx < n; ++tIdx) {
            const auto res = g.dijkstra(s, tIdx);
            const double expect = dist[static_cast<std::size_t>(s)][static_cast<std::size_t>(tIdx)];
            if (expect >= 1e17) {
                EXPECT_FALSE(res.found);
            } else {
                ASSERT_TRUE(res.found);
                EXPECT_NEAR(res.distance, expect, 1e-9);
                // 验证路径确实是一条从 s 到 t 的有效路径，且长度等于最短距离
                ASSERT_FALSE(res.path.empty());
                EXPECT_EQ(res.path.front(), s);
                EXPECT_EQ(res.path.back(), tIdx);
                double sum = 0.0;
                for (std::size_t i = 0; i + 1 < res.path.size(); ++i) {
                    const double w = g.edgeWeight(g.idAt(res.path[i]), g.idAt(res.path[i + 1]));
                    ASSERT_GE(w, 0.0);
                    sum += w;
                }
                EXPECT_NEAR(sum, res.distance, 1e-9);
            }
        }
    }
}

// ============================ 排序 ============================
namespace {

using Vec = std::vector<long long>;

Vec makeData(int n, int pattern) {
    Vec v(static_cast<std::size_t>(n));
    if (n <= 0) return v;
    std::mt19937_64 rng(1234 + static_cast<unsigned>(n));
    switch (pattern) {
    case 0: // 随机
        for (auto& x : v) x = static_cast<long long>(rng() % 1000000);
        break;
    case 1: // 近乎有序（少量交换）
        for (int i = 0; i < n; ++i) v[static_cast<std::size_t>(i)] = i;
        for (int k = 0; k < std::max(1, n / 20); ++k) {
            const int i = static_cast<int>(rng() % static_cast<std::size_t>(n));
            const int j = static_cast<int>(rng() % static_cast<std::size_t>(n));
            std::swap(v[static_cast<std::size_t>(i)], v[static_cast<std::size_t>(j)]);
        }
        break;
    case 2: // 逆序
        for (int i = 0; i < n; ++i) v[static_cast<std::size_t>(i)] = n - i;
        break;
    case 3: // 大量重复
        for (auto& x : v) x = static_cast<long long>(rng() % 5);
        break;
    default: // 全相等
        std::fill(v.begin(), v.end(), 42);
        break;
    }
    return v;
}

TEST(Sort, AllAlgorithmsCorrectAcrossPatterns) {
    auto less = [](long long a, long long b) { return a < b; };
    for (int n : {0, 1, 2, 3, 15, 23, 24, 25, 50, 233, 1000}) {
        for (int pattern = 0; pattern < 5; ++pattern) {
            const Vec base = makeData(n, pattern);
            Vec reference = base;
            std::sort(reference.begin(), reference.end());
            for (int algo = 0; algo < 3; ++algo) {
                Vec v = base;
                algo::SortStats st;
                if (algo == 0) st = algo::insertionSort(v, less);
                else if (algo == 1) st = algo::quickSort(v, less);
                else st = algo::mergeSort(v, less);
                EXPECT_EQ(v, reference) << "algo=" << algo << " n=" << n << " pattern=" << pattern;
                EXPECT_EQ(st.n, static_cast<std::size_t>(n));
                if (n > 1) EXPECT_GT(st.comparisons, 0);
            }
        }
    }
}

TEST(Sort, StableOrderForEqualKeys) {
    struct Item {
        int key;
        int seq;
    };
    auto less = [](const Item& a, const Item& b) { return a.key < b.key; };
    ds::ArrayList<Item> items;
    std::mt19937 rng(11);
    for (int i = 0; i < 300; ++i) items.pushBack(Item{static_cast<int>(rng() % 4), i});
    auto checkStable = [](const ds::ArrayList<Item>& a) {
        for (std::size_t i = 1; i < a.size(); ++i) {
            if (a[i].key == a[i - 1].key && a[i].seq < a[i - 1].seq) return false;
        }
        return true;
    };
    auto merged = items;
    algo::mergeSort(merged, less);
    EXPECT_TRUE(checkStable(merged));
    auto inserted = items; // 插入排序同样稳定
    algo::insertionSort(inserted, less);
    EXPECT_TRUE(checkStable(inserted));
    for (std::size_t i = 1; i < merged.size(); ++i) EXPECT_LE(merged[i - 1].key, merged[i].key);
}

TEST(Sort, InsertionSortIsLinearithmicOnSortedData) {
    auto less = [](long long a, long long b) { return a < b; };
    Vec v = makeData(2000, 1);
    std::sort(v.begin(), v.end());
    auto s1 = algo::insertionSort(v, less);
    EXPECT_EQ(s1.comparisons, 1999);
    EXPECT_EQ(s1.moves, 0);
    // 归并排序在近乎有序数据上因「已有序跳过合并」而减少比较
    Vec sorted = makeData(4000, 1);
    std::sort(sorted.begin(), sorted.end());
    auto s2 = algo::mergeSort(sorted, less);
    EXPECT_LT(s2.comparisons, 4000 * 12);
    // 选择策略
    EXPECT_EQ(algo::chooseSort(10, false), algo::SortKind::Insertion);
    EXPECT_EQ(algo::chooseSort(1000, true), algo::SortKind::Merge);
    EXPECT_EQ(algo::chooseSort(1000, false), algo::SortKind::Quick);
    // adaptiveSort 正确性
    Vec big = makeData(3000, 0);
    Vec ref = big;
    std::sort(ref.begin(), ref.end());
    algo::adaptiveSort(big, less, false);
    EXPECT_EQ(big, ref);
}

// 回放验证：可视化中心按 Tracer 事件重放 swap/set 后必须得到与真实排序一致的结果
TEST(Sort, TracerEventsReplayToSortedArray) {
    auto less = [](long long a, long long b) { return a < b; };
    for (int algoIdx = 0; algoIdx < 3; ++algoIdx) {
        for (int pattern = 0; pattern < 5; ++pattern) {
            Vec initial = makeData(60, pattern);
            Vec v = initial;
            viz::MemoryTracer tracer;
            if (algoIdx == 0) algo::insertionSort(v, less, &tracer);
            else if (algoIdx == 1) algo::quickSort(v, less, &tracer);
            else algo::mergeSort(v, less, &tracer);
            ASSERT_FALSE(tracer.events().empty());
            ASSERT_EQ(tracer.events().front().cat, viz::Cat::Sort);

            Vec mirror = initial;
            for (const viz::Event& e : tracer.events()) {
                if (e.op == "swap") {
                    ASSERT_GE(e.a, 0);
                    ASSERT_GE(e.b, 0);
                    std::swap(mirror[static_cast<std::size_t>(e.a)], mirror[static_cast<std::size_t>(e.b)]);
                } else if (e.op == "set") {
                    mirror[static_cast<std::size_t>(e.a)] = static_cast<long long>(e.x);
                }
            }
            EXPECT_EQ(mirror, v) << "algo=" << algoIdx << " pattern=" << pattern;
            EXPECT_TRUE(algo::isSorted(v, less));
        }
    }
}

TEST(Sort, StringSequenceByField) {
    struct FileRow {
        std::string name;
        long long size;
    };
    ds::ArrayList<FileRow> rows;
    rows.pushBack({"b.txt", 300});
    rows.pushBack({"a.txt", 100});
    rows.pushBack({"c.txt", 200});
    rows.pushBack({"d.txt", 100});
    // 按大小升序，大小相同按名称升序（二级键）
    auto less = [](const FileRow& a, const FileRow& b) {
        if (a.size != b.size) return a.size < b.size;
        return a.name < b.name;
    };
    algo::quickSort(rows, less);
    EXPECT_EQ(rows[0].name, "a.txt");
    EXPECT_EQ(rows[1].name, "d.txt");
    EXPECT_EQ(rows[2].name, "c.txt");
    EXPECT_EQ(rows[3].name, "b.txt");
}

// ============================ 查找 ============================
TEST(Search, LinearBinaryAndLowerBound) {
    auto less = [](long long a, long long b) { return a < b; };
    Vec sorted;
    for (int i = 0; i < 1024; ++i) sorted.push_back(static_cast<long long>(i) * 3); // 有序
    const auto lin = algo::linearSearch(sorted, 300LL, less);
    EXPECT_EQ(lin.index, 100);
    EXPECT_EQ(lin.comparisons, 101);
    const auto bin = algo::binarySearch(sorted, 300LL, less);
    EXPECT_EQ(bin.index, 100);
    EXPECT_LE(bin.comparisons, 11); // log2(1024) + 1
    const auto miss = algo::binarySearch(sorted, 301LL, less);
    EXPECT_EQ(miss.index, -1);
    EXPECT_LE(miss.comparisons, 11);
    EXPECT_EQ(algo::lowerBound(sorted, 301LL, less).index, 101);
    EXPECT_EQ(algo::lowerBound(sorted, 0LL, less).index, 0);
    EXPECT_EQ(algo::lowerBound(sorted, 99999LL, less).index, 1024);

    // 二分查找执行路径（供可视化）
    viz::MemoryTracer tr;
    (void)algo::binarySearch(sorted, 300LL, less, &tr);
    ASSERT_GE(tr.events().size(), 2u);
    bool sawFound = false;
    for (const viz::Event& e : tr.events()) {
        if (e.op == "found") {
            sawFound = true;
            EXPECT_EQ(e.a, 100);
        }
    }
    EXPECT_TRUE(sawFound);
    // 空序列
    Vec empty;
    EXPECT_EQ(algo::binarySearch(empty, 1LL, less).index, -1);
    EXPECT_EQ(algo::linearSearch(empty, 1LL, less).index, -1);
}

TEST(Search, HashMapIsConstantTimeLookup) {
    ds::HashMap<std::string, int> m;
    for (int i = 0; i < 10000; ++i) m.insert("file-" + std::to_string(i), i);
    m.resetProbeStats();
    for (int i = 0; i < 10000; ++i) {
        const int* v = m.find("file-" + std::to_string(i));
        ASSERT_NE(v, nullptr);
    }
    // 平均探测次数应接近 1（常数级）
    EXPECT_LT(static_cast<double>(m.totalProbes()) / 10000.0, 2.0);
}

// ============================ 事件总线 ============================
TEST(EventBus, SinkThrottleAndCounters) {
    viz::EventBus& bus = viz::EventBus::instance();
    bus.resetCounters();
    bus.setMinIntervalMs(0);
    bus.setCategoryEnabled(viz::Cat::Sort, true);
    std::vector<viz::Event> got;
    bus.setSink([&](const viz::Event& e) { got.push_back(e); });
    for (int i = 0; i < 10; ++i) viz::live(viz::Cat::Sort, "compare", i, i + 1);
    EXPECT_EQ(got.size(), 10u);
    EXPECT_EQ(bus.publishedCount(viz::Cat::Sort), 10);

    // 节流：最小间隔很大时，同一类别后续事件被丢弃（采样降频，避免拖慢真实传输）
    bus.resetCounters();
    bus.setMinIntervalMs(10000);
    const std::size_t before = got.size();
    for (int i = 0; i < 20; ++i) viz::live(viz::Cat::Sort, "compare", i, i + 1);
    EXPECT_EQ(got.size(), before);
    EXPECT_EQ(bus.droppedCount(viz::Cat::Sort), 20);
    EXPECT_EQ(bus.publishedCount(viz::Cat::Sort), 20);

    // 关闭类别后不再发布
    bus.setCategoryEnabled(viz::Cat::Sort, false);
    bus.resetCounters();
    for (int i = 0; i < 5; ++i) viz::live(viz::Cat::Sort, "compare", i, i + 1);
    EXPECT_EQ(bus.publishedCount(viz::Cat::Sort), 0);
    bus.setCategoryEnabled(viz::Cat::Sort, true);
    bus.setMinIntervalMs(40);
    bus.setSink(nullptr);
    // 无 sink 时不发布
    bus.resetCounters();
    viz::live(viz::Cat::Sort, "compare", 0, 1);
    EXPECT_EQ(bus.publishedCount(viz::Cat::Sort), 0);
}

// ============================ JSON ============================
TEST(Json, ParseDumpRoundTrip) {
    const std::string text = R"({"a":1,"b":-2,"c":3.25,"d":true,"e":null,"f":[1,"x",{"g":"中文\n"}],"h":{}})";
    json::Value v;
    std::string err;
    ASSERT_TRUE(json::Value::parse(text, v, &err)) << err;
    EXPECT_EQ(v["a"].asInt(), 1);
    EXPECT_EQ(v["b"].asInt(), -2);
    EXPECT_DOUBLE_EQ(v["c"].asDouble(), 3.25);
    EXPECT_TRUE(v["d"].asBool());
    EXPECT_TRUE(v["e"].isNull());
    ASSERT_EQ(v["f"].size(), 3u);
    EXPECT_EQ(v["f"][1].str(), "x");
    EXPECT_EQ(v["f"][2]["g"].str(), "中文\n");
    EXPECT_TRUE(v["h"].isObject());
    EXPECT_EQ(v["missing"].asInt(7), 7);
    json::Value back;
    ASSERT_TRUE(json::Value::parse(v.dump(), back)) ;
    EXPECT_EQ(back["f"][2]["g"].str(), "中文\n");
    EXPECT_EQ(back["a"].asInt(), 1);
    // 错误输入
    EXPECT_FALSE(json::Value::parse("{", back));
    EXPECT_FALSE(json::Value::parse("[1,2", back));
    EXPECT_FALSE(json::Value::parse("{\"a\":1} trailing", back));
    EXPECT_FALSE(json::Value::parse("\"unterminated", back));
    std::string deep;
    for (int i = 0; i < 200; ++i) deep += "[";
    EXPECT_FALSE(json::Value::parse(deep, back));
}

} // namespace
