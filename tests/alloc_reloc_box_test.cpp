#include <cstdint>
#include <cstring>
#include <functional>

#include <base/alloc.h>
#include <base/array.h>
#include <base/box.h>
#include <base/expected.h>
#include <base/fn.h>
#include <base/optional.h>
#include <base/string.h>
#include <base/traits.h>
#include <base/unique_fn.h>
#include <base/utility.h>
#include <base/vec.h>
#include <gtest/gtest.h>

namespace {

// Intrusive opt-in type (non-trivially-copyable because of custom move/dtor).
struct OptInReloc {
    using trivially_relocatable_self = OptInReloc;

    int value = 0;
    int *moves = nullptr;
    int *dtors = nullptr;

    OptInReloc(int v, int *m = nullptr, int *d = nullptr) noexcept : value(v), moves(m), dtors(d) {}

    OptInReloc(OptInReloc &&other) noexcept : value(other.value), moves(other.moves), dtors(other.dtors) {
        other.value = -1;
        other.dtors = nullptr;
        if (moves) ++(*moves);
    }

    OptInReloc(const OptInReloc &) = delete;
    OptInReloc &operator=(const OptInReloc &) = delete;
    OptInReloc &operator=(OptInReloc &&) = delete;

    ~OptInReloc() noexcept {
        if (dtors) ++(*dtors);
    }
};

// Derived from OptInReloc inherits trivially_relocatable_self = OptInReloc != DerivedFromOptIn.
struct DerivedFromOptIn : OptInReloc {
    int extra = 0;

    explicit DerivedFromOptIn(int v) noexcept : OptInReloc(v), extra(v + 1) {}
};

// Self-referential type that is NOT trivially relocatable.
struct SelfRef {
    int value = 0;
    int *self_ptr = nullptr;
    int *moves = nullptr;
    int *dtors = nullptr;

    SelfRef(int v, int *m = nullptr, int *d = nullptr) noexcept : value(v), self_ptr(&value), moves(m), dtors(d) {}

    SelfRef(SelfRef &&other) noexcept : value(other.value), self_ptr(&value), moves(other.moves), dtors(other.dtors) {
        other.value = -1;
        other.self_ptr = &other.value;
        other.dtors = nullptr;
        if (moves) ++(*moves);
    }

    SelfRef(const SelfRef &) = delete;
    SelfRef &operator=(const SelfRef &) = delete;
    SelfRef &operator=(SelfRef &&) = delete;

    ~SelfRef() noexcept {
        if (dtors) ++(*dtors);
    }

    bool valid() const noexcept { return self_ptr == &value; }
};

struct CustomDtorPod {
    int x = 0;

    ~CustomDtorPod() {}
};

struct CustomDtorEmpty {
    ~CustomDtorEmpty() {}
};

struct AggWithBox {
    int id;
    base::Box<int> payload;
};

struct AggWithArrayOfBox {
    base::Array<base::Box<int>, 3> items;
    double weight;
};

struct AggWithRawArrayOfBox {
    base::Box<int> items[3];
    double weight;
};

struct AggWithStringAndCustomDtor {
    base::String s;

    ~AggWithStringAndCustomDtor() {}
};

struct SelfRefBase {
    int x = 0;
    int *p = &x;
    SelfRefBase() = default;

    SelfRefBase(const SelfRefBase &o) : x(o.x), p(&x) {}

    SelfRefBase(SelfRefBase &&o) noexcept : x(o.x), p(&x) {}

    SelfRefBase &operator=(const SelfRefBase &o) {
        x = o.x;
        p = &x;
        return *this;
    }
};

struct DerivedSelfRef : SelfRefBase {
    int y = 0;
};

struct MultiArgSelfRefBase {
    int a;
    int b;
    int *p;

    MultiArgSelfRefBase(int a_, int b_) noexcept : a(a_), b(b_), p(&a) {}

    MultiArgSelfRefBase(const MultiArgSelfRefBase &o) noexcept : a(o.a), b(o.b), p(&a) {}

    MultiArgSelfRefBase(MultiArgSelfRefBase &&o) noexcept : a(o.a), b(o.b), p(&a) {}
};

struct DerivedSelfRefWithString : MultiArgSelfRefBase {
    base::String name;
};

struct EmptyCustomDtor {
    ~EmptyCustomDtor() {}
};

struct DerivedNonTrivEmpty : EmptyCustomDtor {
    base::Box<int> payload;
};

struct NoexceptCopyNonTrivDtor {
    int x = 0;
    NoexceptCopyNonTrivDtor() noexcept = default;

    NoexceptCopyNonTrivDtor(const NoexceptCopyNonTrivDtor &o) noexcept : x(o.x) {}

    NoexceptCopyNonTrivDtor(NoexceptCopyNonTrivDtor &&o) noexcept : x(o.x) {}

    ~NoexceptCopyNonTrivDtor() noexcept {}
};

struct AggNoexceptCopyCustomDtor {
    NoexceptCopyNonTrivDtor field;

    ~AggNoexceptCopyCustomDtor() noexcept {}
};

struct GoodRow {
    base::String name;
    base::Vec<int> ids;
    int flags;
};

struct GoodBox {
    int id;
    base::Box<int> payload;
};

struct AggWithNonReloc {
    int id;
    SelfRef ref;
};

struct AggWithRefMember {
    int &r;
    base::Box<int> payload;
};

struct AggNonDefaultCtorMember {
    OptInReloc a;
    int b;
};

struct ExternalOptIn {
    int x = 0;

