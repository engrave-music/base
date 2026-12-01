#pragma once

#include "base/traits.h"
#include "base/utility.h"

namespace base {

inline constexpr usize dynamic_extent = static_cast<usize>(-1);

template <class T, usize Extent = dynamic_extent>
class Span;

namespace detail {

template <class T>
inline constexpr bool is_span_v = false;

template <class T, usize E>
inline constexpr bool is_span_v<Span<T, E>> = true;

template <class From, class To>
concept SpanQualificationConvertible = is_convertible_v<From (*)[], To (*)[]>;

template <class R, class T>
concept ContiguousRangeFor = !is_span_v<remove_cvref_t<R>> && !is_array_v<remove_cvref_t<R>> && requires(R &&r) {
    { r.data() };
    requires is_pointer_v<decltype(r.data())>;
    requires SpanQualificationConvertible<remove_pointer_t<decltype(r.data())>, T>;
    { r.size() } -> Integral;
};

} // namespace detail

template <class T>
class Span<T, dynamic_extent> {
public:
    using element_type = T;
    using value_type = remove_cv_t<T>;
    using size_type = usize;
    using difference_type = isize;
    using pointer = T *;
    using const_pointer = const T *;
    using reference = T &;
    using const_reference = const T &;
    using iterator = T *;

    static constexpr usize extent = dynamic_extent;

    constexpr Span() noexcept = default;
    constexpr Span(const Span &) noexcept = default;
    constexpr Span &operator=(const Span &) noexcept = default;

    constexpr Span(T *ptr, usize count) noexcept : data_(ptr), size_(count) {}

    constexpr Span(T *first, T *last) noexcept : data_(first), size_(static_cast<usize>(last - first)) {
        detail::debug_assert(first <= last);
    }

    template <class U, usize N>
        requires(detail::SpanQualificationConvertible<U, T>)
    constexpr Span(U (&arr)[N]) noexcept : data_(arr), size_(N) {}

    template <class U, usize E>
        requires(detail::SpanQualificationConvertible<U, T>)
    constexpr Span(const Span<U, E> &other) noexcept : data_(other.data()), size_(other.size()) {}

    template <class R>
        requires(detail::ContiguousRangeFor<R, T> && (is_const_v<T> || is_lvalue_reference_v<R>) )
    constexpr Span(R &&r) noexcept : data_(r.data()), size_(static_cast<usize>(r.size())) {}

    [[nodiscard]] constexpr T *data() const noexcept { return data_; }

    [[nodiscard]] constexpr usize size() const noexcept { return size_; }

    [[nodiscard]] constexpr usize size_bytes() const noexcept { return size_ * sizeof(T); }

    [[nodiscard]] constexpr bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] constexpr T *begin() const noexcept { return data_; }

    [[nodiscard]] constexpr T *end() const noexcept { return data_ + size_; }

    [[nodiscard]] constexpr T &front() const noexcept {
        detail::debug_assert(size_ > 0);
        return data_[0];
    }

    [[nodiscard]] constexpr T &back() const noexcept {
        detail::debug_assert(size_ > 0);
        return data_[size_ - 1];
    }

    [[nodiscard]] constexpr T &operator[](usize i) const noexcept {
        detail::debug_assert(i < size_);
        return data_[i];
    }

    template <usize Count>
    [[nodiscard]] constexpr Span<T, Count> first() const noexcept {
        if constexpr (Count > 0) detail::debug_assert(Count <= size_);
        return Span<T, Count>(data_, Count);
    }

    [[nodiscard]] constexpr Span<T> first(usize count) const noexcept {
        detail::debug_assert(count <= size_);
        return Span<T>(data_, count);
    }

    template <usize Count>
    [[nodiscard]] constexpr Span<T, Count> last() const noexcept {
        if constexpr (Count > 0) detail::debug_assert(Count <= size_);
        return Span<T, Count>(data_ + (size_ - Count), Count);
    }

    [[nodiscard]] constexpr Span<T> last(usize count) const noexcept {
        detail::debug_assert(count <= size_);
        return Span<T>(data_ + (size_ - count), count);
    }

    template <usize Offset, usize Count = dynamic_extent>
    [[nodiscard]] constexpr Span<T, Count> subspan() const noexcept {
        if constexpr (Offset > 0) detail::debug_assert(Offset <= size_);
        if constexpr (Count == dynamic_extent) {
            return Span<T>(data_ + Offset, size_ - Offset);
        } else {
            if constexpr (Count > 0) detail::debug_assert(Count <= size_ - Offset);
            return Span<T, Count>(data_ + Offset, Count);
        }
    }

    [[nodiscard]] constexpr Span<T> subspan(usize offset, usize count = dynamic_extent) const noexcept {
        detail::debug_assert(offset <= size_);
        const usize n = count == dynamic_extent ? size_ - offset : count;
        detail::debug_assert(n <= size_ - offset);
        return Span<T>(data_ + offset, n);
    }

    constexpr void swap(Span &other) noexcept {
        base::swap(data_, other.data_);
        base::swap(size_, other.size_);
    }

private:
    T *data_ = nullptr;
    usize size_ = 0;
};

template <class T, usize Extent>
class Span {
public:
    using element_type = T;
    using value_type = remove_cv_t<T>;
    using size_type = usize;
    using difference_type = isize;
    using pointer = T *;
    using const_pointer = const T *;
    using reference = T &;
    using const_reference = const T &;
    using iterator = T *;

    static constexpr usize extent = Extent;

    constexpr Span() noexcept
        requires(Extent == 0)
    = default;

