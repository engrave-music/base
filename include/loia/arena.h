#pragma once

#include "loia/alloc.h"
#include "loia/span.h"
#include "loia/str_view.h"
#include "loia/traits.h"
#include "loia/utility.h"

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
extern "C" void __asan_poison_memory_region(void const volatile *addr, loia::usize size);
extern "C" void __asan_unpoison_memory_region(void const volatile *addr, loia::usize size);
#endif
#elif defined(__SANITIZE_ADDRESS__)
extern "C" void __asan_poison_memory_region(void const volatile *addr, loia::usize size);
extern "C" void __asan_unpoison_memory_region(void const volatile *addr, loia::usize size);
#endif

namespace loia {

namespace detail {

inline void arena_poison([[maybe_unused]] const void *addr, [[maybe_unused]] usize size) noexcept {
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
    if (size != 0) {
        __asan_poison_memory_region(addr, size);
    }
#endif
#elif defined(__SANITIZE_ADDRESS__)
    if (size != 0) {
        __asan_poison_memory_region(addr, size);
    }
#endif
}

inline void arena_unpoison([[maybe_unused]] const void *addr, [[maybe_unused]] usize size) noexcept {
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
    if (size != 0) {
        __asan_unpoison_memory_region(addr, size);
    }
#endif
#elif defined(__SANITIZE_ADDRESS__)
    if (size != 0) {
        __asan_unpoison_memory_region(addr, size);
    }
#endif
}

} // namespace detail

class Arena {
    struct Block {
        Block *prev = nullptr;
        usize capacity = 0;
        usize offset = 0;
        usize alloc_bytes = 0;
        bool is_dedicated = false;
    };

    struct DtorNode {
        DtorNode *prev;
        void (*dtor)(void *, usize) noexcept;
        void *obj;
        usize count;
    };

    static constexpr usize k_min_block_bytes = 256;
    static constexpr usize k_default_initial_block_bytes = 4096;
    static constexpr usize k_default_max_block_bytes = 4u * 1024u * 1024u;
    static constexpr usize k_block_align = alignof(Block) > default_align ? alignof(Block) : default_align;
    static constexpr usize k_header_size = (sizeof(Block) + k_block_align - 1) & ~(k_block_align - 1);

public:
    struct Mark {
        constexpr Mark() noexcept = default;

    private:
        friend class Arena;

        constexpr Mark(const Arena *a, u64 gen, Block *b, usize off, DtorNode *dtor, usize used) noexcept
            : arena(a), reset_gen(gen), block(b), offset(off), dtor_head(dtor), bytes_used(used) {}

        const Arena *arena = nullptr;
        u64 reset_gen = 0;
        Block *block = nullptr;
        usize offset = 0;
        DtorNode *dtor_head = nullptr;
        usize bytes_used = 0;
    };

    constexpr Arena() noexcept = default;

    explicit Arena(usize initial_block_bytes, usize max_block_bytes = k_default_max_block_bytes) noexcept
        : initial_block_bytes_(initial_block_bytes < k_min_block_bytes ? k_min_block_bytes : initial_block_bytes),
          max_block_bytes_(max_block_bytes < initial_block_bytes_ ? initial_block_bytes_ : max_block_bytes),
          next_block_bytes_(initial_block_bytes_) {}

    Arena(const Arena &) = delete;
    Arena &operator=(const Arena &) = delete;

    Arena(Arena &&other) noexcept
        : head_(loia::exchange(other.head_, nullptr)), free_blocks_(loia::exchange(other.free_blocks_, nullptr)),
          dtor_head_(loia::exchange(other.dtor_head_, nullptr)), bytes_used_(loia::exchange(other.bytes_used_, 0)),
          bytes_reserved_(loia::exchange(other.bytes_reserved_, 0)), initial_block_bytes_(other.initial_block_bytes_),
          max_block_bytes_(other.max_block_bytes_), next_block_bytes_(loia::exchange(other.next_block_bytes_, other.initial_block_bytes_)) {
        ++other.reset_gen_;
    }

