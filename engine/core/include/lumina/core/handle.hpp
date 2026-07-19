#pragma once

#include <cstdint>
#include <functional>

namespace lumina::core {

/// A generational handle into a SlotMap<T>.
///
/// Handles are how *every* GPU/engine resource is referenced in Lumina (see
/// docs/architecture.md). A handle is a plain value: {index, generation}.
///
///  - `index`      selects a slot in the owning SlotMap's storage.
///  - `generation` is bumped every time that slot is reused. A handle whose
///    generation no longer matches the slot's is *stale* — it refers to a
///    resource that has since been freed. SlotMap::get() detects this and
///    returns nullptr instead of handing back the new occupant. That turns
///    use-after-free from undefined behaviour into a checkable nullptr.
///
/// The phantom type parameter `T` makes handles type-safe: a Handle<Buffer>
/// will not silently convert to a Handle<Texture>, even though both are just
/// two integers at runtime. `T` is never stored — it only tags the type.
template <typename T> struct Handle {
    using IndexType      = std::uint32_t;
    using GenerationType = std::uint32_t;

    static constexpr IndexType kInvalidIndex = ~IndexType{0};

    IndexType      index      = kInvalidIndex;
    GenerationType generation = 0;

    /// The canonical "refers to nothing" handle.
    static constexpr Handle invalid() { return Handle{}; }

    /// True unless this handle is the invalid sentinel. (It says nothing about
    /// whether the referenced slot is still alive — only SlotMap::get() can.)
    constexpr bool isValid() const { return index != kInvalidIndex; }

    constexpr explicit operator bool() const { return isValid(); }

    friend constexpr bool operator==(const Handle &a, const Handle &b) {
        return a.index == b.index && a.generation == b.generation;
    }
    friend constexpr bool operator!=(const Handle &a, const Handle &b) {
        return !(a == b);
    }
};

} // namespace lumina::core

/// Hash support so handles can key unordered containers (e.g. resource caches).
template <typename T> struct std::hash<lumina::core::Handle<T>> {
    std::size_t operator()(const lumina::core::Handle<T> &h) const noexcept {
        // Pack the two 32-bit fields into the 64-bit hash space.
        return (static_cast<std::size_t>(h.generation) << 32) ^ h.index;
    }
};
