#pragma once

#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

struct NullOptT {
    struct Tag {
        explicit constexpr Tag() = default;
    };

    explicit constexpr NullOptT(Tag) noexcept {}
};

using nullopt_t = NullOptT;

inline constexpr NullOptT nullopt{NullOptT::Tag{}};

template <class T>
class Optional;

namespace detail {

template <class T>
inline constexpr bool is_optional_v = false;

template <class T>
inline constexpr bool is_optional_v<Optional<T>> = true;

struct OptionalTransformTag {};

struct OptionalLayoutAccess;

} // namespace detail

template <class T>
class Optional {
    static_assert(!is_reference_v<T>, "loia::Optional cannot hold an rvalue reference type");
    static_assert(!is_void_v<T>, "loia::Optional cannot hold void");
    static_assert(!SameAs<remove_cv_t<T>, NullOptT>, "loia::Optional cannot hold NullOptT");
    static_assert(!SameAs<remove_cv_t<T>, InPlaceT>, "loia::Optional cannot hold InPlaceT");

    template <class U>
    friend class Optional;
    friend struct detail::OptionalLayoutAccess;

public:
    using value_type = T;

    constexpr Optional() noexcept = default;

    constexpr Optional(NullOptT) noexcept {}

    constexpr Optional(const Optional &)
        requires(is_copy_constructible_v<T> && is_trivially_copy_constructible_v<T>)
    = default;

    constexpr Optional(const Optional &other) noexcept(is_nothrow_copy_constructible_v<T>)
        requires(is_copy_constructible_v<T> && !is_trivially_copy_constructible_v<T>)
        : engaged_(false) {
        if (other.engaged_) {
            construct(other.storage_.value_);
        }
    }

    Optional(const Optional &)
        requires(!is_copy_constructible_v<T>)
    = delete;

    constexpr Optional(Optional &&)
        requires(is_move_constructible_v<T> && is_trivially_move_constructible_v<T>)
    = default;

    constexpr Optional(Optional &&other) noexcept(is_nothrow_move_constructible_v<T>)
        requires(is_move_constructible_v<T> && !is_trivially_move_constructible_v<T>)
        : engaged_(false) {
        if (other.engaged_) {
            construct(loia::move(other.storage_.value_));
        }
    }

    Optional(Optional &&)
        requires(!is_move_constructible_v<T>)
    = delete;

    template <class... Args>
        requires(is_constructible_v<T, Args...>)
    constexpr explicit Optional(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>)
        : storage_(in_place, loia::forward<Args>(args)...), engaged_(true) {}

    template <class U = remove_cv_t<T>>
        requires(!SameAs<remove_cvref_t<U>, Optional> && !SameAs<remove_cvref_t<U>, InPlaceT> && !SameAs<remove_cvref_t<U>, NullOptT> &&
                 !(SameAs<remove_cv_t<T>, bool> && detail::is_optional_v<remove_cvref_t<U>>) && is_constructible_v<T, U>)
    constexpr explicit(!is_convertible_v<U, T>) Optional(U &&val) noexcept(is_nothrow_constructible_v<T, U>)
        : storage_(in_place, loia::forward<U>(val)), engaged_(true) {}

    constexpr ~Optional()
        requires(is_trivially_destructible_v<T>)
    = default;

    constexpr ~Optional() { reset(); }

    constexpr Optional &operator=(NullOptT) noexcept {
        reset();
        return *this;
    }

    constexpr Optional &operator=(const Optional &)
        requires(is_copy_constructible_v<T> && is_copy_assignable_v<T> && is_trivially_copy_constructible_v<T> &&
                 is_trivially_copy_assignable_v<T> && is_trivially_destructible_v<T>)
    = default;

