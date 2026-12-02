#pragma once

#include "base/alloc.h"
#include "base/optional.h"
#include "base/traits.h"
#include "base/utility.h"

namespace base {

// Non-null, deep-const single-object owning heap pointer.
// Moved-from instances are in a destroy-only state until reassigned or destroyed.
template <class T>
struct Box {
    static_assert(!is_reference_v<T>, "base::Box cannot hold a reference type");
    static_assert(!is_void_v<T>, "base::Box cannot hold void");
    static_assert(!is_array_v<T>, "base::Box cannot hold an array type");

    friend class Optional<Box<T>>;

    using element_type = T;

    Box() = delete;

    // Adopts a non-null pointer allocated via base::alloc_bytes(sizeof(T), alignof(T))
    // whose dynamic type is exactly T.
    [[nodiscard]] static constexpr Box from_raw(T *ptr) noexcept {
        detail::debug_assert(ptr != nullptr);
        return Box(ptr);
    }

    Box(const Box &) = delete;
    Box &operator=(const Box &) = delete;

    constexpr Box(Box &&other) noexcept : ptr_(base::exchange(other.ptr_, nullptr)) {}

    Box &operator=(Box &&other) noexcept {
        if (this != base::addressof(other)) {
            T *old = base::exchange(ptr_, base::exchange(other.ptr_, nullptr));
            if (old != nullptr) {
                base::destroy_at(old);
                base::free_bytes(const_cast<void *>(static_cast<const void *>(old)), sizeof(T), alignof(T));
            }
        }
        return *this;
    }

    ~Box() noexcept { destroy_owned(); }

