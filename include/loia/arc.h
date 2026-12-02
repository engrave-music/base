#pragma once

#include "loia/alloc.h"
#include "loia/atomic.h"
#include "loia/optional.h"
#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

template <class T>
struct Arc;

template <class T>
struct Weak;

namespace detail {

struct ArcControlBlock {
    Atomic<usize> strong_count;
    // Holds +1 implicit weak reference while strong_count > 0; dropped after
    // destroy_value runs so the block is freed exactly once when weak_count hits 0.
    Atomic<usize> weak_count;
    void (*destroy_value)(ArcControlBlock *) noexcept;
    void (*deallocate_block)(ArcControlBlock *) noexcept;

    constexpr ArcControlBlock(void (*destroy_fn)(ArcControlBlock *) noexcept, void (*dealloc_fn)(ArcControlBlock *) noexcept) noexcept
        : strong_count(1), weak_count(1), destroy_value(destroy_fn), deallocate_block(dealloc_fn) {}

    ArcControlBlock(const ArcControlBlock &) = delete;
    ArcControlBlock &operator=(const ArcControlBlock &) = delete;
    ArcControlBlock(ArcControlBlock &&) = delete;
    ArcControlBlock &operator=(ArcControlBlock &&) = delete;

    void retain_strong() noexcept {
        const usize prev = strong_count.fetch_add(1, MemoryOrder::Relaxed);
        detail::debug_assert(prev > 0);
        (void) prev;
    }

    void release_strong() noexcept {
        // AcqRel on fetch_sub creates a direct synchronizes-with chain across all releasing
        // threads into the final destructor call without relying on standalone fences (TSAN-clean).
        if (strong_count.fetch_sub(1, MemoryOrder::AcqRel) == 1) {
            destroy_value(this);
            release_weak();
        }
    }

    void retain_weak() noexcept {
        const usize prev = weak_count.fetch_add(1, MemoryOrder::Relaxed);
        detail::debug_assert(prev > 0);
        (void) prev;
    }

    void release_weak() noexcept {
        if (weak_count.fetch_sub(1, MemoryOrder::AcqRel) == 1) {
            deallocate_block(this);
        }
    }

    [[nodiscard]] bool try_retain_strong() noexcept {
        usize cur = strong_count.load(MemoryOrder::Relaxed);
        while (cur != 0) {
            if (strong_count.compare_exchange_weak(cur, cur + 1, MemoryOrder::Acquire, MemoryOrder::Relaxed)) {
                return true;
            }
        }
        return false;
    }
};

template <class T>
struct ArcBlock : ArcControlBlock {
    using Stored = remove_cv_t<T>;

    union Storage {
        char dummy;
        Stored value;

        constexpr Storage() noexcept : dummy(0) {}

        constexpr ~Storage() noexcept {}
    };

    Storage storage{};

    template <class... Args>
    explicit ArcBlock(Args &&...args) noexcept(is_nothrow_constructible_v<Stored, Args...>)
        : ArcControlBlock(&ArcBlock::destroy_value_impl, &ArcBlock::deallocate_block_impl) {
        loia::construct_at(loia::addressof(storage.value), loia::forward<Args>(args)...);
    }

    static void destroy_value_impl(ArcControlBlock *base) noexcept {
        auto *self = static_cast<ArcBlock *>(base);
        loia::destroy_at(loia::addressof(self->storage.value));
    }

    static void deallocate_block_impl(ArcControlBlock *base) noexcept {
        auto *self = static_cast<ArcBlock *>(base);
        loia::free_bytes(self, sizeof(ArcBlock), alignof(ArcBlock));
    }
};

struct ArcAccess {
    template <class T>
    [[nodiscard]] static constexpr Arc<T> adopt_retained(T *ptr, ArcControlBlock *ctrl) noexcept {
        return Arc<T>(ptr, ctrl);
    }
};

template <class Arg, class T>
inline constexpr bool is_convertible_arc_v = false;

template <class U, class T>
inline constexpr bool is_convertible_arc_v<Arc<U>, T> = is_convertible_v<U *, T *>;

} // namespace detail

