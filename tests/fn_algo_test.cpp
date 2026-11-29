#include <algorithm>
#include <functional>
#include <vector>

#include <base/algo.h>
#include <base/array.h>
#include <base/fn.h>
#include <gtest/gtest.h>

namespace {

// FnRef size and triviality guarantees.
static_assert(sizeof(base::FnRef<void()>) == 2 * sizeof(void *));
static_assert(sizeof(base::FnRef<int(int, int) const noexcept>) == 2 * sizeof(void *));
static_assert(base::is_trivially_copyable_v<base::FnRef<void()>>);
static_assert(base::is_trivially_copyable_v<base::FnRef<int(int) const noexcept>>);

// Dangling reference from temporary must be rejected at compile time.
struct ReturnsValue {
    int operator()() const noexcept { return 42; }
};

static_assert(!base::is_constructible_v<base::FnRef<const int &()>, ReturnsValue &>);
static_assert(!base::is_constructible_v<base::FnRef<const int &() const noexcept>, ReturnsValue &>);

// Mutable-only functor rejected by const FnRef; throwing functor rejected by noexcept FnRef.
struct MutableOnly {
    int count = 0;

    int operator()(int x) {
        count += x;
        return count;
    }
};

static_assert(base::is_constructible_v<base::FnRef<int(int)>, MutableOnly &>);
static_assert(!base::is_constructible_v<base::FnRef<int(int) const>, MutableOnly &>);
static_assert(!base::is_constructible_v<base::FnRef<int(int) noexcept>, MutableOnly &>);

// Assignment from arbitrary callable is deleted to prevent accidental dangling rebind.
static_assert(!base::is_assignable_v<base::FnRef<int(int)>, MutableOnly &>);
static_assert(base::is_assignable_v<base::FnRef<int(int)>, base::nullptr_t>);

int free_add(int a, int b) noexcept { return a + b; }

struct Widget {
    int scale = 3;

    int apply(int x) { return scale * x; }

    int apply_const(int x) const noexcept { return scale * x + 1; }
};

template <class T>
struct CustomRefWrap {
    using type = T;
    T *ptr;

    constexpr T &get() const noexcept { return *ptr; }

