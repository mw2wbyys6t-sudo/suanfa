// NexusTransfer — 自研查找算法：顺序查找、二分查找（哈希查找由 HashMap 提供）
// 业务应用：
//   - 顺序查找：未排序的设备列表 / 任务列表 / 历史记录线性扫描
//   - 二分查找：对已按名称 / 大小 / 时间排序的列表做精确查找与范围定位（lowerBound / upperBound）
//   - 哈希查找：设备 / 任务 / 文件哈希 O(1) 索引
// 复杂度：顺序查找 O(n)；二分查找 O(log n)（要求有序）；哈希查找平均 O(1)。
#pragma once

#include <chrono>
#include <cstddef>
#include <string>

#include "core/events.hpp"

namespace nx::algo {

struct SearchStats {
    std::string algorithm;
    long long comparisons = 0;
    int index = -1; // 找到的下标，未找到为 -1
    double elapsedMs = 0.0;
};

// 顺序查找：返回首个满足 !less(a[i], key) && !less(key, a[i]) 的下标
template <typename Seq, typename Key, typename Less>
SearchStats linearSearch(const Seq& a, const Key& key, Less less, viz::Tracer* tr = nullptr) {
    SearchStats st;
    st.algorithm = "linearSearch";
    const auto t0 = std::chrono::steady_clock::now();
    for (std::size_t i = 0; i < a.size(); ++i) {
        ++st.comparisons;
        if (tr) {
            tr->onEvent(viz::Event{viz::Cat::Search, "probe", static_cast<int>(i), -1,
                                   static_cast<long long>(st.comparisons)});
        }
        viz::live(viz::Cat::Search, "probe", static_cast<int>(i), -1, st.comparisons);
        if (!less(a[i], key) && !less(key, a[i])) {
            st.index = static_cast<int>(i);
            break;
        }
    }
    if (tr) {
        tr->onEvent(viz::Event{viz::Cat::Search, st.index >= 0 ? "found" : "notfound", st.index, -1,
                               static_cast<long long>(st.comparisons)});
    }
    st.elapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return st;
}

// 二分查找（精确匹配）：要求序列已按 less 升序排列
template <typename Seq, typename Key, typename Less>
SearchStats binarySearch(const Seq& a, const Key& key, Less less, viz::Tracer* tr = nullptr) {
    SearchStats st;
    st.algorithm = "binarySearch";
    const auto t0 = std::chrono::steady_clock::now();
    int lo = 0;
    int hi = static_cast<int>(a.size()) - 1;
    while (lo <= hi) {
        const int mid = lo + (hi - lo) / 2;
        ++st.comparisons;
        if (tr) {
            tr->onEvent(viz::Event{viz::Cat::Search, "range", lo, hi,
                                   static_cast<long long>(st.comparisons)});
            tr->onEvent(viz::Event{viz::Cat::Search, "probe", mid, -1,
                                   static_cast<long long>(st.comparisons)});
        }
        viz::live(viz::Cat::Search, "probe", mid, lo - hi, st.comparisons);
        if (less(a[static_cast<std::size_t>(mid)], key)) {
            lo = mid + 1;
        } else if (less(key, a[static_cast<std::size_t>(mid)])) {
            hi = mid - 1;
        } else {
            st.index = mid;
            break;
        }
    }
    if (tr) {
        tr->onEvent(viz::Event{viz::Cat::Search, st.index >= 0 ? "found" : "notfound", st.index, -1,
                               static_cast<long long>(st.comparisons)});
    }
    st.elapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return st;
}

// 二分下界：首个 >= key 的下标（不存在返回 n）；若序列无序，结果未定义
template <typename Seq, typename Key, typename Less>
SearchStats lowerBound(const Seq& a, const Key& key, Less less, viz::Tracer* tr = nullptr) {
    SearchStats st;
    st.algorithm = "lowerBound";
    const auto t0 = std::chrono::steady_clock::now();
    std::size_t lo = 0;
    std::size_t hi = a.size();
    while (lo < hi) {
        const std::size_t mid = lo + (hi - lo) / 2;
        ++st.comparisons;
        if (tr) {
            tr->onEvent(viz::Event{viz::Cat::Search, "probe", static_cast<int>(mid), -1,
                                   static_cast<long long>(st.comparisons)});
        }
        if (less(a[mid], key)) lo = mid + 1;
        else hi = mid;
    }
    st.index = static_cast<int>(lo);
    st.elapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return st;
}

} // namespace nx::algo
