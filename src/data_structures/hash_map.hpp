// NexusTransfer — 自研哈希表 HashMap<K, V, Hash>
// 冲突处理：链地址法（每个桶为单链表）；桶数量取质数表，装载因子超过 0.75 时按 2 倍扩容并重新散列。
// 业务应用：
//   - 设备检索（deviceId -> 设备信息）
//   - 任务检索（taskId -> 任务索引）
//   - 文件哈希去重索引（sha256 -> 已存在文件路径）
//   - 文件分块编号查询 / 分块哈希映射
//   - 图顶点的 id -> 下标映射
// 复杂度：平均 O(1) 查找 / 插入 / 删除（最坏 O(n)，取决于冲突链长度），空间 O(n)。
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <type_traits>
#include <utility>

#include "core/events.hpp"
#include "data_structures/array_list.hpp"

namespace nx::ds {

// FNV-1a 64 位 + Murmur3 finalizer，保证低比特位分布均匀（用于质数取模）
inline uint64_t mix64(uint64_t x) {
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ULL;
    x ^= x >> 33;
    return x;
}

template <typename K>
struct DefaultHash {
    std::size_t operator()(const K& key) const {
        if constexpr (std::is_integral_v<K>) {
            return static_cast<std::size_t>(mix64(static_cast<uint64_t>(key)));
        } else {
            return std::hash<K>{}(key);
        }
    }
};

template <>
struct DefaultHash<std::string> {
    std::size_t operator()(const std::string& s) const {
        uint64_t h = 1469598103934665603ULL;
        for (const unsigned char c : s) {
            h ^= c;
            h *= 1099511628211ULL;
        }
        return static_cast<std::size_t>(mix64(h));
    }
};

template <typename K, typename V, typename Hash = DefaultHash<K>>
class HashMap {
public:
    struct Entry {
        K key;
        V value;
        Entry* next = nullptr;
    };

    explicit HashMap(std::size_t initialBuckets = 16) {
        initBuckets(initialBuckets);
    }

    HashMap(const HashMap& other) {
        initBuckets(other.bucketCount_);
        other.forEach([this](const K& k, const V& v) { insertOrAssign(k, v); });
    }

    HashMap& operator=(const HashMap& other) {
        if (this != &other) {
            HashMap tmp(other);
            swap(tmp);
        }
        return *this;
    }

    HashMap(HashMap&& other) noexcept
        : buckets_(std::move(other.buckets_)), size_(other.size_),
          bucketCount_(other.bucketCount_) {
        other.size_ = 0;
        other.bucketCount_ = 0;
    }

    HashMap& operator=(HashMap&& other) noexcept {
        if (this != &other) {
            clear();
            buckets_ = std::move(other.buckets_);
            size_ = other.size_;
            bucketCount_ = other.bucketCount_;
            other.size_ = 0;
            other.bucketCount_ = 0;
        }
        return *this;
    }

    ~HashMap() { clear(); }

    // 返回 false 表示键已存在（不覆盖）
    bool insert(const K& key, const V& value) {
        if ((size_ + 1) * 4 > bucketCount_ * 3) rehash(nextPrime(bucketCount_));
        const std::size_t b = bucketOf(key);
        int probe = 1;
        for (Entry* e = buckets_[b]; e; e = e->next, ++probe) {
            if (keysEqual(e->key, key)) {
                viz::live(viz::Cat::Hash, "collision", static_cast<int>(b), probe);
                return false;
            }
        }
        Entry* e = new Entry{key, value, buckets_[b]};
        buckets_[b] = e;
        ++size_;
        viz::live(viz::Cat::Hash, "insert", static_cast<int>(b), probe);
        return true;
    }

    // 存在则覆盖，返回是否为新增
    bool insertOrAssign(const K& key, const V& value) {
        if ((size_ + 1) * 4 > bucketCount_ * 3) rehash(nextPrime(bucketCount_));
        const std::size_t b = bucketOf(key);
        int probe = 1;
        for (Entry* e = buckets_[b]; e; e = e->next, ++probe) {
            if (keysEqual(e->key, key)) {
                e->value = value;
                viz::live(viz::Cat::Hash, "update", static_cast<int>(b), probe);
                return false;
            }
        }
        Entry* e = new Entry{key, value, buckets_[b]};
        buckets_[b] = e;
        ++size_;
        viz::live(viz::Cat::Hash, "insert", static_cast<int>(b), probe);
        return true;
    }

