#include <array>
#include <string>
#include <string_view>
#include <vector>

#include <base/array.h>
#include <base/span.h>
#include <base/str_view.h>
#include <gtest/gtest.h>

namespace {

static_assert(base::is_trivially_copyable_v<base::StrView>);
static_assert(sizeof(base::StrView) == 2 * sizeof(void *));
static_assert(base::is_trivially_copyable_v<base::Span<int>>);
static_assert(sizeof(base::Span<int>) == 2 * sizeof(void *));
static_assert(base::is_trivially_copyable_v<base::Span<int, 4>>);
static_assert(sizeof(base::Span<int, 4>) == sizeof(void *));
static_assert(base::is_trivially_copyable_v<base::Span<int, 0>>);
static_assert(sizeof(base::Span<int, 0>) == sizeof(void *));
static_assert(base::is_trivially_copyable_v<base::Array<int, 4>>);

template <class T>
concept HasNpos = requires { T::npos; };

static_assert(!HasNpos<base::StrView>);

struct BaseItem {
    int a;
};

struct DerivedItem : BaseItem {
    int b;
};

static_assert(base::is_convertible_v<base::Span<int>, base::Span<const int>>);
static_assert(!base::is_convertible_v<base::Span<const int>, base::Span<int>>);
static_assert(!base::is_convertible_v<base::Span<DerivedItem>, base::Span<BaseItem>>);
static_assert(!base::is_constructible_v<base::StrView, base::nullptr_t>);

template <class S>
concept HasFront = requires(const S &s) { s.front(); };

template <class S>
concept HasBack = requires(const S &s) { s.back(); };

static_assert(!HasFront<base::Span<int, 0>>);
static_assert(!HasBack<base::Span<int, 0>>);
static_assert(HasFront<base::Span<int, 1>>);
static_assert(HasBack<base::Span<int, 1>>);
static_assert(HasFront<base::Span<int>>);
static_assert(HasBack<base::Span<int>>);

// Official FNV-1a 64-bit reference vectors.
static_assert(base::fnv1a_64("") == 0xcbf29ce484222325ULL);
static_assert(base::fnv1a_64("a") == 0xaf63dc4c8601ec8cULL);
static_assert(base::fnv1a_64("foobar") == 0x85944171f73967e8ULL);

constexpr bool constexpr_str_view_checks() {
    base::StrView sv = "hello, engrave world!";
    if (sv.size() != 21 || sv.empty()) return false;
    if (sv.front() != 'h' || sv.back() != '!' || sv[7] != 'e') return false;
    if (!sv.starts_with("hello") || !sv.starts_with('h')) return false;
    if (!sv.ends_with("world!") || !sv.ends_with('!')) return false;
    if (!sv.contains("engrave") || !sv.contains(',')) return false;
    static_assert(base::SameAs<decltype(sv.find("engrave")), base::Optional<base::usize>>);
    static_assert(base::SameAs<decltype(sv.rfind('l')), base::Optional<base::usize>>);
    static_assert(base::SameAs<decltype(sv.find_first_of(",!")), base::Optional<base::usize>>);
    static_assert(base::SameAs<decltype(sv.find_last_of(",!")), base::Optional<base::usize>>);
    static_assert(base::SameAs<decltype(sv.find_first_not_of('h')), base::Optional<base::usize>>);
    static_assert(base::SameAs<decltype(sv.find_last_not_of('!')), base::Optional<base::usize>>);

    if (sv.find("engrave") != base::usize(7)) return false;
    if (sv.find("missing").has_value()) return false;
    if (sv.rfind('l') != base::usize(18)) return false;
    if (sv.rfind('l', 10) != base::usize(3)) return false;
    if (sv.rfind("engrave", 6).has_value()) return false;
    if (sv.rfind("engrave", 7) != base::usize(7)) return false;
    if (sv.find_first_of(",!") != base::usize(5)) return false;
    if (sv.find_last_of(",!") != base::usize(20)) return false;
    if (sv.find_last_of(",!", 10) != base::usize(5)) return false;
    if (sv.find_first_not_of("helo") != base::usize(5)) return false;
    if (sv.find_last_not_of("!") != base::usize(19)) return false;
    if (sv.substr(7, 7) != "engrave") return false;
    if (sv.substr(7) != "engrave world!") return false;
    if (sv.substr(7, 999) != "engrave world!") return false;
    if (sv.substr(sv.size()) != "") return false;
    if (sv.slice(0, 5) != "hello") return false;
    if (sv.slice(7, 14) != "engrave") return false;
    if (sv.slice(5, 5) != "") return false;
    if (sv.slice(0, sv.size()) != sv) return false;

    base::StrView trimmed = sv;
    trimmed.remove_prefix(7);
    trimmed.remove_suffix(7);
    if (trimmed != "engrave") return false;

    if (sv.get(0) != 'h' || sv.get(20) != '!' || sv.get(21).has_value()) return false;
    if (sv.strip_prefix("hello, ") != base::StrView("engrave world!")) return false;
    if (sv.strip_prefix("nope").has_value()) return false;
    if (sv.strip_prefix('h') != base::StrView("ello, engrave world!")) return false;
    if (sv.strip_suffix(" world!") != base::StrView("hello, engrave")) return false;
    if (sv.strip_suffix("nope").has_value()) return false;
    if (sv.strip_suffix('!') != base::StrView("hello, engrave world")) return false;

    base::StrView ws = " \t\r\n hello world \v\f ";
    if (ws.trim_start() != "hello world \v\f ") return false;
    if (ws.trim_end() != " \t\r\n hello world") return false;
    if (ws.trim() != "hello world") return false;
    if (base::StrView("   ").trim() != "") return false;
    if (base::StrView("--abc--").trim("-") != "abc") return false;

    auto sp1 = base::StrView("a:b:c").split_once(':');
    if (!sp1 || sp1->first != "a" || sp1->second != "b:c") return false;
    auto sp2 = base::StrView("a::b::c").split_once("::");
    if (!sp2 || sp2->first != "a" || sp2->second != "b::c") return false;
    if (base::StrView("abc").split_once(':').has_value()) return false;

    auto rsp1 = base::StrView("a:b:c").rsplit_once(':');
    if (!rsp1 || rsp1->first != "a:b" || rsp1->second != "c") return false;
    auto rsp2 = base::StrView("a::b::c").rsplit_once("::");
    if (!rsp2 || rsp2->first != "a::b" || rsp2->second != "c") return false;
    if (base::StrView("abc").rsplit_once(':').has_value()) return false;

    base::StrView s1 = "alpha";
    base::StrView s2 = "beta";
    base::swap(s1, s2);
    return s1 == "beta" && s2 == "alpha";
}

static_assert(constexpr_str_view_checks());

constexpr int constexpr_array_span_checks() {
    base::Array a{10, 20, 30, 40};
    base::Span s(a);
    static_assert(decltype(s)::extent == 4);
    const base::Array ca{1, 2, 3};
    base::Span cs(ca);
    static_assert(decltype(cs)::extent == 3);
    if (cs[2] != 3) return -8;

    base::Span<int, 4> from_ptr(a.data(), 4);
    base::Span<int, 4> from_it(a.data(), a.data() + 4);
    base::Span<int, 4> from_rng(a);
    base::Span<int> dyn = s;
    base::Span<int, 4> from_dyn(dyn);
    auto mid = dyn.subspan(1, 2);
    auto tail = dyn.subspan(2);
    auto ftail = from_rng.subspan(2);
    if (tail.size() != 2 || tail[0] != 30 || ftail.size() != 2 || ftail[1] != 40) return -9;
    int sum = 0;
    for (int x : mid) sum += x;
    if (from_ptr[0] != 10 || from_it.back() != 40 || from_rng.front() != 10 || from_dyn.first(2)[1] != 20) return -1;
    if (dyn.first<2>()[1] != 20 || dyn.last<2>()[0] != 30 || dyn.subspan<1, 2>()[1] != 30) return -2;
    if (!a.get(2).has_value() || *a.get(2) != 30 || a.get(4).has_value()) return -3;
    if (!dyn.get(1).has_value() || *dyn.get(1) != 20 || dyn.get(4).has_value()) return -10;
    if (!from_rng.get(3).has_value() || *from_rng.get(3) != 40 || from_rng.get(4).has_value()) return -11;
    if (a.as_span().size() != 4 || a.as_span()[1] != 20) return -4;

    base::Array<int, 0> zero_arr{};
    if (zero_arr.get(0).has_value() || !zero_arr.as_span().empty() || zero_arr.as_span().get(0).has_value()) return -5;

    base::Span<int> d1 = dyn.first(2);
    base::Span<int> d2 = dyn.last(2);
    base::swap(d1, d2);
    if (d1[0] != 30 || d2[0] != 10) return -6;

    base::Span<int, 2> f1 = dyn.first<2>();
    base::Span<int, 2> f2 = dyn.last<2>();
    base::swap(f1, f2);
    if (f1[0] != 30 || f2[0] != 10) return -7;
    return sum + a[0] + a[3];
}

static_assert(constexpr_array_span_checks() == 100);

TEST(StrViewTest, EdgeCasesAndUnsignedCompare) {
    base::StrView empty;
    EXPECT_TRUE(empty.empty());
    EXPECT_EQ(empty.size(), 0u);
    EXPECT_EQ(empty.find(""), 0u);
    EXPECT_EQ(empty.find("", 1), base::nullopt);
    EXPECT_EQ(empty.find("a"), base::nullopt);
    EXPECT_EQ(empty.rfind(""), 0u);
    EXPECT_EQ(empty.rfind("a"), base::nullopt);
    EXPECT_EQ(empty.rfind('a'), base::nullopt);
    EXPECT_EQ(empty.rfind('a', 0), base::nullopt);
    EXPECT_EQ(empty.find_first_of("abc"), base::nullopt);
    EXPECT_EQ(empty.find_last_of("abc"), base::nullopt);
    EXPECT_EQ(empty.find_first_not_of("abc"), base::nullopt);
    EXPECT_EQ(empty.find_last_not_of("abc"), base::nullopt);
    EXPECT_EQ(empty.slice(0, 0), "");

    // Embedded NUL bytes preserved when constructed with explicit length.
    const char raw[5] = {'a', '\0', 'b', '\0', 'c'};
    base::StrView with_nul(raw, 5);
    EXPECT_EQ(with_nul.size(), 5u);
    EXPECT_EQ(with_nul.find('b'), 2u);
    EXPECT_EQ(with_nul.rfind('c'), 4u);
    EXPECT_EQ(with_nul.rfind('\0'), 3u);
    EXPECT_EQ(with_nul.rfind('\0', 2), 1u);
    EXPECT_EQ(with_nul.slice(2, 5).size(), 3u);
    EXPECT_NE(with_nul, base::StrView("a"));

    // Unsigned byte comparison: 0xFF must sort after 0x01 regardless of signed char.
    const char lo[1] = {'\x01'};
    const char hi[1] = {'\xff'};
    EXPECT_LT(base::StrView(lo, 1), base::StrView(hi, 1));
    EXPECT_GT(base::StrView(hi, 1), base::StrView(lo, 1));

    // find_first_not_of / find_last_not_of
    base::StrView padded = "   abc  ";
    EXPECT_EQ(padded.find_first_not_of(' '), 3u);
    EXPECT_EQ(padded.find_last_not_of(' '), 5u);
    EXPECT_EQ(padded.find_last_not_of(' ', 4), 4u);
    EXPECT_EQ(padded.find_first_not_of(" a"), 4u);
    EXPECT_EQ(padded.find_last_not_of(" c"), 4u);
    EXPECT_EQ(padded.find_last_not_of(" c", 3), 3u);
    EXPECT_EQ(base::StrView("   ").find_first_not_of(' '), base::nullopt);
    EXPECT_EQ(base::StrView("   ").find_last_not_of(' '), base::nullopt);

    // as_bytes returns exact raw bytes.
    base::StrView bytes_sv("AB\xff", 3);
    auto b = bytes_sv.as_bytes();
    ASSERT_EQ(b.size(), 3u);
    EXPECT_EQ(b[0], static_cast<base::u8>('A'));
    EXPECT_EQ(b[1], static_cast<base::u8>('B'));
    EXPECT_EQ(b[2], static_cast<base::u8>(0xff));
}

TEST(StrViewTest, ZeroHeaderStdInterop) {
    std::string s = "zero-std interop";
    std::string_view sv_std = s;

    base::StrView from_str = s;
    base::StrView from_sv = sv_std;
    EXPECT_EQ(from_str, from_sv);
    EXPECT_EQ(from_str, "zero-std interop");
    EXPECT_EQ("zero-std interop", from_str);
    EXPECT_TRUE(from_str.starts_with(std::string_view("zero")));
    EXPECT_TRUE(from_str.ends_with(std::string("interop")));

    std::vector<char> buf = {'m', 'u', 's', 'i', 'c'};
    base::StrView from_vec = buf;
    EXPECT_EQ(from_vec, "music");

    // Non-owning view temporaries must construct StrView and Span without triggering -Wdangling.
    auto get_std_sv = []() noexcept -> std::string_view { return "non-owning-sv"; };
    base::StrView from_temp_sv = get_std_sv();
    EXPECT_EQ(from_temp_sv, "non-owning-sv");

    auto get_str_view = []() noexcept -> base::StrView { return "view-to-span"; };
    base::Span<const char> span_from_temp_sv = get_str_view();
    EXPECT_EQ(span_from_temp_sv.size(), 12u);
    ASSERT_TRUE(span_from_temp_sv.get(0).has_value());
    EXPECT_EQ(*span_from_temp_sv.get(0), 'v');
    EXPECT_FALSE(span_from_temp_sv.get(12).has_value());
}

TEST(SpanTest, DynamicFixedBytesAndStdInterop) {
    std::vector<int> vec = {1, 2, 3, 4, 5};
    base::Span<int> dyn = vec;
    EXPECT_EQ(dyn.size(), 5u);
    EXPECT_EQ(dyn.size_bytes(), 5u * sizeof(int));
    EXPECT_EQ(dyn.front(), 1);
    EXPECT_EQ(dyn.back(), 5);

    base::Span<const int> cdyn = dyn;
    EXPECT_EQ(cdyn[2], 3);
    EXPECT_EQ(cdyn.first(2).size(), 2u);
    EXPECT_EQ(cdyn.last(2)[0], 4);
    EXPECT_EQ(cdyn.subspan(1, 3)[2], 4);
    EXPECT_EQ(cdyn.subspan(3).size(), 2u);
    EXPECT_EQ(cdyn.subspan(3)[0], 4);

    int raw[4] = {10, 20, 30, 40};
    base::Span fixed(raw);
    static_assert(decltype(fixed)::extent == 4);
    EXPECT_EQ(fixed.size(), 4u);
    auto sub = fixed.subspan<1, 2>();
    static_assert(decltype(sub)::extent == 2);
    EXPECT_EQ(sub[0], 20);
    EXPECT_EQ(sub[1], 30);

    // Writable bytes mutation reflected in backing array.
    auto wbytes = base::as_writable_bytes(fixed);
    static_assert(decltype(wbytes)::extent == 4 * sizeof(int));
    for (base::u8 &b : wbytes.first(sizeof(int))) b = 0;
    EXPECT_EQ(raw[0], 0);
    EXPECT_EQ(raw[1], 20);

    auto rbytes = base::as_bytes(cdyn);
    EXPECT_EQ(rbytes.size(), 5u * sizeof(int));

    std::array<int, 3> std_arr = {7, 8, 9};
    base::Span<const int> from_std_arr = std_arr;
    EXPECT_EQ(from_std_arr.size(), 3u);
    EXPECT_EQ(from_std_arr[1], 8);
}

TEST(ArrayTest, AggregateZeroSizedAndComparisons) {
    base::Array<int, 3> a = {1, 2, 3};
    base::Array<int, 3> b = {1, 2, 4};
    EXPECT_LT(a, b);
    EXPECT_NE(a, b);
    a.fill(9);
    EXPECT_EQ(a[0], 9);
    EXPECT_EQ(a[2], 9);
    base::swap(a, b);
    EXPECT_EQ(a[0], 1);
    EXPECT_EQ(b[0], 9);

    base::Array<int, 0> empty{};
    EXPECT_TRUE(empty.empty());
    EXPECT_EQ(empty.size(), 0u);
    EXPECT_EQ(empty.data(), nullptr);
    EXPECT_EQ(empty.begin(), empty.end());
    base::Array<int, 0> empty2{};
    EXPECT_EQ(empty, empty2);
    EXPECT_FALSE(empty < empty2);
}

} // namespace
