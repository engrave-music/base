#pragma once

#include "loia/alloc.h"
#include "loia/optional.h"
#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

// Non-null, deep-const single-object owning heap pointer.
// Moved-from instances are in a destroy-only state until reassigned or destroyed.
template <class T>
struct Box {
    static_assert(!is_reference_v<T>, "loia::Box cannot hold a reference type");
    static_assert(!is_void_v<T>, "loia::Box cannot hold void");
    static_assert(!is_array_v<T>, "loia::Box cannot hold an array type");

    friend class Optional<Box<T>>;

    using element_type = T;

    Box() = delete;

    // Adopts a non-null pointer allocated via loia::alloc_bytes(sizeof(T), alignof(T))
    // whose dynamic type is exactly T.
    [[nodiscard]] static constexpr Box from_raw(T *ptr) noexcept {
        detail::debug_assert(ptr != nullptr);
        return Box(ptr);
    }

    Box(const Box &) = delete;
    Box &operator=(const Box &) = delete;

    constexpr Box(Box &&other) noexcept : ptr_(loia::exchange(other.ptr_, nullptr)) {}

    Box &operator=(Box &&other) noexcept {
        if (this != loia::addressof(other)) {
            T *old = loia::exchange(ptr_, loia::exchange(other.ptr_, nullptr));
            if (old != nullptr) {
                loia::destroy_at(old);
                loia::free_bytes(const_cast<void *>(static_cast<const void *>(old)), sizeof(T), alignof(T));
            }
        }
        return *this;
    }

    ~Box() noexcept { destroy_owned(); }

    [[nodiscard]] constexpr T *into_raw() && noexcept {
        detail::debug_assert(ptr_ != nullptr);
        return loia::exchange(ptr_, nullptr);
    }

    [[nodiscard]] constexpr T *get() noexcept {
        detail::debug_assert(ptr_ != nullptr);
        return ptr_;
    }

    [[nodiscard]] constexpr const T *get() const noexcept {
        detail::debug_assert(ptr_ != nullptr);
        return ptr_;
    }

    [[nodiscard]] constexpr T &operator*() noexcept {
        detail::debug_assert(ptr_ != nullptr);
        return *ptr_;
    }

    [[nodiscard]] constexpr const T &operator*() const noexcept {
        detail::debug_assert(ptr_ != nullptr);
        return *ptr_;
    }

    [[nodiscard]] constexpr T *operator->() noexcept {
        detail::debug_assert(ptr_ != nullptr);
        return ptr_;
    }

    [[nodiscard]] constexpr const T *operator->() const noexcept {
        detail::debug_assert(ptr_ != nullptr);
        return ptr_;
    }

    constexpr void swap(Box &other) noexcept { loia::swap(ptr_, other.ptr_); }

private:
    struct NicheEmptyTag {};

    constexpr explicit Box(NicheEmptyTag) noexcept : ptr_(nullptr) {}

    constexpr explicit Box(T *ptr) noexcept : ptr_(ptr) {}

    void destroy_owned() noexcept {
        T *old = loia::exchange(ptr_, nullptr);
        if (old != nullptr) {
            loia::destroy_at(old);
            loia::free_bytes(const_cast<void *>(static_cast<const void *>(old)), sizeof(T), alignof(T));
        }
    }

    T *ptr_;
};

template <class T>
constexpr void swap(Box<T> &lhs, Box<T> &rhs) noexcept {
    lhs.swap(rhs);
}

template <class T, class U>
    requires requires(const T &a, const U &b) {
        { a == b } -> ConvertibleTo<bool>;
    }
[[nodiscard]] constexpr bool operator==(const Box<T> &lhs, const Box<U> &rhs) noexcept(noexcept(static_cast<bool>(*lhs == *rhs))) {
    return static_cast<bool>(*lhs == *rhs);
}

template <class T, class U>
    requires requires(const T &a, const U &b) {
        { a == b } -> ConvertibleTo<bool>;
    }
[[nodiscard]] constexpr bool operator!=(const Box<T> &lhs, const Box<U> &rhs) noexcept(noexcept(static_cast<bool>(*lhs == *rhs))) {
    return !(lhs == rhs);
}

template <class T, class... Args>
    requires(!is_reference_v<T> && !is_void_v<T> && !is_array_v<T> && is_constructible_v<T, Args...>)
[[nodiscard]] Box<T> make_box(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
    void *mem = loia::alloc_bytes(sizeof(T), alignof(T));
    if (mem == nullptr) loia::oom_abort();
    auto guard = loia::make_defer([mem]() noexcept { loia::free_bytes(mem, sizeof(T), alignof(T)); });
    T *obj = loia::construct_at(static_cast<T *>(mem), loia::forward<Args>(args)...);
    guard.dismiss();
    return Box<T>::from_raw(obj);
}

template <class T>
struct IsTriviallyRelocatable<Box<T>> : true_type {};

