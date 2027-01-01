// NexusTransfer — 自研位图 Bitmap（断点续传核心）
// 每位对应一个文件分块：1 = 已成功接收并通过校验，0 = 缺失。
// 业务应用：发送端记录已确认分块，接收端记录已落盘分块；持久化到 SQLite，
//           重连后与对端交换位图，仅传输缺失分块。
// 复杂度：test / set / clear O(1)，count O(n/64)，序列化 O(n/8)，空间 O(n/8)。
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace nx::ds {

class Bitmap {
public:
    Bitmap() = default;
    explicit Bitmap(std::size_t nbits, bool value = false) { resize(nbits, value); }

    // 调整位数（保留已有位）
    void resize(std::size_t nbits, bool value = false);

    std::size_t size() const { return nbits_; }
    std::size_t count() const;
    bool empty() const { return nbits_ == 0; }

    bool test(std::size_t i) const;
    void set(std::size_t i, bool v = true); // 越界自动忽略
    void clear(std::size_t i) { set(i, false); }
    void setAll();
    void clearAll();
    void fillRange(std::size_t from, std::size_t to, bool v = true); // [from, to)

    // 首个为 0 / 1 的下标，不存在返回 -1
    int firstClear() const;
    int firstSet() const;
    bool allSet() const;
    std::size_t clearCount() const { return nbits_ - count(); }

    // 紧凑字节序列化（按 64 位字小端序存放，最后余字节截断）
    std::vector<uint8_t> toBytes() const;
    static bool fromBytes(const std::vector<uint8_t>& bytes, std::size_t nbits, Bitmap& out);
    std::string toBase64() const;
    static bool fromBase64(const std::string& b64, std::size_t nbits, Bitmap& out);

    const std::vector<uint64_t>& words() const { return words_; }
    bool operator==(const Bitmap& other) const {
        return nbits_ == other.nbits_ && words_ == other.words_;
    }
    bool operator!=(const Bitmap& other) const { return !(*this == other); }

private:
    std::size_t nbits_ = 0;
    std::vector<uint64_t> words_;

    void clearUnusedBits();
};

} // namespace nx::ds
