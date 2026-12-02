#pragma once

#include "base/optional.h"
#include "base/traits.h"
#include "base/utility.h"

namespace base {

struct UnexpectT {
    explicit constexpr UnexpectT() = default;
};

using unexpect_t = UnexpectT;

inline constexpr UnexpectT unexpect{};

template <class E>
class Unexpected {
    static_assert(!is_reference_v<E>, "base::Unexpected cannot hold a reference type");
    static_assert(!is_void_v<E>, "base::Unexpected cannot hold void");

public:
    using error_type = E;

    constexpr Unexpected(const Unexpected &) = default;
    constexpr Unexpected(Unexpected &&) = default;
    constexpr Unexpected &operator=(const Unexpected &) = default;
    constexpr Unexpected &operator=(Unexpected &&) = default;

    template <class Err = E>
        requires(!SameAs<remove_cvref_t<Err>, Unexpected> && !SameAs<remove_cvref_t<Err>, InPlaceT> && is_constructible_v<E, Err>)
    constexpr explicit Unexpected(Err &&err) noexcept(is_nothrow_constructible_v<E, Err>) : err_(base::forward<Err>(err)) {}

    template <class... Args>
        requires(is_constructible_v<E, Args...>)
    constexpr explicit Unexpected(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
        : err_(base::forward<Args>(args)...) {}

    [[nodiscard]] constexpr E &error() & noexcept { return err_; }

    [[nodiscard]] constexpr const E &error() const & noexcept { return err_; }

    [[nodiscard]] constexpr E &&error() && noexcept { return base::move(err_); }

    [[nodiscard]] constexpr const E &&error() const && noexcept { return base::move(err_); }

    constexpr void swap(Unexpected &other) noexcept(noexcept(detail::adl_swap_impl::adl_swap(err_, other.err_))) {
        detail::adl_swap_impl::adl_swap(err_, other.err_);
    }

    template <class E2>
        requires requires(const E &a, const E2 &b) {
            { a == b } -> ConvertibleTo<bool>;
        }
    friend constexpr bool operator==(const Unexpected &lhs, const Unexpected<E2> &rhs) {
        return static_cast<bool>(lhs.err_ == rhs.error());
    }

    template <class E2>
        requires requires(const E &a, const E2 &b) {
            { a == b } -> ConvertibleTo<bool>;
        }
    friend constexpr bool operator!=(const Unexpected &lhs, const Unexpected<E2> &rhs) {
        return !(lhs == rhs);
    }

private:
    E err_;
};

template <class E>
Unexpected(E) -> Unexpected<E>;

template <class E>
constexpr void swap(Unexpected<E> &lhs, Unexpected<E> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

struct OkTag {
    explicit constexpr OkTag() = default;
};

template <class T>
class Ok {
    static_assert(!is_reference_v<T>, "base::Ok cannot hold a reference type");
    static_assert(!is_void_v<T>, "base::Ok cannot hold void");

public:
    using value_type = T;

    constexpr Ok(const Ok &) = default;
    constexpr Ok(Ok &&) = default;
    constexpr Ok &operator=(const Ok &) = default;
    constexpr Ok &operator=(Ok &&) = default;

    template <class U = T>
        requires(!SameAs<remove_cvref_t<U>, Ok> && !SameAs<remove_cvref_t<U>, InPlaceT> && is_constructible_v<T, U>)
    constexpr explicit Ok(U &&val) noexcept(is_nothrow_constructible_v<T, U>) : val_(base::forward<U>(val)) {}

    template <class... Args>
        requires(is_constructible_v<T, Args...>)
    constexpr explicit Ok(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) : val_(base::forward<Args>(args)...) {}

    [[nodiscard]] constexpr T &value() & noexcept { return val_; }

    [[nodiscard]] constexpr const T &value() const & noexcept { return val_; }

    [[nodiscard]] constexpr T &&value() && noexcept { return base::move(val_); }

    [[nodiscard]] constexpr const T &&value() const && noexcept { return base::move(val_); }

    constexpr void swap(Ok &other) noexcept(noexcept(detail::adl_swap_impl::adl_swap(val_, other.val_))) {
        detail::adl_swap_impl::adl_swap(val_, other.val_);
    }

    template <class T2>
        requires requires(const T &a, const T2 &b) {
            { a == b } -> ConvertibleTo<bool>;
        }
    friend constexpr bool operator==(const Ok &lhs, const Ok<T2> &rhs) {
        return static_cast<bool>(lhs.val_ == rhs.value());
    }

    template <class T2>
        requires requires(const T &a, const T2 &b) {
            { a == b } -> ConvertibleTo<bool>;
        }
    friend constexpr bool operator!=(const Ok &lhs, const Ok<T2> &rhs) {
        return !(lhs == rhs);
    }

private:
    T val_;
};

template <class T>
Ok(T) -> Ok<T>;

template <class T>
constexpr void swap(Ok<T> &lhs, Ok<T> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

[[nodiscard]] constexpr OkTag ok() noexcept { return OkTag{}; }

template <class T>
    requires(!is_void_v<decay_t<T>> && is_constructible_v<decay_t<T>, T>)
[[nodiscard]] constexpr Ok<decay_t<T>> ok(T &&v) noexcept(is_nothrow_constructible_v<decay_t<T>, T>) {
    return Ok<decay_t<T>>(base::forward<T>(v));
}

template <class E>
    requires(!is_void_v<decay_t<E>> && is_constructible_v<decay_t<E>, E>)
[[nodiscard]] constexpr Unexpected<decay_t<E>> err(E &&e) noexcept(is_nothrow_constructible_v<decay_t<E>, E>) {
    return Unexpected<decay_t<E>>(base::forward<E>(e));
}

template <class T, class E>
class Expected;

namespace detail {

template <class T>
inline constexpr bool is_unexpected_v = false;

template <class E>
inline constexpr bool is_unexpected_v<Unexpected<E>> = true;

template <class T>
inline constexpr bool is_ok_v = false;

template <class T>
inline constexpr bool is_ok_v<Ok<T>> = true;

template <class T>
inline constexpr bool is_expected_v = false;

template <class T, class E>
inline constexpr bool is_expected_v<Expected<T, E>> = true;

template <class Exp, class T>
inline constexpr bool is_expected_of_t_v = false;

template <class T, class E>
inline constexpr bool is_expected_of_t_v<Expected<T, E>, T> = true;

struct ExpectedUninitTag {};

struct ExpectedTransformValTag {};

struct ExpectedTransformErrTag {};

} // namespace detail

template <class T, class E>
class [[nodiscard]] Expected {
    static_assert(!is_reference_v<T>, "base::Expected value type cannot be an rvalue reference");
    static_assert(!SameAs<remove_cv_t<T>, InPlaceT>, "base::Expected value type cannot be InPlaceT");
    static_assert(!SameAs<remove_cv_t<T>, UnexpectT>, "base::Expected value type cannot be UnexpectT");
    static_assert(!SameAs<remove_cv_t<T>, OkTag>, "base::Expected value type cannot be OkTag");
    static_assert(!detail::is_ok_v<remove_cv_t<T>>, "base::Expected value type cannot be Ok");
    static_assert(!detail::is_unexpected_v<remove_cv_t<T>>, "base::Expected value type cannot be Unexpected");
    static_assert(!is_reference_v<E> && !is_void_v<E>, "base::Expected error type must be a non-void object type");

    template <class T2, class E2>
    friend class Expected;

    static constexpr bool kCanCopyAssign = is_copy_constructible_v<T> && is_copy_assignable_v<T> && is_copy_constructible_v<E> &&
                                           is_copy_assignable_v<E> &&
                                           (is_nothrow_move_constructible_v<T> || is_nothrow_move_constructible_v<E>);

    static constexpr bool kTrivialCopyAssign =
        kCanCopyAssign && is_trivially_copy_constructible_v<T> && is_trivially_copy_assignable_v<T> && is_trivially_destructible_v<T> &&
        is_trivially_copy_constructible_v<E> && is_trivially_copy_assignable_v<E> && is_trivially_destructible_v<E>;

    static constexpr bool kCanMoveAssign = is_move_constructible_v<T> && is_move_assignable_v<T> && is_move_constructible_v<E> &&
                                           is_move_assignable_v<E> &&
                                           (is_nothrow_move_constructible_v<T> || is_nothrow_move_constructible_v<E>);

    static constexpr bool kTrivialMoveAssign =
        kCanMoveAssign && is_trivially_move_constructible_v<T> && is_trivially_move_assignable_v<T> && is_trivially_destructible_v<T> &&
        is_trivially_move_constructible_v<E> && is_trivially_move_assignable_v<E> && is_trivially_destructible_v<E>;

public:
    using value_type = T;
    using error_type = E;
    using unexpected_type = Unexpected<E>;

    Expected() = delete;

    constexpr Expected(const Expected &)
        requires(is_copy_constructible_v<T> && is_copy_constructible_v<E> && is_trivially_copy_constructible_v<T> &&
                 is_trivially_copy_constructible_v<E>)
    = default;

    constexpr Expected(const Expected &other) noexcept(is_nothrow_copy_constructible_v<T> && is_nothrow_copy_constructible_v<E>)
        requires(is_copy_constructible_v<T> && is_copy_constructible_v<E> &&
                 !(is_trivially_copy_constructible_v<T> && is_trivially_copy_constructible_v<E>) )
        : storage_(detail::ExpectedUninitTag{}), has_val_(other.has_val_) {
        if (other.has_val_) {
            construct_val(other.storage_.val_);
        } else {
            construct_err(other.storage_.err_);
        }
    }

    Expected(const Expected &)
        requires(!(is_copy_constructible_v<T> && is_copy_constructible_v<E>) )
    = delete;

    constexpr Expected(Expected &&)
        requires(is_move_constructible_v<T> && is_move_constructible_v<E> && is_trivially_move_constructible_v<T> &&
                 is_trivially_move_constructible_v<E>)
    = default;

    constexpr Expected(Expected &&other) noexcept(is_nothrow_move_constructible_v<T> && is_nothrow_move_constructible_v<E>)
        requires(is_move_constructible_v<T> && is_move_constructible_v<E> &&
                 !(is_trivially_move_constructible_v<T> && is_trivially_move_constructible_v<E>) )
        : storage_(detail::ExpectedUninitTag{}), has_val_(other.has_val_) {
        if (other.has_val_) {
            construct_val(base::move(other.storage_.val_));
        } else {
            construct_err(base::move(other.storage_.err_));
        }
    }

    Expected(Expected &&)
        requires(!(is_move_constructible_v<T> && is_move_constructible_v<E>) )
    = delete;

    template <class... Args>
        requires(is_constructible_v<T, Args...>)
    constexpr explicit Expected(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>)
        : storage_(in_place, base::forward<Args>(args)...), has_val_(true) {}

    template <class... Args>
        requires(is_constructible_v<E, Args...>)
    constexpr explicit Expected(UnexpectT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
        : storage_(unexpect, base::forward<Args>(args)...), has_val_(false) {}

    template <class G>
        requires(is_constructible_v<E, const G &>)
    constexpr explicit(!is_convertible_v<const G &, E>) Expected(const Unexpected<G> &u) noexcept(is_nothrow_constructible_v<E, const G &>)
        : storage_(unexpect, u.error()), has_val_(false) {}

    template <class G>
        requires(is_constructible_v<E, G>)
    constexpr explicit(!is_convertible_v<G, E>) Expected(Unexpected<G> &&u) noexcept(is_nothrow_constructible_v<E, G>)
        : storage_(unexpect, base::move(u.error())), has_val_(false) {}

    template <class U>
        requires(is_constructible_v<T, const U &>)
    constexpr explicit(!is_convertible_v<const U &, T>) Expected(const Ok<U> &o) noexcept(is_nothrow_constructible_v<T, const U &>)
        : storage_(in_place, o.value()), has_val_(true) {}

    template <class U>
        requires(is_constructible_v<T, U>)
    constexpr explicit(!is_convertible_v<U, T>) Expected(Ok<U> &&o) noexcept(is_nothrow_constructible_v<T, U>)
        : storage_(in_place, base::move(o.value())), has_val_(true) {}

    template <class U = remove_cv_t<T>>
        requires(!SameAs<remove_cvref_t<U>, Expected> && !SameAs<remove_cvref_t<U>, InPlaceT> && !SameAs<remove_cvref_t<U>, UnexpectT> &&
                 !SameAs<remove_cvref_t<U>, OkTag> && !detail::is_ok_v<remove_cvref_t<U>> && !detail::is_unexpected_v<remove_cvref_t<U>> &&
                 !(SameAs<remove_cv_t<T>, bool> && detail::is_expected_v<remove_cvref_t<U>>) && is_constructible_v<T, U>)
    constexpr explicit(!is_convertible_v<U, T>) Expected(U &&val) noexcept(is_nothrow_constructible_v<T, U>)
        : storage_(in_place, base::forward<U>(val)), has_val_(true) {}

    constexpr ~Expected()
        requires(is_trivially_destructible_v<T> && is_trivially_destructible_v<E>)
    = default;

    constexpr ~Expected() { destroy_active(); }

    constexpr Expected &operator=(const Expected &)
        requires(kTrivialCopyAssign)
    = default;

    constexpr Expected &operator=(const Expected &other) noexcept(is_nothrow_copy_constructible_v<T> && is_nothrow_copy_assignable_v<T> &&
                                                                  is_nothrow_copy_constructible_v<E> && is_nothrow_copy_assignable_v<E>)
        requires(kCanCopyAssign && !kTrivialCopyAssign)
    {
        if (this == base::addressof(other)) return *this;
        if (has_val_ && other.has_val_) {
            storage_.val_ = other.storage_.val_;
        } else if (has_val_) {
            reinit_err(other.storage_.err_);
        } else if (other.has_val_) {
            reinit_val(other.storage_.val_);
        } else {
            storage_.err_ = other.storage_.err_;
        }
        return *this;
    }

    Expected &operator=(const Expected &)
        requires(!kCanCopyAssign)
    = delete;

    constexpr Expected &operator=(Expected &&)
        requires(kTrivialMoveAssign)
    = default;

    constexpr Expected &operator=(Expected &&other) noexcept(is_nothrow_move_constructible_v<T> && is_nothrow_move_assignable_v<T> &&
                                                             is_nothrow_move_constructible_v<E> && is_nothrow_move_assignable_v<E>)
        requires(kCanMoveAssign && !kTrivialMoveAssign)
    {
        if (this == base::addressof(other)) return *this;
        if (has_val_ && other.has_val_) {
            storage_.val_ = base::move(other.storage_.val_);
        } else if (has_val_) {
            reinit_err(base::move(other.storage_.err_));
        } else if (other.has_val_) {
            reinit_val(base::move(other.storage_.val_));
        } else {
            storage_.err_ = base::move(other.storage_.err_);
        }
        return *this;
    }

    Expected &operator=(Expected &&)
        requires(!kCanMoveAssign)
    = delete;

    template <class U = remove_cv_t<T>>
        requires(!SameAs<remove_cvref_t<U>, Expected> && !SameAs<remove_cvref_t<U>, OkTag> && !detail::is_ok_v<remove_cvref_t<U>> &&
                 !detail::is_unexpected_v<remove_cvref_t<U>> && is_constructible_v<T, U> && is_assignable_v<T &, U> &&
                 is_nothrow_move_constructible_v<T>)
    constexpr Expected &operator=(U &&val) noexcept(is_nothrow_constructible_v<T, U> && is_nothrow_assignable_v<T &, U>) {
        if (has_val_) {
            storage_.val_ = base::forward<U>(val);
        } else {
            // Stage tmp before destroying storage_.err_ so aliased arguments like `x = x.error()` remain alive.
            T tmp(base::forward<U>(val));
            base::destroy_at(base::addressof(storage_.err_));
            construct_val(base::move(tmp));
            has_val_ = true;
        }
        return *this;
    }

    template <class U>
        requires(is_constructible_v<T, const U &> && is_assignable_v<T &, const U &> &&
                 (is_nothrow_constructible_v<T, const U &> || is_nothrow_move_constructible_v<T> || is_nothrow_move_constructible_v<E>) )
    constexpr Expected &operator=(const Ok<U> &o) noexcept(is_nothrow_constructible_v<T, const U &> &&
                                                           is_nothrow_assignable_v<T &, const U &>) {
        if (has_val_) {
            storage_.val_ = o.value();
        } else {
            reinit_val(o.value());
        }
        return *this;
    }

    template <class U>
        requires(is_constructible_v<T, U> && is_assignable_v<T &, U> &&
                 (is_nothrow_constructible_v<T, U> || is_nothrow_move_constructible_v<T> || is_nothrow_move_constructible_v<E>) )
    constexpr Expected &operator=(Ok<U> &&o) noexcept(is_nothrow_constructible_v<T, U> && is_nothrow_assignable_v<T &, U>) {
        if (has_val_) {
            storage_.val_ = base::move(o.value());
        } else {
            reinit_val(base::move(o.value()));
        }
        return *this;
    }

    template <class G>
        requires(is_constructible_v<E, const G &> && is_assignable_v<E &, const G &> &&
                 (is_nothrow_constructible_v<E, const G &> || is_nothrow_move_constructible_v<E> || is_nothrow_move_constructible_v<T>) )
    constexpr Expected &operator=(const Unexpected<G> &u) noexcept(is_nothrow_constructible_v<E, const G &> &&
                                                                   is_nothrow_assignable_v<E &, const G &>) {
        if (has_val_) {
            reinit_err(u.error());
        } else {
            storage_.err_ = u.error();
        }
        return *this;
    }

    template <class G>
        requires(is_constructible_v<E, G> && is_assignable_v<E &, G> &&
                 (is_nothrow_constructible_v<E, G> || is_nothrow_move_constructible_v<E> || is_nothrow_move_constructible_v<T>) )
    constexpr Expected &operator=(Unexpected<G> &&u) noexcept(is_nothrow_constructible_v<E, G> && is_nothrow_assignable_v<E &, G>) {
        if (has_val_) {
            reinit_err(base::move(u.error()));
        } else {
            storage_.err_ = base::move(u.error());
        }
        return *this;
    }

    template <class... Args>
        requires(is_constructible_v<T, Args...> && (is_nothrow_constructible_v<T, Args...> || is_nothrow_move_constructible_v<T>) )
    constexpr T &emplace(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        if constexpr (is_nothrow_constructible_v<T, Args...>) {
            destroy_active();
            construct_val(base::forward<Args>(args)...);
            has_val_ = true;
        } else {
            T tmp(base::forward<Args>(args)...);
            destroy_active();
            construct_val(base::move(tmp));
            has_val_ = true;
        }
        return storage_.val_;
    }

    constexpr void swap(Expected &other) noexcept(is_nothrow_move_constructible_v<T> && is_nothrow_move_constructible_v<E> &&
                                                  noexcept(detail::adl_swap_impl::adl_swap(storage_.val_, other.storage_.val_)) &&
                                                  noexcept(detail::adl_swap_impl::adl_swap(storage_.err_, other.storage_.err_)))
        requires(is_move_constructible_v<T> && is_move_constructible_v<E> &&
                 (is_nothrow_move_constructible_v<T> || is_nothrow_move_constructible_v<E>) &&
                 requires(T &a, T &b, E &c, E &d) {
                     detail::adl_swap_impl::adl_swap(a, b);
                     detail::adl_swap_impl::adl_swap(c, d);
                 })
    {
        if (this == base::addressof(other)) return;
        if (has_val_ && other.has_val_) {
            detail::adl_swap_impl::adl_swap(storage_.val_, other.storage_.val_);
        } else if (!has_val_ && !other.has_val_) {
            detail::adl_swap_impl::adl_swap(storage_.err_, other.storage_.err_);
        } else if (has_val_) {
            if constexpr (is_nothrow_move_constructible_v<E>) {
                E tmp(base::move(other.storage_.err_));
                base::destroy_at(base::addressof(other.storage_.err_));
                auto restore = base::make_defer([&]() noexcept { other.construct_err(base::move(tmp)); });
                other.construct_val(base::move(storage_.val_));
                restore.dismiss();
                base::destroy_at(base::addressof(storage_.val_));
                construct_err(base::move(tmp));
                has_val_ = false;
                other.has_val_ = true;
            } else {
                T tmp(base::move(storage_.val_));
                base::destroy_at(base::addressof(storage_.val_));
                auto restore = base::make_defer([&]() noexcept { construct_val(base::move(tmp)); });
                construct_err(base::move(other.storage_.err_));
                restore.dismiss();
                base::destroy_at(base::addressof(other.storage_.err_));
                other.construct_val(base::move(tmp));
                has_val_ = false;
                other.has_val_ = true;
            }
        } else {
            other.swap(*this);
        }
    }

    [[nodiscard]] constexpr bool has_value() const noexcept { return has_val_; }

    [[nodiscard]] constexpr bool is_ok() const noexcept { return has_val_; }

    [[nodiscard]] constexpr bool is_err() const noexcept { return !has_val_; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept
        requires(!SameAs<remove_cv_t<T>, bool>)
    {
        return has_val_;
    }

    [[nodiscard]] constexpr T *operator->() noexcept {
        detail::debug_assert(has_val_);
        return base::addressof(storage_.val_);
    }

    [[nodiscard]] constexpr const T *operator->() const noexcept {
        detail::debug_assert(has_val_);
        return base::addressof(storage_.val_);
    }

    [[nodiscard]] constexpr T &operator*() & noexcept {
        detail::debug_assert(has_val_);
        return storage_.val_;
    }

    [[nodiscard]] constexpr const T &operator*() const & noexcept {
        detail::debug_assert(has_val_);
        return storage_.val_;
    }

    [[nodiscard]] constexpr T &&operator*() && noexcept {
        detail::debug_assert(has_val_);
        return base::move(storage_.val_);
    }

    [[nodiscard]] constexpr const T &&operator*() const && noexcept {
        detail::debug_assert(has_val_);
        return base::move(storage_.val_);
    }

    [[nodiscard]] constexpr T &value() & noexcept {
        if (!has_val_) __builtin_trap();
        return storage_.val_;
    }

    [[nodiscard]] constexpr const T &value() const & noexcept {
        if (!has_val_) __builtin_trap();
        return storage_.val_;
    }

    [[nodiscard]] constexpr T &&value() && noexcept {
        if (!has_val_) __builtin_trap();
        return base::move(storage_.val_);
    }

    [[nodiscard]] constexpr const T &&value() const && noexcept {
        if (!has_val_) __builtin_trap();
        return base::move(storage_.val_);
    }

    [[nodiscard]] constexpr E &error() & noexcept {
        if (has_val_) __builtin_trap();
        return storage_.err_;
    }

    [[nodiscard]] constexpr const E &error() const & noexcept {
        if (has_val_) __builtin_trap();
        return storage_.err_;
    }

    [[nodiscard]] constexpr E &&error() && noexcept {
        if (has_val_) __builtin_trap();
        return base::move(storage_.err_);
    }

    [[nodiscard]] constexpr const E &&error() const && noexcept {
        if (has_val_) __builtin_trap();
        return base::move(storage_.err_);
    }

    template <class U>
        requires(is_copy_constructible_v<T> && is_convertible_v<U &&, T>)
    [[nodiscard]] constexpr T value_or(U &&default_val) const & {
        return has_val_ ? storage_.val_ : static_cast<T>(base::forward<U>(default_val));
    }

    template <class U>
        requires(is_move_constructible_v<T> && is_convertible_v<U &&, T>)
    [[nodiscard]] constexpr T value_or(U &&default_val) && {
        return has_val_ ? base::move(storage_.val_) : static_cast<T>(base::forward<U>(default_val));
    }

    template <class F>
        requires(is_copy_constructible_v<T> && Invocable<F, const E &> && is_convertible_v<invoke_result_t<F, const E &>, T>)
    [[nodiscard]] constexpr T value_or_else(F &&f) const & {
        return has_val_ ? storage_.val_ : static_cast<T>(base::invoke(base::forward<F>(f), storage_.err_));
    }

    template <class F>
        requires(is_copy_constructible_v<T> && !Invocable<F, const E &> && Invocable<F> && is_convertible_v<invoke_result_t<F>, T>)
    [[nodiscard]] constexpr T value_or_else(F &&f) const & {
        return has_val_ ? storage_.val_ : static_cast<T>(base::invoke(base::forward<F>(f)));
    }

    template <class F>
        requires(is_move_constructible_v<T> && Invocable<F, E &&> && is_convertible_v<invoke_result_t<F, E &&>, T>)
    [[nodiscard]] constexpr T value_or_else(F &&f) && {
        return has_val_ ? base::move(storage_.val_) : static_cast<T>(base::invoke(base::forward<F>(f), base::move(storage_.err_)));
    }

    template <class F>
        requires(is_move_constructible_v<T> && !Invocable<F, E &&> && Invocable<F> && is_convertible_v<invoke_result_t<F>, T>)
    [[nodiscard]] constexpr T value_or_else(F &&f) && {
        return has_val_ ? base::move(storage_.val_) : static_cast<T>(base::invoke(base::forward<F>(f)));
    }

    [[nodiscard]] constexpr Optional<T> ok() const & noexcept(is_nothrow_copy_constructible_v<T>)
        requires(is_copy_constructible_v<T>)
    {
        return has_val_ ? Optional<T>(in_place, storage_.val_) : nullopt;
    }

    [[nodiscard]] constexpr Optional<T> ok() && noexcept(is_nothrow_move_constructible_v<T>)
        requires(is_move_constructible_v<T>)
    {
        return has_val_ ? Optional<T>(in_place, base::move(storage_.val_)) : nullopt;
    }

    template <class G = E>
        requires(is_copy_constructible_v<E> && is_convertible_v<G &&, E>)
    [[nodiscard]] constexpr E error_or(G &&default_err) const & {
        return has_val_ ? static_cast<E>(base::forward<G>(default_err)) : storage_.err_;
    }

    template <class G = E>
        requires(is_move_constructible_v<E> && is_convertible_v<G &&, E>)
    [[nodiscard]] constexpr E error_or(G &&default_err) && {
        return has_val_ ? static_cast<E>(base::forward<G>(default_err)) : base::move(storage_.err_);
    }

    [[nodiscard]] constexpr Optional<E> err() const & noexcept(is_nothrow_copy_constructible_v<E>)
        requires(is_copy_constructible_v<E>)
    {
        return has_val_ ? nullopt : Optional<E>(in_place, storage_.err_);
    }

    [[nodiscard]] constexpr Optional<E> err() && noexcept(is_nothrow_move_constructible_v<E>)
        requires(is_move_constructible_v<E>)
    {
        return has_val_ ? nullopt : Optional<E>(in_place, base::move(storage_.err_));
    }

    // Monadic operations.

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F, T &>>;
        static_assert(detail::is_expected_v<Result> && SameAs<typename Result::error_type, E>,
                      "Expected::and_then callback must return Expected<U, E>");
        return has_val_ ? base::invoke(base::forward<F>(f), storage_.val_) : Result(unexpect, storage_.err_);
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F, const T &>>;
        static_assert(detail::is_expected_v<Result> && SameAs<typename Result::error_type, E>,
                      "Expected::and_then callback must return Expected<U, E>");
        return has_val_ ? base::invoke(base::forward<F>(f), storage_.val_) : Result(unexpect, storage_.err_);
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F, T &&>>;
        static_assert(detail::is_expected_v<Result> && SameAs<typename Result::error_type, E>,
                      "Expected::and_then callback must return Expected<U, E>");
        return has_val_ ? base::invoke(base::forward<F>(f), base::move(storage_.val_)) : Result(unexpect, base::move(storage_.err_));
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F, const T &&>>;
        static_assert(detail::is_expected_v<Result> && SameAs<typename Result::error_type, E>,
                      "Expected::and_then callback must return Expected<U, E>");
        return has_val_ ? base::invoke(base::forward<F>(f), base::move(storage_.val_)) : Result(unexpect, base::move(storage_.err_));
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) & {
        using U = remove_cv_t<invoke_result_t<F, T &>>;
        if (!has_val_) return Expected<U, E>(unexpect, storage_.err_);
        if constexpr (is_void_v<U>) {
            base::invoke(base::forward<F>(f), storage_.val_);
            return Expected<void, E>{};
        } else {
            return Expected<U, E>(detail::ExpectedTransformValTag{}, base::forward<F>(f), storage_.val_);
        }
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) const & {
        using U = remove_cv_t<invoke_result_t<F, const T &>>;
        if (!has_val_) return Expected<U, E>(unexpect, storage_.err_);
        if constexpr (is_void_v<U>) {
            base::invoke(base::forward<F>(f), storage_.val_);
            return Expected<void, E>{};
        } else {
            return Expected<U, E>(detail::ExpectedTransformValTag{}, base::forward<F>(f), storage_.val_);
        }
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) && {
        using U = remove_cv_t<invoke_result_t<F, T &&>>;
        if (!has_val_) return Expected<U, E>(unexpect, base::move(storage_.err_));
        if constexpr (is_void_v<U>) {
            base::invoke(base::forward<F>(f), base::move(storage_.val_));
            return Expected<void, E>{};
        } else {
            return Expected<U, E>(detail::ExpectedTransformValTag{}, base::forward<F>(f), base::move(storage_.val_));
        }
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) const && {
        using U = remove_cv_t<invoke_result_t<F, const T &&>>;
        if (!has_val_) return Expected<U, E>(unexpect, base::move(storage_.err_));
        if constexpr (is_void_v<U>) {
            base::invoke(base::forward<F>(f), base::move(storage_.val_));
            return Expected<void, E>{};
        } else {
            return Expected<U, E>(detail::ExpectedTransformValTag{}, base::forward<F>(f), base::move(storage_.val_));
        }
    }

    template <class F>
    [[nodiscard]] constexpr auto or_else(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F, E &>>;
        static_assert(detail::is_expected_of_t_v<Result, T>, "Expected::or_else callback must return Expected<T, G>");
        return has_val_ ? Result(in_place, storage_.val_) : base::invoke(base::forward<F>(f), storage_.err_);
    }

    template <class F>
    [[nodiscard]] constexpr auto or_else(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F, const E &>>;
        static_assert(detail::is_expected_of_t_v<Result, T>, "Expected::or_else callback must return Expected<T, G>");
        return has_val_ ? Result(in_place, storage_.val_) : base::invoke(base::forward<F>(f), storage_.err_);
    }

    template <class F>
    [[nodiscard]] constexpr auto or_else(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F, E &&>>;
        static_assert(detail::is_expected_of_t_v<Result, T>, "Expected::or_else callback must return Expected<T, G>");
        return has_val_ ? Result(in_place, base::move(storage_.val_)) : base::invoke(base::forward<F>(f), base::move(storage_.err_));
    }

    template <class F>
    [[nodiscard]] constexpr auto or_else(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F, const E &&>>;
        static_assert(detail::is_expected_of_t_v<Result, T>, "Expected::or_else callback must return Expected<T, G>");
        return has_val_ ? Result(in_place, base::move(storage_.val_)) : base::invoke(base::forward<F>(f), base::move(storage_.err_));
    }

    template <class F>
    [[nodiscard]] constexpr auto transform_error(F &&f) & {
        using G = remove_cv_t<invoke_result_t<F, E &>>;
        if (has_val_) return Expected<T, G>(in_place, storage_.val_);
        return Expected<T, G>(detail::ExpectedTransformErrTag{}, base::forward<F>(f), storage_.err_);
    }

    template <class F>
    [[nodiscard]] constexpr auto transform_error(F &&f) const & {
        using G = remove_cv_t<invoke_result_t<F, const E &>>;
        if (has_val_) return Expected<T, G>(in_place, storage_.val_);
        return Expected<T, G>(detail::ExpectedTransformErrTag{}, base::forward<F>(f), storage_.err_);
    }

    template <class F>
    [[nodiscard]] constexpr auto transform_error(F &&f) && {
        using G = remove_cv_t<invoke_result_t<F, E &&>>;
        if (has_val_) return Expected<T, G>(in_place, base::move(storage_.val_));
        return Expected<T, G>(detail::ExpectedTransformErrTag{}, base::forward<F>(f), base::move(storage_.err_));
    }

    template <class F>
    [[nodiscard]] constexpr auto transform_error(F &&f) const && {
        using G = remove_cv_t<invoke_result_t<F, const E &&>>;
        if (has_val_) return Expected<T, G>(in_place, base::move(storage_.val_));
        return Expected<T, G>(detail::ExpectedTransformErrTag{}, base::forward<F>(f), base::move(storage_.err_));
    }

private:
    union Storage {
        char uninit_;
        T val_;
        E err_;

        constexpr explicit Storage(detail::ExpectedUninitTag) noexcept : uninit_(0) {}

        template <class... Args>
        constexpr explicit Storage(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>)
            : val_(base::forward<Args>(args)...) {}

        template <class... Args>
        constexpr explicit Storage(UnexpectT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
            : err_(base::forward<Args>(args)...) {}

        template <class F, class... Args>
        constexpr explicit Storage(detail::ExpectedTransformValTag, F &&f, Args &&...args)
            : val_(base::invoke(base::forward<F>(f), base::forward<Args>(args)...)) {}

        template <class F, class Arg>
        constexpr explicit Storage(detail::ExpectedTransformErrTag, F &&f, Arg &&arg)
            : err_(base::invoke(base::forward<F>(f), base::forward<Arg>(arg))) {}

        constexpr Storage(const Storage &)
            requires(is_trivially_copy_constructible_v<T> && is_trivially_copy_constructible_v<E>)
        = default;
        constexpr Storage(Storage &&)
            requires(is_trivially_move_constructible_v<T> && is_trivially_move_constructible_v<E>)
        = default;
        constexpr Storage &operator=(const Storage &)
            requires(is_trivially_copy_assignable_v<T> && is_trivially_copy_assignable_v<E>)
        = default;
        constexpr Storage &operator=(Storage &&)
            requires(is_trivially_move_assignable_v<T> && is_trivially_move_assignable_v<E>)
        = default;

        constexpr ~Storage()
            requires(is_trivially_destructible_v<T> && is_trivially_destructible_v<E>)
        = default;

        constexpr ~Storage() {}
    };

    template <class F, class... Args>
    constexpr explicit Expected(detail::ExpectedTransformValTag tag, F &&f, Args &&...args)
        : storage_(tag, base::forward<F>(f), base::forward<Args>(args)...), has_val_(true) {}

    template <class F, class Arg>
    constexpr explicit Expected(detail::ExpectedTransformErrTag tag, F &&f, Arg &&arg)
        : storage_(tag, base::forward<F>(f), base::forward<Arg>(arg)), has_val_(false) {}

    template <class... Args>
    constexpr void construct_val(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        if consteval {
            if constexpr (is_trivially_destructible_v<T> && is_trivially_destructible_v<E> && is_trivially_move_assignable_v<T> &&
                          is_trivially_move_assignable_v<E>) {
                storage_ = Storage(in_place, base::forward<Args>(args)...);
                return;
            } else if constexpr (is_trivially_default_constructible_v<T> && is_trivially_move_assignable_v<T>) {
                storage_.val_ = T(base::forward<Args>(args)...);
                return;
            }
        }
        base::construct_at(base::addressof(storage_.val_), base::forward<Args>(args)...);
    }

    template <class... Args>
    constexpr void construct_err(Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>) {
        if consteval {
            if constexpr (is_trivially_destructible_v<T> && is_trivially_destructible_v<E> && is_trivially_move_assignable_v<T> &&
                          is_trivially_move_assignable_v<E>) {
                storage_ = Storage(unexpect, base::forward<Args>(args)...);
                return;
            } else if constexpr (is_trivially_default_constructible_v<E> && is_trivially_move_assignable_v<E>) {
                storage_.err_ = E(base::forward<Args>(args)...);
                return;
            }
        }
        base::construct_at(base::addressof(storage_.err_), base::forward<Args>(args)...);
    }

    template <class... Args>
    constexpr void reinit_val(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        if constexpr (is_nothrow_constructible_v<T, Args...>) {
            base::destroy_at(base::addressof(storage_.err_));
            construct_val(base::forward<Args>(args)...);
            has_val_ = true;
        } else if constexpr (is_nothrow_move_constructible_v<T>) {
            T tmp(base::forward<Args>(args)...);
            base::destroy_at(base::addressof(storage_.err_));
            construct_val(base::move(tmp));
            has_val_ = true;
        } else {
            E old_err(base::move(storage_.err_));
            base::destroy_at(base::addressof(storage_.err_));
            auto restore = base::make_defer([&]() noexcept { construct_err(base::move(old_err)); });
            construct_val(base::forward<Args>(args)...);
            restore.dismiss();
            has_val_ = true;
        }
    }

    template <class... Args>
    constexpr void reinit_err(Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>) {
        if constexpr (is_nothrow_constructible_v<E, Args...>) {
            base::destroy_at(base::addressof(storage_.val_));
            construct_err(base::forward<Args>(args)...);
            has_val_ = false;
        } else if constexpr (is_nothrow_move_constructible_v<E>) {
            E tmp(base::forward<Args>(args)...);
            base::destroy_at(base::addressof(storage_.val_));
            construct_err(base::move(tmp));
            has_val_ = false;
        } else {
            T old_val(base::move(storage_.val_));
            base::destroy_at(base::addressof(storage_.val_));
            auto restore = base::make_defer([&]() noexcept { construct_val(base::move(old_val)); });
            construct_err(base::forward<Args>(args)...);
            restore.dismiss();
            has_val_ = false;
        }
    }

    constexpr void destroy_active() noexcept {
        if (has_val_) {
            base::destroy_at(base::addressof(storage_.val_));
        } else {
            base::destroy_at(base::addressof(storage_.err_));
        }
    }

    Storage storage_;
    bool has_val_;
};

template <class E>
class [[nodiscard]] Expected<void, E> {
    static_assert(!is_reference_v<E> && !is_void_v<E>, "base::Expected error type must be a non-void object type");

    template <class T2, class E2>
    friend class Expected;

public:
    using value_type = void;
    using error_type = E;
    using unexpected_type = Unexpected<E>;

    constexpr Expected() noexcept : storage_(), has_val_(true) {}

    constexpr Expected(OkTag) noexcept : storage_(), has_val_(true) {}

    constexpr explicit Expected(InPlaceT) noexcept : storage_(), has_val_(true) {}

    constexpr Expected(const Expected &)
        requires(is_copy_constructible_v<E> && is_trivially_copy_constructible_v<E>)
    = default;

    constexpr Expected(const Expected &other) noexcept(is_nothrow_copy_constructible_v<E>)
        requires(is_copy_constructible_v<E> && !is_trivially_copy_constructible_v<E>)
        : storage_(), has_val_(other.has_val_) {
        if (!other.has_val_) {
            construct_err(other.storage_.err_);
        }
    }

    Expected(const Expected &)
        requires(!is_copy_constructible_v<E>)
    = delete;

    constexpr Expected(Expected &&)
        requires(is_move_constructible_v<E> && is_trivially_move_constructible_v<E>)
    = default;

    constexpr Expected(Expected &&other) noexcept(is_nothrow_move_constructible_v<E>)
        requires(is_move_constructible_v<E> && !is_trivially_move_constructible_v<E>)
        : storage_(), has_val_(other.has_val_) {
        if (!other.has_val_) {
            construct_err(base::move(other.storage_.err_));
        }
    }

    Expected(Expected &&)
        requires(!is_move_constructible_v<E>)
    = delete;

    template <class... Args>
        requires(is_constructible_v<E, Args...>)
    constexpr explicit Expected(UnexpectT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
        : storage_(unexpect, base::forward<Args>(args)...), has_val_(false) {}

    template <class G>
        requires(is_constructible_v<E, const G &>)
    constexpr explicit(!is_convertible_v<const G &, E>) Expected(const Unexpected<G> &u) noexcept(is_nothrow_constructible_v<E, const G &>)
        : storage_(unexpect, u.error()), has_val_(false) {}

    template <class G>
        requires(is_constructible_v<E, G>)
    constexpr explicit(!is_convertible_v<G, E>) Expected(Unexpected<G> &&u) noexcept(is_nothrow_constructible_v<E, G>)
        : storage_(unexpect, base::move(u.error())), has_val_(false) {}

    constexpr ~Expected()
        requires(is_trivially_destructible_v<E>)
    = default;

    constexpr ~Expected() { destroy_err(); }

    constexpr Expected &operator=(const Expected &)
        requires(is_copy_constructible_v<E> && is_copy_assignable_v<E> && is_trivially_copy_constructible_v<E> &&
                 is_trivially_copy_assignable_v<E> && is_trivially_destructible_v<E>)
    = default;

    constexpr Expected &operator=(const Expected &other) noexcept(is_nothrow_copy_constructible_v<E> && is_nothrow_copy_assignable_v<E>)
        requires(is_copy_constructible_v<E> && is_copy_assignable_v<E> &&
                 !(is_trivially_copy_constructible_v<E> && is_trivially_copy_assignable_v<E> && is_trivially_destructible_v<E>) )
    {
        if (this == base::addressof(other)) return *this;
        if (has_val_ && other.has_val_) {
            return *this;
        }
        if (has_val_) {
            construct_err(other.storage_.err_);
            has_val_ = false;
        } else if (other.has_val_) {
            destroy_err();
            has_val_ = true;
        } else {
            storage_.err_ = other.storage_.err_;
        }
        return *this;
    }

    Expected &operator=(const Expected &)
        requires(!(is_copy_constructible_v<E> && is_copy_assignable_v<E>) )
    = delete;

    constexpr Expected &operator=(Expected &&)
        requires(is_move_constructible_v<E> && is_move_assignable_v<E> && is_trivially_move_constructible_v<E> &&
                 is_trivially_move_assignable_v<E> && is_trivially_destructible_v<E>)
    = default;

    constexpr Expected &operator=(Expected &&other) noexcept(is_nothrow_move_constructible_v<E> && is_nothrow_move_assignable_v<E>)
        requires(is_move_constructible_v<E> && is_move_assignable_v<E> &&
                 !(is_trivially_move_constructible_v<E> && is_trivially_move_assignable_v<E> && is_trivially_destructible_v<E>) )
    {
        if (this == base::addressof(other)) return *this;
        if (has_val_ && other.has_val_) {
            return *this;
        }
        if (has_val_) {
            construct_err(base::move(other.storage_.err_));
            has_val_ = false;
        } else if (other.has_val_) {
            destroy_err();
            has_val_ = true;
        } else {
            storage_.err_ = base::move(other.storage_.err_);
        }
        return *this;
    }

    Expected &operator=(Expected &&)
        requires(!(is_move_constructible_v<E> && is_move_assignable_v<E>) )
    = delete;

    template <class G>
        requires(is_constructible_v<E, const G &> && is_assignable_v<E &, const G &>)
    constexpr Expected &operator=(const Unexpected<G> &u) noexcept(is_nothrow_constructible_v<E, const G &> &&
                                                                   is_nothrow_assignable_v<E &, const G &>) {
        if (has_val_) {
            construct_err(u.error());
            has_val_ = false;
        } else {
            storage_.err_ = u.error();
        }
        return *this;
    }

    template <class G>
        requires(is_constructible_v<E, G> && is_assignable_v<E &, G>)
    constexpr Expected &operator=(Unexpected<G> &&u) noexcept(is_nothrow_constructible_v<E, G> && is_nothrow_assignable_v<E &, G>) {
        if (has_val_) {
            construct_err(base::move(u.error()));
            has_val_ = false;
        } else {
            storage_.err_ = base::move(u.error());
        }
        return *this;
    }

    constexpr Expected &operator=(OkTag) noexcept {
        emplace();
        return *this;
    }

    constexpr void emplace() noexcept {
        destroy_err();
        has_val_ = true;
    }

    constexpr void swap(Expected &other) noexcept(is_nothrow_move_constructible_v<E> &&
                                                  noexcept(detail::adl_swap_impl::adl_swap(storage_.err_, other.storage_.err_)))
        requires(is_move_constructible_v<E> && requires(E &a, E &b) { detail::adl_swap_impl::adl_swap(a, b); })
    {
        if (this == base::addressof(other)) return;
        if (has_val_ && other.has_val_) {
            return;
        }
        if (!has_val_ && !other.has_val_) {
            detail::adl_swap_impl::adl_swap(storage_.err_, other.storage_.err_);
        } else if (has_val_) {
            construct_err(base::move(other.storage_.err_));
            other.destroy_err();
            has_val_ = false;
            other.has_val_ = true;
        } else {
            other.swap(*this);
        }
    }

    [[nodiscard]] constexpr bool has_value() const noexcept { return has_val_; }

    [[nodiscard]] constexpr bool is_ok() const noexcept { return has_val_; }

    [[nodiscard]] constexpr bool is_err() const noexcept { return !has_val_; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return has_val_; }

    constexpr void operator*() const noexcept { detail::debug_assert(has_val_); }

    constexpr void value() const noexcept {
        if (!has_val_) __builtin_trap();
    }

    [[nodiscard]] constexpr E &error() & noexcept {
        if (has_val_) __builtin_trap();
        return storage_.err_;
    }

    [[nodiscard]] constexpr const E &error() const & noexcept {
        if (has_val_) __builtin_trap();
        return storage_.err_;
    }

    [[nodiscard]] constexpr E &&error() && noexcept {
        if (has_val_) __builtin_trap();
        return base::move(storage_.err_);
    }

    [[nodiscard]] constexpr const E &&error() const && noexcept {
        if (has_val_) __builtin_trap();
        return base::move(storage_.err_);
    }

    template <class G = E>
        requires(is_copy_constructible_v<E> && is_convertible_v<G &&, E>)
    [[nodiscard]] constexpr E error_or(G &&default_err) const & {
        return has_val_ ? static_cast<E>(base::forward<G>(default_err)) : storage_.err_;
    }

    template <class G = E>
        requires(is_move_constructible_v<E> && is_convertible_v<G &&, E>)
    [[nodiscard]] constexpr E error_or(G &&default_err) && {
        return has_val_ ? static_cast<E>(base::forward<G>(default_err)) : base::move(storage_.err_);
    }

    [[nodiscard]] constexpr Optional<E> err() const & noexcept(is_nothrow_copy_constructible_v<E>)
        requires(is_copy_constructible_v<E>)
    {
        return has_val_ ? nullopt : Optional<E>(in_place, storage_.err_);
    }

    [[nodiscard]] constexpr Optional<E> err() && noexcept(is_nothrow_move_constructible_v<E>)
        requires(is_move_constructible_v<E>)
    {
        return has_val_ ? nullopt : Optional<E>(in_place, base::move(storage_.err_));
    }

    // Monadic operations.

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F>>;
        static_assert(detail::is_expected_v<Result> && SameAs<typename Result::error_type, E>,
                      "Expected<void, E>::and_then callback must return Expected<U, E>");
        return has_val_ ? base::invoke(base::forward<F>(f)) : Result(unexpect, storage_.err_);
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F>>;
        static_assert(detail::is_expected_v<Result> && SameAs<typename Result::error_type, E>,
                      "Expected<void, E>::and_then callback must return Expected<U, E>");
        return has_val_ ? base::invoke(base::forward<F>(f)) : Result(unexpect, storage_.err_);
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F>>;
        static_assert(detail::is_expected_v<Result> && SameAs<typename Result::error_type, E>,
                      "Expected<void, E>::and_then callback must return Expected<U, E>");
        return has_val_ ? base::invoke(base::forward<F>(f)) : Result(unexpect, base::move(storage_.err_));
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F>>;
        static_assert(detail::is_expected_v<Result> && SameAs<typename Result::error_type, E>,
                      "Expected<void, E>::and_then callback must return Expected<U, E>");
        return has_val_ ? base::invoke(base::forward<F>(f)) : Result(unexpect, base::move(storage_.err_));
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) & {
        using U = remove_cv_t<invoke_result_t<F>>;
        if (!has_val_) return Expected<U, E>(unexpect, storage_.err_);
        if constexpr (is_void_v<U>) {
            base::invoke(base::forward<F>(f));
            return Expected<void, E>{};
        } else {
            return Expected<U, E>(detail::ExpectedTransformValTag{}, base::forward<F>(f));
        }
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) const & {
        using U = remove_cv_t<invoke_result_t<F>>;
        if (!has_val_) return Expected<U, E>(unexpect, storage_.err_);
        if constexpr (is_void_v<U>) {
            base::invoke(base::forward<F>(f));
            return Expected<void, E>{};
        } else {
            return Expected<U, E>(detail::ExpectedTransformValTag{}, base::forward<F>(f));
        }
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) && {
        using U = remove_cv_t<invoke_result_t<F>>;
        if (!has_val_) return Expected<U, E>(unexpect, base::move(storage_.err_));
        if constexpr (is_void_v<U>) {
            base::invoke(base::forward<F>(f));
            return Expected<void, E>{};
        } else {
            return Expected<U, E>(detail::ExpectedTransformValTag{}, base::forward<F>(f));
        }
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) const && {
        using U = remove_cv_t<invoke_result_t<F>>;
        if (!has_val_) return Expected<U, E>(unexpect, base::move(storage_.err_));
        if constexpr (is_void_v<U>) {
            base::invoke(base::forward<F>(f));
            return Expected<void, E>{};
        } else {
            return Expected<U, E>(detail::ExpectedTransformValTag{}, base::forward<F>(f));
        }
    }

    template <class F>
    [[nodiscard]] constexpr auto or_else(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F, E &>>;
        static_assert(detail::is_expected_of_t_v<Result, void>, "Expected<void, E>::or_else callback must return Expected<void, G>");
        return has_val_ ? Result{} : base::invoke(base::forward<F>(f), storage_.err_);
    }

    template <class F>
    [[nodiscard]] constexpr auto or_else(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F, const E &>>;
        static_assert(detail::is_expected_of_t_v<Result, void>, "Expected<void, E>::or_else callback must return Expected<void, G>");
        return has_val_ ? Result{} : base::invoke(base::forward<F>(f), storage_.err_);
    }

    template <class F>
    [[nodiscard]] constexpr auto or_else(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F, E &&>>;
        static_assert(detail::is_expected_of_t_v<Result, void>, "Expected<void, E>::or_else callback must return Expected<void, G>");
        return has_val_ ? Result{} : base::invoke(base::forward<F>(f), base::move(storage_.err_));
    }

    template <class F>
    [[nodiscard]] constexpr auto or_else(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F, const E &&>>;
        static_assert(detail::is_expected_of_t_v<Result, void>, "Expected<void, E>::or_else callback must return Expected<void, G>");
        return has_val_ ? Result{} : base::invoke(base::forward<F>(f), base::move(storage_.err_));
    }

    template <class F>
    [[nodiscard]] constexpr auto transform_error(F &&f) & {
        using G = remove_cv_t<invoke_result_t<F, E &>>;
        if (has_val_) return Expected<void, G>{};
        return Expected<void, G>(detail::ExpectedTransformErrTag{}, base::forward<F>(f), storage_.err_);
    }

    template <class F>
    [[nodiscard]] constexpr auto transform_error(F &&f) const & {
        using G = remove_cv_t<invoke_result_t<F, const E &>>;
        if (has_val_) return Expected<void, G>{};
        return Expected<void, G>(detail::ExpectedTransformErrTag{}, base::forward<F>(f), storage_.err_);
    }

    template <class F>
    [[nodiscard]] constexpr auto transform_error(F &&f) && {
        using G = remove_cv_t<invoke_result_t<F, E &&>>;
        if (has_val_) return Expected<void, G>{};
        return Expected<void, G>(detail::ExpectedTransformErrTag{}, base::forward<F>(f), base::move(storage_.err_));
    }

    template <class F>
    [[nodiscard]] constexpr auto transform_error(F &&f) const && {
        using G = remove_cv_t<invoke_result_t<F, const E &&>>;
        if (has_val_) return Expected<void, G>{};
        return Expected<void, G>(detail::ExpectedTransformErrTag{}, base::forward<F>(f), base::move(storage_.err_));
    }

private:
    union Storage {
        char dummy_;
        E err_;

        constexpr Storage() noexcept : dummy_(0) {}

        template <class... Args>
        constexpr explicit Storage(UnexpectT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
            : err_(base::forward<Args>(args)...) {}

        template <class F, class Arg>
        constexpr explicit Storage(detail::ExpectedTransformErrTag, F &&f, Arg &&arg)
            : err_(base::invoke(base::forward<F>(f), base::forward<Arg>(arg))) {}

        constexpr Storage(const Storage &)
            requires(is_trivially_copy_constructible_v<E>)
        = default;
        constexpr Storage(Storage &&)
            requires(is_trivially_move_constructible_v<E>)
        = default;
        constexpr Storage &operator=(const Storage &)
            requires(is_trivially_copy_assignable_v<E>)
        = default;
        constexpr Storage &operator=(Storage &&)
            requires(is_trivially_move_assignable_v<E>)
        = default;

        constexpr ~Storage()
            requires(is_trivially_destructible_v<E>)
        = default;

        constexpr ~Storage() {}
    };

    template <class F, class Arg>
    constexpr explicit Expected(detail::ExpectedTransformErrTag tag, F &&f, Arg &&arg)
        : storage_(tag, base::forward<F>(f), base::forward<Arg>(arg)), has_val_(false) {}

    template <class... Args>
    constexpr void construct_err(Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>) {
        if consteval {
            if constexpr (is_trivially_destructible_v<E> && is_trivially_move_assignable_v<E>) {
                storage_ = Storage(unexpect, base::forward<Args>(args)...);
                return;
            }
        }
        base::construct_at(base::addressof(storage_.err_), base::forward<Args>(args)...);
    }

    constexpr void destroy_err() noexcept {
        if (!has_val_) {
            base::destroy_at(base::addressof(storage_.err_));
        }
    }

    Storage storage_;
    bool has_val_;
};

template <class T, class E>
class [[nodiscard]] Expected<T &, E> {
    static_assert(!is_void_v<T>, "base::Expected reference type cannot be void");
    static_assert(!is_reference_v<E> && !is_void_v<E>, "base::Expected error type must be a non-void object type");

    template <class T2, class E2>
    friend class Expected;

public:
    using value_type = remove_cv_t<T>;
    using error_type = E;
    using unexpected_type = Unexpected<E>;

    Expected() = delete;

    constexpr Expected(const Expected &)
        requires(is_copy_constructible_v<E> && is_trivially_copy_constructible_v<E>)
    = default;

    constexpr Expected(const Expected &other) noexcept(is_nothrow_copy_constructible_v<E>)
        requires(is_copy_constructible_v<E> && !is_trivially_copy_constructible_v<E>)
        : storage_(detail::ExpectedUninitTag{}), has_val_(other.has_val_) {
        if (other.has_val_) {
            set_ptr(other.storage_.ptr_);
        } else {
            construct_err(other.storage_.err_);
        }
    }

    Expected(const Expected &)
        requires(!is_copy_constructible_v<E>)
    = delete;

    constexpr Expected(Expected &&)
        requires(is_move_constructible_v<E> && is_trivially_move_constructible_v<E>)
    = default;

    constexpr Expected(Expected &&other) noexcept(is_nothrow_move_constructible_v<E>)
        requires(is_move_constructible_v<E> && !is_trivially_move_constructible_v<E>)
        : storage_(detail::ExpectedUninitTag{}), has_val_(other.has_val_) {
        if (other.has_val_) {
            set_ptr(other.storage_.ptr_);
        } else {
            construct_err(base::move(other.storage_.err_));
        }
    }

    Expected(Expected &&)
        requires(!is_move_constructible_v<E>)
    = delete;

    template <class U, class G>
        requires((!SameAs<U, T> || !SameAs<G, E>) && is_convertible_v<U *, T *> && is_constructible_v<E, const G &>)
    constexpr explicit(!is_convertible_v<const G &, E>)
        Expected(const Expected<U &, G> &other) noexcept(is_nothrow_constructible_v<E, const G &>)
        : storage_(detail::ExpectedUninitTag{}), has_val_(other.has_val_) {
        if (other.has_val_) {
            set_ptr(other.storage_.ptr_);
        } else {
            construct_err(other.storage_.err_);
        }
    }

    template <class U, class G>
        requires((!SameAs<U, T> || !SameAs<G, E>) && is_convertible_v<U *, T *> && is_constructible_v<E, G>)
    constexpr explicit(!is_convertible_v<G, E>) Expected(Expected<U &, G> &&other) noexcept(is_nothrow_constructible_v<E, G>)
        : storage_(detail::ExpectedUninitTag{}), has_val_(other.has_val_) {
        if (other.has_val_) {
            set_ptr(other.storage_.ptr_);
        } else {
            construct_err(base::move(other.storage_.err_));
        }
    }

    template <class U>
        requires(is_lvalue_reference_v<U> && is_convertible_v<U, T &> && !reference_converts_from_temporary_v<T &, U>)
    constexpr explicit Expected(InPlaceT, U &&u [[clang::lifetimebound]]) noexcept(noexcept(static_cast<T &>(base::declval<U>())))
        : storage_(in_place, base::addressof(static_cast<T &>(base::forward<U>(u)))), has_val_(true) {}

    template <class U>
        requires(!is_lvalue_reference_v<U> || reference_converts_from_temporary_v<T &, U>)
    Expected(InPlaceT, U &&) = delete;

    template <class... Args>
        requires(is_constructible_v<E, Args...>)
    constexpr explicit Expected(UnexpectT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
        : storage_(unexpect, base::forward<Args>(args)...), has_val_(false) {}

    template <class G>
        requires(is_constructible_v<E, const G &>)
    constexpr explicit(!is_convertible_v<const G &, E>) Expected(const Unexpected<G> &u) noexcept(is_nothrow_constructible_v<E, const G &>)
        : storage_(unexpect, u.error()), has_val_(false) {}

    template <class G>
        requires(is_constructible_v<E, G>)
    constexpr explicit(!is_convertible_v<G, E>) Expected(Unexpected<G> &&u) noexcept(is_nothrow_constructible_v<E, G>)
        : storage_(unexpect, base::move(u.error())), has_val_(false) {}

    template <class U>
        requires(!SameAs<remove_cvref_t<U>, Expected> && !SameAs<remove_cvref_t<U>, InPlaceT> && !SameAs<remove_cvref_t<U>, UnexpectT> &&
                 !SameAs<remove_cvref_t<U>, OkTag> && !detail::is_ok_v<remove_cvref_t<U>> && !detail::is_unexpected_v<remove_cvref_t<U>> &&
                 !detail::is_expected_v<remove_cvref_t<U>> && is_lvalue_reference_v<U> && is_convertible_v<U, T &> &&
                 !reference_converts_from_temporary_v<T &, U>)
    constexpr Expected(U &&u [[clang::lifetimebound]]) noexcept(noexcept(static_cast<T &>(base::declval<U>())))
        : storage_(in_place, base::addressof(static_cast<T &>(base::forward<U>(u)))), has_val_(true) {}

    template <class U>
        requires(!SameAs<remove_cvref_t<U>, Expected> && !SameAs<remove_cvref_t<U>, InPlaceT> && !SameAs<remove_cvref_t<U>, UnexpectT> &&
                 !SameAs<remove_cvref_t<U>, OkTag> && !detail::is_ok_v<remove_cvref_t<U>> && !detail::is_unexpected_v<remove_cvref_t<U>> &&
                 !detail::is_expected_v<remove_cvref_t<U>> && (!is_lvalue_reference_v<U> || reference_converts_from_temporary_v<T &, U>) )
    Expected(U &&) = delete;

    constexpr ~Expected()
        requires(is_trivially_destructible_v<E>)
    = default;

    constexpr ~Expected() { destroy_err(); }

    constexpr Expected &operator=(const Expected &)
        requires(is_copy_constructible_v<E> && is_copy_assignable_v<E> && is_trivially_copy_constructible_v<E> &&
                 is_trivially_copy_assignable_v<E> && is_trivially_destructible_v<E>)
    = default;

    constexpr Expected &operator=(const Expected &other) noexcept(is_nothrow_copy_constructible_v<E> && is_nothrow_copy_assignable_v<E>)
        requires(is_copy_constructible_v<E> && is_copy_assignable_v<E> &&
                 !(is_trivially_copy_constructible_v<E> && is_trivially_copy_assignable_v<E> && is_trivially_destructible_v<E>) )
    {
        if (this == base::addressof(other)) return *this;
        if (has_val_ && other.has_val_) {
            storage_.ptr_ = other.storage_.ptr_;
        } else if (has_val_) {
            T *saved = storage_.ptr_;
            auto restore = base::make_defer([&]() noexcept { set_ptr(saved); });
            construct_err(other.storage_.err_);
            restore.dismiss();
            has_val_ = false;
        } else if (other.has_val_) {
            destroy_err();
            set_ptr(other.storage_.ptr_);
            has_val_ = true;
        } else {
            storage_.err_ = other.storage_.err_;
        }
        return *this;
    }

    Expected &operator=(const Expected &)
        requires(!(is_copy_constructible_v<E> && is_copy_assignable_v<E>) )
    = delete;

    constexpr Expected &operator=(Expected &&)
        requires(is_move_constructible_v<E> && is_move_assignable_v<E> && is_trivially_move_constructible_v<E> &&
                 is_trivially_move_assignable_v<E> && is_trivially_destructible_v<E>)
    = default;

    constexpr Expected &operator=(Expected &&other) noexcept(is_nothrow_move_constructible_v<E> && is_nothrow_move_assignable_v<E>)
        requires(is_move_constructible_v<E> && is_move_assignable_v<E> &&
                 !(is_trivially_move_constructible_v<E> && is_trivially_move_assignable_v<E> && is_trivially_destructible_v<E>) )
    {
        if (this == base::addressof(other)) return *this;
        if (has_val_ && other.has_val_) {
            storage_.ptr_ = other.storage_.ptr_;
        } else if (has_val_) {
            T *saved = storage_.ptr_;
            auto restore = base::make_defer([&]() noexcept { set_ptr(saved); });
            construct_err(base::move(other.storage_.err_));
            restore.dismiss();
            has_val_ = false;
        } else if (other.has_val_) {
            destroy_err();
            set_ptr(other.storage_.ptr_);
            has_val_ = true;
        } else {
            storage_.err_ = base::move(other.storage_.err_);
        }
        return *this;
    }

    Expected &operator=(Expected &&)
        requires(!(is_move_constructible_v<E> && is_move_assignable_v<E>) )
    = delete;

    template <class G>
        requires(is_constructible_v<E, const G &> && is_assignable_v<E &, const G &>)
    constexpr Expected &operator=(const Unexpected<G> &u) noexcept(is_nothrow_constructible_v<E, const G &> &&
                                                                   is_nothrow_assignable_v<E &, const G &>) {
        if (has_val_) {
            T *saved = storage_.ptr_;
            auto restore = base::make_defer([&]() noexcept { set_ptr(saved); });
            construct_err(u.error());
            restore.dismiss();
            has_val_ = false;
        } else {
            storage_.err_ = u.error();
        }
        return *this;
    }

    template <class G>
        requires(is_constructible_v<E, G> && is_assignable_v<E &, G>)
    constexpr Expected &operator=(Unexpected<G> &&u) noexcept(is_nothrow_constructible_v<E, G> && is_nothrow_assignable_v<E &, G>) {
        if (has_val_) {
            T *saved = storage_.ptr_;
            auto restore = base::make_defer([&]() noexcept { set_ptr(saved); });
            construct_err(base::move(u.error()));
            restore.dismiss();
            has_val_ = false;
        } else {
            storage_.err_ = base::move(u.error());
        }
        return *this;
    }

    template <class U>
        requires(is_lvalue_reference_v<U> && is_convertible_v<U, T &> && !reference_converts_from_temporary_v<T &, U>)
    constexpr T &emplace(U &&u [[clang::lifetimebound]]) noexcept(noexcept(static_cast<T &>(base::declval<U>()))) {
        T &ref = static_cast<T &>(base::forward<U>(u));
        destroy_err();
        set_ptr(base::addressof(ref));
        has_val_ = true;
        return *storage_.ptr_;
    }

    template <class U>
        requires(!is_lvalue_reference_v<U> || reference_converts_from_temporary_v<T &, U>)
    T &emplace(U &&) = delete;

    constexpr void swap(Expected &other) noexcept(is_nothrow_move_constructible_v<E> &&
                                                  noexcept(detail::adl_swap_impl::adl_swap(storage_.err_, other.storage_.err_)))
        requires(is_move_constructible_v<E> && requires(E &a, E &b) { detail::adl_swap_impl::adl_swap(a, b); })
    {
        if (this == base::addressof(other)) return;
        if (has_val_ && other.has_val_) {
            base::swap(storage_.ptr_, other.storage_.ptr_);
        } else if (!has_val_ && !other.has_val_) {
            detail::adl_swap_impl::adl_swap(storage_.err_, other.storage_.err_);
        } else if (has_val_) {
            T *saved = storage_.ptr_;
            auto restore = base::make_defer([&]() noexcept { set_ptr(saved); });
            construct_err(base::move(other.storage_.err_));
            restore.dismiss();
            other.destroy_err();
            other.set_ptr(saved);
            has_val_ = false;
            other.has_val_ = true;
        } else {
            other.swap(*this);
        }
    }

    [[nodiscard]] constexpr bool has_value() const noexcept { return has_val_; }

    [[nodiscard]] constexpr bool is_ok() const noexcept { return has_val_; }

    [[nodiscard]] constexpr bool is_err() const noexcept { return !has_val_; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept
        requires(!SameAs<remove_cv_t<T>, bool>)
    {
        return has_val_;
    }

    [[nodiscard]] constexpr T *operator->() const noexcept {
        detail::debug_assert(has_val_);
        return storage_.ptr_;
    }

    [[nodiscard]] constexpr T &operator*() const noexcept {
        detail::debug_assert(has_val_);
        return *storage_.ptr_;
    }

    [[nodiscard]] constexpr T &value() const noexcept {
        if (!has_val_) __builtin_trap();
        return *storage_.ptr_;
    }

    [[nodiscard]] constexpr E &error() & noexcept {
        if (has_val_) __builtin_trap();
        return storage_.err_;
    }

    [[nodiscard]] constexpr const E &error() const & noexcept {
        if (has_val_) __builtin_trap();
        return storage_.err_;
    }

    [[nodiscard]] constexpr E &&error() && noexcept {
        if (has_val_) __builtin_trap();
        return base::move(storage_.err_);
    }

    [[nodiscard]] constexpr const E &&error() const && noexcept {
        if (has_val_) __builtin_trap();
        return base::move(storage_.err_);
    }

    template <class U = remove_cv_t<T>>
        requires(is_constructible_v<remove_cv_t<T>, T &> && is_convertible_v<U &&, remove_cv_t<T>>)
    [[nodiscard]] constexpr remove_cv_t<T> value_or(U &&default_val) const {
        return has_val_ ? static_cast<remove_cv_t<T>>(*storage_.ptr_) : static_cast<remove_cv_t<T>>(base::forward<U>(default_val));
    }

    template <class F>
        requires(is_constructible_v<remove_cv_t<T>, T &> && Invocable<F, const E &> &&
                 is_convertible_v<invoke_result_t<F, const E &>, remove_cv_t<T>>)
    [[nodiscard]] constexpr remove_cv_t<T> value_or_else(F &&f) const & {
        return has_val_ ? static_cast<remove_cv_t<T>>(*storage_.ptr_) :
                          static_cast<remove_cv_t<T>>(base::invoke(base::forward<F>(f), storage_.err_));
    }

    template <class F>
        requires(is_constructible_v<remove_cv_t<T>, T &> && !Invocable<F, const E &> && Invocable<F> &&
                 is_convertible_v<invoke_result_t<F>, remove_cv_t<T>>)
    [[nodiscard]] constexpr remove_cv_t<T> value_or_else(F &&f) const & {
        return has_val_ ? static_cast<remove_cv_t<T>>(*storage_.ptr_) : static_cast<remove_cv_t<T>>(base::invoke(base::forward<F>(f)));
    }

    template <class F>
        requires(is_constructible_v<remove_cv_t<T>, T &> && Invocable<F, E &&> &&
                 is_convertible_v<invoke_result_t<F, E &&>, remove_cv_t<T>>)
    [[nodiscard]] constexpr remove_cv_t<T> value_or_else(F &&f) && {
        return has_val_ ? static_cast<remove_cv_t<T>>(*storage_.ptr_) :
                          static_cast<remove_cv_t<T>>(base::invoke(base::forward<F>(f), base::move(storage_.err_)));
    }

    template <class F>
        requires(is_constructible_v<remove_cv_t<T>, T &> && !Invocable<F, E &&> && Invocable<F> &&
                 is_convertible_v<invoke_result_t<F>, remove_cv_t<T>>)
    [[nodiscard]] constexpr remove_cv_t<T> value_or_else(F &&f) && {
        return has_val_ ? static_cast<remove_cv_t<T>>(*storage_.ptr_) : static_cast<remove_cv_t<T>>(base::invoke(base::forward<F>(f)));
    }

    [[nodiscard]] constexpr Optional<T &> ok() const noexcept { return has_val_ ? Optional<T &>(*storage_.ptr_) : nullopt; }

    template <class G = E>
        requires(is_copy_constructible_v<E> && is_convertible_v<G &&, E>)
    [[nodiscard]] constexpr E error_or(G &&default_err) const & {
        return has_val_ ? static_cast<E>(base::forward<G>(default_err)) : storage_.err_;
    }

    template <class G = E>
        requires(is_move_constructible_v<E> && is_convertible_v<G &&, E>)
    [[nodiscard]] constexpr E error_or(G &&default_err) && {
        return has_val_ ? static_cast<E>(base::forward<G>(default_err)) : base::move(storage_.err_);
    }

    [[nodiscard]] constexpr Optional<E> err() const & noexcept(is_nothrow_copy_constructible_v<E>)
        requires(is_copy_constructible_v<E>)
    {
        return has_val_ ? nullopt : Optional<E>(in_place, storage_.err_);
    }

    [[nodiscard]] constexpr Optional<E> err() && noexcept(is_nothrow_move_constructible_v<E>)
        requires(is_move_constructible_v<E>)
    {
        return has_val_ ? nullopt : Optional<E>(in_place, base::move(storage_.err_));
    }

    // Monadic operations.

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F, T &>>;
        static_assert(detail::is_expected_v<Result> && SameAs<typename Result::error_type, E>,
                      "Expected::and_then callback must return Expected<U, E>");
        return has_val_ ? base::invoke(base::forward<F>(f), *storage_.ptr_) : Result(unexpect, storage_.err_);
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F, T &>>;
        static_assert(detail::is_expected_v<Result> && SameAs<typename Result::error_type, E>,
                      "Expected::and_then callback must return Expected<U, E>");
        return has_val_ ? base::invoke(base::forward<F>(f), *storage_.ptr_) : Result(unexpect, storage_.err_);
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F, T &>>;
        static_assert(detail::is_expected_v<Result> && SameAs<typename Result::error_type, E>,
                      "Expected::and_then callback must return Expected<U, E>");
        return has_val_ ? base::invoke(base::forward<F>(f), *storage_.ptr_) : Result(unexpect, base::move(storage_.err_));
    }

    template <class F>
    [[nodiscard]] constexpr auto and_then(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F, T &>>;
        static_assert(detail::is_expected_v<Result> && SameAs<typename Result::error_type, E>,
                      "Expected::and_then callback must return Expected<U, E>");
        return has_val_ ? base::invoke(base::forward<F>(f), *storage_.ptr_) : Result(unexpect, base::move(storage_.err_));
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) & {
        using U = remove_cv_t<invoke_result_t<F, T &>>;
        if (!has_val_) return Expected<U, E>(unexpect, storage_.err_);
        if constexpr (is_void_v<U>) {
            base::invoke(base::forward<F>(f), *storage_.ptr_);
            return Expected<void, E>{};
        } else {
            return Expected<U, E>(detail::ExpectedTransformValTag{}, base::forward<F>(f), *storage_.ptr_);
        }
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) const & {
        using U = remove_cv_t<invoke_result_t<F, T &>>;
        if (!has_val_) return Expected<U, E>(unexpect, storage_.err_);
        if constexpr (is_void_v<U>) {
            base::invoke(base::forward<F>(f), *storage_.ptr_);
            return Expected<void, E>{};
        } else {
            return Expected<U, E>(detail::ExpectedTransformValTag{}, base::forward<F>(f), *storage_.ptr_);
        }
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) && {
        using U = remove_cv_t<invoke_result_t<F, T &>>;
        if (!has_val_) return Expected<U, E>(unexpect, base::move(storage_.err_));
        if constexpr (is_void_v<U>) {
            base::invoke(base::forward<F>(f), *storage_.ptr_);
            return Expected<void, E>{};
        } else {
            return Expected<U, E>(detail::ExpectedTransformValTag{}, base::forward<F>(f), *storage_.ptr_);
        }
    }

    template <class F>
    [[nodiscard]] constexpr auto transform(F &&f) const && {
        using U = remove_cv_t<invoke_result_t<F, T &>>;
        if (!has_val_) return Expected<U, E>(unexpect, base::move(storage_.err_));
        if constexpr (is_void_v<U>) {
            base::invoke(base::forward<F>(f), *storage_.ptr_);
            return Expected<void, E>{};
        } else {
            return Expected<U, E>(detail::ExpectedTransformValTag{}, base::forward<F>(f), *storage_.ptr_);
        }
    }

    template <class F>
    [[nodiscard]] constexpr auto or_else(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F, E &>>;
        static_assert(detail::is_expected_of_t_v<Result, T &>, "Expected<T &, E>::or_else callback must return Expected<T &, G>");
        return has_val_ ? Result(*storage_.ptr_) : base::invoke(base::forward<F>(f), storage_.err_);
    }

    template <class F>
    [[nodiscard]] constexpr auto or_else(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F, const E &>>;
        static_assert(detail::is_expected_of_t_v<Result, T &>, "Expected<T &, E>::or_else callback must return Expected<T &, G>");
        return has_val_ ? Result(*storage_.ptr_) : base::invoke(base::forward<F>(f), storage_.err_);
    }

    template <class F>
    [[nodiscard]] constexpr auto or_else(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F, E &&>>;
        static_assert(detail::is_expected_of_t_v<Result, T &>, "Expected<T &, E>::or_else callback must return Expected<T &, G>");
        return has_val_ ? Result(*storage_.ptr_) : base::invoke(base::forward<F>(f), base::move(storage_.err_));
    }

    template <class F>
    [[nodiscard]] constexpr auto or_else(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F, const E &&>>;
        static_assert(detail::is_expected_of_t_v<Result, T &>, "Expected<T &, E>::or_else callback must return Expected<T &, G>");
        return has_val_ ? Result(*storage_.ptr_) : base::invoke(base::forward<F>(f), base::move(storage_.err_));
    }

    template <class F>
    [[nodiscard]] constexpr auto transform_error(F &&f) & {
        using G = remove_cv_t<invoke_result_t<F, E &>>;
        if (has_val_) return Expected<T &, G>(*storage_.ptr_);
        return Expected<T &, G>(detail::ExpectedTransformErrTag{}, base::forward<F>(f), storage_.err_);
    }

    template <class F>
    [[nodiscard]] constexpr auto transform_error(F &&f) const & {
        using G = remove_cv_t<invoke_result_t<F, const E &>>;
        if (has_val_) return Expected<T &, G>(*storage_.ptr_);
        return Expected<T &, G>(detail::ExpectedTransformErrTag{}, base::forward<F>(f), storage_.err_);
    }

    template <class F>
    [[nodiscard]] constexpr auto transform_error(F &&f) && {
        using G = remove_cv_t<invoke_result_t<F, E &&>>;
        if (has_val_) return Expected<T &, G>(*storage_.ptr_);
        return Expected<T &, G>(detail::ExpectedTransformErrTag{}, base::forward<F>(f), base::move(storage_.err_));
    }

    template <class F>
    [[nodiscard]] constexpr auto transform_error(F &&f) const && {
        using G = remove_cv_t<invoke_result_t<F, const E &&>>;
        if (has_val_) return Expected<T &, G>(*storage_.ptr_);
        return Expected<T &, G>(detail::ExpectedTransformErrTag{}, base::forward<F>(f), base::move(storage_.err_));
    }

private:
    union Storage {
        char uninit_;
        T *ptr_;
        E err_;

        constexpr explicit Storage(detail::ExpectedUninitTag) noexcept : uninit_(0) {}

        constexpr explicit Storage(InPlaceT, T *ptr) noexcept : ptr_(ptr) {}

        template <class... Args>
        constexpr explicit Storage(UnexpectT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
            : err_(base::forward<Args>(args)...) {}

        template <class F, class Arg>
        constexpr explicit Storage(detail::ExpectedTransformErrTag, F &&f, Arg &&arg)
            : err_(base::invoke(base::forward<F>(f), base::forward<Arg>(arg))) {}

        constexpr Storage(const Storage &)
            requires(is_trivially_copy_constructible_v<E>)
        = default;
        constexpr Storage(Storage &&)
            requires(is_trivially_move_constructible_v<E>)
        = default;
        constexpr Storage &operator=(const Storage &)
            requires(is_trivially_copy_assignable_v<E>)
        = default;
        constexpr Storage &operator=(Storage &&)
            requires(is_trivially_move_assignable_v<E>)
        = default;

        constexpr ~Storage()
            requires(is_trivially_destructible_v<E>)
        = default;

        constexpr ~Storage() {}
    };

    template <class F, class... Args>
    constexpr explicit Expected(detail::ExpectedTransformValTag, F &&f, Args &&...args)
        : storage_(in_place, base::addressof(base::invoke(base::forward<F>(f), base::forward<Args>(args)...))), has_val_(true) {
        static_assert(is_lvalue_reference_v<invoke_result_t<F, Args...>>, "Expected<T &, E>::transform cannot bind a temporary");
    }

    template <class F, class Arg>
    constexpr explicit Expected(detail::ExpectedTransformErrTag tag, F &&f, Arg &&arg)
        : storage_(tag, base::forward<F>(f), base::forward<Arg>(arg)), has_val_(false) {}

    constexpr void set_ptr(T *ptr) noexcept {
        if consteval {
            if constexpr (is_trivially_destructible_v<E> && is_trivially_move_assignable_v<E>) {
                storage_ = Storage(in_place, ptr);
                return;
            }
        }
        storage_.ptr_ = ptr;
    }

    template <class... Args>
    constexpr void construct_err(Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>) {
        if consteval {
            if constexpr (is_trivially_destructible_v<E> && is_trivially_move_assignable_v<E>) {
                storage_ = Storage(unexpect, base::forward<Args>(args)...);
                return;
            } else if constexpr (is_trivially_default_constructible_v<E> && is_trivially_move_assignable_v<E>) {
                storage_.err_ = E(base::forward<Args>(args)...);
                return;
            }
        }
        base::construct_at(base::addressof(storage_.err_), base::forward<Args>(args)...);
    }

    constexpr void destroy_err() noexcept {
        if (!has_val_) {
            base::destroy_at(base::addressof(storage_.err_));
        }
    }

    Storage storage_;
    bool has_val_;
};

template <class T1, class E1, class T2, class E2>
    requires(!is_void_v<T1> && !is_void_v<T2> &&
             requires(const Expected<T1, E1> &a, const Expected<T2, E2> &b) {
                 { *a == *b } -> ConvertibleTo<bool>;
                 { a.error() == b.error() } -> ConvertibleTo<bool>;
             })
[[nodiscard]] constexpr bool operator==(const Expected<T1, E1> &lhs, const Expected<T2, E2> &rhs) {
    if (lhs.has_value() != rhs.has_value()) return false;
    return lhs.has_value() ? static_cast<bool>(*lhs == *rhs) : static_cast<bool>(lhs.error() == rhs.error());
}

template <class E1, class E2>
    requires requires(const E1 &a, const E2 &b) {
        { a == b } -> ConvertibleTo<bool>;
    }
[[nodiscard]] constexpr bool operator==(const Expected<void, E1> &lhs, const Expected<void, E2> &rhs) {
    if (lhs.has_value() != rhs.has_value()) return false;
    return lhs.has_value() || static_cast<bool>(lhs.error() == rhs.error());
}

template <class T1, class E1, class T2, class E2>
    requires requires(const Expected<T1, E1> &a, const Expected<T2, E2> &b) {
        { a == b } -> ConvertibleTo<bool>;
    }
[[nodiscard]] constexpr bool operator!=(const Expected<T1, E1> &lhs, const Expected<T2, E2> &rhs) {
    return !(lhs == rhs);
}

template <class T, class E, class U>
    requires(!is_void_v<T> && !detail::is_expected_v<U> && !detail::is_unexpected_v<U> && !detail::is_ok_v<U> && !SameAs<U, OkTag> &&
             requires(const Expected<T, E> &a, const U &b) {
                 { *a == b } -> ConvertibleTo<bool>;
             })
[[nodiscard]] constexpr bool operator==(const Expected<T, E> &lhs, const U &val) {
    return lhs.has_value() && static_cast<bool>(*lhs == val);
}

template <class U, class T, class E>
    requires(!is_void_v<T> && !detail::is_expected_v<U> && !detail::is_unexpected_v<U> && !detail::is_ok_v<U> && !SameAs<U, OkTag> &&
             requires(const U &a, const Expected<T, E> &b) {
                 { a == *b } -> ConvertibleTo<bool>;
             })
[[nodiscard]] constexpr bool operator==(const U &val, const Expected<T, E> &rhs) {
    return rhs.has_value() && static_cast<bool>(val == *rhs);
}

template <class T, class E, class U>
    requires(!is_void_v<T> && !detail::is_expected_v<U> && !detail::is_unexpected_v<U> && !detail::is_ok_v<U> && !SameAs<U, OkTag> &&
             requires(const Expected<T, E> &a, const U &b) {
                 { *a == b } -> ConvertibleTo<bool>;
             })
[[nodiscard]] constexpr bool operator!=(const Expected<T, E> &lhs, const U &val) {
    return !(lhs == val);
}

template <class U, class T, class E>
    requires(!is_void_v<T> && !detail::is_expected_v<U> && !detail::is_unexpected_v<U> && !detail::is_ok_v<U> && !SameAs<U, OkTag> &&
             requires(const U &a, const Expected<T, E> &b) {
                 { a == *b } -> ConvertibleTo<bool>;
             })
[[nodiscard]] constexpr bool operator!=(const U &val, const Expected<T, E> &rhs) {
    return !(val == rhs);
}

template <class T, class E, class U>
    requires(!is_void_v<T> &&
             requires(const Expected<T, E> &a, const U &b) {
                 { *a == b } -> ConvertibleTo<bool>;
             })
[[nodiscard]] constexpr bool operator==(const Expected<T, E> &lhs, const Ok<U> &o) {
    return lhs.has_value() && static_cast<bool>(*lhs == o.value());
}

template <class U, class T, class E>
    requires(!is_void_v<T> &&
             requires(const U &a, const Expected<T, E> &b) {
                 { a == *b } -> ConvertibleTo<bool>;
             })
[[nodiscard]] constexpr bool operator==(const Ok<U> &o, const Expected<T, E> &rhs) {
    return rhs.has_value() && static_cast<bool>(o.value() == *rhs);
}

template <class T, class E, class U>
    requires(!is_void_v<T> &&
             requires(const Expected<T, E> &a, const U &b) {
                 { *a == b } -> ConvertibleTo<bool>;
             })
[[nodiscard]] constexpr bool operator!=(const Expected<T, E> &lhs, const Ok<U> &o) {
    return !(lhs == o);
}

template <class U, class T, class E>
    requires(!is_void_v<T> &&
             requires(const U &a, const Expected<T, E> &b) {
                 { a == *b } -> ConvertibleTo<bool>;
             })
[[nodiscard]] constexpr bool operator!=(const Ok<U> &o, const Expected<T, E> &rhs) {
    return !(o == rhs);
}

template <class E>
[[nodiscard]] constexpr bool operator==(const Expected<void, E> &lhs, OkTag) noexcept {
    return lhs.has_value();
}

template <class E>
[[nodiscard]] constexpr bool operator==(OkTag, const Expected<void, E> &rhs) noexcept {
    return rhs.has_value();
}

template <class E>
[[nodiscard]] constexpr bool operator!=(const Expected<void, E> &lhs, OkTag) noexcept {
    return !lhs.has_value();
}

template <class E>
[[nodiscard]] constexpr bool operator!=(OkTag, const Expected<void, E> &rhs) noexcept {
    return !rhs.has_value();
}

template <class T, class E, class G>
    requires requires(const E &a, const G &b) {
        { a == b } -> ConvertibleTo<bool>;
    }
[[nodiscard]] constexpr bool operator==(const Expected<T, E> &lhs, const Unexpected<G> &u) {
    return !lhs.has_value() && static_cast<bool>(lhs.error() == u.error());
}

template <class G, class T, class E>
    requires requires(const G &a, const E &b) {
        { a == b } -> ConvertibleTo<bool>;
    }
[[nodiscard]] constexpr bool operator==(const Unexpected<G> &u, const Expected<T, E> &rhs) {
    return !rhs.has_value() && static_cast<bool>(u.error() == rhs.error());
}

template <class T, class E, class G>
    requires requires(const E &a, const G &b) {
        { a == b } -> ConvertibleTo<bool>;
    }
[[nodiscard]] constexpr bool operator!=(const Expected<T, E> &lhs, const Unexpected<G> &u) {
    return !(lhs == u);
}

template <class G, class T, class E>
    requires requires(const G &a, const E &b) {
        { a == b } -> ConvertibleTo<bool>;
    }
[[nodiscard]] constexpr bool operator!=(const Unexpected<G> &u, const Expected<T, E> &rhs) {
    return !(u == rhs);
}

template <class T, class E>
constexpr void swap(Expected<T, E> &lhs, Expected<T, E> &rhs) noexcept(noexcept(lhs.swap(rhs)))
    requires requires { lhs.swap(rhs); }
{
    lhs.swap(rhs);
}

template <class E>
struct IsTriviallyRelocatable<Unexpected<E>> : bool_constant<is_trivially_relocatable_v<E>> {};

template <class T>
struct IsTriviallyRelocatable<Ok<T>> : bool_constant<is_trivially_relocatable_v<T>> {};

template <class T, class E>
struct IsTriviallyRelocatable<Expected<T, E>> : bool_constant<is_trivially_relocatable_v<T> && is_trivially_relocatable_v<E>> {};

template <class E>
struct IsTriviallyRelocatable<Expected<void, E>> : bool_constant<is_trivially_relocatable_v<E>> {};

template <class T, class E>
struct IsTriviallyRelocatable<Expected<T &, E>> : bool_constant<is_trivially_relocatable_v<E>> {};

} // namespace base
