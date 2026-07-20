#pragma once

#include "lumina/core/concurrent_queue.hpp"

#include <cstddef>
#include <functional>

namespace lumina::rhi {
class IDevice;
}

namespace lumina::assets {

/// The hand-off from worker threads back to the main thread.
///
/// A worker decodes an asset into plain CPU memory, then pushes a task here.
/// The main thread — the only thread allowed to touch the GL context — runs
/// those tasks to create the actual GPU resources. This queue is therefore the
/// single point where "decoded data" becomes "GPU resource".
///
/// Tasks are type-erased closures rather than a variant of payload structs:
/// each closure already captures its decoded data and its destination handle,
/// so adding a new asset kind needs no change here.
class UploadQueue {
public:
    /// Runs on the MAIN thread, with the device available.
    using Task = std::function<void(rhi::IDevice&)>;

    /// Called from a worker thread. Never blocks.
    void push(Task task);

    /// Run pending tasks until `budgetMs` of wall-clock time is spent, then
    /// leave the rest for the next frame.
    ///
    /// The budget matters: if fifty textures finish decoding in the same frame,
    /// uploading them all at once just trades an I/O stall for a GPU stall and
    /// a visible hitch. At least one task always runs, so progress is
    /// guaranteed even with a tiny budget.
    ///
    /// Returns how many tasks ran.
    std::size_t drain(rhi::IDevice& device, double budgetMs);

    std::size_t pending() const { return tasks_.size(); }

    /// Wake anything blocked and refuse further pushes (shutdown).
    void close() { tasks_.close(); }

private:
    core::ConcurrentQueue<Task> tasks_;
};

} // namespace lumina::assets
