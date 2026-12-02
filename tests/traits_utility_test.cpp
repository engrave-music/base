#include <functional>

#include <base/traits.h>
#include <base/types.h>
#include <base/utility.h>
#include <gtest/gtest.h>

namespace {

struct BaseType {};

struct DerivedType : BaseType {};

struct UnrelatedType {};

enum class Color : base::u16 { Red = 1, Green = 7, Blue = 42 };
enum class SignedColor : base::i16 { Neg = -5, Zero = 0, Pos = 5 };

enum UnscopedEnum { UnscopedA = -1, UnscopedB = 1 };

struct SampleObj {
    int value = 10;

    int add(int x) { return value + x; }

    int mul(int x) const noexcept { return value * x; }
};

struct MoveOnly {
    int v;

    explicit MoveOnly(int x) : v(x) {}

    MoveOnly(const MoveOnly &) = delete;
    MoveOnly &operator=(const MoveOnly &) = delete;

    MoveOnly(MoveOnly &&o) noexcept : v(base::exchange(o.v, -1)) {}

    MoveOnly &operator=(MoveOnly &&o) noexcept {
        v = base::exchange(o.v, -1);
        return *this;
    }
};

struct ThrowingMove {
    ThrowingMove() = default;

    ThrowingMove(const ThrowingMove &) {}

