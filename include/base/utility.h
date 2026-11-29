#pragma once

#include "base/traits.h"

namespace base::detail {

struct PlacementTag {};

} // namespace base::detail

// Tagged placement new/delete (standard user-defined placement allocation
// functions; never displaces global ::operator new(size_t, void*) from <new>).
inline void *operator new(base::usize, void *p, base::detail::PlacementTag) noexcept { return p; }

inline void operator delete(void *, void *, base::detail::PlacementTag) noexcept {}

namespace base {

template <class T>
[[nodiscard]] constexpr T *addressof(T &arg) noexcept {
    return __builtin_addressof(arg);
}

template <class T>
const T *addressof(const T &&) = delete;

template <class T>
[[nodiscard]] constexpr remove_reference_t<T> &&move(T &&t) noexcept {
    return static_cast<remove_reference_t<T> &&>(t);
}

template <class T>
[[nodiscard]] constexpr T &&forward(remove_reference_t<T> &t) noexcept {
    return static_cast<T &&>(t);
}

template <class T>
[[nodiscard]] constexpr T &&forward(remove_reference_t<T> &&t) noexcept {
    static_assert(!is_lvalue_reference_v<T>, "cannot forward an rvalue as an lvalue");
    return static_cast<T &&>(t);
}

template <class T, class U = T>
constexpr T exchange(T &obj, U &&new_val) noexcept(is_nothrow_move_constructible_v<T> && is_nothrow_assignable_v<T &, U>) {
    T old = base::move(obj);
    obj = base::forward<U>(new_val);
    return old;
}

template <class T>
    requires(is_move_constructible_v<T> && is_move_assignable_v<T>)
constexpr void swap(T &a, T &b) noexcept(is_nothrow_move_constructible_v<T> && is_nothrow_move_assignable_v<T>) {
    T tmp = base::move(a);
    a = base::move(b);
    b = base::move(tmp);
}

template <class T, usize N>
    requires requires(T &a, T &b) { base::swap(a, b); }
constexpr void swap(T (&a)[N], T (&b)[N]) noexcept(noexcept(base::swap(a[0], b[0]))) {
    for (usize i = 0; i < N; ++i) {
        base::swap(a[i], b[i]);
    }
}

struct InPlaceT {
    explicit constexpr InPlaceT() = default;
};

using in_place_t = InPlaceT;

inline constexpr InPlaceT in_place{};

template <class A, class B>
struct Pair {
    using first_type = A;
    using second_type = B;

    A first;
    B second;

    constexpr void swap(Pair &other) noexcept(noexcept(base::swap(first, other.first)) && noexcept(base::swap(second, other.second))) {
        base::swap(first, other.first);
        base::swap(second, other.second);
    }

    friend constexpr bool operator==(const Pair &lhs, const Pair &rhs) = default;

    friend constexpr bool operator<(const Pair &lhs, const Pair &rhs) {
        if (lhs.first < rhs.first) return true;
        if (rhs.first < lhs.first) return false;
        return lhs.second < rhs.second;
    }

    friend constexpr bool operator<=(const Pair &lhs, const Pair &rhs) { return !(rhs < lhs); }

    friend constexpr bool operator>(const Pair &lhs, const Pair &rhs) { return rhs < lhs; }