    Arena &operator=(Arena &&other) noexcept {
        if (this != loia::addressof(other)) {
            release();
            head_ = loia::exchange(other.head_, nullptr);
            free_blocks_ = loia::exchange(other.free_blocks_, nullptr);
            dtor_head_ = loia::exchange(other.dtor_head_, nullptr);
            bytes_used_ = loia::exchange(other.bytes_used_, 0);
            bytes_reserved_ = loia::exchange(other.bytes_reserved_, 0);
            initial_block_bytes_ = other.initial_block_bytes_;
            max_block_bytes_ = other.max_block_bytes_;
            next_block_bytes_ = loia::exchange(other.next_block_bytes_, other.initial_block_bytes_);
            ++other.reset_gen_;
        }
        return *this;
    }

    ~Arena() noexcept { release(); }

    void swap(Arena &other) noexcept {
        loia::swap(head_, other.head_);
        loia::swap(free_blocks_, other.free_blocks_);
        loia::swap(dtor_head_, other.dtor_head_);
        loia::swap(bytes_used_, other.bytes_used_);
        loia::swap(bytes_reserved_, other.bytes_reserved_);
        loia::swap(initial_block_bytes_, other.initial_block_bytes_);
        loia::swap(max_block_bytes_, other.max_block_bytes_);
        loia::swap(next_block_bytes_, other.next_block_bytes_);
        ++reset_gen_;
        ++other.reset_gen_;
    }

    [[nodiscard]] void *try_alloc(usize bytes, usize align = default_align) noexcept [[clang::lifetimebound]] {
        if (bytes == 0 || !is_power_of_two(align)) return nullptr;

        if (head_ != nullptr) {
            if (void *ptr = try_bump(*head_, bytes, align); ptr != nullptr) {
                return ptr;
            }
        }

        const usize max_pad = align > k_block_align ? (align - k_block_align) : 0;
        if (bytes > (~usize(0)) - max_pad) return nullptr;
        const usize needed = bytes + max_pad;

        Block *blk = acquire_block(needed);
        if (blk == nullptr) return nullptr;
        blk->prev = head_;
        head_ = blk;
        void *ptr = try_bump(*blk, bytes, align);
        detail::debug_assert(ptr != nullptr);
        return ptr;
    }

    [[nodiscard]] void *alloc(usize bytes, usize align = default_align) noexcept [[clang::lifetimebound]] {
        detail::debug_assert(is_power_of_two(align));
        if (bytes == 0) return nullptr;
        void *ptr = try_alloc(bytes, align);
        if (ptr == nullptr) loia::oom_abort();
        return ptr;
    }

    [[nodiscard]] void *try_alloc_zeroed(usize bytes, usize align = default_align) noexcept [[clang::lifetimebound]] {
        void *ptr = try_alloc(bytes, align);
        if (ptr != nullptr) {
            loia::mem_set(ptr, 0, bytes);
        }
        return ptr;
    }

    [[nodiscard]] void *alloc_zeroed(usize bytes, usize align = default_align) noexcept [[clang::lifetimebound]] {
        void *ptr = alloc(bytes, align);
        if (ptr != nullptr) {
            loia::mem_set(ptr, 0, bytes);
        }
        return ptr;
    }

    template <class T, class... Args>
        requires(!is_reference_v<T> && !is_void_v<T> && !is_array_v<T> && is_constructible_v<T, Args...>)
    [[nodiscard]] T *try_make(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) [[clang::lifetimebound]] {
        if constexpr (is_trivially_destructible_v<T>) {
            void *mem = try_alloc(sizeof(T), alignof(T));
            if (mem == nullptr) return nullptr;
            return loia::construct_at(static_cast<T *>(mem), loia::forward<Args>(args)...);
        } else {
            const Mark before = mark();
            void *node_mem = try_alloc(sizeof(DtorNode), alignof(DtorNode));
            if (node_mem == nullptr) return nullptr;
            void *mem = try_alloc(sizeof(T), alignof(T));
            if (mem == nullptr) {
                rewind(before);
                return nullptr;
            }
            auto unwind = loia::make_defer([this, before]() noexcept { rewind(before); });
            T *obj = loia::construct_at(static_cast<T *>(mem), loia::forward<Args>(args)...);
            DtorNode *node =
                loia::construct_at(static_cast<DtorNode *>(node_mem), DtorNode{dtor_head_, &destroy_one<T>, static_cast<void *>(obj), 1});
            dtor_head_ = node;
            unwind.dismiss();
            return obj;
        }
    }

