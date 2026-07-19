#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "lumina/core/handle.hpp"
#include "lumina/core/slot_map.hpp"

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
