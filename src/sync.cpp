#include "base/sync.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <errno.h>
#include <time.h>

#include <pthread.h>
#endif

namespace base {

#if defined(_WIN32)

static_assert(sizeof(SRWLOCK) <= 64);
static_assert(alignof(SRWLOCK) <= 8);
static_assert(sizeof(CONDITION_VARIABLE) <= 64);
static_assert(alignof(CONDITION_VARIABLE) <= 8);

namespace {

SRWLOCK *as_srw(unsigned char *storage) noexcept { return reinterpret_cast<SRWLOCK *>(storage); }

CONDITION_VARIABLE *as_cv(unsigned char *storage) noexcept { return reinterpret_cast<CONDITION_VARIABLE *>(storage); }

// Statically zero-initialized synchronization primitives for OnceFlag slow path
// (no destructor, safe across static init/teardown order).
SRWLOCK g_once_lock = SRWLOCK_INIT;
CONDITION_VARIABLE g_once_cv = CONDITION_VARIABLE_INIT;

void once_lock() noexcept { AcquireSRWLockExclusive(&g_once_lock); }

void once_unlock() noexcept { ReleaseSRWLockExclusive(&g_once_lock); }

void once_wait() noexcept { SleepConditionVariableSRW(&g_once_cv, &g_once_lock, INFINITE, 0); }

void once_broadcast() noexcept { WakeAllConditionVariable(&g_once_cv); }

} // namespace

Mutex::Mutex() noexcept { InitializeSRWLock(as_srw(storage_)); }

Mutex::~Mutex() noexcept = default;

void Mutex::lock() noexcept { AcquireSRWLockExclusive(as_srw(storage_)); }

bool Mutex::try_lock() noexcept { return TryAcquireSRWLockExclusive(as_srw(storage_)) != 0; }

void Mutex::unlock() noexcept { ReleaseSRWLockExclusive(as_srw(storage_)); }

CondVar::CondVar() noexcept { InitializeConditionVariable(as_cv(storage_)); }

CondVar::~CondVar() noexcept = default;

void CondVar::wait(UniqueLock<Mutex> &lock) noexcept {
    detail::debug_assert(lock.owns_lock() && lock.mutex() != nullptr);
    SleepConditionVariableSRW(as_cv(storage_), as_srw(lock.mutex()->storage_), INFINITE, 0);
}

bool CondVar::wait_until(UniqueLock<Mutex> &lock, TimePoint deadline) noexcept {
    detail::debug_assert(lock.owns_lock() && lock.mutex() != nullptr);
    constexpr u64 kMaxFiniteMs = 0xFFFFFFFEULL;
    for (;;) {
        const Duration rem = deadline - SteadyClock::now();
        const i64 rem_ns = rem.as_ns();
        if (rem_ns <= 0) {
            return false;
        }
        const u64 urem = static_cast<u64>(rem_ns);
        const u64 rem_ms = urem / 1'000'000ULL + ((urem % 1'000'000ULL) != 0ULL ? 1ULL : 0ULL);
        const DWORD chunk = rem_ms > kMaxFiniteMs ? static_cast<DWORD>(kMaxFiniteMs) : static_cast<DWORD>(rem_ms);
        if (SleepConditionVariableSRW(as_cv(storage_), as_srw(lock.mutex()->storage_), chunk, 0) != 0) {
            return true;
        }
        if (GetLastError() == ERROR_TIMEOUT) {
            if (SteadyClock::now() >= deadline) {
                return false;
            }
            continue;
        }
        return SteadyClock::now() < deadline;
    }
}

bool CondVar::wait_for(UniqueLock<Mutex> &lock, Duration timeout) noexcept {
    detail::debug_assert(lock.owns_lock() && lock.mutex() != nullptr);
    if (timeout.as_ns() <= 0) {
        return false;
    }
    const i64 now_ns = SteadyClock::now().since_epoch().as_ns();
    const i64 add_ns = timeout.as_ns();
    constexpr i64 kMaxI64 = static_cast<i64>((~u64(0)) >> 1);
    return wait_until(lock, TimePoint(add_ns > kMaxI64 - now_ns ? kMaxI64 : now_ns + add_ns));
}

void CondVar::notify_one() noexcept { WakeConditionVariable(as_cv(storage_)); }

void CondVar::notify_all() noexcept { WakeAllConditionVariable(as_cv(storage_)); }

#else

static_assert(sizeof(pthread_mutex_t) <= 64);
static_assert(alignof(pthread_mutex_t) <= 8);
static_assert(sizeof(pthread_cond_t) <= 64);
static_assert(alignof(pthread_cond_t) <= 8);

namespace {

pthread_mutex_t *as_pm(unsigned char *storage) noexcept { return reinterpret_cast<pthread_mutex_t *>(storage); }

pthread_cond_t *as_pc(unsigned char *storage) noexcept { return reinterpret_cast<pthread_cond_t *>(storage); }

pthread_mutex_t g_once_lock = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t g_once_cv = PTHREAD_COND_INITIALIZER;

void once_lock() noexcept { pthread_mutex_lock(&g_once_lock); }

void once_unlock() noexcept { pthread_mutex_unlock(&g_once_lock); }

void once_wait() noexcept { pthread_cond_wait(&g_once_cv, &g_once_lock); }

void once_broadcast() noexcept { pthread_cond_broadcast(&g_once_cv); }

} // namespace

Mutex::Mutex() noexcept { pthread_mutex_init(as_pm(storage_), nullptr); }

Mutex::~Mutex() noexcept { pthread_mutex_destroy(as_pm(storage_)); }

void Mutex::lock() noexcept { pthread_mutex_lock(as_pm(storage_)); }

bool Mutex::try_lock() noexcept { return pthread_mutex_trylock(as_pm(storage_)) == 0; }

void Mutex::unlock() noexcept { pthread_mutex_unlock(as_pm(storage_)); }

CondVar::CondVar() noexcept {
    pthread_condattr_t attr;
    pthread_condattr_init(&attr);
    pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
    pthread_cond_init(as_pc(storage_), &attr);
    pthread_condattr_destroy(&attr);
}

CondVar::~CondVar() noexcept { pthread_cond_destroy(as_pc(storage_)); }

void CondVar::wait(UniqueLock<Mutex> &lock) noexcept {
    detail::debug_assert(lock.owns_lock() && lock.mutex() != nullptr);
    pthread_cond_wait(as_pc(storage_), as_pm(lock.mutex()->storage_));
}

bool CondVar::wait_until(UniqueLock<Mutex> &lock, TimePoint deadline) noexcept {
    detail::debug_assert(lock.owns_lock() && lock.mutex() != nullptr);
    const i64 ns = deadline.since_epoch().as_ns();
    if (ns <= 0) {
        return false;
    }
    struct timespec ts{};
    ts.tv_sec = static_cast<time_t>(ns / 1'000'000'000LL);
    ts.tv_nsec = static_cast<long>(ns % 1'000'000'000LL);
    const int rc = pthread_cond_timedwait(as_pc(storage_), as_pm(lock.mutex()->storage_), &ts);
    return rc != ETIMEDOUT;
}

bool CondVar::wait_for(UniqueLock<Mutex> &lock, Duration timeout) noexcept {
    detail::debug_assert(lock.owns_lock() && lock.mutex() != nullptr);
    if (timeout.as_ns() <= 0) {
        return false;
    }
    const i64 now_ns = SteadyClock::now().since_epoch().as_ns();
    const i64 add_ns = timeout.as_ns();
    constexpr i64 kMaxI64 = static_cast<i64>((~u64(0)) >> 1);
    return wait_until(lock, TimePoint(add_ns > kMaxI64 - now_ns ? kMaxI64 : now_ns + add_ns));
}

void CondVar::notify_one() noexcept { pthread_cond_signal(as_pc(storage_)); }

void CondVar::notify_all() noexcept { pthread_cond_broadcast(as_pc(storage_)); }

#endif

namespace detail {

namespace {

// Resets state to 0 if fn unwinds (in exceptions-enabled builds) without using try/catch,
// so this compiles cleanly under both -fno-exceptions and exceptions-enabled builds.
struct OnceRollbackGuard {
    u32 *state = nullptr;
    bool committed = false;

    ~OnceRollbackGuard() noexcept {
        if (!committed) {
            once_lock();
            __atomic_store_n(state, 0u, __ATOMIC_RELEASE);
            once_broadcast();
            once_unlock();
        }
    }
};

} // namespace

void call_once_slow(u32 &state, void (*fn)(void *), void *ctx) {
    once_lock();
    for (;;) {
        const u32 cur = __atomic_load_n(&state, __ATOMIC_ACQUIRE);
        if (cur == 2u) {
            once_unlock();
            return;
        }
        if (cur == 0u) {
            __atomic_store_n(&state, 1u, __ATOMIC_RELAXED);
            break;
        }
        once_wait();
    }
    once_unlock();

    OnceRollbackGuard guard{&state, false};
    fn(ctx);

    once_lock();
    __atomic_store_n(&state, 2u, __ATOMIC_RELEASE);
    guard.committed = true;
    once_broadcast();
    once_unlock();
}

} // namespace detail

} // namespace base
