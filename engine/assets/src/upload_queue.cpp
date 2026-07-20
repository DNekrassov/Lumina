#include "lumina/assets/upload_queue.hpp"

#include <chrono>

namespace lumina::assets {

void UploadQueue::push(Task task) { tasks_.push(std::move(task)); }

std::size_t UploadQueue::drain(rhi::IDevice& device, double budgetMs) {
    using clock = std::chrono::steady_clock;
    const auto start = clock::now();

    std::size_t ran = 0;
    while (auto task = tasks_.tryPop()) { // tryPop: never block the frame
        (*task)(device);
        ++ran;

        const double elapsedMs =
            std::chrono::duration<double, std::milli>(clock::now() - start)
                .count();
        // Checked AFTER running one task, so a small budget still makes
        // progress instead of starving the queue forever.
        if (elapsedMs >= budgetMs) {
            break;
        }
    }
    return ran;
}

} // namespace lumina::assets