    template <class T, class... Args>
        requires(!is_reference_v<T> && !is_void_v<T> && !is_array_v<T> && is_constructible_v<T, Args...>)
    [[nodiscard]] T *make(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) [[clang::lifetimebound]] {
        if constexpr (is_trivially_destructible_v<T>) {
            void *mem = alloc(sizeof(T), alignof(T));
            return loia::construct_at(static_cast<T *>(mem), loia::forward<Args>(args)...);
        } else {
            const Mark before = mark();
            void *node_mem = alloc(sizeof(DtorNode), alignof(DtorNode));
            void *mem = alloc(sizeof(T), alignof(T));
            auto unwind = loia::make_defer([this, before]() noexcept { rewind(before); });
            T *obj = loia::construct_at(static_cast<T *>(mem), loia::forward<Args>(args)...);
            DtorNode *node =
                loia::construct_at(static_cast<DtorNode *>(node_mem), DtorNode{dtor_head_, &destroy_one<T>, static_cast<void *>(obj), 1});
            dtor_head_ = node;
            unwind.dismiss();
            return obj;
        }
    }

    template <class T>
        requires(!is_reference_v<T> && !is_void_v<T> && !is_array_v<T> && is_default_constructible_v<T>)
    [[nodiscard]] Span<T> alloc_array(usize count) noexcept(is_nothrow_default_constructible_v<T>) [[clang::lifetimebound]] {
        if (count == 0) return Span<T>{};
        if (count > (~usize(0)) / sizeof(T)) loia::oom_abort();

        if constexpr (is_trivially_destructible_v<T>) {
            if constexpr (is_arithmetic_v<T> || is_enum_v<T> || is_pointer_v<T> || is_null_pointer_v<T>) {
                void *mem = alloc_zeroed(count * sizeof(T), alignof(T));
                return Span<T>(static_cast<T *>(mem), count);
            } else if constexpr (is_nothrow_default_constructible_v<T>) {
                void *mem = alloc(count * sizeof(T), alignof(T));
                T *arr = static_cast<T *>(mem);
                for (usize i = 0; i < count; ++i) {
                    loia::construct_at(arr + i);
                }
                return Span<T>(arr, count);
            } else {
                const Mark before = mark();
                void *mem = alloc(count * sizeof(T), alignof(T));
                auto unwind = loia::make_defer([this, before]() noexcept { rewind(before); });
                T *arr = static_cast<T *>(mem);
                for (usize i = 0; i < count; ++i) {
                    loia::construct_at(arr + i);
                }
                unwind.dismiss();
                return Span<T>(arr, count);
            }
        } else {
            const Mark before = mark();
            void *first_node_mem = alloc(sizeof(DtorNode), alignof(DtorNode));
            auto *arr = static_cast<T *>(alloc(count * sizeof(T), alignof(T)));

            auto unwind = loia::make_defer([this, before]() noexcept { rewind(before); });
            DtorNode *run_node = nullptr;
            for (usize i = 0; i < count; ++i) {
                DtorNode *const head_before = dtor_head_;
                const u64 epoch_before = mark_epoch_;
                loia::construct_at(arr + i);
                if (run_node != nullptr && dtor_head_ == head_before && mark_epoch_ == epoch_before) {
                    ++run_node->count;
                } else {
                    void *node_mem =
                        (first_node_mem != nullptr) ? loia::exchange(first_node_mem, nullptr) : alloc(sizeof(DtorNode), alignof(DtorNode));
                    run_node = loia::construct_at(static_cast<DtorNode *>(node_mem),
                                                  DtorNode{dtor_head_, &destroy_array<T>, static_cast<void *>(arr + i), 1});
                    dtor_head_ = run_node;
                }
            }
            unwind.dismiss();
            return Span<T>(arr, count);
        }
    }

