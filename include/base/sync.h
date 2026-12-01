#pragma once

#include "base/time.h"
#include "base/traits.h"
#include "base/utility.h"

namespace base {

struct DeferLockT {
    explicit constexpr DeferLockT() = default;
};

struct AdoptLockT {
    explicit constexpr AdoptLockT() = default;
};

struct TryToLockT {
    explicit constexpr TryToLockT() = default;
};

inline constexpr DeferLockT defer_lock{};
inline constexpr AdoptLockT adopt_lock{};
inline constexpr TryToLockT try_to_lock{};

struct CondVar;

struct Mutex {
    Mutex() noexcept;
    ~Mutex() noexcept;

    Mutex(const Mutex &) = delete;
    Mutex &operator=(const Mutex &) = delete;
    Mutex(Mutex &&) = delete;
    Mutex &operator=(Mutex &&) = delete;

    void lock() noexcept;
    [[nodiscard]] bool try_lock() noexcept;
    void unlock() noexcept;

private:
    friend struct CondVar;
#if defined(_WIN32)
    alignas(8) unsigned char storage_[8]{};
#else
    alignas(8) unsigned char storage_[64]{};
#endif
};

template <class M>
struct [[nodiscard]] LockGuard {
    explicit LockGuard(M &m) noexcept : mutex_(m) { mutex_.lock(); }

    LockGuard(M &m, AdoptLockT) noexcept : mutex_(m) {}

    ~LockGuard() noexcept { mutex_.unlock(); }

    LockGuard(const LockGuard &) = delete;
    LockGuard &operator=(const LockGuard &) = delete;
    LockGuard(LockGuard &&) = delete;
    LockGuard &operator=(LockGuard &&) = delete;

private:
    M &mutex_;
};

template <class M>
LockGuard(M &) -> LockGuard<M>;

template <class M>
LockGuard(M &, AdoptLockT) -> LockGuard<M>;

template <class M>
struct [[nodiscard]] UniqueLock {
    constexpr UniqueLock() noexcept = default;

    explicit UniqueLock(M &m) noexcept : mutex_(base::addressof(m)), owns_(true) { mutex_->lock(); }

    UniqueLock(M &m, DeferLockT) noexcept : mutex_(base::addressof(m)), owns_(false) {}

    UniqueLock(M &m, AdoptLockT) noexcept : mutex_(base::addressof(m)), owns_(true) {}

    UniqueLock(M &m, TryToLockT) noexcept : mutex_(base::addressof(m)), owns_(mutex_->try_lock()) {}

    UniqueLock(const UniqueLock &) = delete;
    UniqueLock &operator=(const UniqueLock &) = delete;

    UniqueLock(UniqueLock &&other) noexcept : mutex_(base::exchange(other.mutex_, nullptr)), owns_(base::exchange(other.owns_, false)) {}

    UniqueLock &operator=(UniqueLock &&other) noexcept {
        if (this != base::addressof(other)) {
            if (owns_ && mutex_) {
                mutex_->unlock();
            }
            mutex_ = base::exchange(other.mutex_, nullptr);
            owns_ = base::exchange(other.owns_, false);
        }
        return *this;
    }

    ~UniqueLock() noexcept {
        if (owns_ && mutex_) {
            mutex_->unlock();
        }
    }

    void lock() noexcept {
        detail::debug_assert(mutex_ != nullptr && !owns_);
        if (mutex_ && !owns_) {
            mutex_->lock();
            owns_ = true;
        }
    }

    [[nodiscard]] bool try_lock() noexcept {
        detail::debug_assert(mutex_ != nullptr && !owns_);
        if (!mutex_ || owns_) return false;
        owns_ = mutex_->try_lock();
        return owns_;
    }

    void unlock() noexcept {
        detail::debug_assert(mutex_ != nullptr && owns_);
        if (mutex_ && owns_) {
            mutex_->unlock();
            owns_ = false;
        }
    }

    [[nodiscard]] M *release() noexcept {
        owns_ = false;
        return base::exchange(mutex_, nullptr);
    }

    void swap(UniqueLock &other) noexcept {
        base::swap(mutex_, other.mutex_);
        base::swap(owns_, other.owns_);
    }

    [[nodiscard]] bool owns_lock() const noexcept { return owns_; }