    ExternalOptIn(ExternalOptIn &&other) noexcept : x(other.x) { other.x = 0; }

    ~ExternalOptIn() {}
};

struct alignas(64) OverAligned64 {
    int data[16];
};

struct LifecycleCounter {
    int id = 0;
    int *alive = nullptr;

    LifecycleCounter(int i, int *a) noexcept : id(i), alive(a) { ++(*alive); }

    LifecycleCounter(const LifecycleCounter &) = delete;
    LifecycleCounter &operator=(const LifecycleCounter &) = delete;

    ~LifecycleCounter() noexcept {
        if (alive) --(*alive);
    }
};

struct IncompleteType;

// Pimpl-style holder using niche-optimized Optional<Box<IncompleteType>> while IncompleteType is incomplete.
struct IncompleteHolder {
    base::Optional<base::Box<IncompleteType>> ptr;

    IncompleteHolder() noexcept = default;
    IncompleteHolder(IncompleteHolder &&) noexcept = default;
    ~IncompleteHolder();
    IncompleteHolder &operator=(IncompleteHolder &&) noexcept;
};

struct NonMovable {
    NonMovable() = default;
    NonMovable(const NonMovable &) = delete;
    NonMovable(NonMovable &&) = delete;
};

struct AggWithNonMovable {
    NonMovable nm;
};

union PodUnion {
    int a;
    double b;
};

union NonTrivialUnion {
    int a;
    base::Box<int> b;

    NonTrivialUnion() : a(0) {}

    ~NonTrivialUnion() {}
};

struct Polymorphic {
    virtual ~Polymorphic() = default;
    int x = 0;
};

struct ThrowingCtor {
    explicit ThrowingCtor(bool should_throw) {
        if (should_throw) throw 42;
    }
};

} // namespace

namespace base {

template <>
struct IsTriviallyRelocatable<ExternalOptIn> : true_type {};

template <>
struct IsTriviallyRelocatable<NoexceptCopyNonTrivDtor> : true_type {};

} // namespace base

// Static checks for concepts and IsTriviallyRelocatable resolution order.
static_assert(base::Movable<int>);
static_assert(base::NothrowMovable<int>);
static_assert(base::Copyable<int>);
static_assert(base::Relocatable<int>);

static_assert(base::Movable<base::Box<int>>);
static_assert(base::NothrowMovable<base::Box<int>>);
static_assert(!base::Copyable<base::Box<int>>);
static_assert(base::Relocatable<base::Box<int>>);

static_assert(!base::Movable<OptInReloc>); // move-assign deleted
static_assert(base::Relocatable<OptInReloc>);

static_assert(base::TriviallyRelocatable<int>);
static_assert(base::TriviallyRelocatable<const int>);
static_assert(base::TriviallyRelocatable<int *>);
static_assert(!base::TriviallyRelocatable<void>);
static_assert(!base::TriviallyRelocatable<int &>);
static_assert(!base::TriviallyRelocatable<int[]>);

// 1. Intrusive opt-in and inheritance safety.
static_assert(base::TriviallyRelocatable<OptInReloc>);
static_assert(!base::TriviallyRelocatable<DerivedFromOptIn>);

// External specialization.
static_assert(base::TriviallyRelocatable<ExternalOptIn>);

// 3. Bounded C-arrays.
static_assert(base::TriviallyRelocatable<int[4]>);
static_assert(base::TriviallyRelocatable<base::Box<int>[4]>);
static_assert(base::TriviallyRelocatable<const base::Box<int>[2][3]>);
static_assert(!base::TriviallyRelocatable<SelfRef[2]>);

// 4. Structured-bindable aggregates.
static_assert(base::TriviallyRelocatable<AggWithBox>);
static_assert(base::TriviallyRelocatable<AggWithArrayOfBox>);
static_assert(!base::TriviallyRelocatable<AggWithRawArrayOfBox>);
static_assert(base::TriviallyRelocatable<AggNonDefaultCtorMember>);
static_assert(base::TriviallyRelocatable<GoodRow>);
static_assert(base::TriviallyRelocatable<GoodBox>);
static_assert(!base::TriviallyRelocatable<AggWithStringAndCustomDtor>);
static_assert(!base::TriviallyRelocatable<DerivedSelfRef>);
static_assert(!base::TriviallyRelocatable<DerivedSelfRefWithString>);
static_assert(!base::TriviallyRelocatable<DerivedNonTrivEmpty>);
static_assert(!base::TriviallyRelocatable<AggNoexceptCopyCustomDtor>);
static_assert(!base::TriviallyRelocatable<SelfRef>);
static_assert(!base::TriviallyRelocatable<AggWithNonReloc>);
static_assert(!base::TriviallyRelocatable<CustomDtorPod>);
static_assert(!base::TriviallyRelocatable<CustomDtorEmpty>);
static_assert(!base::TriviallyRelocatable<AggWithRefMember>);
static_assert(!base::TriviallyRelocatable<NonMovable>);
static_assert(!base::TriviallyRelocatable<AggWithNonMovable>);
static_assert(base::TriviallyRelocatable<PodUnion>);
static_assert(!base::TriviallyRelocatable<NonTrivialUnion>);
static_assert(!base::TriviallyRelocatable<Polymorphic>);

