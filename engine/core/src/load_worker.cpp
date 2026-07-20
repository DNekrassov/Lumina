#include "lumina/core/load_worker.hpp"

#include "lumina/core/log.hpp"

namespace lumina::core {

LoadWorker::LoadWorker() {
    thread_ = std::thread([this] {
        // waitPop returns nullopt only once the queue is closed AND drained,
        // which is exactly the loop's termination condition.
        while (auto job = jobs_.waitPop()) {
            (*job)();
        }
    });
    LUM_LOG_INFO("load worker started");
}

LoadWorker::~LoadWorker() {
    // Order matters: close() first so a thread blocked in waitPop() wakes up
    // and returns nullopt, otherwise join() would wait forever.
    jobs_.close();
    if (thread_.joinable()) {
        thread_.join();
    }
    LUM_LOG_INFO("load worker stopped");
}

void LoadWorker::submit(std::function<void()> job) {
    jobs_.push(std::move(job));
}

} // namespace lumina::core
