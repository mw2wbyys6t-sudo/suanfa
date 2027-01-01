// NexusTransfer — 自研动态数组 ArrayList<T>
// 作为栈、二叉堆、哈希表桶数组以及排序/二分查找的底层顺序存储。
// 所有扩容/缩容均由本类自行管理（::operator new / placement new）。
#pragma once

#include <cstddef>
#include <initializer_list>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace nx::ds {

template <typename T>
class ArrayList {
public:
    using value_type = T;
    using iterator = T*;
    using const_iterator = const T*;

    ArrayList() = default;

    explicit ArrayList(std::size_t n) { resize(n); }

    ArrayList(std::initializer_list<T> init) {
        reserve(init.size());
        for (const T& v : init) emplaceBack(v);
    }

    ArrayList(const ArrayList& other) { copyFrom(other); }

    ArrayList(ArrayList&& other) noexcept
        : data_(other.data_), size_(other.size_), cap_(other.cap_) {
        other.data_ = nullptr;
        other.size_ = 0;
        other.cap_ = 0;
    }

    ArrayList& operator=(const ArrayList& other) {
        if (this != &other) {
            ArrayList tmp(other);
            swap(tmp);
        }
        return *this;
    }

    ArrayList& operator=(ArrayList&& other) noexcept {
        if (this != &other) {
            destroyAll();
            deallocate(data_);
            data_ = other.data_;
            size_ = other.size_;
            cap_ = other.cap_;
            other.data_ = nullptr;
            other.size_ = 0;
            other.cap_ = 0;
        }
        return *this;
    }

    ~ArrayList() {
        destroyAll();
        deallocate(data_);
    }

    // ---- 容量 ----
    std::size_t size() const { return size_; }
    std::size_t capacity() const { return cap_; }
    bool empty() const { return size_ == 0; }

    void reserve(std::size_t n) {
        if (n <= cap_) return;
        reallocate(n);
    }

    void resize(std::size_t n) {
        if (n > size_) {
            reserve(n);
            for (std::size_t i = size_; i < n; ++i) {
                new (data_ + i) T();
            }
        } else if (n < size_) {
            for (std::size_t i = n; i < size_; ++i) data_[i].~T();
        }
        size_ = n;
    }

    void shrinkToFit() {
        if (size_ < cap_) reallocate(size_);
    }

    // ---- 元素访问 ----
    T& operator[](std::size_t i) { return data_[i]; }
    const T& operator[](std::size_t i) const { return data_[i]; }

    T& at(std::size_t i) {
        if (i >= size_) throw std::out_of_range("ArrayList::at");
        return data_[i];
    }
    const T& at(std::size_t i) const {
        if (i >= size_) throw std::out_of_range("ArrayList::at");
        return data_[i];
    }

    T& front() { return data_[0]; }
    const T& front() const { return data_[0]; }
    T& back() { return data_[size_ - 1]; }
    const T& back() const { return data_[size_ - 1]; }

    T* data() { return data_; }
    const T* data() const { return data_; }

    iterator begin() { return data_; }
    iterator end() { return data_ + size_; }
    const_iterator begin() const { return data_; }
    const_iterator end() const { return data_ + size_; }

    // ---- 修改 ----
    void pushBack(const T& v) { emplaceBack(v); }

    void pushBack(T&& v) { emplaceBack(std::move(v)); }

    template <typename... Args>
    T& emplaceBack(Args&&... args) {
        ensureCapacity(size_ + 1);
        new (data_ + size_) T(std::forward<Args>(args)...);
        return data_[size_++];
    }

    void popBack() {
        if (size_ == 0) return;
        --size_;
        data_[size_].~T();
    }

    void insertAt(std::size_t idx, T v) {
        if (idx > size_) idx = size_;
        ensureCapacity(size_ + 1);
        if (idx < size_) {
            // 先移动构造最后一个元素到新槽位，再从后向前移动赋值
            new (data_ + size_) T(std::move(data_[size_ - 1]));
            for (std::size_t i = size_ - 1; i > idx; --i) {
                data_[i] = std::move(data_[i - 1]);
            }
            data_[idx] = std::move(v);
        } else {
            new (data_ + size_) T(std::move(v));
        }
        ++size_;
    }

    void removeAt(std::size_t idx) {
        if (idx >= size_) return;
        for (std::size_t i = idx; i + 1 < size_; ++i) data_[i] = std::move(data_[i + 1]);
        --size_;
        data_[size_].~T();
    }

    // 删除所有满足谓词的元素，返回删除数量（保持相对顺序）
    template <typename Pred>
    std::size_t removeIf(Pred pred) {
        std::size_t w = 0;
        const std::size_t original = size_;
        for (std::size_t r = 0; r < size_; ++r) {
            if (pred(data_[r])) continue;
            if (w != r) data_[w] = std::move(data_[r]);
            ++w;
        }
        for (std::size_t i = w; i < original; ++i) data_[i].~T();
        size_ = w;
        return original - w;
    }

    // 原地反转
    void reverse() {
        for (std::size_t i = 0; i + 1 < size_ / 2 + 1 && i < size_ / 2; ++i) {
            std::swap(data_[i], data_[size_ - 1 - i]);
        }
    }

    void clear() {
        destroyAll();
        size_ = 0;
    }

    void swap(ArrayList& other) noexcept {
        std::swap(data_, other.data_);
        std::swap(size_, other.size_);
        std::swap(cap_, other.cap_);
    }

private:
    T* data_ = nullptr;
    std::size_t size_ = 0;
    std::size_t cap_ = 0;

    static T* allocate(std::size_t n) {
        return n ? static_cast<T*>(::operator new(sizeof(T) * n)) : nullptr;
    }
    static void deallocate(T* p) { ::operator delete(p); }

    void destroyAll() {
        for (std::size_t i = 0; i < size_; ++i) data_[i].~T();
    }

    void ensureCapacity(std::size_t need) {
        if (need <= cap_) return;
        std::size_t newCap = cap_ == 0 ? 8 : cap_ * 2;
        while (newCap < need) newCap *= 2;
        reallocate(newCap);
    }

    void reallocate(std::size_t newCap) {
        T* fresh = allocate(newCap);
        for (std::size_t i = 0; i < size_; ++i) {
            new (fresh + i) T(std::move_if_noexcept(data_[i]));
            data_[i].~T();
        }
        deallocate(data_);
        data_ = fresh;
        cap_ = newCap;
    }

    void copyFrom(const ArrayList& other) {
        reserve(other.size_);
        for (const T& v : other) new (data_ + size_++) T(v);
    }
};

} // namespace nx::ds