    template <class T>
        requires(!is_reference_v<T> && !is_void_v<T> && !is_array_v<T> && is_trivially_default_constructible_v<T> &&
                 is_trivially_destructible_v<T>)
    [[nodiscard]] Span<T> alloc_array_uninit(usize count) noexcept [[clang::lifetimebound]] {
        if (count == 0) return Span<T>{};
        if (count > (~usize(0)) / sizeof(T)) loia::oom_abort();
        void *mem = alloc(count * sizeof(T), alignof(T));
        return Span<T>(static_cast<T *>(mem), count);
    }

    template <class T>
        requires(!is_reference_v<T> && !is_void_v<T> && !is_array_v<T> && is_copy_constructible_v<T>)
    [[nodiscard]] Span<T> copy_slice(Span<const T> src) noexcept(is_nothrow_copy_constructible_v<T>) [[clang::lifetimebound]] {
        const usize count = src.size();
        if (count == 0) return Span<T>{};
        if (count > (~usize(0)) / sizeof(T)) loia::oom_abort();

        if constexpr (is_trivially_copyable_v<T>) {
            void *mem = alloc(count * sizeof(T), alignof(T));
            loia::mem_copy(mem, src.data(), count * sizeof(T));
            return Span<T>(static_cast<T *>(mem), count);
        } else if constexpr (is_trivially_destructible_v<T>) {
            if constexpr (is_nothrow_copy_constructible_v<T>) {
                void *mem = alloc(count * sizeof(T), alignof(T));
                T *arr = static_cast<T *>(mem);
                for (usize i = 0; i < count; ++i) {
                    loia::construct_at(arr + i, src[i]);
                }
                return Span<T>(arr, count);
            } else {
                const Mark before = mark();
                void *mem = alloc(count * sizeof(T), alignof(T));
                auto unwind = loia::make_defer([this, before]() noexcept { rewind(before); });
                T *arr = static_cast<T *>(mem);
                for (usize i = 0; i < count; ++i) {
                    loia::construct_at(arr + i, src[i]);
                }
                unwind.dismiss();
                return Span<T>(arr, count);
            }
        } else {
            const Mark before = mark();
            void *first_node_mem = alloc(sizeof(DtorNode), alignof(DtorNode));
            auto *arr = static_cast<T *>(alloc(count * sizeof(T), alignof(T)));

            auto unwind = loia::make_defer([this, before]() noexcept { rewind(before); });
            DtorNode *run_node = nullptr;
            for (usize i = 0; i < count; ++i) {
                DtorNode *const head_before = dtor_head_;
                const u64 epoch_before = mark_epoch_;
                loia::construct_at(arr + i, src[i]);
                if (run_node != nullptr && dtor_head_ == head_before && mark_epoch_ == epoch_before) {
                    ++run_node->count;
                } else {
                    void *node_mem =
                        (first_node_mem != nullptr) ? loia::exchange(first_node_mem, nullptr) : alloc(sizeof(DtorNode), alignof(DtorNode));
                    run_node = loia::construct_at(static_cast<DtorNode *>(node_mem),
                                                  DtorNode{dtor_head_, &destroy_array<T>, static_cast<void *>(arr + i), 1});
                    dtor_head_ = run_node;
                }
            }
            unwind.dismiss();
            return Span<T>(arr, count);
        }
    }

    [[nodiscard]] StrView copy_str(StrView s) noexcept [[clang::lifetimebound]] {
        if (s.empty()) return StrView("", 0);
        const char *dst = copy_cstr(s);
        return StrView(dst, s.size());
    }

