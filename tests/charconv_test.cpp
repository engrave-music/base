#include <charconv>

#include <cfenv>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <base/charconv.h>
#include <base/utility.h>
#include <gtest/gtest.h>

namespace {

// Exact-size non-NUL-terminated heap buffer to catch any 1-byte over-read/over-write under ASan.
struct HeapSlice {
    std::unique_ptr<char[]> data;
    base::usize size = 0;

    explicit HeapSlice(std::string_view sv) : data(sv.empty() ? nullptr : new char[sv.size()]), size(sv.size()) {
        if (size > 0) std::memcpy(data.get(), sv.data(), size);
    }

    explicit HeapSlice(base::usize n) : data(n == 0 ? nullptr : new char[n]), size(n) {}

    [[nodiscard]] base::StrView view() const noexcept { return base::StrView(data.get(), size); }

    [[nodiscard]] base::Span<char> span() noexcept { return base::Span<char>(data.get(), size); }
};

base::u64 bits_of(base::f64 d) noexcept { return __builtin_bit_cast(base::u64, d); }

base::u32 bits_of(base::f32 f) noexcept { return __builtin_bit_cast(base::u32, f); }

base::u64 splitmix64(base::u64 &state) noexcept {
    state += 0x9E3779B97F4A7C15ULL;
    base::u64 z = state;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

// Independent elementary base-10 big integer for computing exact dyadic decimal strings k * 2^e.
std::string decimal_mul_pow(base::u64 factor, int base_mult, int count) {
    std::vector<int> digits;
    if (factor == 0) return "0";
    while (factor > 0) {
        digits.push_back(static_cast<int>(factor % 10));
        factor /= 10;
    }
    for (int i = 0; i < count; ++i) {
        int carry = 0;
        for (int &d : digits) {
            const int v = d * base_mult + carry;
            d = v % 10;
            carry = v / 10;
        }
        while (carry > 0) {
            digits.push_back(carry % 10);
            carry /= 10;
        }
    }
    std::string s;
    s.reserve(digits.size());
    for (auto it = digits.rbegin(); it != digits.rend(); ++it) {
        s.push_back(static_cast<char>('0' + *it));
    }
    return s;
}

// Computes the exact decimal expansion of factor * 2^exp2 as "<digits>e<exp10>".
std::string exact_dyadic_decimal(base::u64 factor, int exp2) {
    if (exp2 >= 0) {
        return decimal_mul_pow(factor, 2, exp2);
    }
    return decimal_mul_pow(factor, 5, -exp2) + "e" + std::to_string(exp2);
}

// --- Compile-time concept checks ---

struct DummyStruct {};

static_assert(base::CharconvInt<base::i8>);
static_assert(base::CharconvInt<base::i16>);
static_assert(base::CharconvInt<base::i32>);
static_assert(base::CharconvInt<base::i64>);
static_assert(base::CharconvInt<base::u8>);
static_assert(base::CharconvInt<base::u16>);
static_assert(base::CharconvInt<base::u32>);
static_assert(base::CharconvInt<base::u64>);
static_assert(base::CharconvInt<short>);
static_assert(base::CharconvInt<int>);
static_assert(base::CharconvInt<long>);
static_assert(base::CharconvInt<long long>);
static_assert(base::CharconvInt<unsigned short>);
static_assert(base::CharconvInt<unsigned int>);
static_assert(base::CharconvInt<unsigned long>);
static_assert(base::CharconvInt<unsigned long long>);
static_assert(base::CharconvInt<const base::i32>);
static_assert(base::CharconvInt<volatile base::u16>);

static_assert(!base::CharconvInt<bool>);
static_assert(!base::CharconvInt<char>);
static_assert(!base::CharconvInt<char8_t>);
static_assert(!base::CharconvInt<char16_t>);
static_assert(!base::CharconvInt<char32_t>);
static_assert(!base::CharconvInt<wchar_t>);
static_assert(!base::CharconvInt<base::f32>);
static_assert(!base::CharconvInt<base::f64>);
static_assert(!base::CharconvInt<void *>);
static_assert(!base::CharconvInt<int *>);
static_assert(!base::CharconvInt<DummyStruct>);
__extension__ static_assert(!base::CharconvInt<__int128>);
__extension__ static_assert(!base::CharconvInt<unsigned __int128>);

static_assert(base::CharconvFloat<base::f32>);
static_assert(base::CharconvFloat<base::f64>);
static_assert(base::CharconvFloat<const base::f32>);
static_assert(base::CharconvFloat<volatile base::f64>);
static_assert(!base::CharconvFloat<base::i32>);
static_assert(!base::CharconvFloat<bool>);
static_assert(!base::CharconvFloat<DummyStruct>);

static_assert(base::CharconvNumber<base::i32>);
static_assert(base::CharconvNumber<base::u64>);
static_assert(base::CharconvNumber<base::f32>);
static_assert(base::CharconvNumber<base::f64>);
static_assert(!base::CharconvNumber<bool>);
static_assert(!base::CharconvNumber<char>);
static_assert(!base::CharconvNumber<void *>);

// --- Integer parsing & formatting helpers ---

template <class T>
void check_int_type_edges() {
    constexpr T kMin = std::numeric_limits<T>::min();
    constexpr T kMax = std::numeric_limits<T>::max();

    const int radices[] = {2, 8, 10, 16, 36};
    char std_buf[128];

    auto check_val = [&](T val) {
        for (int radix : radices) {
            const auto stc = std::to_chars(std_buf, std_buf + sizeof(std_buf), val, radix);
            ASSERT_EQ(stc.ec, std::errc{});
            const std::string_view expected(std_buf, static_cast<size_t>(stc.ptr - std_buf));

            // Direct buffer formatting.
            char out_buf[base::kMaxBinChars];
            const auto got = base::to_chars(base::Span<char>(out_buf), val, radix);
            ASSERT_TRUE(got.has_value()) << "radix=" << radix;
            EXPECT_EQ(*got, base::StrView(expected.data(), expected.size()));

            // Exact-size heap buffer & 1-byte-too-small buffer under ASan.
            HeapSlice exact_buf(expected.size());
            const auto exact_got = base::to_chars(exact_buf.span(), val, radix);
            ASSERT_TRUE(exact_got.has_value());
            EXPECT_EQ(*exact_got, base::StrView(expected.data(), expected.size()));

            HeapSlice short_buf(expected.size() - 1);
            EXPECT_FALSE(base::to_chars(short_buf.span(), val, radix).has_value());

            // append_chars parity.
            base::StrBuf sb;
            base::append_chars(sb, val, radix);
            EXPECT_EQ(sb.view(), base::StrView(expected.data(), expected.size()));

            // Whole-slice parse from exact-size non-NUL heap slice.
            HeapSlice in_slice(expected);
            const auto parsed = base::from_chars<T>(in_slice.view(), radix);
            ASSERT_TRUE(parsed.has_value()) << "str=" << expected << " radix=" << radix;
            EXPECT_EQ(*parsed, val);

            // Uppercase input parity for radix > 10.
            if (radix > 10) {
                std::string upper(expected);
                for (char &c : upper) {
                    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
                }
                HeapSlice upper_slice(upper);
                const auto parsed_upper = base::from_chars<T>(upper_slice.view(), radix);
                ASSERT_TRUE(parsed_upper.has_value()) << "str=" << upper << " radix=" << radix;
                EXPECT_EQ(*parsed_upper, val);
            }

            // Leading zeros parity.
            std::string padded;
            if (!expected.empty() && expected[0] == '-') {
                padded = "-000000000000000000000000000000" + std::string(expected.substr(1));
            } else {
                padded = "000000000000000000000000000000" + std::string(expected);
            }
            const auto parsed_padded = base::from_chars<T>(padded, radix);
            ASSERT_TRUE(parsed_padded.has_value()) << "str=" << padded << " radix=" << radix;
            EXPECT_EQ(*parsed_padded, val);

            // Prefix parse with trailing non-digit separator.
            const std::string with_tail = std::string(expected) + "!";
            HeapSlice tail_slice(with_tail);
            const auto pfx = base::from_chars_prefix<T>(tail_slice.view(), radix);
            ASSERT_TRUE(pfx.has_value());
            EXPECT_EQ(pfx->value, val);
            EXPECT_EQ(pfx->rest, "!");

            // Whole-slice rejects trailing separator.
            const auto whole_bad = base::from_chars<T>(tail_slice.view(), radix);
            ASSERT_FALSE(whole_bad.has_value());
            EXPECT_EQ(whole_bad.error(), base::ParseNumError::Invalid);
        }
    };

    check_val(T{0});
    check_val(T{1});
    check_val(kMin);
    check_val(kMax);
    if constexpr (std::is_signed_v<T>) {
        check_val(T{-1});
        check_val(static_cast<T>(kMin + 1));
    }
    check_val(static_cast<T>(kMax - 1));

    // Overflow above max and below min.
    const std::string over_max = (sizeof(T) == 8 && !std::is_signed_v<T>) ? std::string("18446744073709551616") :
                                                                            std::to_string(static_cast<base::u64>(kMax) + 1ULL);
    {
        HeapSlice hs(over_max);
        auto res = base::from_chars<T>(hs.view());
        ASSERT_FALSE(res.has_value()) << over_max;
        EXPECT_EQ(res.error(), base::ParseNumError::Overflow);

        // Whole-slice with overflow + trailing junk must return Invalid, while prefix returns Overflow.
        HeapSlice hs_junk(over_max + "xyz");
        auto whole_junk = base::from_chars<T>(hs_junk.view());
        ASSERT_FALSE(whole_junk.has_value());
        EXPECT_EQ(whole_junk.error(), base::ParseNumError::Invalid);

        auto pfx_over = base::from_chars_prefix<T>(hs_junk.view());
        ASSERT_FALSE(pfx_over.has_value());
        EXPECT_EQ(pfx_over.error(), base::ParseNumError::Overflow);
    }

    if constexpr (std::is_signed_v<T>) {
        const std::string below_min =
            (sizeof(T) == 8) ? std::string("-9223372036854775809") : std::to_string(static_cast<base::i64>(kMin) - 1LL);
        HeapSlice hs(below_min);
        auto res = base::from_chars<T>(hs.view());
        ASSERT_FALSE(res.has_value()) << below_min;
        EXPECT_EQ(res.error(), base::ParseNumError::Overflow);

        // Signed "-0" -> 0.
        auto neg_zero = base::from_chars<T>("-0");
        ASSERT_TRUE(neg_zero.has_value());
        EXPECT_EQ(*neg_zero, T{0});
    } else {
        // Unsigned rejects '-' including "-0".
        for (const char *bad_u : {"-0", "-1", "-128"}) {
            auto res = base::from_chars<T>(bad_u);
            ASSERT_FALSE(res.has_value());
            EXPECT_EQ(res.error(), base::ParseNumError::Invalid);

            auto pfx = base::from_chars_prefix<T>(bad_u);
            ASSERT_FALSE(pfx.has_value());
            EXPECT_EQ(pfx.error(), base::ParseNumError::Invalid);
        }
    }
}

TEST(CharconvIntTest, AllTypesEdgesRadicesAndAsanBounds) {
    check_int_type_edges<base::i8>();
    check_int_type_edges<base::i16>();
    check_int_type_edges<base::i32>();
    check_int_type_edges<base::i64>();
    check_int_type_edges<base::u8>();
    check_int_type_edges<base::u16>();
    check_int_type_edges<base::u32>();
    check_int_type_edges<base::u64>();
}

TEST(CharconvIntTest, InvalidSyntaxAndRadices) {
    for (int bad_radix : {-10, -1, 0, 1, 37, 100}) {
        auto pi = base::from_chars<base::i32>("10", bad_radix);
        ASSERT_FALSE(pi.has_value());
        EXPECT_EQ(pi.error(), base::ParseNumError::Invalid);

        auto pu = base::from_chars<base::u64>("10", bad_radix);
        ASSERT_FALSE(pu.has_value());
        EXPECT_EQ(pu.error(), base::ParseNumError::Invalid);

        auto pfx = base::from_chars_prefix<base::i32>("10", bad_radix);
        ASSERT_FALSE(pfx.has_value());
        EXPECT_EQ(pfx.error(), base::ParseNumError::Invalid);

        char buf[64];
        EXPECT_FALSE(base::to_chars(base::Span<char>(buf), base::i32{10}, bad_radix).has_value());
        EXPECT_FALSE(base::to_chars(base::Span<char>(buf), base::u64{10}, bad_radix).has_value());
    }

    for (const char *bad : {"", "-", "+", "+0", "+42", " 42", "42 ", "\t1", "0x10", "abc", "--1"}) {
        HeapSlice hs(bad);
        auto res = base::from_chars<base::i32>(hs.view());
        ASSERT_FALSE(res.has_value()) << "input=" << bad;
        EXPECT_EQ(res.error(), base::ParseNumError::Invalid);
    }

    // Empty/null buffer for to_chars must fail cleanly without touching nullptr.
    EXPECT_FALSE(base::to_chars(base::Span<char>(), base::i32{0}).has_value());
    EXPECT_FALSE(base::to_chars(base::Span<char>(), base::u64{0}).has_value());

    // Prefix on "0x10" in base 10 stops at 'x'.
    auto pfx = base::from_chars_prefix<base::u32>("0x10", 10);
    ASSERT_TRUE(pfx.has_value());
    EXPECT_EQ(pfx->value, 0u);
    EXPECT_EQ(pfx->rest, "x10");

    // Huge digit overflow with trailing junk vs without.
    auto huge_whole = base::from_chars<base::i32>("99999999999999999999999999999abc");
    ASSERT_FALSE(huge_whole.has_value());
    EXPECT_EQ(huge_whole.error(), base::ParseNumError::Invalid);

    auto huge_pfx = base::from_chars_prefix<base::i32>("99999999999999999999999999999abc");
    ASSERT_FALSE(huge_pfx.has_value());
    EXPECT_EQ(huge_pfx.error(), base::ParseNumError::Overflow);

    // Negative out-of-range for narrow signed type returns Overflow.
    auto neg_over = base::from_chars<base::i32>("-999999999999");
    ASSERT_FALSE(neg_over.has_value());
    EXPECT_EQ(neg_over.error(), base::ParseNumError::Overflow);

    // Every radix 2..36 round-trip parity vs std::to_chars / std::from_chars.
    char std_buf[128];
    char out_buf[base::kMaxBinChars];
    for (int radix = 2; radix <= 36; ++radix) {
        for (base::i64 v : {base::i64{0}, base::i64{1}, base::i64{-1}, base::i64{radix}, -base::i64{radix}, base::i64{123456789},
                            std::numeric_limits<base::i64>::min(), std::numeric_limits<base::i64>::max()}) {
            const auto stc = std::to_chars(std_buf, std_buf + sizeof(std_buf), v, radix);
            ASSERT_EQ(stc.ec, std::errc{});
            const base::StrView expected(std_buf, static_cast<base::usize>(stc.ptr - std_buf));
            const auto got = base::to_chars(base::Span<char>(out_buf), v, radix);
            ASSERT_TRUE(got.has_value());
            EXPECT_EQ(*got, expected);
            const auto parsed = base::from_chars<base::i64>(*got, radix);
            ASSERT_TRUE(parsed.has_value());
            EXPECT_EQ(*parsed, v);
        }
    }
}

// --- Floating-point parsing tests ---

template <class Float>
void check_parse_matches_std(std::string_view sv) {
    HeapSlice hs(sv);
    Float std_val{};
    const auto sfc = std::from_chars(sv.data(), sv.data() + sv.size(), std_val, std::chars_format::general);
    const auto got = base::from_chars<Float>(hs.view());

    if (sfc.ec == std::errc{} && sfc.ptr == sv.data() + sv.size()) {
        ASSERT_TRUE(got.has_value()) << "input=" << sv << " err=" << static_cast<int>(got.error());
        EXPECT_EQ(bits_of(*got), bits_of(std_val)) << "input=" << sv;
    } else if (sfc.ec == std::errc::result_out_of_range && sfc.ptr == sv.data() + sv.size()) {
        ASSERT_FALSE(got.has_value()) << "expected range error for input=" << sv;
        EXPECT_TRUE(got.error() == base::ParseNumError::Overflow || got.error() == base::ParseNumError::Underflow) << "input=" << sv;
    } else {
        ASSERT_FALSE(got.has_value()) << "expected Invalid for input=" << sv;
        EXPECT_EQ(got.error(), base::ParseNumError::Invalid) << "input=" << sv;
    }
}

TEST(CharconvFloatParseTest, SyntaxEdgeCasesAndPrefix) {
    for (const char *bad :
         {"",    "-",   "+",     "+1",  "+0.0", " 1.0", "1.0 ", "\n1", ".",    "-.",       ".e5",       "-.e5",  "1e",
          "1e+", "1e-", "1.2.3", "nan", "NaN",  "-nan", "inf",  "Inf", "-inf", "Infinity", "-Infinity", "0x1p0", "1e+abc"}) {
        HeapSlice hs(bad);
        auto r64 = base::from_chars<base::f64>(hs.view());
        ASSERT_FALSE(r64.has_value()) << "f64 bad=" << bad;
        EXPECT_EQ(r64.error(), base::ParseNumError::Invalid) << "f64 bad=" << bad;

        auto r32 = base::from_chars<base::f32>(hs.view());
        ASSERT_FALSE(r32.has_value()) << "f32 bad=" << bad;
        EXPECT_EQ(r32.error(), base::ParseNumError::Invalid) << "f32 bad=" << bad;
    }

    // Valid general-format decimal/scientific edge forms.
    for (const char *good : {"0",
                             "-0",
                             "0.0",
                             "-0.0",
                             "000.000",
                             "-000.000",
                             "0e500",
                             "-0e500",
                             "0e-500",
                             "-0e-500",
                             "0e9999999999999999999999",
                             "-0e-9999999999999999999999",
                             "007.5",
                             "-007.5",
                             "1.",
                             "-1.",
                             ".5",
                             "-.5",
                             "1.e2",
                             ".5e-2",
                             "1e+000000000000000000005",
                             "1e-000000000000000000005",
                             "1E+0",
                             "1e-0"}) {
        check_parse_matches_std<base::f64>(good);
        check_parse_matches_std<base::f32>(good);
    }

    // Prefix parsing stops cleanly before invalid exponent tails or trailing junk.
    struct PrefixCase {
        const char *input;
        base::f64 val;
        const char *rest;
    };

    const PrefixCase cases[] = {
        {"1.5e", 1.5, "e"},     {"1.5e+", 1.5, "e+"},       {"1.5e-x", 1.5, "e-x"},   {"1.2.3", 1.2, ".3"},
        {"0x1p0", 0.0, "x1p0"}, {"-0.25rem", -0.25, "rem"}, {"1.e+2px", 100.0, "px"}, {".5em", 0.5, "em"},
    };
    for (const auto &c : cases) {
        HeapSlice hs(c.input);
        auto p64 = base::from_chars_prefix<base::f64>(hs.view());
        ASSERT_TRUE(p64.has_value()) << c.input;
        EXPECT_EQ(bits_of(p64->value), bits_of(c.val)) << c.input;
        EXPECT_EQ(p64->rest, c.rest) << c.input;

        auto p32 = base::from_chars_prefix<base::f32>(hs.view());
        ASSERT_TRUE(p32.has_value()) << c.input;
        EXPECT_EQ(bits_of(p32->value), bits_of(static_cast<base::f32>(c.val))) << c.input;
        EXPECT_EQ(p32->rest, c.rest) << c.input;
    }

    // Overflow/Underflow with trailing junk: whole-slice returns Invalid, prefix returns Overflow/Underflow.
    EXPECT_EQ(base::from_chars<base::f64>("1e500abc").error(), base::ParseNumError::Invalid);
    EXPECT_EQ(base::from_chars_prefix<base::f64>("1e500abc").error(), base::ParseNumError::Overflow);
    EXPECT_EQ(base::from_chars<base::f64>("1e-500abc").error(), base::ParseNumError::Invalid);
    EXPECT_EQ(base::from_chars_prefix<base::f64>("1e-500abc").error(), base::ParseNumError::Underflow);
    EXPECT_EQ(base::from_chars<base::f32>("1e50abc").error(), base::ParseNumError::Invalid);
    EXPECT_EQ(base::from_chars_prefix<base::f32>("1e50abc").error(), base::ParseNumError::Overflow);
    EXPECT_EQ(base::from_chars<base::f32>("1e-60abc").error(), base::ParseNumError::Invalid);
    EXPECT_EQ(base::from_chars_prefix<base::f32>("1e-60abc").error(), base::ParseNumError::Underflow);
}

TEST(CharconvFloatParseTest, ExactMidpointsOverflowUnderflowAndHardFallbacks) {
    // --- f64 exact boundaries ---
    EXPECT_EQ(base::from_chars<base::f64>("1e309").error(), base::ParseNumError::Overflow);
    EXPECT_EQ(base::from_chars<base::f64>("-1e309").error(), base::ParseNumError::Overflow);
    EXPECT_EQ(base::from_chars<base::f64>("1e-400").error(), base::ParseNumError::Underflow);
    EXPECT_EQ(base::from_chars<base::f64>("-1e-400").error(), base::ParseNumError::Underflow);
    {
        auto z = base::from_chars<base::f64>("0e-400");
        ASSERT_TRUE(z.has_value());
        EXPECT_EQ(bits_of(*z), bits_of(0.0));
        auto nz = base::from_chars<base::f64>("-0e-400");
        ASSERT_TRUE(nz.has_value());
        EXPECT_EQ(bits_of(*nz), bits_of(-0.0));
    }

    // Exact DBL_MAX overflow midpoint: (2^54 - 1) * 2^970 (rounds to even = +inf -> Overflow).
    const std::string f64_over_mid = exact_dyadic_decimal((base::u64{1} << 54) - 1ULL, 970);
    EXPECT_EQ(base::from_chars<base::f64>(f64_over_mid).error(), base::ParseNumError::Overflow);
    EXPECT_EQ(base::from_chars<base::f64>("-" + f64_over_mid).error(), base::ParseNumError::Overflow);
    {
        // Subtract 1 from the last digit (still 309-digit integer) -> strictly below midpoint -> DBL_MAX.
        std::string below = f64_over_mid;
        below.back() = static_cast<char>(below.back() - 1);
        auto got = base::from_chars<base::f64>(below);
        ASSERT_TRUE(got.has_value());
        EXPECT_EQ(bits_of(*got), bits_of(DBL_MAX));
    }

    // Exact f64 subnormal underflow midpoint: 2^-1075 = 5^1075 * 10^-1075 (752 digits, rounds to even = 0 -> Underflow).
    const std::string pow5_1075 = decimal_mul_pow(1ULL, 5, 1075);
    ASSERT_EQ(pow5_1075.size(), 752u);
    const std::string f64_under_mid = pow5_1075 + "e-1075";
    EXPECT_EQ(base::from_chars<base::f64>(f64_under_mid).error(), base::ParseNumError::Underflow);
    EXPECT_EQ(base::from_chars<base::f64>("-" + f64_under_mid).error(), base::ParseNumError::Underflow);
    {
        // Strictly above 2^-1075 (append 1000 zeros + '1' past 752nd digit, testing sticky truncated flag) -> DBL_TRUE_MIN.
        const std::string above = "0." + std::string(1075 - pow5_1075.size(), '0') + pow5_1075 + std::string(1000, '0') + "1";
        auto got = base::from_chars<base::f64>(above);
        ASSERT_TRUE(got.has_value());
        EXPECT_EQ(bits_of(*got), bits_of(std::numeric_limits<base::f64>::denorm_min()));
    }

    // Hardest 768-digit f64 normal/subnormal midpoint: (2^53 - 1) * 2^-1075 (rounds to even = DBL_MIN).
    const std::string f64_subnorm_norm_digits = decimal_mul_pow((base::u64{1} << 53) - 1ULL, 5, 1075);
    ASSERT_EQ(f64_subnorm_norm_digits.size(), 768u);
    {
        const std::string exact_mid = f64_subnorm_norm_digits + "e-1075";
        auto got = base::from_chars<base::f64>(exact_mid);
        ASSERT_TRUE(got.has_value());
        EXPECT_EQ(bits_of(*got), bits_of(DBL_MIN));
        check_parse_matches_std<base::f64>(exact_mid);

        // Subtract 1 from 768th digit and append 99999999999999999999 -> strictly below midpoint -> largest subnormal!
        std::string below_digits = f64_subnorm_norm_digits;
        below_digits.back() = static_cast<char>(below_digits.back() - 1);
        const std::string below_mid = below_digits + "." + std::string(100, '9') + "e-1075";
        auto got_below = base::from_chars<base::f64>(below_mid);
        ASSERT_TRUE(got_below.has_value());
        const base::f64 max_subnormal = __builtin_bit_cast(base::f64, (base::u64{1} << 52) - 1ULL);
        EXPECT_EQ(bits_of(*got_below), bits_of(max_subnormal));
        check_parse_matches_std<base::f64>(below_mid);

        // Append 000...001 at digit 850 (past 768 and 800!) -> strictly above midpoint -> DBL_MIN!
        const std::string above_mid = f64_subnorm_norm_digits + "." + std::string(100, '0') + "1e-1075";
        auto got_above = base::from_chars<base::f64>(above_mid);
        ASSERT_TRUE(got_above.has_value());
        EXPECT_EQ(bits_of(*got_above), bits_of(DBL_MIN));
        check_parse_matches_std<base::f64>(above_mid);
    }

    // Even-significand tie at 768 digits: (2^53 - 3) * 2^-1075 (between even (2^52-2) and odd (2^52-1)).
    // Exact midpoint rounds DOWN to even (2^52 - 2), while adding a single '1' at digit 10,000 rounds UP to (2^52 - 1)!
    {
        const std::string tie_even_digits = decimal_mul_pow((base::u64{1} << 53) - 3ULL, 5, 1075);
        ASSERT_EQ(tie_even_digits.size(), 768u);
        const base::u64 even_sub_bits = (base::u64{1} << 52) - 2ULL;
        const base::u64 odd_sub_bits = (base::u64{1} << 52) - 1ULL;

        const std::string exact_tie = tie_even_digits + "e-1075";
        auto got_tie = base::from_chars<base::f64>(exact_tie);
        ASSERT_TRUE(got_tie.has_value());
        EXPECT_EQ(bits_of(*got_tie), even_sub_bits);
        check_parse_matches_std<base::f64>(exact_tie);

        const std::string nudged_tie = tie_even_digits + "." + std::string(10000, '0') + "1e-1075";
        auto got_nudged = base::from_chars<base::f64>(nudged_tie);
        ASSERT_TRUE(got_nudged.has_value());
        EXPECT_EQ(bits_of(*got_nudged), odd_sub_bits);
        check_parse_matches_std<base::f64>(nudged_tie);
    }

    // --- f32 exact boundaries ---
    EXPECT_EQ(base::from_chars<base::f32>("1e39").error(), base::ParseNumError::Overflow);
    EXPECT_EQ(base::from_chars<base::f32>("-1e39").error(), base::ParseNumError::Overflow);
    EXPECT_EQ(base::from_chars<base::f32>("1e-50").error(), base::ParseNumError::Underflow);
    EXPECT_EQ(base::from_chars<base::f32>("-1e-50").error(), base::ParseNumError::Underflow);

    // Exact FLT_MAX overflow midpoint: (2^25 - 1) * 2^103 -> Overflow; -1 -> FLT_MAX.
    const std::string f32_over_mid = exact_dyadic_decimal((base::u64{1} << 25) - 1ULL, 103);
    EXPECT_EQ(base::from_chars<base::f32>(f32_over_mid).error(), base::ParseNumError::Overflow);
    {
        std::string below = f32_over_mid;
        below.back() = static_cast<char>(below.back() - 1);
        auto got = base::from_chars<base::f32>(below);
        ASSERT_TRUE(got.has_value());
        EXPECT_EQ(bits_of(*got), bits_of(FLT_MAX));
    }

    // Exact f32 underflow midpoint: 2^-150 = 5^150 * 10^-150 (105 digits -> Underflow; +tiny -> FLT_TRUE_MIN).
    const std::string pow5_150 = decimal_mul_pow(1ULL, 5, 150);
    EXPECT_EQ(base::from_chars<base::f32>(pow5_150 + "e-150").error(), base::ParseNumError::Underflow);
    {
        const std::string above = pow5_150 + "." + std::string(50, '0') + "1e-150";
        auto got = base::from_chars<base::f32>(above);
        ASSERT_TRUE(got.has_value());
        EXPECT_EQ(bits_of(*got), bits_of(std::numeric_limits<base::f32>::denorm_min()));
    }

    // Exact 113-digit f32 normal/subnormal midpoint: (2^24 - 1) * 2^-150 -> FLT_MIN; slightly below -> max subnormal.
    const std::string f32_subnorm_norm_digits = decimal_mul_pow((base::u64{1} << 24) - 1ULL, 5, 150);
    ASSERT_EQ(f32_subnorm_norm_digits.size(), 113u);
    {
        const std::string exact_mid = f32_subnorm_norm_digits + "e-150";
        auto got = base::from_chars<base::f32>(exact_mid);
        ASSERT_TRUE(got.has_value());
        EXPECT_EQ(bits_of(*got), bits_of(FLT_MIN));
        check_parse_matches_std<base::f32>(exact_mid);

        std::string below_digits = f32_subnorm_norm_digits;
        below_digits.back() = static_cast<char>(below_digits.back() - 1);
        const std::string below_mid = below_digits + ".9999999999e-150";
        auto got_below = base::from_chars<base::f32>(below_mid);
        ASSERT_TRUE(got_below.has_value());
        EXPECT_EQ(bits_of(*got_below), (base::u32{1} << 23) - 1u);
        check_parse_matches_std<base::f32>(below_mid);
    }

    // Hard Eisel-Lemire fallback ties with >19 and >50 digits (both f64 and f32).
    const char *hard_inputs[] = {
        "1.00000000000000011102230246251565404236316680908203125",          // 1 + 2^-53 exact tie -> 1.0
        "1.00000000000000011102230246251565404236316680908203125000000001", // > 1 + 2^-53 -> nextafter(1.0, 2.0)
        "1.00000000000000033306690738754696212708950042724609375",          // 1 + 3*2^-53 exact tie (odd) -> 1 + 2^-51
        "1.00000000000000033306690738754696212708950042724609374999999999", // < 1 + 3*2^-53 -> 1 + 2^-52
        "9007199254740992.5",                                               // 2^53 + 0.5 -> 2^53
        "9007199254740992.50000000000000000000000000001",                   // > 2^53 + 0.5 -> 2^53 + 2
        "9007199254740993.0",                                               // 2^53 + 1 (exact tie -> 2^53)
        "9007199254740995.0",                                               // 2^53 + 3 (exact tie -> 2^53 + 4)
        "18014398509481984.0",
        "123456789012345678901234567890123456789012345678901234567890e-60",
        "72057594037927936e-100",
        "2.22507385850720113605740979670913197593481954635164564e-308",
        "2.22507385850720138309023271733240406421921598046233183e-308",
        "1.79769313486231570814527423731704356798070567525844997e+308",
    };
    for (const char *s : hard_inputs) {
        check_parse_matches_std<base::f64>(s);
        check_parse_matches_std<base::f32>(s);
    }

    // 1M-zero exponent cancellation tests (non-NUL HeapSlice under ASan).
    {
        std::string s = "0.";
        s.append(1000000, '0');
        s += "1e1000000";
        HeapSlice hs(s);
        auto r64 = base::from_chars<base::f64>(hs.view());
        ASSERT_TRUE(r64.has_value());
        EXPECT_EQ(bits_of(*r64), bits_of(0.1));
        auto r32 = base::from_chars<base::f32>(hs.view());
        ASSERT_TRUE(r32.has_value());
        EXPECT_EQ(bits_of(*r32), bits_of(0.1f));
    }
    {
        std::string s = "-0.";
        s.append(1000000, '0');
        s += "1e1000000";
        auto r64 = base::from_chars<base::f64>(s);
        ASSERT_TRUE(r64.has_value());
        EXPECT_EQ(bits_of(*r64), bits_of(-0.1));
    }
    {
        std::string s = "1";
        s.append(1000000, '0');
        s += "e-1000001";
        auto r64 = base::from_chars<base::f64>(s);
        ASSERT_TRUE(r64.has_value());
        EXPECT_EQ(bits_of(*r64), bits_of(0.1));
    }
    {
        std::string s = "-0.";
        s.append(1000000, '0');
        s += "e1000000000";
        auto r64 = base::from_chars<base::f64>(s);
        ASSERT_TRUE(r64.has_value());
        EXPECT_EQ(bits_of(*r64), bits_of(-0.0));
    }
    {
        std::string s = "0.";
        s.append(1000000, '0');
        s += "1e1000000000";
        EXPECT_EQ(base::from_chars<base::f64>(s).error(), base::ParseNumError::Overflow);
        EXPECT_EQ(base::from_chars<base::f32>(s).error(), base::ParseNumError::Overflow);
    }
    {
        std::string s = "1";
        s.append(1000000, '0');
        s += "e-1000000000";
        EXPECT_EQ(base::from_chars<base::f64>(s).error(), base::ParseNumError::Underflow);
        EXPECT_EQ(base::from_chars<base::f32>(s).error(), base::ParseNumError::Underflow);
    }
}

TEST(CharconvFloatParseTest, Float32DoubleRoundingTraps) {
    // Inputs where converting string -> f64 -> static_cast<f32> produces the WRONG f32 (off by 1 ULP),
    // proving base::from_chars<f32> performs true direct single-rounded IEEE-754 binary32 conversion.
    const std::vector<std::string> traps = {
        // 1 + 2^-24 + 1e-40: f64 rounds to exact 1 + 2^-24 -> f32 tie-to-even gives 1.0f; true f32 is 1 + 2^-23!
        "1.0000000596046447753906250000000000000001",
        "-1.0000000596046447753906250000000000000001",
        // 1 + 3*2^-24 - 1e-40: f64 rounds to 1 + 3*2^-24 -> f32 tie-to-even rounds UP; true f32 rounds DOWN!
        "1.0000001788139343261718749999999999999999",
        "-1.0000001788139343261718749999999999999999",
        // Exact 2^-53 perturbation on f32 midpoints across exponents:
        exact_dyadic_decimal(((base::u64{1} << 24) + 1ULL) * (base::u64{1} << 29) + 1ULL, -53), // (1 + 2^-24) + 2^-53
        exact_dyadic_decimal(((base::u64{1} << 24) + 3ULL) * (base::u64{1} << 29) - 1ULL, -53), // (1 + 3*2^-24) - 2^-53
        exact_dyadic_decimal(((base::u64{1} << 24) + 1ULL) * (base::u64{1} << 29) + 1ULL, -20), // scaled normal
        exact_dyadic_decimal(((base::u64{1} << 24) + 3ULL) * (base::u64{1} << 29) - 1ULL, -20),
        exact_dyadic_decimal(((base::u64{1} << 24) + 1ULL) * (base::u64{1} << 29) + 1ULL, 30),
        exact_dyadic_decimal(((base::u64{1} << 24) + 3ULL) * (base::u64{1} << 29) - 1ULL, 30),
        // Subnormal f32 double-rounding traps: 3 * 2^-150 - 2^-179 (odd subnormal midpoint - epsilon)
        exact_dyadic_decimal(3ULL * (base::u64{1} << 53) - 1ULL, -203),
        // 5 * 2^-150 + 2^-179 (even subnormal midpoint + epsilon)
        exact_dyadic_decimal(5ULL * (base::u64{1} << 53) + 1ULL, -203),
        // FLT_MIN - 0.5*subnormal_ulp - tiny: f64 rounds to exact midpoint -> f32 rounds up to FLT_MIN; true f32 is max subnormal!
        exact_dyadic_decimal(((base::u64{1} << 24) - 1ULL) * (base::u64{1} << 30) - 1ULL, -180),
        // Tiny perturbation right at 2^-150 + 2^-203: f64 rounds to 2^-150 -> f32 tie-to-even gives 0.0f; true f32 is FLT_TRUE_MIN!
        exact_dyadic_decimal((base::u64{1} << 53) + 1ULL, -203),
    };

    for (const std::string &s : traps) {
        base::f64 d_std = 0.0;
        const auto fc64 = std::from_chars(s.data(), s.data() + s.size(), d_std);
        ASSERT_EQ(fc64.ec, std::errc{}) << s;

        base::f32 f_std = 0.0f;
        const auto fc32 = std::from_chars(s.data(), s.data() + s.size(), f_std);
        ASSERT_EQ(fc32.ec, std::errc{}) << s;

        // Verify this input genuinely triggers double-rounding error via f64 -> f32!
        const base::f32 double_rounded = static_cast<base::f32>(d_std);
        ASSERT_NE(bits_of(double_rounded), bits_of(f_std)) << "test input is not a real double-rounding trap: " << s;

        // Verify base::from_chars<f32> gets the TRUE single-rounded IEEE-754 binary32 result!
        HeapSlice hs(s);
        const auto got = base::from_chars<base::f32>(hs.view());
        ASSERT_TRUE(got.has_value()) << s;
        EXPECT_EQ(bits_of(*got), bits_of(f_std)) << "double-rounding trap failed for: " << s;
    }
}

TEST(CharconvFloatParseTest, RoundingModeIndependence) {
    const std::vector<std::string> inputs = {
        "0.1",
        "-0.1",
        "0.3",
        "3.14159265358979323846",
        "1.7976931348623157e+308",
        "2.2250738585072014e-308",
        "5e-324",
        "1e-323",
        "1e23",
        "1234567890123456789",
        "1.00000000000000011102230246251565404236316680908203125",
        "1.0000000000000001110223024625156540423631668090820312500001",
        "1.0000000596046447753906250000000000000001",
        "1.17549435e-38",
        "3.40282347e+38",
        "1.40129846e-45",
        decimal_mul_pow((base::u64{1} << 53) - 1ULL, 5, 1075) + "e-1075",
    };

    std::vector<base::u64> ref64;
    std::vector<base::u32> ref32;
    std::vector<bool> ok32;
    std::fesetround(FE_TONEAREST);
    for (const std::string &s : inputs) {
        double d = 0.0;
        ASSERT_EQ(std::from_chars(s.data(), s.data() + s.size(), d).ec, std::errc{}) << s;
        ref64.push_back(bits_of(d));

        float f = 0.0f;
        const auto r32 = std::from_chars(s.data(), s.data() + s.size(), f);
        ok32.push_back(r32.ec == std::errc{});
        ref32.push_back(bits_of(f));
    }

    const int modes[] = {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO};
    base::Defer restore_round([]() noexcept { std::fesetround(FE_TONEAREST); });

    for (int mode : modes) {
        ASSERT_EQ(std::fesetround(mode), 0);
        for (size_t i = 0; i < inputs.size(); ++i) {
            const auto g64 = base::from_chars<base::f64>(inputs[i]);
            ASSERT_TRUE(g64.has_value()) << "mode=" << mode << " input=" << inputs[i];
            EXPECT_EQ(bits_of(*g64), ref64[i]) << "mode=" << mode << " input=" << inputs[i];

            const auto g32 = base::from_chars<base::f32>(inputs[i]);
            if (ok32[i]) {
                ASSERT_TRUE(g32.has_value()) << "mode=" << mode << " input=" << inputs[i];
                EXPECT_EQ(bits_of(*g32), ref32[i]) << "mode=" << mode << " input=" << inputs[i];
            } else {
                EXPECT_FALSE(g32.has_value()) << "mode=" << mode << " input=" << inputs[i];
            }
        }
    }
}

TEST(CharconvFloatFormatAndRoundTripTest, SpecialValuesAndExactBuffers) {
    char buf[base::kMaxFloatChars];

    // f64 non-finite values.
    const base::f64 qnan64 = std::numeric_limits<base::f64>::quiet_NaN();
    const base::f64 neg_qnan64 = __builtin_bit_cast(base::f64, bits_of(qnan64) | (base::u64{1} << 63));
    const base::f64 snan64 = std::numeric_limits<base::f64>::signaling_NaN();
    const base::f64 inf64 = std::numeric_limits<base::f64>::infinity();
    const base::f64 ninf64 = -inf64;

    EXPECT_EQ(base::to_chars(base::Span<char>(buf), qnan64), base::StrView("nan"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), neg_qnan64), base::StrView("nan"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), snan64), base::StrView("nan"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), inf64), base::StrView("inf"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), ninf64), base::StrView("-inf"));

    // f32 non-finite values.
    const base::f32 qnan32 = std::numeric_limits<base::f32>::quiet_NaN();
    const base::f32 neg_qnan32 = __builtin_bit_cast(base::f32, bits_of(qnan32) | (base::u32{1} << 31));
    const base::f32 snan32 = std::numeric_limits<base::f32>::signaling_NaN();
    const base::f32 inf32 = std::numeric_limits<base::f32>::infinity();
    const base::f32 ninf32 = -inf32;

    EXPECT_EQ(base::to_chars(base::Span<char>(buf), qnan32), base::StrView("nan"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), neg_qnan32), base::StrView("nan"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), snan32), base::StrView("nan"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), inf32), base::StrView("inf"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), ninf32), base::StrView("-inf"));

    // append_chars non-finite + finite.
    base::StrBuf sb;
    base::append_chars(sb, qnan64);
    sb.push_back(',');
    base::append_chars(sb, inf64);
    sb.push_back(',');
    base::append_chars(sb, ninf64);
    sb.push_back(',');
    base::append_chars(sb, qnan32);
    sb.push_back(',');
    base::append_chars(sb, inf32);
    sb.push_back(',');
    base::append_chars(sb, ninf32);
    sb.push_back(',');
    base::append_chars(sb, -0.0);
    sb.push_back(',');
    base::append_chars(sb, -0.0f);
    EXPECT_EQ(sb.view(), "nan,inf,-inf,nan,inf,-inf,-0,-0");

    // Exact-size heap buffers (len succeeds, len-1 fails, 0/nullptr fails) under ASan.
    auto check_buf_sizes_f64 = [](base::f64 v, base::StrView expected) {
        EXPECT_FALSE(base::to_chars(base::Span<char>(), v).has_value());
        HeapSlice exact(expected.size());
        const auto got = base::to_chars(exact.span(), v);
        ASSERT_TRUE(got.has_value()) << std::string(expected.data(), expected.size());
        EXPECT_EQ(*got, expected);

        HeapSlice too_small(expected.size() - 1);
        EXPECT_FALSE(base::to_chars(too_small.span(), v).has_value());
    };
    auto check_buf_sizes_f32 = [](base::f32 v, base::StrView expected) {
        EXPECT_FALSE(base::to_chars(base::Span<char>(), v).has_value());
        HeapSlice exact(expected.size());
        const auto got = base::to_chars(exact.span(), v);
        ASSERT_TRUE(got.has_value()) << std::string(expected.data(), expected.size());
        EXPECT_EQ(*got, expected);

        HeapSlice too_small(expected.size() - 1);
        EXPECT_FALSE(base::to_chars(too_small.span(), v).has_value());
    };

    check_buf_sizes_f64(0.0, "0");
    check_buf_sizes_f64(-0.0, "-0");
    check_buf_sizes_f64(qnan64, "nan");
    check_buf_sizes_f64(inf64, "inf");
    check_buf_sizes_f64(ninf64, "-inf");
    check_buf_sizes_f64(1e-4, "0.0001");
    check_buf_sizes_f64(1e-5, "1e-05");
    check_buf_sizes_f64(999999.0, "999999");
    check_buf_sizes_f64(1e6, "1e+06");
    check_buf_sizes_f64(-DBL_MAX, "-1.7976931348623157e+308");
    check_buf_sizes_f64(std::numeric_limits<base::f64>::denorm_min(), "5e-324");

    check_buf_sizes_f32(0.0f, "0");
    check_buf_sizes_f32(-0.0f, "-0");
    check_buf_sizes_f32(qnan32, "nan");
    check_buf_sizes_f32(inf32, "inf");
    check_buf_sizes_f32(ninf32, "-inf");
    check_buf_sizes_f32(1e-4f, "0.0001");
    check_buf_sizes_f32(1e-5f, "1e-05");
    check_buf_sizes_f32(999999.0f, "999999");
    check_buf_sizes_f32(1e6f, "1e+06");
    check_buf_sizes_f32(-FLT_MAX, "-3.4028235e+38");
    check_buf_sizes_f32(std::numeric_limits<base::f32>::denorm_min(), "1e-45");
}

