#pragma once

#include "loia/traits.h"
#include "loia/types.h"
#include "loia/utility.h"

namespace loia {

enum class MemoryOrder : int {
    Relaxed = __ATOMIC_RELAXED,
    Consume = __ATOMIC_CONSUME,
    Acquire = __ATOMIC_ACQUIRE,
    Release = __ATOMIC_RELEASE,
    AcqRel = __ATOMIC_ACQ_REL,
    SeqCst = __ATOMIC_SEQ_CST,
};

inline void atomic_thread_fence(MemoryOrder order) noexcept { __atomic_thread_fence(static_cast<int>(order)); }

inline void atomic_signal_fence(MemoryOrder order) noexcept { __atomic_signal_fence(static_cast<int>(order)); }

namespace detail {

[[nodiscard]] constexpr MemoryOrder default_cas_failure_order(MemoryOrder order) noexcept {
    switch (order) {
        case MemoryOrder::Release: return MemoryOrder::Relaxed;
        case MemoryOrder::AcqRel: return MemoryOrder::Acquire;
        default: return order;
    }
}

[[nodiscard]] constexpr bool is_valid_load_order(MemoryOrder order) noexcept {
    return order != MemoryOrder::Release && order != MemoryOrder::AcqRel;
}

[[nodiscard]] constexpr bool is_valid_store_order(MemoryOrder order) noexcept {
    return order != MemoryOrder::Consume && order != MemoryOrder::Acquire && order != MemoryOrder::AcqRel;
}

[[nodiscard]] constexpr bool is_valid_cas_failure_order(MemoryOrder order) noexcept {
    return order != MemoryOrder::Release && order != MemoryOrder::AcqRel;
}

template <class T>
inline void clear_atomic_padding(T &val) noexcept {
#if __has_builtin(__builtin_clear_padding)
    __builtin_clear_padding(loia::addressof(val));
#else
    (void) val;
#endif
}

template <usize Size>
struct AtomicUnsigned;

template <>
struct AtomicUnsigned<1> {
    using type = u8;
};

template <>
struct AtomicUnsigned<2> {
    using type = u16;
};

template <>
struct AtomicUnsigned<4> {
    using type = u32;
};

template <>
struct AtomicUnsigned<8> {
    using type = u64;
};

template <class T>
using atomic_unsigned_t = typename AtomicUnsigned<sizeof(T)>::type;

template <class T>
[[nodiscard]] constexpr T atomic_wrapping_add(T a, T b) noexcept {
    using U = atomic_unsigned_t<T>;
    return static_cast<T>(static_cast<U>(static_cast<U>(a) + static_cast<U>(b)));
}

template <class T>
[[nodiscard]] constexpr T atomic_wrapping_sub(T a, T b) noexcept {
    using U = atomic_unsigned_t<T>;
    return static_cast<T>(static_cast<U>(static_cast<U>(a) - static_cast<U>(b)));
}

template <class T>
concept AtomicValue = is_object_v<T> && !is_const_v<T> && !is_volatile_v<T> && !is_array_v<T> && is_trivially_copyable_v<T> &&
                      (sizeof(T) == 1 || sizeof(T) == 2 || sizeof(T) == 4 || sizeof(T) == 8);

template <class T>
concept AtomicIntegral = is_integral_v<T> && !SameAs<T, bool>;

template <class T>
concept AtomicObjectPointer = is_pointer_v<T> && is_object_v<remove_pointer_t<T>>;

} // namespace detail

template <class T>
    requires(detail::AtomicValue<T>)
struct Atomic {
    using value_type = T;

    static constexpr bool is_always_lock_free = __atomic_always_lock_free(sizeof(T), nullptr);

    constexpr Atomic() noexcept
        requires(is_default_constructible_v<T>)
        : value_{} {
        if !consteval {
            detail::clear_atomic_padding(value_.val);
        }
    }

    constexpr Atomic(T desired) noexcept : value_{desired} {
        if !consteval {
            detail::clear_atomic_padding(value_.val);
        }
    }

