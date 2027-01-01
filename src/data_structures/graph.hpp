// NexusTransfer — 自研图的邻接表实现 Graph（设备连接拓扑）
// 业务应用：
//   - 顶点 = 已发现/已连接的设备（含本机）
//   - 边   = 经过真实 TLS 握手验证的可用连接；权重由实测 RTT、估算带宽、丢包率换算为非负路径代价：
//            cost = rttMs * 1.0 + (lossRate * 1000) + (1000 / max(bandwidthMbps, 0.1))
//   - BFS / DFS 连通性分析，Dijkstra 计算最低代价路径，为后续「受信中继传输」提供路径规划依据
//   说明：当前版本仅提供路径规划与拓扑展示，尚未实现真实的多跳数据中继。
// 存储：邻接表（每个顶点持有一条边表），顶点 id -> 下标用自研 HashMap 索引。
// 复杂度：加顶点 O(1)，加/删边 O(1)（删边 O(deg)），BFS/DFS O(V+E)，
//         Dijkstra（二叉堆 + 懒删除）O((V+E) log V)，空间 O(V+E)。
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "core/events.hpp"
#include "data_structures/hash_map.hpp"

namespace nx::ds {

class Graph {
public:
    struct Edge {
        int to = -1;
        double weight = 0.0;
    };

    struct ShortestPathResult {
        bool found = false;
        double distance = 0.0;
        std::vector<int> path;    // 从源到目标的顶点下标序列
        std::vector<double> dist; // 源到各顶点的最短距离
        int settled = 0;          // 已确定最短距离的顶点数
        int relaxations = 0;      // 成功松弛次数
        long long comparisons = 0;
    };

    // ---- 顶点 ----
    int addVertex(const std::string& id, const std::string& label = "");
    bool removeVertex(const std::string& id);
    bool hasVertex(const std::string& id) const;
    int indexOf(const std::string& id) const; // 哈希查找 O(1)，不存在返回 -1
    int vertexCount() const { return aliveCount_; }
    const std::string& idAt(int v) const { return vertices_[static_cast<std::size_t>(v)].id; }
    const std::string& labelAt(int v) const { return vertices_[static_cast<std::size_t>(v)].label; }
    void setLabel(int v, const std::string& label);
    int edgeCount() const { return edgeCount_; }
    std::vector<int> aliveVertices() const {
        std::vector<int> out;
        for (std::size_t i = 0; i < vertices_.size(); ++i) {
            if (vertices_[i].alive) out.push_back(static_cast<int>(i));
        }
        return out;
    }

    // ---- 边（无向，权重必须为非负有限值）----
    bool addEdge(const std::string& from, const std::string& to, double weight);
    bool addEdgeByIndex(int u, int v, double weight);
    bool removeEdge(const std::string& from, const std::string& to);
    bool setEdgeWeight(const std::string& from, const std::string& to, double weight);
    bool hasEdge(const std::string& from, const std::string& to) const;
    double edgeWeight(const std::string& from, const std::string& to) const; // 不存在返回 -1
    const std::vector<Edge>& neighbors(int v) const;

    // ---- 遍历 ----
    std::vector<int> bfs(int start, viz::Tracer* tracer = nullptr) const;
    std::vector<int> dfs(int start, viz::Tracer* tracer = nullptr) const;
    std::vector<int> connectedComponent(int start) const;

    // ---- 最短路径 ----
    ShortestPathResult dijkstra(int source, int target, viz::Tracer* tracer = nullptr) const;
    ShortestPathResult shortestPath(const std::string& fromId, const std::string& toId,
                                    viz::Tracer* tracer = nullptr) const;

    void clear();
    std::string toJson() const;
    bool fromJson(const std::string& json, std::string* error = nullptr);

private:
    struct Vertex {
        std::string id;
        std::string label;
        std::vector<Edge> adj; // 邻接表
        bool alive = true;
    };

    std::vector<Vertex> vertices_;
    HashMap<std::string, int> index_; // 设备 id -> 顶点下标
    int aliveCount_ = 0;
    int edgeCount_ = 0;

    bool validVertex(int v) const {
        return v >= 0 && v < static_cast<int>(vertices_.size()) && vertices_[static_cast<std::size_t>(v)].alive;
    }
    void removeDirectedEdge(int from, int to);
};

} // namespace nx::ds