TEST(CharconvFloatFormatAndRoundTripTest, F64ParityAnd50kRandom) {
    char std_buf[64];
    char out_buf[base::kMaxFloatChars];

    auto verify_f64 = [&](base::f64 d) {
        const auto got = base::to_chars(base::Span<char>(out_buf), d);
        ASSERT_TRUE(got.has_value());

        const auto stc = std::to_chars(std_buf, std_buf + sizeof(std_buf), d, std::chars_format::general);
        ASSERT_EQ(stc.ec, std::errc{});
        const base::StrView expected(std_buf, static_cast<base::usize>(stc.ptr - std_buf));
        ASSERT_EQ(*got, expected) << "f64 bits=0x" << std::hex << bits_of(d) << " got=" << std::string(got->data(), got->size())
                                  << " expected=" << std::string(expected.data(), expected.size());

        const auto rt = base::from_chars<base::f64>(*got);
        ASSERT_TRUE(rt.has_value()) << std::string(got->data(), got->size());
        ASSERT_EQ(bits_of(*rt), bits_of(d)) << std::string(got->data(), got->size());
    };

    for (base::f64 d : {
             0.0,
             -0.0,
             1.0,
             -1.0,
             0.5,
             0.25,
             0.1 + 0.2,
             1e-5,
             std::nextafter(1e-4, 0.0),
             1e-4,
             std::nextafter(1e-4, 1.0),
             999999.0,
             999999.5,
             std::nextafter(1e6, 0.0),
             1e6,
             std::nextafter(1e6, 1e7),
             DBL_MIN,
             -DBL_MIN,
             DBL_MAX,
             -DBL_MAX,
             std::numeric_limits<base::f64>::denorm_min(),
             -std::numeric_limits<base::f64>::denorm_min(),
         }) {
        verify_f64(d);
    }

    // All powers of 10 (-323..308) +/- 1 ULP, both signs.
    for (int exp = -323; exp <= 308; ++exp) {
        const std::string s = "1e" + std::to_string(exp);
        double p10 = 0.0;
        ASSERT_EQ(std::from_chars(s.data(), s.data() + s.size(), p10).ec, std::errc{});
        const base::u64 base_b = bits_of(p10);
        for (int delta = -1; delta <= 1; ++delta) {
            const base::i64 b = static_cast<base::i64>(base_b) + delta;
            if (b < 0 || static_cast<base::u64>(b) >= (base::u64{0x7FFu} << 52)) continue;
            verify_f64(__builtin_bit_cast(base::f64, static_cast<base::u64>(b)));
            verify_f64(__builtin_bit_cast(base::f64, static_cast<base::u64>(b) | (base::u64{1} << 63)));
        }
    }

    // All powers of 2 +/- 2 ULPs, plus subnormal edges.
    for (base::u64 e = 0; e < 0x7FFu; ++e) {
        const base::u64 base_b = e << 52;
        for (int delta = -2; delta <= 2; ++delta) {
            const base::i64 b = static_cast<base::i64>(base_b) + delta;
            if (b < 0 || static_cast<base::u64>(b) >= (base::u64{0x7FFu} << 52)) continue;
            verify_f64(__builtin_bit_cast(base::f64, static_cast<base::u64>(b)));
            verify_f64(__builtin_bit_cast(base::f64, static_cast<base::u64>(b) | (base::u64{1} << 63)));
        }
    }
    for (base::u64 sub = 1; sub <= 128; ++sub) {
        verify_f64(__builtin_bit_cast(base::f64, sub));
        verify_f64(__builtin_bit_cast(base::f64, sub | (base::u64{1} << 63)));
        verify_f64(__builtin_bit_cast(base::f64, (base::u64{1} << 52) - sub));
    }

    // 50,000 deterministic random finite f64 round-trips & to_chars parity.
    base::u64 rng = 0x123456789ABCDEF0ULL;
    for (int i = 0; i < 50000; ++i) {
        base::u64 bits = splitmix64(rng);
        if (((bits >> 52) & 0x7FFULL) == 0x7FFULL) {
            bits ^= (base::u64{1} << 52);
        }
        verify_f64(__builtin_bit_cast(base::f64, bits));
    }
}