    Atomic(const Atomic &) = delete;
    Atomic &operator=(const Atomic &) = delete;
    Atomic(Atomic &&) = delete;
    Atomic &operator=(Atomic &&) = delete;

    [[nodiscard]] bool is_lock_free() const noexcept { return __atomic_is_lock_free(sizeof(T), loia::addressof(value_)); }

    [[nodiscard]] T load(MemoryOrder order = MemoryOrder::SeqCst) const noexcept {
        detail::debug_assert(detail::is_valid_load_order(order));
        ResultSlot out;
        __atomic_load(loia::addressof(value_), loia::addressof(out.aligned), static_cast<int>(order));
        return out.aligned.val;
    }

    void store(T desired, MemoryOrder order = MemoryOrder::SeqCst) noexcept {
        detail::debug_assert(detail::is_valid_store_order(order));
        detail::clear_atomic_padding(desired);
        AlignedStorage src{desired};
        __atomic_store(loia::addressof(value_), loia::addressof(src), static_cast<int>(order));
    }

    T exchange(T desired, MemoryOrder order = MemoryOrder::SeqCst) noexcept {
        detail::clear_atomic_padding(desired);
        AlignedStorage src{desired};
        ResultSlot out;
        __atomic_exchange(loia::addressof(value_), loia::addressof(src), loia::addressof(out.aligned), static_cast<int>(order));
        return out.aligned.val;
    }

    bool compare_exchange_weak(T &expected, T desired, MemoryOrder success, MemoryOrder failure) noexcept {
        detail::debug_assert(detail::is_valid_cas_failure_order(failure));
        const MemoryOrder safe_failure = detail::default_cas_failure_order(failure);
        detail::clear_atomic_padding(desired);
        AlignedStorage src{desired};
        ResultSlot exp_slot;
        __builtin_memcpy(exp_slot.raw, loia::addressof(expected), sizeof(T));
        detail::clear_atomic_padding(exp_slot.aligned.val);
        const bool ok = __atomic_compare_exchange(loia::addressof(value_), loia::addressof(exp_slot.aligned), loia::addressof(src), true,
                                                  static_cast<int>(success), static_cast<int>(safe_failure));
        if (!ok) {
            __builtin_memcpy(loia::addressof(expected), exp_slot.raw, sizeof(T));
        }
        return ok;
    }

    bool compare_exchange_weak(T &expected, T desired, MemoryOrder order = MemoryOrder::SeqCst) noexcept {
        return compare_exchange_weak(expected, desired, order, detail::default_cas_failure_order(order));
    }

    bool compare_exchange_strong(T &expected, T desired, MemoryOrder success, MemoryOrder failure) noexcept {
        detail::debug_assert(detail::is_valid_cas_failure_order(failure));
        const MemoryOrder safe_failure = detail::default_cas_failure_order(failure);
        detail::clear_atomic_padding(desired);
        AlignedStorage src{desired};
        ResultSlot exp_slot;
        __builtin_memcpy(exp_slot.raw, loia::addressof(expected), sizeof(T));
        detail::clear_atomic_padding(exp_slot.aligned.val);
        const bool ok = __atomic_compare_exchange(loia::addressof(value_), loia::addressof(exp_slot.aligned), loia::addressof(src), false,
                                                  static_cast<int>(success), static_cast<int>(safe_failure));
        if (!ok) {
            __builtin_memcpy(loia::addressof(expected), exp_slot.raw, sizeof(T));
        }
        return ok;
    }

    bool compare_exchange_strong(T &expected, T desired, MemoryOrder order = MemoryOrder::SeqCst) noexcept {
        return compare_exchange_strong(expected, desired, order, detail::default_cas_failure_order(order));
    }

    operator T() const noexcept { return load(); }

    T operator=(T desired) noexcept {
        store(desired);
        return desired;
    }

    // Integral fetch and compound assignment operations (excluding bool).