    [[nodiscard]] explicit operator bool() const noexcept { return owns_; }

    [[nodiscard]] M *mutex() const noexcept { return mutex_; }

private:
    M *mutex_ = nullptr;
    bool owns_ = false;
};

template <class M>
UniqueLock(M &) -> UniqueLock<M>;

template <class M>
UniqueLock(M &, DeferLockT) -> UniqueLock<M>;

template <class M>
UniqueLock(M &, AdoptLockT) -> UniqueLock<M>;

template <class M>
UniqueLock(M &, TryToLockT) -> UniqueLock<M>;

template <class M>
inline void swap(UniqueLock<M> &lhs, UniqueLock<M> &rhs) noexcept {
    lhs.swap(rhs);
}

template <class M>
struct IsTriviallyRelocatable<UniqueLock<M>> : true_type {};

struct CondVar {
    CondVar() noexcept;
    ~CondVar() noexcept;

    CondVar(const CondVar &) = delete;
    CondVar &operator=(const CondVar &) = delete;
    CondVar(CondVar &&) = delete;
    CondVar &operator=(CondVar &&) = delete;

    void wait(UniqueLock<Mutex> &lock) noexcept;

    template <class Pred>
    void wait(UniqueLock<Mutex> &lock, Pred pred) {
        detail::debug_assert(lock.owns_lock() && lock.mutex() != nullptr);
        while (!pred()) {
            wait(lock);
        }
    }

    [[nodiscard]] bool wait_for(UniqueLock<Mutex> &lock, Duration timeout) noexcept;

    template <class Pred>
    [[nodiscard]] bool wait_for(UniqueLock<Mutex> &lock, Duration timeout, Pred pred) {
        detail::debug_assert(lock.owns_lock() && lock.mutex() != nullptr);
        if (timeout.as_ns() <= 0) {
            return pred();
        }
        const i64 now_ns = SteadyClock::now().since_epoch().as_ns();
        const i64 add_ns = timeout.as_ns();
        constexpr i64 kMaxI64 = static_cast<i64>((~u64(0)) >> 1);
        const TimePoint deadline(add_ns > kMaxI64 - now_ns ? kMaxI64 : now_ns + add_ns);
        return wait_until(lock, deadline, base::move(pred));
    }

    [[nodiscard]] bool wait_until(UniqueLock<Mutex> &lock, TimePoint deadline) noexcept;

    template <class Pred>
    [[nodiscard]] bool wait_until(UniqueLock<Mutex> &lock, TimePoint deadline, Pred pred) {
        detail::debug_assert(lock.owns_lock() && lock.mutex() != nullptr);
        while (!pred()) {
            if (!wait_until(lock, deadline)) {
                return pred();
            }
        }
        return true;
    }

    void notify_one() noexcept;
    void notify_all() noexcept;

private:
#if defined(_WIN32)
    alignas(8) unsigned char storage_[8]{};
#else
    alignas(8) unsigned char storage_[64]{};
#endif
};

namespace detail {

void call_once_slow(u32 &state, void (*fn)(void *), void *ctx);

} // namespace detail

struct OnceFlag {
    constexpr OnceFlag() noexcept = default;

    OnceFlag(const OnceFlag &) = delete;
    OnceFlag &operator=(const OnceFlag &) = delete;
    OnceFlag(OnceFlag &&) = delete;
    OnceFlag &operator=(OnceFlag &&) = delete;

private:
    template <class Fn, class... Args>
        requires(is_invocable_v<Fn, Args...>)
    friend void call_once(OnceFlag &flag, Fn &&fn, Args &&...args);

    // 0 = uninitialized, 1 = running, 2 = completed.
    u32 state_ = 0;
};

template <class Fn, class... Args>
    requires(is_invocable_v<Fn, Args...>)
void call_once(OnceFlag &flag, Fn &&fn, Args &&...args) {
    if (__atomic_load_n(&flag.state_, __ATOMIC_ACQUIRE) == 2u) {
        return;
    }
    auto thunk = [&]() { base::invoke(base::forward<Fn>(fn), base::forward<Args>(args)...); };
    using Thunk = decltype(thunk);
    detail::call_once_slow(flag.state_, [](void *ctx) { (*static_cast<Thunk *>(ctx))(); }, static_cast<void *>(base::addressof(thunk)));
}

} // namespace base