// Niche-optimized Optional<Box<T>> reusing Box's null sentinel (sizeof == sizeof(void *)).
template <class T>
class Optional<Box<T>> {
    template <class U>
    friend class Optional;

public:
    using value_type = Box<T>;

    constexpr Optional() noexcept = default;

    constexpr Optional(NullOptT) noexcept {}

    Optional(const Optional &) = delete;
    Optional &operator=(const Optional &) = delete;

    constexpr Optional(Optional &&other) noexcept = default;

    constexpr Optional(Box<T> &&box) noexcept : box_(loia::move(box)) {}

    constexpr explicit Optional(InPlaceT, Box<T> &&box) noexcept : box_(loia::move(box)) {}

    template <class... Args>
        requires(is_constructible_v<T, Args...> && !(sizeof...(Args) == 1 && (SameAs<remove_cvref_t<Args>, Box<T>> && ...)))
    explicit Optional(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>)
        : box_(loia::make_box<T>(loia::forward<Args>(args)...)) {}

    ~Optional() noexcept = default;

    Optional &operator=(NullOptT) noexcept {
        reset();
        return *this;
    }

    Optional &operator=(Box<T> &&box) noexcept {
        box_ = loia::move(box);
        return *this;
    }

    Optional &operator=(Optional &&other) noexcept = default;

    [[nodiscard]] constexpr bool has_value() const noexcept { return box_.ptr_ != nullptr; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return box_.ptr_ != nullptr; }

    [[nodiscard]] constexpr Box<T> *operator->() noexcept {
        detail::debug_assert(box_.ptr_ != nullptr);
        return loia::addressof(box_);
    }

    [[nodiscard]] constexpr const Box<T> *operator->() const noexcept {
        detail::debug_assert(box_.ptr_ != nullptr);
        return loia::addressof(box_);
    }

    [[nodiscard]] constexpr Box<T> &operator*() & noexcept {
        detail::debug_assert(box_.ptr_ != nullptr);
        return box_;
    }

    [[nodiscard]] constexpr const Box<T> &operator*() const & noexcept {
        detail::debug_assert(box_.ptr_ != nullptr);
        return box_;
    }

    [[nodiscard]] constexpr Box<T> &&operator*() && noexcept {
        detail::debug_assert(box_.ptr_ != nullptr);
        return loia::move(box_);
    }

    [[nodiscard]] constexpr const Box<T> &&operator*() const && noexcept {
        detail::debug_assert(box_.ptr_ != nullptr);
        return loia::move(box_);
    }

    [[nodiscard]] constexpr Box<T> &value() & noexcept {
        if (box_.ptr_ == nullptr) __builtin_trap();
        return box_;
    }

    [[nodiscard]] constexpr const Box<T> &value() const & noexcept {
        if (box_.ptr_ == nullptr) __builtin_trap();
        return box_;
    }

    [[nodiscard]] constexpr Box<T> &&value() && noexcept {
        if (box_.ptr_ == nullptr) __builtin_trap();
        return loia::move(box_);
    }

    [[nodiscard]] constexpr const Box<T> &&value() const && noexcept {
        if (box_.ptr_ == nullptr) __builtin_trap();
        return loia::move(box_);
    }

    template <class U>
        requires(is_convertible_v<U &&, Box<T>>)
    [[nodiscard]] constexpr Box<T> value_or(U &&default_val) && {
        return has_value() ? loia::move(box_) : static_cast<Box<T>>(loia::forward<U>(default_val));
    }

    template <class F>
        requires(Invocable<F> && is_convertible_v<invoke_result_t<F>, Box<T>>)
    [[nodiscard]] constexpr Box<T> value_or_else(F &&f) && {
        return has_value() ? loia::move(box_) : static_cast<Box<T>>(loia::invoke(loia::forward<F>(f)));
    }

    [[nodiscard]] constexpr Optional take() noexcept { return Optional(loia::move(*this)); }

    Box<T> &emplace(Box<T> &&box) noexcept {
        box_ = loia::move(box);
        return box_;
    }

    template <class... Args>
        requires(is_constructible_v<T, Args...> && !(sizeof...(Args) == 1 && (SameAs<remove_cvref_t<Args>, Box<T>> && ...)))
    Box<T> &emplace(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        box_ = loia::make_box<T>(loia::forward<Args>(args)...);
        return box_;
    }

    void reset() noexcept { box_.destroy_owned(); }

    constexpr void swap(Optional &other) noexcept { box_.swap(other.box_); }

