#include <loia/hash_map.h>

#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <gtest/gtest.h>
#include <loia/box.h>
#include <loia/hash.h>
#include <loia/limits.h>
#include <loia/rng.h>
#include <loia/string.h>
#include <loia/tuple.h>

namespace {

enum PlainColor { kRed = 1, kGreen = 2, kBlue = 3 };

enum class ScopedKind : loia::u16 { Alpha = 10, Beta = 20, Gamma = 30 };

struct ConstHash {
    using is_avalanching = void;

    [[nodiscard]] loia::u64 operator()(int) const noexcept { return 0x123456789abcdef0ULL; }
};

struct NonAvalanchingIdentityHash {
    [[nodiscard]] loia::u64 operator()(int x) const noexcept { return static_cast<loia::u64>(x); }
};

struct NonAvalanchingConstHash {
    [[nodiscard]] loia::u64 operator()(int) const noexcept { return 7; }
};

struct CountingStrKey {
    static inline int constructions = 0;

    loia::String value;

    CountingStrKey() = default;

    explicit CountingStrKey(loia::StrView sv) : value(sv) { ++constructions; }

    explicit CountingStrKey(const char *s) : value(s) { ++constructions; }

    CountingStrKey(const CountingStrKey &o) : value(o.value) { ++constructions; }

    CountingStrKey(CountingStrKey &&o) noexcept : value(loia::move(o.value)) {}

    CountingStrKey &operator=(const CountingStrKey &o) {
        value = o.value;
        return *this;
    }

    CountingStrKey &operator=(CountingStrKey &&o) noexcept {
        value = loia::move(o.value);
        return *this;
    }

    [[nodiscard]] const char *data() const noexcept { return value.data(); }

    [[nodiscard]] loia::usize size() const noexcept { return value.size(); }
};

struct TrackedObj {
    static inline int live = 0;
    static inline int copies = 0;
    static inline int moves = 0;

    static void reset() noexcept {
        live = 0;
        copies = 0;
        moves = 0;
    }

    int id = 0;
    loia::String tag{};

    TrackedObj() noexcept { ++live; }

    explicit TrackedObj(int i) : id(i) { ++live; }

    TrackedObj(int i, loia::StrView t) : id(i), tag(t) { ++live; }

    TrackedObj(const TrackedObj &o) : id(o.id), tag(o.tag) {
        ++live;
        ++copies;
    }

    TrackedObj(TrackedObj &&o) noexcept : id(o.id), tag(loia::move(o.tag)) {
        o.id = -1;
        ++live;
        ++moves;
    }

    TrackedObj &operator=(const TrackedObj &o) {
        id = o.id;
        tag = o.tag;
        ++copies;
        return *this;
    }

    TrackedObj &operator=(TrackedObj &&o) noexcept {
        id = o.id;
        tag = loia::move(o.tag);
        o.id = -1;
        ++moves;
        return *this;
    }

    ~TrackedObj() noexcept { --live; }

    friend bool operator==(const TrackedObj &a, const TrackedObj &b) noexcept { return a.id == b.id && a.tag == b.tag; }
};

struct NonMovableVal {
    int a = 0;
    int b = 0;

    NonMovableVal() noexcept = default;

    NonMovableVal(int x, int y) noexcept : a(x), b(y) {}

    NonMovableVal(const NonMovableVal &) = delete;
    NonMovableVal(NonMovableVal &&) = delete;
    NonMovableVal &operator=(const NonMovableVal &) = delete;
    NonMovableVal &operator=(NonMovableVal &&) = delete;
};

struct DerivedHashMap : loia::HashMap<int, loia::String> {
    using Base = loia::HashMap<int, loia::String>;
    using Base::Base;
};

struct RecursiveDenseNode {
    int label = 0;
    loia::HashMap<int, loia::Box<RecursiveDenseNode>> children{};
};

struct RecursiveSegmentedNode {
    int label = 0;
    loia::SegmentedHashMap<int, loia::Box<RecursiveSegmentedNode>> children{};
};

// Static trait & API verification.
static_assert(loia::is_avalanching_v<loia::Hash<int>>);
static_assert(loia::is_avalanching_v<loia::Hash<loia::String>>);
static_assert(loia::is_avalanching_v<loia::TransparentStrHash>);
static_assert(!loia::is_avalanching_v<NonAvalanchingIdentityHash>);
static_assert(loia::is_transparent_v<loia::TransparentStrHash>);
static_assert(loia::is_transparent_v<loia::TransparentStrEqual>);
static_assert(loia::is_transparent_v<loia::EqualTo<>>);
static_assert(!loia::is_transparent_v<loia::EqualTo<int>>);
static_assert(loia::SameAs<loia::DefaultHash<loia::String>, loia::TransparentStrHash>);
static_assert(loia::SameAs<loia::DefaultEqual<loia::String>, loia::TransparentStrEqual>);
static_assert(loia::SameAs<loia::DefaultHash<loia::StrView>, loia::TransparentStrHash>);
static_assert(loia::SameAs<loia::DefaultHash<std::string>, loia::TransparentStrHash>);
static_assert(loia::SameAs<loia::DefaultHash<std::string_view>, loia::TransparentStrHash>);
static_assert(loia::SameAs<loia::DefaultHash<CountingStrKey>, loia::TransparentStrHash>);
static_assert(loia::SameAs<loia::DefaultHash<int>, loia::Hash<int>>);
static_assert(loia::SameAs<loia::DefaultHash<const char *>, loia::Hash<const char *>>);

static_assert(loia::TriviallyRelocatable<loia::HashMap<int, loia::String>>);
static_assert(loia::TriviallyRelocatable<loia::HashSet<loia::String>>);
static_assert(loia::TriviallyRelocatable<loia::SegmentedHashMap<int, loia::String>>);
static_assert(loia::TriviallyRelocatable<loia::SegmentedHashSet<loia::String>>);
static_assert(!loia::is_copy_constructible_v<loia::HashMap<int, loia::Box<int>>>);
static_assert(!loia::is_copy_assignable_v<loia::HashMap<int, loia::Box<int>>>);
static_assert(!loia::is_copy_constructible_v<loia::SegmentedHashMap<int, loia::Box<int>>>);
static_assert(!loia::is_copy_assignable_v<loia::SegmentedHashMap<int, loia::Box<int>>>);
static_assert(loia::is_convertible_v<loia::HashMap<int, int>::iterator, loia::HashMap<int, int>::const_iterator>);
static_assert(loia::is_convertible_v<loia::SegmentedHashMap<int, int>::iterator, loia::SegmentedHashMap<int, int>::const_iterator>);
static_assert(requires { typename loia::HashMap<int, int>::hasher; });
static_assert(requires { typename loia::HashSet<int>::hasher; });
static_assert(requires { typename loia::SegmentedHashMap<int, int>::hasher; });
static_assert(requires { typename loia::SegmentedHashSet<int>::hasher; });

// Constrained emplace / try_emplace / insert_or_assign must reject C-style const_cast conversions.
template <class Map, class KArg, class VArg>
concept CanEmplace2 = requires(Map &m, KArg k, VArg v) { m.emplace(k, v); };

template <class Map, class KArg, class VArg>
concept CanEmplaceHint2 = requires(Map &m, KArg k, VArg v) { m.emplace_hint(m.cbegin(), k, v); };

template <class Map, class KArg, class VArg>
concept CanTryEmplace = requires(Map &m, KArg k, VArg v) { m.try_emplace(k, v); };

template <class Map, class KArg, class VArg>
concept CanInsertOrAssign = requires(Map &m, KArg k, VArg v) { m.insert_or_assign(k, v); };

template <class Container, class Arg>
concept CanInsert1 = requires(Container &c, Arg a) { c.insert(a); };

template <class Container, class Arg>
concept CanEmplace1 = requires(Container &c, Arg a) { c.emplace(a); };

static_assert(!CanEmplace2<loia::HashMap<int, int *>, int, const int *>);
static_assert(!CanEmplaceHint2<loia::HashMap<int, int *>, int, const int *>);
static_assert(!CanTryEmplace<loia::HashMap<int, int *>, int, const int *>);
static_assert(!CanInsertOrAssign<loia::HashMap<int, int *>, int, const int *>);
static_assert(!CanInsert1<loia::HashMap<int, int *>, loia::Pair<int, const int *>>);
static_assert(!CanEmplace1<loia::HashMap<int, int *>, loia::Pair<int, const int *>>);
static_assert(!CanEmplace2<loia::HashMap<int *, int>, const int *, int>);
static_assert(!CanEmplace1<loia::HashSet<int *>, const int *>);
static_assert(!CanEmplace2<loia::SegmentedHashMap<int, int *>, int, const int *>);
static_assert(!CanEmplaceHint2<loia::SegmentedHashMap<int, int *>, int, const int *>);
static_assert(!CanTryEmplace<loia::SegmentedHashMap<int, int *>, int, const int *>);
static_assert(!CanInsertOrAssign<loia::SegmentedHashMap<int, int *>, int, const int *>);
static_assert(!CanEmplace1<loia::SegmentedHashSet<int *>, const int *>);

static_assert(CanEmplace2<loia::HashMap<int, int *>, int, int *>);
static_assert(CanEmplace2<loia::HashMap<int, const int *>, int, int *>);
static_assert(CanTryEmplace<loia::HashMap<int, int *>, int, loia::nullptr_t>);
static_assert(CanInsertOrAssign<loia::HashMap<int, int *>, int, int *>);
static_assert(CanEmplace2<loia::SegmentedHashMap<int, int *>, int, int *>);

struct ThrowingMoveAssignHash {
    int seed = 0;