// Non-null, thread-safe atomically reference-counted smart pointer.
// Shallow-const pointer semantics (matching std::shared_ptr<T>): a const Arc<T>
// cannot be reseated, while pointee constness is expressed via Arc<const T>.
// Moved-from instances are in a destroy-only/reassignable state (ctrl_ == nullptr).
template <class T>
struct Arc {
    static_assert(!is_reference_v<T>, "loia::Arc cannot hold a reference type");
    static_assert(!is_void_v<T>, "loia::Arc cannot hold void");
    static_assert(!is_array_v<T>, "loia::Arc cannot hold an array type");

    template <class U>
    friend struct Arc;
    template <class U>
    friend struct Weak;
    friend class Optional<Arc<T>>;
    friend struct detail::ArcAccess;

    using element_type = T;

    Arc() = delete;

    Arc(const Arc &other) noexcept : ptr_(other.ptr_), ctrl_(other.ctrl_) {
        if (ctrl_ != nullptr) {
            ctrl_->retain_strong();
        }
    }

    constexpr Arc(Arc &&other) noexcept : ptr_(loia::exchange(other.ptr_, nullptr)), ctrl_(loia::exchange(other.ctrl_, nullptr)) {}

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Arc(const Arc<U> &other) noexcept : ptr_(other.ptr_), ctrl_(other.ctrl_) {
        if (ctrl_ != nullptr) {
            ctrl_->retain_strong();
        }
    }

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    constexpr Arc(Arc<U> &&other) noexcept : ptr_(loia::exchange(other.ptr_, nullptr)), ctrl_(loia::exchange(other.ctrl_, nullptr)) {}

    Arc &operator=(const Arc &other) noexcept {
        if (this != loia::addressof(other)) {
            if (other.ctrl_ != nullptr) {
                other.ctrl_->retain_strong();
            }
            detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, other.ctrl_);
            ptr_ = other.ptr_;
            if (old_ctrl != nullptr) {
                old_ctrl->release_strong();
            }
        }
        return *this;
    }

    Arc &operator=(Arc &&other) noexcept {
        if (this != loia::addressof(other)) {
            detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, loia::exchange(other.ctrl_, nullptr));
            ptr_ = loia::exchange(other.ptr_, nullptr);
            if (old_ctrl != nullptr) {
                old_ctrl->release_strong();
            }
        }
        return *this;
    }

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Arc &operator=(const Arc<U> &other) noexcept {
        if (other.ctrl_ != nullptr) {
            other.ctrl_->retain_strong();
        }
        detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, other.ctrl_);
        ptr_ = other.ptr_;
        if (old_ctrl != nullptr) {
            old_ctrl->release_strong();
        }
        return *this;
    }

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Arc &operator=(Arc<U> &&other) noexcept {
        detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, loia::exchange(other.ctrl_, nullptr));
        ptr_ = loia::exchange(other.ptr_, nullptr);
        if (old_ctrl != nullptr) {
            old_ctrl->release_strong();
        }
        return *this;
    }

    ~Arc() noexcept { release_owned(); }

    [[nodiscard]] constexpr T *get() const noexcept {
        detail::debug_assert(ctrl_ != nullptr);
        return ptr_;
    }

    [[nodiscard]] constexpr T &operator*() const noexcept {
        detail::debug_assert(ctrl_ != nullptr);
        return *ptr_;
    }

    [[nodiscard]] constexpr T *operator->() const noexcept {
        detail::debug_assert(ctrl_ != nullptr);
        return ptr_;
    }

    [[nodiscard]] usize use_count() const noexcept { return ctrl_ != nullptr ? ctrl_->strong_count.load(MemoryOrder::Relaxed) : 0; }

    [[nodiscard]] bool unique() const noexcept { return ctrl_ != nullptr && ctrl_->strong_count.load(MemoryOrder::Acquire) == 1; }

    [[nodiscard]] Weak<T> downgrade() const noexcept;

    constexpr void swap(Arc &other) noexcept {
        loia::swap(ptr_, other.ptr_);
        loia::swap(ctrl_, other.ctrl_);
    }

private:
    struct NicheEmptyTag {};

    constexpr explicit Arc(NicheEmptyTag) noexcept : ptr_(nullptr), ctrl_(nullptr) {}

    constexpr Arc(T *ptr, detail::ArcControlBlock *ctrl) noexcept : ptr_(ptr), ctrl_(ctrl) {}

    void release_owned() noexcept {
        detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, nullptr);
        ptr_ = nullptr;
        if (old_ctrl != nullptr) {
            old_ctrl->release_strong();
        }
    }

    T *ptr_;
    detail::ArcControlBlock *ctrl_;
};