// Built-in wrapper specializations.
static_assert(base::TriviallyRelocatable<base::Box<int>>);
static_assert(base::TriviallyRelocatable<base::Box<SelfRef>>);
static_assert(base::TriviallyRelocatable<base::Pair<int, base::Box<int>>>);
static_assert(!base::TriviallyRelocatable<base::Pair<int, SelfRef>>);
static_assert(!base::TriviallyRelocatable<base::Pair<int, int &>>);
static_assert(base::TriviallyRelocatable<base::Array<base::Box<int>, 4>>);
static_assert(base::TriviallyRelocatable<base::Array<SelfRef, 0>>);
static_assert(!base::TriviallyRelocatable<base::Array<SelfRef, 2>>);
static_assert(base::TriviallyRelocatable<base::Optional<base::Box<int>>>);
static_assert(!base::TriviallyRelocatable<base::Optional<SelfRef>>);
static_assert(base::TriviallyRelocatable<base::Expected<base::Box<int>, int>>);
static_assert(base::TriviallyRelocatable<base::Expected<void, base::Box<int>>>);
static_assert(!base::TriviallyRelocatable<base::Expected<SelfRef, int>>);
static_assert(!base::TriviallyRelocatable<base::Expected<int, SelfRef>>);
static_assert(!base::TriviallyRelocatable<base::Expected<void, SelfRef>>);
static_assert(base::TriviallyRelocatable<base::Unexpected<base::Box<int>>>);
static_assert(!base::TriviallyRelocatable<base::Unexpected<SelfRef>>);

static_assert(sizeof(base::Box<int>) == sizeof(int *));
static_assert(sizeof(base::Box<IncompleteType>) == sizeof(void *));
static_assert(sizeof(base::Optional<base::Box<int>>) == sizeof(void *));
static_assert(sizeof(base::Optional<base::Box<IncompleteType>>) == sizeof(void *));
static_assert(base::TriviallyRelocatable<base::Optional<base::Box<IncompleteType>>>);
static_assert(base::is_default_constructible_v<base::Optional<base::Box<IncompleteType>>>);
static_assert(!base::is_copy_constructible_v<base::Optional<base::Box<int>>>);
static_assert(base::is_move_constructible_v<base::Optional<base::Box<int>>>);

template <class T>
concept CanBoolConvert = requires(const T &x) { static_cast<bool>(x); };

template <class T>
concept CanReset = requires(T &x) { x.reset(); };

template <class T>
concept CanRelease = requires(T &x) { x.release(); };

template <class T>
concept CanEqNullptr = requires(const T &x) { x == nullptr; };

template <class T>
concept CanLvalueIntoRaw = requires(T &x) { x.into_raw(); };

template <class T>
concept CanRvalueIntoRaw = requires(T &&x) {
    { base::move(x).into_raw() };
};

template <class T>
concept CanEqSelf = requires(const T &a, const T &b) { a == b; };

// Non-null Box<T> rejects null / default construction, bool conversion, reset, release, and lvalue into_raw.
static_assert(!base::is_default_constructible_v<base::Box<int>>);
static_assert(!base::is_constructible_v<base::Box<int>, int *>);
static_assert(!base::is_constructible_v<base::Box<int>, base::nullptr_t>);
static_assert(!base::is_assignable_v<base::Box<int> &, base::nullptr_t>);
static_assert(!CanBoolConvert<base::Box<int>>);
static_assert(!CanReset<base::Box<int>>);
static_assert(!CanRelease<base::Box<int>>);
static_assert(!CanEqNullptr<base::Box<int>>);
static_assert(!CanLvalueIntoRaw<base::Box<int>>);
static_assert(CanRvalueIntoRaw<base::Box<int>>);

// Deep-const accessors on Box<T> and Box<const T> support.
static_assert(base::SameAs<decltype(base::declval<base::Box<int> &>().get()), int *>);
static_assert(base::SameAs<decltype(base::declval<const base::Box<int> &>().get()), const int *>);
static_assert(base::SameAs<decltype(*base::declval<base::Box<int> &>()), int &>);
static_assert(base::SameAs<decltype(*base::declval<const base::Box<int> &>()), const int &>);
static_assert(base::SameAs<decltype(base::declval<base::Box<int> &>().operator->()), int *>);
static_assert(base::SameAs<decltype(base::declval<const base::Box<int> &>().operator->()), const int *>);
static_assert(base::SameAs<decltype(base::declval<base::Box<const int> &>().get()), const int *>);
static_assert(base::SameAs<decltype(*base::declval<base::Box<const int> &>()), const int &>);
static_assert(sizeof(base::Optional<base::Box<const int>>) == sizeof(void *));

// Value equality on Box<T> is constrained on element equality.
static_assert(CanEqSelf<base::Box<int>>);
static_assert(!CanEqSelf<base::Box<LifecycleCounter>>);