    constexpr Optional &operator=(const Optional &other) noexcept(is_nothrow_copy_constructible_v<T> && is_nothrow_copy_assignable_v<T>)
        requires(is_copy_constructible_v<T> && is_copy_assignable_v<T> &&
                 !(is_trivially_copy_constructible_v<T> && is_trivially_copy_assignable_v<T> && is_trivially_destructible_v<T>) )
    {
        if (this == loia::addressof(other)) return *this;
        if (other.engaged_) {
            if (engaged_) {
                storage_.value_ = other.storage_.value_;
            } else {
                construct(other.storage_.value_);
            }
        } else {
            reset();
        }
        return *this;
    }

    Optional &operator=(const Optional &)
        requires(!(is_copy_constructible_v<T> && is_copy_assignable_v<T>) )
    = delete;

    constexpr Optional &operator=(Optional &&)
        requires(is_move_constructible_v<T> && is_move_assignable_v<T> && is_trivially_move_constructible_v<T> &&
                 is_trivially_move_assignable_v<T> && is_trivially_destructible_v<T>)
    = default;

    constexpr Optional &operator=(Optional &&other) noexcept(is_nothrow_move_constructible_v<T> && is_nothrow_move_assignable_v<T>)
        requires(is_move_constructible_v<T> && is_move_assignable_v<T> &&
                 !(is_trivially_move_constructible_v<T> && is_trivially_move_assignable_v<T> && is_trivially_destructible_v<T>) )
    {
        if (this == loia::addressof(other)) return *this;
        if (other.engaged_) {
            if (engaged_) {
                storage_.value_ = loia::move(other.storage_.value_);
            } else {
                construct(loia::move(other.storage_.value_));
            }
        } else {
            reset();
        }
        return *this;
    }

    Optional &operator=(Optional &&)
        requires(!(is_move_constructible_v<T> && is_move_assignable_v<T>) )
    = delete;

    template <class U = remove_cv_t<T>>
        requires(!SameAs<remove_cvref_t<U>, Optional> && !SameAs<remove_cvref_t<U>, NullOptT> &&
                 !(is_scalar_v<T> && SameAs<T, decay_t<U>>) && is_constructible_v<T, U> && is_assignable_v<T &, U>)
    constexpr Optional &operator=(U &&val) noexcept(is_nothrow_constructible_v<T, U> && is_nothrow_assignable_v<T &, U>) {
        if (engaged_) {
            storage_.value_ = loia::forward<U>(val);
        } else {
            construct(loia::forward<U>(val));
        }
        return *this;
    }