template <class T>
constexpr void swap(Arc<T> &lhs, Arc<T> &rhs) noexcept {
    lhs.swap(rhs);
}

template <class T, class U>
    requires requires(const T *a, const U *b) {
        { a == b } -> ConvertibleTo<bool>;
    }
[[nodiscard]] constexpr bool operator==(const Arc<T> &lhs, const Arc<U> &rhs) noexcept {
    return lhs.get() == rhs.get();
}

template <class T, class U>
    requires requires(const T *a, const U *b) {
        { a == b } -> ConvertibleTo<bool>;
    }
[[nodiscard]] constexpr bool operator!=(const Arc<T> &lhs, const Arc<U> &rhs) noexcept {
    return !(lhs == rhs);
}

template <class T>
struct IsTriviallyRelocatable<Arc<T>> : true_type {};

// Non-owning weak handle to an Arc<T> control block.
template <class T>
struct Weak {
    static_assert(!is_reference_v<T>, "loia::Weak cannot hold a reference type");
    static_assert(!is_void_v<T>, "loia::Weak cannot hold void");
    static_assert(!is_array_v<T>, "loia::Weak cannot hold an array type");

    template <class U>
    friend struct Weak;

    using element_type = T;

    constexpr Weak() noexcept = default;

    Weak(const Weak &other) noexcept : ptr_(other.ptr_), ctrl_(other.ctrl_) {
        if (ctrl_ != nullptr) {
            ctrl_->retain_weak();
        }
    }

    constexpr Weak(Weak &&other) noexcept : ptr_(loia::exchange(other.ptr_, nullptr)), ctrl_(loia::exchange(other.ctrl_, nullptr)) {}

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Weak(const Weak<U> &other) noexcept : ptr_(other.ptr_), ctrl_(other.ctrl_) {
        if (ctrl_ != nullptr) {
            ctrl_->retain_weak();
        }
    }

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    constexpr Weak(Weak<U> &&other) noexcept : ptr_(loia::exchange(other.ptr_, nullptr)), ctrl_(loia::exchange(other.ctrl_, nullptr)) {}

    template <class U>
        requires(is_convertible_v<U *, T *>)
    Weak(const Arc<U> &arc) noexcept : ptr_(arc.ptr_), ctrl_(arc.ctrl_) {
        if (ctrl_ != nullptr) {
            ctrl_->retain_weak();
        }
    }

    Weak &operator=(const Weak &other) noexcept {
        if (this != loia::addressof(other)) {
            if (other.ctrl_ != nullptr) {
                other.ctrl_->retain_weak();
            }
            detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, other.ctrl_);
            ptr_ = other.ptr_;
            if (old_ctrl != nullptr) {
                old_ctrl->release_weak();
            }
        }
        return *this;
    }

    Weak &operator=(Weak &&other) noexcept {
        if (this != loia::addressof(other)) {
            detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, loia::exchange(other.ctrl_, nullptr));
            ptr_ = loia::exchange(other.ptr_, nullptr);
            if (old_ctrl != nullptr) {
                old_ctrl->release_weak();
            }
        }
        return *this;
    }

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Weak &operator=(const Weak<U> &other) noexcept {
        if (other.ctrl_ != nullptr) {
            other.ctrl_->retain_weak();
        }
        detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, other.ctrl_);
        ptr_ = other.ptr_;
        if (old_ctrl != nullptr) {
            old_ctrl->release_weak();
        }
        return *this;
    }

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Weak &operator=(Weak<U> &&other) noexcept {
        detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, loia::exchange(other.ctrl_, nullptr));
        ptr_ = loia::exchange(other.ptr_, nullptr);
        if (old_ctrl != nullptr) {
            old_ctrl->release_weak();
        }
        return *this;
    }

    template <class U>
        requires(is_convertible_v<U *, T *>)
    Weak &operator=(const Arc<U> &arc) noexcept {
        if (arc.ctrl_ != nullptr) {
            arc.ctrl_->retain_weak();
        }
        detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, arc.ctrl_);
        ptr_ = arc.ptr_;
        if (old_ctrl != nullptr) {
            old_ctrl->release_weak();
        }
        return *this;
    }

    ~Weak() noexcept { reset(); }

    [[nodiscard]] Optional<Arc<T>> upgrade() const noexcept;

    [[nodiscard]] usize use_count() const noexcept { return ctrl_ != nullptr ? ctrl_->strong_count.load(MemoryOrder::Relaxed) : 0; }

    [[nodiscard]] bool expired() const noexcept { return use_count() == 0; }

    void reset() noexcept {
        detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, nullptr);
        ptr_ = nullptr;
        if (old_ctrl != nullptr) {
            old_ctrl->release_weak();
        }
    }

    constexpr void swap(Weak &other) noexcept {
        loia::swap(ptr_, other.ptr_);
        loia::swap(ctrl_, other.ctrl_);
    }