static_assert(sizeof(base::UniqueFn<void()>) == 4 * sizeof(void *));
static_assert(!base::TriviallyRelocatable<base::UniqueFn<void()>>);
static_assert(!base::TriviallyRelocatable<base::UniqueFn<int(int) const noexcept>>);
static_assert(!base::Copyable<base::UniqueFn<void()>>);
static_assert(base::NothrowMovable<base::UniqueFn<void()>>);
static_assert(!base::is_constructible_v<base::UniqueFn<void()>, base::FnRef<void()>>);
static_assert(!base::is_constructible_v<base::UniqueFn<void()>, std::reference_wrapper<base::UniqueFn<void()>>>);

template <class T>
concept CanReallocArray = requires(T *p, base::usize n) { base::realloc_array<T>(p, n, n); };

template <class T>
concept CanAllocArray = requires(base::usize n) {
    { base::alloc_array<T>(n) } -> base::SameAs<T *>;
};

static_assert(CanReallocArray<int>);
static_assert(CanReallocArray<OptInReloc>);
static_assert(CanReallocArray<OverAligned64>);
static_assert(CanReallocArray<base::Box<int>>);
static_assert(!CanReallocArray<SelfRef>);
static_assert(!CanReallocArray<NonMovable>);
static_assert(!CanReallocArray<AggWithNonReloc>);
static_assert(CanAllocArray<SelfRef>);
static_assert(CanAllocArray<NonMovable>);

TEST(AllocTest, ZeroAndNullBehavior) {
    EXPECT_EQ(base::alloc_bytes(0), nullptr);
    EXPECT_EQ(base::alloc_bytes(0, 64), nullptr);
    base::free_bytes(nullptr);
    base::free_bytes(nullptr, 0, 64);

    void *p = base::realloc_bytes(nullptr, 0, 0);
    EXPECT_EQ(p, nullptr);

    void *p2 = base::realloc_bytes(nullptr, 0, 32);
    ASSERT_NE(p2, nullptr);
    std::memset(p2, 0x5A, 32);
    void *p3 = base::realloc_bytes(p2, 32, 0);
    EXPECT_EQ(p3, nullptr);
}

TEST(AllocTest, DefaultAlignedAllocReallocFree) {
    auto *p = static_cast<unsigned char *>(base::alloc_bytes(16));
    ASSERT_NE(p, nullptr);
    for (int i = 0; i < 16; ++i) p[i] = static_cast<unsigned char>(i + 1);

    auto *grown = static_cast<unsigned char *>(base::realloc_bytes(p, 16, 128));
    ASSERT_NE(grown, nullptr);
    for (int i = 0; i < 16; ++i) EXPECT_EQ(grown[i], static_cast<unsigned char>(i + 1));

    auto *shrunk = static_cast<unsigned char *>(base::realloc_bytes(grown, 128, 8));
    ASSERT_NE(shrunk, nullptr);
    for (int i = 0; i < 8; ++i) EXPECT_EQ(shrunk[i], static_cast<unsigned char>(i + 1));

    base::free_bytes(shrunk, 8);
}

TEST(AllocTest, OverAlignedAllocReallocFree) {
    constexpr base::usize align = 64;
    auto *p = static_cast<unsigned char *>(base::alloc_bytes(64, align));
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(p) % align, 0u);
    for (int i = 0; i < 64; ++i) p[i] = static_cast<unsigned char>(i ^ 0xA5);

    auto *grown = static_cast<unsigned char *>(base::realloc_bytes(p, 64, 256, align));
    ASSERT_NE(grown, nullptr);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(grown) % align, 0u);
    for (int i = 0; i < 64; ++i) EXPECT_EQ(grown[i], static_cast<unsigned char>(i ^ 0xA5));

    auto *shrunk = static_cast<unsigned char *>(base::realloc_bytes(grown, 256, 32, align));
    ASSERT_NE(shrunk, nullptr);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(shrunk) % align, 0u);
    for (int i = 0; i < 32; ++i) EXPECT_EQ(shrunk[i], static_cast<unsigned char>(i ^ 0xA5));

    // Free via realloc to 0.
    EXPECT_EQ(base::realloc_bytes(shrunk, 32, 0, align), nullptr);
}

TEST(AllocTest, TypedArrayWrappersAndOverflow) {
    EXPECT_EQ(base::alloc_array<int>(0), nullptr);

    // Overflow must return nullptr without allocating.
    constexpr base::usize huge = (~base::usize(0)) / sizeof(OverAligned64) + 1;
    EXPECT_EQ(base::alloc_array<OverAligned64>(huge), nullptr);

    OverAligned64 *arr = base::alloc_array<OverAligned64>(2);
    ASSERT_NE(arr, nullptr);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(arr) % 64u, 0u);
    arr[0].data[0] = 42;
    arr[1].data[15] = 99;

    // Overflow in realloc_array preserves original block and returns nullptr.
    EXPECT_EQ(base::realloc_array<OverAligned64>(arr, 2, huge), nullptr);
    EXPECT_EQ(arr[0].data[0], 42);
    EXPECT_EQ(arr[1].data[15], 99);

    OverAligned64 *arr2 = base::realloc_array<OverAligned64>(arr, 2, 4);
    ASSERT_NE(arr2, nullptr);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(arr2) % 64u, 0u);
    EXPECT_EQ(arr2[0].data[0], 42);
    EXPECT_EQ(arr2[1].data[15], 99);

    base::free_array(arr2, 4);
}

