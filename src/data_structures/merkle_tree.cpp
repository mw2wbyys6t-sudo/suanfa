#include "data_structures/merkle_tree.hpp"

namespace nx::ds {

MerkleTree::Hash MerkleTree::combine(const Hash& left, const Hash& right) {
    uint8_t buf[64];
    std::copy(left.begin(), left.end(), buf);
    std::copy(right.begin(), right.end(), buf + 32);
    return crypto::sha256(buf, 64);
}

void MerkleTree::build(const std::vector<Hash>& leaves, viz::Tracer* tracer) {
    levels_.clear();
    if (leaves.empty()) return;
    levels_.push_back(leaves);
    if (tracer) {
        for (std::size_t i = 0; i < leaves.size(); ++i) {
            tracer->onEvent(viz::Event{viz::Cat::Merkle, "leaf", 0, static_cast<int>(i),
                                       static_cast<long long>(i), 0, crypto::toHex(leaves[i])});
        }
    }
    while (levels_.back().size() > 1) {
        const std::vector<Hash>& cur = levels_.back();
        std::vector<Hash> next;
        next.reserve((cur.size() + 1) / 2);
        const int level = static_cast<int>(levels_.size());
        for (std::size_t i = 0; i < cur.size(); i += 2) {
            Hash h;
            if (i + 1 < cur.size()) {
                h = combine(cur[i], cur[i + 1]);
            } else {
                // 奇数个节点：最后一个直接晋升
                h = cur[i];
            }
            next.push_back(h);
            if (tracer) {
                tracer->onEvent(viz::Event{viz::Cat::Merkle, "combine", level,
                                           static_cast<int>(i / 2), static_cast<long long>(i),
                                           static_cast<long long>(i + 1), crypto::toHex(h)});
            }
        }
        levels_.push_back(std::move(next));
    }
    viz::live(viz::Cat::Merkle, "root", static_cast<int>(levels_.size()) - 1, 0, 0, 0,
              crypto::toHex(root()));
}

std::vector<MerkleTree::Hash> MerkleTree::proof(std::size_t leafIndex) const {
    std::vector<Hash> out;
    if (levels_.empty() || leafIndex >= levels_[0].size()) return out;
    std::size_t idx = leafIndex;
    for (std::size_t level = 0; level + 1 < levels_.size(); ++level) {
        const std::vector<Hash>& cur = levels_[level];
        const std::size_t sibling = (idx % 2 == 0) ? idx + 1 : idx - 1;
        if (idx % 2 == 0) {
            // 当前是左孩子：兄弟可能是缺失的奇数晋升节点，此时无需参与
            if (sibling < cur.size()) out.push_back(cur[sibling]);
        } else {
            out.push_back(cur[sibling]);
        }
        idx /= 2;
    }
    return out;
}

bool MerkleTree::verifyProof(std::size_t leafIndex, std::size_t totalLeaves, const Hash& leaf,
                             const std::vector<Hash>& proof, const Hash& expectedRoot) {
    if (totalLeaves == 0 || leafIndex >= totalLeaves) return false;
    Hash cur = leaf;
    std::size_t idx = leafIndex;
    std::size_t width = totalLeaves;
    std::size_t p = 0;
    while (width > 1) {
        const bool isRight = (idx % 2 == 1);
        const bool hasSibling = isRight || (idx + 1 < width);
        if (hasSibling) {
            if (p >= proof.size()) return false;
            const Hash& sib = proof[p++];
            cur = isRight ? combine(sib, cur) : combine(cur, sib);
        }
        // 若为左孩子且没有右兄弟，则当前节点直接晋升，哈希不变
        idx /= 2;
        width = (width + 1) / 2;
    }
    if (p != proof.size()) return false;
    return crypto::constantTimeEquals(cur.data(), expectedRoot.data(), 32);
}

bool MerkleTree::verifyLeaves(const std::vector<Hash>& leaves, const Hash& expectedRoot) {
    if (leaves.empty()) return false;
    MerkleTree t;
    t.build(leaves);
    return crypto::constantTimeEquals(t.root().data(), expectedRoot.data(), 32);
}

std::vector<std::size_t> MerkleTree::locateCorrupted(const std::vector<Hash>& expectedLeaves,
                                                     const std::vector<Hash>& actualLeaves) {
    std::vector<std::size_t> bad;
    const std::size_t n = expectedLeaves.size();
    for (std::size_t i = 0; i < n; ++i) {
        const bool same = i < actualLeaves.size() &&
                          crypto::constantTimeEquals(expectedLeaves[i].data(),
                                                     actualLeaves[i].data(), 32);
        if (!same) bad.push_back(i);
    }
    return bad;
}

std::vector<uint8_t> MerkleTree::packLeaves(const std::vector<Hash>& leaves) {
    std::vector<uint8_t> out;
    out.reserve(leaves.size() * 32);
    for (const Hash& h : leaves) out.insert(out.end(), h.begin(), h.end());
    return out;
}

bool MerkleTree::unpackLeaves(const std::vector<uint8_t>& bytes, std::size_t count,
                              std::vector<Hash>& out) {
    if (bytes.size() != count * 32) return false;
    out.resize(count);
    for (std::size_t i = 0; i < count; ++i) {
        std::copy(bytes.begin() + static_cast<std::ptrdiff_t>(i * 32),
                  bytes.begin() + static_cast<std::ptrdiff_t>(i * 32 + 32), out[i].begin());
    }
    return true;
}

} // namespace nx::ds
