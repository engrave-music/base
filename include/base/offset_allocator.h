#pragma once

#include "base/optional.h"
#include "base/traits.h"

namespace base {

struct OffsetAllocator;

struct OffsetAlloc {
    constexpr OffsetAlloc() noexcept = default;

    [[nodiscard]] constexpr u32 offset() const noexcept { return offset_; }

    friend constexpr bool operator==(const OffsetAlloc &, const OffsetAlloc &) noexcept = default;

private:
    friend struct OffsetAllocator;

    constexpr OffsetAlloc(u32 offset, u32 metadata) noexcept : offset_(offset), metadata_(metadata) {}

    u32 offset_ = 0xffffffffu;
    u32 metadata_ = 0xffffffffu;
};

struct OffsetAllocReport {
    u32 total_free_space = 0;
    u32 largest_free_region = 0;
};

struct OffsetAllocFullReport {
    struct Region {
        u32 size = 0;
        u32 count = 0;
    };

    Region free_regions[256]{};
};

// O(1) two-level segregated float-bin suballocator (32 exponent top bins x 8 linear leaf bins).
// Capacities above k_max_size are clamped to k_max_size (the largest size exactly representable
// by the 256 float bins without rounding into an unreachable bin). When the node pool is full
// (free_count_ == 0) on a split, allocate() hands out the entire unsplit block so max_allocs
// simultaneous live allocations remain possible and allocation_size() + total_free_space == capacity().
struct OffsetAllocator {
    static constexpr u32 k_max_size = 0xf0000000u;

    OffsetAllocator() noexcept = default;
    explicit OffsetAllocator(u32 size, u32 max_allocs = 128u * 1024u) noexcept;

    OffsetAllocator(const OffsetAllocator &) = delete;
    OffsetAllocator &operator=(const OffsetAllocator &) = delete;

    OffsetAllocator(OffsetAllocator &&other) noexcept;
    OffsetAllocator &operator=(OffsetAllocator &&other) noexcept;

    ~OffsetAllocator() noexcept;

    void reset() noexcept;

    [[nodiscard]] Optional<OffsetAlloc> allocate(u32 size) noexcept;
    void free(OffsetAlloc alloc) noexcept;

    [[nodiscard]] u32 allocation_size(OffsetAlloc alloc) const noexcept;
    [[nodiscard]] OffsetAllocReport storage_report() const noexcept;
    [[nodiscard]] OffsetAllocFullReport storage_report_full() const noexcept;

    [[nodiscard]] constexpr u32 capacity() const noexcept { return size_; }

    [[nodiscard]] constexpr u32 max_allocs() const noexcept { return max_allocs_; }

private:
    struct Node;

    static constexpr u32 k_num_top_bins = 32;
    static constexpr u32 k_bins_per_leaf = 8;
    static constexpr u32 k_top_bins_index_shift = 3;
    static constexpr u32 k_leaf_bins_index_mask = 0x7u;
    static constexpr u32 k_num_leaf_bins = k_num_top_bins * k_bins_per_leaf;
    static constexpr u32 k_unused = 0xffffffffu;

    u32 insert_node_into_bin(u32 size, u32 data_offset) noexcept;
    void remove_node_from_bin(u32 node_index) noexcept;
    void release_storage() noexcept;

    u32 size_ = 0;
    u32 max_allocs_ = 0;
    u32 free_storage_ = 0;
    u32 used_bins_top_ = 0;
    u32 free_count_ = 0;
    u8 used_bins_[k_num_top_bins]{};
    u32 bin_indices_[k_num_leaf_bins]{};
    Node *nodes_ = nullptr;
    u32 *free_nodes_ = nullptr;
};

template <>
struct IsTriviallyRelocatable<OffsetAllocator> : true_type {};

} // namespace base
