// NexusTransfer — 自研排序算法：插入排序、快速排序（三路划分 + 三数取中）、归并排序
// 业务应用：
//   - 传输历史 / 文件列表按名称、大小、时间、优先级、状态排序
//   - 设备列表按延迟 / 名称排序
//   - 任务队列的辅助排序与性能评估
// 所有算法均为模板实现，支持任意支持 size() / operator[] 的顺序容器（自研 ArrayList、std::vector）。
// 通过可选 Tracer 记录每次比较 / 交换 / 写入（用于算法可视化中心单步回放），
// 通过 viz::live 上报节流后的实时事件。
#pragma once

#include <chrono>
#include <cstddef>
#include <string>
#include <type_traits>
#include <utility>

#include "core/events.hpp"
#include "data_structures/array_list.hpp"

namespace nx::algo {

struct SortStats {
    std::string algorithm;
    std::size_t n = 0;
    long long comparisons = 0;
    long long moves = 0; // 交换计 2 次移动，写入计 1 次移动
    double elapsedMs = 0.0;
};

namespace detail {

template <typename T>
inline long long vizValue(const T& v) {
    if constexpr (std::is_convertible_v<T, long long>) return static_cast<long long>(v);
    else return 0;
}

template <typename Seq>
inline void swapAt(Seq& a, std::size_t i, std::size_t j, SortStats& st, viz::Tracer* tr) {
    if (i == j) return;
    if (tr) {
        tr->onEvent(viz::Event{viz::Cat::Sort, "swap", static_cast<int>(i), static_cast<int>(j),
                               vizValue(a[i]), vizValue(a[j])});
    }
    viz::live(viz::Cat::Sort, "swap", static_cast<int>(i), static_cast<int>(j));
    std::swap(a[i], a[j]);
    st.moves += 2;
}

template <typename Seq, typename Less>
inline bool lessThan(const Seq& a, std::size_t i, std::size_t j, SortStats& st, viz::Tracer* tr,
                     Less& less) {
    ++st.comparisons;
    if (tr) {
        tr->onEvent(viz::Event{viz::Cat::Sort, "compare", static_cast<int>(i), static_cast<int>(j),
                               vizValue(a[i]), vizValue(a[j])});
    }
    viz::live(viz::Cat::Sort, "compare", static_cast<int>(i), static_cast<int>(j));
    return less(a[i], a[j]);
}

template <typename Seq, typename Less>
void insertionSortRange(Seq& a, std::size_t lo, std::size_t hi, Less& less, SortStats& st,
                        viz::Tracer* tr) {
    if (hi <= lo) return;
    for (std::size_t i = lo + 1; i <= hi; ++i) {
        std::size_t j = i;
        // 相邻比较并向后交换，直到找到插入位置（稳定排序）
        while (j > lo && lessThan(a, j, j - 1, st, tr, less)) {
            swapAt(a, j, j - 1, st, tr);
            --j;
        }
    }
}

} // namespace detail

// ---------------- 插入排序 ----------------
// 最好 O(n)（已有序），平均/最坏 O(n^2)，稳定，原地，适合小规模或近乎有序数据。
template <typename Seq, typename Less>
SortStats insertionSort(Seq& a, Less less, viz::Tracer* tr = nullptr) {
    SortStats st;
    st.algorithm = "insertionSort";
    st.n = a.size();
    const auto t0 = std::chrono::steady_clock::now();
    if (st.n > 1) detail::insertionSortRange(a, 0, st.n - 1, less, st, tr);
    st.elapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return st;
}

// ---------------- 快速排序 ----------------
// 三数取中选枢轴 + 三路划分（解决大量重复元素退化）+ 小区间插入排序。
// 平均 O(n log n)，最坏 O(n^2)（三数取中后极难触发），原地，不稳定，额外空间 O(log n) 递归栈。
namespace detail {

template <typename Seq, typename Less>
void quickSortRange(Seq& a, long long lo, long long hi, Less& less, SortStats& st,
                    viz::Tracer* tr) {
    while (hi - lo >= 24) {
        const long long mid = lo + (hi - lo) / 2;
        // 三数取中：排列 lo / mid / hi 三个位置，使 a[lo] <= a[mid] <= a[hi]，取 a[mid] 为枢轴值
        if (lessThan(a, static_cast<std::size_t>(mid), static_cast<std::size_t>(lo), st, tr, less))
            swapAt(a, static_cast<std::size_t>(mid), static_cast<std::size_t>(lo), st, tr);
        if (lessThan(a, static_cast<std::size_t>(hi), static_cast<std::size_t>(lo), st, tr, less))
            swapAt(a, static_cast<std::size_t>(hi), static_cast<std::size_t>(lo), st, tr);
        if (lessThan(a, static_cast<std::size_t>(hi), static_cast<std::size_t>(mid), st, tr, less))
            swapAt(a, static_cast<std::size_t>(hi), static_cast<std::size_t>(mid), st, tr);
        const auto pivot = a[static_cast<std::size_t>(mid)];
        if (tr) {
            tr->onEvent(viz::Event{viz::Cat::Sort, "pivot", static_cast<int>(mid), -1,
                                   vizValue(pivot)});
        }

        // 三路划分（Dutch National Flag）：
        //   [lo, lt) < pivot, [lt, i) == pivot, [gt+1, hi] > pivot
        long long lt = lo;
        long long i = lo;
        long long gt = hi;
        while (i <= gt) {
            ++st.comparisons;
            if (tr) {
                tr->onEvent(viz::Event{viz::Cat::Sort, "compare", static_cast<int>(i),
                                       static_cast<int>(lt), vizValue(a[static_cast<std::size_t>(i)]),
                                       vizValue(pivot)});
            }
            viz::live(viz::Cat::Sort, "compare", static_cast<int>(i), static_cast<int>(lt));
            if (less(a[static_cast<std::size_t>(i)], pivot)) {
                swapAt(a, static_cast<std::size_t>(lt), static_cast<std::size_t>(i), st, tr);
                ++lt;
                ++i;
            } else if (less(pivot, a[static_cast<std::size_t>(i)])) {
                swapAt(a, static_cast<std::size_t>(i), static_cast<std::size_t>(gt), st, tr);
                --gt; // 换过来的元素尚未检查，i 不前进
            } else {
                ++i;
            }
        }
        // 相等区间为 [lt, gt]，递归处理较短一侧，较长一侧留在循环中（递归深度 O(log n)）
        if (lt - lo < hi - gt) {
            if (gt + 1 <= hi) quickSortRange(a, gt + 1, hi, less, st, tr);
            hi = lt - 1;
        } else {
            if (lo <= lt - 1) quickSortRange(a, lo, lt - 1, less, st, tr);
            lo = gt + 1;
        }
    }
    if (hi > lo) {
        insertionSortRange(a, static_cast<std::size_t>(lo), static_cast<std::size_t>(hi), less, st,
                           tr);
    }
}

} // namespace detail

template <typename Seq, typename Less>
SortStats quickSort(Seq& a, Less less, viz::Tracer* tr = nullptr) {
    SortStats st;
    st.algorithm = "quickSort";
    st.n = a.size();
    const auto t0 = std::chrono::steady_clock::now();
    if (st.n > 1) detail::quickSortRange(a, 0, static_cast<long long>(st.n) - 1, less, st, tr);
    st.elapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return st;
}

// ---------------- 归并排序 ----------------
// 自顶向下二分 + 有序性检测（左尾 <= 右首时直接跳过合并）+ 小数组切换插入排序。
// 最好/平均/最坏均为 O(n log n)，稳定，需要 O(n) 辅助空间。
namespace detail {

template <typename Seq, typename Less>
void mergeSortRange(Seq& a, ds::ArrayList<typename std::decay_t<decltype(a[0])>>& aux,
                    std::size_t lo, std::size_t hi, Less& less, SortStats& st, viz::Tracer* tr) {
    if (hi <= lo) return;
    if (hi - lo < 16) {
        insertionSortRange(a, lo, hi, less, st, tr);
        return;
    }
    const std::size_t mid = lo + (hi - lo) / 2;
    mergeSortRange(a, aux, lo, mid, less, st, tr);
    mergeSortRange(a, aux, mid + 1, hi, less, st, tr);

    // 已有序则无需合并（近乎有序数据的关键优化）
    ++st.comparisons;
    if (tr) {
        tr->onEvent(viz::Event{viz::Cat::Sort, "compare", static_cast<int>(mid),
                               static_cast<int>(mid + 1), vizValue(a[mid]), vizValue(a[mid + 1])});
    }
    if (!less(a[mid + 1], a[mid])) return;

    // 复制到辅助数组
    for (std::size_t i = lo; i <= hi; ++i) {
        aux[i] = a[i];
        ++st.moves;
    }
    std::size_t i = lo;
    std::size_t j = mid + 1;
    for (std::size_t k = lo; k <= hi; ++k) {
        if (i > mid) {
            if (tr) tr->onEvent(viz::Event{viz::Cat::Sort, "set", static_cast<int>(k), -1,
                                           vizValue(aux[j])});
            a[k] = aux[j++];
            ++st.moves;
        } else if (j > hi) {
            if (tr) tr->onEvent(viz::Event{viz::Cat::Sort, "set", static_cast<int>(k), -1,
                                           vizValue(aux[i])});
            a[k] = aux[i++];
            ++st.moves;
        } else {
            ++st.comparisons;
            if (tr) {
                tr->onEvent(viz::Event{viz::Cat::Sort, "compare", static_cast<int>(i),
                                       static_cast<int>(j), vizValue(aux[i]), vizValue(aux[j])});
            }
            viz::live(viz::Cat::Sort, "compare", static_cast<int>(i), static_cast<int>(j));
            if (less(aux[j], aux[i])) {
                if (tr) tr->onEvent(viz::Event{viz::Cat::Sort, "set", static_cast<int>(k), -1,
                                               vizValue(aux[j])});
                a[k] = aux[j++];
            } else {
                if (tr) tr->onEvent(viz::Event{viz::Cat::Sort, "set", static_cast<int>(k), -1,
                                               vizValue(aux[i])});
                a[k] = aux[i++];
            }
            ++st.moves;
        }
    }
}

} // namespace detail

template <typename Seq, typename Less>
SortStats mergeSort(Seq& a, Less less, viz::Tracer* tr = nullptr) {
    SortStats st;
    st.algorithm = "mergeSort";
    st.n = a.size();
    const auto t0 = std::chrono::steady_clock::now();
    if (st.n > 1) {
        using Elem = std::decay_t<decltype(a[0])>;
        ds::ArrayList<Elem> aux;
        aux.resize(st.n);
        detail::mergeSortRange(a, aux, 0, st.n - 1, less, st, tr);
    }
    st.elapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return st;
}

// ---------------- 自适应选择 ----------------
enum class SortKind { Insertion, Quick, Merge };

inline const char* sortKindName(SortKind k) {
    switch (k) {
    case SortKind::Insertion: return "insertionSort";
    case SortKind::Quick: return "quickSort";
    case SortKind::Merge: return "mergeSort";
    }
    return "unknown";
}

// 根据数据规模与业务特征选择算法：
//   n <= 32            -> 插入排序（常数小、近乎有序时接近 O(n)）
//   需要稳定排序        -> 归并排序
//   一般大规模随机数据   -> 快速排序（原地、缓存友好、平均最快）
inline SortKind chooseSort(std::size_t n, bool needStable, bool nearlySorted = false) {
    if (n <= 32) return SortKind::Insertion;
    if (nearlySorted) return SortKind::Insertion;
    if (needStable) return SortKind::Merge;
    return SortKind::Quick;
}

// 通用入口：按策略自动选择算法
template <typename Seq, typename Less>
SortStats adaptiveSort(Seq& a, Less less, bool needStable, viz::Tracer* tr = nullptr) {
    const SortKind kind = chooseSort(a.size(), needStable, false);
    switch (kind) {
    case SortKind::Insertion: return insertionSort(a, less, tr);
    case SortKind::Merge: return mergeSort(a, less, tr);
    case SortKind::Quick: return quickSort(a, less, tr);
    }
    return quickSort(a, less, tr);
}

// 判断序列是否已按 less 升序排列（O(n)）
template <typename Seq, typename Less>
bool isSorted(const Seq& a, Less less) {
    for (std::size_t i = 1; i < a.size(); ++i) {
        if (less(a[i], a[i - 1])) return false;
    }
    return true;
}

} // namespace nx::algo
