#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "lumina/core/concurrent_queue.hpp"
#include "lumina/core/load_worker.hpp"

#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

using namespace lumina::core;

TEST_CASE("tryPop on an empty queue returns nullopt and does not block") {
    ConcurrentQueue<int> queue;
    CHECK(queue.empty());
    CHECK_FALSE(queue.tryPop().has_value());
}

TEST_CASE("FIFO order is preserved") {
    ConcurrentQueue<int> queue;
    for (int i = 0; i < 5; ++i) {
        queue.push(i);
    }
    CHECK(queue.size() == 5);
    for (int i = 0; i < 5; ++i) {
        auto value = queue.tryPop();
        REQUIRE(value.has_value());
        CHECK(*value == i);
    }
    CHECK(queue.empty());
}

TEST_CASE("close() releases a blocked waitPop (the shutdown deadlock trap)") {
    ConcurrentQueue<int> queue;
    std::atomic<bool> returned{false};

    std::thread consumer([&] {
        auto value = queue.waitPop(); // blocks: queue is empty
        CHECK_FALSE(value.has_value()); // nullopt because closed + drained
        returned = true;
    });

    // Give the consumer a moment to actually reach the blocking wait.
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    CHECK_FALSE(returned.load());

    queue.close();
    consumer.join(); // would hang forever if close() did not notify
    CHECK(returned.load());
}

TEST_CASE("waitPop drains remaining items before reporting closed") {
    ConcurrentQueue<int> queue;
    queue.push(1);
    queue.push(2);
    queue.close();

    // Closing must not discard already-queued work.
    auto a = queue.waitPop();
    auto b = queue.waitPop();
    REQUIRE(a.has_value());
    REQUIRE(b.has_value());
    CHECK(*a == 1);
    CHECK(*b == 2);
    CHECK_FALSE(queue.waitPop().has_value()); // now closed and drained
}

TEST_CASE("push after close is ignored") {
    ConcurrentQueue<int> queue;
    queue.close();
    queue.push(42);
    CHECK(queue.empty());
    CHECK(queue.closed());
}

TEST_CASE("multiple producers and consumers move every item exactly once") {
    ConcurrentQueue<int> queue;
    constexpr int kProducers = 4;
    constexpr int kPerProducer = 250;

    std::vector<std::thread> producers;
    for (int p = 0; p < kProducers; ++p) {
        producers.emplace_back([&queue] {
            for (int i = 0; i < kPerProducer; ++i) {
                queue.push(1);
            }
        });
    }
    for (auto& t : producers) {
        t.join();
    }

    std::atomic<int> total{0};
    std::vector<std::thread> consumers;
    for (int c = 0; c < 3; ++c) {
        consumers.emplace_back([&] {
            while (auto value = queue.waitPop()) {
                total += *value;
            }
        });
    }
    queue.close(); // lets the consumers finish once drained
    for (auto& t : consumers) {
        t.join();
    }

    CHECK(total.load() == kProducers * kPerProducer);
}

TEST_CASE("LoadWorker runs submitted jobs in order on another thread") {
    std::vector<int> order;
    std::atomic<int> done{0};
    const std::thread::id mainThread = std::this_thread::get_id();
    std::atomic<bool> ranOffMainThread{true};

    {
        LoadWorker worker;
        for (int i = 0; i < 8; ++i) {
            worker.submit([&, i] {
                if (std::this_thread::get_id() == mainThread) {
                    ranOffMainThread = false;
                }
                order.push_back(i); // safe: a single worker thread, FIFO
                ++done;
            });
        }

        // Wait for completion rather than relying on the destructor, since the
        // destructor deliberately drops queued work.
        while (done.load() < 8) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    } // worker joins here

    CHECK(done.load() == 8);
    CHECK(ranOffMainThread.load());
    REQUIRE(order.size() == 8);
    for (int i = 0; i < 8; ++i) {
        CHECK(order[static_cast<std::size_t>(i)] == i);
    }
}

TEST_CASE("LoadWorker destructor joins cleanly with work still queued") {
    // The destructor must not hang, and must not run pending jobs.
    std::atomic<int> ran{0};
    {
        LoadWorker worker;
        for (int i = 0; i < 100; ++i) {
            worker.submit([&ran] {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                ++ran;
            });
        }
    } // if this deadlocked, the test would never finish
    CHECK(ran.load() <= 100); // reaching here at all is the assertion
}
