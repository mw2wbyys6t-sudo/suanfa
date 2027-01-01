// NexusTransfer — 自研泛型双向链表 DoublyLinkedList<T>
// 业务应用：
//   1. 传输任务的动态管理（插入 / 删除 / 移动 / 遍历）
//   2. 传输历史记录（按时间顺序的头插 + 反向遍历最新记录）
//   3. 最近连接设备记录（LRU 式移动）
// 关键操作复杂度：
//   pushFront / pushBack / popFront / popBack            O(1)
//   insertAt(idx) / removeAt(idx) / nodeAt(idx) / move   O(min(idx, n-idx))
//   indexOf / findIf（顺序查找）                          O(n)
//   正向 / 反向遍历                                       O(n)
// 空间复杂度 O(n)，每个节点额外保存 prev / next 两个指针。
#pragma once

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

#include "core/events.hpp"

namespace nx::ds {

template <typename T>
class DoublyLinkedList {
public:
    struct Node {
        T value;
        Node* prev = nullptr;
        Node* next = nullptr;
    };

    class iterator {
    public:
        iterator(Node* n = nullptr) : node_(n) {}
        T& operator*() { return node_->value; }
        const T& operator*() const { return node_->value; }
        T* operator->() { return &node_->value; }
        iterator& operator++() { node_ = node_->next; return *this; }
        iterator operator++(int) { iterator tmp(*this); node_ = node_->next; return tmp; }
        iterator& operator--() { node_ = node_->prev; return *this; }
        bool operator==(const iterator& o) const { return node_ == o.node_; }
        bool operator!=(const iterator& o) const { return node_ != o.node_; }
        explicit operator bool() const { return node_ != nullptr; }
        Node* node() const { return node_; }

    private:
        Node* node_;
    };

    class const_iterator {
    public:
        const_iterator(const Node* n = nullptr) : node_(n) {}
        const T& operator*() const { return node_->value; }
        const T* operator->() const { return &node_->value; }
        const_iterator& operator++() { node_ = node_->next; return *this; }
        const_iterator operator++(int) { const_iterator tmp(*this); node_ = node_->next; return tmp; }
        const_iterator& operator--() { node_ = node_->prev; return *this; }
        bool operator==(const const_iterator& o) const { return node_ == o.node_; }
        bool operator!=(const const_iterator& o) const { return node_ != o.node_; }
        explicit operator bool() const { return node_ != nullptr; }

    private:
        const Node* node_;
    };

    DoublyLinkedList() = default;

    DoublyLinkedList(const DoublyLinkedList& other) {
        for (const T& v : other) pushBack(v);
    }

    DoublyLinkedList(DoublyLinkedList&& other) noexcept
        : head_(other.head_), tail_(other.tail_), size_(other.size_) {
        other.head_ = other.tail_ = nullptr;
        other.size_ = 0;
    }

    DoublyLinkedList& operator=(const DoublyLinkedList& other) {
        if (this != &other) {
            DoublyLinkedList tmp(other);
            swap(tmp);
        }
        return *this;
    }

    DoublyLinkedList& operator=(DoublyLinkedList&& other) noexcept {
        if (this != &other) {
            clear();
            head_ = other.head_;
            tail_ = other.tail_;
            size_ = other.size_;
            other.head_ = other.tail_ = nullptr;
            other.size_ = 0;
        }
        return *this;
    }

    ~DoublyLinkedList() { clear(); }

    // ---- 容量与状态 ----
    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }

    T& front() { return head_->value; }
    const T& front() const { return head_->value; }
    T& back() { return tail_->value; }
    const T& back() const { return tail_->value; }

    // ---- 头尾操作 O(1) ----
    void pushFront(const T& value) {
        Node* n = new Node{value, nullptr, head_};
        linkFront(n);
        viz::live(viz::Cat::List, "pushFront", 0, -1, static_cast<long long>(size_));
    }

    void pushFront(T&& value) {
        Node* n = new Node{std::move(value), nullptr, head_};
        linkFront(n);
        viz::live(viz::Cat::List, "pushFront", 0, -1, static_cast<long long>(size_));
    }