TEST(UtilityRelocTest, MemHelpersZeroLengthSafe) {
    base::mem_copy(nullptr, nullptr, 0);
    base::mem_move(nullptr, nullptr, 0);
    base::mem_set(nullptr, 0, 0);

    char buf[8] = {'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h'};
    base::mem_move(buf + 2, buf, 4);
    EXPECT_EQ(std::memcmp(buf, "ababcdgh", 8), 0);

    base::mem_set(buf, 'z', 3);
    EXPECT_EQ(std::memcmp(buf, "zzzbcdgh", 8), 0);
}

TEST(UtilityRelocTest, RelocateTrivialSkipsMoveAndDtor) {
    int moves = 0;
    int dtors = 0;

    alignas(OptInReloc) unsigned char buf[sizeof(OptInReloc) * 6];
    auto *slots = reinterpret_cast<OptInReloc *>(buf);

    for (int i = 0; i < 3; ++i) {
        base::construct_at(slots + i, (i + 1) * 10, &moves, &dtors);
    }

    // Relocate right (overlapping: [0..3) -> [2..5)).
    base::relocate_backward_n(slots, 3, slots + 2);
    EXPECT_EQ(moves, 0);
    EXPECT_EQ(dtors, 0);
    EXPECT_EQ(slots[2].value, 10);
    EXPECT_EQ(slots[3].value, 20);
    EXPECT_EQ(slots[4].value, 30);

    // Relocate left (overlapping: [2..5) -> [1..4)).
    base::relocate_n(slots + 2, 3, slots + 1);
    EXPECT_EQ(moves, 0);
    EXPECT_EQ(dtors, 0);
    EXPECT_EQ(slots[1].value, 10);
    EXPECT_EQ(slots[2].value, 20);
    EXPECT_EQ(slots[3].value, 30);

    // Relocate single element.
    base::relocate_at(slots + 1, slots + 5);
    EXPECT_EQ(moves, 0);
    EXPECT_EQ(dtors, 0);
    EXPECT_EQ(slots[5].value, 10);

    base::destroy_at(slots + 5);
    base::destroy_n(slots + 2, 2);
    EXPECT_EQ(dtors, 3);
}

TEST(UtilityRelocTest, RelocateNonTrivialInvokesMoveAndDtor) {
    int moves = 0;
    int dtors = 0;

    alignas(SelfRef) unsigned char buf[sizeof(SelfRef) * 6];
    auto *slots = reinterpret_cast<SelfRef *>(buf);

    for (int i = 0; i < 3; ++i) {
        base::construct_at(slots + i, (i + 1) * 10, &moves, &dtors);
        EXPECT_TRUE(slots[i].valid());
    }

    // Overlapping right shift: [0..3) -> [1..4).
    base::relocate_backward_n(slots, 3, slots + 1);
    EXPECT_EQ(moves, 3);
    EXPECT_EQ(dtors, 0); // moved-from clears dtors pointer; active count unchanged
    for (int i = 1; i < 4; ++i) {
        EXPECT_TRUE(slots[i].valid());
        EXPECT_EQ(slots[i].value, i * 10);
    }

    // Overlapping left shift: [1..4) -> [0..3).
    base::relocate_n(slots + 1, 3, slots);
    EXPECT_EQ(moves, 6);
    for (int i = 0; i < 3; ++i) {
        EXPECT_TRUE(slots[i].valid());
        EXPECT_EQ(slots[i].value, (i + 1) * 10);
    }

    // Single relocate_at.
    base::relocate_at(slots + 0, slots + 4);
    EXPECT_EQ(moves, 7);
    EXPECT_TRUE(slots[4].valid());
    EXPECT_EQ(slots[4].value, 10);

    base::destroy_at(slots + 4);
    base::destroy_n(slots + 1, 2);
    EXPECT_EQ(dtors, 3);
}

namespace {

struct IncompleteType {
    int payload = 0;
    int *alive = nullptr;

    IncompleteType(int p, int *a) noexcept : payload(p), alive(a) { ++(*alive); }

    ~IncompleteType() noexcept {
        if (alive) --(*alive);
    }
};

IncompleteHolder::~IncompleteHolder() = default;
IncompleteHolder &IncompleteHolder::operator=(IncompleteHolder &&) noexcept = default;

} // namespace