    [[nodiscard]] constexpr bool has_value() const noexcept { return engaged_; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept
        requires(!SameAs<remove_cv_t<T>, bool>)
    {
        return engaged_;
    }

    [[nodiscard]] constexpr T *operator->() noexcept {
        detail::debug_assert(engaged_);
        return loia::addressof(storage_.value_);
    }

    [[nodiscard]] constexpr const T *operator->() const noexcept {
        detail::debug_assert(engaged_);
        return loia::addressof(storage_.value_);
    }

    [[nodiscard]] constexpr T &operator*() & noexcept {
        detail::debug_assert(engaged_);
        return storage_.value_;
    }

    [[nodiscard]] constexpr const T &operator*() const & noexcept {
        detail::debug_assert(engaged_);
        return storage_.value_;
    }

    [[nodiscard]] constexpr T &&operator*() && noexcept {
        detail::debug_assert(engaged_);
        return loia::move(storage_.value_);
    }

    [[nodiscard]] constexpr const T &&operator*() const && noexcept {
        detail::debug_assert(engaged_);
        return loia::move(storage_.value_);
    }

    [[nodiscard]] constexpr T &value() & noexcept {
        if (!engaged_) __builtin_trap();
        return storage_.value_;
    }

    [[nodiscard]] constexpr const T &value() const & noexcept {
        if (!engaged_) __builtin_trap();
        return storage_.value_;
    }

    [[nodiscard]] constexpr T &&value() && noexcept {
        if (!engaged_) __builtin_trap();
        return loia::move(storage_.value_);
    }

    [[nodiscard]] constexpr const T &&value() const && noexcept {
        if (!engaged_) __builtin_trap();
        return loia::move(storage_.value_);
    }

    template <class U>
        requires(is_copy_constructible_v<T> && is_convertible_v<U &&, T>)
    [[nodiscard]] constexpr T value_or(U &&default_val) const & {
        return engaged_ ? storage_.value_ : static_cast<T>(loia::forward<U>(default_val));
    }

    template <class U>
        requires(is_move_constructible_v<T> && is_convertible_v<U &&, T>)
    [[nodiscard]] constexpr T value_or(U &&default_val) && {
        return engaged_ ? loia::move(storage_.value_) : static_cast<T>(loia::forward<U>(default_val));
    }

    template <class F>
        requires(is_copy_constructible_v<T> && Invocable<F> && is_convertible_v<invoke_result_t<F>, T>)
    [[nodiscard]] constexpr T value_or_else(F &&f) const & {
        return engaged_ ? storage_.value_ : static_cast<T>(loia::invoke(loia::forward<F>(f)));
    }

    template <class F>
        requires(is_move_constructible_v<T> && Invocable<F> && is_convertible_v<invoke_result_t<F>, T>)
    [[nodiscard]] constexpr T value_or_else(F &&f) && {
        return engaged_ ? loia::move(storage_.value_) : static_cast<T>(loia::invoke(loia::forward<F>(f)));
    }

    [[nodiscard]] constexpr Optional take() noexcept(is_nothrow_move_constructible_v<T>)
        requires(is_move_constructible_v<T>)
    {
        if (!engaged_) return nullopt;
        Optional out(in_place, loia::move(storage_.value_));
        reset();
        return out;
    }

    template <class... Args>
        requires(is_constructible_v<T, Args...>)
    constexpr T &emplace(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        reset();
        construct(loia::forward<Args>(args)...);
        return storage_.value_;
    }

    constexpr void reset() noexcept {
        if (engaged_) {
            loia::destroy_at(loia::addressof(storage_.value_));
            engaged_ = false;
        }
    }

    constexpr void swap(Optional &other) noexcept(is_nothrow_move_constructible_v<T> &&
                                                  noexcept(detail::adl_swap_impl::adl_swap(storage_.value_, other.storage_.value_)))
        requires(is_move_constructible_v<T>)
    {
        if (engaged_ && other.engaged_) {
            detail::adl_swap_impl::adl_swap(storage_.value_, other.storage_.value_);
        } else if (engaged_) {
            other.construct(loia::move(storage_.value_));
            reset();
        } else if (other.engaged_) {
            construct(loia::move(other.storage_.value_));
            other.reset();
        }
    }

    // Monadic operations.

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F, T &>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a loia::Optional");
        return engaged_ ? loia::invoke(loia::forward<F>(f), storage_.value_) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F, const T &>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a loia::Optional");
        return engaged_ ? loia::invoke(loia::forward<F>(f), storage_.value_) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F, T &&>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a loia::Optional");
        return engaged_ ? loia::invoke(loia::forward<F>(f), loia::move(storage_.value_)) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F, const T &&>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a loia::Optional");
        return engaged_ ? loia::invoke(loia::forward<F>(f), loia::move(storage_.value_)) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) & {
        using U = remove_cv_t<invoke_result_t<F, T &>>;
        if (!engaged_) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), storage_.value_);
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) const & {
        using U = remove_cv_t<invoke_result_t<F, const T &>>;
        if (!engaged_) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), storage_.value_);
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) && {
        using U = remove_cv_t<invoke_result_t<F, T &&>>;
        if (!engaged_) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(storage_.value_));
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) const && {
        using U = remove_cv_t<invoke_result_t<F, const T &&>>;
        if (!engaged_) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(storage_.value_));
    }

    template <class F>
        requires(is_copy_constructible_v<T> && Invocable<F>)
    [[nodiscard]] constexpr Optional or_else(F &&f) const & {
        static_assert(SameAs<remove_cvref_t<invoke_result_t<F>>, Optional>,
                      "Optional::or_else callback must return the same Optional type");
        return engaged_ ? *this : loia::invoke(loia::forward<F>(f));
    }

    template <class F>
        requires(is_move_constructible_v<T> && Invocable<F>)
    [[nodiscard]] constexpr Optional or_else(F &&f) && {
        static_assert(SameAs<remove_cvref_t<invoke_result_t<F>>, Optional>,
                      "Optional::or_else callback must return the same Optional type");
        return engaged_ ? loia::move(*this) : loia::invoke(loia::forward<F>(f));
    }

