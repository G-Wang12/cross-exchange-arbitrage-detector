#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <new>
#include <type_traits>
#include <utility>

#include "cxarb/concurrency/cache_line.hpp"

namespace cxarb::concurrency {

/// Lock-free single-producer / single-consumer ring buffer.
/// Capacity must be a power of two. One empty slot is reserved to distinguish full vs empty.
template <typename T, std::size_t Capacity>
class SpscQueue {
    static_assert(Capacity >= 2, "SpscQueue capacity must be at least 2");
    static_assert((Capacity & (Capacity - 1)) == 0, "SpscQueue capacity must be a power of two");
    static_assert(std::is_nothrow_move_constructible_v<T>, "SpscQueue element must be nothrow move constructible");

public:
    static constexpr std::size_t capacity() noexcept { return Capacity - 1; }

    SpscQueue() noexcept = default;
    SpscQueue(const SpscQueue&) = delete;
    SpscQueue& operator=(const SpscQueue&) = delete;

    /// Producer only. Returns false when the queue is full.
    [[nodiscard]] bool try_push(const T& item) noexcept {
        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        const std::size_t next = (tail + 1) & kMask;
        if (next == head_.load(std::memory_order_acquire)) {
            return false;
        }
        buffer_[tail] = item;
        tail_.store(next, std::memory_order_release);
        return true;
    }

    /// Producer only.
    [[nodiscard]] bool try_push(T&& item) noexcept {
        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        const std::size_t next = (tail + 1) & kMask;
        if (next == head_.load(std::memory_order_acquire)) {
            return false;
        }
        buffer_[tail] = std::move(item);
        tail_.store(next, std::memory_order_release);
        return true;
    }

    /// Consumer only. Returns false when the queue is empty.
    [[nodiscard]] bool try_pop(T& item) noexcept {
        const std::size_t head = head_.load(std::memory_order_relaxed);
        if (head == tail_.load(std::memory_order_acquire)) {
            return false;
        }
        item = std::move(buffer_[head]);
        head_.store((head + 1) & kMask, std::memory_order_release);
        return true;
    }

    /// Approximate number of queued items (consumer may call for diagnostics).
    [[nodiscard]] std::size_t size_approx() const noexcept {
        const std::size_t head = head_.load(std::memory_order_acquire);
        const std::size_t tail = tail_.load(std::memory_order_acquire);
        return (tail + Capacity - head) & kMask;
    }

    [[nodiscard]] bool empty() const noexcept { return size_approx() == 0; }

private:
    static constexpr std::size_t kMask = Capacity - 1;

    alignas(kCacheLineSize) std::atomic<std::size_t> head_{0};
    alignas(kCacheLineSize) std::atomic<std::size_t> tail_{0};
    alignas(kCacheLineSize) T buffer_[Capacity]{};
};

struct SpscQueueStats {
    std::uint64_t pushed{0};
    std::uint64_t popped{0};
    std::uint64_t push_failed{0};
    std::uint64_t oversize_drops{0};
};

}  // namespace cxarb::concurrency