    [[nodiscard]] const char *copy_cstr(StrView s) noexcept [[clang::lifetimebound]] {
        const usize n = s.size();
        if (n == (~usize(0))) loia::oom_abort();
        auto *dst = static_cast<char *>(alloc(n + 1, alignof(char)));
        if (n != 0) {
            loia::mem_copy(dst, s.data(), n);
        }
        dst[n] = '\0';
        return dst;
    }

    [[nodiscard]] Mark mark() const noexcept {
        ++mark_epoch_;
        return Mark{this, reset_gen_, head_, head_ ? head_->offset : 0, dtor_head_, bytes_used_};
    }

    void rewind(Mark m) noexcept {
        detail::debug_assert(m.arena == this);
        detail::debug_assert(m.reset_gen == reset_gen_);
        detail::debug_assert(m.bytes_used <= bytes_used_);
        rewind_impl(m.block, m.offset, m.dtor_head, m.bytes_used);
    }

    void reset() noexcept {
        rewind_impl(nullptr, 0, nullptr, 0);
        ++reset_gen_;
    }

    void release() noexcept {
        run_dtors_to(nullptr);

        while (head_ != nullptr) {
            Block *blk = head_;
            head_ = blk->prev;
            free_block(blk);
        }
        while (free_blocks_ != nullptr) {
            Block *blk = free_blocks_;
            free_blocks_ = blk->prev;
            free_block(blk);
        }

        bytes_used_ = 0;
        bytes_reserved_ = 0;
        next_block_bytes_ = initial_block_bytes_;
        ++reset_gen_;
    }

    [[nodiscard]] usize bytes_used() const noexcept { return bytes_used_; }

    [[nodiscard]] usize bytes_reserved() const noexcept { return bytes_reserved_; }

private:
    static constexpr bool is_power_of_two(usize x) noexcept { return x != 0 && (x & (x - 1)) == 0; }

    static u8 *block_payload(Block *blk) noexcept { return reinterpret_cast<u8 *>(blk) + k_header_size; }

    template <class T>
    static void destroy_one(void *p, usize) noexcept {
        loia::destroy_at(static_cast<T *>(p));
    }

    template <class T>
    static void destroy_array(void *p, usize count) noexcept {
        T *arr = static_cast<T *>(p);
        for (usize i = count; i > 0; --i) {
            loia::destroy_at(arr + (i - 1));
        }
    }

    void run_dtors_to(DtorNode *target) noexcept {
        while (dtor_head_ != target) {
            DtorNode *node = dtor_head_;
            dtor_head_ = node->prev;
            node->dtor(node->obj, node->count);
        }
    }

    void rewind_impl(Block *target_block, usize target_offset, DtorNode *target_dtor, usize target_used) noexcept {
        // Destructors must run before any arena memory is poisoned or freed.
        run_dtors_to(target_dtor);

        while (head_ != target_block) {
            detail::debug_assert(head_ != nullptr);
            Block *blk = head_;
            head_ = blk->prev;
            if (blk->is_dedicated) {
                free_block(blk);
            } else {
                if (blk->offset > 0) {
                    usize poison_end = (blk->offset + 7) & ~usize(7);
                    if (poison_end > blk->capacity) poison_end = blk->capacity;
                    detail::arena_poison(block_payload(blk), poison_end);
                    blk->offset = 0;
                }
                blk->prev = free_blocks_;
                free_blocks_ = blk;
            }
        }

        if (head_ != nullptr) {
            detail::debug_assert(target_offset <= head_->offset);
            if (head_->offset > target_offset) {
                // Round poison end up to ASan's 8-byte granule so partial-granule tail bytes are re-poisoned.
                usize poison_end = (head_->offset + 7) & ~usize(7);
                if (poison_end > head_->capacity) poison_end = head_->capacity;
                detail::arena_poison(block_payload(head_) + target_offset, poison_end - target_offset);
                head_->offset = target_offset;
            }
        } else {
            detail::debug_assert(target_offset == 0);
        }

        bytes_used_ = target_used;
    }

