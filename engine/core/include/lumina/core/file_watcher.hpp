#pragma once

#include <chrono>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace lumina::core {

/// Watches files for modification by polling their last-write timestamps.
///
/// Polling rather than inotify/FSEvents: it is portable, needs no platform code
/// or dependencies, and a handful of stat() calls at a throttled interval is
/// nothing beside a frame of rendering. An event-based watcher only earns its
/// keep when watching thousands of files.
///
/// This lives in `core` rather than `assets` (where the architecture files
/// hot-reload) for a layering reason: the thing that owns the shader pipeline is
/// the ForwardRenderer at layer 3, and layer 3 cannot depend on assets at layer
/// 5. A dependency-free utility at layer 0 is usable from anywhere; the *policy*
/// of what to do on a change stays with whoever owns the resource.
class FileWatcher {
public:
    /// `interval` throttles how often poll() actually touches the filesystem.
    explicit FileWatcher(std::chrono::milliseconds interval =
                             std::chrono::milliseconds(250));

    /// Start watching a path. Missing files are tolerated — they are simply
    /// reported as changed once they appear, which is what you want for a file
    /// that has not been created yet.
    void watch(const std::filesystem::path& path);

    void unwatch(const std::filesystem::path& path);
    void clear();

    /// Paths modified since the previous poll. Returns empty without touching
    /// the filesystem if called again inside the throttle interval.
    ///
    /// The first poll after watch() reports nothing: the initial timestamp is
    /// recorded at watch() time, so only genuine later edits register.
    std::vector<std::filesystem::path> poll();

    std::size_t watchedCount() const { return entries_.size(); }

private:
    using Clock = std::chrono::steady_clock;
    using FileTime = std::filesystem::file_time_type;

    /// Last-write time, or FileTime::min() when the file does not exist.
    static FileTime timestampOf(const std::filesystem::path& path);

    struct Entry {
        std::filesystem::path path;
        FileTime lastWrite;
    };

    std::chrono::milliseconds interval_;
    Clock::time_point lastPoll_;
    // Keyed by the path string so lookups do not rehash a path object.
    std::unordered_map<std::string, Entry> entries_;
};

} // namespace lumina::core