private:
    T *ptr_ = nullptr;
    detail::ArcControlBlock *ctrl_ = nullptr;
};

template <class T>
constexpr void swap(Weak<T> &lhs, Weak<T> &rhs) noexcept {
    lhs.swap(rhs);
}

template <class T>
struct IsTriviallyRelocatable<Weak<T>> : true_type {};

template <class T>
[[nodiscard]] inline Weak<T> Arc<T>::downgrade() const noexcept {
    return Weak<T>(*this);
}

template <class T, class... Args>
    requires(!is_reference_v<T> && !is_void_v<T> && !is_array_v<T> && is_constructible_v<remove_cv_t<T>, Args...>)
[[nodiscard]] Arc<T> make_arc(Args &&...args) noexcept(is_nothrow_constructible_v<remove_cv_t<T>, Args...>) {
    using Block = detail::ArcBlock<T>;
    void *mem = loia::alloc_bytes(sizeof(Block), alignof(Block));
    if (mem == nullptr) loia::oom_abort();
    auto guard = loia::make_defer([mem]() noexcept { loia::free_bytes(mem, sizeof(Block), alignof(Block)); });
    auto *block = loia::construct_at(static_cast<Block *>(mem), loia::forward<Args>(args)...);
    guard.dismiss();
    return detail::ArcAccess::adopt_retained<T>(loia::addressof(block->storage.value), block);
}

// Niche-optimized Optional<Arc<T>> reusing Arc's null ctrl_ sentinel (sizeof == sizeof(Arc<T>)).
template <class T>
class Optional<Arc<T>> {
    template <class U>
    friend class Optional;

public:
    using value_type = Arc<T>;

    constexpr Optional() noexcept = default;

    constexpr Optional(NullOptT) noexcept {}

    Optional(const Optional &other) noexcept = default;
    constexpr Optional(Optional &&other) noexcept = default;

    Optional(const Arc<T> &arc) noexcept : arc_(arc) {}

    constexpr Optional(Arc<T> &&arc) noexcept : arc_(loia::move(arc)) {}

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Optional(const Arc<U> &arc) noexcept : arc_(arc) {}

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    constexpr Optional(Arc<U> &&arc) noexcept : arc_(loia::move(arc)) {}

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Optional(const Optional<Arc<U>> &other) noexcept : arc_(other.arc_) {}

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    constexpr Optional(Optional<Arc<U>> &&other) noexcept : arc_(loia::move(other.arc_)) {}

    explicit Optional(InPlaceT, const Arc<T> &arc) noexcept : arc_(arc) {}

    constexpr explicit Optional(InPlaceT, Arc<T> &&arc) noexcept : arc_(loia::move(arc)) {}

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    explicit Optional(InPlaceT, const Arc<U> &arc) noexcept : arc_(arc) {}

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    constexpr explicit Optional(InPlaceT, Arc<U> &&arc) noexcept : arc_(loia::move(arc)) {}

    template <class... Args>
        requires(is_constructible_v<remove_cv_t<T>, Args...> &&
                 !(sizeof...(Args) == 1 && (detail::is_convertible_arc_v<remove_cvref_t<Args>, T> && ...)))
    explicit Optional(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<remove_cv_t<T>, Args...>)
        : arc_(loia::make_arc<T>(loia::forward<Args>(args)...)) {}

    ~Optional() noexcept = default;

    Optional &operator=(NullOptT) noexcept {
        reset();
        return *this;
    }

