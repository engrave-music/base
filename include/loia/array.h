#pragma once

#include "loia/optional.h"
#include "loia/span.h"
#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

template <class T, usize N>
struct Array {
    using value_type = T;
    using size_type = usize;
    using difference_type = isize;
    using reference = T &;
    using const_reference = const T &;
    using pointer = T *;
    using const_pointer = const T *;
    using iterator = T *;
    using const_iterator = const T *;

    T elems[N];

    [[nodiscard]] constexpr usize size() const noexcept { return N; }

    [[nodiscard]] constexpr bool empty() const noexcept { return false; }

    [[nodiscard]] constexpr T *data() noexcept [[clang::lifetimebound]] { return elems; }

    [[nodiscard]] constexpr const T *data() const noexcept [[clang::lifetimebound]] { return elems; }

    [[nodiscard]] constexpr T *begin() noexcept [[clang::lifetimebound]] { return elems; }

    [[nodiscard]] constexpr const T *begin() const noexcept [[clang::lifetimebound]] { return elems; }

    [[nodiscard]] constexpr T *end() noexcept [[clang::lifetimebound]] { return elems + N; }

    [[nodiscard]] constexpr const T *end() const noexcept [[clang::lifetimebound]] { return elems + N; }

    [[nodiscard]] constexpr T &front() noexcept [[clang::lifetimebound]] { return elems[0]; }

    [[nodiscard]] constexpr const T &front() const noexcept [[clang::lifetimebound]] { return elems[0]; }

    [[nodiscard]] constexpr T &back() noexcept [[clang::lifetimebound]] { return elems[N - 1]; }

    [[nodiscard]] constexpr const T &back() const noexcept [[clang::lifetimebound]] { return elems[N - 1]; }

    [[nodiscard]] constexpr T &operator[](usize i) noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < N);
        return elems[i];
    }

    [[nodiscard]] constexpr const T &operator[](usize i) const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < N);
        return elems[i];
    }

    [[nodiscard]] constexpr Optional<T &> get(usize i) noexcept [[clang::lifetimebound]] {
        if (i >= N) return nullopt;
        return elems[i];
    }

    [[nodiscard]] constexpr Optional<const T &> get(usize i) const noexcept [[clang::lifetimebound]] {
        if (i >= N) return nullopt;
        return elems[i];
    }

    [[nodiscard]] constexpr Span<T, N> span() noexcept [[clang::lifetimebound]] { return Span<T, N>(elems); }

    [[nodiscard]] constexpr Span<const T, N> span() const noexcept [[clang::lifetimebound]] { return Span<const T, N>(elems); }

    [[nodiscard]] constexpr Span<T, N> as_span() noexcept [[clang::lifetimebound]] { return Span<T, N>(elems); }

    [[nodiscard]] constexpr Span<const T, N> as_span() const noexcept [[clang::lifetimebound]] { return Span<const T, N>(elems); }

    constexpr void fill(const T &val) {
        for (usize i = 0; i < N; ++i) {
            elems[i] = val;
        }
    }

    constexpr void swap(Array &other) noexcept(noexcept(detail::adl_swap_impl::adl_swap(elems[0], other.elems[0]))) {
        for (usize i = 0; i < N; ++i) {
            detail::adl_swap_impl::adl_swap(elems[i], other.elems[i]);
        }
    }

    friend constexpr bool operator==(const Array &lhs, const Array &rhs) noexcept
        requires(NothrowEqComparable<T>)
    {
        for (usize i = 0; i < N; ++i) {
            if (!static_cast<bool>(lhs.elems[i] == rhs.elems[i])) return false;
        }
        return true;
    }

    friend constexpr bool operator!=(const Array &lhs, const Array &rhs) noexcept
        requires(NothrowEqComparable<T>)
    {
        return !(lhs == rhs);
    }

    friend constexpr bool operator<(const Array &lhs, const Array &rhs) noexcept
        requires(NothrowLtComparable<T>)
    {
        for (usize i = 0; i < N; ++i) {
            if (static_cast<bool>(lhs.elems[i] < rhs.elems[i])) return true;
            if (static_cast<bool>(rhs.elems[i] < lhs.elems[i])) return false;
        }
        return false;
    }

    friend constexpr bool operator<=(const Array &lhs, const Array &rhs) noexcept
        requires(NothrowLtComparable<T>)
    {
        return !(rhs < lhs);
    }

    friend constexpr bool operator>(const Array &lhs, const Array &rhs) noexcept
        requires(NothrowLtComparable<T>)
    {
        return rhs < lhs;
    }

    friend constexpr bool operator>=(const Array &lhs, const Array &rhs) noexcept
        requires(NothrowLtComparable<T>)
    {
        return !(lhs < rhs);
    }
};

