#pragma once

#include "base/optional.h"
#include "base/traits.h"

namespace base {

struct OffsetAllocator;

struct OffsetAlloc {
    [[nodiscard]] constexpr u32 offset() const noexcept { return offset_; }

    friend constexpr bool operator==(const OffsetAlloc &, const OffsetAlloc &) noexcept = default;

private:
    friend struct OffsetAllocator;
    friend class Optional<OffsetAlloc>;

    static constexpr u32 k_invalid_metadata = 0xffffffffu;

    constexpr OffsetAlloc() noexcept = default;

    constexpr OffsetAlloc(u32 offset, u32 metadata) noexcept : offset_(offset), metadata_(metadata) {}

    [[nodiscard]] constexpr bool is_niche_empty() const noexcept { return metadata_ == k_invalid_metadata; }

    u32 offset_ = k_invalid_metadata;
    u32 metadata_ = k_invalid_metadata;
};

// Niche-optimized Optional<OffsetAlloc> reusing metadata_ == k_invalid_metadata (sizeof == 8).
template <>
class Optional<OffsetAlloc> {
    template <class U>
    friend class Optional;

public:
    using value_type = OffsetAlloc;

    constexpr Optional() noexcept = default;

    constexpr Optional(NullOptT) noexcept {}

    constexpr Optional(const Optional &) noexcept = default;
    constexpr Optional(Optional &&) noexcept = default;
    constexpr Optional &operator=(const Optional &) noexcept = default;
    constexpr Optional &operator=(Optional &&) noexcept = default;
    constexpr ~Optional() noexcept = default;

    constexpr Optional(const OffsetAlloc &val) noexcept : val_(val) {}

    constexpr explicit Optional(InPlaceT, const OffsetAlloc &val) noexcept : val_(val) {}

    constexpr Optional &operator=(NullOptT) noexcept {
        reset();
        return *this;
    }

    constexpr Optional &operator=(const OffsetAlloc &val) noexcept {
        val_ = val;
        return *this;
    }

    [[nodiscard]] constexpr bool has_value() const noexcept { return !val_.is_niche_empty(); }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return has_value(); }

    [[nodiscard]] constexpr OffsetAlloc *operator->() noexcept {
        detail::debug_assert(has_value());
        return base::addressof(val_);
    }

    [[nodiscard]] constexpr const OffsetAlloc *operator->() const noexcept {
        detail::debug_assert(has_value());
        return base::addressof(val_);
    }

    [[nodiscard]] constexpr OffsetAlloc &operator*() & noexcept {
        detail::debug_assert(has_value());
        return val_;
    }

    [[nodiscard]] constexpr const OffsetAlloc &operator*() const & noexcept {
        detail::debug_assert(has_value());
        return val_;
    }

    [[nodiscard]] constexpr OffsetAlloc &&operator*() && noexcept {
        detail::debug_assert(has_value());
        return base::move(val_);
    }

    [[nodiscard]] constexpr const OffsetAlloc &&operator*() const && noexcept {
        detail::debug_assert(has_value());
        return base::move(val_);
    }

    [[nodiscard]] constexpr OffsetAlloc &value() & noexcept {
        if (!has_value()) __builtin_trap();
        return val_;
    }

    [[nodiscard]] constexpr const OffsetAlloc &value() const & noexcept {
        if (!has_value()) __builtin_trap();
        return val_;
    }

    [[nodiscard]] constexpr OffsetAlloc &&value() && noexcept {
        if (!has_value()) __builtin_trap();
        return base::move(val_);
    }

    [[nodiscard]] constexpr const OffsetAlloc &&value() const && noexcept {
        if (!has_value()) __builtin_trap();
        return base::move(val_);
    }

    template <class U>
        requires(is_convertible_v<U &&, OffsetAlloc>)
    [[nodiscard]] constexpr OffsetAlloc value_or(U &&default_val) const
        noexcept(noexcept(static_cast<OffsetAlloc>(base::forward<U>(default_val)))) {
        return has_value() ? val_ : static_cast<OffsetAlloc>(base::forward<U>(default_val));
    }

    template <class F>
        requires(Invocable<F> && is_convertible_v<invoke_result_t<F>, OffsetAlloc>)
    [[nodiscard]] constexpr OffsetAlloc value_or_else(F &&f) const {
        return has_value() ? val_ : static_cast<OffsetAlloc>(base::invoke(base::forward<F>(f)));
    }

    [[nodiscard]] constexpr Optional take() noexcept {
        Optional out = *this;
        reset();
        return out;
    }

    constexpr OffsetAlloc &emplace(const OffsetAlloc &val) noexcept {
        val_ = val;
        return val_;
    }

    constexpr void reset() noexcept { val_ = OffsetAlloc{}; }

    constexpr void swap(Optional &other) noexcept { base::swap(val_, other.val_); }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F, OffsetAlloc &>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a base::Optional");
        return has_value() ? base::invoke(base::forward<F>(f), val_) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F, const OffsetAlloc &>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a base::Optional");
        return has_value() ? base::invoke(base::forward<F>(f), val_) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F, OffsetAlloc &&>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a base::Optional");
        return has_value() ? base::invoke(base::forward<F>(f), base::move(val_)) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F, const OffsetAlloc &&>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a base::Optional");
        return has_value() ? base::invoke(base::forward<F>(f), base::move(val_)) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) & {
        using U = remove_cv_t<invoke_result_t<F, OffsetAlloc &>>;
        if (!has_value()) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, base::forward<F>(f), val_);
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) const & {
        using U = remove_cv_t<invoke_result_t<F, const OffsetAlloc &>>;
        if (!has_value()) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, base::forward<F>(f), val_);
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) && {
        using U = remove_cv_t<invoke_result_t<F, OffsetAlloc &&>>;
        if (!has_value()) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, base::forward<F>(f), base::move(val_));
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) const && {
        using U = remove_cv_t<invoke_result_t<F, const OffsetAlloc &&>>;
        if (!has_value()) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, base::forward<F>(f), base::move(val_));
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] constexpr Optional or_else(F &&f) const {
        static_assert(SameAs<remove_cvref_t<invoke_result_t<F>>, Optional>,
                      "Optional::or_else callback must return the same Optional type");
        return has_value() ? *this : base::invoke(base::forward<F>(f));
    }

private:
    template <class F, class Arg>
    constexpr explicit Optional(detail::OptionalTransformTag, F &&f, Arg &&arg)
        : val_(base::invoke(base::forward<F>(f), base::forward<Arg>(arg))) {}

    OffsetAlloc val_{};
};

static_assert(sizeof(Optional<OffsetAlloc>) == sizeof(OffsetAlloc), "Optional<OffsetAlloc> must be niche-optimized to 8 bytes");
static_assert(is_trivially_copyable_v<Optional<OffsetAlloc>>, "Optional<OffsetAlloc> must be trivially copyable");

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
    static constexpr u32 k_unused = OffsetAlloc::k_invalid_metadata;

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