private:
    union Storage {
        char dummy_;
        T value_;

        constexpr Storage() noexcept : dummy_(0) {}

        template <class... Args>
        constexpr explicit Storage(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>)
            : value_(loia::forward<Args>(args)...) {}

        template <class F, class Arg>
        constexpr explicit Storage(detail::OptionalTransformTag, F &&f, Arg &&arg)
            : value_(loia::invoke(loia::forward<F>(f), loia::forward<Arg>(arg))) {}

        constexpr Storage(const Storage &)
            requires(is_trivially_copy_constructible_v<T>)
        = default;
        constexpr Storage(Storage &&)
            requires(is_trivially_move_constructible_v<T>)
        = default;
        constexpr Storage &operator=(const Storage &)
            requires(is_trivially_copy_assignable_v<T>)
        = default;
        constexpr Storage &operator=(Storage &&)
            requires(is_trivially_move_assignable_v<T>)
        = default;

        constexpr ~Storage()
            requires(is_trivially_destructible_v<T>)
        = default;

        constexpr ~Storage() {}
    };

    template <class F, class Arg>
    constexpr explicit Optional(detail::OptionalTransformTag tag, F &&f, Arg &&arg)
        : storage_(tag, loia::forward<F>(f), loia::forward<Arg>(arg)), engaged_(true) {}

    template <class... Args>
    constexpr void construct(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        if consteval {
            if constexpr (is_trivially_destructible_v<T> && is_trivially_move_assignable_v<T>) {
                storage_ = Storage(in_place, loia::forward<Args>(args)...);
                engaged_ = true;
                return;
            }
        }
        loia::construct_at(loia::addressof(storage_.value_), loia::forward<Args>(args)...);
        engaged_ = true;
    }

    Storage storage_{};
    bool engaged_ = false;
};

template <class T>
class Optional<T &> {
    static_assert(!is_void_v<T>, "loia::Optional cannot hold a reference to void");
    static_assert(!SameAs<remove_cv_t<T>, NullOptT>, "loia::Optional cannot hold NullOptT");
    static_assert(!SameAs<remove_cv_t<T>, InPlaceT>, "loia::Optional cannot hold InPlaceT");

    template <class U>
    friend class Optional;

public:
    using value_type = remove_cv_t<T>;

    constexpr Optional() noexcept = default;

    constexpr Optional(NullOptT) noexcept {}

    constexpr Optional(const Optional &) noexcept = default;
    constexpr Optional(Optional &&) noexcept = default;
    constexpr Optional &operator=(const Optional &) noexcept = default;
    constexpr Optional &operator=(Optional &&) noexcept = default;
    constexpr ~Optional() = default;

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    constexpr Optional(Optional<U &> other) noexcept : ptr_(other.ptr_) {}

    template <class U>
        requires(is_lvalue_reference_v<U> && is_convertible_v<U, T &> && !reference_converts_from_temporary_v<T &, U>)
    constexpr explicit Optional(InPlaceT, U &&u [[clang::lifetimebound]]) noexcept(noexcept(static_cast<T &>(loia::declval<U>())))
        : ptr_(loia::addressof(static_cast<T &>(loia::forward<U>(u)))) {}

    template <class U>
        requires(!is_lvalue_reference_v<U> || reference_converts_from_temporary_v<T &, U>)
    Optional(InPlaceT, U &&) = delete;