TEST(CharconvFloatFormatAndRoundTripTest, F32ParityAnd50kRandom) {
    char std_buf[64];
    char out_buf[base::kMaxFloatChars];

    auto verify_f32 = [&](base::f32 f) {
        const auto got = base::to_chars(base::Span<char>(out_buf), f);
        ASSERT_TRUE(got.has_value());

        const auto stc = std::to_chars(std_buf, std_buf + sizeof(std_buf), f, std::chars_format::general);
        ASSERT_EQ(stc.ec, std::errc{});
        const base::StrView expected(std_buf, static_cast<base::usize>(stc.ptr - std_buf));
        ASSERT_EQ(*got, expected) << "f32 bits=0x" << std::hex << bits_of(f) << " got=" << std::string(got->data(), got->size())
                                  << " expected=" << std::string(expected.data(), expected.size());

        const auto rt = base::from_chars<base::f32>(*got);
        ASSERT_TRUE(rt.has_value()) << std::string(got->data(), got->size());
        ASSERT_EQ(bits_of(*rt), bits_of(f)) << std::string(got->data(), got->size());
    };

    for (base::f32 f : {
             0.0f,
             -0.0f,
             1.0f,
             -1.0f,
             0.5f,
             0.25f,
             0.1f + 0.2f,
             1e-5f,
             std::nextafter(1e-4f, 0.0f),
             1e-4f,
             std::nextafter(1e-4f, 1.0f),
             999999.0f,
             999999.5f,
             std::nextafter(1e6f, 0.0f),
             1e6f,
             std::nextafter(1e6f, 1e7f),
             FLT_MIN,
             -FLT_MIN,
             FLT_MAX,
             -FLT_MAX,
             std::numeric_limits<base::f32>::denorm_min(),
             -std::numeric_limits<base::f32>::denorm_min(),
         }) {
        verify_f32(f);
    }

    // All powers of 10 (-45..38) +/- 2 ULPs, both signs.
    for (int exp = -45; exp <= 38; ++exp) {
        const std::string s = "1e" + std::to_string(exp);
        float p10 = 0.0f;
        ASSERT_EQ(std::from_chars(s.data(), s.data() + s.size(), p10).ec, std::errc{});
        const base::u32 base_b = bits_of(p10);
        for (int delta = -2; delta <= 2; ++delta) {
            const base::i64 b = static_cast<base::i64>(base_b) + delta;
            if (b < 0 || static_cast<base::u64>(b) >= (base::u64{0xFFu} << 23)) continue;
            verify_f32(__builtin_bit_cast(base::f32, static_cast<base::u32>(b)));
            verify_f32(__builtin_bit_cast(base::f32, static_cast<base::u32>(b) | (base::u32{1} << 31)));
        }
    }

    // All powers of 2 (0..254) +/- 4 ULPs, plus subnormal edges.
    for (base::u32 e = 0; e < 0xFFu; ++e) {
        const base::u32 base_b = e << 23;
        for (int delta = -4; delta <= 4; ++delta) {
            const base::i64 b = static_cast<base::i64>(base_b) + delta;
            if (b < 0 || static_cast<base::u64>(b) >= (base::u64{0xFFu} << 23)) continue;
            verify_f32(__builtin_bit_cast(base::f32, static_cast<base::u32>(b)));
            verify_f32(__builtin_bit_cast(base::f32, static_cast<base::u32>(b) | (base::u32{1} << 31)));
        }
    }
    for (base::u32 sub = 1; sub <= 256; ++sub) {
        verify_f32(__builtin_bit_cast(base::f32, sub));
        verify_f32(__builtin_bit_cast(base::f32, sub | (base::u32{1} << 31)));
        verify_f32(__builtin_bit_cast(base::f32, (base::u32{1} << 23) - sub));
    }

    // 50,000 deterministic random finite f32 round-trips & to_chars parity.
    base::u64 rng = 0xFEDCBA9876543210ULL;
    for (int i = 0; i < 50000; ++i) {
        base::u32 bits = static_cast<base::u32>(splitmix64(rng));
        if (((bits >> 23) & 0xFFu) == 0xFFu) {
            bits ^= (base::u32{1} << 23);
        }
        verify_f32(__builtin_bit_cast(base::f32, bits));
    }
}

