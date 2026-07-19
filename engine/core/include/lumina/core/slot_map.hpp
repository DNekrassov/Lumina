#pragma once

#include "lumina/core/handle.hpp"

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace lumina::core {

/// A generational slot-map: the owning container behind Handle<T>.
///
/// Storage is a flat vector of slots. Each slot carries the value (when
/// occupied) plus a monotonically increasing *generation* counter. Freed slot
/// indices are recycled through a free list so the vector stays compact and
/// indices stay small and stable.
///
/// The generation is the safety mechanism: erasing a value bumps its slot's
/// generation, so every handle that still points at the old value now has a
/// mismatched generation and get() returns nullptr. A later insert may reuse
/// the same index, but with the new generation — so a stale handle can never
/// silently resolve to a *different* resource that happens to reuse the slot.
///
/// Complexity: insert/get/erase are O(1) (amortised for insert). Values keep a
/// stable index for their lifetime, but are NOT contiguous across erases —
/// this is a reference/lookup structure, not a hot iteration array. Data that
/// needs tight iteration (vertices, instances) lives in its own packed buffers.
template <typename T> class SlotMap {
  public:
    using HandleType     = Handle<T>;
    using IndexType      = typename HandleType::IndexType;
    using GenerationType = typename HandleType::GenerationType;

    /// Insert a value, returning a handle that resolves to it until erased.
    HandleType insert(T value) {
        if (!freeList_.empty()) {
            const IndexType index = freeList_.back();
            freeList_.pop_back();
            Slot &slot = slots_[index];
            slot.value.emplace(std::move(value));
            ++size_;
            return HandleType{index, slot.generation};
        }

        const auto index = static_cast<IndexType>(slots_.size());
        slots_.push_back(Slot{std::optional<T>(std::move(value)), 0});
        ++size_;
        return HandleType{index, 0};
    }

    /// Resolve a handle to its value, or nullptr if the handle is invalid,
    /// out of range, or stale (its slot was erased and/or reused).
    T *get(HandleType handle) {
        Slot *slot = slotFor(handle);
        return slot ? &*slot->value : nullptr;
    }
    const T *get(HandleType handle) const {
        const Slot *slot = slotFor(handle);
        return slot ? &*slot->value : nullptr;
    }

    /// True if the handle currently resolves to a live value.
    bool contains(HandleType handle) const {
        return slotFor(handle) != nullptr;
    }

    /// Erase the value a handle points at. Returns false if the handle no
    /// longer resolves (double-erase / stale handle) — a no-op in that case.
    bool erase(HandleType handle) {
        Slot *slot = slotFor(handle);
        if (!slot) {
            return false;
        }
        slot->value.reset();
        // Bump the generation so every outstanding handle to this slot goes
        // stale. Wraps after 2^32 reuses of one slot; acceptable at this scope.
        ++slot->generation;
        freeList_.push_back(handle.index);
        --size_;
        return true;
    }

    std::size_t size() const { return size_; }
    bool        empty() const { return size_ == 0; }

    /// Drop all values. Bumps generations so existing handles become stale,
    /// preserving the use-after-free guarantee across a clear.
    void clear() {
        for (IndexType i = 0; i < slots_.size(); ++i) {
            if (slots_[i].value) {
                slots_[i].value.reset();
                ++slots_[i].generation;
                freeList_.push_back(i);
            }
        }
        size_ = 0;
    }

    /// Invoke `fn` on every live value (skips erased/free slots). Order is
    /// storage order, not insertion order. Handy for bulk teardown — e.g. the
    /// GL backend sweeps its resource maps in its destructor to release any GPU
    /// objects a caller forgot to destroy.
    template <class F> void forEach(F&& fn) {
        for (Slot& slot : slots_) {
            if (slot.value) {
                fn(*slot.value);
            }
        }
    }
    template <class F> void forEach(F&& fn) const {
        for (const Slot& slot : slots_) {
            if (slot.value) {
                fn(*slot.value);
            }
        }
    }

  private:
    struct Slot {
        std::optional<T> value;
        GenerationType   generation = 0;
    };

    /// Shared validation: returns the slot iff the handle resolves to a live
    /// value with a matching generation, else nullptr.
    Slot *slotFor(HandleType handle) {
        if (!handle.isValid() || handle.index >= slots_.size()) {
            return nullptr;
        }
        Slot &slot = slots_[handle.index];
        if (!slot.value || slot.generation != handle.generation) {
            return nullptr;
        }
        return &slot;
    }
    const Slot *slotFor(HandleType handle) const {
        if (!handle.isValid() || handle.index >= slots_.size()) {
            return nullptr;
        }
        const Slot &slot = slots_[handle.index];
        if (!slot.value || slot.generation != handle.generation) {
            return nullptr;
        }
        return &slot;
    }

    std::vector<Slot>      slots_;
    std::vector<IndexType> freeList_;
    std::size_t            size_ = 0;
};

} // namespace lumina::core