    ThrowingMoveAssignHash() noexcept = default;
    ThrowingMoveAssignHash(const ThrowingMoveAssignHash &) = default;
    ThrowingMoveAssignHash(ThrowingMoveAssignHash &&) noexcept = default;
    ThrowingMoveAssignHash &operator=(const ThrowingMoveAssignHash &) = default;

    ThrowingMoveAssignHash &operator=(ThrowingMoveAssignHash &&o) noexcept(false) {
        seed = o.seed;
        return *this;
    }

    [[nodiscard]] loia::u64 operator()(int x) const noexcept { return loia::hash_u64(static_cast<loia::u64>(x ^ seed)); }
};

struct ThrowingMoveCtorHash {
    static inline bool throw_on_move = false;
    int seed = 0;

    ThrowingMoveCtorHash() noexcept = default;
    ThrowingMoveCtorHash(const ThrowingMoveCtorHash &) = default;

    ThrowingMoveCtorHash(ThrowingMoveCtorHash &&o) noexcept(false) : seed(o.seed) {
        if (throw_on_move) {
#if defined(__cpp_exceptions)
            throw 1;
#endif
        }
    }

    ThrowingMoveCtorHash &operator=(const ThrowingMoveCtorHash &) = default;
    ThrowingMoveCtorHash &operator=(ThrowingMoveCtorHash &&) noexcept = default;

    [[nodiscard]] loia::u64 operator()(int x) const noexcept { return loia::hash_u64(static_cast<loia::u64>(x ^ seed)); }
};

struct ThrowingMoveCtorEq {
    static inline bool throw_on_move = false;
    int tag = 0;

    ThrowingMoveCtorEq() noexcept = default;
    ThrowingMoveCtorEq(const ThrowingMoveCtorEq &) = default;

    ThrowingMoveCtorEq(ThrowingMoveCtorEq &&o) noexcept(false) : tag(o.tag) {
        if (throw_on_move) {
#if defined(__cpp_exceptions)
            throw 2;
#endif
        }
    }

    ThrowingMoveCtorEq &operator=(const ThrowingMoveCtorEq &) = default;
    ThrowingMoveCtorEq &operator=(ThrowingMoveCtorEq &&) noexcept = default;

