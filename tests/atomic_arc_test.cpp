#include <cstdint>
#include <cstring>

#include <gtest/gtest.h>
#include <loia/arc.h>
#include <loia/atomic.h>
#include <loia/thread.h>
#include <loia/vec.h>

namespace {

enum class ColorU8 : loia::u8 {
    Red = 1,
    Green = 2,
    Blue = 3,
};

enum class StateU32 : loia::u32 {
    Idle = 0,
    Running = 1,
    Stopped = 2,
};

struct Packed4 {
    loia::u16 lo = 0;
    loia::u16 hi = 0;

    friend constexpr bool operator==(Packed4 a, Packed4 b) noexcept = default;
};

struct Padded4 {
    loia::u8 tag = 0;
    loia::u16 value = 0;

    friend constexpr bool operator==(Padded4 a, Padded4 b) noexcept = default;
};

struct PaddedDefaultCtor {
    loia::u8 tag;
    loia::u16 value;

    constexpr PaddedDefaultCtor() noexcept : tag(7), value(42) {}

    constexpr PaddedDefaultCtor(loia::u8 t, loia::u16 v) noexcept : tag(t), value(v) {}

    friend constexpr bool operator==(PaddedDefaultCtor a, PaddedDefaultCtor b) noexcept = default;
};

struct Packed8 {
    loia::u32 a = 0;
    loia::u32 b = 0;

    friend constexpr bool operator==(Packed8 a, Packed8 b) noexcept = default;
};

struct NonDefaultSmall {
    loia::i32 v;

    NonDefaultSmall() = delete;

    constexpr explicit NonDefaultSmall(loia::i32 x) noexcept : v(x) {}

    friend constexpr bool operator==(NonDefaultSmall a, NonDefaultSmall b) noexcept = default;
};

struct Size3 {
    loia::u8 bytes[3];
};

struct Size16 {
    loia::u64 a;
    loia::u64 b;
};

struct NonTrivialAtomic {
    loia::i32 x = 0;

    NonTrivialAtomic() = default;

    NonTrivialAtomic(const NonTrivialAtomic &o) : x(o.x) {}

    ~NonTrivialAtomic() {}
};

struct ForwardOnly;

template <class T>
concept CanInstantiateAtomic = requires { sizeof(loia::Atomic<T>); };

template <class T>
concept HasFetchAdd = requires(loia::Atomic<T> &a) { a.fetch_add(1); };

template <class T>
concept HasFetchAnd = requires(loia::Atomic<T> &a, T v) { a.fetch_and(v); };

template <class T>
concept HasPtrInc = requires(loia::Atomic<T> &a) { ++a; };

// Compile-time Atomic constraints and layout checks.
static_assert(CanInstantiateAtomic<bool>);
static_assert(CanInstantiateAtomic<loia::u8>);
static_assert(CanInstantiateAtomic<loia::i8>);
static_assert(CanInstantiateAtomic<loia::u16>);
static_assert(CanInstantiateAtomic<loia::i16>);
static_assert(CanInstantiateAtomic<loia::u32>);
static_assert(CanInstantiateAtomic<loia::i32>);
static_assert(CanInstantiateAtomic<loia::u64>);
static_assert(CanInstantiateAtomic<loia::i64>);
static_assert(CanInstantiateAtomic<ColorU8>);
static_assert(CanInstantiateAtomic<StateU32>);
static_assert(CanInstantiateAtomic<int *>);
static_assert(CanInstantiateAtomic<const int *>);
static_assert(CanInstantiateAtomic<void *>);
static_assert(CanInstantiateAtomic<ForwardOnly *>);
static_assert(CanInstantiateAtomic<void (*)()>);
static_assert(CanInstantiateAtomic<Packed4>);
static_assert(CanInstantiateAtomic<Padded4>);
static_assert(CanInstantiateAtomic<PaddedDefaultCtor>);
static_assert(CanInstantiateAtomic<Packed8>);
static_assert(CanInstantiateAtomic<NonDefaultSmall>);

static_assert(!CanInstantiateAtomic<void>);
static_assert(!CanInstantiateAtomic<int &>);
static_assert(!CanInstantiateAtomic<const int>);
static_assert(!CanInstantiateAtomic<volatile int>);
static_assert(!CanInstantiateAtomic<char[4]>);
static_assert(!CanInstantiateAtomic<Size3>);
static_assert(!CanInstantiateAtomic<Size16>);
static_assert(!CanInstantiateAtomic<NonTrivialAtomic>);

static_assert(sizeof(loia::Atomic<bool>) == 1 && alignof(loia::Atomic<bool>) == 1);
static_assert(sizeof(loia::Atomic<loia::u16>) == 2 && alignof(loia::Atomic<loia::u16>) == 2);
static_assert(sizeof(loia::Atomic<loia::u32>) == 4 && alignof(loia::Atomic<loia::u32>) == 4);
static_assert(sizeof(loia::Atomic<loia::u64>) == 8 && alignof(loia::Atomic<loia::u64>) == 8);
static_assert(sizeof(loia::Atomic<Packed4>) == 4 && alignof(loia::Atomic<Packed4>) == 4);
static_assert(sizeof(loia::Atomic<Padded4>) == 4 && alignof(loia::Atomic<Padded4>) == 4);
static_assert(sizeof(loia::Atomic<PaddedDefaultCtor>) == 4 && alignof(loia::Atomic<PaddedDefaultCtor>) == 4);
static_assert(sizeof(loia::Atomic<Packed8>) == 8 && alignof(loia::Atomic<Packed8>) == 8);

static_assert(loia::Atomic<loia::u8>::is_always_lock_free);
static_assert(loia::Atomic<loia::u16>::is_always_lock_free);
static_assert(loia::Atomic<loia::u32>::is_always_lock_free);
static_assert(loia::Atomic<loia::u64>::is_always_lock_free);
static_assert(loia::Atomic<Packed4>::is_always_lock_free);
static_assert(loia::Atomic<int *>::is_always_lock_free);

static_assert(!loia::is_copy_constructible_v<loia::Atomic<int>>);
static_assert(!loia::is_copy_assignable_v<loia::Atomic<int>>);
static_assert(!loia::is_move_constructible_v<loia::Atomic<int>>);
static_assert(!loia::is_move_assignable_v<loia::Atomic<int>>);
static_assert(!loia::is_trivially_relocatable_v<loia::Atomic<int>>);
static_assert(loia::is_default_constructible_v<loia::Atomic<int>>);
static_assert(!loia::is_default_constructible_v<loia::Atomic<NonDefaultSmall>>);

static_assert(HasFetchAdd<loia::i32> && HasFetchAnd<loia::i32>);
static_assert(HasFetchAdd<loia::u64> && HasFetchAnd<loia::u64>);
static_assert(!HasFetchAdd<bool> && !HasFetchAnd<bool>);
static_assert(!HasFetchAdd<ColorU8> && !HasFetchAnd<ColorU8>);
static_assert(!HasFetchAdd<Packed4> && !HasFetchAnd<Packed4>);
static_assert(HasFetchAdd<int *> && HasPtrInc<int *> && !HasFetchAnd<int *>);
static_assert(HasFetchAdd<const int *> && HasPtrInc<const int *>);
static_assert(!HasFetchAdd<void *> && !HasPtrInc<void *>);
static_assert(!HasFetchAdd<const void *> && !HasPtrInc<const void *>);
static_assert(!HasFetchAdd<void (*)()> && !HasPtrInc<void (*)()>);

// Constexpr construction across scalar, enum, pointer, and struct types.
constexpr loia::Atomic<int> kConstexprInt{7};
constexpr loia::Atomic<int *> kConstexprPtr{nullptr};
constexpr loia::Atomic<StateU32> kConstexprEnum{StateU32::Running};
constexpr loia::Atomic<Packed4> kConstexprStruct{Packed4{1, 2}};
constexpr loia::Atomic<PaddedDefaultCtor> kConstexprPaddedDefault{};
constexpr loia::Atomic<NonDefaultSmall> kConstexprNonDefault{NonDefaultSmall{9}};

struct LifecycleObj {
    int id = 0;
    int *alive = nullptr;

