// NexusTransfer — 自研队列：链式普通队列 LinkedQueue<T> 与 固定容量循环队列 CircularQueue<T>
// 业务应用：
//   - 等待发送 / 等待接收任务排队（LinkedQueue，无容量上限）
//   - 网络消息顺序处理（LinkedQueue）
//   - 数据分块缓冲（CircularQueue，定长环形缓冲区）
// 复杂度：入队 / 出队 / 访问队首均为 O(1)，空间 O(n)（循环队列为 O(capacity) 预分配）。
#pragma once

#include <cstddef>
#include <optional>
#include <utility>

#include "core/events.hpp"

namespace nx::ds {

template <typename T>
class LinkedQueue {
public:
    LinkedQueue() = default;

    LinkedQueue(const LinkedQueue& other) {
        for (const T& v : other) enqueue(v);
    }

    LinkedQueue& operator=(const LinkedQueue& other) {
        if (this != &other) {
            clear();
            for (const T& v : other) enqueue(v);
        }
        return *this;
    }

    ~LinkedQueue() { clear(); }

    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }

    void enqueue(const T& value) { link(new Node(value, nullptr)); }
    void enqueue(T&& value) { link(new Node(std::move(value), nullptr)); }

    std::optional<T> dequeue() {
        if (!head_) return std::nullopt;
        Node* n = head_;
        head_ = n->next;
        if (!head_) tail_ = nullptr;
        T value = std::move(n->value);
        delete n;
        --size_;
        viz::live(viz::Cat::Queue, "dequeue", 0, -1, static_cast<long long>(size_));
        return value;
    }

    T& front() { return head_->value; }
    const T& front() const { return head_->value; }
    T& back() { return tail_->value; }
    const T& back() const { return tail_->value; }

    void clear() {
        Node* cur = head_;
        while (cur) {
            Node* next = cur->next;
            delete cur;
            cur = next;
        }
        head_ = tail_ = nullptr;
        size_ = 0;
    }

    // 迭代（用于可视化快照 / 遍历）
    template <typename Fn>
    void forEach(Fn&& fn) const {
        int idx = 0;
        for (const Node* cur = head_; cur; cur = cur->next, ++idx) {
            viz::live(viz::Cat::Queue, "traverse", idx);
            fn(cur->value, static_cast<std::size_t>(idx));
        }
    }

private:
    struct Node {
        T value;
        Node* next = nullptr;
        Node(T v, Node* n) : value(std::move(v)), next(n) {}
    };
    Node* head_ = nullptr;
    Node* tail_ = nullptr;
    std::size_t size_ = 0;

    void link(Node* n) {
        n->next = nullptr;
        if (tail_) tail_->next = n;
        else head_ = n;
        tail_ = n;
        ++size_;
        viz::live(viz::Cat::Queue, "enqueue", static_cast<int>(size_ - 1), -1,
                  static_cast<long long>(size_));
    }
};

// 固定容量循环队列：使用 head_ / tail_ 取模实现环形复用，避免数据搬移
template <typename T>
class CircularQueue {
public:
    explicit CircularQueue(std::size_t capacity = 16) : cap_(capacity < 1 ? 1 : capacity) {
        buf_ = new T[cap_];
    }

    CircularQueue(const CircularQueue& other) : cap_(other.cap_) {
        buf_ = new T[cap_];
        for (const T& v : other) enqueue(v);
    }

    CircularQueue& operator=(const CircularQueue& other) {
        if (this != &other) {
            delete[] buf_;
            cap_ = other.cap_;
            buf_ = new T[cap_];
            head_ = tail_ = size_ = 0;
            for (const T& v : other) enqueue(v);
        }
        return *this;
    }

    ~CircularQueue() { delete[] buf_; }

    std::size_t capacity() const { return cap_; }
    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    bool full() const { return size_ == cap_; }

    // 入队：队满时返回 false（调用方决定阻塞 / 丢弃 / 扩容）
    bool enqueue(const T& value) {
        if (full()) {
            viz::live(viz::Cat::Queue, "full", static_cast<int>(tail_), -1,
                      static_cast<long long>(cap_));
            return false;
        }
        buf_[tail_] = value;
        viz::live(viz::Cat::Queue, "enqueue", static_cast<int>(tail_), -1,
                  static_cast<long long>(size_ + 1));
        tail_ = (tail_ + 1) % cap_;
        ++size_;
        return true;
    }

    std::optional<T> dequeue() {
        if (empty()) {
            viz::live(viz::Cat::Queue, "empty", static_cast<int>(head_));
            return std::nullopt;
        }
        T value = std::move(buf_[head_]);
        viz::live(viz::Cat::Queue, "dequeue", static_cast<int>(head_), -1,
                  static_cast<long long>(size_ - 1));
        head_ = (head_ + 1) % cap_;
        --size_;
        return value;
    }

    T& front() { return buf_[head_]; }
    const T& front() const { return buf_[head_]; }
    std::size_t headIndex() const { return head_; }
    std::size_t tailIndex() const { return tail_; }
    std::size_t indexAt(std::size_t logical) const { return (head_ + logical) % cap_; }

    T& at(std::size_t logical) { return buf_[indexAt(logical)]; }
    const T& at(std::size_t logical) const { return buf_[indexAt(logical)]; }

    void clear() {
        head_ = tail_ = size_ = 0;
    }

    template <typename Fn>
    void forEach(Fn&& fn) const {
        for (std::size_t i = 0; i < size_; ++i) fn(buf_[indexAt(i)], i);
    }

private:
    T* buf_ = nullptr;
    std::size_t cap_ = 0;
    std::size_t head_ = 0;
    std::size_t tail_ = 0;
    std::size_t size_ = 0;

    // 支持 range-for（按逻辑顺序）
    struct Iterator {
        const CircularQueue* q;
        std::size_t i;
        const T& operator*() const { return q->at(i); }
        Iterator& operator++() { ++i; return *this; }
        bool operator!=(const Iterator& o) const { return i != o.i; }
    };
public:
    Iterator begin() const { return Iterator{this, 0}; }
    Iterator end() const { return Iterator{this, size_}; }
};

} // namespace nx::ds