    void pushBack(const T& value) {
        Node* n = new Node{value, tail_, nullptr};
        linkBack(n);
        viz::live(viz::Cat::List, "pushBack", static_cast<int>(size_ - 1), -1,
                  static_cast<long long>(size_));
    }

    void pushBack(T&& value) {
        Node* n = new Node{std::move(value), tail_, nullptr};
        linkBack(n);
        viz::live(viz::Cat::List, "pushBack", static_cast<int>(size_ - 1), -1,
                  static_cast<long long>(size_));
    }

    std::optional<T> popFront() {
        if (!head_) return std::nullopt;
        Node* n = head_;
        T value = std::move(n->value);
        unlink(n);
        delete n;
        viz::live(viz::Cat::List, "popFront", 0, -1, static_cast<long long>(size_));
        return value;
    }

    std::optional<T> popBack() {
        if (!tail_) return std::nullopt;
        Node* n = tail_;
        T value = std::move(n->value);
        unlink(n);
        delete n;
        viz::live(viz::Cat::List, "popBack", static_cast<int>(size_), -1,
                  static_cast<long long>(size_));
        return value;
    }

    // ---- 按位置插入 / 删除 O(min(idx, n-idx)) ----
    bool insertAt(std::size_t idx, const T& value) {
        return insertAtInternal(idx, T(value));
    }
    bool insertAt(std::size_t idx, T&& value) { return insertAtInternal(idx, std::move(value)); }

    std::optional<T> removeAt(std::size_t idx) {
        Node* n = nodeAt(idx);
        if (!n) return std::nullopt;
        T value = std::move(n->value);
        unlink(n);
        delete n;
        viz::live(viz::Cat::List, "removeAt", static_cast<int>(idx), -1,
                  static_cast<long long>(size_));
        return value;
    }

    // 将第 from 个节点移动到 to 位置（to 为移动后的最终下标）
    bool move(std::size_t from, std::size_t to) {
        if (from >= size_ || to >= size_) return false;
        if (from == to) return true;
        Node* n = nodeAt(from);
        if (!n) return false;
        unlink(n);
        // unlink 之后链表长度减一，to 仍为最终下标
        Node* anchor = (to == 0) ? nullptr : nodeAt(to - 1);
        if (!anchor) {
            n->prev = nullptr;
            n->next = head_;
            if (head_) head_->prev = n;
            head_ = n;
            if (!tail_) tail_ = n;
        } else {
            n->prev = anchor;
            n->next = anchor->next;
            if (anchor->next) anchor->next->prev = n;
            anchor->next = n;
            if (tail_ == anchor) tail_ = n;
        }
        ++size_;
        viz::live(viz::Cat::List, "move", static_cast<int>(from), static_cast<int>(to));
        return true;
    }

    // ---- 查找 ----
    Node* nodeAt(std::size_t idx) {
        if (idx >= size_) return nullptr;
        if (idx <= size_ / 2) {
            Node* cur = head_;
            for (std::size_t i = 0; i < idx; ++i) cur = cur->next;
            return cur;
        }
        Node* cur = tail_;
        for (std::size_t i = size_ - 1; i > idx; --i) cur = cur->prev;
        return cur;
    }

    const Node* nodeAt(std::size_t idx) const {
        return const_cast<DoublyLinkedList*>(this)->nodeAt(idx);
    }

    // 顺序查找：返回首个满足 value == target 的下标，未找到返回 -1
    int indexOf(const T& target) const {
        return findIf([&target](const T& v) { return v == target; });
    }

    // 顺序查找：返回首个满足谓词的下标，未找到返回 -1；记录比较次数
    template <typename Pred>
    int findIf(Pred pred, long long* comparisons = nullptr) const {
        long long cmp = 0;
        int idx = 0;
        for (const Node* cur = head_; cur; cur = cur->next, ++idx) {
            ++cmp;
            if (pred(cur->value)) {
                if (comparisons) *comparisons = cmp;
                viz::live(viz::Cat::List, "find", idx, -1, static_cast<long long>(size_), cmp,
                          "found");
                return idx;
            }
        }
        if (comparisons) *comparisons = cmp;
        viz::live(viz::Cat::List, "find", -1, -1, static_cast<long long>(size_), cmp, "notfound");
        return -1;
    }