TEST(CharconvFloatParseTest, RandomDecimalStrings50kParity) {
    base::u64 rng = 0xCAFEBABE13572468ULL;
    for (int i = 0; i < 50000; ++i) {
        const base::u64 r1 = splitmix64(rng);
        const base::u64 r2 = splitmix64(rng);
        const bool neg = (r1 & 1ULL) != 0;
        const int num_digits = 1 + static_cast<int>((r1 >> 1) % 24ULL);
        const int dot_pos = static_cast<int>((r1 >> 8) % static_cast<base::u64>(num_digits + 1));

        std::string s;
        if (neg) s.push_back('-');
        base::u64 dsrc = r2;
        for (int j = 0; j < num_digits; ++j) {
            if (j == dot_pos) s.push_back('.');
            if (j == 12) dsrc = splitmix64(rng);
            s.push_back(static_cast<char>('0' + (dsrc % 10ULL)));
            dsrc /= 10ULL;
        }
        if ((r1 & 2ULL) != 0) {
            // Half in f32 range, half in f64 range.
            const int exp_span = (i & 1) ? 90 : 650;
            const int exp_val = static_cast<int>((splitmix64(rng) % static_cast<base::u64>(exp_span))) - (exp_span / 2);
            s.push_back((r1 & 4ULL) ? 'E' : 'e');
            if (exp_val >= 0 && (r1 & 8ULL) != 0) s.push_back('+');
            s += std::to_string(exp_val);
        }
        check_parse_matches_std<base::f64>(s);
        check_parse_matches_std<base::f32>(s);
    }
}