    constexpr Span(const Span &) noexcept = default;
    constexpr Span &operator=(const Span &) noexcept = default;

    constexpr explicit Span(T *ptr, usize count) noexcept : data_(ptr) { detail::debug_assert(count == Extent); }

    constexpr explicit Span(T *first, T *last) noexcept : data_(first) {
        detail::debug_assert(first <= last && static_cast<usize>(last - first) == Extent);
    }

    template <class U, usize N>
        requires(N == Extent && detail::SpanQualificationConvertible<U, T>)
    constexpr Span(U (&arr)[N]) noexcept : data_(arr) {}

    template <class U, usize E>
        requires((E == Extent || E == dynamic_extent) && detail::SpanQualificationConvertible<U, T>)
    constexpr explicit(E == dynamic_extent) Span(const Span<U, E> &other) noexcept : data_(other.data()) {
        if constexpr (E == dynamic_extent) detail::debug_assert(other.size() == Extent);
    }

    template <class R>
        requires(detail::ContiguousRangeFor<R, T> && (is_const_v<T> || is_lvalue_reference_v<R>) )
    constexpr explicit Span(R &&r) noexcept : data_(r.data()) {
        if constexpr (is_signed_v<remove_cvref_t<decltype(r.size())>>) {
            detail::debug_assert(r.size() >= 0 && static_cast<usize>(r.size()) == Extent);
        } else {
            detail::debug_assert(static_cast<usize>(r.size()) == Extent);
        }
    }

    [[nodiscard]] constexpr T *data() const noexcept { return data_; }

    [[nodiscard]] constexpr usize size() const noexcept { return Extent; }

    [[nodiscard]] constexpr usize size_bytes() const noexcept { return Extent * sizeof(T); }

    [[nodiscard]] constexpr bool empty() const noexcept { return Extent == 0; }

    [[nodiscard]] constexpr T *begin() const noexcept { return data_; }

    [[nodiscard]] constexpr T *end() const noexcept { return data_ + Extent; }

    [[nodiscard]] constexpr T &front() const noexcept
        requires(Extent > 0)
    {
        return data_[0];
    }

    [[nodiscard]] constexpr T &back() const noexcept
        requires(Extent > 0)
    {
        return data_[Extent - 1];
    }

    [[nodiscard]] constexpr T &operator[](usize i) const noexcept {
        if constexpr (Extent == 0) {
            detail::debug_assert(false);
        } else {
            detail::debug_assert(i < Extent);
        }
        return data_[i];
    }

    template <usize Count>
        requires(Count <= Extent)
    [[nodiscard]] constexpr Span<T, Count> first() const noexcept {
        return Span<T, Count>(data_, Count);
    }

    [[nodiscard]] constexpr Span<T> first(usize count) const noexcept {
        detail::debug_assert(count <= Extent);
        return Span<T>(data_, count);
    }

    template <usize Count>
        requires(Count <= Extent)
    [[nodiscard]] constexpr Span<T, Count> last() const noexcept {
        return Span<T, Count>(data_ + (Extent - Count), Count);
    }

    [[nodiscard]] constexpr Span<T> last(usize count) const noexcept {
        detail::debug_assert(count <= Extent);
        return Span<T>(data_ + (Extent - count), count);
    }

    template <usize Offset, usize Count = dynamic_extent>
        requires(Offset <= Extent && (Count == dynamic_extent || Count <= Extent - Offset))
    [[nodiscard]] constexpr auto subspan() const noexcept {
        if constexpr (Count == dynamic_extent) {
            return Span<T, Extent - Offset>(data_ + Offset, Extent - Offset);
        } else {
            return Span<T, Count>(data_ + Offset, Count);
        }
    }

    [[nodiscard]] constexpr Span<T> subspan(usize offset, usize count = dynamic_extent) const noexcept {
        detail::debug_assert(offset <= Extent);
        const usize n = count == dynamic_extent ? Extent - offset : count;
        detail::debug_assert(n <= Extent - offset);
        return Span<T>(data_ + offset, n);
    }

    constexpr void swap(Span &other) noexcept { base::swap(data_, other.data_); }

private:
    T *data_ = nullptr;
};

template <class T, usize N>
Span(T (&)[N]) -> Span<T, N>;

template <class T>
Span(T *, usize) -> Span<T>;

template <class T>
Span(T *, T *) -> Span<T>;

template <class R>
    requires requires(R &&r) {
        { r.data() };
        requires is_pointer_v<decltype(r.data())>;
        { r.size() } -> Integral;
    }
Span(R &&) -> Span<remove_pointer_t<decltype(declval<R &>().data())>>;

template <class T, usize E>
constexpr void swap(Span<T, E> &lhs, Span<T, E> &rhs) noexcept {
    lhs.swap(rhs);
}

template <class T, usize E>
[[nodiscard]] auto as_bytes(Span<T, E> s) noexcept {
    constexpr usize ByteExtent = E == dynamic_extent ? dynamic_extent : E * sizeof(T);
    return Span<const u8, ByteExtent>(reinterpret_cast<const u8 *>(s.data()), s.size_bytes());
}

template <class T, usize E>
    requires(!is_const_v<T>)
[[nodiscard]] auto as_writable_bytes(Span<T, E> s) noexcept {
    constexpr usize ByteExtent = E == dynamic_extent ? dynamic_extent : E * sizeof(T);
    return Span<u8, ByteExtent>(reinterpret_cast<u8 *>(s.data()), s.size_bytes());
}

} // namespace base
