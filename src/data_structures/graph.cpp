#include "data_structures/graph.hpp"

#include <cmath>
#include <limits>
#include <queue>
#include <algorithm>

#include "core/json.hpp"
#include "data_structures/priority_queue.hpp"
#include "data_structures/queue.hpp"
#include "data_structures/stack.hpp"

namespace nx::ds {

int Graph::addVertex(const std::string& id, const std::string& label) {
    if (id.empty()) return -1;
    if (const int* existing = index_.find(id)) return *existing;
    Vertex v;
    v.id = id;
    v.label = label.empty() ? id : label;
    vertices_.push_back(std::move(v));
    const int idx = static_cast<int>(vertices_.size()) - 1;
    index_.insertOrAssign(id, idx);
    ++aliveCount_;
    viz::live(viz::Cat::Graph, "addVertex", idx, -1, 0, 0, id);
    return idx;
}

bool Graph::removeVertex(const std::string& id) {
    const int* idxPtr = index_.find(id);
    if (!idxPtr) return false;
    const int v = *idxPtr;
    if (!validVertex(v)) return false;
    // 删除所有关联边
    for (auto& other : vertices_) {
        if (!other.alive) continue;
        const std::size_t before = other.adj.size();
        other.adj.erase(std::remove_if(other.adj.begin(), other.adj.end(),
                                       [v](const Edge& e) { return e.to == v; }),
                        other.adj.end());
        if (other.adj.size() != before && &other != &vertices_[static_cast<std::size_t>(v)]) {
            --edgeCount_;
        }
    }
    vertices_[static_cast<std::size_t>(v)].adj.clear();
    vertices_[static_cast<std::size_t>(v)].alive = false;
    index_.remove(id);
    --aliveCount_;
    viz::live(viz::Cat::Graph, "removeVertex", v, -1, 0, 0, id);
    return true;
}

bool Graph::hasVertex(const std::string& id) const {
    return index_.find(id) != nullptr;
}

int Graph::indexOf(const std::string& id) const {
    const int* p = index_.find(id);
    return p ? *p : -1;
}

void Graph::setLabel(int v, const std::string& label) {
    if (validVertex(v)) vertices_[static_cast<std::size_t>(v)].label = label;
}

bool Graph::addEdgeByIndex(int u, int v, double weight) {
    if (!validVertex(u) || !validVertex(v) || u == v) return false;
    if (!std::isfinite(weight) || weight < 0.0) return false;
    auto& a = vertices_[static_cast<std::size_t>(u)].adj;
    auto& b = vertices_[static_cast<std::size_t>(v)].adj;
    for (const Edge& e : a) {
        if (e.to == v) return false; // 已存在
    }
    a.push_back(Edge{v, weight});
    b.push_back(Edge{u, weight});
    ++edgeCount_;
    viz::live(viz::Cat::Graph, "addEdge", u, v, static_cast<long long>(weight * 1000.0));
    return true;
}

bool Graph::addEdge(const std::string& from, const std::string& to, double weight) {
    const int u = indexOf(from);
    const int v = indexOf(to);
    if (u < 0 || v < 0) return false;
    return addEdgeByIndex(u, v, weight);
}

void Graph::removeDirectedEdge(int from, int to) {
    auto& adj = vertices_[static_cast<std::size_t>(from)].adj;
    const std::size_t before = adj.size();
    adj.erase(std::remove_if(adj.begin(), adj.end(), [to](const Edge& e) { return e.to == to; }),
              adj.end());
    if (adj.size() != before) --edgeCount_;
}

bool Graph::removeEdge(const std::string& from, const std::string& to) {
    const int u = indexOf(from);
    const int v = indexOf(to);
    if (!validVertex(u) || !validVertex(v)) return false;
    const bool had = hasEdge(from, to);
    if (!had) return false;
    removeDirectedEdge(u, v);
    removeDirectedEdge(v, u);
    viz::live(viz::Cat::Graph, "removeEdge", u, v);
    return true;
}

bool Graph::setEdgeWeight(const std::string& from, const std::string& to, double weight) {
    const int u = indexOf(from);
    const int v = indexOf(to);
    if (!validVertex(u) || !validVertex(v) || !std::isfinite(weight) || weight < 0.0) return false;
    for (Edge& e : vertices_[static_cast<std::size_t>(u)].adj) {
        if (e.to == v) {
            e.weight = weight;
            for (Edge& back : vertices_[static_cast<std::size_t>(v)].adj) {
                if (back.to == u) back.weight = weight;
            }
            viz::live(viz::Cat::Graph, "updateEdge", u, v, static_cast<long long>(weight * 1000.0));
            return true;
        }
    }
    return false;
}

bool Graph::hasEdge(const std::string& from, const std::string& to) const {
    return edgeWeight(from, to) >= 0.0;
}

double Graph::edgeWeight(const std::string& from, const std::string& to) const {
    const int u = indexOf(from);
    const int v = indexOf(to);
    if (!validVertex(u) || !validVertex(v)) return -1.0;
    for (const Edge& e : vertices_[static_cast<std::size_t>(u)].adj) {
        if (e.to == v) return e.weight;
    }
    return -1.0;
}

const std::vector<Graph::Edge>& Graph::neighbors(int v) const {
    static const std::vector<Edge> kEmpty;
    if (!validVertex(v)) return kEmpty;
    return vertices_[static_cast<std::size_t>(v)].adj;
}

std::vector<int> Graph::bfs(int start, viz::Tracer* tracer) const {
    std::vector<int> order;
    if (!validVertex(start)) return order;
    std::vector<bool> visited(vertices_.size(), false);
    LinkedQueue<int> q;
    q.enqueue(start);
    visited[static_cast<std::size_t>(start)] = true;
    while (!q.empty()) {
        auto cur = q.dequeue();
        if (!cur) break;
        order.push_back(*cur);
        if (tracer) {
            tracer->onEvent(viz::Event{viz::Cat::Graph, "bfsVisit", *cur, -1,
                                       static_cast<long long>(order.size() - 1), 0, idAt(*cur)});
        }
        viz::live(viz::Cat::Graph, "bfsVisit", *cur, -1, static_cast<long long>(order.size() - 1));
        for (const Edge& e : neighbors(*cur)) {
            if (e.to >= 0 && e.to < static_cast<int>(vertices_.size()) &&
                !visited[static_cast<std::size_t>(e.to)]) {
                visited[static_cast<std::size_t>(e.to)] = true;
                q.enqueue(e.to);
            }
        }
    }
    return order;
}

std::vector<int> Graph::dfs(int start, viz::Tracer* tracer) const {
    std::vector<int> order;
    if (!validVertex(start)) return order;
    std::vector<bool> visited(vertices_.size(), false);
    Stack<int> st;
    st.push(start);
    while (!st.empty()) {
        auto cur = st.pop();
        if (!cur) break;
        if (visited[static_cast<std::size_t>(*cur)]) continue;
        visited[static_cast<std::size_t>(*cur)] = true;
        order.push_back(*cur);
        if (tracer) {
            tracer->onEvent(viz::Event{viz::Cat::Graph, "dfsVisit", *cur, -1,
                                       static_cast<long long>(order.size() - 1), 1, idAt(*cur)});
        }
        viz::live(viz::Cat::Graph, "dfsVisit", *cur, -1, static_cast<long long>(order.size() - 1));
        // 逆序压栈，保证按邻接表顺序访问
        const auto& adj = neighbors(*cur);
        for (auto it = adj.rbegin(); it != adj.rend(); ++it) {
            if (it->to >= 0 && it->to < static_cast<int>(vertices_.size()) &&
                !visited[static_cast<std::size_t>(it->to)]) {
                st.push(it->to);
            }
        }
    }
    return order;
}

std::vector<int> Graph::connectedComponent(int start) const {
    return bfs(start, nullptr);
}

Graph::ShortestPathResult Graph::dijkstra(int source, int target, viz::Tracer* tracer) const {
    ShortestPathResult res;
    if (!validVertex(source) || !validVertex(target)) return res;
    const int n = static_cast<int>(vertices_.size());
    const double inf = std::numeric_limits<double>::infinity();
    res.dist.assign(static_cast<std::size_t>(n), inf);
    std::vector<int> prev(static_cast<std::size_t>(n), -1);
    std::vector<bool> settled(static_cast<std::size_t>(n), false);

    // 小顶堆：按 (距离, 顶点) 排序，懒删除（同一顶点可能多次入堆，取到已确定者则跳过）
    using Item = std::pair<double, int>;
    auto cmp = [](const Item& a, const Item& b) {
        if (a.first != b.first) return a.first < b.first; // 距离小者优先
        return a.second < b.second;
    };
    auto keyOf = [](const Item& it) { return static_cast<long long>(it.first * 1000.0); };
    PriorityQueue<Item, decltype(cmp), decltype(keyOf)> heap(cmp, keyOf);

    res.dist[static_cast<std::size_t>(source)] = 0.0;
    heap.push(Item{0.0, source});
    if (tracer) {
        tracer->onEvent(viz::Event{viz::Cat::Graph, "init", source, target});
    }

    while (!heap.empty()) {
        const Item top = *heap.pop();
        const double d = top.first;
        const int u = top.second;
        if (settled[static_cast<std::size_t>(u)]) continue; // 懒删除过期条目
        settled[static_cast<std::size_t>(u)] = true;
        ++res.settled;
        if (tracer) {
            tracer->onEvent(viz::Event{viz::Cat::Graph, "settle", u, -1,
                                       static_cast<long long>(d * 1000.0), res.settled,
                                       idAt(u)});
        }
        viz::live(viz::Cat::Graph, "settle", u, -1, static_cast<long long>(d * 1000.0));
        if (u == target) break; // 目标已确定，可提前结束
        for (const Edge& e : neighbors(u)) {
            if (settled[static_cast<std::size_t>(e.to)]) continue;
            ++res.comparisons;
            const double nd = d + e.weight;
            if (nd < res.dist[static_cast<std::size_t>(e.to)]) {
                res.dist[static_cast<std::size_t>(e.to)] = nd;
                prev[static_cast<std::size_t>(e.to)] = u;
                ++res.relaxations;
                if (tracer) {
                    tracer->onEvent(viz::Event{viz::Cat::Graph, "relax", u, e.to,
                                               static_cast<long long>(nd * 1000.0),
                                               static_cast<long long>(res.relaxations), idAt(e.to)});
                }
                viz::live(viz::Cat::Graph, "relax", u, e.to, static_cast<long long>(nd * 1000.0));
                heap.push(Item{nd, e.to});
            } else if (tracer) {
                tracer->onEvent(viz::Event{viz::Cat::Graph, "skip", u, e.to,
                                           static_cast<long long>(nd * 1000.0)});
            }
        }
    }

    if (settled[static_cast<std::size_t>(target)]) {
        res.found = true;
        res.distance = res.dist[static_cast<std::size_t>(target)];
        for (int at = target; at != -1; at = prev[static_cast<std::size_t>(at)]) {
            res.path.push_back(at);
            if (at == source) break;
        }
        std::reverse(res.path.begin(), res.path.end());
        if (tracer) {
            for (std::size_t i = 0; i < res.path.size(); ++i) {
                tracer->onEvent(viz::Event{viz::Cat::Graph, "path", res.path[i],
                                           static_cast<int>(i), static_cast<long long>(i)});
            }
        }
    }
    return res;
}

Graph::ShortestPathResult Graph::shortestPath(const std::string& fromId, const std::string& toId,
                                              viz::Tracer* tracer) const {
    return dijkstra(indexOf(fromId), indexOf(toId), tracer);
}

void Graph::clear() {
    vertices_.clear();
    index_.clear();
    aliveCount_ = 0;
    edgeCount_ = 0;
}

std::string Graph::toJson() const {
    using json::Value;
    Value root = Value::object();
    Value verts = Value::array();
    for (const Vertex& v : vertices_) {
        if (!v.alive) continue;
        Value o = Value::object();
        o.set("id", v.id);
        o.set("label", v.label);
        Value adj = Value::array();
        for (const Edge& e : v.adj) {
            Value eo = Value::object();
            eo.set("to", idAt(e.to));
            eo.set("w", e.weight);
            adj.push(std::move(eo));
        }
        o.set("adj", std::move(adj));
        verts.push(std::move(o));
    }
    root.set("vertices", std::move(verts));
    return root.dump();
}

bool Graph::fromJson(const std::string& text, std::string* error) {
    json::Value root;
    std::string err;
    if (!json::Value::parse(text, root, &err)) {
        if (error) *error = err;
        return false;
    }
    const json::Value& verts = root["vertices"];
    if (!verts.isArray()) {
        if (error) *error = "missing vertices";
        return false;
    }
    clear();
    for (std::size_t i = 0; i < verts.size(); ++i) addVertex(verts[i]["id"].str(), verts[i]["label"].str());
    for (std::size_t i = 0; i < verts.size(); ++i) {
        const json::Value& adj = verts[i]["adj"];
        if (!adj.isArray()) continue;
        for (std::size_t j = 0; j < adj.size(); ++j) {
            const int u = indexOf(verts[i]["id"].str());
            const int v = indexOf(adj[j]["to"].str());
            if (u >= 0 && v >= 0 && !hasEdge(verts[i]["id"].str(), adj[j]["to"].str())) {
                addEdgeByIndex(u, v, adj[j]["w"].asDouble(1.0));
            }
        }
    }
    return true;
}

} // namespace nx::ds