    [[nodiscard]] bool operator()(int a, int b) const noexcept { return a == b; }
};

static_assert(loia::is_nothrow_move_constructible_v<loia::HashMap<int, int>>);
static_assert(loia::is_nothrow_move_assignable_v<loia::HashMap<int, int>>);
static_assert(loia::is_nothrow_move_constructible_v<loia::SegmentedHashMap<int, int>>);
static_assert(loia::is_nothrow_move_assignable_v<loia::SegmentedHashMap<int, int>>);
static_assert(loia::is_nothrow_move_constructible_v<loia::HashMap<int, int, ThrowingMoveAssignHash>>);
static_assert(!loia::is_nothrow_move_assignable_v<loia::HashMap<int, int, ThrowingMoveAssignHash>>);
static_assert(loia::is_nothrow_move_constructible_v<loia::SegmentedHashMap<int, int, ThrowingMoveAssignHash>>);
static_assert(!loia::is_nothrow_move_assignable_v<loia::SegmentedHashMap<int, int, ThrowingMoveAssignHash>>);
static_assert(!loia::is_nothrow_move_constructible_v<loia::HashMap<int, int, ThrowingMoveCtorHash>>);
static_assert(!loia::is_nothrow_move_assignable_v<loia::HashMap<int, int, ThrowingMoveCtorHash>>);
static_assert(!loia::is_nothrow_move_constructible_v<loia::SegmentedHashMap<int, int, ThrowingMoveCtorHash>>);
static_assert(!loia::is_nothrow_move_assignable_v<loia::SegmentedHashMap<int, int, ThrowingMoveCtorHash>>);

constexpr loia::u64 kConstexprHash = loia::hash_combine(loia::hash_u64(1), loia::hash_u64(2));
static_assert(kConstexprHash != loia::hash_combine(loia::hash_u64(2), loia::hash_u64(1)));
static_assert(loia::Hash<int>{}(0) == loia::hash_u64(0));
static_assert(loia::Hash<loia::f32>{}(-0.0f) == loia::Hash<loia::f32>{}(+0.0f));
static_assert(loia::Hash<loia::f64>{}(-0.0) == loia::Hash<loia::f64>{}(+0.0));

TEST(HashTest, BytesLengthBoundariesAndAvalanche) {
    const loia::u64 h_null_empty = loia::hash_bytes(nullptr, 0);
    const loia::u64 h_ptr_empty = loia::hash_bytes("abc", 0);
    EXPECT_EQ(h_null_empty, h_ptr_empty);
    EXPECT_NE(h_null_empty, loia::hash_bytes(nullptr, 0, 12345ULL));

    // Distinct hashes across all length buckets (0..260).
    loia::HashSet<loia::u64> seen;
    std::vector<loia::u8> buf(260);
    for (loia::usize i = 0; i < buf.size(); ++i) {
        buf[i] = static_cast<loia::u8>((i * 37 + 11) & 0xff);
    }
    for (loia::usize len = 0; len <= 260; ++len) {
        const loia::u64 h = loia::hash_bytes(len == 0 ? nullptr : buf.data(), len);
        EXPECT_TRUE(seen.insert(h).second) << "Collision at len=" << len;
    }

    // Single-bit flip avalanche check across short, medium, and long inputs.
    const loia::usize test_lens[] = {1, 3, 4, 8, 16, 17, 32, 48, 49, 96, 150};
    for (loia::usize len : test_lens) {
        std::vector<loia::u8> data(len, 0x5a);
        const loia::u64 base = loia::hash_bytes(data.data(), len);
        int total_flipped_bits = 0;
        const int trials = 16;
        for (int t = 0; t < trials; ++t) {
            const loia::usize byte_idx = static_cast<loia::usize>(t) % len;
            const loia::u8 bit = static_cast<loia::u8>(1U << (t & 7));
            data[byte_idx] ^= bit;
            const loia::u64 flipped = loia::hash_bytes(data.data(), len);
            data[byte_idx] ^= bit;
            EXPECT_NE(base, flipped);
            total_flipped_bits += __builtin_popcountll(base ^ flipped);
        }
        const double avg_bits = static_cast<double>(total_flipped_bits) / static_cast<double>(trials);
        EXPECT_GT(avg_bits, 20.0) << "Weak avalanche at len=" << len;
        EXPECT_LT(avg_bits, 44.0) << "Biased avalanche at len=" << len;
    }
}

TEST(HashTest, SpecializationsAndFloats) {
    // Integrals & enums.
    EXPECT_NE(loia::Hash<bool>{}(true), loia::Hash<bool>{}(false));
    EXPECT_NE(loia::Hash<char>{}('a'), loia::Hash<char>{}('b'));
    EXPECT_NE(loia::Hash<char8_t>{}(u8'a'), loia::Hash<char8_t>{}(u8'b'));
    EXPECT_NE(loia::Hash<char16_t>{}(u'a'), loia::Hash<char16_t>{}(u'b'));
    EXPECT_NE(loia::Hash<char32_t>{}(U'a'), loia::Hash<char32_t>{}(U'b'));
    EXPECT_NE(loia::Hash<wchar_t>{}(L'a'), loia::Hash<wchar_t>{}(L'b'));
    EXPECT_NE(loia::Hash<loia::i64>{}(-1), loia::Hash<loia::i64>{}(1));
    EXPECT_NE(loia::Hash<PlainColor>{}(kRed), loia::Hash<PlainColor>{}(kBlue));
    EXPECT_NE(loia::Hash<ScopedKind>{}(ScopedKind::Alpha), loia::Hash<ScopedKind>{}(ScopedKind::Gamma));

    // Pointers (including const void * and const T *).
    int x = 1;
    int y = 2;
    const void *px = &x;
    const void *py = &y;
    EXPECT_NE(loia::Hash<const void *>{}(px), loia::Hash<const void *>{}(py));
    EXPECT_EQ(loia::Hash<int *>{}(nullptr), loia::Hash<loia::nullptr_t>{}(nullptr));

    // Floats: -0.0 == +0.0, canonical NaN.
    EXPECT_EQ(loia::Hash<loia::f32>{}(-0.0f), loia::Hash<loia::f32>{}(0.0f));
    EXPECT_EQ(loia::Hash<loia::f64>{}(-0.0), loia::Hash<loia::f64>{}(0.0));
    const loia::f32 nan32_a = loia::bit_cast<loia::f32>(0x7fc00001U);
    const loia::f32 nan32_b = loia::bit_cast<loia::f32>(0xffc01234U);
    EXPECT_EQ(loia::Hash<loia::f32>{}(nan32_a), loia::Hash<loia::f32>{}(nan32_b));
    const loia::f64 nan64_a = loia::bit_cast<loia::f64>(0x7ff8000000000001ULL);
    const loia::f64 nan64_b = loia::bit_cast<loia::f64>(0xfff8123456789abcULL);
    EXPECT_EQ(loia::Hash<loia::f64>{}(nan64_a), loia::Hash<loia::f64>{}(nan64_b));
    EXPECT_NE(loia::Hash<loia::f64>{}(1.0), loia::Hash<loia::f64>{}(2.0));

    // Strings (loia + std duck-typed).
    const loia::String ls("engrave");
    const loia::StrView lsv("engrave");
    const std::string ss("engrave");
    const std::string_view ssv("engrave");
    const loia::u64 h = loia::Hash<loia::String>{}(ls);
    EXPECT_EQ(h, loia::Hash<loia::StrView>{}(lsv));
    EXPECT_EQ(h, loia::Hash<std::string>{}(ss));
    EXPECT_EQ(h, loia::Hash<std::string_view>{}(ssv));
    EXPECT_EQ(h, loia::TransparentStrHash{}("engrave"));
    EXPECT_EQ(loia::TransparentStrHash{}(static_cast<const char *>(nullptr)), loia::TransparentStrHash{}(""));

    // Pair & Tuple.
    const loia::Pair<int, int> p12{1, 2};
    const loia::Pair<int, int> p21{2, 1};
    EXPECT_NE((loia::Hash<loia::Pair<int, int>>{}(p12)), (loia::Hash<loia::Pair<int, int>>{}(p21)));
    const loia::Pair<loia::String, int> ps{loia::String("k"), 9};
    EXPECT_NE((loia::Hash<loia::Pair<loia::String, int>>{}(ps)),
              (loia::Hash<loia::Pair<loia::String, int>>{}(loia::Pair{loia::String("k"), 10})));

    const auto t0 = loia::Tuple<>{};
    EXPECT_EQ(loia::Hash<loia::Tuple<>>{}(t0), loia::hash_u64(0));
    const auto t1 = loia::make_tuple(1, loia::String("abc"), 3.5);
    const auto t2 = loia::make_tuple(1, loia::String("abd"), 3.5);
    EXPECT_NE(loia::Hash<decltype(t1)>{}(t1), loia::Hash<decltype(t2)>{}(t2));
}

TEST(HashMapTest, EmptyAndBasicOperations) {
    loia::HashMap<int, int> m;
    EXPECT_TRUE(m.empty());
    EXPECT_EQ(m.size(), 0U);
    EXPECT_EQ(m.bucket_count(), 0U);
    EXPECT_FLOAT_EQ(m.load_factor(), 0.0f);
    EXPECT_EQ(m.begin(), m.end());
    EXPECT_EQ(m.cbegin(), m.cend());
    EXPECT_EQ(m.find(42), m.end());
    EXPECT_FALSE(m.contains(42));
    EXPECT_EQ(m.count(42), 0U);
    EXPECT_FALSE(m.get(42).has_value());
    EXPECT_EQ(m.erase(42), 0U);
    m.clear();
    m.rehash(0);
    EXPECT_EQ(m.bucket_count(), 0U);

    auto [it1, ok1] = m.insert({1, 10});
    EXPECT_TRUE(ok1);
    EXPECT_EQ(it1->first, 1);
    EXPECT_EQ(it1->second, 10);
    EXPECT_EQ(m.size(), 1U);
    EXPECT_FALSE(m.empty());

    auto [it1_dup, ok1_dup] = m.insert({1, 99});
    EXPECT_FALSE(ok1_dup);
    EXPECT_EQ(it1_dup->second, 10);

    // Hinted insert (matching MuseScore score.cpp:158 pattern).
    auto it2 = m.insert(m.begin(), {2, 20});
    EXPECT_EQ(it2->first, 2);
    EXPECT_EQ(it2->second, 20);
    EXPECT_EQ(m.size(), 2U);

    // operator[], at, get (mutable and const).
    m[3] = 30;
    EXPECT_EQ(m.at(3), 30);
    m.at(3) = 33;
    auto g = m.get(3);
    ASSERT_TRUE(g.has_value());
    *g = 35;
    EXPECT_EQ(m.at(3), 35);

    const auto &cm = m;
    EXPECT_EQ(cm.at(3), 35);
    EXPECT_TRUE(cm.get(3).has_value());
    EXPECT_EQ(*cm.get(3), 35);
    EXPECT_FALSE(cm.get(999).has_value());
    EXPECT_TRUE(m.find(3) != cm.cend());
    EXPECT_EQ(std::distance(cm.cbegin(), cm.cend()), 3);

    // Structured bindings & values() dense access.
    int key_sum = 0;
    int val_sum = 0;
    for (auto &[k, v] : m) {
        key_sum += k;
        val_sum += v;
    }
    EXPECT_EQ(key_sum, 6);
    EXPECT_EQ(val_sum, 65);
    EXPECT_EQ(m.values().size(), 3U);

    // Range ctor, fixed-array ctor, from_span, and std::pair range interop.
    const loia::Pair<int, int> arr[] = {{10, 100}, {20, 200}, {10, 999}};
    loia::HashMap<int, int> from_arr(arr);
    EXPECT_EQ(from_arr.size(), 2U);
    EXPECT_EQ(from_arr.at(10), 100);
    EXPECT_EQ(from_arr.at(20), 200);

    auto from_sp = loia::HashMap<int, int>::from_span(arr);
    EXPECT_EQ(from_sp, from_arr);

    std::unordered_map<int, int> std_m = {{5, 50}, {6, 60}, {7, 70}};
    loia::HashMap<int, int> from_std(std_m.begin(), std_m.end());
    EXPECT_EQ(from_std.size(), 3U);
    EXPECT_EQ(from_std.at(5), 50);
    EXPECT_EQ(from_std.at(6), 60);
    EXPECT_EQ(from_std.at(7), 70);
}

TEST(HashMapTest, TransparentStringLookupZeroAllocations) {
    CountingStrKey::constructions = 0;
    loia::HashMap<CountingStrKey, int> m;
    m.try_emplace(CountingStrKey("alpha"), 1);
    m.try_emplace(CountingStrKey("beta"), 2);
    m.try_emplace(CountingStrKey("gamma_long_heap_string_over_sso_limit"), 3);
    const int after_insert = CountingStrKey::constructions;

    // Lookups via StrView, const char *, std::string_view, std::string MUST construct zero keys.
    EXPECT_TRUE(m.contains(loia::StrView("alpha")));
    EXPECT_TRUE(m.contains("beta"));
    EXPECT_TRUE(m.contains(std::string_view("gamma_long_heap_string_over_sso_limit")));
    EXPECT_TRUE(m.contains(std::string("alpha")));
    EXPECT_FALSE(m.contains(loia::StrView("missing")));
    EXPECT_EQ(m.find(loia::StrView("beta"))->second, 2);
    EXPECT_EQ(m.count("gamma_long_heap_string_over_sso_limit"), 1U);
    EXPECT_EQ(m.at(loia::StrView("alpha")), 1);
    EXPECT_EQ(*m.get(std::string_view("beta")), 2);

    // Existing-key try_emplace / insert_or_assign / operator[] construct zero keys.
    EXPECT_FALSE(m.try_emplace(loia::StrView("alpha"), 99).second);
    EXPECT_EQ(m.at("alpha"), 1);
    EXPECT_FALSE(m.insert_or_assign(loia::StrView("beta"), 22).second);
    EXPECT_EQ(m.at("beta"), 22);
    EXPECT_EQ(m[loia::StrView("alpha")], 1);

    // Transparent erase constructs zero keys.
    EXPECT_EQ(m.erase(loia::StrView("beta")), 1U);
    EXPECT_EQ(m.erase("missing"), 0U);
    EXPECT_EQ(CountingStrKey::constructions, after_insert);

    // Inserting a NEW key via StrView constructs exactly 1 key.
    EXPECT_TRUE(m.try_emplace(loia::StrView("delta"), 4).second);
    EXPECT_EQ(CountingStrKey::constructions, after_insert + 1);
    EXPECT_EQ(m.at("delta"), 4);

    // Also verify loia::String key with StrView / std::string_view / const char *.
    loia::HashMap<loia::String, int> sm;
    sm.try_emplace(loia::StrView("one"), 1);
    sm.insert_or_assign("two", 2);
    sm[loia::StrView("three")] = 3;
    EXPECT_EQ(sm.at(std::string_view("one")), 1);
    EXPECT_EQ(sm.at(std::string("two")), 2);
    EXPECT_EQ(sm.at("three"), 3);
    EXPECT_EQ(sm.erase(loia::StrView("two")), 1U);
    EXPECT_FALSE(sm.contains("two"));
}

TEST(HashMapTest, AdversarialCollisionsAndCustomHashers) {
    // Adversarial constant hash WITH is_avalanching.
    loia::HashMap<int, int, ConstHash> cm;
    for (int i = 0; i < 300; ++i) {
        EXPECT_TRUE(cm.emplace(i, i * 3).second);
    }
    EXPECT_EQ(cm.size(), 300U);
    for (int i = 0; i < 300; ++i) {
        EXPECT_EQ(cm.at(i), i * 3);
    }
    for (int i = 0; i < 300; i += 2) {
        EXPECT_EQ(cm.erase(i), 1U);
    }
    EXPECT_EQ(cm.size(), 150U);
    for (int i = 0; i < 300; ++i) {
        if (i % 2 == 0) {
            EXPECT_FALSE(cm.contains(i));
        } else {
            EXPECT_EQ(cm.at(i), i * 3);
        }
    }

    // Non-avalanching identity hash (automatically mixed through hash_u64).
    loia::HashMap<int, int, NonAvalanchingIdentityHash> idm;
    for (int i = 0; i < 500; ++i) {
        idm[i * 4096] = i; // powers of two would cluster terribly without mixing
    }
    for (int i = 0; i < 500; ++i) {
        EXPECT_EQ(idm.at(i * 4096), i);
    }

    // Non-avalanching constant hash (still 100% colliding after mixing).
    loia::HashMap<int, int, NonAvalanchingConstHash> ncm;
    for (int i = 0; i < 150; ++i) {
        ncm.insert_or_assign(i, i + 1);
    }
    for (int i = 0; i < 150; ++i) {
        EXPECT_EQ(ncm.at(i), i + 1);
    }

    // Stateless lambda custom hasher (default-constructed, matching write470_spanners.cpp).
    auto lambda_hash = [](int v) noexcept { return loia::hash_u64(static_cast<loia::u64>(v) ^ 0x99ULL); };
    loia::HashMap<int, int, decltype(lambda_hash)> lm;
    lm.emplace(1, 11);
    lm.emplace(2, 22);
    EXPECT_EQ(lm.at(1), 11);
    EXPECT_EQ(lm.at(2), 22);

    // Public inheritance (matching ElementMap).
    DerivedHashMap dm;
    dm.emplace(7, loia::String("seven"));
    EXPECT_EQ(dm.at(7), "seven");
}

TEST(HashMapTest, MoveOnlyTryEmplaceLifecycleAndEraseVariants) {
    // Move-only Box<int> values; try_emplace MUST NOT move from value if key exists.
    loia::HashMap<loia::String, loia::Box<int>> bm;
    auto b1 = loia::make_box<int>(100);
    auto [it1, ins1] = bm.try_emplace("k1", loia::move(b1));
    EXPECT_TRUE(ins1);
    EXPECT_EQ(*it1->second, 100);

    auto b2 = loia::make_box<int>(200);
    auto [it2, ins2] = bm.try_emplace("k1", loia::move(b2));
    EXPECT_FALSE(ins2);
    EXPECT_EQ(*it2->second, 100);
    // b2 was NOT moved from because key existed!
    EXPECT_EQ(*b2, 200);

    bm.insert_or_assign("k1", loia::move(b2));
    EXPECT_EQ(*bm.at("k1"), 200);

    for (int i = 0; i < 100; ++i) {
        loia::String k("key_");
        k.push_back(static_cast<char>('a' + (i % 26)));
        k.push_back(static_cast<char>('0' + (i / 26)));
        bm.try_emplace(loia::move(k), loia::make_box<int>(i));
    }
    EXPECT_EQ(bm.size(), 101U);

    // Destructor & copy/move lifecycle verification.
    TrackedObj::reset();
    {
        loia::HashMap<int, TrackedObj> tm;
        for (int i = 0; i < 64; ++i) {
            tm.try_emplace(i, i, loia::StrView("long_tag_string_past_sso_boundary_0123456789"));
        }
        EXPECT_EQ(TrackedObj::live, 64);

        loia::HashMap<int, TrackedObj> copy_tm(tm);
        EXPECT_EQ(TrackedObj::live, 128);
        EXPECT_EQ(TrackedObj::copies, 64);
        EXPECT_EQ(copy_tm, tm);

        const int moves_before = TrackedObj::moves;
        loia::HashMap<int, TrackedObj> move_tm(loia::move(copy_tm));
        EXPECT_TRUE(copy_tm.empty());
        EXPECT_EQ(TrackedObj::live, 128);
        EXPECT_EQ(TrackedObj::moves, moves_before);

        // Erase by iterator while iterating.
        for (auto it = move_tm.begin(); it != move_tm.end();) {
            if (it->first % 3 == 0) {
                it = move_tm.erase(it);
            } else {
                ++it;
            }
        }
        EXPECT_EQ(move_tm.size(), 42U);

        // Erase by const_iterator range (middle slice).
        const loia::usize before_range = move_tm.size();
        auto r_first = move_tm.cbegin() + 5;
        auto r_last = move_tm.cbegin() + 15;
        auto r_ret = move_tm.erase(r_first, r_last);
        EXPECT_EQ(move_tm.size(), before_range - 10);
        EXPECT_EQ(r_ret, move_tm.begin() + 5);

        // erase_if.
        const loia::usize removed = tm.erase_if([](const auto &kv) { return kv.first >= 32; });
        EXPECT_EQ(removed, 32U);
        EXPECT_EQ(tm.size(), 32U);

        tm.clear();
        EXPECT_EQ(tm.size(), 0U);
        EXPECT_EQ(TrackedObj::live, static_cast<int>(move_tm.size()));
    }
    EXPECT_EQ(TrackedObj::live, 0);
}

TEST(HashMapTest, AliasingAndSelfContainedAssignment) {
    // Aliasing insert_or_assign across repeated rehashes (int values & heap String values).
    loia::HashMap<int, int> im;
    im.emplace(0, 777);
    for (int i = 1; i <= 500; ++i) {
        im.insert_or_assign(i, im.at(0));
    }
    EXPECT_EQ(im.size(), 501U);
    for (int i = 0; i <= 500; ++i) {
        EXPECT_EQ(im.at(i), 777);
    }

    loia::HashMap<loia::String, loia::String> sm;
    sm.emplace(loia::String("seed_key_long_heap_allocated_0123456789"), loia::String("seed_value_long_heap_allocated_0123456789"));
    for (int i = 0; i < 300; ++i) {
        loia::String k("k_long_heap_allocated_prefix_");
        k.push_back(static_cast<char>('0' + (i / 100)));
        k.push_back(static_cast<char>('0' + ((i / 10) % 10)));
        k.push_back(static_cast<char>('0' + (i % 10)));
        const loia::String &aliased_val = sm.at("seed_key_long_heap_allocated_0123456789");
        sm.insert_or_assign(loia::move(k), aliased_val);
    }
    EXPECT_EQ(sm.size(), 301U);
    EXPECT_EQ(sm.at("k_long_heap_allocated_prefix_299"), "seed_value_long_heap_allocated_0123456789");

    // Aliasing StrView key & value pointing into existing map storage across rehash.
    loia::HashMap<loia::String, loia::String> svm;
    svm.emplace(loia::String("base"), loia::String("abcdefghijklmnopqrstuvwxyz0123456789"));
    for (loia::usize len = 1; len <= 36; ++len) {
        const loia::StrView key_slice = svm.at("base").view().substr(0, len);
        const loia::StrView val_slice = svm.at("base").view();
        svm.insert_or_assign(key_slice, val_slice);
    }
    EXPECT_EQ(svm.size(), 37U);
    EXPECT_EQ(svm.at("abcdef"), "abcdefghijklmnopqrstuvwxyz0123456789");

    // Self-contained copy & move assignment (child lives inside parent map).
    {
        loia::HashMap<int, loia::String> a;
        a.emplace(1, loia::String("one"));
        a.emplace(2, loia::String("two"));
        const auto &a_ref = a;
        a = a_ref; // self copy assignment
        EXPECT_EQ(a.size(), 2U);
        EXPECT_EQ(a.at(1), "one");
    }
    {
        auto root = loia::make_box<RecursiveDenseNode>();
        root->label = 1;
        auto child = loia::make_box<RecursiveDenseNode>();
        child->label = 2;
        auto grand = loia::make_box<RecursiveDenseNode>();
        grand->label = 3;
        child->children.emplace(30, loia::move(grand));
        root->children.emplace(20, loia::move(child));
        // Move-assign child's map into root's map while child lives inside root->children!
        root->children = loia::move(root->children.at(20)->children);
        EXPECT_EQ(root->children.size(), 1U);
        EXPECT_TRUE(root->children.contains(30));
        EXPECT_EQ(root->children.at(30)->label, 3);
    }

    // Order-independent equality.
    loia::HashMap<int, int> fwd;
    loia::HashMap<int, int> rev;
    for (int i = 0; i < 100; ++i) fwd.emplace(i, i * 7);
    for (int i = 99; i >= 0; --i) rev.emplace(i, i * 7);
    EXPECT_EQ(fwd, rev);
    rev.at(50) = -1;
    EXPECT_NE(fwd, rev);
}

TEST(HashSetTest, BasicTransparentAndErase) {
    loia::HashSet<loia::String> s;
    EXPECT_TRUE(s.empty());
    EXPECT_TRUE(s.insert("alpha").second);
    EXPECT_FALSE(s.insert(loia::StrView("alpha")).second);
    EXPECT_TRUE(s.emplace("beta_long_string_past_sso_limit").second);
    EXPECT_TRUE(s.contains(std::string_view("beta_long_string_past_sso_limit")));
    EXPECT_EQ(s.count("alpha"), 1U);
    EXPECT_EQ(s.values().size(), 2U);

    const loia::String arr[] = {loia::String("beta_long_string_past_sso_limit"), loia::String("alpha")};
    loia::HashSet<loia::String> s2(arr);
    EXPECT_EQ(s, s2);
    EXPECT_EQ(std::distance(s.cbegin(), s.cend()), 2);

    auto it = s.insert(s.cbegin(), loia::String("gamma"));
    EXPECT_EQ(*it, "gamma");
    EXPECT_EQ(s.erase(loia::StrView("alpha")), 1U);
    EXPECT_EQ(s.erase_if([](const loia::String &k) { return k == "gamma"; }), 1U);
    EXPECT_EQ(s.size(), 1U);
    EXPECT_TRUE(s.contains("beta_long_string_past_sso_limit"));
}

TEST(HashMapTest, RandomizedDifferentialFuzz20k) {
    loia::Xoshiro256 rng(0x5eed123456789abcULL);
    loia::HashMap<int, int> got;
    std::unordered_map<int, int> ref;
    loia::HashSet<int> got_set;
    std::unordered_set<int> ref_set;

    constexpr int kKeyRange = 400;
    for (int step = 0; step < 20000; ++step) {
        const int op = static_cast<int>(rng.uniform_u64(10));
        const int k = static_cast<int>(rng.uniform_u64(kKeyRange));
        const int v = static_cast<int>(rng.next_u64() & 0xffffU);

        if (op < 3) {
            auto [it_g, ok_g] = got.try_emplace(k, v);
            auto [it_r, ok_r] = ref.try_emplace(k, v);
            ASSERT_EQ(ok_g, ok_r);
            ASSERT_EQ(it_g->second, it_r->second);
            ASSERT_EQ(got_set.insert(k).second, ref_set.insert(k).second);
        } else if (op < 5) {
            auto [it_g, ok_g] = got.insert_or_assign(k, v);
            auto [it_r, ok_r] = ref.insert_or_assign(k, v);
            ASSERT_EQ(ok_g, ok_r);
            ASSERT_EQ(it_g->second, it_r->second);
        } else if (op == 5) {
            got[k] = v;
            ref[k] = v;
        } else if (op < 8) {
            ASSERT_EQ(got.erase(k), ref.erase(k));
            ASSERT_EQ(got_set.erase(k), ref_set.erase(k));
        } else if (op == 8) {
            auto it_g = got.find(k);
            auto it_r = ref.find(k);
            ASSERT_EQ(it_g == got.end(), it_r == ref.end());
            if (it_g != got.end()) {
                ASSERT_EQ(it_g->second, it_r->second);
            }
            ASSERT_EQ(got_set.contains(k), ref_set.contains(k));
        } else {
            if (step % 2000 == 0) {
                got.rehash(static_cast<loia::usize>(rng.uniform_u64(64)));
            } else if (step % 3500 == 0) {
                got.clear();
                ref.clear();
                got_set.clear();
                ref_set.clear();
            } else if (!got.empty()) {
                const int target_k = got.begin()->first;
                got.erase(got.begin());
                ref.erase(target_k);
            }
        }
        ASSERT_EQ(got.size(), ref.size());
        ASSERT_EQ(got_set.size(), ref_set.size());
    }

    ASSERT_EQ(got.size(), ref.size());
    for (const auto &[k, v] : ref) {
        ASSERT_TRUE(got.contains(k));
        ASSERT_EQ(got.at(k), v);
    }
    for (const auto &k : ref_set) {
        ASSERT_TRUE(got_set.contains(k));
    }
}

TEST(SegmentedHashMapTest, PointerAndReferenceStabilityAcross10kOps) {
    loia::SegmentedHashMap<int, loia::String> m;
    std::unordered_map<int, const loia::String *> val_ptrs;
    std::unordered_map<int, const loia::Pair<int, loia::String> *> entry_ptrs;

    // Insert 12,000 entries across ~188 segments and many bucket rehashes.
    for (int i = 0; i < 12000; ++i) {
        loia::String val("value_payload_");
        val.push_back(static_cast<char>('a' + (i % 26)));
        val.push_back(static_cast<char>('0' + ((i / 26) % 10)));
        auto [it, inserted] = m.emplace(i, loia::move(val));
        ASSERT_TRUE(inserted);
        val_ptrs[i] = &it->second;
        entry_ptrs[i] = &(*it);
    }
    EXPECT_EQ(m.size(), 12000U);

    // Erase half of them (all even keys) — surviving odd keys MUST NOT MOVE.
    for (int i = 0; i < 12000; i += 2) {
        ASSERT_EQ(m.erase(i), 1U);
        val_ptrs.erase(i);
        entry_ptrs.erase(i);
    }
    EXPECT_EQ(m.size(), 6000U);

    // Insert 6,000 more entries (reusing freelist slots AND allocating new segments).
    for (int i = 20000; i < 26000; ++i) {
        auto [it, inserted] = m.try_emplace(i, "new_entry_after_erase");
        ASSERT_TRUE(inserted);
        val_ptrs[i] = &it->second;
        entry_ptrs[i] = &(*it);
    }
    EXPECT_EQ(m.size(), 12000U);

    // Verify EVERY surviving pointer & entry address is identical!
    for (const auto &[k, expected_ptr] : val_ptrs) {
        auto it = m.find(k);
        ASSERT_NE(it, m.end());
        EXPECT_EQ(&it->second, expected_ptr) << "Value address moved for key=" << k;
        EXPECT_EQ(&(*it), entry_ptrs.at(k)) << "Entry address moved for key=" << k;
    }
}

TEST(SegmentedHashMapTest, SparseSegmentIterationNonMovableCopyMoveAndClear) {
    // Non-movable values constructed directly in place inside segments.
    loia::SegmentedHashMap<int, NonMovableVal> nm;
    for (int i = 0; i < 200; ++i) {
        auto [it, ok] = nm.try_emplace(i, i, i * 10);
        ASSERT_TRUE(ok);
        EXPECT_EQ(it->second.a, i);
        EXPECT_EQ(it->second.b, i * 10);
    }
    EXPECT_EQ(nm.size(), 200U);

    // Sparse segment traversal: create 5 segments (320 entries), empty segments 0, 2, 4 completely,
    // leave 2 entries in segment 1 and 1 entry in segment 3.
    loia::SegmentedHashMap<int, int> sparse;
    for (int i = 0; i < 320; ++i) {
        sparse.emplace(i, i * 2);
    }
    for (int i = 0; i < 320; ++i) {
        if (i != 70 && i != 127 && i != 200) {
            ASSERT_EQ(sparse.erase(i), 1U);
        }
    }
    EXPECT_EQ(sparse.size(), 3U);
    EXPECT_EQ(std::distance(sparse.cbegin(), sparse.cend()), 3);

    int seen_count = 0;
    int seen_sum = 0;
    for (auto it = sparse.begin(); it != sparse.end(); ++it) {
        EXPECT_TRUE(it != sparse.cend());
        seen_sum += it->first;
        ++seen_count;
    }
    EXPECT_EQ(seen_count, 3);
    EXPECT_EQ(seen_sum, 70 + 127 + 200);

    // Postfix increment & erase(it) advancing through sparse segments.
    auto it = sparse.begin();
    auto old_it = it++;
    EXPECT_NE(old_it, it);
    sparse.erase(sparse.cbegin(), sparse.cend());
    EXPECT_TRUE(sparse.empty());
    EXPECT_EQ(sparse.begin(), sparse.end());

    // Move-only Box<int> + lifecycle tracking + copy/move/clear/reuse.
    TrackedObj::reset();
    {
        loia::SegmentedHashMap<loia::String, TrackedObj> sm;
        for (int i = 0; i < 150; ++i) {
            loia::String k("seg_key_");
            k.push_back(static_cast<char>('0' + (i / 100)));
            k.push_back(static_cast<char>('0' + ((i / 10) % 10)));
            k.push_back(static_cast<char>('0' + (i % 10)));
            sm.try_emplace(loia::move(k), i, loia::StrView("tracked_payload_past_sso_limit"));
        }
        EXPECT_EQ(TrackedObj::live, 150);

        // Transparent lookup.
        EXPECT_TRUE(sm.contains(loia::StrView("seg_key_042")));
        EXPECT_EQ(sm.at("seg_key_042").id, 42);

        // Copy & order-independent equality.
        loia::SegmentedHashMap<loia::String, TrackedObj> copy_sm(sm);
        EXPECT_EQ(copy_sm, sm);
        EXPECT_EQ(TrackedObj::live, 300);

        // Copy assignment & self-assignment.
        const auto &copy_ref = copy_sm;
        copy_sm = copy_ref;
        EXPECT_EQ(copy_sm.size(), 150U);

        // Clear & reuse.
        sm.clear();
        EXPECT_TRUE(sm.empty());
        EXPECT_EQ(sm.begin(), sm.end());
        EXPECT_EQ(TrackedObj::live, 150);

        sm.try_emplace(loia::StrView("reused"), 999, loia::StrView("fresh"));
        EXPECT_EQ(sm.size(), 1U);
        EXPECT_EQ(sm.at("reused").id, 999);

        // Move constructor & move assignment.
        loia::SegmentedHashMap<loia::String, TrackedObj> moved(loia::move(sm));
        EXPECT_TRUE(sm.empty());
        EXPECT_EQ(moved.size(), 1U);
        EXPECT_EQ(moved.at("reused").id, 999);
    }
    EXPECT_EQ(TrackedObj::live, 0);

    // Self-contained move assignment on SegmentedHashMap.
    {
        auto root = loia::make_box<RecursiveSegmentedNode>();
        root->label = 1;
        auto child = loia::make_box<RecursiveSegmentedNode>();
        child->label = 2;
        auto grand = loia::make_box<RecursiveSegmentedNode>();
        grand->label = 3;
        child->children.emplace(30, loia::move(grand));
        root->children.emplace(20, loia::move(child));
        root->children = loia::move(root->children.at(20)->children);
        EXPECT_EQ(root->children.size(), 1U);
        EXPECT_EQ(root->children.at(30)->label, 3);
    }
}

TEST(SegmentedHashSetTest, PointerStabilityTransparentAndErase) {
    loia::SegmentedHashSet<loia::String> s;
    std::unordered_map<std::string, const loia::String *> ptrs;

    for (int i = 0; i < 500; ++i) {
        std::string key = "seg_set_key_" + std::to_string(i);
        auto [it, ok] = s.emplace(loia::StrView(key));
        ASSERT_TRUE(ok);
        ptrs[key] = &(*it);
    }
    EXPECT_EQ(s.size(), 500U);

    // Erase evens via erase_if.
    const loia::usize erased = s.erase_if([](const loia::String &k) {
        const char last = k.back();
        return (last - '0') % 2 == 0;
    });
    EXPECT_EQ(erased, 250U);

    for (int i = 1; i < 500; i += 2) {
        std::string key = "seg_set_key_" + std::to_string(i);
        auto it = s.find(std::string_view(key));
        ASSERT_NE(it, s.end());
        EXPECT_EQ(&(*it), ptrs.at(key));
    }

    loia::SegmentedHashSet<loia::String> s_copy(s);
    EXPECT_EQ(s, s_copy);
    EXPECT_EQ(std::distance(s.cbegin(), s.cend()), 250);
}

TEST(SegmentedHashMapTest, RandomizedDifferentialFuzz20kWithStability) {
    loia::Xoshiro256 rng(0x9876543210fedcbaULL);
    loia::SegmentedHashMap<int, int> got;
    std::unordered_map<int, int> ref;
    std::unordered_map<int, const int *> ptrs;
    loia::SegmentedHashSet<int> got_set;
    std::unordered_set<int> ref_set;

    constexpr int kKeyRange = 500;
    for (int step = 0; step < 20000; ++step) {
        const int op = static_cast<int>(rng.uniform_u64(10));
        const int k = static_cast<int>(rng.uniform_u64(kKeyRange));
        const int v = static_cast<int>(rng.next_u64() & 0xffffU);

        if (op < 3) {
            auto [it_g, ok_g] = got.try_emplace(k, v);
            auto [it_r, ok_r] = ref.try_emplace(k, v);
            ASSERT_EQ(ok_g, ok_r);
            ASSERT_EQ(it_g->second, it_r->second);
            if (ok_g) {
                ptrs[k] = &it_g->second;
            } else {
                ASSERT_EQ(&it_g->second, ptrs.at(k));
            }
            ASSERT_EQ(got_set.insert(k).second, ref_set.insert(k).second);
        } else if (op < 5) {
            auto [it_g, ok_g] = got.insert_or_assign(k, v);
            auto [it_r, ok_r] = ref.insert_or_assign(k, v);
            ASSERT_EQ(ok_g, ok_r);
            ASSERT_EQ(it_g->second, it_r->second);
            if (ok_g) {
                ptrs[k] = &it_g->second;
            } else {
                ASSERT_EQ(&it_g->second, ptrs.at(k));
            }
        } else if (op == 5) {
            const bool existed = ref.contains(k);
            got[k] = v;
            ref[k] = v;
            if (!existed) {
                ptrs[k] = &got.at(k);
            } else {
                ASSERT_EQ(&got.at(k), ptrs.at(k));
            }
        } else if (op < 8) {
            ASSERT_EQ(got.erase(k), ref.erase(k));
            ptrs.erase(k);
            ASSERT_EQ(got_set.erase(k), ref_set.erase(k));
        } else if (op == 8) {
            auto it_g = got.find(k);
            auto it_r = ref.find(k);
            ASSERT_EQ(it_g == got.end(), it_r == ref.end());
            if (it_g != got.end()) {
                ASSERT_EQ(it_g->second, it_r->second);
                ASSERT_EQ(&it_g->second, ptrs.at(k));
            }
            ASSERT_EQ(got_set.contains(k), ref_set.contains(k));
        } else {
            if (step % 2500 == 0) {
                got.rehash(static_cast<loia::usize>(rng.uniform_u64(128)));
            } else if (step % 4000 == 0) {
                got.clear();
                ref.clear();
                ptrs.clear();
                got_set.clear();
                ref_set.clear();
            } else if (!got.empty()) {
                const int target_k = got.begin()->first;
                got.erase(got.begin());
                ref.erase(target_k);
                ptrs.erase(target_k);
            }
        }
        ASSERT_EQ(got.size(), ref.size());
        ASSERT_EQ(got_set.size(), ref_set.size());
    }

    ASSERT_EQ(got.size(), ref.size());
    for (const auto &[k, v] : ref) {
        ASSERT_TRUE(got.contains(k));
        ASSERT_EQ(got.at(k), v);
        ASSERT_EQ(&got.at(k), ptrs.at(k));
    }
    for (const auto &k : ref_set) {
        ASSERT_TRUE(got_set.contains(k));
    }
}

TEST(HashMapTest, NanLoadFactorAndBareSubscript) {
    // Bare operator[] without using return value must not warn under -Werror.
    loia::HashMap<int, int> m;
    m[42];
    EXPECT_TRUE(m.contains(42));
    EXPECT_EQ(m.at(42), 0);

    loia::SegmentedHashMap<int, int> sm;
    sm[42];
    EXPECT_TRUE(sm.contains(42));
    EXPECT_EQ(sm.at(42), 0);

    // Stateless lambda hasher move-assignment compiles and is noexcept.
    auto lambda_hash = [](int v) noexcept { return loia::hash_u64(static_cast<loia::u64>(v) ^ 0x55ULL); };
    using LambdaMap = loia::HashMap<int, int, decltype(lambda_hash)>;
    static_assert(loia::is_nothrow_move_constructible_v<LambdaMap>);
    static_assert(loia::is_nothrow_move_assignable_v<LambdaMap>);
    LambdaMap lm1;
    LambdaMap lm2;
    lm1.emplace(1, 10);
    lm2 = loia::move(lm1);
    EXPECT_EQ(lm2.at(1), 10);

    // NaN and out-of-range load factors must never invoke float-to-int UB.
    const loia::f32 nan_f = loia::quiet_nan<loia::f32>();
    const loia::f32 inf_f = loia::infinity<loia::f32>();
    m.max_load_factor(nan_f);
    EXPECT_FLOAT_EQ(m.max_load_factor(), 0.8f);
    m.max_load_factor(-nan_f);
    EXPECT_FLOAT_EQ(m.max_load_factor(), 0.8f);
    m.max_load_factor(-inf_f);
    EXPECT_FLOAT_EQ(m.max_load_factor(), 0.05f);
    m.max_load_factor(inf_f);
    EXPECT_FLOAT_EQ(m.max_load_factor(), 0.95f);
    m.max_load_factor(nan_f);
    EXPECT_FLOAT_EQ(m.max_load_factor(), 0.8f);
    for (int i = 0; i < 64; ++i) {
        m.insert_or_assign(i, i * 2);
    }
    EXPECT_EQ(m.size(), 64U);
    EXPECT_EQ(m.at(63), 126);

    sm.max_load_factor(nan_f);
    EXPECT_FLOAT_EQ(sm.max_load_factor(), 0.8f);
    sm.max_load_factor(-1.0f);
    EXPECT_FLOAT_EQ(sm.max_load_factor(), 0.05f);
    sm.max_load_factor(2.0f);
    EXPECT_FLOAT_EQ(sm.max_load_factor(), 0.95f);
    sm.max_load_factor(nan_f);
    EXPECT_FLOAT_EQ(sm.max_load_factor(), 0.8f);
    for (int i = 0; i < 64; ++i) {
        sm.insert_or_assign(i, i * 3);
    }
    EXPECT_EQ(sm.size(), 64U);
    EXPECT_EQ(sm.at(63), 189);

    loia::HashMap<int, int> empty_m;
    empty_m.max_load_factor(nan_f);
    EXPECT_FLOAT_EQ(empty_m.max_load_factor(), 0.8f);
    empty_m.emplace(1, 2);
    EXPECT_EQ(empty_m.at(1), 2);
}

#if defined(__cpp_exceptions)
namespace {

struct CountingThrowingHash {
    static inline int calls = 0;
    static inline int throw_at = -1;