    template <class U>
        requires(!SameAs<remove_cvref_t<U>, Optional> && !SameAs<remove_cvref_t<U>, InPlaceT> && !SameAs<remove_cvref_t<U>, NullOptT> &&
                 !detail::is_optional_v<remove_cvref_t<U>> && is_lvalue_reference_v<U> && is_convertible_v<U, T &> &&
                 !reference_converts_from_temporary_v<T &, U>)
    constexpr Optional(U &&u [[clang::lifetimebound]]) noexcept(noexcept(static_cast<T &>(loia::declval<U>())))
        : ptr_(loia::addressof(static_cast<T &>(loia::forward<U>(u)))) {}

    template <class U>
        requires(!SameAs<remove_cvref_t<U>, Optional> && !SameAs<remove_cvref_t<U>, InPlaceT> && !SameAs<remove_cvref_t<U>, NullOptT> &&
                 !detail::is_optional_v<remove_cvref_t<U>> && (!is_lvalue_reference_v<U> || reference_converts_from_temporary_v<T &, U>) )
    Optional(U &&) = delete;

    constexpr Optional &operator=(NullOptT) noexcept {
        ptr_ = nullptr;
        return *this;
    }

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    constexpr Optional &operator=(Optional<U &> other) noexcept {
        ptr_ = other.ptr_;
        return *this;
    }

    [[nodiscard]] constexpr bool has_value() const noexcept { return ptr_ != nullptr; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept
        requires(!SameAs<remove_cv_t<T>, bool>)
    {
        return ptr_ != nullptr;
    }

    [[nodiscard]] constexpr T *operator->() const noexcept {
        detail::debug_assert(ptr_ != nullptr);
        return ptr_;
    }

    [[nodiscard]] constexpr T &operator*() const noexcept {
        detail::debug_assert(ptr_ != nullptr);
        return *ptr_;
    }

    [[nodiscard]] constexpr T &value() const noexcept {
        if (ptr_ == nullptr) __builtin_trap();
        return *ptr_;
    }

    template <class U = remove_cv_t<T>>
        requires(is_constructible_v<remove_cv_t<T>, T &> && is_convertible_v<U &&, remove_cv_t<T>>)
    [[nodiscard]] constexpr remove_cv_t<T> value_or(U &&default_val) const {
        return ptr_ != nullptr ? static_cast<remove_cv_t<T>>(*ptr_) : static_cast<remove_cv_t<T>>(loia::forward<U>(default_val));
    }

    template <class F>
        requires(is_constructible_v<remove_cv_t<T>, T &> && Invocable<F> && is_convertible_v<invoke_result_t<F>, remove_cv_t<T>>)
    [[nodiscard]] constexpr remove_cv_t<T> value_or_else(F &&f) const {
        return ptr_ != nullptr ? static_cast<remove_cv_t<T>>(*ptr_) : static_cast<remove_cv_t<T>>(loia::invoke(loia::forward<F>(f)));
    }

    [[nodiscard]] constexpr Optional take() noexcept {
        Optional out = *this;
        ptr_ = nullptr;
        return out;
    }

    template <class U>
        requires(is_lvalue_reference_v<U> && is_convertible_v<U, T &> && !reference_converts_from_temporary_v<T &, U>)
    constexpr T &emplace(U &&u [[clang::lifetimebound]]) noexcept(noexcept(static_cast<T &>(loia::declval<U>()))) {
        T &ref = static_cast<T &>(loia::forward<U>(u));
        ptr_ = loia::addressof(ref);
        return *ptr_;
    }

    template <class U>
        requires(!is_lvalue_reference_v<U> || reference_converts_from_temporary_v<T &, U>)
    T &emplace(U &&) = delete;

    constexpr void reset() noexcept { ptr_ = nullptr; }

    constexpr void swap(Optional &other) noexcept { loia::swap(ptr_, other.ptr_); }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) const {
        using Result = remove_cvref_t<invoke_result_t<F, T &>>;
        static_assert(detail::is_optional_v<Result>, "Optional::and_then callback must return a loia::Optional");
        return ptr_ != nullptr ? loia::invoke(loia::forward<F>(f), *ptr_) : Result{};
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) const {
        using U = remove_cv_t<invoke_result_t<F, T &>>;
        if (ptr_ == nullptr) return Optional<U>{};
        return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), *ptr_);
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] constexpr Optional or_else(F &&f) const {
        static_assert(SameAs<remove_cvref_t<invoke_result_t<F>>, Optional>,
                      "Optional::or_else callback must return the same Optional type");
        return ptr_ != nullptr ? *this : loia::invoke(loia::forward<F>(f));
    }