template <class T>
struct Array<T, 0> {
    using value_type = T;
    using size_type = usize;
    using difference_type = isize;
    using reference = T &;
    using const_reference = const T &;
    using pointer = T *;
    using const_pointer = const T *;
    using iterator = T *;
    using const_iterator = const T *;

    [[nodiscard]] constexpr usize size() const noexcept { return 0; }

    [[nodiscard]] constexpr bool empty() const noexcept { return true; }

    [[nodiscard]] constexpr T *data() noexcept [[clang::lifetimebound]] { return nullptr; }

    [[nodiscard]] constexpr const T *data() const noexcept [[clang::lifetimebound]] { return nullptr; }

    [[nodiscard]] constexpr T *begin() noexcept [[clang::lifetimebound]] { return nullptr; }

    [[nodiscard]] constexpr const T *begin() const noexcept [[clang::lifetimebound]] { return nullptr; }

    [[nodiscard]] constexpr T *end() noexcept [[clang::lifetimebound]] { return nullptr; }

    [[nodiscard]] constexpr const T *end() const noexcept [[clang::lifetimebound]] { return nullptr; }

    [[nodiscard]] constexpr Optional<T &> get(usize) noexcept [[clang::lifetimebound]] { return nullopt; }

    [[nodiscard]] constexpr Optional<const T &> get(usize) const noexcept [[clang::lifetimebound]] { return nullopt; }

    [[nodiscard]] constexpr Span<T, 0> span() noexcept [[clang::lifetimebound]] { return Span<T, 0>{}; }

    [[nodiscard]] constexpr Span<const T, 0> span() const noexcept [[clang::lifetimebound]] { return Span<const T, 0>{}; }

    [[nodiscard]] constexpr Span<T, 0> as_span() noexcept [[clang::lifetimebound]] { return Span<T, 0>{}; }

    [[nodiscard]] constexpr Span<const T, 0> as_span() const noexcept [[clang::lifetimebound]] { return Span<const T, 0>{}; }

    constexpr void fill(const T &) noexcept {}

    constexpr void swap(Array &) noexcept {}

    friend constexpr bool operator==(const Array &, const Array &) noexcept
        requires(NothrowEqComparable<T>)
    {
        return true;
    }

    friend constexpr bool operator!=(const Array &, const Array &) noexcept
        requires(NothrowEqComparable<T>)
    {
        return false;
    }

    friend constexpr bool operator<(const Array &, const Array &) noexcept
        requires(NothrowLtComparable<T>)
    {
        return false;
    }

    friend constexpr bool operator<=(const Array &, const Array &) noexcept
        requires(NothrowLtComparable<T>)
    {
        return true;
    }

    friend constexpr bool operator>(const Array &, const Array &) noexcept
        requires(NothrowLtComparable<T>)
    {
        return false;
    }

    friend constexpr bool operator>=(const Array &, const Array &) noexcept
        requires(NothrowLtComparable<T>)
    {
        return true;
    }
};

template <class T, class... U>
    requires(SameAs<T, U> && ...)
Array(T, U...) -> Array<T, 1 + sizeof...(U)>;

template <class T, usize N>
constexpr void swap(Array<T, N> &lhs, Array<T, N> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class T, usize N>
struct IsTriviallyRelocatable<Array<T, N>> : bool_constant<is_trivially_relocatable_v<T>> {};

template <class T>
struct IsTriviallyRelocatable<Array<T, 0>> : true_type {};

} // namespace loia