TEST(BoxTest, BasicLifecycleDeepConstValueEqAndIntoRaw) {
    int alive = 0;
    {
        auto b1 = base::make_box<LifecycleCounter>(10, &alive);
        EXPECT_EQ(b1->id, 10);
        EXPECT_EQ((*b1).id, 10);
        EXPECT_EQ(alive, 1);

        auto opt_b2 = base::try_make_box<LifecycleCounter>(20, &alive);
        ASSERT_TRUE(opt_b2.has_value());
        EXPECT_EQ((*opt_b2)->id, 20);
        EXPECT_EQ(alive, 2);

        base::Box<LifecycleCounter> b2 = base::move(*opt_b2);
        EXPECT_FALSE(opt_b2.has_value());
        EXPECT_EQ(b2->id, 20);

        b1.swap(b2);
        EXPECT_EQ(b1->id, 20);
        EXPECT_EQ(b2->id, 10);

        base::Box<LifecycleCounter> b3(base::move(b1));
        EXPECT_EQ(b3->id, 20);

        // Move assignment destroys previous target.
        b3 = base::move(b2);
        EXPECT_EQ(alive, 1);
        EXPECT_EQ(b3->id, 10);

        // Self move assignment is safe.
        auto *raw = b3.get();
        auto &self_ref = b3;
        b3 = base::move(self_ref);
        EXPECT_EQ(b3.get(), raw);
        EXPECT_EQ(alive, 1);

        // Rvalue-only into_raw + from_raw ownership handoff.
        LifecycleCounter *handed = base::move(b3).into_raw();
        EXPECT_EQ(alive, 1);
        auto b4 = base::Box<LifecycleCounter>::from_raw(handed);
        EXPECT_EQ(b4.get(), handed);
        EXPECT_EQ(b4->id, 10);
    }
    EXPECT_EQ(alive, 0);

    // Value equality compares *lhs == *rhs, not pointer identity.
    auto x1 = base::make_box<int>(42);
    auto x2 = base::make_box<int>(42);
    auto x3 = base::make_box<int>(99);
    EXPECT_NE(x1.get(), x2.get());
    EXPECT_EQ(x1, x2);
    EXPECT_NE(x1, x3);

    // Deep-const: mutable Box allows mutation; const Box yields const refs/ptrs.
    *x1 = 77;
    const base::Box<int> &cx1 = x1;
    EXPECT_EQ(*cx1, 77);
    EXPECT_EQ(*cx1.get(), 77);

    // Box<const T> allocates, moves, destroys, and frees cleanly.
    {
        auto bc1 = base::make_box<const int>(42);
        auto bc2 = base::make_box<const int>(99);
        EXPECT_EQ(*bc1, 42);
        EXPECT_EQ(bc1, x2);
        bc1 = base::move(bc2);
        EXPECT_EQ(*bc1, 99);
        const int *raw_c = base::move(bc1).into_raw();
        auto bc3 = base::Box<const int>::from_raw(raw_c);
        EXPECT_EQ(*bc3, 99);

        base::Optional<base::Box<const int>> opt_bc = base::try_make_box<const int>(123);
        ASSERT_TRUE(opt_bc.has_value());
        EXPECT_EQ(**opt_bc, 123);
        opt_bc.emplace(456);
        EXPECT_EQ(**opt_bc, 456);

        auto bc_life = base::make_box<const LifecycleCounter>(7, &alive);
        EXPECT_EQ(bc_life->id, 7);
        EXPECT_EQ(alive, 1);
    }
    EXPECT_EQ(alive, 0);
}

TEST(BoxTest, NicheOptionalBoxAndIncompleteType) {
    int alive = 0;
    {
        base::Optional<base::Box<LifecycleCounter>> opt;
        EXPECT_FALSE(opt.has_value());
        EXPECT_FALSE(static_cast<bool>(opt));
        EXPECT_EQ(opt, base::nullopt);
        EXPECT_EQ(base::nullopt, opt);

        opt.emplace(11, &alive);
        ASSERT_TRUE(opt.has_value());
        EXPECT_NE(opt, base::nullopt);
        EXPECT_EQ((*opt)->id, 11);
        EXPECT_EQ(alive, 1);

        opt.emplace(base::make_box<LifecycleCounter>(22, &alive));
        EXPECT_EQ(alive, 1);
        EXPECT_EQ(opt.value()->id, 22);

        auto taken = opt.take();
        EXPECT_FALSE(opt.has_value());
        ASSERT_TRUE(taken.has_value());
        EXPECT_EQ((*taken)->id, 22);
        EXPECT_EQ(alive, 1);

        opt = base::move(taken);
        EXPECT_FALSE(taken.has_value());
        ASSERT_TRUE(opt.has_value());

        opt.reset();
        EXPECT_FALSE(opt.has_value());
        EXPECT_EQ(alive, 0);

        // Monadic ops and Optional<T>::transform -> Optional<Box<U>>.
        base::Optional<int> seed = 5;
        auto boxed = seed.transform([](int v) { return base::make_box<int>(v * 3); });
        ASSERT_TRUE(boxed.has_value());
        EXPECT_EQ(**boxed, 15);
        EXPECT_EQ(boxed, base::Optional<base::Box<int>>(base::make_box<int>(15)));
        EXPECT_NE(boxed, base::Optional<base::Box<int>>(base::make_box<int>(16)));

        auto doubled = base::move(boxed).and_then([](base::Box<int> &&b) { return base::Optional<int>(*b * 2); });
        EXPECT_EQ(doubled, 30);

        base::Optional<base::Box<int>> empty_box;
        auto fallback = base::move(empty_box).value_or_else([] { return base::make_box<int>(88); });
        EXPECT_EQ(*fallback, 88);

        // Incomplete-type holder works across header/definition boundary.
        IncompleteHolder holder;
        EXPECT_FALSE(holder.ptr.has_value());
        holder.ptr.emplace(99, &alive);
        ASSERT_TRUE(holder.ptr.has_value());
        EXPECT_EQ((*holder.ptr)->payload, 99);
        EXPECT_EQ(alive, 1);
        IncompleteHolder moved_holder = base::move(holder);
        EXPECT_FALSE(holder.ptr.has_value());
        ASSERT_TRUE(moved_holder.ptr.has_value());
        EXPECT_EQ((*moved_holder.ptr)->payload, 99);
    }
    EXPECT_EQ(alive, 0);
}