    friend constexpr bool operator>=(const Pair &lhs, const Pair &rhs) { return !(lhs < rhs); }
};

template <class A, class B>
Pair(A, B) -> Pair<A, B>;

template <class A, class B>
constexpr void swap(Pair<A, B> &lhs, Pair<A, B> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <Enum E>
[[nodiscard]] constexpr underlying_type_t<E> to_underlying(E e) noexcept {
    return static_cast<underlying_type_t<E>>(e);
}

template <class F>
class [[nodiscard]] Defer {
public:
    constexpr explicit Defer(F fn) noexcept(is_nothrow_move_constructible_v<F>) : fn_(base::move(fn)), active_(true) {}

    constexpr Defer(Defer &&other) noexcept(is_nothrow_move_constructible_v<F>)
        : fn_(base::move(other.fn_)), active_(base::exchange(other.active_, false)) {}

    Defer(const Defer &) = delete;
    Defer &operator=(const Defer &) = delete;
    Defer &operator=(Defer &&) = delete;

    constexpr ~Defer() {
        if (active_) {
            fn_();
        }
    }

    constexpr void dismiss() noexcept { active_ = false; }

    [[nodiscard]] constexpr bool active() const noexcept { return active_; }

private:
    F fn_;
    bool active_;
};

template <class F>
Defer(F) -> Defer<F>;

template <class F>
[[nodiscard]] constexpr Defer<decay_t<F>> make_defer(F &&fn) noexcept(is_nothrow_constructible_v<decay_t<F>, F>) {
    return Defer<decay_t<F>>(base::forward<F>(fn));
}

template <class F, class... Args>
    requires(is_invocable_v<F, Args...>)
constexpr invoke_result_t<F, Args...> invoke(F &&f, Args &&...args) noexcept(is_nothrow_invocable_v<F, Args...>) {
    if constexpr (is_member_function_pointer_v<remove_cvref_t<F>>) {
        return []<class PM, class T1, class... Rest>(PM &&pm, T1 &&t1, Rest &&...rest) noexcept(
                   is_nothrow_invocable_v<PM, T1, Rest...>) -> invoke_result_t<PM, T1, Rest...> {
            using C = detail::member_ptr_class_t<PM>;
            if constexpr (is_base_of_v<C, remove_cvref_t<T1>>) {
                return (base::forward<T1>(t1).*pm)(base::forward<Rest>(rest)...);
            } else if constexpr (detail::RefWrapper<T1>) {
                return (t1.get().*pm)(base::forward<Rest>(rest)...);
            } else {
                return ((*base::forward<T1>(t1)).*pm)(base::forward<Rest>(rest)...);
            }
        }(base::forward<F>(f), base::forward<Args>(args)...);
    } else if constexpr (is_member_object_pointer_v<remove_cvref_t<F>>) {
        return []<class PM, class T1>(PM &&pm, T1 &&t1) noexcept(is_nothrow_invocable_v<PM, T1>) -> invoke_result_t<PM, T1> {
            using C = detail::member_ptr_class_t<PM>;
            if constexpr (is_base_of_v<C, remove_cvref_t<T1>>) {
                return base::forward<T1>(t1).*pm;
            } else if constexpr (detail::RefWrapper<T1>) {
                return t1.get().*pm;
            } else {
                return (*base::forward<T1>(t1)).*pm;
            }
        }(base::forward<F>(f), base::forward<Args>(args)...);
    } else {
        return base::forward<F>(f)(base::forward<Args>(args)...);
    }
}

namespace detail {

struct IgnoreT {
    template <class T>
    constexpr const IgnoreT &operator=(const T &) const noexcept {
        return *this;
    }
};

} // namespace detail

inline constexpr detail::IgnoreT ignore{};

template <class T, class... Args>
    requires(is_constructible_v<T, Args...>)
constexpr T *construct_at(T *p, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
    if consteval {
        if constexpr (is_trivially_default_constructible_v<T> && is_assignable_v<T &, T>) {
            *p = T(base::forward<Args>(args)...);
            return p;
        }
    }
    return ::new (static_cast<void *>(p), detail::PlacementTag{}) T(base::forward<Args>(args)...);
}

template <class T>
constexpr void destroy_at(T *p) noexcept {
    if constexpr (is_array_v<T>) {
        for (auto &elem : *p) {
            base::destroy_at(base::addressof(elem));
        }
    } else if constexpr (!is_trivially_destructible_v<T>) {
        p->~T();
    }
}

namespace detail {

using base::construct_at;
using base::destroy_at;

} // namespace detail

} // namespace base