    LifecycleObj(int i, int *a) noexcept : id(i), alive(a) {
        if (alive) ++(*alive);
    }

    LifecycleObj(const LifecycleObj &) = delete;
    LifecycleObj &operator=(const LifecycleObj &) = delete;

    ~LifecycleObj() noexcept {
        if (alive) --(*alive);
    }
};

struct Base1 {
    int b1 = 10;

    explicit Base1(int v) noexcept : b1(v) {}
};

struct Base2 {
    loia::i64 b2 = 20;

    explicit Base2(loia::i64 v) noexcept : b2(v) {}
};

// Intentionally non-virtual destructors on Base1/Base2 to verify ArcBlock destroys Derived directly.
struct MultiDerived : Base1, Base2 {
    int extra = 30;
    int *dtors = nullptr;

    MultiDerived(int v1, loia::i64 v2, int ex, int *d) noexcept : Base1(v1), Base2(v2), extra(ex), dtors(d) {}

    ~MultiDerived() noexcept {
        if (dtors) ++(*dtors);
    }
};

struct Unrelated {
    int u = 0;
};

struct VirtualBase {
    int vb = 0;

    virtual ~VirtualBase() noexcept = default;
};

struct VirtualMid1 : virtual VirtualBase {
    int m1 = 1;
};

struct VirtualMid2 : virtual VirtualBase {
    int m2 = 2;
};

struct VirtualDerived : VirtualMid1, VirtualMid2 {
    int vd = 0;
    int *dtors = nullptr;

    VirtualDerived(int v, int *d) noexcept : vd(v), dtors(d) { vb = v * 10; }

    ~VirtualDerived() noexcept override {
        if (dtors) ++(*dtors);
    }
};

struct CyclicNode {
    int id = 0;
    int *alive = nullptr;
    loia::Weak<CyclicNode> self{};

    CyclicNode(loia::Weak<CyclicNode> s, int i, int *a) noexcept : id(i), alive(a), self(loia::move(s)) {
        if (alive) ++(*alive);
    }

    CyclicNode(const CyclicNode &) = delete;
    CyclicNode &operator=(const CyclicNode &) = delete;
    CyclicNode(CyclicNode &&) = delete;
    CyclicNode &operator=(CyclicNode &&) = delete;

    ~CyclicNode() noexcept {
        if (alive) --(*alive);
    }
};

struct ConstCyclicNode {
    int id = 0;
    int *alive = nullptr;
    loia::Weak<const ConstCyclicNode> self{};

    ConstCyclicNode(loia::Weak<const ConstCyclicNode> s, int i, int *a) noexcept : id(i), alive(a), self(loia::move(s)) {
        if (alive) ++(*alive);
    }

    ConstCyclicNode(const ConstCyclicNode &) = delete;
    ConstCyclicNode &operator=(const ConstCyclicNode &) = delete;
    ConstCyclicNode(ConstCyclicNode &&) = delete;
    ConstCyclicNode &operator=(ConstCyclicNode &&) = delete;

    ~ConstCyclicNode() noexcept {
        if (alive) --(*alive);
    }
};

template <class U, class T>
concept CanStaticArcCast = requires(const loia::Arc<T> &a) { loia::static_arc_cast<U>(a); };

template <class U, class T>
concept CanConstArcCast = requires(const loia::Arc<T> &a) { loia::const_arc_cast<U>(a); };

struct ArcWrapper {
    loia::Arc<int> inner;

    explicit ArcWrapper(loia::Arc<int> x) noexcept : inner(loia::move(x)) {}
};

struct alignas(64) OverAlignedArc64 {
    loia::u64 data[8]{};
};

struct ThrowingArcCtor {
    int *dtors = nullptr;

    explicit ThrowingArcCtor(bool should_throw, int *d = nullptr) : dtors(d) {
#if defined(__cpp_exceptions)
        if (should_throw) throw 42;
#else
        (void) should_throw;
#endif
    }

    ~ThrowingArcCtor() noexcept {
        if (dtors) ++(*dtors);
    }
};

struct LinkedNode {
    int value = 0;
    int *alive = nullptr;
    loia::Optional<loia::Arc<LinkedNode>> next{};

    LinkedNode(int v, int *a) noexcept : value(v), alive(a) {
        if (alive) ++(*alive);
    }

    ~LinkedNode() noexcept {
        if (alive) --(*alive);
    }
};

struct IncompleteArcTarget;

struct IncompleteArcHolder {
    loia::Optional<loia::Arc<IncompleteArcTarget>> strong{};
    loia::Weak<IncompleteArcTarget> weak{};
};

// Compile-time Arc / Weak / Optional<Arc<T>> checks.
static_assert(!loia::is_default_constructible_v<loia::Arc<int>>);
static_assert(loia::is_copy_constructible_v<loia::Arc<int>>);
static_assert(loia::is_move_constructible_v<loia::Arc<int>>);
static_assert(loia::is_trivially_relocatable_v<loia::Arc<int>>);
static_assert(loia::is_trivially_relocatable_v<loia::Weak<int>>);
static_assert(loia::is_trivially_relocatable_v<loia::Optional<loia::Arc<int>>>);
static_assert(sizeof(loia::Arc<int>) == 2 * sizeof(void *));
static_assert(sizeof(loia::Weak<int>) == 2 * sizeof(void *));
static_assert(sizeof(loia::Optional<loia::Arc<int>>) == sizeof(loia::Arc<int>));
static_assert(loia::is_copy_constructible_v<loia::Optional<loia::Arc<int>>>);
static_assert(loia::is_copy_assignable_v<loia::Optional<loia::Arc<int>>>);
static_assert(loia::is_move_constructible_v<loia::Optional<loia::Arc<int>>>);
static_assert(loia::is_move_assignable_v<loia::Optional<loia::Arc<int>>>);

// Shallow-const Arc<T> vs deep-const via Arc<const T>.
static_assert(loia::SameAs<decltype(loia::declval<const loia::Arc<int> &>().get()), int *>);
static_assert(loia::SameAs<decltype(*loia::declval<const loia::Arc<int> &>()), int &>);
static_assert(loia::SameAs<decltype(loia::declval<const loia::Arc<const int> &>().get()), const int *>);
static_assert(loia::SameAs<decltype(*loia::declval<const loia::Arc<const int> &>()), const int &>);

// Conversion constraints.
static_assert(loia::is_convertible_v<loia::Arc<MultiDerived>, loia::Arc<Base1>>);
static_assert(loia::is_convertible_v<loia::Arc<MultiDerived>, loia::Arc<Base2>>);
static_assert(loia::is_convertible_v<loia::Arc<MultiDerived>, loia::Arc<const Base2>>);
static_assert(loia::is_convertible_v<loia::Arc<int>, loia::Arc<const int>>);
static_assert(!loia::is_convertible_v<loia::Arc<const int>, loia::Arc<int>>);
static_assert(!loia::is_convertible_v<loia::Arc<Base1>, loia::Arc<MultiDerived>>);
static_assert(!loia::is_convertible_v<loia::Arc<MultiDerived>, loia::Arc<Unrelated>>);
static_assert(loia::is_convertible_v<loia::Weak<MultiDerived>, loia::Weak<Base2>>);
static_assert(loia::is_convertible_v<loia::Weak<VirtualDerived>, loia::Weak<VirtualBase>>);
static_assert(loia::is_convertible_v<loia::Arc<MultiDerived>, loia::Weak<Base2>>);
static_assert(loia::is_convertible_v<loia::Optional<loia::Arc<MultiDerived>>, loia::Optional<loia::Arc<Base2>>>);
static_assert(CanStaticArcCast<MultiDerived, Base2>);
static_assert(CanStaticArcCast<Base2, MultiDerived>);
static_assert(!CanStaticArcCast<int, const int>);
static_assert(!CanStaticArcCast<Unrelated, Base1>);
static_assert(CanConstArcCast<int, const int>);
static_assert(CanConstArcCast<const int, int>);
static_assert(!CanConstArcCast<Base1, MultiDerived>);

} // namespace

