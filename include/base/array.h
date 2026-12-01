#pragma once

#include "base/span.h"
#include "base/traits.h"
#include "base/utility.h"

namespace base {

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

    [[nodiscard]] constexpr T *data() noexcept { return elems; }

    [[nodiscard]] constexpr const T *data() const noexcept { return elems; }

    [[nodiscard]] constexpr T *begin() noexcept { return elems; }

    [[nodiscard]] constexpr const T *begin() const noexcept { return elems; }

    [[nodiscard]] constexpr T *end() noexcept { return elems + N; }

    [[nodiscard]] constexpr const T *end() const noexcept { return elems + N; }

    [[nodiscard]] constexpr T &front() noexcept { return elems[0]; }

    [[nodiscard]] constexpr const T &front() const noexcept { return elems[0]; }

    [[nodiscard]] constexpr T &back() noexcept { return elems[N - 1]; }

    [[nodiscard]] constexpr const T &back() const noexcept { return elems[N - 1]; }

    [[nodiscard]] constexpr T &operator[](usize i) noexcept {
        detail::debug_assert(i < N);
        return elems[i];
    }

    [[nodiscard]] constexpr const T &operator[](usize i) const noexcept {
        detail::debug_assert(i < N);
        return elems[i];
    }

    [[nodiscard]] constexpr T *get(usize i) noexcept { return i < N ? elems + i : nullptr; }

    [[nodiscard]] constexpr const T *get(usize i) const noexcept { return i < N ? elems + i : nullptr; }

    [[nodiscard]] constexpr Span<T, N> as_span() noexcept { return Span<T, N>(elems); }

    [[nodiscard]] constexpr Span<const T, N> as_span() const noexcept { return Span<const T, N>(elems); }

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

    friend constexpr bool operator==(const Array &lhs, const Array &rhs) {
        for (usize i = 0; i < N; ++i) {
            if (!(lhs.elems[i] == rhs.elems[i])) return false;
        }
        return true;
    }

    friend constexpr bool operator!=(const Array &lhs, const Array &rhs) { return !(lhs == rhs); }

    friend constexpr bool operator<(const Array &lhs, const Array &rhs) {
        for (usize i = 0; i < N; ++i) {
            if (lhs.elems[i] < rhs.elems[i]) return true;
            if (rhs.elems[i] < lhs.elems[i]) return false;
        }
        return false;
    }

    friend constexpr bool operator<=(const Array &lhs, const Array &rhs) { return !(rhs < lhs); }

    friend constexpr bool operator>(const Array &lhs, const Array &rhs) { return rhs < lhs; }

    friend constexpr bool operator>=(const Array &lhs, const Array &rhs) { return !(lhs < rhs); }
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

    [[nodiscard]] constexpr T *data() noexcept { return nullptr; }

    [[nodiscard]] constexpr const T *data() const noexcept { return nullptr; }

    [[nodiscard]] constexpr T *begin() noexcept { return nullptr; }

    [[nodiscard]] constexpr const T *begin() const noexcept { return nullptr; }

    [[nodiscard]] constexpr T *end() noexcept { return nullptr; }

    [[nodiscard]] constexpr const T *end() const noexcept { return nullptr; }

    [[nodiscard]] constexpr T *get(usize) noexcept { return nullptr; }

    [[nodiscard]] constexpr const T *get(usize) const noexcept { return nullptr; }

    [[nodiscard]] constexpr Span<T, 0> as_span() noexcept { return Span<T, 0>{}; }

    [[nodiscard]] constexpr Span<const T, 0> as_span() const noexcept { return Span<const T, 0>{}; }

    constexpr void fill(const T &) noexcept {}

    constexpr void swap(Array &) noexcept {}

    friend constexpr bool operator==(const Array &, const Array &) noexcept { return true; }

    friend constexpr bool operator!=(const Array &, const Array &) noexcept { return false; }

    friend constexpr bool operator<(const Array &, const Array &) noexcept { return false; }

    friend constexpr bool operator<=(const Array &, const Array &) noexcept { return true; }

    friend constexpr bool operator>(const Array &, const Array &) noexcept { return false; }

    friend constexpr bool operator>=(const Array &, const Array &) noexcept { return true; }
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

} // namespace base