TEST(BoxTest, OverAlignedBox) {
    auto b = base::make_box<OverAligned64>();
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(b.get()) % 64u, 0u);
    b->data[0] = 777;
    EXPECT_EQ(b->data[0], 777);
}

TEST(BoxTest, ThrowingConstructorFreesMemory) {
    EXPECT_THROW((void) base::make_box<ThrowingCtor>(true), int);
    EXPECT_THROW((void) base::try_make_box<ThrowingCtor>(true), int);
    auto ok = base::make_box<ThrowingCtor>(false);
    EXPECT_NE(ok.get(), nullptr);
}

TEST(BoxTest, FromRawAdoptsIntoRawPointer) {
    int alive = 0;
    auto b1 = base::make_box<LifecycleCounter>(55, &alive);
    EXPECT_EQ(alive, 1);
    LifecycleCounter *raw = base::move(b1).into_raw();
    EXPECT_EQ(alive, 1);
    {
        auto b2 = base::Box<LifecycleCounter>::from_raw(raw);
        EXPECT_EQ(b2->id, 55);
    }
    EXPECT_EQ(alive, 0);
}

TEST(AllocTest, RejectsNonPowerOfTwoAlignments) {
    EXPECT_EQ(base::alloc_bytes(16, 0), nullptr);
    EXPECT_EQ(base::alloc_bytes(16, 3), nullptr);
    EXPECT_EQ(base::alloc_bytes(16, 6), nullptr);
    EXPECT_EQ(base::alloc_bytes(16, 24), nullptr);

    auto *p = static_cast<unsigned char *>(base::alloc_bytes(16, 8));
    ASSERT_NE(p, nullptr);
    p[0] = 0xAB;
    EXPECT_EQ(base::realloc_bytes(p, 16, 32, 0), nullptr);
    EXPECT_EQ(base::realloc_bytes(p, 16, 32, 3), nullptr);
    EXPECT_EQ(base::realloc_bytes(p, 16, 32, 24), nullptr);
    EXPECT_EQ(p[0], 0xAB);
    base::free_bytes(p, 16, 8);
}

TEST(UniqueFnTest, EmptyAndNullableTargets) {
    base::UniqueFn<int(int)> empty;
    EXPECT_FALSE(empty);
    EXPECT_EQ(empty, nullptr);
    EXPECT_EQ(nullptr, empty);

    int (*null_fp)(int) = nullptr;
    base::UniqueFn<int(int)> from_null_fp = null_fp;
    EXPECT_FALSE(from_null_fp);

    base::UniqueFn<int(int)> from_nullptr = nullptr;
    EXPECT_FALSE(from_nullptr);

    base::UniqueFn<int(int)> nested_empty = base::move(empty);
    EXPECT_FALSE(nested_empty);
}

