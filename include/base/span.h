#pragma once

#include "base/optional.h"
#include "base/traits.h"
#include "base/utility.h"

namespace base {

inline constexpr usize dynamic_extent = static_cast<usize>(-1);

template <class T, usize Extent = dynamic_extent>
class Span;

template <class T, usize N>
struct Array;

namespace detail {

template <class T>
inline constexpr bool is_span_v = false;

template <class T, usize E>
inline constexpr bool is_span_v<Span<T, E>> = true;

template <class T>
inline constexpr bool is_span_base_array_v = false;

template <class T, usize N>
inline constexpr bool is_span_base_array_v<Array<T, N>> = true;

template <class From, class To>
concept SpanQualificationConvertible = is_convertible_v<From (*)[], To (*)[]>;

template <class R, class T>
concept ContiguousRangeFor =
    !is_span_v<remove_cvref_t<R>> && !is_span_base_array_v<remove_cvref_t<R>> && !is_array_v<remove_cvref_t<R>> && requires(R &&r) {
        { r.data() };
        requires is_pointer_v<decltype(r.data())>;
        requires SpanQualificationConvertible<remove_pointer_t<decltype(r.data())>, T>;
        { r.size() } -> Integral;
    };

// Owning containers expose .clear() (Vec, SmallVec, String, std::vector, std::string) or
// .fill() (std::array); non-owning views (StrView, std::string_view, std::span) have neither.
template <class R>
concept OwningContiguousRange = requires(remove_cvref_t<R> &r) { r.clear(); } || requires(remove_cvref_t<R> &r) { r.fill(*r.data()); };

template <class T, usize Extent>
struct SpanStorage {
    T *data_ = nullptr;
    static constexpr usize size_ = Extent;

    constexpr SpanStorage() noexcept = default;

    constexpr SpanStorage(T *ptr, usize) noexcept : data_(ptr) {}
};

template <class T>
struct SpanStorage<T, dynamic_extent> {
    T *data_ = nullptr;
    usize size_ = 0;

    constexpr SpanStorage() noexcept = default;

    constexpr SpanStorage(T *ptr, usize count) noexcept : data_(ptr), size_(count) {}
};

} // namespace detail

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
        requires(Extent == dynamic_extent || Extent == 0)
    = default;

    constexpr Span(const Span &) noexcept = default;
    constexpr Span &operator=(const Span &) noexcept = default;

    constexpr explicit(Extent != dynamic_extent) Span(T *ptr, usize count) noexcept : storage_(ptr, count) {
        if constexpr (Extent != dynamic_extent) {
            detail::debug_assert(count == Extent);
        }
    }

    constexpr explicit(Extent != dynamic_extent) Span(T *first, T *last) noexcept : storage_(first, static_cast<usize>(last - first)) {
        detail::debug_assert(first <= last);
        if constexpr (Extent != dynamic_extent) {
            detail::debug_assert(static_cast<usize>(last - first) == Extent);
        }
    }

    template <class U, usize N>
        requires((Extent == dynamic_extent || N == Extent) && detail::SpanQualificationConvertible<U, T>)
    constexpr Span([[clang::lifetimebound]] U (&arr)[N]) noexcept : storage_(arr, N) {}

    template <class U, usize N>
        requires((Extent == dynamic_extent || N == Extent) && detail::SpanQualificationConvertible<U, T>)
    constexpr Span(Array<U, N> &arr [[clang::lifetimebound]]) noexcept : storage_(arr.data(), N) {}

    template <class U, usize N>
        requires((Extent == dynamic_extent || N == Extent) && detail::SpanQualificationConvertible<const U, T>)
    constexpr Span(const Array<U, N> &arr [[clang::lifetimebound]]) noexcept : storage_(arr.data(), N) {}

    template <class U, usize E>
        requires((Extent == dynamic_extent || E == Extent || E == dynamic_extent) && detail::SpanQualificationConvertible<U, T>)
    constexpr explicit(Extent != dynamic_extent && E == dynamic_extent) Span(const Span<U, E> &other) noexcept
        : storage_(other.data(), other.size()) {
        if constexpr (Extent != dynamic_extent && E == dynamic_extent) {
            detail::debug_assert(other.size() == Extent);
        }
    }

    template <class R>
        requires(detail::ContiguousRangeFor<R, T> && detail::OwningContiguousRange<R> && (is_const_v<T> || is_lvalue_reference_v<R>) )
    constexpr explicit(Extent != dynamic_extent) Span(R &&r [[clang::lifetimebound]]) noexcept
        : storage_(r.data(), static_cast<usize>(r.size())) {
        if constexpr (Extent != dynamic_extent) {
            if constexpr (is_signed_v<remove_cvref_t<decltype(r.size())>>) {
                detail::debug_assert(r.size() >= 0 && static_cast<usize>(r.size()) == Extent);
            } else {
                detail::debug_assert(static_cast<usize>(r.size()) == Extent);
            }
        }
    }