    Optional &operator=(const Optional &other) noexcept = default;
    Optional &operator=(Optional &&other) noexcept = default;

    Optional &operator=(const Arc<T> &arc) noexcept {
        arc_ = arc;
        return *this;
    }

    Optional &operator=(Arc<T> &&arc) noexcept {
        arc_ = loia::move(arc);
        return *this;
    }

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Optional &operator=(const Arc<U> &arc) noexcept {
        arc_ = arc;
        return *this;
    }

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Optional &operator=(Arc<U> &&arc) noexcept {
        arc_ = loia::move(arc);
        return *this;
    }

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Optional &operator=(const Optional<Arc<U>> &other) noexcept {
        arc_ = other.arc_;
        return *this;
    }

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Optional &operator=(Optional<Arc<U>> &&other) noexcept {
        arc_ = loia::move(other.arc_);
        return *this;
    }

    [[nodiscard]] constexpr bool has_value() const noexcept { return arc_.ctrl_ != nullptr; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return arc_.ctrl_ != nullptr; }

    [[nodiscard]] constexpr Arc<T> *operator->() noexcept {
        detail::debug_assert(arc_.ctrl_ != nullptr);
        return loia::addressof(arc_);
    }

    [[nodiscard]] constexpr const Arc<T> *operator->() const noexcept {
        detail::debug_assert(arc_.ctrl_ != nullptr);
        return loia::addressof(arc_);
    }

    [[nodiscard]] constexpr Arc<T> &operator*() & noexcept {
        detail::debug_assert(arc_.ctrl_ != nullptr);
        return arc_;
    }

    [[nodiscard]] constexpr const Arc<T> &operator*() const & noexcept {
        detail::debug_assert(arc_.ctrl_ != nullptr);
        return arc_;
    }

    [[nodiscard]] constexpr Arc<T> &&operator*() && noexcept {
        detail::debug_assert(arc_.ctrl_ != nullptr);
        return loia::move(arc_);
    }

    [[nodiscard]] constexpr const Arc<T> &&operator*() const && noexcept {
        detail::debug_assert(arc_.ctrl_ != nullptr);
        return loia::move(arc_);
    }

    [[nodiscard]] constexpr Arc<T> &value() & noexcept {
        if (arc_.ctrl_ == nullptr) __builtin_trap();
        return arc_;
    }

    [[nodiscard]] constexpr const Arc<T> &value() const & noexcept {
        if (arc_.ctrl_ == nullptr) __builtin_trap();
        return arc_;
    }

    [[nodiscard]] constexpr Arc<T> &&value() && noexcept {
        if (arc_.ctrl_ == nullptr) __builtin_trap();
        return loia::move(arc_);
    }

    [[nodiscard]] constexpr const Arc<T> &&value() const && noexcept {
        if (arc_.ctrl_ == nullptr) __builtin_trap();
        return loia::move(arc_);
    }

    template <class U>
        requires(is_convertible_v<U &&, Arc<T>>)
    [[nodiscard]] Arc<T> value_or(U &&default_val) const & {
        return has_value() ? arc_ : static_cast<Arc<T>>(loia::forward<U>(default_val));
    }

    template <class U>
        requires(is_convertible_v<U &&, Arc<T>>)
    [[nodiscard]] Arc<T> value_or(U &&default_val) && {
        return has_value() ? loia::move(arc_) : static_cast<Arc<T>>(loia::forward<U>(default_val));
    }

    template <class F>
        requires(Invocable<F> && is_convertible_v<invoke_result_t<F>, Arc<T>>)
    [[nodiscard]] Arc<T> value_or_else(F &&f) const & {
        return has_value() ? arc_ : static_cast<Arc<T>>(loia::invoke(loia::forward<F>(f)));
    }

    template <class F>
        requires(Invocable<F> && is_convertible_v<invoke_result_t<F>, Arc<T>>)
    [[nodiscard]] Arc<T> value_or_else(F &&f) && {
        return has_value() ? loia::move(arc_) : static_cast<Arc<T>>(loia::invoke(loia::forward<F>(f)));
    }

    [[nodiscard]] constexpr Optional take() noexcept { return Optional(loia::move(*this)); }

    Arc<T> &emplace(const Arc<T> &arc) noexcept {
        arc_ = arc;
        return arc_;
    }

