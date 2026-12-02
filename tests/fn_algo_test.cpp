#include <algorithm>
#include <cstddef>
#include <functional>
#include <vector>

#include <base/algo.h>
#include <base/array.h>
#include <base/fn.h>
#include <base/str_view.h>
#include <gtest/gtest.h>

namespace {

// FnRef and niche Optional<FnRef> size and triviality guarantees.
static_assert(sizeof(base::FnRef<void()>) == 2 * sizeof(void *));
static_assert(sizeof(base::FnRef<int(int, int) const noexcept>) == 2 * sizeof(void *));
static_assert(base::is_trivially_copyable_v<base::FnRef<void()>>);
static_assert(base::is_trivially_copyable_v<base::FnRef<int(int) const noexcept>>);
static_assert(base::TriviallyRelocatable<base::FnRef<void()>>);
static_assert(sizeof(base::Optional<base::FnRef<void()>>) == 2 * sizeof(void *));
static_assert(sizeof(base::Optional<base::FnRef<int(int, int) const noexcept>>) == 2 * sizeof(void *));
static_assert(base::is_trivially_copyable_v<base::Optional<base::FnRef<void()>>>);
static_assert(base::is_trivially_copyable_v<base::Optional<base::FnRef<int(int, int) const noexcept>>>);
static_assert(base::TriviallyRelocatable<base::Optional<base::FnRef<void()>>>);

template <class T>
concept CanBoolConvert = requires(const T &x) { static_cast<bool>(x); };

template <class T>
concept CanEqNullptr = requires(const T &x) { x == nullptr; };

// Non-null FnRef rejects default construction, nullptr, bool conversion, and null equality.
static_assert(!base::is_default_constructible_v<base::FnRef<void()>>);
static_assert(!base::is_constructible_v<base::FnRef<void()>, base::nullptr_t>);
static_assert(!base::is_assignable_v<base::FnRef<int(int)> &, base::nullptr_t>);
static_assert(!CanBoolConvert<base::FnRef<void()>>);
static_assert(!CanEqNullptr<base::FnRef<void()>>);
static_assert(CanBoolConvert<base::Optional<base::FnRef<void()>>>);
static_assert(!base::is_constructible_v<base::Optional<base::FnRef<int(int)>>, base::nullptr_t>);
static_assert(!base::is_assignable_v<base::Optional<base::FnRef<int(int)>> &, base::nullptr_t>);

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

// Assignment from arbitrary callable or nullptr is deleted to prevent accidental dangling rebind.
static_assert(!base::is_assignable_v<base::FnRef<int(int)>, MutableOnly &>);
static_assert(!base::is_assignable_v<base::FnRef<int(int)>, base::nullptr_t>);

constexpr int free_add(int a, int b) noexcept { return a + b; }

struct Widget {
    int scale = 3;

    int apply(int x) { return scale * x; }

    int apply_const(int x) const noexcept { return scale * x + 1; }
};

// Compile-time null nontype function/member pointers are rejected for non-null FnRef.
static_assert(!base::is_constructible_v<base::FnRef<int(Widget &, int)>, base::NontypeT<static_cast<int (Widget::*)(int)>(nullptr)>>);
static_assert(!base::is_constructible_v<base::FnRef<int(int, int)>, base::NontypeT<static_cast<int (*)(int, int)>(nullptr)>>);

// Raw member pointers (rvalue, lvalue, and reference_wrapper) must be rejected by FnRef(F&&) (C++26 P0792R14).
static_assert(!base::is_constructible_v<base::FnRef<int(Widget &, int)>, decltype(&Widget::apply)>);
static_assert(!base::is_constructible_v<base::FnRef<int(Widget &, int)>, decltype(&Widget::apply) &>);
static_assert(!base::is_constructible_v<base::FnRef<int(const Widget &, int) const noexcept>, decltype(&Widget::apply_const)>);
static_assert(!base::is_constructible_v<base::FnRef<int(const Widget &, int) const noexcept>, decltype(&Widget::apply_const) &>);
static_assert(!base::is_constructible_v<base::FnRef<int &(Widget &) const noexcept>, decltype(&Widget::scale)>);
static_assert(!base::is_constructible_v<base::FnRef<int &(Widget &) const noexcept>, decltype(&Widget::scale) &>);
static_assert(!base::is_constructible_v<base::FnRef<int(Widget &, int)>, std::reference_wrapper<decltype(&Widget::apply)>>);

template <class T>
struct CustomRefWrap {
    using type = T;
    T *ptr;

