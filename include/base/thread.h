#pragma once

#include "base/alloc.h"
#include "base/optional.h"
#include "base/sync.h"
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

private:
    u64 value_ = 0;
};

namespace detail {

struct ThreadTask {
    void (*run)(ThreadTask *) noexcept = nullptr;
};

struct ThreadStartResult {
    u64 handle = 0;
    ThreadId id{};
    bool started = false;
};

ThreadStartResult thread_spawn(ThreadTask *task) noexcept;
[[nodiscard]] bool thread_spawn_detached(ThreadTask *task) noexcept;
void thread_join(u64 handle) noexcept;
u32 thread_hardware_concurrency() noexcept;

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

namespace this_thread {

[[nodiscard]] ThreadId id() noexcept;
void sleep_for(Duration d) noexcept;
void yield() noexcept;

} // namespace this_thread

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

    // Explicit fire-and-forget factory for detached threads (e.g. exit watchdogs).
    // Returns true if the OS thread was spawned; false on allocation or OS spawn failure.
    template <class Fn>
        requires(!SameAs<remove_cvref_t<Fn>, Thread> && Invocable<decay_t<Fn>>)
    [[nodiscard]] static bool spawn_detached(Fn &&fn) {
        using Payload = detail::ThreadPayload<decay_t<Fn>, false>;
        void *mem = base::alloc_bytes(sizeof(Payload), alignof(Payload));
        if (!mem) return false;
        auto alloc_guard = base::make_defer([&]() noexcept { base::free_bytes(mem, sizeof(Payload), alignof(Payload)); });
        auto *payload = base::construct_at(static_cast<Payload *>(mem), base::forward<Fn>(fn), StopToken{});
        alloc_guard.dismiss();

        if (!detail::thread_spawn_detached(payload)) {
            base::destroy_at(payload);
            base::free_bytes(payload, sizeof(Payload), alignof(Payload));
            return false;
        }
        return true;
    }

    Thread(const Thread &) = delete;
    Thread &operator=(const Thread &) = delete;

    Thread(Thread &&other) noexcept
        : handle_(base::exchange(other.handle_, 0)), id_(base::exchange(other.id_, ThreadId{})),
          stop_source_(base::exchange(other.stop_source_, StopSource::none())), joinable_(base::exchange(other.joinable_, false)) {}

    Thread &operator=(Thread &&other) noexcept {
        if (this != base::addressof(other)) {
            if (joinable_) {
                request_stop();
                join();
            }
            handle_ = base::exchange(other.handle_, 0);
            id_ = base::exchange(other.id_, ThreadId{});
            stop_source_ = base::exchange(other.stop_source_, StopSource::none());
            joinable_ = base::exchange(other.joinable_, false);
        }
        return *this;
    }

    ~Thread() noexcept {
        if (joinable_) {
            request_stop();
            join();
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

    bool request_stop() noexcept { return stop_source_.request_stop(); }

    [[nodiscard]] StopToken get_stop_token() const noexcept { return stop_source_.get_token(); }

    [[nodiscard]] ThreadId id() const noexcept { return id_; }

    [[nodiscard]] u64 native_handle() const noexcept { return handle_; }

    void swap(Thread &other) noexcept {
        base::swap(handle_, other.handle_);
        base::swap(id_, other.id_);
        base::swap(stop_source_, other.stop_source_);
        base::swap(joinable_, other.joinable_);
    }

    [[nodiscard]] static u32 hardware_concurrency() noexcept { return detail::thread_hardware_concurrency(); }

private:
    template <class DecayedFn, bool TakesStopToken, class F>
    [[nodiscard]] bool try_start(F &&fn) {
        using Payload = detail::ThreadPayload<DecayedFn, TakesStopToken>;
        StopSource src = StopSource::none();
        if constexpr (TakesStopToken) {
            Optional<StopSource> created = StopSource::try_create();
            if (!created.has_value()) return false;
            src = base::move(*created);
        }

        void *mem = base::alloc_bytes(sizeof(Payload), alignof(Payload));
        if (!mem) {
            return false;
        }
        auto alloc_guard = base::make_defer([&]() noexcept { base::free_bytes(mem, sizeof(Payload), alignof(Payload)); });
        StopToken child_token = TakesStopToken ? src.get_token() : StopToken{};
        auto *payload = base::construct_at(static_cast<Payload *>(mem), base::forward<F>(fn), base::move(child_token));
        alloc_guard.dismiss();

        const detail::ThreadStartResult res = detail::thread_spawn(payload);
        if (!res.started) {
            base::destroy_at(payload);
            base::free_bytes(payload, sizeof(Payload), alignof(Payload));
            return false;
        }
        stop_source_ = base::move(src);
        handle_ = res.handle;
        id_ = res.id;
        joinable_ = true;
        return true;
    }

    u64 handle_ = 0;
    ThreadId id_{};
    StopSource stop_source_{StopSource::none()};
    bool joinable_ = false;
};

inline void swap(Thread &lhs, Thread &rhs) noexcept { lhs.swap(rhs); }

template <>
struct IsTriviallyRelocatable<Thread> : true_type {};

} // namespace base