TEST(CharconvApiTest, CvQualifiedTypeArgumentsReturnUnqualified) {
    auto a = base::from_chars<const base::i32>("42");
    static_assert(base::SameAs<decltype(a), base::Expected<base::i32, base::ParseNumError>>);
    ASSERT_TRUE(a.has_value());
    EXPECT_EQ(*a, 42);

    auto b = base::from_chars<volatile base::u16>("65535");
    static_assert(base::SameAs<decltype(b), base::Expected<base::u16, base::ParseNumError>>);
    ASSERT_TRUE(b.has_value());
    EXPECT_EQ(*b, 65535u);

    auto c = base::from_chars_prefix<const base::f32>("1.5px");
    static_assert(base::SameAs<decltype(c), base::Expected<base::Parsed<base::f32>, base::ParseNumError>>);
    ASSERT_TRUE(c.has_value());
    EXPECT_EQ(c->value, 1.5f);
    EXPECT_EQ(c->rest, "px");

    auto d = base::from_chars_prefix<volatile base::f64>("-2.25!");
    static_assert(base::SameAs<decltype(d), base::Expected<base::Parsed<base::f64>, base::ParseNumError>>);
    ASSERT_TRUE(d.has_value());
    EXPECT_EQ(d->value, -2.25);
    EXPECT_EQ(d->rest, "!");
}