    static void reset(int at = -1) noexcept {
        calls = 0;
        throw_at = at;
    }

    [[nodiscard]] loia::u64 operator()(int x) const {
        ++calls;
        if (throw_at > 0 && calls == throw_at) {
            throw 99;
        }
        return loia::hash_u64(static_cast<loia::u64>(x));
    }
};

struct ThrowingMoveAssignVal {
    static inline int live = 0;
    static inline bool throw_on_move_assign = false;

    int val = 0;

    ThrowingMoveAssignVal() noexcept { ++live; }

    explicit ThrowingMoveAssignVal(int v) noexcept : val(v) { ++live; }

    ThrowingMoveAssignVal(const ThrowingMoveAssignVal &o) : val(o.val) { ++live; }

    // Intentionally non-noexcept so DenseHashCore takes the move-assign swap-remove path.
    ThrowingMoveAssignVal(ThrowingMoveAssignVal &&o) noexcept(false) : val(o.val) { ++live; }

    ThrowingMoveAssignVal &operator=(const ThrowingMoveAssignVal &o) {
        val = o.val;
        return *this;
    }

    ThrowingMoveAssignVal &operator=(ThrowingMoveAssignVal &&o) {
        if (throw_on_move_assign) {
            throw 77;
        }
        val = o.val;
        return *this;
    }