    ThrowingMove(ThrowingMove &&) {}
};

// Compile-time checks for traits.h.
static_assert(base::SameAs<base::remove_cvref_t<const volatile int &>, int>);
static_assert(base::SameAs<base::remove_cvref_t<int &&>, int>);
static_assert(base::SameAs<base::remove_reference_t<int &>, int>);
static_assert(base::SameAs<base::conditional_t<true, int, double>, int>);
static_assert(base::SameAs<base::conditional_t<false, int, double>, double>);
static_assert(base::SameAs<base::enable_if_t<true, long>, long>);
static_assert(base::SameAs<base::decay_t<int[4]>, int *>);
static_assert(base::SameAs<base::decay_t<const int &>, int>);
static_assert(base::SameAs<base::decay_t<int(double)>, int (*)(double)>);
static_assert(base::SameAs<base::underlying_type_t<Color>, base::u16>);

static_assert(base::DerivedFrom<DerivedType, BaseType>);
static_assert(!base::DerivedFrom<BaseType, DerivedType>);
static_assert(!base::DerivedFrom<UnrelatedType, BaseType>);
static_assert(base::ConvertibleTo<DerivedType *, BaseType *>);
static_assert(!base::ConvertibleTo<BaseType *, DerivedType *>);
static_assert(base::Integral<int>);
static_assert(base::SignedIntegral<base::i64>);
static_assert(base::UnsignedIntegral<base::u64>);
static_assert(!base::Integral<double>);
static_assert(base::FloatingPoint<float>);
static_assert(base::FloatingPoint<double>);
static_assert(base::Enum<Color>);
static_assert(!base::Enum<int>);

// is_signed_v / is_unsigned_v must be false for enums and non-arithmetic types.
static_assert(base::is_signed_v<int>);
static_assert(base::is_signed_v<double>);
static_assert(!base::is_signed_v<unsigned int>);
static_assert(!base::is_signed_v<bool>);
static_assert(!base::is_signed_v<Color>);
static_assert(!base::is_signed_v<SignedColor>);
static_assert(!base::is_signed_v<UnscopedEnum>);
static_assert(!base::is_signed_v<SampleObj>);

static_assert(base::is_unsigned_v<unsigned int>);
static_assert(base::is_unsigned_v<bool>);
static_assert(!base::is_unsigned_v<int>);
static_assert(!base::is_unsigned_v<double>);
static_assert(!base::is_unsigned_v<Color>);
static_assert(!base::is_unsigned_v<SignedColor>);
static_assert(!base::is_unsigned_v<UnscopedEnum>);
static_assert(!base::is_unsigned_v<SampleObj>);

// is_scalar_v and pointer-width integer aliases.
static_assert(base::is_scalar_v<int>);
static_assert(base::is_scalar_v<const double>);
static_assert(base::is_scalar_v<Color>);
static_assert(base::is_scalar_v<const SignedColor>);
static_assert(base::is_scalar_v<int *>);
static_assert(base::is_scalar_v<const void *const>);
static_assert(base::is_scalar_v<base::nullptr_t>);
static_assert(base::is_scalar_v<int SampleObj::*>);
static_assert(base::is_scalar_v<int (SampleObj::*)(int)>);
static_assert(!base::is_scalar_v<SampleObj>);
static_assert(!base::is_scalar_v<int[4]>);
static_assert(!base::is_scalar_v<int &>);
static_assert(!base::is_scalar_v<void>);
static_assert(!base::is_scalar_v<void()>);

static_assert(sizeof(base::uptr) == sizeof(void *));
static_assert(sizeof(base::iptr) == sizeof(void *));
static_assert(base::UnsignedIntegral<base::uptr>);
static_assert(base::SignedIntegral<base::iptr>);

// base::types namespace aliases match base:: top-level aliases and exact widths.
static_assert(base::SameAs<base::types::i8, base::i8> && sizeof(base::types::i8) == 1 && base::SignedIntegral<base::types::i8>);
static_assert(base::SameAs<base::types::i16, base::i16> && sizeof(base::types::i16) == 2 && base::SignedIntegral<base::types::i16>);
static_assert(base::SameAs<base::types::i32, base::i32> && sizeof(base::types::i32) == 4 && base::SignedIntegral<base::types::i32>);
static_assert(base::SameAs<base::types::i64, base::i64> && sizeof(base::types::i64) == 8 && base::SignedIntegral<base::types::i64>);
static_assert(base::SameAs<base::types::u8, base::u8> && sizeof(base::types::u8) == 1 && base::UnsignedIntegral<base::types::u8>);
static_assert(base::SameAs<base::types::u16, base::u16> && sizeof(base::types::u16) == 2 && base::UnsignedIntegral<base::types::u16>);
static_assert(base::SameAs<base::types::u32, base::u32> && sizeof(base::types::u32) == 4 && base::UnsignedIntegral<base::types::u32>);
static_assert(base::SameAs<base::types::u64, base::u64> && sizeof(base::types::u64) == 8 && base::UnsignedIntegral<base::types::u64>);
static_assert(base::SameAs<base::types::isize, base::isize> && base::SameAs<base::ptrdiff_t, base::isize>);
static_assert(base::SameAs<base::types::usize, base::usize> && base::SameAs<base::size_t, base::usize>);
static_assert(base::SameAs<base::types::iptr, base::iptr> && base::SameAs<base::types::uptr, base::uptr>);
static_assert(base::SameAs<base::types::f32, base::f32> && sizeof(base::types::f32) == 4 && base::FloatingPoint<base::types::f32>);
static_assert(base::SameAs<base::types::f64, base::f64> && sizeof(base::types::f64) == 8 && base::FloatingPoint<base::types::f64>);

constexpr base::types::i32 test_using_namespace_types() {
    using namespace base::types;
    i8 a = -1;
    u16 b = 10;
    i32 c = static_cast<i32>(a) + static_cast<i32>(b);
    f32 d = 2.0f;
    f64 e = 3.0;
    usize u = 4;
    isize s = -2;
    return c + static_cast<i32>(d) + static_cast<i32>(e) + static_cast<i32>(u) + static_cast<i32>(s);
}

static_assert(test_using_namespace_types() == 16);

static_assert(base::is_trivially_copyable_v<int>);
static_assert(base::is_trivially_destructible_v<int>);
static_assert(base::is_trivially_copy_constructible_v<int>);
static_assert(base::is_trivially_move_constructible_v<int>);
static_assert(base::is_nothrow_move_constructible_v<MoveOnly>);
static_assert(!base::is_copy_constructible_v<MoveOnly>);
static_assert(!base::is_nothrow_move_constructible_v<ThrowingMove>);
static_assert(!base::is_trivially_copyable_v<ThrowingMove>);

// Invoke trait checks across free functions, lambdas, member pointers, and ref wrappers.
using AddFn = int (SampleObj::*)(int);
using MulFn = int (SampleObj::*)(int) const noexcept;
using ValMem = int SampleObj::*;

static_assert(base::is_invocable_v<AddFn, SampleObj &, int>);
static_assert(!base::is_invocable_v<AddFn, const SampleObj &, int>);
static_assert(base::is_invocable_r_v<long, AddFn, SampleObj &, int>);
static_assert(!base::is_nothrow_invocable_r_v<int, AddFn, SampleObj &, int>);
static_assert(base::is_nothrow_invocable_r_v<int, MulFn, const SampleObj &, int>);
static_assert(base::is_nothrow_invocable_r_v<int, MulFn, const SampleObj *, int>);
static_assert(base::is_nothrow_invocable_r_v<int, MulFn, std::reference_wrapper<const SampleObj>, int>);
static_assert(base::SameAs<base::invoke_result_t<ValMem, SampleObj &>, int &>);
static_assert(base::SameAs<base::invoke_result_t<ValMem, const SampleObj &>, const int &>);

// Pair triviality & constexpr checks.
static_assert(base::is_trivially_copyable_v<base::Pair<int, double>>);

constexpr int constexpr_utility_suite() {
    int a = 3;
    int b = 9;
    base::swap(a, b);
    int old = base::exchange(a, 100);
    base::Pair p{1, 2};
    base::Pair q{1, 5};
    int res = (a == 100 && b == 3 && old == 9 && p < q && p != q) ? 1 : 0;
    base::ignore = a;
    base::ignore = 42;
    base::ignore = base::ignore = p;
    static_assert(noexcept(base::ignore = a));
    res += static_cast<int>(base::to_underlying(Color::Blue));
    int deferred = 0;
    {
        base::Defer d([&] { deferred += 10; });
        base::Defer dismissed([&] { deferred += 1000; });
        dismissed.dismiss();
    }
    return res + deferred;
}

static_assert(constexpr_utility_suite() == 53);

// bit_cast constexpr checks and constraints.
static_assert(base::bit_cast<base::u32>(1.0f) == 0x3f800000u);
static_assert(base::bit_cast<float>(0x3f800000u) == 1.0f);
static_assert(base::bit_cast<base::u64>(-0.0) == 0x8000000000000000ULL);

template <class To, class From>
concept CanBitCast = requires(const From &f) { base::bit_cast<To>(f); };

static_assert(CanBitCast<base::u32, float>);
static_assert(!CanBitCast<base::u64, float>);
static_assert(!CanBitCast<base::u32, MoveOnly>);

TEST(TraitsUtilityTest, MoveForwardExchangeSwap) {
    MoveOnly a(10);
    MoveOnly b(20);
    base::swap(a, b);
    EXPECT_EQ(a.v, 20);
    EXPECT_EQ(b.v, 10);

    MoveOnly c = base::exchange(a, MoveOnly(99));
    EXPECT_EQ(c.v, 20);
    EXPECT_EQ(a.v, 99);

    int arr1[3] = {1, 2, 3};
    int arr2[3] = {4, 5, 6};
    base::swap(arr1, arr2);
    EXPECT_EQ(arr1[0], 4);
    EXPECT_EQ(arr1[2], 6);
    EXPECT_EQ(arr2[0], 1);
    EXPECT_EQ(arr2[2], 3);
}

TEST(TraitsUtilityTest, PairOperationsAndStructuredBindings) {
    base::Pair p1{2, 10};
    base::Pair p2{2, 20};
    base::Pair p3{3, 1};
    EXPECT_LT(p1, p2);
    EXPECT_LT(p2, p3);
    EXPECT_GT(p3, p1);
    EXPECT_LE(p1, p1);
    EXPECT_GE(p1, p1);
    EXPECT_NE(p1, p2);

    base::swap(p1, p3);
    auto [k, v] = p1;
    EXPECT_EQ(k, 3);
    EXPECT_EQ(v, 1);
}

TEST(TraitsUtilityTest, DeferRunsInReverseOrderAndSupportsMoveDismiss) {
    int log = 0;
    {
        base::Defer d1([&] { log = log * 10 + 1; });
        base::Defer d2([&] { log = log * 10 + 2; });
        base::Defer d3 = base::make_defer([&] { log = log * 10 + 3; });
        base::Defer d3_moved = base::move(d3);
        EXPECT_FALSE(d3.active());
        EXPECT_TRUE(d3_moved.active());

        base::Defer skipped([&] { log = -999; });
        skipped.dismiss();
        EXPECT_FALSE(skipped.active());
    }
    EXPECT_EQ(log, 321);
}

TEST(TraitsUtilityTest, InvokeMemberPointersAndRefWrapper) {
    SampleObj obj{7};
    EXPECT_EQ(base::invoke(&SampleObj::add, obj, 5), 12);
    EXPECT_EQ(base::invoke(&SampleObj::mul, &obj, 6), 42);
    EXPECT_EQ(base::invoke(&SampleObj::mul, std::cref(obj), 3), 21);
    EXPECT_EQ(base::invoke(&SampleObj::value, obj), 7);
    base::invoke(&SampleObj::value, obj) = 19;
    EXPECT_EQ(obj.value, 19);
}

TEST(TraitsUtilityTest, IgnoreAndConstructDestroyAt) {
    MoveOnly m(77);
    base::ignore = m;
    base::ignore = MoveOnly(88);
    EXPECT_EQ(m.v, 77);

    struct Tracked {
        int *counter;
        int val;

        Tracked(int *c, int v) noexcept : counter(c), val(v) { ++(*counter); }

        ~Tracked() { --(*counter); }
    };

    int alive = 0;
    alignas(Tracked) unsigned char buf[sizeof(Tracked)];
    Tracked *p = base::construct_at(reinterpret_cast<Tracked *>(buf), &alive, 123);
    EXPECT_EQ(alive, 1);
    EXPECT_EQ(p->val, 123);
    base::destroy_at(p);
    EXPECT_EQ(alive, 0);

    alignas(int) unsigned char const_buf[sizeof(int)];
    const int *cp = base::construct_at(reinterpret_cast<const int *>(const_buf), 456);
    EXPECT_EQ(*cp, 456);
    base::destroy_at(cp);
}

} // namespace