    [[nodiscard]] constexpr Optional<Box<T> &> as_ref() & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<Box<T> &>(box_) : nullopt;
    }

    [[nodiscard]] constexpr Optional<const Box<T> &> as_ref() const & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<const Box<T> &>(box_) : nullopt;
    }

    Optional<Box<T> &> as_ref() && = delete;
    Optional<const Box<T> &> as_ref() const && = delete;

    [[nodiscard]] constexpr Optional<const Box<T> &> as_cref() const & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<const Box<T> &>(box_) : nullopt;
    }

    Optional<const Box<T> &> as_cref() const && = delete;

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F, Box<T> &>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a loia::Optional");
        return has_value() ? loia::invoke(loia::forward<F>(f), box_) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F, const Box<T> &>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a loia::Optional");
        return has_value() ? loia::invoke(loia::forward<F>(f), box_) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F, Box<T> &&>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a loia::Optional");
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(box_)) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F, const Box<T> &&>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a loia::Optional");
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(box_)) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) & {
        using U = remove_cv_t<invoke_result_t<F, Box<T> &>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), box_);
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), box_);
        }
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) const & {
        using U = remove_cv_t<invoke_result_t<F, const Box<T> &>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), box_);
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), box_);
        }
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) && {
        using U = remove_cv_t<invoke_result_t<F, Box<T> &&>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), loia::move(box_));
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(box_));
        }
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) const && {
        using U = remove_cv_t<invoke_result_t<F, const Box<T> &&>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), loia::move(box_));
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(box_));
        }
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] constexpr Optional or_else(F &&f) && {
        static_assert(SameAs<remove_cvref_t<invoke_result_t<F>>, Optional>,
                      "Optional::or_else callback must return the same Optional type");
        return has_value() ? loia::move(*this) : loia::invoke(loia::forward<F>(f));
    }

    template <class Pred>
        requires(Invocable<Pred, const Box<T> &> && ConvertibleTo<invoke_result_t<Pred, const Box<T> &>, bool>)
    [[nodiscard]] constexpr Optional filter(Pred &&pred) && {
        if (has_value() && static_cast<bool>(loia::invoke(loia::forward<Pred>(pred), static_cast<const Box<T> &>(box_)))) {
            return loia::move(*this);
        }
        return nullopt;
    }

    template <class F>
        requires(Invocable<F, Box<T> &>)
    constexpr Optional &inspect(F &&f) & {
        if (has_value()) loia::invoke(loia::forward<F>(f), box_);
        return *this;
    }

    template <class F>
        requires(Invocable<F, const Box<T> &>)
    constexpr const Optional &inspect(F &&f) const & {
        if (has_value()) loia::invoke(loia::forward<F>(f), box_);
        return *this;
    }

    template <class F>
        requires(Invocable<F, const Box<T> &>)
    constexpr Optional &&inspect(F &&f) && {
        if (has_value()) loia::invoke(loia::forward<F>(f), static_cast<const Box<T> &>(box_));
        return loia::move(*this);
    }

    template <class F>
        requires(Invocable<F, const Box<T> &>)
    constexpr const Optional &&inspect(F &&f) const && {
        if (has_value()) loia::invoke(loia::forward<F>(f), static_cast<const Box<T> &>(box_));
        return loia::move(*this);
    }

    template <class E>
    [[nodiscard]] constexpr Expected<Box<T>, decay_t<E>> ok_or(E &&err) && {
        using ErrT = decay_t<E>;
        if (has_value()) return Expected<Box<T>, ErrT>(in_place, loia::move(box_));
        return Expected<Box<T>, ErrT>(unexpect, loia::forward<E>(err));
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] constexpr auto ok_or_else(F &&f) && {
        using RawErr = invoke_result_t<F>;
        using ErrT = conditional_t<is_void_v<RawErr>, void, decay_t<RawErr>>;
        if (has_value()) return Expected<Box<T>, ErrT>(in_place, loia::move(box_));
        if constexpr (is_void_v<ErrT>) {
            loia::invoke(loia::forward<F>(f));
            return Expected<Box<T>, ErrT>(unexpect);
        } else {
            return Expected<Box<T>, ErrT>(unexpect, loia::invoke(loia::forward<F>(f)));
        }
    }

private:
    template <class F, class... Args>
    constexpr explicit Optional(detail::OptionalTransformTag, F &&f, Args &&...args)
        : box_(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

    Box<T> box_{typename Box<T>::NicheEmptyTag{}};
};

template <class T>
struct IsTriviallyRelocatable<Optional<Box<T>>> : true_type {};

template <class T, class... Args>
    requires(!is_reference_v<T> && !is_void_v<T> && !is_array_v<T> && is_constructible_v<T, Args...>)
[[nodiscard]] Optional<Box<T>> try_make_box(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
    void *mem = loia::alloc_bytes(sizeof(T), alignof(T));
    if (mem == nullptr) return nullopt;
    auto guard = loia::make_defer([mem]() noexcept { loia::free_bytes(mem, sizeof(T), alignof(T)); });
    T *obj = loia::construct_at(static_cast<T *>(mem), loia::forward<Args>(args)...);
    guard.dismiss();
    return Box<T>::from_raw(obj);
}

} // namespace loia
