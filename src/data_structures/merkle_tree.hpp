// NexusTransfer — 自研 Merkle 树（基于 SHA-256，密码学哈希由 OpenSSL 提供）
// 业务应用：
//   - 发送端对文件每个分块求 SHA-256 作为叶子，构建 Merkle 树并将根哈希与叶子哈希列表随文件邀约发送
//   - 接收端逐块校验：分块哈希 == 叶子哈希；全部完成后重算 Merkle 根 == 邀约根，确保分块集合完整未篡改
//   - 通过「叶子比对 + Merkle 证明」定位被损坏/缺失的分块，仅重传受损分块
// 结构：完全二叉树（层数组布局），奇数层最后一个节点直接晋升到上一层。
// 复杂度：构建 O(n)，根 O(1)，证明生成/验证 O(log n)，空间 O(n)。
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/crypto.hpp"
#include "core/events.hpp"

namespace nx::ds {

class MerkleTree {
public:
    using Hash = crypto::Sha256;

    MerkleTree() = default;

    // 由叶子哈希自底向上构建；叶子为空时根为全 0
    void build(const std::vector<Hash>& leaves, viz::Tracer* tracer = nullptr);

    bool empty() const { return levels_.empty() || levels_[0].empty(); }
    std::size_t leafCount() const { return levels_.empty() ? 0 : levels_[0].size(); }
    std::size_t levelCount() const { return levels_.size(); }
    std::size_t levelSize(std::size_t level) const {
        return level < levels_.size() ? levels_[level].size() : 0;
    }
    Hash nodeAt(std::size_t level, std::size_t index) const {
        return (level < levels_.size() && index < levels_[level].size()) ? levels_[level][index]
                                                                          : Hash{};
    }
    const Hash& leaf(std::size_t i) const { return levels_[0][i]; }
    Hash root() const { return levels_.empty() ? Hash{} : levels_.back()[0]; }

    // 叶子 i 的 Merkle 证明（自底向上的兄弟哈希序列）
    std::vector<Hash> proof(std::size_t leafIndex) const;

    // 节点合并规则：H(left || right)
    static Hash combine(const Hash& left, const Hash& right);

    // 用证明验证叶子：index 为叶子下标，totalLeaves 用于还原奇数晋升路径
    static bool verifyProof(std::size_t leafIndex, std::size_t totalLeaves, const Hash& leaf,
                            const std::vector<Hash>& proof, const Hash& expectedRoot);

    // 校验整组叶子是否与期望根一致（重建树并比较根）
    static bool verifyLeaves(const std::vector<Hash>& leaves, const Hash& expectedRoot);

    // 定位损坏分块：比较期望叶子与本地实际叶子，返回不一致的下标列表
    static std::vector<std::size_t> locateCorrupted(const std::vector<Hash>& expectedLeaves,
                                                    const std::vector<Hash>& actualLeaves);

    // 将叶子哈希数组编码为紧凑字节（32 字节 * n）与 Base64
    static std::vector<uint8_t> packLeaves(const std::vector<Hash>& leaves);
    static bool unpackLeaves(const std::vector<uint8_t>& bytes, std::size_t count,
                             std::vector<Hash>& out);

private:
    std::vector<std::vector<Hash>> levels_; // levels_[0] 为叶子层，最后一行是根
};

} // namespace nx::ds
