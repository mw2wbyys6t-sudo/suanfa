// NexusTransfer — 自研优先队列 PriorityQueue<T, Compare, KeyOf>（二叉堆实现）
// 业务应用：传输任务调度 —— 等待队列中按「基础优先级 + 等待老化」动态选取下一个要执行的任务，
//           支持运行期调整任务优先级、取消任务（任意位置删除）。
// 约定：Compare(a, b) == true 表示 a 的优先级高于 b（最大堆语义）。
// 复杂度：top O(1)，push / pop / updateAt O(log n)，removeAt O(log n)，build O(n)（自底向上堆化）。
// 空间复杂度 O(n)。
#pragma once

#include <cstddef>
#include <optional>
#include <type_traits>
#include <utility>

#include "core/events.hpp"
#include "data_structures/array_list.hpp"

namespace nx::ds {

template <typename T>
struct DefaultKeyOf {
    long long operator()(const T& v) const {
        if constexpr (std::is_arithmetic_v<T>) return static_cast<long long>(v);
        else return 0;
    }
};

template <typename T, typename Compare, typename KeyOf = DefaultKeyOf<T>>
class PriorityQueue {
public:
    explicit PriorityQueue(Compare cmp = Compare(), KeyOf keyOf = KeyOf())
        : cmp_(std::move(cmp)), keyOf_(std::move(keyOf)) {}

    // O(log n)：追加到末尾后上浮
    void push(const T& value) {
        heap_.pushBack(value);
        const int idx = static_cast<int>(heap_.size()) - 1;
        viz::live(viz::Cat::Heap, "push", idx, -1, keyOf_(value));
        siftUp(idx);
    }

    void push(T&& value) {
        heap_.pushBack(std::move(value));
        const int idx = static_cast<int>(heap_.size()) - 1;
        viz::live(viz::Cat::Heap, "push", idx, -1, keyOf_(heap_[idx]));
        siftUp(idx);
    }

    // O(log n)：堆顶与末尾交换后弹出，再下沉
    std::optional<T> pop() {
        if (heap_.empty()) return std::nullopt;
        T top = std::move(heap_[0]);
        const int last = static_cast<int>(heap_.size()) - 1;
        if (last > 0) {
            heap_[0] = std::move(heap_[last]);
        }
        heap_.popBack();
        viz::live(viz::Cat::Heap, "pop", 0, last, keyOf_(top));
        if (!heap_.empty()) siftDown(0);
        return top;
    }

    const T& top() const { return heap_[0]; }
    bool empty() const { return heap_.empty(); }
    std::size_t size() const { return heap_.size(); }
    const ArrayList<T>& data() const { return heap_; }
    void clear() {
        heap_.clear();
        comparisons_ = 0;
        swaps_ = 0;
    }

    // O(n)：自底向上建堆（Floyd 建堆）
    void build(ArrayList<T> items) {
        heap_ = std::move(items);
        for (int i = static_cast<int>(heap_.size()) / 2 - 1; i >= 0; --i) siftDown(i);
        viz::live(viz::Cat::Heap, "build", 0, static_cast<int>(heap_.size()));
    }

    // O(log n)：更新第 idx 个元素（优先级变化）并恢复堆序
    bool updateAt(std::size_t idx, const T& newValue) {
        if (idx >= heap_.size()) return false;
        const bool raised = cmp_(newValue, heap_[idx]);
        heap_[idx] = newValue;
        viz::live(viz::Cat::Heap, "update", static_cast<int>(idx), -1, keyOf_(newValue));
        if (raised) siftUp(static_cast<int>(idx));
        else siftDown(static_cast<int>(idx));
        return true;
    }

    // O(log n)：删除任意位置元素（任务取消）
    std::optional<T> removeAt(std::size_t idx) {
        if (idx >= heap_.size()) return std::nullopt;
        T removed = std::move(heap_[idx]);
        const int last = static_cast<int>(heap_.size()) - 1;
        if (static_cast<int>(idx) != last) heap_[idx] = std::move(heap_[last]);
        heap_.popBack();
        viz::live(viz::Cat::Heap, "removeAt", static_cast<int>(idx), last, keyOf_(removed));
        if (static_cast<int>(idx) < static_cast<int>(heap_.size())) {
            if (idx > 0 && cmp_(heap_[idx], heap_[(idx - 1) / 2])) siftUp(static_cast<int>(idx));
            else siftDown(static_cast<int>(idx));
        }
        return removed;
    }

    // O(n)：按谓词查找下标
    template <typename Pred>
    int indexIf(Pred pred) const {
        for (std::size_t i = 0; i < heap_.size(); ++i) {
            if (pred(heap_[i])) return static_cast<int>(i);
        }
        return -1;
    }

    // 检查堆性质（测试 / 调试用）
    bool isValidHeap() const {
        for (std::size_t i = 1; i < heap_.size(); ++i) {
            const std::size_t parent = (i - 1) / 2;
            if (cmp_(heap_[i], heap_[parent])) return false;
        }
        return true;
    }

    long long comparisons() const { return comparisons_; }
    long long swaps() const { return swaps_; }

private:
    ArrayList<T> heap_;
    Compare cmp_;
    KeyOf keyOf_;
    long long comparisons_ = 0;
    long long swaps_ = 0;

    void swapNodes(int i, int j) {
        std::swap(heap_[i], heap_[j]);
        ++swaps_;
        viz::live(viz::Cat::Heap, "swap", i, j);
    }

    // 上浮
    void siftUp(int idx) {
        while (idx > 0) {
            const int parent = (idx - 1) / 2;
            ++comparisons_;
            viz::live(viz::Cat::Heap, "compare", parent, idx);
            if (!cmp_(heap_[idx], heap_[parent])) break;
            swapNodes(idx, parent);
            idx = parent;
        }
        viz::live(viz::Cat::Heap, "siftUpEnd", idx, -1);
    }

    // 下沉
    void siftDown(int idx) {
        const int n = static_cast<int>(heap_.size());
        while (true) {
            const int left = idx * 2 + 1;
            const int right = left + 1;
            int largest = idx;
            if (left < n) {
                ++comparisons_;
                if (cmp_(heap_[left], heap_[largest])) largest = left;
            }
            if (right < n) {
                ++comparisons_;
                if (cmp_(heap_[right], heap_[largest])) largest = right;
            }
            if (largest == idx) break;
            viz::live(viz::Cat::Heap, "compare", idx, largest);
            swapNodes(idx, largest);
            idx = largest;
        }
        viz::live(viz::Cat::Heap, "siftDownEnd", idx, -1);
    }
};

} // namespace nx::ds
