#include "lumina/core/file_watcher.hpp"

namespace lumina::core {

FileWatcher::FileWatcher(std::chrono::milliseconds interval)
    : interval_(interval), lastPoll_(Clock::now()) {}

std::filesystem::file_time_type
FileWatcher::timestampOf(const std::filesystem::path& path) {
    std::error_code ec;
    const auto time = std::filesystem::last_write_time(path, ec);
    // A missing file gets the minimum timestamp rather than throwing, so it
    // registers as "changed" the moment it is created.
    return ec ? FileTime::min() : time;
}

void FileWatcher::watch(const std::filesystem::path& path) {
    entries_.insert_or_assign(path.string(), Entry{path, timestampOf(path)});
}

void FileWatcher::unwatch(const std::filesystem::path& path) {
    entries_.erase(path.string());
}

void FileWatcher::clear() { entries_.clear(); }

std::vector<std::filesystem::path> FileWatcher::poll() {
    const auto now = Clock::now();
    if (now - lastPoll_ < interval_) {
        return {}; // throttled: no filesystem access at all
    }
    lastPoll_ = now;

    std::vector<std::filesystem::path> changed;
    for (auto& [key, entry] : entries_) {
        const FileTime current = timestampOf(entry.path);
        if (current != entry.lastWrite) {
            entry.lastWrite = current;
            changed.push_back(entry.path);
        }
    }
    return changed;
}

} // namespace lumina::core
