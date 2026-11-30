#pragma once

#include "base/alloc.h"
#include "base/traits.h"
#include "base/utility.h"

namespace base {

template <class T>
struct Box {
    static_assert(!is_reference_v<T>, "base::Box cannot hold a reference type");
    static_assert(!is_void_v<T>, "base::Box cannot hold void");
    static_assert(!is_array_v<T>, "base::Box cannot hold an array type");

    using element_type = T;

    constexpr Box() noexcept = default;

    constexpr Box(nullptr_t) noexcept : ptr_(nullptr) {}

    [[nodiscard]] static constexpr Box from_raw(T *ptr) noexcept { return Box(ptr); }

    Box(const Box &) = delete;
    Box &operator=(const Box &) = delete;

    constexpr Box(Box &&other) noexcept : ptr_(base::exchange(other.ptr_, nullptr)) {}

    Box &operator=(Box &&other) noexcept {
        if (this != base::addressof(other)) {
            reset(other.release());
        }
        return *this;
    }

    Box &operator=(nullptr_t) noexcept {
        reset();
        return *this;
    }

    ~Box() noexcept { reset(); }

    [[nodiscard]] constexpr T *get() const noexcept { return ptr_; }

    [[nodiscard]] constexpr T &operator*() const noexcept {
#ifndef NDEBUG
        if (ptr_ == nullptr) __builtin_trap();
#endif
        return *ptr_;
    }

    [[nodiscard]] constexpr T *operator->() const noexcept {
#ifndef NDEBUG
        if (ptr_ == nullptr) __builtin_trap();
#endif
        return ptr_;
    }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return ptr_ != nullptr; }

    [[nodiscard]] constexpr T *release() noexcept { return base::exchange(ptr_, nullptr); }

    void reset(T *ptr = nullptr) noexcept {
        T *old = base::exchange(ptr_, ptr);
        if (old != nullptr) {
            base::destroy_at(old);
            base::free_bytes(old, sizeof(T), alignof(T));
        }
    }

    constexpr void swap(Box &other) noexcept { base::swap(ptr_, other.ptr_); }

private:
    constexpr explicit Box(T *ptr) noexcept : ptr_(ptr) {}

    T *ptr_ = nullptr;
};

template <class T>
constexpr void swap(Box<T> &lhs, Box<T> &rhs) noexcept {
    lhs.swap(rhs);
}

template <class T, class U>
[[nodiscard]] constexpr bool operator==(const Box<T> &lhs, const Box<U> &rhs) noexcept {
    return lhs.get() == rhs.get();
}

template <class T, class U>
[[nodiscard]] constexpr bool operator!=(const Box<T> &lhs, const Box<U> &rhs) noexcept {
    return lhs.get() != rhs.get();
}

template <class T>
[[nodiscard]] constexpr bool operator==(const Box<T> &lhs, nullptr_t) noexcept {
    return lhs.get() == nullptr;
}

template <class T>
[[nodiscard]] constexpr bool operator==(nullptr_t, const Box<T> &rhs) noexcept {
    return rhs.get() == nullptr;
}

template <class T>
[[nodiscard]] constexpr bool operator!=(const Box<T> &lhs, nullptr_t) noexcept {
    return lhs.get() != nullptr;
}

template <class T>
[[nodiscard]] constexpr bool operator!=(nullptr_t, const Box<T> &rhs) noexcept {
    return rhs.get() != nullptr;
}

template <class T, class... Args>
    requires(!is_reference_v<T> && !is_void_v<T> && !is_array_v<T> && is_constructible_v<T, Args...>)
[[nodiscard]] Box<T> try_make_box(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
    void *mem = base::alloc_bytes(sizeof(T), alignof(T));
    if (mem == nullptr) return Box<T>{};
    auto guard = base::make_defer([mem]() noexcept { base::free_bytes(mem, sizeof(T), alignof(T)); });
    T *obj = base::construct_at(static_cast<T *>(mem), base::forward<Args>(args)...);
    guard.dismiss();
    return Box<T>::from_raw(obj);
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

} // namespace base
