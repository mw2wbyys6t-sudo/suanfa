// NexusTransfer — 自研顺序栈 Stack<T>（动态数组实现，支持容量管理）
// 业务应用：
//   1. 文件目录导航（后退 / 前进历史栈）
//   2. 文件目录深度优先遍历（DFS 显式栈）
//   3. 可撤销操作管理（仅限可逆操作：如重命名、移入回收区；不可逆操作不提供虚假撤销）
//   4. 未走完的算法配对环境保存
// 复杂度：push / pop / top 均摊 O(1)，空间 O(n)，扩容为 2 倍增长。
#pragma once

#include <cstddef>
#include <optional>
#include <utility>

#include "core/events.hpp"

namespace nx::ds {

template <typename T>
class Stack {
public:
    Stack() = default;

    explicit Stack(std::size_t initialCapacity) { reserve(initialCapacity); }

    Stack(const Stack& other) { copyFrom(other); }

    Stack(Stack&& other) noexcept
        : data_(other.data_), size_(other.size_), cap_(other.cap_) {
        other.data_ = nullptr;
        other.size_ = 0;
        other.cap_ = 0;
    }

    Stack& operator=(const Stack& other) {
        if (this != &other) {
            Stack tmp(other);
            swap(tmp);
        }
        return *this;
    }

    Stack& operator=(Stack&& other) noexcept {
        if (this != &other) {
            destroyAll();
            ::operator delete(data_);
            data_ = other.data_;
            size_ = other.size_;
            cap_ = other.cap_;
            other.data_ = nullptr;
            other.size_ = 0;
            other.cap_ = 0;
        }
        return *this;
    }

    ~Stack() {
        destroyAll();
        ::operator delete(data_);
    }

    std::size_t size() const { return size_; }
    std::size_t capacity() const { return cap_; }
    bool empty() const { return size_ == 0; }

    void reserve(std::size_t n) {
        if (n <= cap_) return;
        reallocate(n);
    }

    // 缩小容量到当前元素数（容量管理）
    void shrinkToFit() {
        if (size_ < cap_) {
            const std::size_t target = size_ == 0 ? 4 : size_;
            if (target < cap_) reallocate(target);
        }
    }

    void push(const T& value) { emplace(value); }
    void push(T&& value) { emplace(std::move(value)); }

    std::optional<T> pop() {
        if (size_ == 0) return std::nullopt;
        --size_;
        T value = std::move(data_[size_]);
        data_[size_].~T();
        viz::live(viz::Cat::Stack, "pop", static_cast<int>(size_), -1,
                  static_cast<long long>(size_));
        return value;
    }

    T& top() { return data_[size_ - 1]; }
    const T& top() const { return data_[size_ - 1]; }
    bool tryTop(T& out) const {
        if (size_ == 0) return false;
        out = data_[size_ - 1];
        return true;
    }

    void clear() {
        destroyAll();
        size_ = 0;
    }

    void swap(Stack& other) noexcept {
        std::swap(data_, other.data_);
        std::swap(size_, other.size_);
        std::swap(cap_, other.cap_);
    }

    // 从底到顶访问（用于可视化）
    template <typename Fn>
    void forEachBottomUp(Fn&& fn) const {
        for (std::size_t i = 0; i < size_; ++i) fn(data_[i], i);
    }

private:
    T* data_ = nullptr;
    std::size_t size_ = 0;
    std::size_t cap_ = 0;

    static T* allocate(std::size_t n) {
        return n ? static_cast<T*>(::operator new(sizeof(T) * n)) : nullptr;
    }
    void destroyAll() {
        for (std::size_t i = 0; i < size_; ++i) data_[i].~T();
    }
    void reallocate(std::size_t newCap) {
        T* fresh = allocate(newCap);
        for (std::size_t i = 0; i < size_; ++i) {
            new (fresh + i) T(std::move_if_noexcept(data_[i]));
            data_[i].~T();
        }
        ::operator delete(data_);
        data_ = fresh;
        cap_ = newCap;
    }
    void copyFrom(const Stack& other) {
        reserve(other.size_);
        for (std::size_t i = 0; i < other.size_; ++i) new (data_ + i) T(other.data_[i]);
        size_ = other.size_;
    }

    template <typename U>
    void emplace(U&& value) {
        if (size_ == cap_) {
            const std::size_t newCap = cap_ == 0 ? 8 : cap_ * 2;
            viz::live(viz::Cat::Stack, "grow", static_cast<int>(cap_), static_cast<int>(newCap));
            reallocate(newCap);
        }
        new (data_ + size_) T(std::forward<U>(value));
        ++size_;
        viz::live(viz::Cat::Stack, "push", static_cast<int>(size_ - 1), -1,
                  static_cast<long long>(size_));
    }
};

} // namespace nx::ds