    constexpr T &get() const noexcept { return *ptr; }

    constexpr operator T &() const noexcept { return *ptr; }
};

template <class Opt, class U>
concept CanFnValueOr = requires(const Opt &o, U &&u) { o.value_or(base::forward<U>(u)); };

template <class Opt, class F>
concept CanFnValueOrElse = requires(const Opt &o, F &&f) { o.value_or_else(base::forward<F>(f)); };

struct CapturingClosure {
    int k = 1;

    int operator()(int x) const noexcept { return x + k; }
};

struct ReturnsClosureByValue {
    int k = 2;

    CapturingClosure operator()() const noexcept { return CapturingClosure{k}; }
};

struct ReturnsClosureRef {
    CapturingClosure *target;

    CapturingClosure &operator()() const noexcept { return *target; }
};

struct ReturnsFnRef {
    CapturingClosure *target;

    base::FnRef<int(int) const noexcept> operator()() const noexcept { return *target; }
};

struct ReturnsFnPtr {
    int (*operator()() const noexcept)(int, int) noexcept { return &free_add; }
};

// Optional<FnRef>::value_or / value_or_else reject by-value prvalue closures that would dangle on return.
static_assert(!CanFnValueOr<base::Optional<base::FnRef<int(int)>>, CapturingClosure>);
static_assert(!CanFnValueOr<base::Optional<base::FnRef<int(int)>>, CapturingClosure &&>);
static_assert(CanFnValueOr<base::Optional<base::FnRef<int(int)>>, CapturingClosure &>);
static_assert(CanFnValueOr<base::Optional<base::FnRef<int(int)>>, base::FnRef<int(int)>>);
static_assert(CanFnValueOr<base::Optional<base::FnRef<int(int, int)>>, int (*)(int, int) noexcept>);
static_assert(!CanFnValueOrElse<base::Optional<base::FnRef<int(int)>>, ReturnsClosureByValue>);
static_assert(CanFnValueOrElse<base::Optional<base::FnRef<int(int)>>, ReturnsClosureRef>);
static_assert(CanFnValueOrElse<base::Optional<base::FnRef<int(int)>>, ReturnsFnRef>);
static_assert(CanFnValueOrElse<base::Optional<base::FnRef<int(int, int)>>, ReturnsFnPtr>);

consteval int consteval_optional_fn_ref_checks() {
    base::Optional<base::FnRef<int(int, int) const noexcept>> empty;
    if (empty.has_value() || static_cast<bool>(empty) || empty != base::nullopt) return -1;

    base::Optional<base::FnRef<int(int, int) const noexcept>> opt(base::nontype<&free_add>);
    if (!opt.has_value() || !opt || opt == base::nullopt) return -2;
    const int sum = (*opt)(3, 4);
    if (sum != 7) return -3;

    // Qualifier-relaxing Optional<FnRef> conversion.
    base::Optional<base::FnRef<int(int, int)>> relaxed = opt;
    if (!relaxed || (*relaxed)(10, 20) != 30) return -4;

    auto taken = opt.take();
    if (opt.has_value() || !taken || (*taken)(1, 2) != 3) return -5;

    opt.emplace(base::nontype<&free_add>);
    if (!opt) return -6;
    opt.reset();
    if (opt.has_value()) return -7;
    return sum + (*relaxed)(10, 20);
}

static_assert(consteval_optional_fn_ref_checks() == 37);

TEST(FnRefTest, FreeFunctionsLambdasAndQualifierRebind) {
    base::FnRef<int(int, int) const noexcept> f_cn = free_add;
    EXPECT_EQ(f_cn(4, 5), 9);

    // Direct rebind to relaxed qualifiers preserves exact call semantics.
    base::FnRef<int(int, int) const> f_c = f_cn;
    base::FnRef<int(int, int) noexcept> f_n = f_cn;
    base::FnRef<int(int, int)> f_plain = f_cn;
    EXPECT_EQ(f_c(2, 3), 5);
    EXPECT_EQ(f_n(6, 7), 13);
    EXPECT_EQ(f_plain(10, 20), 30);

    // Function pointer (including prvalue address-of) binds without dangling.
    base::FnRef<int(int, int) const noexcept> f_ptr = &free_add;
    EXPECT_EQ(f_ptr(8, 9), 17);

    // Stateful mutable lambda.
    int acc = 0;
    auto lam = [&acc](int d) {
        acc += d;
        return acc;
    };
    base::FnRef<int(int)> f_lam = lam;
    EXPECT_EQ(f_lam(3), 3);
    EXPECT_EQ(f_lam(4), 7);

    // Swap two FnRefs.
    int other_acc = 100;
    auto lam2 = [&other_acc](int d) {
        other_acc += d;
        return other_acc;
    };
    base::FnRef<int(int)> f_lam2 = lam2;
    base::swap(f_lam, f_lam2);
    EXPECT_EQ(f_lam(5), 105);
    EXPECT_EQ(f_lam2(5), 12);
}

TEST(FnRefTest, NicheOptionalFnRefCallbacks) {
    auto invoke_opt = [](base::Optional<base::FnRef<int(int)>> cb, int x) -> int {
        if (!cb) return -1;
        return (*cb)(x);
    };

    EXPECT_EQ(invoke_opt(base::nullopt, 5), -1);
    EXPECT_EQ(invoke_opt({}, 5), -1);
    EXPECT_EQ(invoke_opt([](int x) { return x * 3; }, 7), 21);

    int factor = 4;
    auto scale = [&factor](int x) { return x * factor; };
    base::Optional<base::FnRef<int(int)>> opt = scale;
    ASSERT_TRUE(opt.has_value());
    EXPECT_NE(opt, base::nullopt);
    EXPECT_EQ((*opt)(6), 24);
    EXPECT_EQ(opt.value()(7), 28);
    EXPECT_EQ(opt->operator()(8), 32);

    // Optional<FnRef> from free function, stricter FnRef, and nontype.
    base::Optional<base::FnRef<int(int, int) const noexcept>> opt_free = free_add;
    ASSERT_TRUE(opt_free);
    EXPECT_EQ((*opt_free)(2, 9), 11);

    base::Optional<base::FnRef<int(int, int)>> opt_relaxed = *opt_free;
    ASSERT_TRUE(opt_relaxed);
    EXPECT_EQ((*opt_relaxed)(5, 6), 11);

    Widget w{5};
    base::Optional<base::FnRef<int(int)>> opt_nt(base::nontype<&Widget::apply>, w);
    ASSERT_TRUE(opt_nt);
    EXPECT_EQ((*opt_nt)(4), 20);

    base::Optional<base::FnRef<int(int)>> opt_nt_ptr(base::nontype<&Widget::apply>, &w);
    ASSERT_TRUE(opt_nt_ptr);
    EXPECT_EQ((*opt_nt_ptr)(3), 15);

    auto taken = opt.take();
    EXPECT_FALSE(opt.has_value());
    EXPECT_EQ(opt, base::nullopt);
    ASSERT_TRUE(taken.has_value());
    EXPECT_EQ((*taken)(5), 20);

    // value_or, value_or_else, and monadic ops.
    auto fallback_fn = [](int x) { return x + 100; };
    EXPECT_EQ(opt.value_or(fallback_fn)(5), 105);
    EXPECT_EQ(opt.value_or_else([&] { return base::FnRef<int(int)>(scale); })(5), 20);
    EXPECT_EQ(taken.transform([](base::FnRef<int(int)> f) { return f(9); }), 36);
    EXPECT_EQ(opt.and_then([](base::FnRef<int(int)> f) { return base::Optional<int>(f(1)); }), base::nullopt);
    auto recovered = opt.or_else([&] { return base::Optional<base::FnRef<int(int)>>(fallback_fn); });
    ASSERT_TRUE(recovered);
    EXPECT_EQ((*recovered)(7), 107);

    // Optional<T>::transform returning FnRef produces niche Optional<FnRef>.
    base::Optional<int> trigger = 1;
    auto transformed_cb = trigger.transform([&](int) { return base::FnRef<int(int)>(scale); });
    ASSERT_TRUE(transformed_cb);
    EXPECT_EQ((*transformed_cb)(3), 12);
}

TEST(FnRefTest, MemberPointersViaNontypeBinding) {
    Widget w{5};

    // Unbound compile-time nontype member function pointers.
    base::FnRef<int(Widget &, int)> f_pm(base::nontype<&Widget::apply>);
    base::FnRef<int(const Widget &, int) const noexcept> f_pmc(base::nontype<&Widget::apply_const>);
    EXPECT_EQ(f_pm(w, 4), 20);
    EXPECT_EQ(f_pmc(w, 4), 21);

    // Unbound and bound compile-time nontype member data pointers.
    base::FnRef<int &(Widget &) const noexcept> f_data(base::nontype<&Widget::scale>);
    EXPECT_EQ(f_data(w), 5);
    f_data(w) = 8;
    EXPECT_EQ(w.scale, 8);

    base::FnRef<int &() noexcept> f_bound_data(base::nontype<&Widget::scale>, w);
    EXPECT_EQ(f_bound_data(), 8);
    f_bound_data() = 9;
    EXPECT_EQ(w.scale, 9);

    base::FnRef<const int &() const noexcept> f_bound_cdata(base::nontype<&Widget::scale>, w);
    EXPECT_EQ(f_bound_cdata(), 9);

    // Bound compile-time nontype member function pointers (ref & ptr).
    base::FnRef<int(int) const noexcept> nt_bound_ref(base::nontype<&Widget::apply_const>, w);
    EXPECT_EQ(nt_bound_ref(3), 28);

    base::FnRef<int(int)> nt_bound_ptr(base::nontype<&Widget::apply>, &w);
    EXPECT_EQ(nt_bound_ptr(3), 27);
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

// Unsafe C++98 3-iterator equal overloads must not exist.
template <class It>
concept CanEqual3 = requires(It a, It b, It c) { base::equal(a, b, c); };

template <class It>
concept CanEqual3Pred = requires(It a, It b, It c) { base::equal(a, b, c, [](int x, int y) { return x == y; }); };

static_assert(!CanEqual3<const int *>);
static_assert(!CanEqual3Pred<const int *>);

// Constexpr algorithm verification.
constexpr bool constexpr_algo_checks() {
    if (base::min(5, 2) != 2 || base::max(5, 2) != 5) return false;
    if (base::clamp(-5, 0, 10) != 0 || base::clamp(15, 0, 10) != 10 || base::clamp(4, 0, 10) != 4) return false;

    base::Array<int, 20> arr = {19, 3, 17, 1, 15, 5, 13, 7, 11, 9, 18, 2, 16, 4, 14, 6, 12, 8, 10, 0};
    base::sort(arr.as_span());
    for (base::usize i = 0; i < arr.size(); ++i) {
        if (arr[i] != static_cast<int>(i)) return false;
    }
    if (!base::contains(arr.as_span(), 11) || base::contains(arr.as_span(), 99)) return false;
    if (base::find(arr.as_span(), 7) != &arr[7]) return false;
    if (base::find_if(arr.as_span(), [](int x) { return x > 18; }) != &arr[19]) return false;
    if (base::find_index(arr.as_span(), 0) != 0u) return false;
    if (base::find_index(arr.as_span(), 7) != 7u) return false;
    if (base::find_index(arr.as_span(), 99).has_value()) return false;
    if (base::find_index_if(arr.as_span(), [](int x) { return x > 18; }) != 19u) return false;
    if (base::find_index_if(arr.as_span(), [](int x) { return x > 100; }).has_value()) return false;
    const auto arr_copy = arr;
    if (!base::equal(arr.as_span(), arr_copy.as_span())) return false;
    if (!base::equal(arr.span(), arr_copy.span())) return false;
    if (base::equal(arr.as_span(), arr_copy.as_span().first(5))) return false;
    if (!base::equal(arr.as_span().first(4), base::Span<const int>(arr_copy.data(), 4), [](int a, int b) { return a == b; })) return false;

    // Array::get returns Optional<T &> / Optional<const T &>.
    base::Optional<int &> g0 = arr.get(0);
    base::Optional<const int &> cg19 = arr_copy.get(19);
    if (!g0 || *g0 != 0 || !cg19 || *cg19 != 19 || arr.get(20).has_value() || arr_copy.get(20).has_value()) return false;
    *g0 = 100;
    if (arr[0] != 100) return false;
    *g0 = 0;
    base::Array<int, 0> zero_arr{};
    if (zero_arr.get(0).has_value() || !zero_arr.span().empty()) return false;
    base::reverse(arr.as_span());
    if (arr[0] != 19 || arr[19] != 0) return false;
    base::stable_sort(arr.as_span());
    if (arr[0] != 0 || arr[19] != 19) return false;
    base::reverse(arr.begin(), arr.end());
    if (arr[0] != 19 || arr[19] != 0) return false;

    // Constexpr Less on same-array pointers.
    if (!base::Less{}(&arr[0], &arr[1]) || base::Less{}(&arr[1], &arr[0]) || base::Less{}(&arr[0], &arr[0])) return false;

    // Constexpr insertion_sort & stable_sort (both in-place and scratch-buffer).
    base::Array<base::Pair<int, int>, 20> pairs{};
    for (int i = 0; i < 20; ++i) {
        pairs[static_cast<base::usize>(i)] = {19 - (i % 5), i};
    }
    auto by_first = [](const base::Pair<int, int> &a, const base::Pair<int, int> &b) { return a.first < b.first; };

    auto p_ins = pairs;
    base::insertion_sort(p_ins.begin(), p_ins.end(), by_first);
    for (base::usize i = 1; i < p_ins.size(); ++i) {
        if (p_ins[i].first < p_ins[i - 1].first) return false;
        if (p_ins[i].first == p_ins[i - 1].first && p_ins[i].second <= p_ins[i - 1].second) return false;
    }

    auto p_inplace = pairs;
    base::stable_sort(p_inplace.begin(), p_inplace.end(), by_first);
    for (base::usize i = 0; i < p_inplace.size(); ++i) {
        if (p_inplace[i] != p_ins[i]) return false;
    }

    auto p_scratch_src = pairs;
    base::Array<base::Pair<int, int>, 20> scratch{};
    base::stable_sort(p_scratch_src.begin(), p_scratch_src.end(), scratch.begin(), by_first);
    for (base::usize i = 0; i < p_scratch_src.size(); ++i) {
        if (p_scratch_src[i] != p_ins[i]) return false;
    }
    return true;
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
    EXPECT_TRUE(base::equal(a.as_span(), b.as_span()));
    EXPECT_FALSE(base::equal(a.as_span(), b.as_span().first(6)));
    EXPECT_TRUE(base::equal(a.as_span(), b.as_span(), [](int x, int y) { return x == y; }));

    EXPECT_EQ(base::find_index(a.as_span(), 2), 1u);
    EXPECT_EQ(base::find_index(a.as_span(), 9), 6u);
    EXPECT_EQ(base::find_index(a.as_span(), 42), base::nullopt);
    EXPECT_EQ(base::find_index_if(a.as_span(), [](int x) { return x > 5; }), 5u);
    EXPECT_EQ(base::find_index_if(a.as_span(), [](int x) { return x < 0; }), base::nullopt);
    base::Span<const int> empty_span{};
    EXPECT_EQ(base::find_index(empty_span, 1), base::nullopt);
    EXPECT_EQ(base::find_index_if(empty_span, [](int) { return true; }), base::nullopt);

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

TEST(AlgoTest, LessStrictTotalOrderOnUnrelatedPointers) {
    int a = 1;
    int b = 2;
    int c = 3;
    int *null_p = nullptr;
    const int *ca = &a;

    base::Less less{};
    // Irreflexivity.
    EXPECT_FALSE(less(&a, &a));
    EXPECT_FALSE(less(&a, ca));
    EXPECT_FALSE(less(ca, &a));
    EXPECT_FALSE(less(null_p, null_p));

    // Trichotomy & asymmetry across unrelated objects and nullptr.
    int *ptrs[] = {null_p, &a, &b, &c};
    for (int *p : ptrs) {
        for (int *q : ptrs) {
            if (p == q) {
                EXPECT_FALSE(less(p, q));
                EXPECT_FALSE(less(q, p));
            } else {
                EXPECT_NE(less(p, q), less(q, p));
            }
        }
    }

    // Transitivity: sorting unrelated pointers with base::Less produces a valid strict total order.
    base::Array<int *, 4> arr = {&c, &a, null_p, &b};
    base::sort(arr.begin(), arr.end());
    EXPECT_EQ(arr[0], nullptr);
    for (base::usize i = 1; i < arr.size(); ++i) {
        EXPECT_TRUE(less(arr[i - 1], arr[i]));
        EXPECT_FALSE(less(arr[i], arr[i - 1]));
    }

    // Multiple inheritance: pointer adjustment via composite pointer type preserves equivalence.
    struct B1 {
        int x = 1;
    };

    struct B2 {
        int y = 2;
    };

    struct Derived : B1, B2 {};

    Derived d;
    B2 *pb2 = &d;
    Derived *pd = &d;
    EXPECT_EQ(pb2, pd);
    EXPECT_FALSE(less(pb2, pd));
    EXPECT_FALSE(less(pd, pb2));
}

TEST(AlgoTest, InsertionSortAndStableSortPreserveRelativeOrder) {
    struct Item {
        int key;
        int seq;

        bool operator==(const Item &) const = default;
    };

    auto by_key = [](const Item &a, const Item &b) { return a.key < b.key; };

    auto check_size = [&](base::usize n) {
        std::vector<Item> src(n);
        base::u64 state = 0x123456789abcdef0ULL ^ n;
        for (base::usize i = 0; i < n; ++i) {
            state = state * 6364136223846793005ULL + 1442695040888963407ULL;
            src[i] = {static_cast<int>((state >> 33) % 17) - 8, static_cast<int>(i)};
        }

        std::vector<Item> expected = src;
        std::stable_sort(expected.begin(), expected.end(), by_key);

        // In-place stable_sort.
        std::vector<Item> inplace = src;
        base::stable_sort(inplace.begin(), inplace.end(), by_key);
        EXPECT_EQ(inplace, expected) << "in-place stable_sort mismatch for n=" << n;

        // Scratch-buffer stable_sort.
        std::vector<Item> buffered = src;
        std::vector<Item> scratch(n);
        base::stable_sort(buffered.begin(), buffered.end(), scratch.begin(), by_key);
        EXPECT_EQ(buffered, expected) << "scratch stable_sort mismatch for n=" << n;

        if (n <= 64) {
            std::vector<Item> ins = src;
            base::insertion_sort(ins.begin(), ins.end(), by_key);
            EXPECT_EQ(ins, expected) << "insertion_sort mismatch for n=" << n;
        }
    };

    for (base::usize n : {0u, 1u, 2u, 3u, 15u, 16u, 17u, 31u, 32u, 33u, 64u, 255u, 512u, 2048u}) {
        check_size(n);
    }

    // Default-comparator overloads (2-arg in-place, 3-arg scratch, 2-arg insertion_sort).
    std::vector<int> v1 = {5, 1, 4, 2, 3, 2, 5, 0, -1, 9, 8, 7, 6, 3, 1, 2, 4, 5};
    std::vector<int> v2 = v1;
    std::vector<int> v3 = v1;
    std::vector<int> sc(v1.size());
    std::vector<int> gold = v1;
    std::stable_sort(gold.begin(), gold.end());

    base::stable_sort(v1.begin(), v1.end());
    base::stable_sort(v2.begin(), v2.end(), sc.begin());
    base::insertion_sort(v3.begin(), v3.end());
    EXPECT_EQ(v1, gold);
    EXPECT_EQ(v2, gold);
    EXPECT_EQ(v3, gold);

    // Move-only elements in both scratch and in-place stable_sort.
    struct MoveItem {
        int key;
        int seq;

        MoveItem() noexcept : key(0), seq(0) {}

        MoveItem(int k, int s) noexcept : key(k), seq(s) {}

        MoveItem(const MoveItem &) = delete;
        MoveItem &operator=(const MoveItem &) = delete;
        MoveItem(MoveItem &&) noexcept = default;
        MoveItem &operator=(MoveItem &&) noexcept = default;
    };

    auto by_move_key = [](const MoveItem &a, const MoveItem &b) { return a.key < b.key; };

    std::vector<MoveItem> m1;
    std::vector<MoveItem> m2;
    for (int i = 0; i < 40; ++i) {
        int k = (i * 7) % 5;
        m1.emplace_back(k, i);
        m2.emplace_back(k, i);
    }
    std::vector<MoveItem> mscratch(m1.size());
    base::stable_sort(m1.begin(), m1.end(), mscratch.begin(), by_move_key);
    base::stable_sort(m2.begin(), m2.end(), by_move_key);
    for (base::usize i = 0; i < m1.size(); ++i) {
        EXPECT_EQ(m1[i].key, m2[i].key);
        EXPECT_EQ(m1[i].seq, m2[i].seq);
        if (i > 0) {
            EXPECT_LE(m1[i - 1].key, m1[i].key);
            if (m1[i - 1].key == m1[i].key) {
                EXPECT_LT(m1[i - 1].seq, m1[i].seq);
            }
        }
    }
}

struct AdlSwapItem {
    int key = 0;
    int *swap_count = nullptr;

    constexpr bool operator<(const AdlSwapItem &other) const noexcept { return key < other.key; }

    friend constexpr void swap(AdlSwapItem &a, AdlSwapItem &b) noexcept {
        if (a.swap_count) ++(*a.swap_count);
        const int tmp = a.key;
        a.key = b.key;
        b.key = tmp;
    }
};

constexpr int constexpr_adl_swap_check() {
    int swaps = 0;
    base::Array<AdlSwapItem, 4> arr = {{
        AdlSwapItem{4, &swaps},
        AdlSwapItem{1, &swaps},
        AdlSwapItem{3, &swaps},
        AdlSwapItem{2, &swaps},
    }};
    base::reverse(arr.begin(), arr.end());
    if (arr[0].key != 2 || arr[3].key != 4) return -1;
    return swaps;
}

static_assert(constexpr_adl_swap_check() == 2);

TEST(AlgoTest, AdlSwapDispatchesToHiddenFriendAndAvoidsStdAmbiguity) {
    int swaps = 0;
    std::vector<AdlSwapItem> v;
    for (int i = 0; i < 40; ++i) {
        v.push_back(AdlSwapItem{(i * 13) % 40, &swaps});
    }

    // base::reverse must invoke hidden friend swap.
    swaps = 0;
    base::reverse(v.begin(), v.end());
    EXPECT_EQ(swaps, 20);

    // base::sort (>16 elements triggers introsort partitioning & swaps) must invoke hidden friend swap.
    swaps = 0;
    base::sort(v.begin(), v.end());
    EXPECT_GT(swaps, 0);
    for (base::usize i = 1; i < v.size(); ++i) {
        EXPECT_LE(v[i - 1].key, v[i].key);
    }

    // base::stable_sort (in-place merge uses rotate_range/reverse & 2-element swaps) must invoke hidden friend swap.
    base::reverse(v.begin(), v.end());
    swaps = 0;
    base::stable_sort(v.begin(), v.end());
    EXPECT_GT(swaps, 0);
    for (base::usize i = 1; i < v.size(); ++i) {
        EXPECT_LE(v[i - 1].key, v[i].key);
    }

    // std:: type without specialized std::swap (std::byte) and base:: type without specialized swap (StrView)
    // must compile and sort without ambiguity.
    base::Array<std::byte, 4> bytes = {{std::byte{3}, std::byte{1}, std::byte{4}, std::byte{2}}};
    base::reverse(bytes.begin(), bytes.end());
    base::sort(bytes.begin(), bytes.end());
    EXPECT_EQ(bytes[0], std::byte{1});
    EXPECT_EQ(bytes[3], std::byte{4});

    base::Array<base::StrView, 3> views = {{"charlie", "alpha", "bravo"}};
    base::reverse(views.begin(), views.end());
    base::sort(views.begin(), views.end());
    EXPECT_EQ(views[0], "alpha");
    EXPECT_EQ(views[2], "charlie");
}

} // namespace