TEST(UniqueFnTest, InlineSboAndHeapMoveOnlyTargets) {
    // Small trivial target (SBO).
    int factor = 3;
    base::UniqueFn<int(int) const noexcept> sbo_fn = [factor](int x) noexcept { return x * factor; };
    ASSERT_TRUE(sbo_fn);
    EXPECT_NE(sbo_fn, nullptr);
    EXPECT_EQ(sbo_fn(7), 21);

    auto sbo_moved = base::move(sbo_fn);
    EXPECT_FALSE(sbo_fn);
    ASSERT_TRUE(sbo_moved);
    EXPECT_EQ(sbo_moved(5), 15);

    // Move-only lambda capturing Box<int> fits inline in SBO and survives move/swap/reset/Vec realloc.
    int alive = 0;
    {
        auto payload = base::make_box<LifecycleCounter>(42, &alive);
        EXPECT_EQ(alive, 1);
        base::UniqueFn<std::uintptr_t()> lambda_fn = [p = base::move(payload)]() -> std::uintptr_t {
            EXPECT_EQ(p->id, 42);
            return reinterpret_cast<std::uintptr_t>(&p);
        };
        ASSERT_TRUE(lambda_fn);
        const std::uintptr_t fn_lo = reinterpret_cast<std::uintptr_t>(&lambda_fn);
        const std::uintptr_t fn_hi = fn_lo + sizeof(lambda_fn);
        const std::uintptr_t cap_addr = lambda_fn();
        EXPECT_GE(cap_addr, fn_lo);
        EXPECT_LT(cap_addr, fn_hi);
        EXPECT_EQ(alive, 1);

        base::UniqueFn<std::uintptr_t()> lambda_moved;
        lambda_moved = base::move(lambda_fn);
        EXPECT_FALSE(lambda_fn);
        const std::uintptr_t moved_lo = reinterpret_cast<std::uintptr_t>(&lambda_moved);
        const std::uintptr_t moved_hi = moved_lo + sizeof(lambda_moved);
        const std::uintptr_t moved_addr = lambda_moved();
        EXPECT_GE(moved_addr, moved_lo);
        EXPECT_LT(moved_addr, moved_hi);
        EXPECT_EQ(alive, 1);

        base::swap(lambda_fn, lambda_moved);
        EXPECT_TRUE(lambda_fn);
        EXPECT_FALSE(lambda_moved);
        EXPECT_GE(lambda_fn(), fn_lo);
        EXPECT_LT(lambda_fn(), fn_hi);

        lambda_fn = nullptr;
        EXPECT_FALSE(lambda_fn);
        EXPECT_EQ(alive, 0);
    }
    EXPECT_EQ(alive, 0);

    // Self-referential inline callable (<= 24B, nothrow movable) must relocate via typed move+dtor, not memcpy.
    struct SelfRefFn {
        int val;
        int *self;

        explicit SelfRefFn(int v) noexcept : val(v), self(&val) {}

        SelfRefFn(SelfRefFn &&o) noexcept : val(o.val), self(&val) { o.val = -1; }

        SelfRefFn(const SelfRefFn &) = delete;
        SelfRefFn &operator=(const SelfRefFn &) = delete;
        SelfRefFn &operator=(SelfRefFn &&) = delete;

        ~SelfRefFn() noexcept { EXPECT_EQ(self, &val); }

        int operator()() const noexcept {
            EXPECT_EQ(self, &val);
            return val;
        }
    };

    static_assert(sizeof(SelfRefFn) <= 24 && base::is_nothrow_move_constructible_v<SelfRefFn>);
    {
        base::Vec<base::UniqueFn<int() const noexcept>> fns;
        for (int i = 0; i < 16; ++i) {
            fns.emplace_back(SelfRefFn(i + 1));
        }
        base::swap(fns[0], fns[15]);
        EXPECT_EQ(fns[0](), 16);
        EXPECT_EQ(fns[15](), 1);
        for (int i = 1; i < 15; ++i) {
            EXPECT_EQ(fns[static_cast<base::usize>(i)](), i + 1);
        }
    }

    // TriviallyRelocatable non-trivially-destructible move-only targets (Box, String, Vec) live inline in SBO.
    struct BoxFn {
        base::Box<LifecycleCounter> payload;

        int operator()() const noexcept { return payload->id; }
    };

    struct StringFn {
        base::String s;

        base::usize operator()() const noexcept { return s.size(); }
    };

    struct VecFn {
        base::Vec<int> v;

        base::usize operator()() const noexcept { return v.size(); }
    };

    static_assert(base::TriviallyRelocatable<BoxFn> && sizeof(BoxFn) <= 24);
    static_assert(base::TriviallyRelocatable<StringFn> && sizeof(StringFn) <= 24);
    static_assert(base::TriviallyRelocatable<VecFn> && sizeof(VecFn) <= 24);

    {
        base::UniqueFn<int() const noexcept> f1 = BoxFn{base::make_box<LifecycleCounter>(11, &alive)};
        base::UniqueFn<int() const noexcept> f2 = BoxFn{base::make_box<LifecycleCounter>(22, &alive)};
        EXPECT_EQ(alive, 2);
        EXPECT_EQ(f1(), 11);
        EXPECT_EQ(f2(), 22);

        base::swap(f1, f2);
        EXPECT_EQ(f1(), 22);
        EXPECT_EQ(f2(), 11);

        f1 = base::move(f2);
        EXPECT_EQ(alive, 1);
        EXPECT_FALSE(f2);
        EXPECT_EQ(f1(), 11);

        base::UniqueFn<base::usize() const noexcept> sf = StringFn{base::String("long-heap-string-exceeding-23-bytes")};
        EXPECT_EQ(sf(), 35u);
        base::UniqueFn<base::usize() const noexcept> vf = VecFn{base::Vec<int>::of(1, 2, 3, 4)};
        EXPECT_EQ(vf(), 4u);
        base::swap(sf, vf);
        EXPECT_EQ(sf(), 4u);
        EXPECT_EQ(vf(), 35u);
    }
    EXPECT_EQ(alive, 0);
}

TEST(UniqueFnTest, ReentrantReassignDuringDestructionAndThrowSafety) {
    int destroyed = 0;

    struct Reentrant {
        base::UniqueFn<void()> *slot;
        int *destroyed_count;
        int phase;

        ~Reentrant() {
            if (destroyed_count) ++(*destroyed_count);
            if (slot && phase == 1) {
                int *cnt = destroyed_count;
                *slot = Reentrant{nullptr, cnt, 2};
            }
        }

        Reentrant(base::UniqueFn<void()> *s, int *d, int p) noexcept : slot(s), destroyed_count(d), phase(p) {}

        Reentrant(Reentrant &&o) noexcept : slot(o.slot), destroyed_count(o.destroyed_count), phase(o.phase) {
            o.slot = nullptr;
            o.destroyed_count = nullptr;
        }

        void operator()() const {}
    };

    {
        base::UniqueFn<void()> fn;
        fn = Reentrant{&fn, &destroyed, 1};
    }
    EXPECT_EQ(destroyed, 2);

    struct ThrowOnMove {
        int pad[8]{};
        bool should_throw = false;

        explicit ThrowOnMove(bool t) : should_throw(t) {}

        ThrowOnMove(ThrowOnMove &&o) : should_throw(o.should_throw) {
            if (should_throw) throw 99;
        }

        void operator()() const {}
    };

    EXPECT_THROW((void) base::UniqueFn<void()>(ThrowOnMove{true}), int);
}
