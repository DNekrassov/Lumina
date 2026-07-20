#pragma once

#include "lumina/core/concurrent_queue.hpp"

#include <functional>
#include <thread>

namespace lumina::core {

/// A single background thread that runs queued jobs in submission order.
///
/// Deliberately NOT a general job system (the architecture defers that): asset
/// loading is the only workload, one thread is enough to keep file I/O and
/// decoding off the frame loop, and FIFO-on-one-thread is trivially reasonable
/// about — no work stealing, no priorities, no scheduling surprises. A real
/// scheduler is much better designed against two or three real workloads than
/// invented up front.
///
/// **Threading contract for jobs:** a job runs on the worker thread, so it must
/// touch only CPU-side data it owns. It must never call into the RHI/device,
/// never touch a SlotMap, and never make a `gl*` call — the GL context belongs
/// to the main thread. Jobs communicate results back by pushing to a queue the
/// main thread drains.
class LoadWorker {
public:
    /// Starts the worker thread immediately.
    LoadWorker();

    /// Closes the queue and joins the thread. Jobs still queued when the
    /// destructor runs are dropped, not executed — shutdown does not block on
    /// a backlog.
    ~LoadWorker();

    LoadWorker(const LoadWorker&) = delete;
    LoadWorker& operator=(const LoadWorker&) = delete;

    /// Queue a job. Returns immediately; the caller never blocks.
    void submit(std::function<void()> job);

    /// Number of jobs still waiting to start.
    std::size_t pending() const { return jobs_.size(); }

private:
    ConcurrentQueue<std::function<void()>> jobs_;
    std::thread thread_;
};

} // namespace lumina::core
