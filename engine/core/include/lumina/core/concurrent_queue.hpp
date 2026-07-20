#pragma once

#include <condition_variable>
#include <mutex>
#include <optional>
#include <queue>
#include <utility>

namespace lumina::core {

/// A blocking multi-producer / multi-consumer queue.
///
/// This is the engine's first piece of concurrency, and it exists for exactly
/// one reason: the OpenGL context is thread-affine, so heavy CPU work (decoding
/// images, parsing glTF) must happen off the main thread while every `gl*` call
/// stays on it. This queue is the hand-off in both directions — work going out
/// to a worker, finished CPU payloads coming back.
///
/// Deliberately a plain mutex + condition_variable rather than a lock-free
/// structure: the traffic here is a handful of items per second, so contention
/// is irrelevant and clarity wins. (A lock-free queue would be a reasonable
/// exercise later; it would not be a reasonable *default*.)
template <typename T> class ConcurrentQueue {
public:
    ConcurrentQueue() = default;

    ConcurrentQueue(const ConcurrentQueue&) = delete;
    ConcurrentQueue& operator=(const ConcurrentQueue&) = delete;

    /// Enqueue an item and wake one waiter. No-op once closed.
    void push(T value) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (closed_) {
                return;
            }
            queue_.push(std::move(value));
        }
        // Notify outside the lock so the woken thread does not immediately
        // block on a mutex we still hold.
        condition_.notify_one();
    }

    /// Block until an item is available or the queue is closed.
    /// Returns nullopt only when closed AND drained — which is what lets a
    /// worker loop terminate instead of waiting forever at shutdown.
    std::optional<T> waitPop() {
        std::unique_lock<std::mutex> lock(mutex_);
        condition_.wait(lock, [this] { return !queue_.empty() || closed_; });
        if (queue_.empty()) {
            return std::nullopt; // closed and drained
        }
        T value = std::move(queue_.front());
        queue_.pop();
        return value;
    }

    /// Take an item if one is immediately available; never blocks. This is what
    /// the main thread uses to drain finished work without stalling a frame.
    std::optional<T> tryPop() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (queue_.empty()) {
            return std::nullopt;
        }
        T value = std::move(queue_.front());
        queue_.pop();
        return value;
    }

    /// Wake every waiter and refuse further pushes. Without this, a worker
    /// blocked in waitPop() at shutdown would never return and its thread could
    /// never be joined — the classic producer/consumer shutdown deadlock.
    void close() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            closed_ = true;
        }
        condition_.notify_all();
    }

    bool closed() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return closed_;
    }

    std::size_t size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return queue_.size();
    }

    bool empty() const { return size() == 0; }

private:
    mutable std::mutex mutex_;
    std::condition_variable condition_;
    std::queue<T> queue_;
    bool closed_ = false;
};

} // namespace lumina::core
