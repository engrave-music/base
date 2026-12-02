#include <atomic>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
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

struct CStrRef {
    const char *ptr = nullptr;
};

struct MoveOnlyState {
    int value = 0;

    explicit MoveOnlyState(int v) noexcept : value(v) {}

    MoveOnlyState(const MoveOnlyState &) = delete;
    MoveOnlyState &operator=(const MoveOnlyState &) = delete;

    MoveOnlyState(MoveOnlyState &&other) noexcept : value(base::exchange(other.value, -1)) {}

    MoveOnlyState &operator=(MoveOnlyState &&other) noexcept {
        value = base::exchange(other.value, -1);
        return *this;
    }
};

struct ImmobileState {
    int a = 0;
    int b = 0;

    ImmobileState(int x, int y) noexcept : a(x), b(y) {}

    ImmobileState(const ImmobileState &) = delete;
    ImmobileState &operator=(const ImmobileState &) = delete;
    ImmobileState(ImmobileState &&) = delete;
    ImmobileState &operator=(ImmobileState &&) = delete;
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

template <>
struct base::Formatter<CStrRef> {
    static void format(base::StrBuf &out, const CStrRef &s, const base::FormatSpec &) { out.append(base::StrView(s.ptr)); }
};

namespace {

template <class T>
concept HasNanosField = requires(T x) { x.nanos_; };

template <class T>
concept HasValueField = requires(T x) { x.value_; };

template <class T>
concept HasGetMut = requires(T x) { x.get_mut(); };

template <class T>
concept HasUnlock = requires(T x) { x.unlock(); };

template <class G>
concept HasBareCondVarWait = requires(base::CondVar &cv, G &g) { cv.wait(g); };

template <class T>
concept HasDetach = requires(T &t) { t.detach(); };

static_assert(base::is_trivially_relocatable_v<base::StrBuf>);
static_assert(base::is_trivially_copyable_v<base::Duration>);
static_assert(base::is_trivially_copyable_v<base::TimePoint>);
static_assert(base::is_trivially_copyable_v<base::SystemTime>);
static_assert(!base::SameAs<base::TimePoint, base::SystemTime>);
static_assert(!base::is_convertible_v<base::TimePoint, base::SystemTime>);
static_assert(!base::is_convertible_v<base::SystemTime, base::TimePoint>);
static_assert(!HasNanosField<base::Duration>);
static_assert(!HasNanosField<base::TimePoint>);
static_assert(!HasNanosField<base::SystemTime>);

static_assert(base::is_trivially_copyable_v<base::ThreadId>);
static_assert(!HasValueField<base::ThreadId>);
static_assert(base::is_trivially_relocatable_v<base::StopToken>);
static_assert(base::is_trivially_relocatable_v<base::StopSource>);
static_assert(base::is_trivially_relocatable_v<base::Thread>);
static_assert(base::is_trivially_relocatable_v<base::MutexGuard<int>>);
static_assert(base::is_trivially_relocatable_v<base::MutexGuard<void>>);
static_assert(!base::is_constructible_v<base::StopToken, base::detail::StopState *>);
static_assert(!base::is_constructible_v<base::StopSource, base::detail::StopState *>);
static_assert(!base::is_copy_constructible_v<base::Mutex<int>>);
static_assert(!base::is_move_constructible_v<base::Mutex<int>>);
static_assert(!base::is_copy_constructible_v<base::Mutex<void>>);
static_assert(!base::is_move_constructible_v<base::Mutex<void>>);
static_assert(!base::is_copy_constructible_v<base::MutexGuard<int>>);
static_assert(base::is_move_constructible_v<base::MutexGuard<int>>);
static_assert(!base::is_copy_constructible_v<base::MutexGuard<void>>);
static_assert(base::is_move_constructible_v<base::MutexGuard<void>>);
static_assert(!HasGetMut<const base::Mutex<int> &>);
static_assert(!HasUnlock<base::Mutex<int> &>);
static_assert(!HasUnlock<base::Mutex<void> &>);
static_assert(!HasBareCondVarWait<base::MutexGuard<int>>);
static_assert(!HasBareCondVarWait<base::MutexGuard<void>>);
static_assert(!HasDetach<base::Thread>);

#if defined(_WIN32)
static_assert(sizeof(base::Mutex<void>) == 8);
static_assert(sizeof(base::Mutex<>) == 8);
static_assert(sizeof(base::CondVar) == 16);
#elif defined(__linux__) && defined(__x86_64__)
static_assert(sizeof(base::Mutex<void>) == 40);
static_assert(sizeof(base::Mutex<>) == 40);
static_assert(sizeof(base::CondVar) == 88);
#endif

// Compile-time format spec vs argument type validation checks (positive & negative).
static_assert(base::detail::is_valid_format_string<>("plain {{}}"));
static_assert(!base::detail::is_valid_format_string<>("{}"));
static_assert(!base::detail::is_valid_format_string<int>("no placeholder"));
static_assert(base::detail::is_valid_format_string<int>("{}"));
static_assert(base::detail::is_valid_format_string<int>("{:+08d}"));
static_assert(base::detail::is_valid_format_string<int>("{:#06x}"));
static_assert(base::detail::is_valid_format_string<base::u64>("{:#X}"));
static_assert(base::detail::is_valid_format_string<int>("{:#b}"));
static_assert(base::detail::is_valid_format_string<int>("{:#B}"));
static_assert(base::detail::is_valid_format_string<int>("{:#o}"));
static_assert(base::detail::is_valid_format_string<int>("{:c}"));
static_assert(!base::detail::is_valid_format_string<int>("{:+c}"));
static_assert(!base::detail::is_valid_format_string<int>("{:#c}"));
static_assert(!base::detail::is_valid_format_string<int>("{:04c}"));
static_assert(!base::detail::is_valid_format_string<int>("{:.2f}"));
static_assert(!base::detail::is_valid_format_string<int>("{:.2}"));
static_assert(!base::detail::is_valid_format_string<int>("{:s}"));
static_assert(!base::detail::is_valid_format_string<int>("{:p}"));

static_assert(base::detail::is_valid_format_string<float>("{}"));
static_assert(base::detail::is_valid_format_string<float>("{:.2f}"));
static_assert(!base::detail::is_valid_format_string<float>("{:d}"));
static_assert(base::detail::is_valid_format_string<double>("{}"));
static_assert(base::detail::is_valid_format_string<double>("{:+#010.3f}"));
static_assert(base::detail::is_valid_format_string<double>("{:.2F}"));
static_assert(base::detail::is_valid_format_string<double>("{:.2e}"));
static_assert(base::detail::is_valid_format_string<double>("{:.2E}"));
static_assert(base::detail::is_valid_format_string<double>("{:.4g}"));
static_assert(base::detail::is_valid_format_string<double>("{:.4G}"));
static_assert(base::detail::is_valid_format_string<double>("{:.4}"));
static_assert(!base::detail::is_valid_format_string<double>("{:d}"));
static_assert(!base::detail::is_valid_format_string<double>("{:x}"));
static_assert(!base::detail::is_valid_format_string<double>("{:b}"));
static_assert(!base::detail::is_valid_format_string<double>("{:o}"));
static_assert(!base::detail::is_valid_format_string<double>("{:s}"));
static_assert(!base::detail::is_valid_format_string<double>("{:p}"));
static_assert(!base::detail::is_valid_format_string<double>("{:c}"));

static_assert(base::detail::is_valid_format_string<const char *>("{}"));
static_assert(base::detail::is_valid_format_string<const char *>("{:*^8.4s}"));
static_assert(base::detail::is_valid_format_string<base::StrView>("{:.4}"));
static_assert(base::detail::is_valid_format_string<base::String>("{:>10s}"));
static_assert(!base::detail::is_valid_format_string<const char *>("{:+s}"));
static_assert(!base::detail::is_valid_format_string<const char *>("{:#s}"));
static_assert(!base::detail::is_valid_format_string<const char *>("{:08s}"));
static_assert(!base::detail::is_valid_format_string<const char *>("{:d}"));
static_assert(!base::detail::is_valid_format_string<const char *>("{:x}"));
static_assert(!base::detail::is_valid_format_string<const char *>("{:p}"));

static_assert(base::detail::is_valid_format_string<bool>("{}"));
static_assert(base::detail::is_valid_format_string<bool>("{:>6s}"));
static_assert(!base::detail::is_valid_format_string<bool>("{:d}"));
static_assert(!base::detail::is_valid_format_string<bool>("{:x}"));
static_assert(!base::detail::is_valid_format_string<bool>("{:+}"));
static_assert(!base::detail::is_valid_format_string<bool>("{:#}"));
static_assert(!base::detail::is_valid_format_string<bool>("{:04}"));
static_assert(!base::detail::is_valid_format_string<bool>("{:.2}"));

static_assert(base::detail::is_valid_format_string<char>("{}"));
static_assert(base::detail::is_valid_format_string<char>("{:>4c}"));
static_assert(!base::detail::is_valid_format_string<char>("{:d}"));
static_assert(!base::detail::is_valid_format_string<char>("{:x}"));
static_assert(!base::detail::is_valid_format_string<char>("{:+c}"));
static_assert(!base::detail::is_valid_format_string<char>("{:04c}"));
static_assert(!base::detail::is_valid_format_string<char>("{:.1c}"));

static_assert(base::detail::is_valid_format_string<const void *>("{}"));
static_assert(base::detail::is_valid_format_string<const void *>("{:>12p}"));
static_assert(base::detail::is_valid_format_string<base::nullptr_t>("{:p}"));
static_assert(!base::detail::is_valid_format_string<const void *>("{:x}"));
static_assert(!base::detail::is_valid_format_string<const void *>("{:+p}"));
static_assert(!base::detail::is_valid_format_string<const void *>("{:#p}"));
static_assert(!base::detail::is_valid_format_string<const void *>("{:08p}"));
static_assert(!base::detail::is_valid_format_string<const void *>("{:.2p}"));

static_assert(base::detail::is_valid_format_string<Point2D>("{}"));
static_assert(base::detail::is_valid_format_string<Point2D>("{:#}"));
static_assert(base::detail::is_valid_format_string<Point2D>("{:#08.2f}"));

// Compile-time duration, TimePoint, and SystemTime arithmetic checks.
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