    Arc<T> &emplace(Arc<T> &&arc) noexcept {
        arc_ = loia::move(arc);
        return arc_;
    }

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Arc<T> &emplace(const Arc<U> &arc) noexcept {
        arc_ = arc;
        return arc_;
    }

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Arc<T> &emplace(Arc<U> &&arc) noexcept {
        arc_ = loia::move(arc);
        return arc_;
    }

    template <class... Args>
        requires(is_constructible_v<remove_cv_t<T>, Args...> &&
                 !(sizeof...(Args) == 1 && (detail::is_convertible_arc_v<remove_cvref_t<Args>, T> && ...)))
    Arc<T> &emplace(Args &&...args) noexcept(is_nothrow_constructible_v<remove_cv_t<T>, Args...>) {
        arc_ = loia::make_arc<T>(loia::forward<Args>(args)...);
        return arc_;
    }

    void reset() noexcept { arc_.release_owned(); }

    constexpr void swap(Optional &other) noexcept { arc_.swap(other.arc_); }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F, Arc<T> &>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a loia::Optional");
        return has_value() ? loia::invoke(loia::forward<F>(f), arc_) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F, const Arc<T> &>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a loia::Optional");
        return has_value() ? loia::invoke(loia::forward<F>(f), arc_) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F, Arc<T> &&>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a loia::Optional");
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(arc_)) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F, const Arc<T> &&>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a loia::Optional");
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(arc_)) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) & {
        using U = remove_cv_t<invoke_result_t<F, Arc<T> &>>;
        if (!has_value()) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), arc_);
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) const & {
        using U = remove_cv_t<invoke_result_t<F, const Arc<T> &>>;
        if (!has_value()) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), arc_);
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) && {
        using U = remove_cv_t<invoke_result_t<F, Arc<T> &&>>;
        if (!has_value()) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(arc_));
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) const && {
        using U = remove_cv_t<invoke_result_t<F, const Arc<T> &&>>;
        if (!has_value()) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(arc_));
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] Optional or_else(F &&f) const & {
        static_assert(SameAs<remove_cvref_t<invoke_result_t<F>>, Optional>,
                      "Optional::or_else callback must return the same Optional type");
        return has_value() ? *this : loia::invoke(loia::forward<F>(f));
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] constexpr Optional or_else(F &&f) && {
        static_assert(SameAs<remove_cvref_t<invoke_result_t<F>>, Optional>,
                      "Optional::or_else callback must return the same Optional type");
        return has_value() ? loia::move(*this) : loia::invoke(loia::forward<F>(f));
    }

private:
    template <class F, class Arg>
    constexpr explicit Optional(detail::OptionalTransformTag, F &&f, Arg &&arg)
        : arc_(loia::invoke(loia::forward<F>(f), loia::forward<Arg>(arg))) {}

    Arc<T> arc_{typename Arc<T>::NicheEmptyTag{}};
};

template <class T>
struct IsTriviallyRelocatable<Optional<Arc<T>>> : true_type {};

template <class T>
[[nodiscard]] inline Optional<Arc<T>> Weak<T>::upgrade() const noexcept {
    if (ctrl_ == nullptr || !ctrl_->try_retain_strong()) {
        return nullopt;
    }
    return detail::ArcAccess::adopt_retained<T>(ptr_, ctrl_);
}

template <class T, class... Args>
    requires(!is_reference_v<T> && !is_void_v<T> && !is_array_v<T> && is_constructible_v<remove_cv_t<T>, Args...>)
[[nodiscard]] Optional<Arc<T>> try_make_arc(Args &&...args) noexcept(is_nothrow_constructible_v<remove_cv_t<T>, Args...>) {
    using Block = detail::ArcBlock<T>;
    void *mem = loia::alloc_bytes(sizeof(Block), alignof(Block));
    if (mem == nullptr) return nullopt;
    auto guard = loia::make_defer([mem]() noexcept { loia::free_bytes(mem, sizeof(Block), alignof(Block)); });
    auto *block = loia::construct_at(static_cast<Block *>(mem), loia::forward<Args>(args)...);
    guard.dismiss();
    return detail::ArcAccess::adopt_retained<T>(loia::addressof(block->storage.value), block);
}

} // namespace loia
