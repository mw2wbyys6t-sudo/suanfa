#include "data_structures/file_tree.hpp"

#include <algorithm>

#include "core/json.hpp"
#include "data_structures/queue.hpp"
#include "data_structures/stack.hpp"

namespace nx::ds {

FileTree::FileTree() {
    auto root = std::make_unique<FileNode>();
    root->isDir = true;
    root->name = "";
    root->relPath = "";
    root_ = root.get();
    pool_.push_back(std::move(root));
}

FileNode* FileTree::findChild(FileNode* parent, const std::string& name) const {
    if (!parent) return nullptr;
    for (FileNode* c : parent->children) {
        if (c->name == name) return c;
    }
    return nullptr;
}

FileNode* FileTree::addNode(FileNode* parent, const std::string& name, bool isDir, uint64_t size,
                            int64_t mtime) {
    if (!parent) return nullptr;
    if (FileNode* existing = findChild(parent, name)) return existing;
    auto node = std::make_unique<FileNode>();
    node->name = name;
    node->isDir = isDir;
    node->size = isDir ? 0 : size;
    node->mtime = mtime;
    node->parent = parent;
    node->relPath = parent->relPath.empty() ? name : parent->relPath + "/" + name;
    FileNode* raw = node.get();
    parent->children.push_back(raw);
    pool_.push_back(std::move(node));
    viz::live(viz::Cat::Tree, "add", static_cast<int>(parent->children.size() - 1), isDir ? 1 : 0,
              static_cast<long long>(size), 0, raw->relPath);
    return raw;
}

FileNode* FileTree::findPath(const std::string& relPath) const {
    if (relPath.empty() || relPath == "." || relPath == "/") return root_;
    FileNode* cur = root_;
    std::size_t start = 0;
    while (start <= relPath.size() && cur) {
        std::size_t slash = relPath.find('/', start);
        if (slash == std::string::npos) slash = relPath.size();
        const std::string part = relPath.substr(start, slash - start);
        if (!part.empty() && part != ".") {
            if (part == "..") {
                cur = cur->parent;
            } else {
                cur = findChild(cur, part);
            }
            viz::live(viz::Cat::Tree, "visit", 0, 0, 0, 0, part);
        }
        if (slash == relPath.size()) break;
        start = slash + 1;
    }
    return cur;
}

bool FileTree::removeSubtree(FileNode* node) {
    if (!node || node == root_ || !node->parent) return false;
    FileNode* parent = node->parent;
    auto it = std::find(parent->children.begin(), parent->children.end(), node);
    if (it != parent->children.end()) parent->children.erase(it);

    // 收集子树所有节点并从池中移除
    std::vector<FileNode*> stack;
    stack.push_back(node);
    std::vector<FileNode*> toRemove;
    while (!stack.empty()) {
        FileNode* cur = stack.back();
        stack.pop_back();
        toRemove.push_back(cur);
        for (FileNode* c : cur->children) stack.push_back(c);
    }
    pool_.erase(std::remove_if(pool_.begin(), pool_.end(),
                               [&toRemove](const std::unique_ptr<FileNode>& p) {
                                   return std::find(toRemove.begin(), toRemove.end(), p.get()) !=
                                          toRemove.end();
                               }),
                pool_.end());
    viz::live(viz::Cat::Tree, "remove", -1, -1, static_cast<long long>(toRemove.size()));
    return true;
}

uint64_t FileTree::computeDirSize(FileNode* node) const {
    if (!node) return 0;
    if (!node->isDir) return node->size;
    uint64_t total = 0;
    for (FileNode* c : node->children) total += computeDirSize(c);
    node->size = total;
    return total;
}

std::vector<FileNode*> FileTree::dfsPreorder(viz::Tracer* tracer) const {
    std::vector<FileNode*> out;
    Stack<FileNode*> st;
    st.push(root_);
    while (!st.empty()) {
        FileNode* cur = *st.pop();
        out.push_back(cur);
        if (tracer) tracer->onEvent(viz::Event{viz::Cat::Tree, "visit", 0, 0,
                                               static_cast<long long>(out.size() - 1), 0,
                                               cur->relPath.empty() ? "/" : cur->relPath});
        viz::live(viz::Cat::Tree, "dfsVisit", static_cast<int>(out.size() - 1), -1, 0, 0,
                  cur->relPath.empty() ? "/" : cur->relPath);
        // 逆序压栈，保证出栈顺序与子节点原始顺序一致
        for (auto it = cur->children.rbegin(); it != cur->children.rend(); ++it) {
            st.push(*it);
        }
    }
    return out;
}

std::vector<FileNode*> FileTree::bfs(viz::Tracer* tracer) const {
    std::vector<FileNode*> out;
    LinkedQueue<FileNode*> q;
    q.enqueue(root_);
    while (!q.empty()) {
        auto cur = q.dequeue();
        if (!cur) break;
        out.push_back(*cur);
        if (tracer) tracer->onEvent(viz::Event{viz::Cat::Tree, "visit", 0, 0,
                                               static_cast<long long>(out.size() - 1), 1,
                                               (*cur)->relPath.empty() ? "/" : (*cur)->relPath});
        viz::live(viz::Cat::Tree, "bfsVisit", static_cast<int>(out.size() - 1), -1, 0, 0,
                  (*cur)->relPath.empty() ? "/" : (*cur)->relPath);
        for (FileNode* c : (*cur)->children) q.enqueue(c);
    }
    return out;
}

void FileTree::dfsRecursive(FileNode* start, std::vector<FileNode*>& out) const {
    if (!start) return;
    out.push_back(start);
    for (FileNode* c : start->children) dfsRecursive(c, out);
}

std::vector<FileNode*> FileTree::allFiles() const {
    std::vector<FileNode*> out;
    for (const auto& n : pool_) {
        if (!n->isDir) out.push_back(n.get());
    }
    return out;
}

std::vector<FileNode*> FileTree::allDirs() const {
    std::vector<FileNode*> out;
    for (const auto& n : pool_) {
        if (n->isDir) out.push_back(n.get());
    }
    return out;
}

std::size_t FileTree::fileCount() const {
    std::size_t c = 0;
    for (const auto& n : pool_) {
        if (!n->isDir) ++c;
    }
    return c;
}

uint64_t FileTree::totalFileSize() const {
    uint64_t total = 0;
    for (const auto& n : pool_) {
        if (!n->isDir) total += n->size;
    }
    return total;
}

namespace {
// 直接构造 JSON 值（避免字符串拼接 + 重新解析带来的 O(n²) 开销）
json::Value nodeToJson(const FileNode* node) {
    using json::Value;
    Value obj = Value::object();
    obj.set("name", node->name);
    obj.set("isDir", node->isDir);
    obj.set("size", static_cast<int64_t>(node->size));
    obj.set("mtime", node->mtime);
    Value children = Value::array();
    for (const FileNode* c : node->children) children.push(nodeToJson(c));
    obj.set("children", std::move(children));
    return obj;
}
} // namespace

std::string FileTree::serialize() const {
    return nodeToJson(root_).dump();
}

namespace {
// 从已解析的 json::Value 递归构建树；根节点已在 FileTree 构造时创建，isRoot 为 true 时复用根
bool buildFromJson(const json::Value& v, FileNode* target, bool isRoot, FileTree& tree, int depth) {
    if (depth > 400) return false;
    if (!v.isObject()) return false;
    const std::string name = v["name"].str();
    const bool isDir = v["isDir"].asBool(false);
    const uint64_t size = static_cast<uint64_t>(v["size"].asInt(0));
    const int64_t mtime = v["mtime"].asInt(0);
    FileNode* node = target;
    if (!isRoot) {
        if (!target) return false;
        node = tree.addNode(target, name, isDir, size, mtime);
        if (!node) return false;
    } else {
        node->mtime = mtime;
    }
    const json::Value& children = v["children"];
    if (!children.isArray()) return false;
    for (std::size_t i = 0; i < children.size(); ++i) {
        if (!buildFromJson(children[i], node, false, tree, depth + 1)) return false;
    }
    return true;
}
} // namespace

bool FileTree::deserialize(const std::string& text, FileTree& out, std::string* error) {
    json::Value v;
    std::string err;
    if (!json::Value::parse(text, v, &err)) {
        if (error) *error = err;
        return false;
    }
    if (!v.isObject() || !v["isDir"].asBool(false)) {
        if (error) *error = "root must be a directory object";
        return false;
    }
    FileTree fresh;
    if (!buildFromJson(v, fresh.root_, true, fresh, 0)) {
        if (error) *error = "invalid tree node";
        return false;
    }
    fresh.computeDirSize(fresh.root_);
    out = std::move(fresh);
    return true;
}

void FileTree::clear() {
    pool_.clear();
    auto root = std::make_unique<FileNode>();
    root->isDir = true;
    root_ = root.get();
    pool_.push_back(std::move(root));
}

} // namespace nx::ds