    V* find(const K& key) {
        const std::size_t b = bucketOf(key);
        int probe = 1;
        for (Entry* e = buckets_[b]; e; e = e->next, ++probe) {
            if (keysEqual(e->key, key)) {
                lastProbes_ = probe;
                ++totalProbes_;
                viz::live(viz::Cat::Hash, "find", static_cast<int>(b), probe, probe);
                return &e->value;
            }
        }
        lastProbes_ = probe;
        ++totalProbes_;
        viz::live(viz::Cat::Hash, "notfound", static_cast<int>(b), probe, probe);
        return nullptr;
    }

    const V* find(const K& key) const {
        return const_cast<HashMap*>(this)->find(key);
    }

    bool contains(const K& key) const { return find(key) != nullptr; }

    bool remove(const K& key) {
        const std::size_t b = bucketOf(key);
        Entry** link = &buckets_[b];
        int probe = 1;
        while (*link) {
            if (keysEqual((*link)->key, key)) {
                Entry* victim = *link;
                *link = victim->next;
                delete victim;
                --size_;
                viz::live(viz::Cat::Hash, "remove", static_cast<int>(b), probe);
                return true;
            }
            link = &(*link)->next;
            ++probe;
        }
        return false;
    }

    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    std::size_t bucketCount() const { return bucketCount_; }
    double loadFactor() const {
        return bucketCount_ ? static_cast<double>(size_) / static_cast<double>(bucketCount_) : 0.0;
    }
    int lastProbes() const { return lastProbes_; }
    long long totalProbes() const { return totalProbes_; }
    void resetProbeStats() {
        totalProbes_ = 0;
        lastProbes_ = 0;
    }

    void clear() {
        for (std::size_t i = 0; i < buckets_.size(); ++i) {
            Entry* e = buckets_[i];
            while (e) {
                Entry* next = e->next;
                delete e;
                e = next;
            }
            buckets_[i] = nullptr;
        }
        size_ = 0;
    }

    template <typename Fn>
    void forEach(Fn&& fn) const {
        for (std::size_t i = 0; i < buckets_.size(); ++i) {
            for (const Entry* e = buckets_[i]; e; e = e->next) fn(e->key, e->value);
        }
    }

    // 返回桶内冲突链长度（用于性能分析）
    std::size_t maxChainLength() const {
        std::size_t mx = 0;
        for (std::size_t i = 0; i < buckets_.size(); ++i) {
            std::size_t len = 0;
            for (const Entry* e = buckets_[i]; e; e = e->next) ++len;
            if (len > mx) mx = len;
        }
        return mx;
    }

    void swap(HashMap& other) noexcept {
        buckets_.swap(other.buckets_);
        std::swap(size_, other.size_);
        std::swap(bucketCount_, other.bucketCount_);
        std::swap(lastProbes_, other.lastProbes_);
        std::swap(totalProbes_, other.totalProbes_);
    }

private:
    ArrayList<Entry*> buckets_;
    std::size_t size_ = 0;
    std::size_t bucketCount_ = 0;
    mutable int lastProbes_ = 0;
    mutable long long totalProbes_ = 0;
    Hash hash_;

    static bool keysEqual(const K& a, const K& b) { return a == b; }

    void initBuckets(std::size_t n) {
        bucketCount_ = nextPrime(n);
        buckets_.resize(bucketCount_);
        for (std::size_t i = 0; i < bucketCount_; ++i) buckets_[i] = nullptr;
    }

    std::size_t bucketOf(const K& key) const { return hash_(key) % bucketCount_; }

    static std::size_t nextPrime(std::size_t n) {
        static const std::size_t primes[] = {
            17,     37,     79,      163,     331,      673,      1361,     2729,
            5471,   10949,  21911,   43853,   87719,    175447,   350899,   701819,
            1403641, 2807303, 5614657, 11229331, 22458671, 44917381, 89834777, 179669557};
        for (const std::size_t p : primes) {
            if (p >= n) return p;
        }
        return n | 1;
    }

    void rehash(std::size_t newBuckets) {
        if (newBuckets <= bucketCount_) newBuckets = nextPrime(bucketCount_ * 2 + 1);
        viz::live(viz::Cat::Hash, "rehash", static_cast<int>(bucketCount_),
                  static_cast<int>(newBuckets));
        ArrayList<Entry*> fresh;
        fresh.resize(newBuckets);
        for (std::size_t i = 0; i < newBuckets; ++i) fresh[i] = nullptr;
        for (std::size_t i = 0; i < buckets_.size(); ++i) {
            Entry* e = buckets_[i];
            while (e) {
                Entry* next = e->next;
                const std::size_t b = hash_(e->key) % newBuckets;
                e->next = fresh[b];
                fresh[b] = e;
                e = next;
            }
        }
        buckets_.swap(fresh);
        bucketCount_ = newBuckets;
    }
};

} // namespace nx::ds