// --- Formatted float (Fixed / Scientific / General + precision) differential tests ---

std::chars_format to_std_fmt(base::FloatFormat fmt) noexcept {
    switch (fmt) {
        case base::FloatFormat::Fixed: return std::chars_format::fixed;
        case base::FloatFormat::Scientific: return std::chars_format::scientific;
        case base::FloatFormat::General: return std::chars_format::general;
    }
    return std::chars_format::general;
}

template <class Float>
void check_formatted_matches_std(Float val, base::FloatFormat fmt, int prec, bool check_asan_bounds = false) {
    char std_buf[2048];
    char out_buf[2048];
    const auto stc = std::to_chars(std_buf, std_buf + sizeof(std_buf), val, to_std_fmt(fmt), prec);
    ASSERT_EQ(stc.ec, std::errc{}) << "std::to_chars failed, prec=" << prec;
    const base::StrView expected(std_buf, static_cast<base::usize>(stc.ptr - std_buf));

    const auto got = base::to_chars(base::Span<char>(out_buf), val, fmt, prec);
    ASSERT_TRUE(got.has_value()) << "prec=" << prec << " fmt=" << static_cast<int>(fmt);
    ASSERT_EQ(*got, expected) << "bits=0x" << std::hex << bits_of(val) << std::dec << " fmt=" << static_cast<int>(fmt) << " prec=" << prec
                              << " got=" << std::string(got->data(), got->size())
                              << " expected=" << std::string(expected.data(), expected.size());

    if (check_asan_bounds) {
        HeapSlice exact(expected.size());
        const auto eg = base::to_chars(exact.span(), val, fmt, prec);
        ASSERT_TRUE(eg.has_value());
        EXPECT_EQ(*eg, expected);

        HeapSlice too_small(expected.size() - 1);
        EXPECT_FALSE(base::to_chars(too_small.span(), val, fmt, prec).has_value());

        base::StrBuf sb;
        base::append_chars(sb, val, fmt, prec);
        EXPECT_EQ(sb.view(), expected);
    }
}