TEST(AtomicTest, ConstexprInitAndAllWidths) {
    EXPECT_EQ(kConstexprInt.load(), 7);
    EXPECT_EQ(kConstexprPtr.load(), nullptr);
    EXPECT_EQ(kConstexprEnum.load(), StateU32::Running);
    EXPECT_EQ(kConstexprStruct.load(), (Packed4{1, 2}));
    EXPECT_EQ(kConstexprPaddedDefault.load(), (PaddedDefaultCtor{7, 42}));
    EXPECT_EQ(kConstexprNonDefault.load(), NonDefaultSmall{9});

    loia::Atomic<bool> ab;
    EXPECT_TRUE(ab.is_lock_free());
    EXPECT_FALSE(ab.load());
    ab.store(true, loia::MemoryOrder::Release);
    EXPECT_TRUE(ab.load(loia::MemoryOrder::Acquire));
    EXPECT_TRUE(ab.exchange(false));
    EXPECT_FALSE(static_cast<bool>(ab));
    ab = true;
    EXPECT_TRUE(ab.load());

    loia::Atomic<loia::u8> a8{0x12};
    EXPECT_EQ(a8.load(), 0x12u);
    EXPECT_EQ(a8.exchange(0x34), 0x12u);
    EXPECT_EQ(a8.load(), 0x34u);

    loia::Atomic<loia::i16> a16{-100};
    EXPECT_EQ(a16.load(), -100);
    a16.store(200);
    EXPECT_EQ(a16.load(), 200);

    loia::Atomic<loia::u32> a32{0x12345678u};
    EXPECT_EQ(a32.load(), 0x12345678u);

    loia::Atomic<loia::i64> a64{-9'000'000'000LL};
    EXPECT_EQ(a64.load(), -9'000'000'000LL);
}

TEST(AtomicTest, IntegralFetchAndCompoundOps) {
    loia::Atomic<loia::u32> u{10u};
    EXPECT_EQ(u.fetch_add(5u, loia::MemoryOrder::AcqRel), 10u);
    EXPECT_EQ(u.load(), 15u);
    EXPECT_EQ(u.fetch_sub(3u), 15u);
    EXPECT_EQ(u.load(), 12u);
    EXPECT_EQ(u.fetch_or(0xF0u), 12u);
    EXPECT_EQ(u.load(), 0xFCu);
    EXPECT_EQ(u.fetch_and(0x0Fu), 0xFCu);
    EXPECT_EQ(u.load(), 0x0Cu);
    EXPECT_EQ(u.fetch_xor(0x0Au), 0x0Cu);
    EXPECT_EQ(u.load(), 0x06u);

    EXPECT_EQ(++u, 7u);
    EXPECT_EQ(u++, 7u);
    EXPECT_EQ(u.load(), 8u);
    EXPECT_EQ(--u, 7u);
    EXPECT_EQ(u--, 7u);
    EXPECT_EQ(u.load(), 6u);
    EXPECT_EQ((u += 4u), 10u);
    EXPECT_EQ((u -= 3u), 7u);
    EXPECT_EQ((u |= 0x10u), 0x17u);
    EXPECT_EQ((u &= 0x0Fu), 0x07u);
    EXPECT_EQ((u ^= 0x05u), 0x02u);

    // Signed two's complement wrap-around must not invoke UB.
    loia::Atomic<loia::i8> s8{127};
    EXPECT_EQ(++s8, -128);
    EXPECT_EQ(--s8, 127);
    EXPECT_EQ((s8 += 1), -128);
    EXPECT_EQ((s8 -= 1), 127);
}

TEST(AtomicTest, EnumsPointersAndStructsWithPadding) {
    loia::Atomic<ColorU8> ac{ColorU8::Red};
    ColorU8 expected_c = ColorU8::Green;
    EXPECT_FALSE(ac.compare_exchange_strong(expected_c, ColorU8::Blue));
    EXPECT_EQ(expected_c, ColorU8::Red);
    EXPECT_TRUE(ac.compare_exchange_strong(expected_c, ColorU8::Blue, loia::MemoryOrder::AcqRel));
    EXPECT_EQ(ac.load(), ColorU8::Blue);

    // Object pointer arithmetic scales by sizeof(Pointee).
    loia::i32 buf[8] = {0, 10, 20, 30, 40, 50, 60, 70};
    loia::Atomic<loia::i32 *> ap{&buf[1]};
    EXPECT_EQ(ap.fetch_add(3), &buf[1]);
    EXPECT_EQ(ap.load(), &buf[4]);
    EXPECT_EQ(*ap.load(), 40);
    EXPECT_EQ(ap.fetch_sub(2), &buf[4]);
    EXPECT_EQ(ap.load(), &buf[2]);
    EXPECT_EQ(++ap, &buf[3]);
    EXPECT_EQ(ap++, &buf[3]);
    EXPECT_EQ(ap.load(), &buf[4]);
    EXPECT_EQ(--ap, &buf[3]);
    EXPECT_EQ(ap--, &buf[3]);
    EXPECT_EQ(ap.load(), &buf[2]);
    EXPECT_EQ((ap += 4), &buf[6]);
    EXPECT_EQ((ap -= 5), &buf[1]);
    EXPECT_EQ(ap.fetch_add(-1), &buf[1]);
    EXPECT_EQ(ap.load(), &buf[0]);

    // void* supports load/store/exchange/CAS.
    loia::Atomic<void *> av{nullptr};
    void *ev = nullptr;
    EXPECT_TRUE(av.compare_exchange_strong(ev, &buf[0]));
    EXPECT_EQ(av.load(), static_cast<void *>(&buf[0]));

    // Struct with padding byte: dirtying padding in expected/desired must not break CAS.
    Padded4 init_p{};
    std::memset(&init_p, 0xAA, sizeof(init_p));
    init_p.tag = 5;
    init_p.value = 1234;
    loia::Atomic<Padded4> apad{init_p};

    Padded4 exp_p{};
    std::memset(&exp_p, 0x55, sizeof(exp_p));
    exp_p.tag = 5;
    exp_p.value = 1234;

    Padded4 des_p{};
    std::memset(&des_p, 0xFF, sizeof(des_p));
    des_p.tag = 9;
    des_p.value = 4321;

    EXPECT_TRUE(apad.compare_exchange_strong(exp_p, des_p, loia::MemoryOrder::Release));
    EXPECT_EQ(apad.load(), (Padded4{9, 4321}));

    // Default-constructed Atomic over dirty storage must clear padding even with a user-provided default ctor.
    alignas(loia::Atomic<PaddedDefaultCtor>) unsigned char raw_storage[sizeof(loia::Atomic<PaddedDefaultCtor>)];
    std::memset(raw_storage, 0xAA, sizeof(raw_storage));
    auto *default_padded = loia::construct_at(reinterpret_cast<loia::Atomic<PaddedDefaultCtor> *>(raw_storage));
    PaddedDefaultCtor expected_def{};
    std::memset(&expected_def, 0x55, sizeof(expected_def));
    expected_def.tag = 7;
    expected_def.value = 42;
    EXPECT_TRUE(default_padded->compare_exchange_strong(expected_def, PaddedDefaultCtor{9, 99}));
    EXPECT_EQ(default_padded->load(), (PaddedDefaultCtor{9, 99}));
    loia::destroy_at(default_padded);

    // compare_exchange_weak retry loop on 8-byte struct.
    loia::Atomic<Packed8> a8s{Packed8{1, 2}};
    Packed8 cur = a8s.load(loia::MemoryOrder::Relaxed);
    while (!a8s.compare_exchange_weak(cur, Packed8{cur.a + 10, cur.b + 20}, loia::MemoryOrder::AcqRel, loia::MemoryOrder::Relaxed)) {}
    EXPECT_EQ(a8s.load(), (Packed8{11, 22}));

    // Non-default-constructible trivially-copyable struct.
    loia::Atomic<NonDefaultSmall> ands{NonDefaultSmall{3}};
    EXPECT_EQ(ands.load(), NonDefaultSmall{3});
    EXPECT_EQ(ands.exchange(NonDefaultSmall{8}), NonDefaultSmall{3});
    NonDefaultSmall nd_exp{8};
    EXPECT_TRUE(ands.compare_exchange_strong(nd_exp, NonDefaultSmall{15}));
    EXPECT_EQ(ands.load(), NonDefaultSmall{15});

    // Fences compile and execute cleanly.
    loia::atomic_signal_fence(loia::MemoryOrder::AcqRel);
    loia::atomic_thread_fence(loia::MemoryOrder::SeqCst);
}

TEST(AtomicTest, MultiThreadedStressAndReleaseAcquire) {
    constexpr loia::usize kThreads = 4;
    constexpr loia::u64 kIters = 20000;

    loia::Atomic<loia::u64> fetch_counter{0};
    loia::Atomic<loia::u64> cas_counter{0};

    {
        loia::Vec<loia::Thread> workers;
        workers.reserve(kThreads);
        for (loia::usize t = 0; t < kThreads; ++t) {
            workers.emplace_back([&]() noexcept {
                for (loia::u64 i = 0; i < kIters; ++i) {
                    fetch_counter.fetch_add(1, loia::MemoryOrder::Relaxed);
                    loia::u64 cur = cas_counter.load(loia::MemoryOrder::Relaxed);
                    while (!cas_counter.compare_exchange_weak(cur, cur + 1, loia::MemoryOrder::Relaxed, loia::MemoryOrder::Relaxed)) {}
                }
            });
        }
    }

    EXPECT_EQ(fetch_counter.load(), kThreads * kIters);
    EXPECT_EQ(cas_counter.load(), kThreads * kIters);

    // Release/Acquire publication across threads (TSAN-verified).
    int payload = 0;
    loia::Atomic<bool> ready{false};
    int observed = 0;
    {
        loia::Thread consumer([&]() noexcept {
            while (!ready.load(loia::MemoryOrder::Acquire)) {
                loia::this_thread::yield();
            }
            observed = payload;
        });
        payload = 0x123456;
        ready.store(true, loia::MemoryOrder::Release);
    }
    EXPECT_EQ(observed, 0x123456);
}

TEST(ArcTest, LifecycleWeakUpgradeAndIdentity) {
    int alive = 0;
    loia::Weak<LifecycleObj> dangling_weak;
    EXPECT_TRUE(dangling_weak.expired());
    EXPECT_EQ(dangling_weak.use_count(), 0u);
    EXPECT_FALSE(dangling_weak.upgrade().has_value());

    {
        auto a1 = loia::make_arc<LifecycleObj>(101, &alive);
        EXPECT_EQ(alive, 1);
        EXPECT_EQ(a1->id, 101);
        EXPECT_EQ((*a1).id, 101);
        EXPECT_EQ(a1.use_count(), 1u);
        EXPECT_TRUE(a1.unique());

        // Shallow-const access through const Arc<T>&.
        const loia::Arc<LifecycleObj> &ca1 = a1;
        ca1->id = 102;
        EXPECT_EQ(a1->id, 102);

        // Copy increments strong count; pointer identity compares equal.
        loia::Arc<LifecycleObj> a2 = a1;
        EXPECT_EQ(a1.use_count(), 2u);
        EXPECT_EQ(a2.use_count(), 2u);
        EXPECT_FALSE(a1.unique());
        EXPECT_EQ(a1, a2);

        auto other = loia::make_arc<LifecycleObj>(102, &alive);
        EXPECT_EQ(alive, 2);
        EXPECT_NE(a1, other);

        // Self copy/move assignment are safe.
        auto &self_ref = a2;
        a2 = self_ref;
        EXPECT_EQ(a1.use_count(), 2u);
        a2 = loia::move(self_ref);
        EXPECT_EQ(a1.use_count(), 2u);

        // Move transfers ownership without touching refcount.
        loia::Arc<LifecycleObj> a3(loia::move(a2));
        EXPECT_EQ(a3.use_count(), 2u);
        EXPECT_EQ(a2.use_count(), 0u);

        // Reassigning moved-from Arc works cleanly.
        a2 = other;
        EXPECT_EQ(other.use_count(), 2u);

        // Weak handle does not keep T alive, but does keep control block alive until Weak drops.
        dangling_weak = a1.downgrade();
        EXPECT_FALSE(dangling_weak.expired());
        EXPECT_EQ(dangling_weak.use_count(), 2u);

        auto upgraded = dangling_weak.upgrade();
        ASSERT_TRUE(upgraded.has_value());
        EXPECT_EQ((*upgraded)->id, 102);
        EXPECT_EQ(a1.use_count(), 3u);
        EXPECT_EQ(*upgraded, a1);

        // Swap two Arcs.
        a1.swap(other);
        EXPECT_EQ(a1->id, 102);
        EXPECT_EQ(other, a3);
    }

    // All strong refs are gone -> T's destructor ran even though dangling_weak still holds the control block.
    EXPECT_EQ(alive, 0);
    EXPECT_TRUE(dangling_weak.expired());
    EXPECT_EQ(dangling_weak.use_count(), 0u);
    EXPECT_FALSE(dangling_weak.upgrade().has_value());

    // Resetting the last weak releases the control block memory.
    dangling_weak.reset();
    EXPECT_TRUE(dangling_weak.expired());
}

TEST(ArcTest, UpcastingMultipleInheritanceAndConstConversion) {
    int dtors = 0;
    loia::Weak<Base2> weak_b2;

    {
        auto derived = loia::make_arc<MultiDerived>(11, 22, 33, &dtors);
        EXPECT_EQ(dtors, 0);

        // Upcast to second base (non-zero subobject pointer offset).
        loia::Arc<Base2> b2 = derived;
        EXPECT_NE(static_cast<const void *>(b2.get()), static_cast<const void *>(derived.get()));
        EXPECT_EQ(b2->b2, 22);
        EXPECT_EQ(b2.use_count(), 2u);
        EXPECT_EQ(derived, b2);
        EXPECT_EQ(b2, derived);

        // Upcast to const Base2 and const MultiDerived.
        loia::Arc<const Base2> cb2 = b2;
        loia::Arc<const MultiDerived> cd = derived;
        EXPECT_EQ(cb2->b2, 22);
        EXPECT_EQ(cd->extra, 33);
        EXPECT_EQ(derived.use_count(), 4u);
        EXPECT_EQ(cb2, b2);
        EXPECT_EQ(cd, derived);

        // Weak converting copy/move from Derived -> Base2 -> const Base2.
        loia::Weak<MultiDerived> wd = derived.downgrade();
        weak_b2 = wd;
        loia::Weak<const Base2> wcb2(loia::move(wd));
        EXPECT_TRUE(wd.expired());
        auto up_b2 = weak_b2.upgrade();
        ASSERT_TRUE(up_b2.has_value());
        EXPECT_EQ((*up_b2)->b2, 22);
        EXPECT_EQ((*up_b2).get(), b2.get());
        auto up_cb2 = wcb2.upgrade();
        ASSERT_TRUE(up_cb2.has_value());
        EXPECT_EQ((*up_cb2)->b2, 22);

        // Move-convert Arc<MultiDerived> -> Arc<Base1> and drop original.
        loia::Arc<Base1> b1 = loia::move(derived);
        EXPECT_EQ(b1->b1, 11);
        EXPECT_EQ(dtors, 0);
    }

    // Full MultiDerived destructor must have run exactly once even via Base1/Base2 handles.
    EXPECT_EQ(dtors, 1);
    EXPECT_TRUE(weak_b2.expired());
    EXPECT_FALSE(weak_b2.upgrade().has_value());

    // Direct make_arc<const T> and try_make_arc<const T>.
    auto ci = loia::make_arc<const int>(77);
    EXPECT_EQ(*ci, 77);
    auto opt_ci = loia::try_make_arc<const int>(88);
    ASSERT_TRUE(opt_ci.has_value());
    EXPECT_EQ(**opt_ci, 88);
}

TEST(ArcTest, NicheOptionalArcFullApiAndOverAligned) {
    int alive = 0;
    {
        loia::Optional<loia::Arc<LifecycleObj>> opt;
        EXPECT_FALSE(opt.has_value());
        EXPECT_FALSE(static_cast<bool>(opt));
        EXPECT_EQ(opt, loia::nullopt);
        EXPECT_EQ(loia::nullopt, opt);

        // Copying empty Optional<Arc<T>> stays empty.
        loia::Optional<loia::Arc<LifecycleObj>> empty_copy = opt;
        EXPECT_FALSE(empty_copy.has_value());

        // emplace in-place constructs T.
        opt.emplace(10, &alive);
        ASSERT_TRUE(opt.has_value());
        EXPECT_NE(opt, loia::nullopt);
        EXPECT_EQ((*opt)->id, 10);
        EXPECT_EQ(alive, 1);
        EXPECT_EQ(opt->use_count(), 1u);

        // Copy Optional<Arc<T>> shares ownership.
        loia::Optional<loia::Arc<LifecycleObj>> opt_copy = opt;
        ASSERT_TRUE(opt_copy.has_value());
        EXPECT_EQ(opt->use_count(), 2u);
        EXPECT_EQ(opt, opt_copy);

        // Assigning nullopt drops only this copy.
        opt_copy = loia::nullopt;
        EXPECT_FALSE(opt_copy.has_value());
        EXPECT_EQ(opt->use_count(), 1u);
        EXPECT_EQ(alive, 1);

        // take() moves out and leaves source empty.
        auto taken = opt.take();
        EXPECT_FALSE(opt.has_value());
        ASSERT_TRUE(taken.has_value());
        EXPECT_EQ((*taken)->id, 10);
        EXPECT_EQ(alive, 1);

        // value_or / value_or_else (both const& and &&).
        auto fallback_arc = loia::make_arc<LifecycleObj>(99, &alive);
        EXPECT_EQ(alive, 2);
        auto v1 = opt.value_or(fallback_arc);
        EXPECT_EQ(v1->id, 99);
        auto v2 = taken.value_or(fallback_arc);
        EXPECT_EQ(v2->id, 10);
        auto v3 = opt.value_or_else([&] { return fallback_arc; });
        EXPECT_EQ(v3->id, 99);
        auto v4 = loia::move(taken).value_or_else([&] { return fallback_arc; });
        EXPECT_EQ(v4->id, 10);
        EXPECT_FALSE(taken.has_value());

        // Monadic ops: transform, and_then, or_else.
        loia::Optional<int> seed = 5;
        auto arc_opt = seed.transform([](int v) { return loia::make_arc<int>(v * 4); });
        ASSERT_TRUE(arc_opt.has_value());
        EXPECT_EQ(**arc_opt, 20);

        auto doubled = arc_opt.and_then([](const loia::Arc<int> &a) { return loia::Optional<int>(*a * 2); });
        EXPECT_EQ(doubled, 40);

        auto tripled = arc_opt.transform([](const loia::Arc<int> &a) { return *a * 3; });
        EXPECT_EQ(tripled, 60);

        loia::Optional<loia::Arc<int>> empty_int_arc;
        auto recovered = empty_int_arc.or_else([] { return loia::Optional<loia::Arc<int>>(loia::make_arc<int>(777)); });
        ASSERT_TRUE(recovered.has_value());
        EXPECT_EQ(**recovered, 777);

        // Converting Optional<Arc<MultiDerived>> -> Optional<Arc<Base2>> (both empty and engaged).
        loia::Optional<loia::Arc<MultiDerived>> empty_md;
        loia::Optional<loia::Arc<Base2>> empty_b2 = empty_md;
        EXPECT_FALSE(empty_b2.has_value());

        int md_dtors = 0;
        {
            loia::Optional<loia::Arc<MultiDerived>> opt_md(loia::in_place, 1, 2, 3, &md_dtors);
            loia::Optional<loia::Arc<Base2>> opt_b2 = opt_md;
            ASSERT_TRUE(opt_b2.has_value());
            EXPECT_EQ((*opt_b2)->b2, 2);
            EXPECT_EQ(opt_b2->use_count(), 2u);
        }
        EXPECT_EQ(md_dtors, 1);

        // emplace with unrelated Arc<int> constructs ArcWrapper(Arc<int>) via make_arc.
        loia::Optional<loia::Arc<ArcWrapper>> opt_wrap;
        opt_wrap.emplace(loia::make_arc<int>(555));
        ASSERT_TRUE(opt_wrap.has_value());
        EXPECT_EQ(*(*opt_wrap)->inner, 555);

        // Over-aligned type alignment is preserved in single-allocation ArcBlock.
        auto aligned = loia::make_arc<OverAlignedArc64>();
        EXPECT_EQ(reinterpret_cast<std::uintptr_t>(aligned.get()) % 64u, 0u);
        aligned->data[0] = 0xDEADBEEFULL;
        EXPECT_EQ(aligned->data[0], 0xDEADBEEFULL);
    }
    EXPECT_EQ(alive, 0);
}

TEST(ArcTest, ReentrantAssignmentAndThrowingCtor) {
    int alive = 0;
    {
        auto n1 = loia::make_arc<LinkedNode>(1, &alive);
        auto n2 = loia::make_arc<LinkedNode>(2, &alive);
        auto n3 = loia::make_arc<LinkedNode>(3, &alive);
        n1->next = n2;
        n2->next = n3;
        EXPECT_EQ(alive, 3);

        // Copy-assigning from a child owned solely by n1 destroys n1 safely.
        n1 = *n1->next;
        EXPECT_EQ(n1->value, 2);
        EXPECT_EQ(alive, 2);

        // Move-assigning from a child owned solely by n1 destroys n2 safely.
        n2 = loia::make_arc<LinkedNode>(99, &alive);
        EXPECT_EQ(alive, 3);
        n1 = loia::move(*n1->next);
        EXPECT_EQ(n1->value, 3);
        EXPECT_EQ(alive, 2);
    }
    EXPECT_EQ(alive, 0);

    // Incomplete type holder compiles cleanly without requiring definition.
    IncompleteArcHolder inc_holder;
    EXPECT_FALSE(inc_holder.strong.has_value());
    EXPECT_TRUE(inc_holder.weak.expired());

#if defined(__cpp_exceptions)
    int dtors = 0;
    EXPECT_THROW((void) loia::make_arc<ThrowingArcCtor>(true, &dtors), int);
    EXPECT_THROW((void) loia::try_make_arc<ThrowingArcCtor>(true, &dtors), int);
    EXPECT_EQ(dtors, 0);
    {
        auto ok = loia::try_make_arc<ThrowingArcCtor>(false, &dtors);
        ASSERT_TRUE(ok.has_value());
    }
    EXPECT_EQ(dtors, 1);
#endif
}

TEST(ArcTest, MultiThreadedConcurrentCloneDropAndWeakUpgrade) {
    constexpr loia::usize kThreads = 4;
    constexpr loia::usize kRounds = 400;

    struct SharedPayload {
        loia::u64 magic = 0;
        loia::Atomic<loia::u32> *dtor_count = nullptr;

        SharedPayload(loia::u64 m, loia::Atomic<loia::u32> *d) noexcept : magic(m), dtor_count(d) {}

        ~SharedPayload() noexcept { dtor_count->fetch_add(1, loia::MemoryOrder::Relaxed); }
    };

    for (loia::usize round = 0; round < kRounds; ++round) {
        loia::Atomic<loia::u32> dtor_count{0};
        loia::Atomic<loia::u32> ready_workers{0};
        loia::Atomic<bool> go{false};
        loia::Atomic<loia::u64> observed_bad{0};

        const loia::u64 expected_magic = 0xCAFE0000ULL + round;
        auto root = loia::try_make_arc<SharedPayload>(expected_magic, &dtor_count);
        ASSERT_TRUE(root.has_value());
        loia::Weak<SharedPayload> shared_weak = root->downgrade();

        {
            loia::Vec<loia::Thread> workers;
            workers.reserve(kThreads);
            for (loia::usize t = 0; t < kThreads; ++t) {
                // Half the threads start with a strong clone, half start with a weak handle.
                loia::Optional<loia::Arc<SharedPayload>> local_strong = (t % 2 == 0) ? root : loia::nullopt;
                loia::Weak<SharedPayload> local_weak = shared_weak;
                workers.emplace_back([&, local_strong = loia::move(local_strong), local_weak = loia::move(local_weak)]() mutable noexcept {
                    ready_workers.fetch_add(1, loia::MemoryOrder::Release);
                    while (!go.load(loia::MemoryOrder::Acquire)) {
                        loia::this_thread::yield();
                    }

                    for (int i = 0; i < 32; ++i) {
                        if (auto up = local_weak.upgrade()) {
                            if ((*up)->magic != expected_magic) {
                                observed_bad.fetch_add(1, loia::MemoryOrder::Relaxed);
                            }
                            loia::Arc<SharedPayload> copy = *up;
                            loia::Weak<SharedPayload> w2 = copy.downgrade();
                            if (auto up2 = w2.upgrade()) {
                                if ((*up2)->magic != expected_magic) {
                                    observed_bad.fetch_add(1, loia::MemoryOrder::Relaxed);
                                }
                            }
                        }
                        if (i == 10) {
                            local_strong.reset();
                        }
                    }
                    local_strong.reset();
                    local_weak.reset();
                });
            }

            while (ready_workers.load(loia::MemoryOrder::Acquire) < kThreads) {
                loia::this_thread::yield();
            }
            go.store(true, loia::MemoryOrder::Release);
            root.reset();
            shared_weak.reset();
        }

        EXPECT_EQ(dtor_count.load(), 1u);
        EXPECT_EQ(observed_bad.load(), 0u);
    }
}

TEST(ArcTest, WeakVirtualBaseConversionLiveAndExpired) {
    int dtors = 0;
    loia::Weak<VirtualDerived> expired_wd;
    loia::Weak<VirtualBase> live_wb_copy_ctor;
    loia::Weak<VirtualBase> live_wb_move_ctor;
    loia::Weak<VirtualBase> live_wb_copy_assign;
    loia::Weak<VirtualBase> live_wb_move_assign;

    {
        auto derived = loia::make_arc<VirtualDerived>(7, &dtors);
        const VirtualBase *expected_vb = static_cast<const VirtualBase *>(derived.get());
        EXPECT_NE(static_cast<const void *>(expected_vb), static_cast<const void *>(derived.get()));

        loia::Weak<VirtualDerived> wd = derived.downgrade();
        expired_wd = wd;

        // Live converting copy-ctor and copy-assign.
        loia::Weak<VirtualBase> wb1(wd);
        live_wb_copy_ctor = wb1;
        live_wb_copy_assign = wd;

        // Live converting move-ctor and move-assign.
        loia::Weak<VirtualDerived> wd_for_move1 = wd;
        loia::Weak<VirtualBase> wb2(loia::move(wd_for_move1));
        EXPECT_TRUE(wd_for_move1.expired());
        live_wb_move_ctor = loia::move(wb2);

        loia::Weak<VirtualDerived> wd_for_move2 = wd;
        live_wb_move_assign = loia::move(wd_for_move2);
        EXPECT_TRUE(wd_for_move2.expired());

        // Live Weak<VirtualDerived> -> Weak<const VirtualBase>.
        loia::Weak<const VirtualBase> wcb(wd);

        const loia::Weak<VirtualBase> *live_weaks[] = {&live_wb_copy_ctor, &live_wb_move_ctor, &live_wb_copy_assign, &live_wb_move_assign};
        for (const auto *w : live_weaks) {
            auto up = w->upgrade();
            ASSERT_TRUE(up.has_value());
            EXPECT_EQ(up->get(), expected_vb);
            EXPECT_EQ((*up)->vb, 70);
            EXPECT_EQ(*up, derived);
        }
        auto up_cb = wcb.upgrade();
        ASSERT_TRUE(up_cb.has_value());
        EXPECT_EQ(up_cb->get(), expected_vb);
        EXPECT_EQ((*up_cb)->vb, 70);
    }

    // Pointee is now destroyed; converting from expired Weak<VirtualDerived> must NOT touch vbase table.
    EXPECT_EQ(dtors, 1);
    EXPECT_TRUE(expired_wd.expired());
    EXPECT_TRUE(live_wb_copy_ctor.expired());
    EXPECT_FALSE(live_wb_copy_ctor.upgrade().has_value());

    // Expired converting copy-ctor.
    loia::Weak<VirtualBase> exp_wb_copy_ctor(expired_wd);
    EXPECT_TRUE(exp_wb_copy_ctor.expired());
    EXPECT_FALSE(exp_wb_copy_ctor.upgrade().has_value());

    // Expired converting copy-assign over a live Weak<VirtualBase> resets it to empty.
    int dtors2 = 0;
    auto live2 = loia::make_arc<VirtualDerived>(9, &dtors2);
    loia::Weak<VirtualBase> target_copy_assign = live2;
    ASSERT_FALSE(target_copy_assign.expired());
    target_copy_assign = expired_wd;
    EXPECT_TRUE(target_copy_assign.expired());
    EXPECT_FALSE(target_copy_assign.upgrade().has_value());

    // Expired converting move-ctor clears source without touching destroyed pointee.
    loia::Weak<VirtualDerived> exp_src1 = expired_wd;
    loia::Weak<VirtualBase> exp_wb_move_ctor(loia::move(exp_src1));
    EXPECT_TRUE(exp_wb_move_ctor.expired());
    EXPECT_TRUE(exp_src1.expired());
    EXPECT_FALSE(exp_wb_move_ctor.upgrade().has_value());

    // Expired converting move-assign clears source and resets target.
    loia::Weak<VirtualDerived> exp_src2 = expired_wd;
    loia::Weak<VirtualBase> target_move_assign = live2;
    ASSERT_FALSE(target_move_assign.expired());
    target_move_assign = loia::move(exp_src2);
    EXPECT_TRUE(target_move_assign.expired());
    EXPECT_TRUE(exp_src2.expired());
    EXPECT_FALSE(target_move_assign.upgrade().has_value());

    // Qualification-only conversion on expired Weak<T> -> Weak<const T> is also safe.
    loia::Weak<const VirtualDerived> exp_const_copy(expired_wd);
    EXPECT_TRUE(exp_const_copy.expired());
    loia::Weak<VirtualDerived> exp_src3 = expired_wd;
    loia::Weak<const VirtualDerived> exp_const_move(loia::move(exp_src3));
    EXPECT_TRUE(exp_const_move.expired());
    EXPECT_TRUE(exp_src3.expired());
}

TEST(ArcTest, StaticAndConstArcCast) {
    int dtors = 0;
    {
        auto derived = loia::make_arc<MultiDerived>(11, 22, 33, &dtors);
        loia::Arc<Base2> b2 = derived;
        EXPECT_EQ(derived.use_count(), 2u);

        // Lvalue static_arc_cast downcast adjusts pointer back and increments strong count.
        auto down_copy = loia::static_arc_cast<MultiDerived>(b2);
        EXPECT_EQ(down_copy.get(), derived.get());
        EXPECT_EQ(down_copy->extra, 33);
        EXPECT_EQ(derived.use_count(), 3u);

        // Rvalue static_arc_cast transfers ownership without changing strong count.
        auto down_move = loia::static_arc_cast<MultiDerived>(loia::move(b2));
        EXPECT_EQ(down_move.get(), derived.get());
        EXPECT_EQ(down_move->b1, 11);
        EXPECT_EQ(b2.use_count(), 0u);
        EXPECT_EQ(derived.use_count(), 3u);

        // Optional<Arc<T>> static_arc_cast overloads (empty and engaged, lvalue and rvalue).
        loia::Optional<loia::Arc<Base2>> empty_opt;
        EXPECT_FALSE(loia::static_arc_cast<MultiDerived>(empty_opt).has_value());
        EXPECT_FALSE(loia::static_arc_cast<MultiDerived>(loia::move(empty_opt)).has_value());

        loia::Optional<loia::Arc<Base2>> engaged_opt = derived;
        auto opt_down_copy = loia::static_arc_cast<MultiDerived>(engaged_opt);
        ASSERT_TRUE(opt_down_copy.has_value());
        EXPECT_EQ(opt_down_copy->get(), derived.get());
        EXPECT_EQ(derived.use_count(), 5u);

        auto opt_down_move = loia::static_arc_cast<MultiDerived>(loia::move(engaged_opt));
        ASSERT_TRUE(opt_down_move.has_value());
        EXPECT_FALSE(engaged_opt.has_value());
        EXPECT_EQ(opt_down_move->get(), derived.get());
        EXPECT_EQ(derived.use_count(), 5u);

        // const_arc_cast removes and adds const while sharing control block.
        loia::Arc<const int> ci = loia::make_arc<int>(42);
        auto mut_copy = loia::const_arc_cast<int>(ci);
        EXPECT_EQ(ci.use_count(), 2u);
        *mut_copy = 99;
        EXPECT_EQ(*ci, 99);

        auto mut_move = loia::const_arc_cast<int>(loia::move(ci));
        EXPECT_EQ(ci.use_count(), 0u);
        EXPECT_EQ(mut_move.use_count(), 2u);
        EXPECT_EQ(*mut_move, 99);

        auto back_to_const = loia::const_arc_cast<const int>(mut_move);
        EXPECT_EQ(*back_to_const, 99);
        EXPECT_EQ(back_to_const.use_count(), 3u);

        loia::Optional<loia::Arc<const int>> opt_ci = back_to_const;
        auto opt_mut = loia::const_arc_cast<int>(loia::move(opt_ci));
        ASSERT_TRUE(opt_mut.has_value());
        EXPECT_FALSE(opt_ci.has_value());
        EXPECT_EQ(**opt_mut, 99);
        loia::Optional<loia::Arc<const int>> empty_ci;
        EXPECT_FALSE(loia::const_arc_cast<int>(empty_ci).has_value());
    }
    EXPECT_EQ(dtors, 1);
}

TEST(ArcTest, FromBoxAndTryFromBox) {
    int alive = 0;
    loia::Weak<LifecycleObj> surviving_weak;
    {
        auto boxed = loia::make_box<LifecycleObj>(77, &alive);
        const LifecycleObj *raw_addr = boxed.get();
        EXPECT_EQ(alive, 1);

        auto arc = loia::Arc<LifecycleObj>::from_box(loia::move(boxed));
        EXPECT_EQ(arc.get(), raw_addr);
        EXPECT_EQ(arc->id, 77);
        EXPECT_EQ(arc.use_count(), 1u);
        EXPECT_EQ(alive, 1);

        auto clone = arc;
        EXPECT_EQ(clone.use_count(), 2u);
        EXPECT_EQ(clone, arc);

        surviving_weak = arc.downgrade();
        auto up = surviving_weak.upgrade();
        ASSERT_TRUE(up.has_value());
        EXPECT_EQ((*up)->id, 77);
    }
    // Boxed object is destroyed and freed as soon as the last strong Arc drops, even while Weak survives.
    EXPECT_EQ(alive, 0);
    EXPECT_TRUE(surviving_weak.expired());
    EXPECT_FALSE(surviving_weak.upgrade().has_value());
    surviving_weak.reset();

    // try_from_box adopts Box<LifecycleObj> cleanly.
    {
        auto opt_arc = loia::Arc<LifecycleObj>::try_from_box(loia::make_box<LifecycleObj>(88, &alive));
        ASSERT_TRUE(opt_arc.has_value());
        EXPECT_EQ((*opt_arc)->id, 88);
        EXPECT_EQ(alive, 1);
    }
    EXPECT_EQ(alive, 0);

    // Upcasting Box<MultiDerived> -> Arc<Base2> runs full MultiDerived destructor even with non-virtual Base2.
    int md_dtors = 0;
    {
        auto md_box = loia::make_box<MultiDerived>(5, 6, 7, &md_dtors);
        const MultiDerived *raw_md = md_box.get();
        auto base2_arc = loia::Arc<Base2>::from_box(loia::move(md_box));
        EXPECT_NE(static_cast<const void *>(base2_arc.get()), static_cast<const void *>(raw_md));
        EXPECT_EQ(base2_arc->b2, 6);
        EXPECT_EQ(md_dtors, 0);
    }
    EXPECT_EQ(md_dtors, 1);

    // Over-aligned Box adopted by Arc preserves alignment and frees cleanly.
    auto aligned_box = loia::make_box<OverAlignedArc64>();
    aligned_box->data[0] = 0xCAFEBABEULL;
    auto aligned_arc = loia::Arc<OverAlignedArc64>::from_box(loia::move(aligned_box));
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(aligned_arc.get()) % 64u, 0u);
    EXPECT_EQ(aligned_arc->data[0], 0xCAFEBABEULL);
}

TEST(ArcTest, MakeArcCyclicAndTryMakeArcCyclic) {
    int alive = 0;
    loia::Weak<CyclicNode> external_weak;
    {
        bool upgrade_failed_during_ctor = false;
        bool expired_during_ctor = false;
        loia::usize use_count_during_ctor = 999;

        auto node = loia::make_arc_cyclic<CyclicNode>([&](loia::Weak<CyclicNode> self) noexcept {
            expired_during_ctor = self.expired();
            use_count_during_ctor = self.use_count();
            upgrade_failed_during_ctor = !self.upgrade().has_value();
            return CyclicNode(loia::move(self), 123, &alive);
        });

        EXPECT_TRUE(expired_during_ctor);
        EXPECT_EQ(use_count_during_ctor, 0u);
        EXPECT_TRUE(upgrade_failed_during_ctor);
        EXPECT_EQ(alive, 1);
        EXPECT_EQ(node->id, 123);
        EXPECT_EQ(node.use_count(), 1u);
        EXPECT_FALSE(node->self.expired());
        EXPECT_EQ(node->self.use_count(), 1u);

        auto upgraded = node->self.upgrade();
        ASSERT_TRUE(upgraded.has_value());
        EXPECT_EQ(*upgraded, node);
        EXPECT_EQ((*upgraded)->id, 123);
        EXPECT_EQ(node.use_count(), 2u);

        external_weak = node->self;
    }
    EXPECT_EQ(alive, 0);
    EXPECT_TRUE(external_weak.expired());
    EXPECT_FALSE(external_weak.upgrade().has_value());
    external_weak.reset();

    // try_make_arc_cyclic with non-consuming const Weak& callback and const T.
    int const_alive = 0;
    {
        bool upgrade_empty_in_fn = false;
        auto opt_node = loia::try_make_arc_cyclic<const ConstCyclicNode>([&](const loia::Weak<const ConstCyclicNode> &self) noexcept {
            upgrade_empty_in_fn = !self.upgrade().has_value();
            return ConstCyclicNode(self, 456, &const_alive);
        });
        EXPECT_TRUE(upgrade_empty_in_fn);
        ASSERT_TRUE(opt_node.has_value());
        EXPECT_EQ(const_alive, 1);
        EXPECT_EQ((*opt_node)->id, 456);
        auto up = (*opt_node)->self.upgrade();
        ASSERT_TRUE(up.has_value());
        EXPECT_EQ(*up, *opt_node);
    }
    EXPECT_EQ(const_alive, 0);

    // Dropping the weak handle inside fn without storing it still constructs and frees cleanly.
    {
        auto plain = loia::make_arc_cyclic<int>([](loia::Weak<int> self) noexcept {
            EXPECT_FALSE(self.upgrade().has_value());
            return 789;
        });
        EXPECT_EQ(*plain, 789);
        EXPECT_EQ(plain.use_count(), 1u);
    }

#if defined(__cpp_exceptions)
    // Exception in fn releases block without destroying unconstructed T (both with and without escaped Weak).
    int throw_dtors = 0;
    EXPECT_THROW((void) loia::make_arc_cyclic<ThrowingArcCtor>([&](loia::Weak<ThrowingArcCtor> self) -> ThrowingArcCtor {
                     EXPECT_FALSE(self.upgrade().has_value());
                     return ThrowingArcCtor(true, &throw_dtors);
                 }),
                 int);
    EXPECT_EQ(throw_dtors, 0);

    loia::Weak<ThrowingArcCtor> escaped_weak;
    EXPECT_THROW((void) loia::try_make_arc_cyclic<ThrowingArcCtor>([&](loia::Weak<ThrowingArcCtor> self) -> ThrowingArcCtor {
                     escaped_weak = self;
                     EXPECT_FALSE(escaped_weak.upgrade().has_value());
                     throw 99;
                 }),
                 int);
    EXPECT_EQ(throw_dtors, 0);
    EXPECT_TRUE(escaped_weak.expired());
    EXPECT_FALSE(escaped_weak.upgrade().has_value());
    escaped_weak.reset();
#endif
}
