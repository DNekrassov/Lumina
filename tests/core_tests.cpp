#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "lumina/core/file_watcher.hpp"
#include "lumina/core/handle.hpp"
#include "lumina/core/slot_map.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

using namespace lumina::core;

namespace {
// A phantom tag type so these handles are Handle<Resource>, not raw ints.
struct Resource {};
} // namespace

TEST_CASE("Handle default is invalid and comparable") {
    Handle<Resource> h; // default-constructed
    CHECK_FALSE(h.isValid());
    CHECK(h == Handle<Resource>::invalid());
    CHECK_FALSE(static_cast<bool>(h));
}

TEST_CASE("SlotMap insert/get round-trips a value") {
    SlotMap<std::string> map;
    CHECK(map.empty());

    auto h = map.insert("hello");
    CHECK(map.size() == 1);
    REQUIRE(map.get(h) != nullptr);
    CHECK(*map.get(h) == "hello");
    CHECK(map.contains(h));
}

TEST_CASE("Erased handle no longer resolves") {
    SlotMap<int> map;
    auto         h = map.insert(42);
    CHECK(map.erase(h));
    CHECK(map.get(h) == nullptr); // stale generation -> null
    CHECK_FALSE(map.contains(h));
    CHECK_FALSE(map.erase(h)); // double-erase is a no-op
    CHECK(map.empty());
}

TEST_CASE("Reused slot does not resolve the old handle (use-after-free)") {
    SlotMap<int> map;
    auto         first = map.insert(1);
    REQUIRE(map.erase(first));

    // Reuse recycles the same index but bumps the generation.
    auto second = map.insert(2);
    CHECK(second.index == first.index);
    CHECK(second.generation != first.generation);

    // The crux: the OLD handle must not silently resolve to the NEW value.
    CHECK(map.get(first) == nullptr);
    REQUIRE(map.get(second) != nullptr);
    CHECK(*map.get(second) == 2);
}

TEST_CASE("Out-of-range and invalid handles resolve to null") {
    SlotMap<int> map;
    CHECK(map.get(Handle<int>::invalid()) == nullptr);
    Handle<int> bogus{999, 0};
    CHECK(map.get(bogus) == nullptr);
}

TEST_CASE("clear() empties the map and staleness holds across it") {
    SlotMap<int> map;
    auto         a = map.insert(10);
    auto         b = map.insert(20);
    CHECK(map.size() == 2);

    map.clear();
    CHECK(map.empty());
    CHECK(map.get(a) == nullptr);
    CHECK(map.get(b) == nullptr);
}

TEST_CASE("forEach visits only live values, skipping erased slots") {
    SlotMap<int> map;
    auto         a = map.insert(1);
    map.insert(2);
    auto         c = map.insert(3);
    REQUIRE(map.erase(a)); // punch a hole at the front
    REQUIRE(map.erase(c)); // and one at the back

    int count = 0;
    int sum = 0;
    map.forEach([&](int v) {
        ++count;
        sum += v;
    });
    CHECK(count == 1); // only value 2 survives
    CHECK(sum == 2);

    // const overload compiles and sees the same live set.
    const auto& cmap = map;
    int ccount = 0;
    cmap.forEach([&](const int&) { ++ccount; });
    CHECK(ccount == 1);
}

// ------------------------------------------------------------ FileWatcher ---
// Timestamps are set explicitly rather than sleeping between writes: two quick
// writes can land on the same mtime depending on filesystem resolution, which
// would make these tests flaky.

namespace {

/// Scoped temp directory so the tests leave nothing behind.
struct TempDir {
    std::filesystem::path path;

    TempDir() {
        path = std::filesystem::temp_directory_path() /
               ("lumina_fw_" + std::to_string(
                                   std::chrono::steady_clock::now()
                                       .time_since_epoch()
                                       .count()));
        std::filesystem::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

void writeFile(const std::filesystem::path& p, const char* text) {
    std::ofstream out(p);
    out << text;
}

/// Push a file's mtime forward so a change is unambiguous.
void bumpTimestamp(const std::filesystem::path& p) {
    const auto now = std::filesystem::last_write_time(p);
    std::filesystem::last_write_time(p, now + std::chrono::seconds(2));
}

} // namespace

TEST_CASE("FileWatcher reports nothing until a watched file actually changes") {
    TempDir dir;
    const auto file = dir.path / "shader.frag";
    writeFile(file, "void main() {}");

    // Zero interval: never throttled, so each poll really hits the filesystem.
    FileWatcher watcher{std::chrono::milliseconds(0)};
    watcher.watch(file);
    CHECK(watcher.watchedCount() == 1);

    // The baseline is taken at watch() time, so an immediate poll is quiet.
    CHECK(watcher.poll().empty());

    bumpTimestamp(file);
    const auto changed = watcher.poll();
    REQUIRE(changed.size() == 1);
    CHECK(changed[0] == file);

    // The new timestamp is now the baseline — the same edit is not re-reported.
    CHECK(watcher.poll().empty());
}

TEST_CASE("FileWatcher tolerates a missing file and notices its creation") {
    TempDir dir;
    const auto file = dir.path / "not_yet.frag";

    FileWatcher watcher{std::chrono::milliseconds(0)};
    watcher.watch(file); // must not throw
    CHECK(watcher.poll().empty());

    writeFile(file, "// now it exists");
    const auto changed = watcher.poll();
    REQUIRE(changed.size() == 1);
    CHECK(changed[0] == file);
}

TEST_CASE("FileWatcher throttles filesystem access") {
    TempDir dir;
    const auto file = dir.path / "a.frag";
    writeFile(file, "x");

    // A long interval means the second poll is skipped entirely.
    FileWatcher watcher{std::chrono::hours(1)};
    watcher.watch(file);
    bumpTimestamp(file);
    CHECK(watcher.poll().empty()); // throttled, despite a real change
}

TEST_CASE("FileWatcher watches several files and can stop watching") {
    TempDir dir;
    const auto a = dir.path / "a.frag";
    const auto b = dir.path / "b.vert";
    writeFile(a, "a");
    writeFile(b, "b");

    FileWatcher watcher{std::chrono::milliseconds(0)};
    watcher.watch(a);
    watcher.watch(b);
    CHECK(watcher.watchedCount() == 2);

    bumpTimestamp(a);
    bumpTimestamp(b);
    CHECK(watcher.poll().size() == 2);

    watcher.unwatch(b);
    CHECK(watcher.watchedCount() == 1);
    bumpTimestamp(a);
    bumpTimestamp(b);
    const auto changed = watcher.poll();
    REQUIRE(changed.size() == 1);
    CHECK(changed[0] == a); // b is no longer watched

    watcher.clear();
    CHECK(watcher.watchedCount() == 0);
}