TEST(CharconvFloatFormattedTest, SpecialValuesNegativePrecisionAndAsanBounds) {
    char buf[64];
    const base::FloatFormat fmts[] = {base::FloatFormat::General, base::FloatFormat::Fixed, base::FloatFormat::Scientific};

    const base::f64 qnan64 = std::numeric_limits<base::f64>::quiet_NaN();
    const base::f64 neg_qnan64 = __builtin_bit_cast(base::f64, bits_of(qnan64) | (base::u64{1} << 63));
    const base::f64 inf64 = std::numeric_limits<base::f64>::infinity();
    const base::f64 ninf64 = -inf64;

    const base::f32 qnan32 = std::numeric_limits<base::f32>::quiet_NaN();
    const base::f32 inf32 = std::numeric_limits<base::f32>::infinity();
    const base::f32 ninf32 = -inf32;

    for (base::FloatFormat fmt : fmts) {
        // Negative precision returns nullopt cleanly.
        EXPECT_FALSE(base::to_chars(base::Span<char>(buf), 1.5, fmt, -1).has_value());
        EXPECT_FALSE(base::to_chars(base::Span<char>(buf), 1.5f, fmt, -10).has_value());
        EXPECT_FALSE(base::to_chars(base::Span<char>(), 0.0, fmt, 0).has_value());

        for (int prec : {0, 1, 6}) {
            EXPECT_EQ(base::to_chars(base::Span<char>(buf), qnan64, fmt, prec), base::StrView("nan"));
            EXPECT_EQ(base::to_chars(base::Span<char>(buf), neg_qnan64, fmt, prec), base::StrView("nan"));
            EXPECT_EQ(base::to_chars(base::Span<char>(buf), inf64, fmt, prec), base::StrView("inf"));
            EXPECT_EQ(base::to_chars(base::Span<char>(buf), ninf64, fmt, prec), base::StrView("-inf"));
            EXPECT_EQ(base::to_chars(base::Span<char>(buf), qnan32, fmt, prec), base::StrView("nan"));
            EXPECT_EQ(base::to_chars(base::Span<char>(buf), inf32, fmt, prec), base::StrView("inf"));
            EXPECT_EQ(base::to_chars(base::Span<char>(buf), ninf32, fmt, prec), base::StrView("-inf"));

            base::StrBuf sb;
            base::append_chars(sb, qnan64, fmt, prec);
            sb.push_back(',');
            base::append_chars(sb, inf64, fmt, prec);
            sb.push_back(',');
            base::append_chars(sb, ninf64, fmt, prec);
            EXPECT_EQ(sb.view(), "nan,inf,-inf");
        }

        // Exact buffer sizing on zeros (positive and negative) across precisions 0..20.
        for (int prec = 0; prec <= 20; ++prec) {
            check_formatted_matches_std<base::f64>(0.0, fmt, prec, prec <= 4);
            check_formatted_matches_std<base::f64>(-0.0, fmt, prec, prec <= 4);
            check_formatted_matches_std<base::f32>(0.0f, fmt, prec, prec <= 4);
            check_formatted_matches_std<base::f32>(-0.0f, fmt, prec, prec <= 4);
        }
    }
}

