#pragma once

#include "base/alloc.h"
#include "base/optional.h"
#include "base/time.h"
#include "base/traits.h"
#include "base/utility.h"

namespace base {

struct ThreadId {
    constexpr ThreadId() noexcept = default;

    constexpr explicit ThreadId(u64 value) noexcept : value_(value) {}

    [[nodiscard]] constexpr u64 raw() const noexcept { return value_; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return value_ != 0; }

    friend constexpr bool operator==(ThreadId a, ThreadId b) noexcept = default;
    friend constexpr bool operator!=(ThreadId a, ThreadId b) noexcept = default;

    friend constexpr bool operator<(ThreadId a, ThreadId b) noexcept { return a.value_ < b.value_; }

    friend constexpr bool operator<=(ThreadId a, ThreadId b) noexcept { return a.value_ <= b.value_; }

    friend constexpr bool operator>(ThreadId a, ThreadId b) noexcept { return a.value_ > b.value_; }

    friend constexpr bool operator>=(ThreadId a, ThreadId b) noexcept { return a.value_ >= b.value_; }

    u64 value_ = 0;
};

namespace detail {

struct StopState {
    u32 ref_count = 1;
    u32 stop_requested = 0;

    void retain() noexcept { __atomic_fetch_add(&ref_count, 1u, __ATOMIC_RELAXED); }

    void release() noexcept {
        if (__atomic_fetch_sub(&ref_count, 1u, __ATOMIC_ACQ_REL) == 1u) {
            base::free_bytes(this, sizeof(StopState), alignof(StopState));
        }
    }

    [[nodiscard]] bool request_stop() noexcept { return __atomic_exchange_n(&stop_requested, 1u, __ATOMIC_ACQ_REL) == 0u; }

    [[nodiscard]] bool is_stop_requested() const noexcept { return __atomic_load_n(&stop_requested, __ATOMIC_ACQUIRE) != 0u; }
};

inline StopState *try_make_stop_state() noexcept {
    void *mem = base::alloc_bytes(sizeof(StopState), alignof(StopState));
    if (!mem) return nullptr;
    return base::construct_at(static_cast<StopState *>(mem));
}

struct ThreadTask {
    void (*run)(ThreadTask *) noexcept = nullptr;
};

struct ThreadStartResult {
    u64 handle = 0;
    ThreadId id{};
    bool started = false;
};

ThreadStartResult thread_spawn(ThreadTask *task) noexcept;
void thread_join(u64 handle) noexcept;
void thread_detach(u64 handle) noexcept;
u32 thread_hardware_concurrency() noexcept;

} // namespace detail

namespace this_thread {

[[nodiscard]] ThreadId id() noexcept;
void sleep_for(Duration d) noexcept;
void yield() noexcept;

} // namespace this_thread

struct Thread;

struct StopToken {
    constexpr StopToken() noexcept = default;

    StopToken(const StopToken &other) noexcept : state_(other.state_) {
        if (state_) state_->retain();
    }

    StopToken(StopToken &&other) noexcept : state_(base::exchange(other.state_, nullptr)) {}

    StopToken &operator=(const StopToken &other) noexcept {
        if (this != base::addressof(other)) {
            if (other.state_) other.state_->retain();
            if (state_) state_->release();
            state_ = other.state_;
        }
        return *this;
    }

    StopToken &operator=(StopToken &&other) noexcept {
        if (this != base::addressof(other)) {
            if (state_) state_->release();
            state_ = base::exchange(other.state_, nullptr);
        }
        return *this;
    }

    ~StopToken() noexcept {
        if (state_) state_->release();
    }

    [[nodiscard]] bool stop_requested() const noexcept { return state_ != nullptr && state_->is_stop_requested(); }

    [[nodiscard]] bool stop_possible() const noexcept { return state_ != nullptr; }

    void swap(StopToken &other) noexcept { base::swap(state_, other.state_); }

    friend bool operator==(const StopToken &a, const StopToken &b) noexcept = default;
    friend bool operator!=(const StopToken &a, const StopToken &b) noexcept = default;

private:
    friend struct Thread;

    explicit StopToken(detail::StopState *state) noexcept : state_(state) {
        if (state_) state_->retain();
    }

    detail::StopState *state_ = nullptr;
};

inline void swap(StopToken &lhs, StopToken &rhs) noexcept { lhs.swap(rhs); }

template <>
struct IsTriviallyRelocatable<StopToken> : true_type {};

namespace detail {

template <class Fn, bool TakesStopToken>
struct ThreadPayload : ThreadTask {
    Fn fn;
    StopToken token;

    template <class F>
    ThreadPayload(F &&f, StopToken tok) : ThreadTask{&ThreadPayload::trampoline}, fn(base::forward<F>(f)), token(base::move(tok)) {}

    static void trampoline(ThreadTask *base_task) noexcept {
        auto *self = static_cast<ThreadPayload *>(base_task);
        if constexpr (TakesStopToken) {
            base::invoke(base::move(self->fn), base::move(self->token));
        } else {
            base::invoke(base::move(self->fn));
        }
        base::destroy_at(self);
        base::free_bytes(self, sizeof(ThreadPayload), alignof(ThreadPayload));
    }
};

} // namespace detail

struct Thread {
    constexpr Thread() noexcept = default;