    constexpr operator T &() const noexcept { return *ptr; }
};

TEST(FnRefTest, FreeFunctionsLambdasAndQualifierRebind) {
    base::FnRef<int(int, int) const noexcept> f_cn = free_add;
    EXPECT_TRUE(static_cast<bool>(f_cn));
    EXPECT_EQ(f_cn(4, 5), 9);

    // Direct rebind to relaxed qualifiers preserves exact call semantics.
    base::FnRef<int(int, int) const> f_c = f_cn;
    base::FnRef<int(int, int) noexcept> f_n = f_cn;
    base::FnRef<int(int, int)> f_plain = f_cn;
    EXPECT_EQ(f_c(2, 3), 5);
    EXPECT_EQ(f_n(6, 7), 13);
    EXPECT_EQ(f_plain(10, 20), 30);

    // Null function pointer produces empty FnRef.
    int (*null_fn)(int, int) noexcept = nullptr;
    base::FnRef<int(int, int) const noexcept> empty_fn = null_fn;
    EXPECT_FALSE(static_cast<bool>(empty_fn));

    // Reset via nullptr assignment.
    f_plain = nullptr;
    EXPECT_FALSE(static_cast<bool>(f_plain));

    // Stateful mutable lambda.
    int acc = 0;
    auto lam = [&acc](int d) {
        acc += d;
        return acc;
    };
    base::FnRef<int(int)> f_lam = lam;
    EXPECT_EQ(f_lam(3), 3);
    EXPECT_EQ(f_lam(4), 7);
}

TEST(FnRefTest, MemberPointersAndNontypeBinding) {
    Widget w{5};

    // Runtime member function pointers (both mutable and const noexcept).
    auto pm = &Widget::apply;
    auto pmc = &Widget::apply_const;
    base::FnRef<int(Widget &, int)> f_pm = pm;
    base::FnRef<int(const Widget &, int) const noexcept> f_pmc = pmc;
    EXPECT_EQ(f_pm(w, 4), 20);
    EXPECT_EQ(f_pmc(w, 4), 21);

    // Member data pointer.
    auto pdata = &Widget::scale;
    base::FnRef<int &(Widget &) const noexcept> f_data = pdata;
    EXPECT_EQ(f_data(w), 5);
    f_data(w) = 8;
    EXPECT_EQ(w.scale, 8);

    // Null member pointer -> empty FnRef.
    int (Widget::*null_pm)(int) = nullptr;
    base::FnRef<int(Widget &, int)> f_null_pm = null_pm;
    EXPECT_FALSE(static_cast<bool>(f_null_pm));

    // Compile-time nontype unbound & bound member function pointers.
    base::FnRef<int(const Widget &, int) const noexcept> nt_unbound(base::nontype<&Widget::apply_const>);
    EXPECT_EQ(nt_unbound(w, 2), 17);

    base::FnRef<int(int) const noexcept> nt_bound_ref(base::nontype<&Widget::apply_const>, w);
    EXPECT_EQ(nt_bound_ref(3), 25);

    base::FnRef<int(int)> nt_bound_ptr(base::nontype<&Widget::apply>, &w);
    EXPECT_EQ(nt_bound_ptr(3), 24);
}

TEST(FnRefTest, ReferenceWrapperUnwrappingWithoutFunctionalInHeader) {
    MutableOnly m{10};
    auto std_wrap = std::ref(m);
    base::FnRef<int(int)> f_std = std_wrap;
    EXPECT_EQ(f_std(5), 15);
    EXPECT_EQ(m.count, 15);

    CustomRefWrap<MutableOnly> custom_wrap{&m};
    base::FnRef<int(int)> f_custom = custom_wrap;
    EXPECT_EQ(f_custom(7), 22);
    EXPECT_EQ(m.count, 22);

    const auto const_lam = [](int x) noexcept { return x * 3; };
    base::FnRef<int(int) const noexcept> f_cref = std::cref(const_lam);
    EXPECT_EQ(f_cref(9), 27);
}

// Constexpr algorithm verification.
constexpr bool constexpr_algo_checks() {
    if (base::min(5, 2) != 2 || base::max(5, 2) != 5) return false;
    if (base::clamp(-5, 0, 10) != 0 || base::clamp(15, 0, 10) != 10 || base::clamp(4, 0, 10) != 4) return false;

    base::Array<int, 20> arr = {19, 3, 17, 1, 15, 5, 13, 7, 11, 9, 18, 2, 16, 4, 14, 6, 12, 8, 10, 0};
    base::sort(arr.begin(), arr.end());
    for (base::usize i = 0; i < arr.size(); ++i) {
        if (arr[i] != static_cast<int>(i)) return false;
    }
    base::reverse(arr.begin(), arr.end());
    return arr[0] == 19 && arr[19] == 0;
}

static_assert(constexpr_algo_checks());

TEST(AlgoTest, QueriesBoundsCopyFillReverseLexCompare) {
    base::Array<int, 7> a = {1, 2, 2, 2, 4, 7, 9};
    EXPECT_EQ(base::find(a.begin(), a.end(), 4) - a.begin(), 4);
    EXPECT_EQ(base::find(a.begin(), a.end(), 99), a.end());
    EXPECT_EQ(base::find_if(a.begin(), a.end(), [](int x) { return x > 5; }) - a.begin(), 5);
    EXPECT_TRUE(base::any_of(a.begin(), a.end(), [](int x) { return x == 7; }));
    EXPECT_TRUE(base::all_of(a.begin(), a.end(), [](int x) { return x > 0; }));
    EXPECT_TRUE(base::none_of(a.begin(), a.end(), [](int x) { return x < 0; }));
    EXPECT_EQ(base::count_if(a.begin(), a.end(), [](int x) { return x == 2; }), 3u);

    EXPECT_EQ(base::lower_bound(a.begin(), a.end(), 2) - a.begin(), 1);
    EXPECT_EQ(base::upper_bound(a.begin(), a.end(), 2) - a.begin(), 4);
    EXPECT_EQ(base::lower_bound(a.begin(), a.end(), 3) - a.begin(), 4);
    EXPECT_EQ(base::upper_bound(a.begin(), a.end(), 9) - a.begin(), 7);
    EXPECT_EQ(base::lower_bound(a.begin(), a.end(), 0) - a.begin(), 0);

    base::Array<int, 7> b{};
    base::copy(a.begin(), a.end(), b.begin());
    EXPECT_TRUE(base::equal(a.begin(), a.end(), b.begin(), b.end()));

    base::fill(b.begin(), b.end(), 5);
    EXPECT_TRUE(base::all_of(b.begin(), b.end(), [](int x) { return x == 5; }));

    base::Array<int, 3> x = {1, 2, 3};
    base::Array<int, 4> y = {1, 2, 3, 0};
    EXPECT_TRUE(base::lexicographical_compare(x.begin(), x.end(), y.begin(), y.end()));
    EXPECT_FALSE(base::lexicographical_compare(y.begin(), y.end(), x.begin(), x.end()));
}

TEST(AlgoTest, IntrosortMatchesStdSortAcrossPatterns) {
    auto verify = [](std::vector<int> data) {
        std::vector<int> expected = data;
        std::sort(expected.begin(), expected.end());
        base::sort(data.begin(), data.end());
        EXPECT_EQ(data, expected);
    };

    verify({});
    verify({42});
    verify({2, 1});
    verify({1, 2});
    verify({3, 1, 2});
    verify(std::vector<int>(100, 7)); // all equal

    // Already sorted and reverse sorted (larger than insertion threshold).
    std::vector<int> sorted(256);
    for (int i = 0; i < 256; ++i) sorted[i] = i;
    verify(sorted);
    std::vector<int> rev = sorted;
    base::reverse(rev.begin(), rev.end());
    verify(rev);

    // Organ-pipe pattern.
    std::vector<int> pipe(512);
    for (int i = 0; i < 256; ++i) {
        pipe[i] = i;
        pipe[511 - i] = i;
    }
    verify(pipe);

    // Deterministic LCG pseudo-random 2048 elements with duplicates.
    std::vector<int> rnd(2048);
    base::u64 state = 0x9e3779b97f4a7c15ULL;
    for (int &v : rnd) {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        v = static_cast<int>((state >> 33) % 500) - 250;
    }
    verify(rnd);

    // Custom descending comparator.
    base::sort(rnd.begin(), rnd.end(), [](int a, int b) { return a > b; });
    for (base::usize i = 1; i < rnd.size(); ++i) {
        EXPECT_GE(rnd[i - 1], rnd[i]);
    }

    // Move-only sorting.
    struct MoveKey {
        int key;

        explicit MoveKey(int k) : key(k) {}

        MoveKey(const MoveKey &) = delete;
        MoveKey &operator=(const MoveKey &) = delete;
        MoveKey(MoveKey &&) noexcept = default;
        MoveKey &operator=(MoveKey &&) noexcept = default;

        bool operator<(const MoveKey &o) const noexcept { return key < o.key; }
    };

    std::vector<MoveKey> mk;
    for (int i = 30; i >= 0; --i) mk.emplace_back(i * 3 % 11);
    base::sort(mk.begin(), mk.end());
    for (base::usize i = 1; i < mk.size(); ++i) {
        EXPECT_LE(mk[i - 1].key, mk[i].key);
    }
}

} // namespace