TEST(CharconvFloatFormattedTest, HalfToEvenTiesExtremesAndHighPrecision) {
    char buf[64];
    // Independent hand-computed round-half-to-even assertions.
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 0.5, base::FloatFormat::Fixed, 0), base::StrView("0"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 1.5, base::FloatFormat::Fixed, 0), base::StrView("2"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 2.5, base::FloatFormat::Fixed, 0), base::StrView("2"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 3.5, base::FloatFormat::Fixed, 0), base::StrView("4"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), -0.5, base::FloatFormat::Fixed, 0), base::StrView("-0"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), -1.5, base::FloatFormat::Fixed, 0), base::StrView("-2"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), -2.5, base::FloatFormat::Fixed, 0), base::StrView("-2"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 0.125, base::FloatFormat::Fixed, 2), base::StrView("0.12"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 0.375, base::FloatFormat::Fixed, 2), base::StrView("0.38"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 0.625, base::FloatFormat::Fixed, 2), base::StrView("0.62"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 0.875, base::FloatFormat::Fixed, 2), base::StrView("0.88"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 0.25, base::FloatFormat::Fixed, 1), base::StrView("0.2"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 0.75, base::FloatFormat::Fixed, 1), base::StrView("0.8"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 1.25, base::FloatFormat::Fixed, 1), base::StrView("1.2"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 1.75, base::FloatFormat::Fixed, 1), base::StrView("1.8"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 1.5, base::FloatFormat::Scientific, 0), base::StrView("2e+00"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 2.5, base::FloatFormat::Scientific, 0), base::StrView("2e+00"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 9.5, base::FloatFormat::Scientific, 0), base::StrView("1e+01"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 0.0001, base::FloatFormat::General, 4), base::StrView("0.0001"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 0.000099999, base::FloatFormat::General, 4), base::StrView("0.0001"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 0.00009, base::FloatFormat::General, 4), base::StrView("9e-05"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 9999.0, base::FloatFormat::General, 4), base::StrView("9999"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 9999.9, base::FloatFormat::General, 4), base::StrView("1e+04"));
    EXPECT_EQ(base::to_chars(base::Span<char>(buf), 10000.0, base::FloatFormat::General, 4), base::StrView("1e+04"));

    const base::f64 interesting_f64[] = {
        0.0,
        -0.0,
        0.5,
        1.5,
        2.5,
        3.5,
        -2.5,
        0.125,
        0.25,
        0.375,
        0.625,
        0.75,
        0.0625,
        0.1875,
        0.03125,
        0.00390625,
        1.005,
        1.25,
        9.995,
        99.95,
        999.95,
        9999.95,
        0.0000999999,
        0.0001,
        0.00009,
        1e-4,
        1e-5,
        1e6,
        999999.5,
        0.1,
        0.3,
        1.0 / 3.0,
        3.141592653589793,
        std::nextafter(1.0, 2.0),
        std::nextafter(1.0, 0.0),
        DBL_MIN,
        -DBL_MIN,
        std::nextafter(DBL_MIN, 0.0),
        DBL_MAX,
        -DBL_MAX,
        std::numeric_limits<base::f64>::denorm_min(),
        -std::numeric_limits<base::f64>::denorm_min(),
        __builtin_bit_cast(base::f64, (base::u64{1} << 52) - 1ULL),
    };

    const base::FloatFormat fmts[] = {base::FloatFormat::Fixed, base::FloatFormat::Scientific, base::FloatFormat::General};
    for (base::f64 v : interesting_f64) {
        for (base::FloatFormat fmt : fmts) {
            for (int prec = 0; prec <= 20; ++prec) {
                const bool check_bounds = (prec == 0 || prec == 2 || prec == 6 || prec == 20);
                check_formatted_matches_std<base::f64>(v, fmt, prec, check_bounds);
            }
        }
    }

    // High-precision checks (beyond 128-bit fast path into exact base-10^9 BigDec).
    for (base::f64 v : {0.1, 1.0 / 3.0, -9.995, DBL_MIN, DBL_MAX, std::numeric_limits<base::f64>::denorm_min()}) {
        for (base::FloatFormat fmt : fmts) {
            for (int prec : {25, 40, 80, 350}) {
                check_formatted_matches_std<base::f64>(v, fmt, prec, prec == 80);
            }
        }
    }

    // f32 ties and extremes across prec = 0..20.
    const base::f32 interesting_f32[] = {
        0.0f,
        -0.0f,
        0.5f,
        1.5f,
        2.5f,
        0.125f,
        0.25f,
        1.005f,
        1.25f,
        9.995f,
        99.95f,
        1e-4f,
        1e-5f,
        1e6f,
        FLT_MIN,
        -FLT_MIN,
        FLT_MAX,
        -FLT_MAX,
        std::numeric_limits<base::f32>::denorm_min(),
        -std::numeric_limits<base::f32>::denorm_min(),
    };
    for (base::f32 v : interesting_f32) {
        for (base::FloatFormat fmt : fmts) {
            for (int prec = 0; prec <= 20; ++prec) {
                check_formatted_matches_std<base::f32>(v, fmt, prec, prec == 0 || prec == 6);
            }
        }
    }
}

TEST(CharconvFloatFormattedTest, RandomF64AndF32DifferentialParity) {
    const base::FloatFormat fmts[] = {base::FloatFormat::Fixed, base::FloatFormat::Scientific, base::FloatFormat::General};

    // Powers of 10 across [-323, +308] +/- 1 ULP.
    for (int exp = -323; exp <= 308; ++exp) {
        const std::string s = "1e" + std::to_string(exp);
        double p10 = 0.0;
        ASSERT_EQ(std::from_chars(s.data(), s.data() + s.size(), p10).ec, std::errc{});
        const base::u64 base_b = bits_of(p10);
        const int prec = (exp < 0 ? -exp : exp) % 21;
        for (int delta = -1; delta <= 1; ++delta) {
            const base::i64 b = static_cast<base::i64>(base_b) + delta;
            if (b < 0 || static_cast<base::u64>(b) >= (base::u64{0x7FFu} << 52)) continue;
            const base::f64 v = __builtin_bit_cast(base::f64, static_cast<base::u64>(b));
            for (base::FloatFormat fmt : fmts) {
                check_formatted_matches_std<base::f64>(v, fmt, prec);
            }
        }
    }

    // 5,000 deterministic pseudo-random finite f64 across the full exponent range [-324, +308]
    // (half full-range random bit patterns, half focused around [-30, +30] binary exponents to heavily stress 128-bit fast path).
    base::u64 rng = 0x55AA12349876FEDCULL;
    for (int i = 0; i < 5000; ++i) {
        base::u64 bits = splitmix64(rng);
        if ((i & 1) == 0) {
            if (((bits >> 52) & 0x7FFULL) == 0x7FFULL) {
                bits ^= (base::u64{1} << 52);
            }
        } else {
            const base::u64 sign = bits & (base::u64{1} << 63);
            const base::u64 exp = static_cast<base::u64>(1023 - 30 + static_cast<int>((bits >> 52) % 61ULL));
            const base::u64 mant = bits & ((base::u64{1} << 52) - 1ULL);
            bits = sign | (exp << 52) | mant;
        }
        const base::f64 v = __builtin_bit_cast(base::f64, bits);
        const int prec = static_cast<int>(splitmix64(rng) % 21ULL);
        for (base::FloatFormat fmt : fmts) {
            check_formatted_matches_std<base::f64>(v, fmt, prec);
        }
    }

    // 2,000 deterministic pseudo-random finite f32 across [-45, +38].
    for (int i = 0; i < 2000; ++i) {
        base::u32 bits = static_cast<base::u32>(splitmix64(rng));
        if (((bits >> 23) & 0xFFu) == 0xFFu) {
            bits ^= (base::u32{1} << 23);
        }
        const base::f32 v = __builtin_bit_cast(base::f32, bits);
        const int prec = static_cast<int>(splitmix64(rng) % 16ULL);
        for (base::FloatFormat fmt : fmts) {
            check_formatted_matches_std<base::f32>(v, fmt, prec);
        }
    }
}

} // namespace