private:
    template <class F, class Arg>
    constexpr explicit Optional(detail::OptionalTransformTag, F &&f, Arg &&arg)
        : ptr_(loia::addressof(loia::invoke(loia::forward<F>(f), loia::forward<Arg>(arg)))) {
        static_assert(is_lvalue_reference_v<invoke_result_t<F, Arg>>, "Optional<T &>::transform cannot bind a temporary");
    }

    T *ptr_ = nullptr;
};

template <class T>
Optional(T) -> Optional<T>;

template <class T, class U>
    requires requires(const Optional<T> &a, const Optional<U> &b) {
        { *a == *b } -> ConvertibleTo<bool>;
    }
[[nodiscard]] constexpr bool operator==(const Optional<T> &lhs, const Optional<U> &rhs) {
    if (lhs.has_value() != rhs.has_value()) return false;
    return !lhs.has_value() || static_cast<bool>(*lhs == *rhs);
}

template <class T, class U>
    requires requires(const Optional<T> &a, const Optional<U> &b) {
        { *a == *b } -> ConvertibleTo<bool>;
    }
[[nodiscard]] constexpr bool operator!=(const Optional<T> &lhs, const Optional<U> &rhs) {
    return !(lhs == rhs);
}

template <class T>
[[nodiscard]] constexpr bool operator==(const Optional<T> &opt, NullOptT) noexcept {
    return !opt.has_value();
}

template <class T>
[[nodiscard]] constexpr bool operator==(NullOptT, const Optional<T> &opt) noexcept {
    return !opt.has_value();
}

template <class T>
[[nodiscard]] constexpr bool operator!=(const Optional<T> &opt, NullOptT) noexcept {
    return opt.has_value();
}

template <class T>
[[nodiscard]] constexpr bool operator!=(NullOptT, const Optional<T> &opt) noexcept {
    return opt.has_value();
}

template <class T, class U>
    requires(!detail::is_optional_v<U> && !SameAs<U, NullOptT> &&
             requires(const Optional<T> &a, const U &b) {
                 { *a == b } -> ConvertibleTo<bool>;
             })
[[nodiscard]] constexpr bool operator==(const Optional<T> &opt, const U &val) {
    return opt.has_value() && static_cast<bool>(*opt == val);
}

template <class T, class U>
    requires(!detail::is_optional_v<T> && !SameAs<T, NullOptT> &&
             requires(const T &a, const Optional<U> &b) {
                 { a == *b } -> ConvertibleTo<bool>;
             })
[[nodiscard]] constexpr bool operator==(const T &val, const Optional<U> &opt) {
    return opt.has_value() && static_cast<bool>(val == *opt);
}

template <class T, class U>
    requires(!detail::is_optional_v<U> && !SameAs<U, NullOptT> &&
             requires(const Optional<T> &a, const U &b) {
                 { *a == b } -> ConvertibleTo<bool>;
             })
[[nodiscard]] constexpr bool operator!=(const Optional<T> &opt, const U &val) {
    return !(opt == val);
}

template <class T, class U>
    requires(!detail::is_optional_v<T> && !SameAs<T, NullOptT> &&
             requires(const T &a, const Optional<U> &b) {
                 { a == *b } -> ConvertibleTo<bool>;
             })
[[nodiscard]] constexpr bool operator!=(const T &val, const Optional<U> &opt) {
    return !(val == opt);
}

template <class T>
constexpr void swap(Optional<T> &lhs, Optional<T> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class T>
struct IsTriviallyRelocatable<Optional<T>> : bool_constant<is_trivially_relocatable_v<T>> {};

template <class T>
struct IsTriviallyRelocatable<Optional<T &>> : true_type {};

} // namespace loia
