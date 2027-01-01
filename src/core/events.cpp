#include "core/events.hpp"

namespace nx::viz {

EventBus& EventBus::instance() {
    static EventBus bus;
    return bus;
}

EventBus::EventBus() {
    for (int i = 0; i < static_cast<int>(Cat::Count); ++i) {
        enabled_[i].store(true);
        published_[i].store(0);
        dropped_[i].store(0);
        last_[i] = std::chrono::steady_clock::time_point{};
    }
}

void EventBus::setSink(Sink sink) {
    std::lock_guard<std::mutex> lock(mu_);
    sink_ = std::move(sink);
    hasSink_.store(static_cast<bool>(sink_));
}

void EventBus::setCategoryEnabled(Cat c, bool on) {
    enabled_[static_cast<int>(c)].store(on);
}

void EventBus::setGlobalEnabled(bool on) {
    global_.store(on);
}

void EventBus::resetCounters() {
    for (int i = 0; i < static_cast<int>(Cat::Count); ++i) {
        published_[i].store(0);
        dropped_[i].store(0);
    }
}

void EventBus::publish(const Event& e) {
    if (!global_.load(std::memory_order_relaxed)) return;
    const int idx = static_cast<int>(e.cat);
    published_[idx].fetch_add(1, std::memory_order_relaxed);
    const auto now = std::chrono::steady_clock::now();
    const int interval = minIntervalMs_.load(std::memory_order_relaxed);
    {
        // 逐类别节流：高频算法（如排序比较）在高速执行时按最小间隔采样
        std::lock_guard<std::mutex> lock(mu_);
        if (!sink_) return;
        if (interval > 0 && last_[idx].time_since_epoch().count() != 0) {
            const auto elapsed =
                std::chrono::duration_cast<std::chrono::milliseconds>(now - last_[idx]).count();
            if (elapsed < interval) {
                dropped_[idx].fetch_add(1, std::memory_order_relaxed);
                return;
            }
        }
        last_[idx] = now;
        sink_(e);
    }
}

} // namespace nx::viz