    template <class Fn>
        requires(!SameAs<remove_cvref_t<Fn>, Thread> && Invocable<decay_t<Fn>, StopToken>)
    explicit Thread(Fn &&fn) {
        if (!try_start<decay_t<Fn>, true>(base::forward<Fn>(fn))) {
            base::oom_abort();
        }
    }

    template <class Fn>
        requires(!SameAs<remove_cvref_t<Fn>, Thread> && !Invocable<decay_t<Fn>, StopToken> && Invocable<decay_t<Fn>>)
    explicit Thread(Fn &&fn) {
        if (!try_start<decay_t<Fn>, false>(base::forward<Fn>(fn))) {
            base::oom_abort();
        }
    }

    template <class Fn>
        requires(!SameAs<remove_cvref_t<Fn>, Thread> && Invocable<decay_t<Fn>, StopToken>)
    [[nodiscard]] static Optional<Thread> try_spawn(Fn &&fn) {
        Optional<Thread> opt(in_place);
        if (!opt->try_start<decay_t<Fn>, true>(base::forward<Fn>(fn))) {
            return nullopt;
        }
        return opt;
    }

    template <class Fn>
        requires(!SameAs<remove_cvref_t<Fn>, Thread> && !Invocable<decay_t<Fn>, StopToken> && Invocable<decay_t<Fn>>)
    [[nodiscard]] static Optional<Thread> try_spawn(Fn &&fn) {
        Optional<Thread> opt(in_place);
        if (!opt->try_start<decay_t<Fn>, false>(base::forward<Fn>(fn))) {
            return nullopt;
        }
        return opt;
    }

    Thread(const Thread &) = delete;
    Thread &operator=(const Thread &) = delete;

    Thread(Thread &&other) noexcept
        : handle_(base::exchange(other.handle_, 0)), id_(base::exchange(other.id_, ThreadId{})),
          stop_state_(base::exchange(other.stop_state_, nullptr)), joinable_(base::exchange(other.joinable_, false)) {}

    Thread &operator=(Thread &&other) noexcept {
        if (this != base::addressof(other)) {
            if (joinable_) {
                request_stop();
                join();
            }
            if (stop_state_) {
                stop_state_->release();
            }
            handle_ = base::exchange(other.handle_, 0);
            id_ = base::exchange(other.id_, ThreadId{});
            stop_state_ = base::exchange(other.stop_state_, nullptr);
            joinable_ = base::exchange(other.joinable_, false);
        }
        return *this;
    }

    ~Thread() noexcept {
        if (joinable_) {
            request_stop();
            join();
        }
        if (stop_state_) {
            stop_state_->release();
            stop_state_ = nullptr;
        }
    }

    [[nodiscard]] bool joinable() const noexcept { return joinable_; }

    void join() noexcept {
        if (!joinable_) return;
        detail::debug_assert(id_ != this_thread::id());
        detail::thread_join(handle_);
        handle_ = 0;
        id_ = ThreadId{};
        joinable_ = false;
    }

    void detach() noexcept {
        if (!joinable_) return;
        detail::thread_detach(handle_);
        handle_ = 0;
        id_ = ThreadId{};
        joinable_ = false;
    }

    bool request_stop() noexcept { return stop_state_ != nullptr && stop_state_->request_stop(); }

    [[nodiscard]] StopToken get_stop_token() const noexcept { return StopToken(stop_state_); }

    [[nodiscard]] ThreadId id() const noexcept { return id_; }

    [[nodiscard]] u64 native_handle() const noexcept { return handle_; }

    void swap(Thread &other) noexcept {
        base::swap(handle_, other.handle_);
        base::swap(id_, other.id_);
        base::swap(stop_state_, other.stop_state_);
        base::swap(joinable_, other.joinable_);
    }

    [[nodiscard]] static u32 hardware_concurrency() noexcept { return detail::thread_hardware_concurrency(); }

private:
    template <class DecayedFn, bool TakesStopToken, class F>
    [[nodiscard]] bool try_start(F &&fn) {
        using Payload = detail::ThreadPayload<DecayedFn, TakesStopToken>;
        detail::StopState *ss = nullptr;
        if constexpr (TakesStopToken) {
            ss = detail::try_make_stop_state();
            if (!ss) return false;
        }

        void *mem = base::alloc_bytes(sizeof(Payload), alignof(Payload));
        if (!mem) {
            if (ss) ss->release();
            return false;
        }
        auto alloc_guard = base::make_defer([&]() noexcept {
            base::free_bytes(mem, sizeof(Payload), alignof(Payload));
            if (ss) ss->release();
        });
        StopToken child_token = TakesStopToken ? StopToken(ss) : StopToken{};
        auto *payload = base::construct_at(static_cast<Payload *>(mem), base::forward<F>(fn), base::move(child_token));
        alloc_guard.dismiss();

        const detail::ThreadStartResult res = detail::thread_spawn(payload);
        if (!res.started) {
            base::destroy_at(payload);
            base::free_bytes(payload, sizeof(Payload), alignof(Payload));
            if (ss) ss->release();
            return false;
        }
        stop_state_ = ss;
        handle_ = res.handle;
        id_ = res.id;
        joinable_ = true;
        return true;
    }

    u64 handle_ = 0;
    ThreadId id_{};
    detail::StopState *stop_state_ = nullptr;
    bool joinable_ = false;
};

inline void swap(Thread &lhs, Thread &rhs) noexcept { lhs.swap(rhs); }

template <>
struct IsTriviallyRelocatable<Thread> : true_type {};

} // namespace base
