// NexusTransfer — 自研文件目录多叉树 FileTree
// 业务应用：
//   - 文件夹传输：发送端扫描目录构建多叉树，序列化为清单随协议发送，接收端反序列化后按树恢复目录
//   - 目录大小递归统计
//   - DFS / BFS 遍历（显式使用本项目的 Stack / LinkedQueue）
//   - 目录结构序列化与反序列化（JSON）
// 复杂度：添加节点 O(1) 均摊，按名字查找兄弟 O(deg)，按路径查找 O(depth * deg)，
//         DFS / BFS O(n)，递归统计大小 O(n)，序列化 O(n)；空间 O(n)。
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/events.hpp"

namespace nx::ds {

struct FileNode {
    std::string name;     // 节点名（不含路径分隔符）
    std::string relPath;  // 相对于树根的路径，使用 '/' 分隔
    bool isDir = false;
    uint64_t size = 0;    // 文件为字节数；目录为递归统计值（computeDirSize 后有效）
    int64_t mtime = 0;    // Unix 时间戳（秒）
    FileNode* parent = nullptr;
    std::vector<FileNode*> children;
};

class FileTree {
public:
    FileTree();

    FileNode* root() const { return root_; }

    // 在 parent 下创建子节点；同名节点已存在时直接返回已存在节点
    FileNode* addNode(FileNode* parent, const std::string& name, bool isDir, uint64_t size = 0,
                      int64_t mtime = 0);

    // 在父节点直接子节点中顺序查找（线性查找）
    FileNode* findChild(FileNode* parent, const std::string& name) const;

    // 按相对路径查找（"" 返回根），逐级拆分路径并查找子节点
    FileNode* findPath(const std::string& relPath) const;

    // 删除子树（根节点不可删除）
    bool removeSubtree(FileNode* node);

    // 递归统计目录大小并写入各目录节点 size，返回该子树总大小
    uint64_t computeDirSize(FileNode* node) const;

    // 深度优先前序遍历（显式栈，逆序压栈以保持子节点原始顺序）
    std::vector<FileNode*> dfsPreorder(viz::Tracer* tracer = nullptr) const;
    // 广度优先遍历（显式队列）
    std::vector<FileNode*> bfs(viz::Tracer* tracer = nullptr) const;
    // 递归 DFS（用于验证与对比）
    void dfsRecursive(FileNode* start, std::vector<FileNode*>& out) const;

    std::vector<FileNode*> allFiles() const;
    std::vector<FileNode*> allDirs() const;

    std::string serialize() const;
    static bool deserialize(const std::string& json, FileTree& out, std::string* error = nullptr);

    std::size_t nodeCount() const { return pool_.size(); }
    std::size_t fileCount() const;
    uint64_t totalFileSize() const;

    void clear();

private:
    std::vector<std::unique_ptr<FileNode>> pool_;
    FileNode* root_ = nullptr;
};

} // namespace nx::ds