    T fetch_add(T arg, MemoryOrder order = MemoryOrder::SeqCst) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return __atomic_fetch_add(loia::addressof(value_.val), arg, static_cast<int>(order));
    }

    T fetch_sub(T arg, MemoryOrder order = MemoryOrder::SeqCst) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return __atomic_fetch_sub(loia::addressof(value_.val), arg, static_cast<int>(order));
    }

    T fetch_and(T arg, MemoryOrder order = MemoryOrder::SeqCst) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return __atomic_fetch_and(loia::addressof(value_.val), arg, static_cast<int>(order));
    }

    T fetch_or(T arg, MemoryOrder order = MemoryOrder::SeqCst) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return __atomic_fetch_or(loia::addressof(value_.val), arg, static_cast<int>(order));
    }

    T fetch_xor(T arg, MemoryOrder order = MemoryOrder::SeqCst) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return __atomic_fetch_xor(loia::addressof(value_.val), arg, static_cast<int>(order));
    }

    T operator++() noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return detail::atomic_wrapping_add(fetch_add(static_cast<T>(1)), static_cast<T>(1));
    }

    T operator++(int) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return fetch_add(static_cast<T>(1));
    }

    T operator--() noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return detail::atomic_wrapping_sub(fetch_sub(static_cast<T>(1)), static_cast<T>(1));
    }

    T operator--(int) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return fetch_sub(static_cast<T>(1));
    }

    T operator+=(T arg) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return detail::atomic_wrapping_add(fetch_add(arg), arg);
    }

    T operator-=(T arg) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return detail::atomic_wrapping_sub(fetch_sub(arg), arg);
    }

    T operator&=(T arg) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return static_cast<T>(fetch_and(arg) & arg);
    }

    T operator|=(T arg) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return static_cast<T>(fetch_or(arg) | arg);
    }

    T operator^=(T arg) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return static_cast<T>(fetch_xor(arg) ^ arg);
    }

    // Object pointer arithmetic operations (scaled by sizeof(remove_pointer_t<T>)).

    T fetch_add(isize delta, MemoryOrder order = MemoryOrder::SeqCst) noexcept
        requires(detail::AtomicObjectPointer<T>)
    {
        using Pointee = remove_pointer_t<T>;
        const isize byte_delta = static_cast<isize>(static_cast<usize>(delta) * sizeof(Pointee));
        return __atomic_fetch_add(loia::addressof(value_.val), byte_delta, static_cast<int>(order));
    }

    T fetch_sub(isize delta, MemoryOrder order = MemoryOrder::SeqCst) noexcept
        requires(detail::AtomicObjectPointer<T>)
    {
        using Pointee = remove_pointer_t<T>;
        const isize byte_delta = static_cast<isize>(static_cast<usize>(delta) * sizeof(Pointee));
        return __atomic_fetch_sub(loia::addressof(value_.val), byte_delta, static_cast<int>(order));
    }

    T operator++() noexcept
        requires(detail::AtomicObjectPointer<T>)
    {
        return fetch_add(1) + 1;
    }

    T operator++(int) noexcept
        requires(detail::AtomicObjectPointer<T>)
    {
        return fetch_add(1);
    }

    T operator--() noexcept
        requires(detail::AtomicObjectPointer<T>)
    {
        return fetch_sub(1) - 1;
    }

    T operator--(int) noexcept
        requires(detail::AtomicObjectPointer<T>)
    {
        return fetch_sub(1);
    }

    T operator+=(isize delta) noexcept
        requires(detail::AtomicObjectPointer<T>)
    {
        return fetch_add(delta) + delta;
    }

    T operator-=(isize delta) noexcept
        requires(detail::AtomicObjectPointer<T>)
    {
        return fetch_sub(delta) - delta;
    }

private:
    struct alignas(sizeof(T)) AlignedStorage {
        T val;
    };

    union ResultSlot {
        unsigned char raw[sizeof(T)];
        AlignedStorage aligned;

        ResultSlot() noexcept {}
    };

    AlignedStorage value_;
};

} // namespace loia