    constexpr base::SystemTime s0 = base::SystemTime::from_unix_epoch(base::Duration::s(1'700'000'000LL));
    constexpr base::SystemTime s1 = s0 + base::Duration::ms(250);
    if (s0.since_unix_epoch() != base::Duration::s(1'700'000'000LL)) return false;
    if ((s1 - s0) != base::Duration::ms(250)) return false;
    if ((s1 - base::Duration::ms(250)) != s0) return false;
    if (!(s0 < s1) || !(s1 > s0)) return false;
    base::SystemTime s2 = s0;
    s2 += base::Duration::ms(500);
    s2 -= base::Duration::ms(250);
    if (s2 != s1) return false;
    return true;
}

static_assert(constexpr_time_checks());

TEST(FmtTest, BasicTypesAndEscapes) {
    EXPECT_EQ(base::format("plain literal"), "plain literal");
    EXPECT_EQ(base::format("{{braces}} = {}", 42), "{braces} = 42");
    EXPECT_EQ(base::format("bool: {} / {:s}", true, false), "bool: true / false");
    EXPECT_EQ(base::format("char: {} / {:c}", 'A', 'Z'), "char: A / Z");
    EXPECT_EQ(base::format("int-char: {:c}", 65), "int-char: A");
    // Negative integer formatted with {:c} preserves cast value (must not negate -65 into 'A').
    const base::String neg_char = base::format("{:c}", -65);
    ASSERT_EQ(neg_char.size(), 1u);
    EXPECT_EQ(neg_char[0], static_cast<char>(-65));
    EXPECT_NE(neg_char[0], 'A');
    const base::String neg_one_char = base::format("{:c}", -1);
    ASSERT_EQ(neg_one_char.size(), 1u);
    EXPECT_EQ(neg_one_char[0], static_cast<char>(-1));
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
    EXPECT_EQ(base::format("{} {:p}", nullptr, nullptr), "0x0 0x0");
    const int x = 0;
    base::String ptr_str = base::format("{:p}", static_cast<const void *>(&x));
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
    EXPECT_EQ(base::format("{:.4G}", 123456.0), "1.235E+05");
    EXPECT_EQ(base::format("{:.3}", 12.3456), "12.3");
    EXPECT_EQ(base::format("{:+09.2f}", 3.5), "+00003.50");
    EXPECT_EQ(base::format("{:09.2f}", -3.5), "-00003.50");
    EXPECT_EQ(base::format("{}", 0.5), "0.5");
    EXPECT_EQ(base::format("{:#}", 2.0), "2.");

    // Alternate-form {:#g} / {:#G} preserves trailing zeros up to precision significant digits.
    EXPECT_EQ(base::format("{:#.4g}", 0.0), "0.000");
    EXPECT_EQ(base::format("{:#.4g}", -0.0), "-0.000");
    EXPECT_EQ(base::format("{:#.1g}", 0.0), "0.");
    EXPECT_EQ(base::format("{:#.4g}", 1.5), "1.500");
    EXPECT_EQ(base::format("{:#.4g}", 12.0), "12.00");
    EXPECT_EQ(base::format("{:#.4g}", 100.0), "100.0");
    EXPECT_EQ(base::format("{:#.4g}", 1200.0), "1200.");
    EXPECT_EQ(base::format("{:#.4g}", 0.5), "0.5000");
    EXPECT_EQ(base::format("{:#.4g}", 0.0001), "0.0001000");
    EXPECT_EQ(base::format("{:#.4g}", 1e10), "1.000e+10");
    EXPECT_EQ(base::format("{:#.4G}", 1e10), "1.000E+10");
    EXPECT_EQ(base::format("{:#.4g}", 1e-5), "1.000e-05");
    EXPECT_EQ(base::format("{:#.4G}", 1e-5), "1.000E-05");
    EXPECT_EQ(base::format("{:#.1g}", 1e10), "1.e+10");

    // Native f32 shortest round-trip formatting via Zmij f32 (must not print widened f64 noise).
    EXPECT_EQ(base::format("{}", 0.1f), "0.1");
    EXPECT_EQ(base::format("{}", -0.0f), "-0");
    EXPECT_EQ(base::format("{:#}", 2.0f), "2.");
    EXPECT_EQ(base::format("{:.2f}", 0.1f), "0.10");
    EXPECT_EQ(base::format("{}", std::numeric_limits<float>::infinity()), "inf");
    EXPECT_EQ(base::format("{}", -std::numeric_limits<float>::infinity()), "-inf");
    EXPECT_EQ(base::format("{}", std::numeric_limits<float>::quiet_NaN()), "nan");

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
    EXPECT_EQ(base::format("{:.4}", "abcdef"), "abcd");

    Point2D pt{3, -7};
    EXPECT_EQ(base::format("{}", pt), "(3, -7)");
    EXPECT_EQ(base::format("{:#}", pt), "Point(3, -7)");

    // StrBuf and format_to(String&) append behavior.
    base::StrBuf buf;
    buf.append("prefix:");
    base::format_to(buf, " n={}", 99);
    buf.append_repeated('!', 2);
    EXPECT_EQ(buf.view(), "prefix: n=99!!");
    EXPECT_EQ(buf.size(), 14u);
    EXPECT_FALSE(buf.empty());
    base::String taken = buf.take();
    EXPECT_EQ(taken, "prefix: n=99!!");
    EXPECT_TRUE(buf.empty());

    base::String out("start:");
    base::format_to(out, " x={:02x}", 0x0f);
    EXPECT_EQ(out, "start: x=0f");
}

TEST(FmtTest, BoundedSpanFormatTo) {
    // Empty output into null/empty Span succeeds without dereferencing nullptr.
    const auto empty_ok = base::format_to(base::Span<char>(), "");
    ASSERT_TRUE(empty_ok.has_value());
    EXPECT_EQ(*empty_ok, "");

    // Non-empty output into empty Span fails cleanly.
    EXPECT_FALSE(base::format_to(base::Span<char>(), "x").has_value());

    // Exact-size heap buffer & 1-byte-too-small buffer under ASan.
    const base::StrView expected = "n=42 hex=0a f=3.14 pt=Point(1, 2)";
    Point2D pt{1, 2};
    {
        auto exact = std::make_unique<char[]>(expected.size());
        const auto res =
            base::format_to(base::Span<char>(exact.get(), expected.size()), "n={} hex={:02x} f={:.2f} pt={:#}", 42, 0x0a, 3.14159, pt);
        ASSERT_TRUE(res.has_value());
        EXPECT_EQ(*res, expected);
    }
    {
        auto small = std::make_unique<char[]>(expected.size() - 1);
        const auto res =
            base::format_to(base::Span<char>(small.get(), expected.size() - 1), "n={} hex={:02x} f={:.2f} pt={:#}", 42, 0x0a, 3.14159, pt);
        EXPECT_FALSE(res.has_value());
    }

    // Large precision float overflow fails cleanly without writing out of bounds.
    char tiny[16];
    EXPECT_FALSE(base::format_to(base::Span<char>(tiny), "{:.100f}", 1.5).has_value());

    // Self-aliasing Span<char> where a StrView argument points inside destination buf.
    char alias_buf[32] = "hello";
    const base::StrView aliased_arg(alias_buf, 5);
    const auto aliased_res = base::format_to(base::Span<char>(alias_buf, sizeof(alias_buf)), "[{}:{}]", aliased_arg, aliased_arg);
    ASSERT_TRUE(aliased_res.has_value());
    EXPECT_EQ(*aliased_res, "[hello:hello]");

    // Self-aliasing Span<char> where a Custom formatter reads a C string stored inside destination buf.
    char custom_alias_buf[32] = "payload";
    const CStrRef custom_ref{custom_alias_buf};
    const auto custom_res =
        base::format_to(base::Span<char>(custom_alias_buf, sizeof(custom_alias_buf)), "<{}+{}>", custom_ref, custom_ref);
    ASSERT_TRUE(custom_res.has_value());
    EXPECT_EQ(*custom_res, "<payload+payload>");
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
    base::String heap = base::String::repeated('a', 64);
    heap.shrink_to_fit();
    ASSERT_EQ(heap.size(), heap.capacity());
    base::format_to(heap, "{}", heap);
    EXPECT_EQ(heap.size(), 128u);
    EXPECT_EQ(heap, base::String::repeated('a', 128));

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

    // Unix epoch SystemTime should be after 2020-01-01 (1577836800s).
    const base::SystemTime wall0 = base::SystemClock::now();
    EXPECT_GT(wall0.since_unix_epoch().as_ns(), 1'577'836'800LL * 1'000'000'000LL);
    const base::SystemTime wall_plus = wall0 + base::Duration::s(5);
    EXPECT_EQ(wall_plus - wall0, base::Duration::s(5));
}

TEST(SyncTest, DataOwningMutexAndVoidMutex) {
    struct Counter {
        int count = 0;
        int tag = 0;
    };

    base::Mutex<Counter> m(10, 20);
    {
        auto guard = m.lock();
        EXPECT_EQ(guard->count, 10);
        EXPECT_EQ(guard->tag, 20);
        EXPECT_FALSE(m.try_lock().has_value());

        // Deep-const access through const guard reference.
        const auto &const_guard = guard;
        static_assert(base::SameAs<decltype(*const_guard), const Counter &>);
        static_assert(base::SameAs<decltype(const_guard.get()), const Counter *>);
        EXPECT_EQ((*const_guard).count, 10);

        guard->count = 42;
        auto moved = base::move(guard);
        EXPECT_EQ(moved->count, 42);
        moved.unlock();

        auto relocked = m.try_lock();
        ASSERT_TRUE(relocked.has_value());
        EXPECT_EQ((*relocked)->count, 42);
    }

    // Exclusive non-const get_mut() without locking.
    m.get_mut().tag = 99;
    EXPECT_EQ(m.get_mut().tag, 99);

    // Move-only payload + into_inner().
    base::Mutex<MoveOnlyState> move_mtx(77);
    {
        auto g = move_mtx.lock();
        EXPECT_EQ(g->value, 77);
        g->value = 88;
    }
    MoveOnlyState extracted = base::move(move_mtx).into_inner();
    EXPECT_EQ(extracted.value, 88);

    // Immobile payload constructed in-place.
    base::Mutex<ImmobileState> immobile(3, 4);
    {
        auto g = immobile.lock();
        EXPECT_EQ(g->a, 3);
        EXPECT_EQ(g->b, 4);
    }

    // Mutex<void> / Mutex<> for protecting external state.
    base::Mutex<> raw_m;
    {
        auto g = raw_m.lock();
        EXPECT_FALSE(raw_m.try_lock().has_value());
        auto g2 = base::move(g);
        g2.unlock();
        auto tried = raw_m.try_lock();
        ASSERT_TRUE(tried.has_value());
    }
    EXPECT_TRUE(raw_m.try_lock().has_value());
}

TEST(SyncTest, CondVarWaitWaitForWaitUntil) {
    struct ReadyState {
        bool ready = false;
        int value = 0;
    };

    base::Mutex<ReadyState> m;
    base::CondVar cv;

    // Timeout case with value-taking predicate returning false.
    {
        auto guard = m.lock();
        const bool ok = cv.wait_for(guard, base::Duration::ms(15), [](const ReadyState &s) { return s.ready; });
        EXPECT_FALSE(ok);
    }

    // wait_until timeout case with 0-arg predicate.
    {
        auto guard = m.lock();
        const bool ok = cv.wait_until(guard, base::SteadyClock::now() + base::Duration::ms(15), [&] { return guard->ready; });
        EXPECT_FALSE(ok);
    }

    // Wakeup from worker thread.
    base::Thread producer([&] {
        base::this_thread::sleep_for(base::Duration::ms(10));
        {
            auto g = m.lock();
            g->value = 123;
            g->ready = true;
        }
        cv.notify_one();
    });

    {
        auto guard = m.lock();
        const bool ok = cv.wait_for(guard, base::Duration::s(2), [](const ReadyState &s) { return s.ready; });
        EXPECT_TRUE(ok);
        EXPECT_EQ(guard->value, 123);
    }
    producer.join();

    // Mutex<void> with CondVar.
    base::Mutex<void> vm;
    base::CondVar vcv;
    bool vready = false;
    base::Thread vprod([&] {
        {
            auto g = vm.lock();
            vready = true;
        }
        vcv.notify_one();
    });
    {
        auto g = vm.lock();
        vcv.wait(g, [&] { return vready; });
    }
    vprod.join();
}

TEST(SyncTest, StopSourceAndCondVarStopWait) {
    // StopSource::none() has no shared state; try_create() allocates a live source.
    base::StopSource empty_src = base::StopSource::none();
    EXPECT_FALSE(empty_src.stop_possible());
    EXPECT_FALSE(empty_src.stop_requested());
    EXPECT_FALSE(empty_src.request_stop());
    EXPECT_FALSE(empty_src.get_token().stop_possible());

    auto opt_src = base::StopSource::try_create();
    ASSERT_TRUE(opt_src.has_value());
    EXPECT_TRUE(opt_src->stop_possible());
    EXPECT_FALSE(opt_src->stop_requested());
    EXPECT_TRUE(opt_src->request_stop());
    EXPECT_TRUE(opt_src->stop_requested());

    // Live StopSource refcounting and single true transition.
    base::StopSource src;
    EXPECT_TRUE(src.stop_possible());
    EXPECT_FALSE(src.stop_requested());
    base::StopSource src_copy = src;
    EXPECT_EQ(src, src_copy);
    base::StopToken tok = src.get_token();
    EXPECT_TRUE(tok.stop_possible());
    EXPECT_FALSE(tok.stop_requested());
    EXPECT_TRUE(src.request_stop());
    EXPECT_FALSE(src.request_stop());
    EXPECT_FALSE(src_copy.request_stop());
    EXPECT_TRUE(src_copy.stop_requested());
    EXPECT_TRUE(tok.stop_requested());

    // Already-stopped token returns immediately from wait / wait_for / wait_until.
    {
        base::Mutex<bool> m(false);
        base::CondVar cv;
        auto g = m.lock();
        EXPECT_FALSE(cv.wait(g, tok, [](const bool &ready) { return ready; }));
        EXPECT_FALSE(cv.wait_for(g, tok, base::Duration::s(5), [](const bool &ready) { return ready; }));
        *g = true;
        EXPECT_TRUE(cv.wait(g, tok, [](const bool &ready) { return ready; }));
    }

    // Parked worker woken immediately by StopSource::request_stop() (without setting pred!).
    {
        struct State {
            bool parked = false;
            bool work_ready = false;
        };

        base::Mutex<State> m;
        base::CondVar cv;
        base::StopSource stop_src;
        std::atomic<bool> wait_returned_false{false};

        base::Thread worker([&] {
            auto g = m.lock();
            g->parked = true;
            cv.notify_one();
            const bool res = cv.wait_for(g, stop_src.get_token(), base::Duration::s(10), [](const State &s) { return s.work_ready; });
            wait_returned_false.store(!res, std::memory_order_release);
        });

        {
            auto g = m.lock();
            cv.wait(g, [](const State &s) { return s.parked; });
        }
        const base::TimePoint before_stop = base::SteadyClock::now();
        EXPECT_TRUE(stop_src.request_stop());
        worker.join();
        EXPECT_TRUE(wait_returned_false.load(std::memory_order_acquire));
        EXPECT_LT(before_stop.elapsed().as_ms(), 2000);
    }

    // Parked Thread([](StopToken)) woken automatically by ~Thread().
    {
        struct State {
            bool parked = false;
            bool never_ready = false;
        };

        base::Mutex<State> m;
        base::CondVar cv;
        std::atomic<bool> exited_via_stop{false};

        {
            base::Thread worker([&](base::StopToken st) {
                auto g = m.lock();
                g->parked = true;
                cv.notify_one();
                const bool ok = cv.wait(g, st, [](const State &s) { return s.never_ready; });
                exited_via_stop.store(!ok && st.stop_requested(), std::memory_order_release);
            });
            auto g = m.lock();
            cv.wait(g, [](const State &s) { return s.parked; });
            // Scope exit invokes request_stop() -> wakes CondVar::wait -> joins!
        }
        EXPECT_TRUE(exited_via_stop.load(std::memory_order_acquire));
    }

    // Regression (Astra #1): calling stop_source.request_stop() WHILE holding the waiter's MutexGuard must NEVER deadlock!
    {
        struct State {
            bool parked = false;
            bool work_ready = false;
        };

        base::Mutex<State> m;
        base::CondVar cv;
        base::StopSource stop_src;
        std::atomic<bool> woken{false};

        base::Thread worker([&] {
            auto g = m.lock();
            g->parked = true;
            cv.notify_one();
            const bool res = cv.wait(g, stop_src.get_token(), [](const State &s) { return s.work_ready; });
            woken.store(!res, std::memory_order_release);
        });

        {
            auto g = m.lock();
            cv.wait(g, [](const State &s) { return s.parked; });
            // Call request_stop() WHILE holding the exact MutexGuard that the parked worker waited on!
            EXPECT_TRUE(stop_src.request_stop());
        }
        worker.join();
        EXPECT_TRUE(woken.load(std::memory_order_acquire));
    }

    // Regression (Astra #2): replacing/destroying guard->stop_token AND destroying StopSource while worker is parked
    // in cv.wait(guard, guard->stop_token, pred) must NOT UAF because wait retains StopToken by value.
    {
        struct State {
            bool parked = false;
            bool ready = false;
            base::StopToken stop_token{};
        };

        base::Mutex<State> m;
        base::CondVar cv;
        auto stop_src = base::StopSource::try_create();
        ASSERT_TRUE(stop_src.has_value());
        m.get_mut().stop_token = stop_src->get_token();
        std::atomic<bool> woken_by_stop{false};

        base::Thread worker([&] {
            auto g = m.lock();
            g->parked = true;
            cv.notify_one();
            const bool res = cv.wait(g, g->stop_token, [](const State &s) { return s.ready; });
            woken_by_stop.store(!res, std::memory_order_release);
        });

        {
            auto g = m.lock();
            cv.wait(g, [](const State &s) { return s.parked; });
            // Overwrite guard->stop_token and request stop + destroy StopSource while worker is parked!
            g->stop_token = base::StopToken{};
            EXPECT_TRUE(stop_src->request_stop());
            stop_src.reset();
        }
        worker.join();
        EXPECT_TRUE(woken_by_stop.load(std::memory_order_acquire));
    }
}

TEST(SyncTest, CondVarStopWaitMultiThreadStress) {
    // Stress-tests concurrent register_waiter / unregister_waiter / request_stop / notify_all
    // (including the in-flight notifying handoff) cleanly under TSan.
    constexpr int kRounds = 120;
    constexpr int kWorkers = 4;

    for (int round = 0; round < kRounds; ++round) {
        struct State {
            int entered = 0;
            bool pred = false;
        };

        base::Mutex<State> m;
        base::CondVar cv;
        base::StopSource stop_src;
        std::atomic<int> finished{0};

        base::Vec<base::Thread> workers;
        workers.reserve(kWorkers);
        for (int w = 0; w < kWorkers; ++w) {
            workers.emplace_back([&, w] {
                const base::StopToken st = stop_src.get_token();
                auto g = m.lock();
                ++g->entered;
                const bool ok = ((w & 1) == 0) ? cv.wait(g, st, [](const State &s) { return s.pred; }) :
                                                 cv.wait_for(g, st, base::Duration::ms(50), [](const State &s) { return s.pred; });
                if (ok) {
                    EXPECT_TRUE(g->pred);
                }
                finished.fetch_add(1, std::memory_order_relaxed);
            });
        }

        // Race request_stop() against worker registration and occasional pred flips.
        if (round % 4 == 0) {
            // Immediate stop racing with worker startup & registration.
            (void) stop_src.request_stop();
        } else if (round % 4 == 1) {
            // Yield briefly, then flip pred and request_stop concurrently.
            base::this_thread::yield();
            {
                auto g = m.lock();
                g->pred = true;
            }
            cv.notify_all();
            (void) stop_src.request_stop();
        } else {
            // Wait until at least half the workers are in/past lock, then stop.
            for (int spin = 0; spin < 200; ++spin) {
                auto g = m.lock();
                if (g->entered >= kWorkers / 2) break;
                g.unlock();
                base::this_thread::yield();
            }
            (void) stop_src.request_stop();
        }

        workers.clear();
        EXPECT_EQ(finished.load(std::memory_order_relaxed), kWorkers);
    }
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

TEST(ThreadTest, AutoJoinStopTokenAndIds) {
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
    struct IdState {
        base::ThreadId child_self_id{};
        bool recorded = false;
    };

    base::Mutex<IdState> id_mtx;
    base::CondVar id_cv;

    base::Thread id_thread([&] {
        {
            auto g = id_mtx.lock();
            g->child_self_id = base::this_thread::id();
            g->recorded = true;
        }
        id_cv.notify_one();
    });
    const base::ThreadId parent_seen_id = id_thread.id();
    EXPECT_TRUE(static_cast<bool>(parent_seen_id));
    EXPECT_NE(parent_seen_id, base::this_thread::id());

    {
        auto g = id_mtx.lock();
        id_cv.wait(g, [](const IdState &s) { return s.recorded; });
        EXPECT_EQ(parent_seen_id, g->child_self_id);
    }
    id_thread.join();
    EXPECT_FALSE(id_thread.joinable());

    // Thread::spawn_detached fire-and-forget factory (synchronized before stack teardown).
    struct DetachedState {
        bool done = false;
        base::ThreadId tid{};
    };

    base::Mutex<DetachedState> det_mtx;
    base::CondVar det_cv;
    ASSERT_TRUE(base::Thread::spawn_detached([&] {
        {
            auto g = det_mtx.lock();
            g->tid = base::this_thread::id();
            g->done = true;
        }
        det_cv.notify_one();
    }));
    {
        auto g = det_mtx.lock();
        det_cv.wait(g, [](const DetachedState &s) { return s.done; });
        EXPECT_TRUE(static_cast<bool>(g->tid));
        EXPECT_NE(g->tid, base::this_thread::id());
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