    template <class R>
        requires(detail::ContiguousRangeFor<R, T> && !detail::OwningContiguousRange<R> && (is_const_v<T> || is_lvalue_reference_v<R>) )
    constexpr explicit(Extent != dynamic_extent) Span(R &&r) noexcept : storage_(r.data(), static_cast<usize>(r.size())) {
        if constexpr (Extent != dynamic_extent) {
            if constexpr (is_signed_v<remove_cvref_t<decltype(r.size())>>) {
                detail::debug_assert(r.size() >= 0 && static_cast<usize>(r.size()) == Extent);
            } else {
                detail::debug_assert(static_cast<usize>(r.size()) == Extent);
            }
        }
    }

    [[nodiscard]] constexpr T *data() const noexcept { return storage_.data_; }

    [[nodiscard]] constexpr usize size() const noexcept { return storage_.size_; }

    [[nodiscard]] constexpr usize size_bytes() const noexcept { return storage_.size_ * sizeof(T); }

    [[nodiscard]] constexpr bool empty() const noexcept { return storage_.size_ == 0; }

    [[nodiscard]] constexpr T *begin() const noexcept { return storage_.data_; }

    [[nodiscard]] constexpr T *end() const noexcept { return storage_.data_ + storage_.size_; }

    [[nodiscard]] constexpr T &front() const noexcept
        requires(Extent == dynamic_extent || Extent > 0)
    {
        if constexpr (Extent == dynamic_extent) {
            detail::debug_assert(storage_.size_ > 0);
        }
        return storage_.data_[0];
    }

    [[nodiscard]] constexpr T &back() const noexcept
        requires(Extent == dynamic_extent || Extent > 0)
    {
        if constexpr (Extent == dynamic_extent) {
            detail::debug_assert(storage_.size_ > 0);
        }
        return storage_.data_[storage_.size_ - 1];
    }

    [[nodiscard]] constexpr T &operator[](usize i) const noexcept {
        if constexpr (Extent == 0) {
            detail::debug_assert(false);
        } else {
            detail::debug_assert(i < storage_.size_);
        }
        return storage_.data_[i];
    }

    [[nodiscard]] constexpr Optional<T &> get(usize i) const noexcept {
        if constexpr (Extent == 0) {
            return nullopt;
        } else {
            if (i >= storage_.size_) return nullopt;
            return storage_.data_[i];
        }
    }

    template <usize Count>
        requires(Extent == dynamic_extent || Count <= Extent)
    [[nodiscard]] constexpr Span<T, Count> first() const noexcept {
        if constexpr (Extent == dynamic_extent && Count > 0) {
            detail::debug_assert(Count <= storage_.size_);
        }
        return Span<T, Count>(storage_.data_, Count);
    }

    [[nodiscard]] constexpr Span<T> first(usize count) const noexcept {
        detail::debug_assert(count <= storage_.size_);
        return Span<T>(storage_.data_, count);
    }

    template <usize Count>
        requires(Extent == dynamic_extent || Count <= Extent)
    [[nodiscard]] constexpr Span<T, Count> last() const noexcept {
        if constexpr (Extent == dynamic_extent && Count > 0) {
            detail::debug_assert(Count <= storage_.size_);
        }
        return Span<T, Count>(storage_.data_ + (storage_.size_ - Count), Count);
    }

    [[nodiscard]] constexpr Span<T> last(usize count) const noexcept {
        detail::debug_assert(count <= storage_.size_);
        return Span<T>(storage_.data_ + (storage_.size_ - count), count);
    }

    template <usize Offset, usize Count = dynamic_extent>
        requires(Extent == dynamic_extent || (Offset <= Extent && (Count == dynamic_extent || Count <= Extent - Offset)))
    [[nodiscard]] constexpr auto subspan() const noexcept {
        if constexpr (Extent == dynamic_extent) {
            if constexpr (Offset > 0) detail::debug_assert(Offset <= storage_.size_);
            if constexpr (Count == dynamic_extent) {
                return Span<T>(storage_.data_ + Offset, storage_.size_ - Offset);
            } else {
                if constexpr (Count > 0) detail::debug_assert(Count <= storage_.size_ - Offset);
                return Span<T, Count>(storage_.data_ + Offset, Count);
            }
        } else {
            if constexpr (Count == dynamic_extent) {
                return Span<T, Extent - Offset>(storage_.data_ + Offset, Extent - Offset);
            } else {
                return Span<T, Count>(storage_.data_ + Offset, Count);
            }
        }
    }

    [[nodiscard]] constexpr Span<T> subspan(usize offset) const noexcept {
        detail::debug_assert(offset <= storage_.size_);
        return Span<T>(storage_.data_ + offset, storage_.size_ - offset);
    }

    [[nodiscard]] constexpr Span<T> subspan(usize offset, usize count) const noexcept {
        detail::debug_assert(offset <= storage_.size_);
        detail::debug_assert(count <= storage_.size_ - offset);
        return Span<T>(storage_.data_ + offset, count);
    }

    constexpr void swap(Span &other) noexcept {
        base::swap(storage_.data_, other.storage_.data_);
        if constexpr (Extent == dynamic_extent) {
            base::swap(storage_.size_, other.storage_.size_);
        }
    }

private:
    detail::SpanStorage<T, Extent> storage_{};
};

template <class T, usize N>
Span(T (&)[N]) -> Span<T, N>;

template <class T, usize N>
Span(Array<T, N> &) -> Span<T, N>;

template <class T, usize N>
Span(const Array<T, N> &) -> Span<const T, N>;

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