    // 反向查找（从尾部开始）
    template <typename Pred>
    int findLastIf(Pred pred, long long* comparisons = nullptr) const {
        long long cmp = 0;
        int idx = static_cast<int>(size_) - 1;
        for (const Node* cur = tail_; cur; cur = cur->prev, --idx) {
            ++cmp;
            if (pred(cur->value)) {
                if (comparisons) *comparisons = cmp;
                return idx;
            }
        }
        if (comparisons) *comparisons = cmp;
        return -1;
    }

    // ---- 遍历 ----
    template <typename Fn>
    void forEach(Fn&& fn) const {
        int idx = 0;
        for (const Node* cur = head_; cur; cur = cur->next, ++idx) {
            viz::live(viz::Cat::List, "traverse", idx);
            fn(cur->value, static_cast<std::size_t>(idx));
        }
    }

    template <typename Fn>
    void reverseForEach(Fn&& fn) const {
        int idx = static_cast<int>(size_) - 1;
        for (const Node* cur = tail_; cur; cur = cur->prev, --idx) {
            viz::live(viz::Cat::List, "reverseTraverse", idx);
            fn(cur->value, static_cast<std::size_t>(idx));
        }
    }

    // 原地反转指针方向 O(n)
    void reverse() {
        Node* cur = head_;
        Node* prev = nullptr;
        while (cur) {
            Node* next = cur->next;
            cur->prev = next;
            cur->next = prev;
            prev = cur;
            cur = next;
        }
        std::swap(head_, tail_);
        viz::live(viz::Cat::List, "reverse", -1, -1, static_cast<long long>(size_));
    }

    std::vector<T> toVector() const {
        std::vector<T> out;
        out.reserve(size_);
        for (const Node* cur = head_; cur; cur = cur->next) out.push_back(cur->value);
        return out;
    }

    void clear() {
        Node* cur = head_;
        while (cur) {
            Node* next = cur->next;
            delete cur;
            cur = next;
        }
        head_ = tail_ = nullptr;
        size_ = 0;
        viz::live(viz::Cat::List, "clear", -1, -1, 0);
    }

    void swap(DoublyLinkedList& other) noexcept {
        std::swap(head_, other.head_);
        std::swap(tail_, other.tail_);
        std::swap(size_, other.size_);
    }

    iterator begin() { return iterator(head_); }
    iterator end() { return iterator(nullptr); }
    const_iterator begin() const { return const_iterator(head_); }
    const_iterator end() const { return const_iterator(nullptr); }

private:
    Node* head_ = nullptr;
    Node* tail_ = nullptr;
    std::size_t size_ = 0;

    void linkFront(Node* n) {
        n->prev = nullptr;
        n->next = head_;
        if (head_) head_->prev = n;
        head_ = n;
        if (!tail_) tail_ = n;
        ++size_;
    }

    void linkBack(Node* n) {
        n->prev = tail_;
        n->next = nullptr;
        if (tail_) tail_->next = n;
        tail_ = n;
        if (!head_) head_ = n;
        ++size_;
    }

    void unlink(Node* n) {
        if (n->prev) n->prev->next = n->next;
        else head_ = n->next;
        if (n->next) n->next->prev = n->prev;
        else tail_ = n->prev;
        --size_;
    }

    bool insertAtInternal(std::size_t idx, T&& value) {
        if (idx > size_) return false;
        if (idx == 0) {
            pushFront(std::move(value));
            return true;
        }
        if (idx == size_) {
            pushBack(std::move(value));
            return true;
        }
        Node* anchor = nodeAt(idx - 1);
        if (!anchor) return false;
        Node* n = new Node{std::move(value), anchor, anchor->next};
        anchor->next->prev = n;
        anchor->next = n;
        ++size_;
        viz::live(viz::Cat::List, "insertAt", static_cast<int>(idx), -1,
                  static_cast<long long>(size_));
        return true;
    }
};

} // namespace nx::ds
