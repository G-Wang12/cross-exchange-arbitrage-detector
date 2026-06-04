#include <array>
#include <atomic>
#include <thread>

#include <gtest/gtest.h>

#include "cxarb/concurrency/datagram_slot.hpp"
#include "cxarb/concurrency/spsc_queue.hpp"

namespace cxarb::concurrency {
namespace {

struct Counter {
    std::uint32_t value{0};
};

TEST(SpscQueue, PushPopSingleThread) {
    SpscQueue<Counter, 8> queue;
    Counter in{42};
    ASSERT_TRUE(queue.try_push(in));
    Counter out{};
    ASSERT_TRUE(queue.try_pop(out));
    EXPECT_EQ(out.value, 42u);
    EXPECT_TRUE(queue.empty());
}

TEST(SpscQueue, FullQueueRejectsPush) {
    SpscQueue<Counter, 4> queue;  // usable capacity 3
    EXPECT_TRUE(queue.try_push(Counter{1}));
    EXPECT_TRUE(queue.try_push(Counter{2}));
    EXPECT_TRUE(queue.try_push(Counter{3}));
    EXPECT_FALSE(queue.try_push(Counter{4}));
    EXPECT_EQ(queue.size_approx(), 3u);
}

TEST(SpscQueue, ConcurrentProducerConsumer) {
    SpscQueue<std::uint64_t, 1024> queue;
    constexpr std::uint64_t kTotal = 50'000;
    std::atomic<bool> producer_done{false};

    std::uint64_t sum = 0;
    std::thread consumer([&] {
        std::uint64_t v = 0;
        while (true) {
            if (queue.try_pop(v)) {
                sum += v;
                continue;
            }
            if (producer_done.load(std::memory_order_acquire)) {
                while (queue.try_pop(v)) {
                    sum += v;
                }
                break;
            }
            std::this_thread::yield();
        }
    });

    for (std::uint64_t i = 1; i <= kTotal; ++i) {
        while (!queue.try_push(i)) {
            std::this_thread::yield();
        }
    }
    producer_done.store(true, std::memory_order_release);
    consumer.join();

    EXPECT_EQ(sum, kTotal * (kTotal + 1) / 2);
}

TEST(SpscQueue, DatagramSlotRoundTrip) {
    SpscQueue<DatagramSlot, 16> queue;
    cxarb::replay::UdpPacketView packet{};
    constexpr std::array<std::uint8_t, 4> bytes = {0xDE, 0xAD, 0x00, 0x00};
    packet.payload = bytes.data();
    packet.payload_len = 4;
    packet.src_port = 40000;
    packet.dst_port = 10378;
    packet.capture_ns = 123;

    DatagramSlot in{};
    ASSERT_TRUE(in.assign_from(packet));
    ASSERT_TRUE(queue.try_push(std::move(in)));

    DatagramSlot out{};
    ASSERT_TRUE(queue.try_pop(out));
    EXPECT_EQ(out.payload_len, 4u);
    EXPECT_EQ(out.payload[0], 0xDE);
    EXPECT_EQ(out.dst_port, 10378u);
}

}  // namespace
}  // namespace cxarb::concurrency