    void free_block(Block *blk) noexcept {
        detail::arena_unpoison(block_payload(blk), blk->capacity);
        bytes_reserved_ -= blk->capacity;
        const usize alloc_size = blk->alloc_bytes;
        loia::free_bytes(blk, alloc_size, k_block_align);
    }

    [[nodiscard]] void *try_bump(Block &blk, usize bytes, usize align) noexcept {
        const uptr base_addr = reinterpret_cast<uptr>(block_payload(&blk));
        const uptr cur = base_addr + blk.offset;
        const uptr mask = static_cast<uptr>(align - 1);
        if (cur > (~uptr(0)) - mask) return nullptr;
        const uptr aligned = (cur + mask) & ~mask;
        const usize pad = static_cast<usize>(aligned - cur);
        const usize rem = blk.capacity - blk.offset;
        if (pad > rem || bytes > rem - pad) return nullptr;

        blk.offset += pad + bytes;
        bytes_used_ += pad + bytes;
        void *ptr = reinterpret_cast<void *>(aligned);
        detail::arena_unpoison(ptr, bytes);
        return ptr;
    }

    [[nodiscard]] Block *acquire_block(usize needed) noexcept {
        for (Block **pp = &free_blocks_; *pp != nullptr; pp = &(*pp)->prev) {
            if ((*pp)->capacity >= needed) {
                Block *blk = *pp;
                *pp = blk->prev;
                blk->prev = nullptr;
                blk->offset = 0;
                return blk;
            }
        }

        const bool oversized = needed > next_block_bytes_ || needed > max_block_bytes_;
        usize cap = oversized ? needed : next_block_bytes_;
        // Keep payload capacity 8-byte aligned so ASan shadow granules cover the entire block cleanly.
        if (cap <= (~usize(0)) - 7) {
            cap = (cap + 7) & ~usize(7);
        }
        if (cap > (~usize(0)) - k_header_size) return nullptr;
        const usize total_bytes = k_header_size + cap;

        void *raw = loia::alloc_bytes(total_bytes, k_block_align);
        if (raw == nullptr) return nullptr;

        Block *blk = loia::construct_at(static_cast<Block *>(raw));
        blk->prev = nullptr;
        blk->capacity = cap;
        blk->offset = 0;
        blk->alloc_bytes = total_bytes;
        blk->is_dedicated = oversized;

        detail::arena_poison(block_payload(blk), blk->capacity);
        bytes_reserved_ += blk->capacity;

        if (!oversized) {
            if (next_block_bytes_ >= max_block_bytes_ || next_block_bytes_ > max_block_bytes_ / 2) {
                next_block_bytes_ = max_block_bytes_;
            } else {
                next_block_bytes_ *= 2;
            }
        }

        return blk;
    }

    Block *head_ = nullptr;
    Block *free_blocks_ = nullptr;
    DtorNode *dtor_head_ = nullptr;
    usize bytes_used_ = 0;
    usize bytes_reserved_ = 0;
    usize initial_block_bytes_ = k_default_initial_block_bytes;
    usize max_block_bytes_ = k_default_max_block_bytes;
    usize next_block_bytes_ = k_default_initial_block_bytes;
    u64 reset_gen_ = 0;
    mutable u64 mark_epoch_ = 0;
};

inline void swap(Arena &lhs, Arena &rhs) noexcept { lhs.swap(rhs); }

template <>
struct IsTriviallyRelocatable<Arena> : true_type {};

struct [[nodiscard]] ArenaScope {
    explicit ArenaScope(Arena &arena) noexcept : arena_(&arena), saved_(arena.mark()) {}

    ArenaScope(const ArenaScope &) = delete;
    ArenaScope &operator=(const ArenaScope &) = delete;
    ArenaScope(ArenaScope &&) = delete;
    ArenaScope &operator=(ArenaScope &&) = delete;

    ~ArenaScope() noexcept { arena_->rewind(saved_); }

private:
    Arena *arena_;
    Arena::Mark saved_;
};

} // namespace loia
