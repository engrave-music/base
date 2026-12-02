#include <atomic>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#include <base/fmt.h>
#include <base/sync.h>
#include <base/thread.h>
#include <base/time.h>
#include <base/vec.h>
#include <gtest/gtest.h>

namespace {

struct Point2D {
    int x = 0;
    int y = 0;
};

} // namespace

template <>
struct base::Formatter<Point2D> {
    static void format(base::StrBuf &out, const Point2D &pt, const base::FormatSpec &spec) {
        if (spec.alt) {
            base::format_to(out, "Point({}, {})", pt.x, pt.y);
        } else {
            base::format_to(out, "({}, {})", pt.x, pt.y);
        }
    }
};

namespace {

static_assert(base::is_trivially_relocatable_v<base::StrBuf>);
static_assert(base::is_trivially_copyable_v<base::Duration>);
static_assert(base::is_trivially_copyable_v<base::TimePoint>);
static_assert(base::is_trivially_copyable_v<base::ThreadId>);
static_assert(base::is_trivially_relocatable_v<base::StopToken>);
static_assert(base::is_trivially_relocatable_v<base::Thread>);
static_assert(base::is_trivially_relocatable_v<base::UniqueLock<base::Mutex>>);
static_assert(!base::is_constructible_v<base::StopToken, base::detail::StopState *>);
#if defined(_WIN32)
static_assert(sizeof(base::Mutex) == 8);
static_assert(sizeof(base::CondVar) == 8);
#endif

// Compile-time duration & time point arithmetic checks.
constexpr bool constexpr_time_checks() {
    constexpr auto d1 = base::Duration::ms(250);
    constexpr auto d2 = base::Duration::us(500'000);
    constexpr auto sum = d1 + d2;
    if (sum.as_ms() != 750 || sum.as_us() != 750'000 || sum.as_ns() != 750'000'000LL) return false;
    if (base::Duration::ms(2500).as_s() != 2) return false;
    if (base::Duration::us(1500).as_ms_f64() != 1.5) return false;
    if (base::Duration::ns(2500).as_us_f64() != 2.5) return false;
    if ((-d1).as_ms() != -250 || (-d1).abs() != d1 || d1.abs() != d1) return false;
    constexpr base::i64 kMinI64 = static_cast<base::i64>(base::u64(1) << 63);
    constexpr base::i64 kMaxI64 = static_cast<base::i64>((~base::u64(0)) >> 1);
    if (base::Duration(kMinI64).abs().as_ns() != kMaxI64) return false;
    if ((d1 * 4) != base::Duration::s(1)) return false;
    if ((base::Duration::s(2) / 4) != base::Duration::ms(500)) return false;
    if ((base::Duration::s(2) / base::Duration::ms(500)) != 4) return false;
    if (base::Duration::zero().as_ns() != 0) return false;

    constexpr base::TimePoint t0(1'000'000'000LL);
    constexpr base::TimePoint t1 = t0 + base::Duration::ms(500);
    if ((t1 - t0) != base::Duration::ms(500)) return false;
    if ((t1 - base::Duration::ms(500)) != t0) return false;
    if (!(t0 < t1) || !(t1 > t0)) return false;
    return true;
}

static_assert(constexpr_time_checks());

TEST(FmtTest, BasicTypesAndEscapes) {
    EXPECT_EQ(base::format("plain literal"), "plain literal");
    EXPECT_EQ(base::format("{{braces}} = {}", 42), "{braces} = 42");
    EXPECT_EQ(base::format("bool: {} / {}", true, false), "bool: true / false");
    EXPECT_EQ(base::format("char: {}", 'A'), "char: A");
    EXPECT_EQ(base::format("cstr: {}", "hello"), "cstr: hello");

    const char *cptr = "world";
    EXPECT_EQ(base::format("ptr-cstr: {}", cptr), "ptr-cstr: world");
    EXPECT_EQ(base::format("sv: {}", base::StrView("engrave")), "sv: engrave");

    base::String s("owned-string");
    EXPECT_EQ(base::format("str: {}", s), "str: owned-string");

    // Zero-header std::string and std::string_view interop.
    std::string std_s = "std-string";
    std::string_view std_sv = "std-sv";
    EXPECT_EQ(base::format("{} + {}", std_s, std_sv), "std-string + std-sv");

    // Pointer and nullptr.
    EXPECT_EQ(base::format("{}", nullptr), "0x0");
    const int x = 0;
    base::String ptr_str = base::format("{}", static_cast<const void *>(&x));
    EXPECT_TRUE(ptr_str.starts_with("0x"));
    EXPECT_NE(ptr_str, "0x0");
}

TEST(FmtTest, IntegerBasesBoundsAndPadding) {
    EXPECT_EQ(base::format("{:02x}", 5), "05");
    EXPECT_EQ(base::format("{:02x}", 0xab), "ab");
    EXPECT_EQ(base::format("{:X}", 0xdeadbeefu), "DEADBEEF");
    EXPECT_EQ(base::format("{:#x}", 0x2a), "0x2a");
    EXPECT_EQ(base::format("{:#06x}", 0x1a), "0x001a");
    EXPECT_EQ(base::format("{:08b}", 0b10110), "00010110");
    EXPECT_EQ(base::format("{:#b}", 5), "0b101");
    EXPECT_EQ(base::format("{:o}", 64), "100");
    EXPECT_EQ(base::format("{:#o}", 64), "0100");
    EXPECT_EQ(base::format("{:#o}", 0), "0");
    EXPECT_EQ(base::format("{:+d} {: d}", 7, 7), "+7  7");
    EXPECT_EQ(base::format("{:06d}", -42), "-00042");

    // Extreme 64-bit signed/unsigned values without UB.
    const base::i64 i64_min = std::numeric_limits<base::i64>::min();
    const base::i64 i64_max = std::numeric_limits<base::i64>::max();
    const base::u64 u64_max = std::numeric_limits<base::u64>::max();
    EXPECT_EQ(base::format("{}", i64_min), "-9223372036854775808");
    EXPECT_EQ(base::format("{}", i64_max), "9223372036854775807");
    EXPECT_EQ(base::format("{}", u64_max), "18446744073709551615");
    EXPECT_EQ(base::format("{:x}", u64_max), "ffffffffffffffff");
}

TEST(FmtTest, FloatingPointAndSpecialValues) {
    EXPECT_EQ(base::format("{:.3f}", 3.14159265), "3.142");
    EXPECT_EQ(base::format("{:.0f}", 2.0), "2");
    EXPECT_EQ(base::format("{:#.0f}", 2.0), "2.");
    EXPECT_EQ(base::format("{:.2f}", -0.0), "-0.00");
    EXPECT_EQ(base::format("{:.2e}", 1234.5), "1.23e+03");
    EXPECT_EQ(base::format("{:.2E}", 1234.5), "1.23E+03");
    EXPECT_EQ(base::format("{:.4g}", 12.3456), "12.35");
    EXPECT_EQ(base::format("{}", 0.5), "0.5");
    EXPECT_EQ(base::format("{:d}", 3.14159), "3.14159");

    const double pos_inf = std::numeric_limits<double>::infinity();
    const double neg_inf = -pos_inf;
    const double nan_val = std::numeric_limits<double>::quiet_NaN();
    EXPECT_EQ(base::format("{}", pos_inf), "inf");
    EXPECT_EQ(base::format("{}", neg_inf), "-inf");
    EXPECT_EQ(base::format("{:F}", pos_inf), "INF");
    EXPECT_EQ(base::format("{}", nan_val), "nan");
    EXPECT_EQ(base::format("{:E}", nan_val), "NAN");
    // Zero-pad must NOT pad NaN/Inf with zeros.
    EXPECT_EQ(base::format("{:06f}", pos_inf), "   inf");
}

TEST(FmtTest, AlignmentPrecisionStrBufAndCustomFormatter) {
    EXPECT_EQ(base::format("{:<6}", "hi"), "hi    ");
    EXPECT_EQ(base::format("{:>6}", "hi"), "    hi");
    EXPECT_EQ(base::format("{:^6}", "hi"), "  hi  ");
    EXPECT_EQ(base::format("{:*^7}", "hi"), "**hi***");
    EXPECT_EQ(base::format("{:.4s}", "abcdef"), "abcd");

    Point2D pt{3, -7};
    EXPECT_EQ(base::format("{}", pt), "(3, -7)");
    EXPECT_EQ(base::format("{:#}", pt), "Point(3, -7)");

    // StrBuf and format_to(String&) append behavior.
    base::StrBuf buf;
    buf.append("prefix:");
    base::format_to(buf, " n={}", 99);
    buf.push_back('!');
    EXPECT_EQ(buf.view(), "prefix: n=99!");
    EXPECT_EQ(buf.size(), 13u);
    EXPECT_FALSE(buf.empty());
    base::String taken = buf.take();
    EXPECT_EQ(taken, "prefix: n=99!");
    EXPECT_TRUE(buf.empty());

    base::String out("start:");
    base::format_to(out, " x={:02x}", 0x0f);
    EXPECT_EQ(out, "start: x=0f");
}

TEST(FmtTest, SelfAliasingFormatTo) {
    // Small SSO String self-aliasing (stays SSO then crosses into heap).
    base::String sso("hello");
    base::format_to(sso, "{}", sso);
    EXPECT_EQ(sso, "hellohello");
    base::format_to(sso, " prefix {}", sso.view());
    EXPECT_EQ(sso, "hellohello prefix hellohello");

    // Exact 23-byte SSO boundary self-aliasing (forces SSO -> heap transition).
    base::String sso23("01234567890123456789012");
    ASSERT_EQ(sso23.size(), 23u);
    base::format_to(sso23, "{}", sso23);
    EXPECT_EQ(sso23, "0123456789012345678901201234567890123456789012");

    // Full heap String filled to exact capacity (next append must reallocate).
    base::String heap(64, 'a');
    heap.shrink_to_fit();
    ASSERT_EQ(heap.size(), heap.capacity());
    base::format_to(heap, "{}", heap);
    EXPECT_EQ(heap.size(), 128u);
    EXPECT_EQ(heap, base::String(128, 'a'));

    heap.shrink_to_fit();
    ASSERT_EQ(heap.size(), heap.capacity());
    base::String expected_heap = heap;
    expected_heap.append("prefix ");
    expected_heap.append(heap.view());
    base::format_to(heap, "prefix {}", heap.view());
    EXPECT_EQ(heap, expected_heap);

    // StrBuf self-aliasing across SSO and heap growth.
    base::StrBuf buf;
    buf.append("01234567890123456789012");
    base::format_to(buf, "{}", buf.str());
    EXPECT_EQ(buf.view(), "0123456789012345678901201234567890123456789012");
    base::format_to(buf, "|{}", buf.view().substr(0, 5));
    EXPECT_EQ(buf.view(), "0123456789012345678901201234567890123456789012|01234");
}

TEST(TimeTest, SteadyAndSystemClocks) {
    const base::Duration d_f64 = base::Duration::from_seconds_f64(1.25);
    EXPECT_EQ(d_f64.as_ms(), 1250);
    EXPECT_NEAR(d_f64.as_s_f64(), 1.25, 1e-9);

    const base::TimePoint t0 = base::SteadyClock::now();
    base::this_thread::sleep_for(base::Duration::ms(10));
    const base::TimePoint t1 = base::SteadyClock::now();
    EXPECT_GE(t1, t0);
    EXPECT_GE((t1 - t0).as_ms(), 5);
    EXPECT_GE(t0.elapsed().as_ms(), 5);

    // Unix epoch timestamp should be after 2020-01-01 (1577836800s).
    const base::i64 unix_ns = base::SystemClock::now_unix_ns();
    EXPECT_GT(unix_ns, 1'577'836'800LL * 1'000'000'000LL);
}

TEST(SyncTest, MutexLockGuardAndUniqueLock) {
    base::Mutex m;
    {
        base::LockGuard guard(m);
        EXPECT_FALSE(m.try_lock());
    }
    EXPECT_TRUE(m.try_lock());
    m.unlock();

    {
        base::UniqueLock<base::Mutex> defer(m, base::defer_lock);
        EXPECT_FALSE(defer.owns_lock());
        EXPECT_FALSE(static_cast<bool>(defer));
        defer.lock();
        EXPECT_TRUE(defer.owns_lock());
        EXPECT_EQ(defer.mutex(), &m);

        base::UniqueLock<base::Mutex> moved(base::move(defer));
        EXPECT_FALSE(defer.owns_lock());
        EXPECT_EQ(defer.mutex(), nullptr);
        EXPECT_TRUE(moved.owns_lock());
        moved.unlock();
        EXPECT_FALSE(moved.owns_lock());
        EXPECT_TRUE(moved.try_lock());

        base::swap(defer, moved);
        EXPECT_TRUE(defer.owns_lock());
        EXPECT_FALSE(moved.owns_lock());
        base::swap(defer, moved);
    }

    // AdoptLock and TryToLock.
    m.lock();
    {
        base::UniqueLock<base::Mutex> adopted(m, base::adopt_lock);
        EXPECT_TRUE(adopted.owns_lock());
    }
    {
        base::UniqueLock<base::Mutex> tried(m, base::try_to_lock);
        EXPECT_TRUE(tried.owns_lock());
    }
}

TEST(SyncTest, CondVarWaitWaitForWaitUntil) {
    base::Mutex m;
    base::CondVar cv;
    bool ready = false;

    // Timeout case with predicate returning false.
    {
        base::UniqueLock lock(m);
        const bool ok = cv.wait_for(lock, base::Duration::ms(15), [&] { return ready; });
        EXPECT_FALSE(ok);
    }

    // wait_until timeout case.
    {
        base::UniqueLock lock(m);
        const bool ok = cv.wait_until(lock, base::SteadyClock::now() + base::Duration::ms(15), [&] { return ready; });
        EXPECT_FALSE(ok);
    }

    // Wakeup from worker thread.
    base::Thread producer([&] {
        base::this_thread::sleep_for(base::Duration::ms(10));
        {
            base::LockGuard g(m);
            ready = true;
        }
        cv.notify_one();
    });

    {
        base::UniqueLock lock(m);
        const bool ok = cv.wait_for(lock, base::Duration::s(2), [&] { return ready; });
        EXPECT_TRUE(ok);
    }
    producer.join();
}

TEST(SyncTest, OnceFlagConcurrentSingleRun) {
    base::OnceFlag flag;
    std::atomic<int> run_count{0};
    std::atomic<int> observed_value{0};
    int init_value = 0;

    constexpr int kThreads = 8;
    base::Vec<base::Thread> workers;
    workers.reserve(kThreads);
    for (int i = 0; i < kThreads; ++i) {
        workers.emplace_back([&] {
            base::call_once(flag, [&] {
                base::this_thread::sleep_for(base::Duration::ms(5));
                init_value = 12345;
                run_count.fetch_add(1, std::memory_order_relaxed);
            });
            // All threads must observe the completed initialization.
            if (init_value == 12345) {
                observed_value.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }
    workers.clear(); // Auto-joins all threads.

    EXPECT_EQ(run_count.load(), 1);
    EXPECT_EQ(observed_value.load(), kThreads);
}

TEST(ThreadTest, AutoJoinStopTokenDetachAndIds) {
    EXPECT_GE(base::Thread::hardware_concurrency(), 1u);

    // Default-constructed thread is non-joinable.
    base::Thread empty;
    EXPECT_FALSE(empty.joinable());
    EXPECT_FALSE(static_cast<bool>(empty.id()));
    EXPECT_FALSE(empty.get_stop_token().stop_possible());

    // Auto-join on scope exit + StopToken cooperative shutdown.
    std::atomic<bool> saw_stop{false};
    std::atomic<bool> started{false};
    {
        base::Thread worker([&](base::StopToken st) {
            started.store(true, std::memory_order_release);
            while (!st.stop_requested()) {
                base::this_thread::yield();
            }
            saw_stop.store(true, std::memory_order_release);
        });
        EXPECT_TRUE(worker.joinable());
        EXPECT_TRUE(worker.get_stop_token().stop_possible());
        EXPECT_FALSE(worker.get_stop_token().stop_requested());
        while (!started.load(std::memory_order_acquire)) {
            base::this_thread::yield();
        }
        // Scope exit triggers request_stop() + join().
    }
    EXPECT_TRUE(saw_stop.load(std::memory_order_acquire));

    // ThreadId observed from parent matches this_thread::id() inside child.
    base::Mutex id_mtx;
    base::CondVar id_cv;
    base::ThreadId child_self_id{};
    bool id_recorded = false;

    base::Thread id_thread([&] {
        base::LockGuard g(id_mtx);
        child_self_id = base::this_thread::id();
        id_recorded = true;
        id_cv.notify_one();
    });
    const base::ThreadId parent_seen_id = id_thread.id();
    EXPECT_TRUE(static_cast<bool>(parent_seen_id));
    EXPECT_NE(parent_seen_id, base::this_thread::id());

    {
        base::UniqueLock lock(id_mtx);
        id_cv.wait(lock, [&] { return id_recorded; });
    }
    EXPECT_EQ(parent_seen_id, child_self_id);
    id_thread.join();
    EXPECT_FALSE(id_thread.joinable());

    // Detach test with synchronized completion so we don't leak stack refs.
    base::Mutex det_mtx;
    base::CondVar det_cv;
    bool det_done = false;
    {
        base::Thread detached([&] {
            base::LockGuard g(det_mtx);
            det_done = true;
            det_cv.notify_one();
        });
        EXPECT_TRUE(detached.joinable());
        detached.detach();
        EXPECT_FALSE(detached.joinable());
    }
    {
        base::UniqueLock lock(det_mtx);
        det_cv.wait(lock, [&] { return det_done; });
    }
}

TEST(ThreadTest, TrySpawnAndNativeHandle) {
    base::Thread empty;
    EXPECT_EQ(empty.native_handle(), 0u);

    // try_spawn with Fn() does not allocate StopState.
    std::atomic<int> result{0};
    auto t1 = base::Thread::try_spawn([&] { result.store(42, std::memory_order_release); });
    ASSERT_TRUE(t1.has_value());
    EXPECT_TRUE(t1->joinable());
    EXPECT_NE(t1->native_handle(), 0u);
    EXPECT_FALSE(t1->get_stop_token().stop_possible());
    EXPECT_FALSE(t1->request_stop());
    base::Thread swapped_t;
    base::swap(swapped_t, *t1);
    EXPECT_FALSE(t1->joinable());
    EXPECT_TRUE(swapped_t.joinable());
    swapped_t.join();
    EXPECT_FALSE(swapped_t.joinable());
    EXPECT_EQ(swapped_t.native_handle(), 0u);
    EXPECT_EQ(result.load(std::memory_order_acquire), 42);

    // try_spawn with Fn(StopToken)
    std::atomic<bool> started{false};
    std::atomic<bool> stopped{false};
    {
        auto t2 = base::Thread::try_spawn([&](base::StopToken st) {
            started.store(true, std::memory_order_release);
            while (!st.stop_requested()) {
                base::this_thread::yield();
            }
            stopped.store(true, std::memory_order_release);
        });
        ASSERT_TRUE(t2.has_value());
        EXPECT_TRUE(t2->joinable());
        EXPECT_NE(t2->native_handle(), 0u);
        EXPECT_TRUE(t2->get_stop_token().stop_possible());
        while (!started.load(std::memory_order_acquire)) {
            base::this_thread::yield();
        }
    }
    EXPECT_TRUE(stopped.load(std::memory_order_acquire));
}

TEST(ThreadTest, PrefersStopTokenOverloadForDefaultedAndGenericCallables) {
    // Defaulted StopToken parameter must select the StopToken overload in Thread ctor.
    std::atomic<bool> ctor_stop_possible{false};
    std::atomic<bool> ctor_saw_stop{false};
    std::atomic<bool> ctor_started{false};
    {
        base::Thread t([&](base::StopToken st = {}) {
            ctor_stop_possible.store(st.stop_possible(), std::memory_order_release);
            ctor_started.store(true, std::memory_order_release);
            while (!st.stop_requested()) {
                base::this_thread::yield();
            }
            ctor_saw_stop.store(true, std::memory_order_release);
        });
        while (!ctor_started.load(std::memory_order_acquire)) {
            base::this_thread::yield();
        }
        EXPECT_TRUE(ctor_stop_possible.load(std::memory_order_acquire));
    }
    EXPECT_TRUE(ctor_saw_stop.load(std::memory_order_acquire));

    // Defaulted StopToken parameter in try_spawn.
    std::atomic<bool> spawn_stop_possible{false};
    std::atomic<bool> spawn_saw_stop{false};
    std::atomic<bool> spawn_started{false};
    {
        auto opt_t = base::Thread::try_spawn([&](base::StopToken st = {}) {
            spawn_stop_possible.store(st.stop_possible(), std::memory_order_release);
            spawn_started.store(true, std::memory_order_release);
            while (!st.stop_requested()) {
                base::this_thread::yield();
            }
            spawn_saw_stop.store(true, std::memory_order_release);
        });
        ASSERT_TRUE(opt_t.has_value());
        while (!spawn_started.load(std::memory_order_acquire)) {
            base::this_thread::yield();
        }
        EXPECT_TRUE(spawn_stop_possible.load(std::memory_order_acquire));
    }
    EXPECT_TRUE(spawn_saw_stop.load(std::memory_order_acquire));

    // Variadic generic lambda must receive the StopToken argument.
    std::atomic<int> arg_count{-1};
    std::atomic<bool> generic_saw_stop{false};
    std::atomic<bool> generic_started{false};
    {
        base::Thread t([&](auto &&...args) {
            arg_count.store(static_cast<int>(sizeof...(args)), std::memory_order_release);
            if constexpr (sizeof...(args) == 1) {
                auto check = [&](const base::StopToken &st) {
                    generic_started.store(true, std::memory_order_release);
                    while (!st.stop_requested()) {
                        base::this_thread::yield();
                    }
                    generic_saw_stop.store(true, std::memory_order_release);
                };
                check(args...);
            }
        });
        while (!generic_started.load(std::memory_order_acquire)) {
            base::this_thread::yield();
        }
    }
    EXPECT_EQ(arg_count.load(std::memory_order_acquire), 1);
    EXPECT_TRUE(generic_saw_stop.load(std::memory_order_acquire));
}

} // namespace