    ~ThrowingMoveAssignVal() noexcept { --live; }
};

} // namespace

TEST(HashMapTest, ThrowingHasherDuringDenseEraseLeavesTableConsistent) {
    TrackedObj::reset();
    {
        CountingThrowingHash::reset();
        loia::HashMap<int, TrackedObj, CountingThrowingHash> m;
        m.try_emplace(10, 100, loia::StrView("ten_long_payload_for_heap_allocation"));
        m.try_emplace(20, 200, loia::StrView("twenty_long_payload_for_heap_allocation"));
        m.try_emplace(30, 300, loia::StrView("thirty_long_payload_for_heap_allocation"));
        ASSERT_EQ(TrackedObj::live, 3);

        // Erase non-last key (10): call #1 hashes key 10, call #2 hashes moved-back key 30.
        CountingThrowingHash::reset(2);
        bool caught = false;
        try {
            loia::ignore = m.erase(10);
        } catch (int e) {
            caught = (e == 99);
        }
        EXPECT_TRUE(caught);
        CountingThrowingHash::reset();

        // Strong guarantee: table is untouched and every bucket points in-bounds.
        EXPECT_EQ(m.size(), 3U);
        EXPECT_EQ(TrackedObj::live, 3);
        EXPECT_EQ(m.at(10).id, 100);
        EXPECT_EQ(m.at(20).id, 200);
        EXPECT_EQ(m.at(30).id, 300);

        // Same check for iterator erase of non-last entry.
        CountingThrowingHash::reset(2);
        caught = false;
        try {
            loia::ignore = m.erase(m.cbegin());
        } catch (int e) {
            caught = (e == 99);
        }
        EXPECT_TRUE(caught);
        CountingThrowingHash::reset();

        EXPECT_EQ(m.size(), 3U);
        EXPECT_EQ(TrackedObj::live, 3);
        EXPECT_EQ(m.at(10).id, 100);
        EXPECT_EQ(m.at(20).id, 200);
        EXPECT_EQ(m.at(30).id, 300);

        // Normal erase after disarming works cleanly.
        EXPECT_EQ(m.erase(10), 1U);
        EXPECT_EQ(m.size(), 2U);
        EXPECT_FALSE(m.contains(10));
        EXPECT_EQ(m.at(20).id, 200);
        EXPECT_EQ(m.at(30).id, 300);
    }
    EXPECT_EQ(TrackedObj::live, 0);

    // Throwing value move-assignment during non-last dense erase leaves buckets & keys consistent.
    ThrowingMoveAssignVal::live = 0;
    ThrowingMoveAssignVal::throw_on_move_assign = false;
    {
        loia::HashMap<int, ThrowingMoveAssignVal> vm;
        vm.try_emplace(1, 10);
        vm.try_emplace(2, 20);
        vm.try_emplace(3, 30);
        ASSERT_EQ(ThrowingMoveAssignVal::live, 3);

        ThrowingMoveAssignVal::throw_on_move_assign = true;
        bool caught = false;
        try {
            loia::ignore = vm.erase(1);
        } catch (int e) {
            caught = (e == 77);
        }
        EXPECT_TRUE(caught);
        ThrowingMoveAssignVal::throw_on_move_assign = false;

        EXPECT_EQ(vm.size(), 3U);
        EXPECT_EQ(ThrowingMoveAssignVal::live, 3);
        EXPECT_EQ(vm.at(1).val, 10);
        EXPECT_EQ(vm.at(2).val, 20);
        EXPECT_EQ(vm.at(3).val, 30);

        EXPECT_EQ(vm.erase(1), 1U);
        EXPECT_EQ(vm.size(), 2U);
        EXPECT_EQ(vm.at(2).val, 20);
        EXPECT_EQ(vm.at(3).val, 30);
    }
    EXPECT_EQ(ThrowingMoveAssignVal::live, 0);
}

TEST(HashMapTest, ThrowingFunctorMoveCtorPreservesSourceWithoutLeaks) {
    // Dense HashMap with throwing hasher move ctor.
    TrackedObj::reset();
    ThrowingMoveCtorHash::throw_on_move = false;
    ThrowingMoveCtorEq::throw_on_move = false;
    {
        loia::HashMap<int, TrackedObj, ThrowingMoveCtorHash, ThrowingMoveCtorEq> src;
        for (int i = 0; i < 80; ++i) {
            src.try_emplace(i, i, loia::StrView("dense_move_ctor_payload_over_sso_limit"));
        }
        ASSERT_EQ(TrackedObj::live, 80);

        ThrowingMoveCtorHash::throw_on_move = true;
        bool caught_hash = false;
        try {
            loia::HashMap<int, TrackedObj, ThrowingMoveCtorHash, ThrowingMoveCtorEq> dst(loia::move(src));
            (void) dst;
        } catch (int e) {
            caught_hash = (e == 1);
        }
        ThrowingMoveCtorHash::throw_on_move = false;
        EXPECT_TRUE(caught_hash);
        EXPECT_EQ(src.size(), 80U);
        EXPECT_EQ(TrackedObj::live, 80);
        for (int i = 0; i < 80; ++i) {
            EXPECT_EQ(src.at(i).id, i);
        }

        // Now hasher move succeeds, eq move throws.
        ThrowingMoveCtorEq::throw_on_move = true;
        bool caught_eq = false;
        try {
            loia::HashMap<int, TrackedObj, ThrowingMoveCtorHash, ThrowingMoveCtorEq> dst(loia::move(src));
            (void) dst;
        } catch (int e) {
            caught_eq = (e == 2);
        }
        ThrowingMoveCtorEq::throw_on_move = false;
        EXPECT_TRUE(caught_eq);
        EXPECT_EQ(src.size(), 80U);
        EXPECT_EQ(TrackedObj::live, 80);
        for (int i = 0; i < 80; ++i) {
            EXPECT_EQ(src.at(i).id, i);
        }
    }
    EXPECT_EQ(TrackedObj::live, 0);

    // SegmentedHashMap with throwing hasher and eq move ctors (spanning multiple 64-slot segments).
    TrackedObj::reset();
    {
        loia::SegmentedHashMap<int, TrackedObj, ThrowingMoveCtorHash, ThrowingMoveCtorEq> src;
        for (int i = 0; i < 150; ++i) {
            src.try_emplace(i, i, loia::StrView("segmented_move_ctor_payload_over_sso_limit"));
        }
        ASSERT_EQ(TrackedObj::live, 150);

        ThrowingMoveCtorHash::throw_on_move = true;
        bool caught_hash = false;
        try {
            loia::SegmentedHashMap<int, TrackedObj, ThrowingMoveCtorHash, ThrowingMoveCtorEq> dst(loia::move(src));
            (void) dst;
        } catch (int e) {
            caught_hash = (e == 1);
        }
        ThrowingMoveCtorHash::throw_on_move = false;
        EXPECT_TRUE(caught_hash);
        EXPECT_EQ(src.size(), 150U);
        EXPECT_EQ(TrackedObj::live, 150);
        for (int i = 0; i < 150; ++i) {
            EXPECT_EQ(src.at(i).id, i);
        }

        ThrowingMoveCtorEq::throw_on_move = true;
        bool caught_eq = false;
        try {
            loia::SegmentedHashMap<int, TrackedObj, ThrowingMoveCtorHash, ThrowingMoveCtorEq> dst(loia::move(src));
            (void) dst;
        } catch (int e) {
            caught_eq = (e == 2);
        }
        ThrowingMoveCtorEq::throw_on_move = false;
        EXPECT_TRUE(caught_eq);
        EXPECT_EQ(src.size(), 150U);
        EXPECT_EQ(TrackedObj::live, 150);
        for (int i = 0; i < 150; ++i) {
            EXPECT_EQ(src.at(i).id, i);
        }
    }
    EXPECT_EQ(TrackedObj::live, 0);
}
#endif

} // namespace