    [[nodiscard]] constexpr T *into_raw() && noexcept {
        detail::debug_assert(ptr_ != nullptr);
        return base::exchange(ptr_, nullptr);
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

    constexpr void swap(Box &other) noexcept { base::swap(ptr_, other.ptr_); }

private:
    struct NicheEmptyTag {};

    constexpr explicit Box(NicheEmptyTag) noexcept : ptr_(nullptr) {}

    constexpr explicit Box(T *ptr) noexcept : ptr_(ptr) {}

    void destroy_owned() noexcept {
        T *old = base::exchange(ptr_, nullptr);
        if (old != nullptr) {
            base::destroy_at(old);
            base::free_bytes(const_cast<void *>(static_cast<const void *>(old)), sizeof(T), alignof(T));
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
    void *mem = base::alloc_bytes(sizeof(T), alignof(T));
    if (mem == nullptr) base::oom_abort();
    auto guard = base::make_defer([mem]() noexcept { base::free_bytes(mem, sizeof(T), alignof(T)); });
    T *obj = base::construct_at(static_cast<T *>(mem), base::forward<Args>(args)...);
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

    constexpr Optional(Box<T> &&box) noexcept : box_(base::move(box)) {}

    constexpr explicit Optional(InPlaceT, Box<T> &&box) noexcept : box_(base::move(box)) {}

    template <class... Args>
        requires(is_constructible_v<T, Args...> && !(sizeof...(Args) == 1 && (SameAs<remove_cvref_t<Args>, Box<T>> && ...)))
    explicit Optional(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>)
        : box_(base::make_box<T>(base::forward<Args>(args)...)) {}

    ~Optional() noexcept = default;

    Optional &operator=(NullOptT) noexcept {
        reset();
        return *this;
    }

    Optional &operator=(Box<T> &&box) noexcept {
        box_ = base::move(box);
        return *this;
    }

    Optional &operator=(Optional &&other) noexcept = default;

    [[nodiscard]] constexpr bool has_value() const noexcept { return box_.ptr_ != nullptr; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return box_.ptr_ != nullptr; }

    [[nodiscard]] constexpr Box<T> *operator->() noexcept {
        detail::debug_assert(box_.ptr_ != nullptr);
        return base::addressof(box_);
    }

    [[nodiscard]] constexpr const Box<T> *operator->() const noexcept {
        detail::debug_assert(box_.ptr_ != nullptr);
        return base::addressof(box_);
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
        return base::move(box_);
    }

    [[nodiscard]] constexpr const Box<T> &&operator*() const && noexcept {
        detail::debug_assert(box_.ptr_ != nullptr);
        return base::move(box_);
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
        return base::move(box_);
    }

    [[nodiscard]] constexpr const Box<T> &&value() const && noexcept {
        if (box_.ptr_ == nullptr) __builtin_trap();
        return base::move(box_);
    }

    template <class U>
        requires(is_convertible_v<U &&, Box<T>>)
    [[nodiscard]] constexpr Box<T> value_or(U &&default_val) && {
        return has_value() ? base::move(box_) : static_cast<Box<T>>(base::forward<U>(default_val));
    }

    template <class F>
        requires(Invocable<F> && is_convertible_v<invoke_result_t<F>, Box<T>>)
    [[nodiscard]] constexpr Box<T> value_or_else(F &&f) && {
        return has_value() ? base::move(box_) : static_cast<Box<T>>(base::invoke(base::forward<F>(f)));
    }

    [[nodiscard]] constexpr Optional take() noexcept { return Optional(base::move(*this)); }

    Box<T> &emplace(Box<T> &&box) noexcept {
        box_ = base::move(box);
        return box_;
    }

    template <class... Args>
        requires(is_constructible_v<T, Args...> && !(sizeof...(Args) == 1 && (SameAs<remove_cvref_t<Args>, Box<T>> && ...)))
    Box<T> &emplace(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        box_ = base::make_box<T>(base::forward<Args>(args)...);
        return box_;
    }

    void reset() noexcept { box_.destroy_owned(); }

    constexpr void swap(Optional &other) noexcept { box_.swap(other.box_); }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F, Box<T> &>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a base::Optional");
        return has_value() ? base::invoke(base::forward<F>(f), box_) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F, const Box<T> &>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a base::Optional");
        return has_value() ? base::invoke(base::forward<F>(f), box_) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F, Box<T> &&>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a base::Optional");
        return has_value() ? base::invoke(base::forward<F>(f), base::move(box_)) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F, const Box<T> &&>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a base::Optional");
        return has_value() ? base::invoke(base::forward<F>(f), base::move(box_)) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) & {
        using U = remove_cv_t<invoke_result_t<F, Box<T> &>>;
        if (!has_value()) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, base::forward<F>(f), box_);
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) const & {
        using U = remove_cv_t<invoke_result_t<F, const Box<T> &>>;
        if (!has_value()) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, base::forward<F>(f), box_);
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) && {
        using U = remove_cv_t<invoke_result_t<F, Box<T> &&>>;
        if (!has_value()) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, base::forward<F>(f), base::move(box_));
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) const && {
        using U = remove_cv_t<invoke_result_t<F, const Box<T> &&>>;
        if (!has_value()) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, base::forward<F>(f), base::move(box_));
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] constexpr Optional or_else(F &&f) && {
        static_assert(SameAs<remove_cvref_t<invoke_result_t<F>>, Optional>,
                      "Optional::or_else callback must return the same Optional type");
        return has_value() ? base::move(*this) : base::invoke(base::forward<F>(f));
    }

private:
    template <class F, class Arg>
    constexpr explicit Optional(detail::OptionalTransformTag, F &&f, Arg &&arg)
        : box_(base::invoke(base::forward<F>(f), base::forward<Arg>(arg))) {}

    Box<T> box_{typename Box<T>::NicheEmptyTag{}};
};

template <class T>
struct IsTriviallyRelocatable<Optional<Box<T>>> : true_type {};

template <class T, class... Args>
    requires(!is_reference_v<T> && !is_void_v<T> && !is_array_v<T> && is_constructible_v<T, Args...>)
[[nodiscard]] Optional<Box<T>> try_make_box(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
    void *mem = base::alloc_bytes(sizeof(T), alignof(T));
    if (mem == nullptr) return nullopt;
    auto guard = base::make_defer([mem]() noexcept { base::free_bytes(mem, sizeof(T), alignof(T)); });
    T *obj = base::construct_at(static_cast<T *>(mem), base::forward<Args>(args)...);
    guard.dismiss();
    return Box<T>::from_raw(obj);
}

} // namespace base
